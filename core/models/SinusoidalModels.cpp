// Sine, Harmonic, SPR, SPS, HPR, HPS models.
// sms-tools: interface-models/{sine,harmonic,spr,sps,hpr,hps}Model_function.py
#include "ModelCommon.h"
#include "../sms/Dft.h"
#include "../sms/HarmonicModel.h"
#include "../sms/SprModel.h"
#include "../sms/StochasticModel.h"
#include "../sms/UtilFunctions.h"

namespace sms::models {

namespace {

enum class Rest { none, residual, stochastic };

struct Spectra { Matrix mX, pX; };
struct PeakList { std::vector<Peaks> frames; };
struct F0List { std::vector<double> f0; };
struct StocResult { Matrix env, mY; std::vector<double> y; };
constexpr size_t kMaxCachedSpectraValues = 4u << 20;

ParamSpec intSpec (const char* id, const char* label, const char* unit, double def, double lo, double hi)
{
    ParamSpec s;
    s.id = id; s.label = label; s.unit = unit; s.type = ParamType::Int; s.def = def; s.hardMin = lo; s.hardMax = hi;
    return s;
}

struct Config
{
    std::string id, name, sound;
    bool harmonic;
    Rest rest;
    ParameterSchema schema;
};

ParameterSchema sineSchema (bool stoc)
{
    std::vector<ParamSpec> s { windowSpec ("hamming"), mSpec (2001, true), nSpec (2048), tSpec (-80), minDurSpec (0.02, false),
                               maxnSinesSpec (150), freqDevOffsetSpec (10), freqDevSlopeSpec (0.001) };
    if (stoc) s.push_back (stocfSpec (0.2, "Stochastic approximation factor:"));
    return ParameterSchema (s);
}

ParameterSchema harmonicSchema (const char* win, int M, int N, int t, double minDur, int minf0, int maxf0, int f0et,
                                bool stoc, bool hpsLabels)
{
    auto harmDev = [] {
        ParamSpec s;
        s.id = "harmDevSlope"; s.label = "Max frequency deviation in harmonic tracks:"; s.type = ParamType::Float;
        s.def = 0.01; s.hardMin = 0; s.hardMax = 0.1; s.step = 0.001;
        return s;
    }();
    std::vector<ParamSpec> s { windowSpec (win), mSpec (M, true), nSpec (N), tSpec (t), minDurSpec (minDur, true),
                               intSpec ("nH", "Maximum number of harmonics:", "", 100, 1, 500),
                               intSpec ("minf0", "Minimum fundamental frequency:", "Hz", minf0, 0, 20000),
                               intSpec ("maxf0", "Maximum fundamental frequency:", "Hz", maxf0, 1, 20000),
                               intSpec ("f0et", "Maximum error in f0 detection algorithm:", "", f0et, 0, 100),
                               harmDev };
    if (stoc) s.push_back (stocfSpec (0.2, "Stochastic factor:"));
    if (hpsLabels)
    {
        // the sms-tools HPS GUI uses short labels
        const char* lbl[] = { "Window type:", "M:", "N:", "Threshold (dB):", "Min duration (s):", "Max harmonics:",
                              "Min f0 (Hz):", "Max f0 (Hz):", "f0 error:", "Harmonic dev:", "Stochastic factor:" };
        for (size_t i = 0; i < s.size(); ++i) s[i].label = lbl[i];
    }
    return ParameterSchema (s);
}

class SinusoidalModel final : public IModel
{
public:
    explicit SinusoidalModel (Config c) : cfg (std::move (c)) {}

    std::string id() const override { return cfg.id; }
    std::string displayName() const override { return cfg.name; }
    std::string defaultSound() const override { return cfg.sound; }
    const ParameterSchema& schema() const override { return cfg.schema; }
    std::vector<Component> components() const override
    {
        if (cfg.rest == Rest::residual) return { Component::sines, Component::residual };
        if (cfg.rest == Rest::stochastic) return { Component::sines, Component::stochastic };
        return { Component::sines };
    }

    std::shared_ptr<const RenderResult> render (const ModelInput& in, const ParamValues& v, StageCache& cache,
                                                CancelToken& cancel) override
    {
        const auto& sch = cfg.schema;
        validateOrThrow (sch, v, in);
        auto res = std::make_shared<RenderResult>();
        auto& st = res->stats;
        const auto t0 = std::chrono::steady_clock::now();
        const auto wt = windowParam (sch, v);
        const int M = ip (v, "M"), N = ip (v, "N"), t = ip (v, "t");
        const double minSineDur = dp (v, "minSineDur");
        const int H = kSineH, Ns = kSineNs;
        const double fs = in.fs;
        const auto& x = *in.x;
        const auto cancelFn = toCancel (cancel);
        const auto w = dsp::getWindow (wt, M);

        // sineModelAnal loops `pin < pend`, harmonicModelAnal `pin <= pend` (frame counts may differ by 1)
        const uint64_t kSpectra = KeyHasher().add (in.fileId).add ((double) (int) wt).add ((double) M).add ((double) N).add (cfg.harmonic ? 1.0 : 0.0).h;
        const uint64_t kPeaks = KeyHasher().add (kSpectra).add ((double) t).h;

        std::shared_ptr<const Spectra> spectra;
        auto getSpectra = [&] {
            if (! spectra)
                spectra = stage<Spectra> (cache, st, cancel, "spectra", kSpectra, [&] {
                    auto s = std::make_shared<Spectra>();
                    analysisSpectra (x, w, N, H, cfg.harmonic, s->mX, s->pX, cancelFn, cfg.harmonic);
                    return s;
                }, (size_t) (x.size() / H + 2) * (size_t) (N / 2 + 1) <= kMaxCachedSpectraValues);
            return spectra;
        };
        auto inputImage = stage<SpectrogramData> (cache, st, cancel, "inputImage", kSpectra, [&] {
            return toSpectrogram (getSpectra()->mX, fs, N, H);
        });
        // sms-tools: utilFunctions.py::peakDetection + peakInterp
        auto peaks = stage<PeakList> (cache, st, cancel, "peaks", kPeaks, [&] {
            auto p = std::make_shared<PeakList>();
            auto s = getSpectra();
            p->frames = detectPeaks (s->mX, s->pX, fs, N, t, cancelFn);
            return p;
        });

        std::shared_ptr<const Tracks> cleaned;
        std::shared_ptr<const F0List> f0;
        if (cfg.harmonic)
        {
            const double minf0 = ip (v, "minf0"), maxf0 = ip (v, "maxf0"), f0et = ip (v, "f0et");
            const int nH = ip (v, "nH");
            const double harmDev = dp (v, "harmDevSlope");
            const uint64_t kF0 = KeyHasher().add (kPeaks).add (minf0).add (maxf0).add (f0et).h;
            const uint64_t kTracks = KeyHasher().add (kF0).add ((double) nH).add (harmDev).h;
            const uint64_t kClean = KeyHasher().add (kTracks).add (minSineDur).h;
            // sms-tools: utilFunctions.py::f0Twm (TWM_C), f0stable logic of harmonicModelAnal
            f0 = stage<F0List> (cache, st, cancel, "f0", kF0, [&] {
                auto r = std::make_shared<F0List>();
                r->f0 = f0Track (peaks->frames, f0et, minf0, maxf0, fs, cancelFn);
                return r;
            });
            // sms-tools: harmonicModel.py::harmonicDetection
            auto tracks = stage<Tracks> (cache, st, cancel, "tracks", kTracks, [&] {
                return std::make_shared<Tracks> (harmonicTracks (peaks->frames, f0->f0, nH, fs, harmDev, cancelFn));
            });
            cleaned = stage<Tracks> (cache, st, cancel, "cleaned", kClean, [&] {
                auto c = std::make_shared<Tracks> (*tracks);
                cleanHarmonicTracks (*c, minTrackFrames (fs, minSineDur, H));
                return c;
            });
            cleanKey = kClean;
        }
        else
        {
            const int maxnSines = ip (v, "maxnSines");
            const double devOff = dp (v, "freqDevOffset"), devSlope = dp (v, "freqDevSlope");
            const uint64_t kTracks = KeyHasher().add (kPeaks).add ((double) maxnSines).add (devOff).add (devSlope).h;
            const uint64_t kClean = KeyHasher().add (kTracks).add (minSineDur).h;
            // sms-tools: sineModel.py::sineTracking
            auto tracks = stage<Tracks> (cache, st, cancel, "tracks", kTracks, [&] {
                return std::make_shared<Tracks> (trackSines (peaks->frames, maxnSines, devOff, devSlope, cancelFn));
            });
            // sms-tools: sineModel.py::cleaningSineTracks
            cleaned = stage<Tracks> (cache, st, cancel, "cleaned", kClean, [&] {
                auto c = std::make_shared<Tracks> (*tracks);
                cleaningSineTracks (c->freq, minTrackFrames (fs, minSineDur, H));
                return c;
            });
            cleanKey = kClean;
        }

        // sms-tools: sineModel.py::sineModelSynth
        auto sines = stage<std::vector<float>> (cache, st, cancel, "sineSynth", cleanKey, [&] {
            return toFloat (sineModelSynth (cleaned->freq, cleaned->mag, cleaned->phase, Ns, H, fs, cancelFn), x.size());
        });

        res->fs = fs; res->H = H; res->numSamples = (int) x.size();
        res->trackFreq = std::shared_ptr<const Matrix> (cleaned, &cleaned->freq);
        res->trackMag = std::shared_ptr<const Matrix> (cleaned, &cleaned->mag);
        res->spectrograms["input"] = inputImage;
        res->components[Component::sines] = sines;
        res->defaultBackground = "input";
        auto out = std::make_shared<std::vector<float>> (*sines);

        if (cfg.rest != Rest::none)
        {
            // sms-tools: utilFunctions.py::sineSubtraction (Ns = 512)
            auto resid = stage<std::vector<double>> (cache, st, cancel, "residual", cleanKey, [&] {
                return std::make_shared<std::vector<double>> (sineSubtraction (x, Ns, H, cleaned->freq, cleaned->mag, cleaned->phase, fs));
            });
            if (cfg.rest == Rest::residual)
            {
                // GUI: STFT.stftAnal(xr, w, N, H) for the residual spectrogram
                const uint64_t kResSpec = KeyHasher().add (cleanKey).add (kSpectra).h;
                auto resImage = stage<SpectrogramData> (cache, st, cancel, "residualImage", kResSpec, [&] {
                    Matrix mXr, pXr;
                    stftAnal (*resid, w, N, H, mXr, pXr);
                    return toSpectrogram (mXr, fs, N, H);
                });
                auto xr = toFloat (*resid, x.size());
                for (size_t i = 0; i < x.size(); ++i) (*out)[i] += (*xr)[i]; // y = ys + xr
                res->components[Component::residual] = xr;
                res->spectrograms["residual"] = resImage;
                res->defaultBackground = "residual";
            }
            else
            {
                const double stocf = dp (v, "stocf");
                const uint64_t kStoc = KeyHasher().add (cleanKey).add (stocf).h;
                // sms-tools: stochasticModel.py::stochasticModelAnal(xr, H, 2H, stocf) + stochasticModelSynth
                // (deviation: the real fs is used for the mel mapping, see docs/deviations.md)
                auto stoc = stage<StocResult> (cache, st, cancel, "stochastic", kStoc, [&] {
                    auto r = std::make_shared<StocResult>();
                    r->env = stochasticModelAnal (*resid, H, 2 * H, stocf, fs, true, cancelFn.fn, cancelFn.ctx);
                    r->y = stochasticModelSynth (r->env, H, 2 * H, fs, true, fixedSeedRand(), &r->mY);
                    return r;
                });
                auto stocImage = stage<SpectrogramData> (cache, st, cancel, "stochasticImage", kStoc, [&] {
                    return toSpectrogram (stoc->mY, fs, 2 * H, H);
                });
                auto yst = toFloat (stoc->y, x.size());
                for (size_t i = 0; i < x.size(); ++i) (*out)[i] += (*yst)[i]; // y = ys + yst
                res->components[Component::stochastic] = yst;
                res->spectrograms["stochastic"] = stocImage;
                res->defaultBackground = "stochastic";
            }
        }
        res->components[Component::output] = out;

        st.frames = cleaned->freq.rows;
        st.maxActiveTracks = maxActiveTracks (cleaned->freq);
        st.totalMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        res->modelId = cfg.id;
        res->params = v;
        res->warnings = ConstraintSolver::softWarnings (sch, v, { fs, (int) x.size() });
        if (f0)
        {
            int voiced = 0;
            for (double f : f0->f0) voiced += f > 0;
            if (voiced == 0) res->warnings.push_back ({ "minf0", "no f0 found in [minf0, maxf0]: no harmonics" });
        }
        return res;
    }

private:
    Config cfg;
    uint64_t cleanKey = 0;
};

} // namespace

std::unique_ptr<IModel> createSinusoidalModel (const std::string& id)
{
    Config c;
    c.id = id;
    if (id == "sine")      c = { id, "Sine", "bendir.wav", false, Rest::none, sineSchema (false) };
    else if (id == "spr")  c = { id, "SPR", "bendir.wav", false, Rest::residual, sineSchema (false) };
    else if (id == "sps")  c = { id, "SPS", "bendir.wav", false, Rest::stochastic, sineSchema (true) };
    else if (id == "harmonic") c = { id, "Harmonic", "vignesh.wav", true, Rest::none, harmonicSchema ("blackman", 1201, 2048, -90, 0.1, 130, 300, 7, false, false) };
    else if (id == "hpr")  c = { id, "HPR", "sax-phrase-short.wav", true, Rest::residual, harmonicSchema ("blackman", 601, 1024, -100, 0.1, 350, 700, 5, false, false) };
    else if (id == "hps")  c = { id, "HPS", "sax-phrase-short.wav", true, Rest::stochastic, harmonicSchema ("blackman", 601, 1024, -100, 0.1, 350, 700, 5, true, true) };
    else return nullptr;
    return std::make_unique<SinusoidalModel> (std::move (c));
}

} // namespace sms::models
