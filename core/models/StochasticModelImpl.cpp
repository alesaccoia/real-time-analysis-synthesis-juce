// Stochastic model. sms-tools: interface-models/stochasticModel_function.py
#include "ModelCommon.h"
#include "../sms/Dft.h"
#include "../sms/StochasticModel.h"
#include <algorithm>

namespace sms::models {

namespace {

struct StocResult { Matrix env, mY; std::vector<double> y; };

class StochasticModel final : public IModel
{
public:
    StochasticModel()
    {
        auto H = hSpec (256);
        auto N = nSpec (512, "FFT size (N):");
        auto stocf = stocfSpec (0.1, "Decimation factor (bigger than 0, max of 1):");
        ParamSpec mel;
        mel.id = "melScale"; mel.label = "Approximation scale (0: linear, 1: mel):"; mel.type = ParamType::Choice;
        mel.choices = { "0: linear", "1: mel" }; mel.def = 1; mel.hardMax = 1;
        ParamSpec norm;
        norm.id = "normalization"; norm.label = "Amplitude normalization (0: no, 1: yes):"; norm.type = ParamType::Choice;
        norm.choices = { "0: no", "1: yes" }; norm.def = 1; norm.hardMax = 1;
        sch = ParameterSchema ({ H, N, stocf, mel, norm });
    }

    std::string id() const override { return "stochastic"; }
    std::string displayName() const override { return "Stochastic"; }
    std::string defaultSound() const override { return "ocean.wav"; }
    const ParameterSchema& schema() const override { return sch; }
    std::vector<Component> components() const override { return { Component::stochastic }; }

    std::shared_ptr<const RenderResult> render (const ModelInput& in, const ParamValues& v, StageCache& cache,
                                                CancelToken& cancel) override
    {
        validateOrThrow (sch, v, in);
        auto res = std::make_shared<RenderResult>();
        auto& st = res->stats;
        const auto t0 = std::chrono::steady_clock::now();
        const int H = ip (v, "H"), N = ip (v, "N");
        const double stocf = dp (v, "stocf");
        const bool mel = ip (v, "melScale") == 1, norm = ip (v, "normalization") == 1;
        const double fs = in.fs;
        const auto& x = *in.x;
        const auto cancelFn = toCancel (cancel);
        const uint64_t kIn = KeyHasher().add (in.fileId).add ((double) N).add ((double) H).h;
        const uint64_t kStoc = KeyHasher().add (kIn).add (stocf).add (mel ? 1.0 : 0.0).h;
        const uint64_t kOut = KeyHasher().add (kStoc).add (norm ? 1.0 : 0.0).h;

        // GUI: STFT.stftAnal(x, hann(N), N, H) for the input spectrogram
        auto inImage = stage<SpectrogramData> (cache, st, cancel, "inputImage", kIn, [&] {
            Matrix mX, pX;
            stftAnal (x, dsp::hannSym (N), N, H, mX, pX);
            return toSpectrogram (mX, fs, N, H);
        });
        // sms-tools: stochasticModel.py::stochasticModelAnal / stochasticModelSynth (fixed seed)
        auto stoc = stage<StocResult> (cache, st, cancel, "stochastic", kStoc, [&] {
            auto r = std::make_shared<StocResult>();
            r->env = stochasticModelAnal (x, H, N, stocf, fs, mel, cancelFn.fn, cancelFn.ctx);
            r->y = stochasticModelSynth (r->env, H, N, fs, mel, fixedSeedRand(), &r->mY);
            return r;
        });
        auto y = stage<std::vector<float>> (cache, st, cancel, "output", kOut, [&] {
            std::vector<double> yy = stoc->y;
            if (norm && ! yy.empty())
            {
                // GUI: y = y * max(x) / max(y)
                const double mx = *std::max_element (x.begin(), x.end());
                const double my = *std::max_element (yy.begin(), yy.end());
                if (my != 0) for (auto& s : yy) s = s * mx / my;
            }
            return toFloat (yy, x.size());
        });
        auto outImage = stage<SpectrogramData> (cache, st, cancel, "outputImage", kOut, [&] {
            std::vector<double> yd (y->begin(), y->end());
            Matrix mX, pX;
            stftAnal (yd, dsp::hannSym (N), N, H, mX, pX);
            return toSpectrogram (mX, fs, N, H);
        });
        auto envImage = stage<SpectrogramData> (cache, st, cancel, "envImage", kStoc, [&] {
            return toSpectrogram (stoc->mY, fs, N, H);
        });

        res->fs = fs; res->H = H; res->numSamples = (int) x.size();
        res->spectrograms["input"] = inImage;
        res->spectrograms["output"] = outImage;
        res->spectrograms["stochastic"] = envImage;
        res->defaultBackground = "input";
        res->components[Component::stochastic] = y;
        res->components[Component::output] = y;
        st.frames = stoc->env.rows;
        st.totalMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        res->modelId = id();
        res->params = v;
        res->warnings = ConstraintSolver::softWarnings (sch, v, { fs, (int) x.size() });
        return res;
    }

private:
    ParameterSchema sch;
};

} // namespace

std::unique_ptr<IModel> createStochasticModel() { return std::make_unique<StochasticModel>(); }

} // namespace sms::models
