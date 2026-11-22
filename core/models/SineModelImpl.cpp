// Sine and SPR models. sms-tools: interface-models/sineModel_function.py, sprModel_function.py
#include "ModelCommon.h"
#include "../sms/Dft.h"
#include "../sms/SprModel.h"
#include "../sms/UtilFunctions.h"

namespace sms::models {

namespace {

struct Spectra { Matrix mX, pX; };
struct PeakList { std::vector<Peaks> frames; };
// cache the analysis spectra only below this many values per matrix (memory guard)
constexpr size_t kMaxCachedSpectraValues = 4u << 20;

class SineSprModel final : public IModel
{
public:
    explicit SineSprModel (bool residual)
        : withResidual (residual),
          sch ({ windowSpec ("hamming"), mSpec (2001, true), nSpec (2048), tSpec (-80), minDurSpec (0.02, false),
                 maxnSinesSpec (150), freqDevOffsetSpec (10), freqDevSlopeSpec (0.001) }) {}

    std::string id() const override { return withResidual ? "spr" : "sine"; }
    std::string displayName() const override { return withResidual ? "SPR" : "Sine"; }
    std::string defaultSound() const override { return "bendir.wav"; }
    const ParameterSchema& schema() const override { return sch; }
    std::vector<Component> components() const override
    {
        if (withResidual) return { Component::sines, Component::residual };
        return { Component::sines };
    }

    std::shared_ptr<const RenderResult> render (const ModelInput& in, const ParamValues& v, StageCache& cache,
                                                CancelToken& cancel) override
    {
        validateOrThrow (sch, v, in);
        auto res = std::make_shared<RenderResult>();
        auto& st = res->stats;
        const auto t0 = std::chrono::steady_clock::now();
        const auto wt = windowParam (sch, v);
        const int M = ip (v, "M"), N = ip (v, "N"), t = ip (v, "t"), maxnSines = ip (v, "maxnSines");
        const double minSineDur = dp (v, "minSineDur"), devOff = dp (v, "freqDevOffset"), devSlope = dp (v, "freqDevSlope");
        const int H = kSineH, Ns = kSineNs;
        const double fs = in.fs;
        const auto& x = *in.x;
        const auto cancelFn = toCancel (cancel);
        const auto w = dsp::getWindow (wt, M);

        // stage keys: each depends only on its own parameters + the previous stage
        const uint64_t kSpectra = KeyHasher().add (in.fileId).add ((double) (int) wt).add ((double) M).add ((double) N).h;
        const uint64_t kPeaks = KeyHasher().add (kSpectra).add ((double) t).h;
        const uint64_t kTracks = KeyHasher().add (kPeaks).add ((double) maxnSines).add (devOff).add (devSlope).h;
        const uint64_t kClean = KeyHasher().add (kTracks).add (minSineDur).h;

        std::shared_ptr<const Spectra> spectra;
        auto getSpectra = [&] {
            if (! spectra)
                spectra = stage<Spectra> (cache, st, cancel, "spectra", kSpectra, [&] {
                    auto s = std::make_shared<Spectra>();
                    // sms-tools: sineModel.py::sineModelAnal (dftAnal loop, pin < pend)
                    analysisSpectra (x, w, N, H, false, s->mX, s->pX, cancelFn);
                    return s;
                }, (size_t) (x.size() / H + 1) * (size_t) (N / 2 + 1) <= kMaxCachedSpectraValues);
            return spectra;
        };

        auto inputImage = cache.get<SpectrogramData> ("inputImage", kSpectra);
        if (! inputImage)
            inputImage = stage<SpectrogramData> (cache, st, cancel, "inputImage", kSpectra, [&] {
                return toSpectrogram (getSpectra()->mX, fs, N, H);
            });

        // sms-tools: utilFunctions.py::peakDetection + peakInterp
        auto peaks = stage<PeakList> (cache, st, cancel, "peaks", kPeaks, [&] {
            auto p = std::make_shared<PeakList>();
            auto s = getSpectra();
            p->frames = detectPeaks (s->mX, s->pX, fs, N, t, cancelFn);
            return p;
        });
        // sms-tools: sineModel.py::sineTracking (loop of sineModelAnal)
        auto tracks = stage<Tracks> (cache, st, cancel, "tracks", kTracks, [&] {
            return std::make_shared<Tracks> (trackSines (peaks->frames, maxnSines, devOff, devSlope, cancelFn));
        });
        // sms-tools: sineModel.py::cleaningSineTracks
        auto cleaned = stage<Tracks> (cache, st, cancel, "cleaned", kClean, [&] {
            auto c = std::make_shared<Tracks> (*tracks);
            cleaningSineTracks (c->freq, minTrackFrames (fs, minSineDur, H));
            return c;
        });
        // sms-tools: sineModel.py::sineModelSynth
        auto sines = stage<std::vector<float>> (cache, st, cancel, "sineSynth", kClean, [&] {
            return toFloat (sineModelSynth (cleaned->freq, cleaned->mag, cleaned->phase, Ns, H, fs, cancelFn), x.size());
        });

        res->fs = fs; res->H = H; res->numSamples = (int) x.size();
        res->trackFreq = std::shared_ptr<const Matrix> (cleaned, &cleaned->freq);
        res->trackMag = std::shared_ptr<const Matrix> (cleaned, &cleaned->mag);
        res->spectrograms["input"] = inputImage;
        res->components[Component::sines] = sines;
        res->defaultBackground = "input";

        if (withResidual)
        {
            // sms-tools: utilFunctions.py::sineSubtraction (Ns = 512)
            auto resid = stage<std::vector<double>> (cache, st, cancel, "residual", kClean, [&] {
                return std::make_shared<std::vector<double>> (sineSubtraction (x, Ns, H, cleaned->freq, cleaned->mag, cleaned->phase, fs));
            });
            // sms-tools GUI: STFT.stftAnal(xr, w, N, H) for the residual spectrogram
            const uint64_t kResSpec = KeyHasher().add (kClean).add (kSpectra).h;
            auto resImage = stage<SpectrogramData> (cache, st, cancel, "residualImage", kResSpec, [&] {
                Matrix mXr, pXr;
                stftAnal (*resid, w, N, H, mXr, pXr);
                return toSpectrogram (mXr, fs, N, H);
            });
            auto xr = toFloat (*resid, x.size());
            auto out = std::make_shared<std::vector<float>> (x.size());
            for (size_t i = 0; i < x.size(); ++i) (*out)[i] = (*sines)[i] + (*xr)[i]; // sprModelSynth: y = ys + xr
            res->components[Component::residual] = xr;
            res->components[Component::output] = out;
            res->spectrograms["residual"] = resImage;
            res->defaultBackground = "residual";
        }
        else
            res->components[Component::output] = sines;

        st.frames = cleaned->freq.rows;
        st.maxActiveTracks = maxActiveTracks (cleaned->freq);
        st.totalMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        res->modelId = id();
        res->params = v;
        res->warnings = ConstraintSolver::softWarnings (sch, v, { fs, (int) x.size() });
        return res;
    }

private:
    bool withResidual;
    ParameterSchema sch;
};

} // namespace

std::unique_ptr<IModel> createSineModel (bool withResidual) { return std::make_unique<SineSprModel> (withResidual); }

} // namespace sms::models
