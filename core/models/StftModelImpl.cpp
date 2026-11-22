// STFT model: identity/reference layer. sms-tools: interface-models/stft_function.py
#include "ModelCommon.h"
#include "../sms/Dft.h"

namespace sms::models {

namespace {

struct Spectra { Matrix mX, pX; };

class StftModel final : public IModel
{
public:
    StftModel()
        : sch ({ windowSpec ("hamming"), mSpec (1024, false), nSpec (1024), hSpec (512) }) {}

    std::string id() const override { return "stft"; }
    std::string displayName() const override { return "STFT"; }
    std::string defaultSound() const override { return "piano.wav"; }
    const ParameterSchema& schema() const override { return sch; }
    std::vector<Component> components() const override { return { Component::output }; }

    std::shared_ptr<const RenderResult> render (const ModelInput& in, const ParamValues& v, StageCache& cache,
                                                CancelToken& cancel) override
    {
        validateOrThrow (sch, v, in);
        auto res = std::make_shared<RenderResult>();
        const auto t0 = std::chrono::steady_clock::now();
        const auto wt = windowParam (sch, v);
        const int M = ip (v, "M"), N = ip (v, "N"), H = ip (v, "H");
        const auto& x = *in.x;
        const uint64_t kSpec = KeyHasher().add (in.fileId).add ((double) (int) wt).add ((double) M).add ((double) N).add ((double) H).h;

        // sms-tools: stft.py::stftAnal
        auto spec = stage<Spectra> (cache, res->stats, cancel, "stftAnal", kSpec, [&] {
            auto s = std::make_shared<Spectra>();
            stftAnal (x, dsp::getWindow (wt, M), N, H, s->mX, s->pX);
            return s;
        });
        // sms-tools: stft.py::stftSynth
        auto y = stage<std::vector<float>> (cache, res->stats, cancel, "stftSynth", kSpec, [&] {
            return toFloat (stftSynth (spec->mX, spec->pX, M, H), x.size());
        });
        auto inSpec = stage<SpectrogramData> (cache, res->stats, cancel, "inputImage", kSpec, [&] {
            return toSpectrogram (spec->mX, in.fs, N, H);
        });
        auto outSpec = stage<SpectrogramData> (cache, res->stats, cancel, "outputSpec", kSpec, [&] {
            std::vector<double> yd (y->begin(), y->end());
            Matrix mY, pY;
            stftAnal (yd, dsp::getWindow (wt, M), N, H, mY, pY);
            return toSpectrogram (mY, in.fs, N, H);
        });

        res->fs = in.fs; res->H = H; res->numSamples = (int) x.size();
        res->spectrograms["input"] = inSpec;
        res->spectrograms["output"] = outSpec;
        res->defaultBackground = "input";
        res->components[Component::output] = y;
        res->stats.frames = spec->mX.rows;
        res->stats.totalMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        res->modelId = id();
        res->params = v;
        res->warnings = ConstraintSolver::softWarnings (sch, v, { in.fs, (int) x.size() });
        return res;
    }

private:
    ParameterSchema sch;
};

} // namespace

std::unique_ptr<IModel> createStftModel() { return std::make_unique<StftModel>(); }

} // namespace sms::models
