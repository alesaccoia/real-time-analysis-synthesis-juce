// Essentia backend for Sine / SPR / SPS, using Essentia's composite algorithms
// (SprModelAnal + SprModelSynth, SpsModelAnal + SpsModelSynth) frame by frame in standard mode.
// What Essentia does differently from sms-tools (shown to the user, see docs/learning-guide.md):
//  - the analysis window is fixed (blackmanharris92) and the frame size is the FFT size N (no M);
//  - SprModelAnal/SpsModelAnal do not forward magnitudeThreshold, so t is fixed at -74 dB;
//  - there is no minSineDur in Essentia: we apply sms-tools' cleaningSineTracks between analysis
//    and synthesis (all frames are analysed first);
//  - the residual/stochastic part is computed inside the analysis from the uncleaned peaks.
#include "EssentiaModels.h"
#include "models/ModelCommon.h"
#include "sms/Dft.h"
#include "sms/SineModel.h"
#include "sms/SprModel.h"
#include <essentia/algorithmfactory.h>
#include <essentia/essentia.h>
#include <mutex>

namespace sms::essentia_backend {

namespace {

using essentia::Real;
using essentia::standard::Algorithm;
using essentia::standard::AlgorithmFactory;

void ensureInit()
{
    static std::once_flag f;
    std::call_once (f, [] { if (! essentia::isInitialized()) essentia::init(); });
}

struct Frames { Matrix freq, mag, phase; std::vector<std::vector<Real>> extra; }; // extra: res (hop) or stocenv

class EssentiaModel final : public IModel
{
public:
    explicit EssentiaModel (const std::string& id_) : mid (id_), base (sms::createModel (id_)) {}

    std::string id() const override { return "essentia:" + mid; }
    std::string displayName() const override { return base->displayName() + " (Essentia)"; }
    std::string defaultSound() const override { return base->defaultSound(); }
    const ParameterSchema& schema() const override { return base->schema(); }
    std::vector<Component> components() const override { return base->components(); }

    std::shared_ptr<const RenderResult> render (const ModelInput& in, const ParamValues& v, StageCache& cache,
                                                CancelToken& cancel) override
    {
        ensureInit();
        const auto& sch = schema();
        models::validateOrThrow (sch, v, in);
        auto res = std::make_shared<RenderResult>();
        auto& st = res->stats;
        const auto t0 = std::chrono::steady_clock::now();
        const int N = models::ip (v, "N"), maxnSines = models::ip (v, "maxnSines"), M = models::ip (v, "M");
        const double devOff = models::dp (v, "freqDevOffset"), devSlope = models::dp (v, "freqDevSlope");
        const double minSineDur = models::dp (v, "minSineDur");
        const bool sps = mid == "sps";
        const double stocf = sps ? models::dp (v, "stocf") : 0.2;
        const int H = kSineH;
        const int Ns = std::min (N / 4, 4 * H); // as in Essentia's own tests / SprModelAnal
        const double fs = in.fs;
        const auto& x = *in.x;
        const auto wt = models::windowParam (sch, v);

        const uint64_t kAnal = KeyHasher().add (in.fileId).add ((double) N).add ((double) maxnSines).add (devOff).add (devSlope).add (stocf).add (sps ? 1.0 : 0.0).h;
        const uint64_t kClean = KeyHasher().add (kAnal).add (minSineDur).h;
        const uint64_t kImage = KeyHasher().add (in.fileId).add ((double) (int) wt).add ((double) M).add ((double) N).h;

        // analysis: FrameCutter(startFromZero=false) semantics -> frame f centred on sample f*H
        auto frames = models::stage<Frames> (cache, st, cancel, "essentiaAnal", kAnal, [&] {
            auto fr = std::make_shared<Frames>();
            std::unique_ptr<Algorithm> anal (sps
                ? AlgorithmFactory::create ("SpsModelAnal", "sampleRate", (Real) fs, "hopSize", H, "fftSize", N,
                                            "maxnSines", maxnSines, "freqDevOffset", (int) devOff, "freqDevSlope", (Real) devSlope, "stocf", (Real) stocf)
                : AlgorithmFactory::create ("SprModelAnal", "sampleRate", (Real) fs, "hopSize", H, "fftSize", N,
                                            "maxnSines", maxnSines, "freqDevOffset", (int) devOff, "freqDevSlope", (Real) devSlope));
            std::vector<Real> xs ((size_t) (N / 2), 0.0f);
            for (double s : x) xs.push_back ((Real) s);
            xs.resize (xs.size() + (size_t) N, 0.0f); // N/2 tail (FrameCutter) + N/2 (Essentia's test does this too)
            const int nFrames = (int) ((x.size() + (size_t) N / 2) / (size_t) H) + 1;
            fr->freq = Matrix (nFrames, maxnSines); fr->mag = fr->freq; fr->phase = fr->freq;
            std::vector<Real> frame ((size_t) N), f, m, p, extra;
            anal->input ("frame").set (frame);
            anal->output ("frequencies").set (f);
            anal->output ("magnitudes").set (m);
            anal->output ("phases").set (p);
            anal->output (sps ? "stocenv" : "res").set (extra);
            for (int k = 0; k < nFrames; ++k)
            {
                if ((k & 31) == 0 && cancel.isCancelled()) break;
                const size_t start = (size_t) k * (size_t) H;
                if (start + (size_t) N > xs.size()) { fr->freq.rows = fr->mag.rows = fr->phase.rows = k; break; }
                std::copy (xs.begin() + (long) start, xs.begin() + (long) (start + (size_t) N), frame.begin());
                anal->compute();
                for (size_t i = 0; i < std::min (f.size(), (size_t) maxnSines); ++i)
                {
                    fr->freq.at (k, (int) i) = f[i];
                    fr->mag.at (k, (int) i) = m[i];
                    fr->phase.at (k, (int) i) = p[i];
                }
                fr->extra.push_back (extra);
            }
            const int rows = fr->freq.rows;
            for (auto* mm : { &fr->freq, &fr->mag, &fr->phase }) mm->data.resize ((size_t) rows * (size_t) maxnSines);
            return fr;
        });
        // sms-tools: sineModel.py::cleaningSineTracks (Essentia has no minSineDur)
        auto cleaned = models::stage<Frames> (cache, st, cancel, "cleaned", kClean, [&] {
            auto c = std::make_shared<Frames> (*frames);
            cleaningSineTracks (c->freq, minTrackFrames (fs, minSineDur, H));
            return c;
        });

        struct Synth { std::vector<double> sines, rest; };
        auto synth = models::stage<Synth> (cache, st, cancel, "essentiaSynth", kClean, [&] {
            auto s = std::make_shared<Synth>();
            std::unique_ptr<Algorithm> syn (sps
                ? AlgorithmFactory::create ("SpsModelSynth", "sampleRate", (Real) fs, "fftSize", Ns, "hopSize", H, "stocf", (Real) stocf)
                : AlgorithmFactory::create ("SprModelSynth", "sampleRate", (Real) fs, "fftSize", Ns, "hopSize", H));
            std::vector<Real> f, m, p, extra, outF, outS, outR;
            syn->input ("frequencies").set (f);
            syn->input ("magnitudes").set (m);
            syn->input ("phases").set (p);
            syn->input (sps ? "stocenv" : "res").set (extra);
            syn->output ("frame").set (outF);
            syn->output ("sineframe").set (outS);
            syn->output (sps ? "stocframe" : "resframe").set (outR);
            for (int k = 0; k < cleaned->freq.rows; ++k)
            {
                if ((k & 31) == 0 && cancel.isCancelled()) break;
                f.clear(); m.clear(); p.clear();
                for (int i = 0; i < cleaned->freq.cols; ++i)
                    if (cleaned->freq.at (k, i) > 0)
                    {
                        f.push_back ((Real) cleaned->freq.at (k, i));
                        m.push_back ((Real) cleaned->mag.at (k, i));
                        p.push_back ((Real) cleaned->phase.at (k, i));
                    }
                extra = cleaned->extra[(size_t) k];
                syn->compute();
                for (Real r : outS) s->sines.push_back (r);
                for (Real r : outR) s->rest.push_back (r);
            }
            // Essentia's streaming tests drop the first 2*hop output samples to align with the input
            const size_t lag = 2 * (size_t) H;
            for (auto* b : { &s->sines, &s->rest })
                b->erase (b->begin(), b->begin() + (long) std::min (lag, b->size()));
            return s;
        });

        auto inputImage = models::stage<SpectrogramData> (cache, st, cancel, "inputImage", kImage, [&] {
            Matrix mX;
            stftAnalMag (x, dsp::getWindow (wt, M), N, H, mX);
            return models::toSpectrogram (mX, fs, N, H);
        });

        res->fs = fs; res->H = H; res->numSamples = (int) x.size();
        res->trackFreq = std::shared_ptr<const Matrix> (cleaned, &cleaned->freq);
        res->trackMag = std::shared_ptr<const Matrix> (cleaned, &cleaned->mag);
        res->spectrograms["input"] = inputImage;
        res->defaultBackground = "input";
        auto sines = models::toFloat (synth->sines, x.size());
        auto out = std::make_shared<std::vector<float>> (*sines);
        res->components[Component::sines] = sines;
        if (mid != "sine")
        {
            auto rest = models::toFloat (synth->rest, x.size());
            for (size_t i = 0; i < x.size(); ++i) (*out)[i] += (*rest)[i];
            res->components[sps ? Component::stochastic : Component::residual] = rest;
            if (! sps)
            {
                auto img = models::stage<SpectrogramData> (cache, st, cancel, "residualImage", KeyHasher().add (kClean).add (kImage).h, [&] {
                    Matrix mX;
                    stftAnalMag (synth->rest, dsp::getWindow (wt, M), N, H, mX);
                    return models::toSpectrogram (mX, fs, N, H);
                });
                res->spectrograms["residual"] = img;
                res->defaultBackground = "residual";
            }
            else if (! cleaned->extra.empty() && ! cleaned->extra[0].empty())
            {
                // Essentia's stochastic envelope (dB, linear frequency up to fs/2)
                const int envSize = (int) cleaned->extra[0].size();
                Matrix env ((int) cleaned->extra.size(), envSize);
                for (int k = 0; k < env.rows; ++k)
                    for (int i = 0; i < envSize && i < (int) cleaned->extra[(size_t) k].size(); ++i) env.at (k, i) = cleaned->extra[(size_t) k][(size_t) i];
                res->spectrograms["stochastic"] = models::toSpectrogram (env, fs, 2 * envSize, H);
                res->defaultBackground = "stochastic";
            }
        }
        res->components[Component::output] = out;
        st.frames = cleaned->freq.rows;
        st.maxActiveTracks = models::maxActiveTracks (cleaned->freq);
        st.totalMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        res->modelId = id();
        res->params = v;
        res->warnings = ConstraintSolver::softWarnings (sch, v, { fs, (int) x.size() });
        res->warnings.push_back ({ "window", ignoredParamsNote() });
        return res;
    }

private:
    std::string mid;
    std::unique_ptr<IModel> base;
};

} // namespace

bool supports (const std::string& id) { return id == "sine" || id == "spr" || id == "sps"; }

std::unique_ptr<IModel> createModel (const std::string& id)
{
    if (! supports (id)) return nullptr;
    return std::make_unique<EssentiaModel> (id);
}

std::string ignoredParamsNote()
{
    return "Essentia backend: window fixed (blackmanharris92), frame = N (M unused), t fixed at -74 dB";
}

} // namespace sms::essentia_backend
