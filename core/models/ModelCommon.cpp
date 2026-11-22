#include "ModelCommon.h"
#include <algorithm>
#include <cmath>

namespace sms {

const char* componentName (Component c)
{
    switch (c)
    {
        case Component::output:     return "output";
        case Component::sines:      return "sines";
        case Component::residual:   return "residual";
        case Component::stochastic: return "stochastic";
    }
    return "output";
}

std::vector<std::string> modelIds() { return { "stft", "sine", "harmonic", "stochastic", "spr", "sps", "hpr", "hps" }; }

bool isModelImplemented (const std::string& id) { return createModel (id) != nullptr; }

std::unique_ptr<IModel> createModel (const std::string& id)
{
    if (id == "stft") return models::createStftModel();
    if (id == "sine") return models::createSineModel (false);
    if (id == "spr")  return models::createSineModel (true);
    return nullptr;
}

namespace models {

static const std::vector<std::string> kWindows { "rectangular", "hann", "hamming", "blackman", "blackmanharris" };

ParamSpec windowSpec (const std::string& def)
{
    ParamSpec s;
    s.id = "window"; s.label = "Window type:"; s.type = ParamType::Choice; s.choices = kWindows;
    s.def = (double) (std::find (kWindows.begin(), kWindows.end(), def) - kWindows.begin());
    s.hardMin = 0; s.hardMax = (double) kWindows.size() - 1;
    return s;
}

ParamSpec mSpec (int def, bool odd)
{
    ParamSpec s;
    s.id = "M"; s.label = "Window size (M):"; s.unit = "samples"; s.type = ParamType::Int;
    s.def = def; s.hardMin = 3; s.hardMax = odd ? 16383 : 16384; s.step = odd ? 2 : 1;
    s.quant = odd ? Quantizer::Odd : Quantizer::Linear;
    return s;
}

ParamSpec nSpec (int def, const std::string& label)
{
    ParamSpec s;
    s.id = "N"; s.label = label; s.unit = "samples"; s.type = ParamType::Int;
    s.def = def; s.hardMin = 512; s.hardMax = 16384; s.quant = Quantizer::Pow2;
    return s;
}

ParamSpec hSpec (int def)
{
    ParamSpec s;
    s.id = "H"; s.label = "Hop size (H):"; s.unit = "samples"; s.type = ParamType::Int;
    s.def = def; s.hardMin = 1; s.hardMax = 16384;
    return s;
}

ParamSpec tSpec (int def)
{
    ParamSpec s;
    s.id = "t"; s.label = "Magnitude threshold (t) (in dB):"; s.unit = "dB"; s.type = ParamType::Int;
    s.def = def; s.hardMin = -150; s.hardMax = 0;
    return s;
}

ParamSpec minDurSpec (double def, bool harmonic)
{
    ParamSpec s;
    s.id = "minSineDur";
    s.label = harmonic ? "Minimum duration of harmonic tracks:" : "Minimum duration of sinusoidal tracks:";
    s.unit = "s"; s.type = ParamType::Float; s.def = def; s.hardMin = 0; s.hardMax = 1; s.step = 0.001;
    return s;
}

ParamSpec maxnSinesSpec (int def)
{
    ParamSpec s;
    s.id = "maxnSines"; s.label = "Maximum number of parallel sinusoids:"; s.type = ParamType::Int;
    s.def = def; s.hardMin = 1; s.hardMax = 500;
    return s;
}

ParamSpec freqDevOffsetSpec (int def)
{
    ParamSpec s;
    s.id = "freqDevOffset"; s.label = "Max frequency deviation in sinusoidal tracks (at freq 0):"; s.unit = "Hz";
    s.type = ParamType::Int; s.def = def; s.hardMin = 0; s.hardMax = 200;
    return s;
}

ParamSpec freqDevSlopeSpec (double def)
{
    ParamSpec s;
    s.id = "freqDevSlope"; s.label = "Slope of the frequency deviation (as function of freq):";
    s.type = ParamType::Float; s.def = def; s.hardMin = 0; s.hardMax = 0.1; s.step = 0.0001;
    return s;
}

ParamSpec stocfSpec (double def, const std::string& label)
{
    ParamSpec s;
    s.id = "stocf"; s.label = label; s.type = ParamType::Float; s.def = def;
    s.hardMin = 0.001; s.hardMax = 1; s.step = 0.001;
    return s;
}

dsp::WindowType windowParam (const ParameterSchema& schema, const ParamValues& v)
{
    auto* s = schema.find ("window");
    int idx = (int) std::lround (v.at ("window"));
    dsp::WindowType t = dsp::WindowType::hamming;
    if (s && idx >= 0 && idx < (int) s->choices.size()) dsp::windowFromName (s->choices[(size_t) idx], t);
    return t;
}

int ip (const ParamValues& v, const char* id) { return (int) std::lround (v.at (id)); }
double dp (const ParamValues& v, const char* id) { return v.at (id); }

Cancel toCancel (CancelToken& c)
{
    return Cancel { [] (void* p) { return ((CancelToken*) p)->isCancelled(); }, &c };
}

std::shared_ptr<const SpectrogramData> toSpectrogram (const Matrix& mX, double fs, int N, int H, double off)
{
    auto s = std::make_shared<SpectrogramData>();
    const int group = std::max (1, (mX.cols + 2047) / 2048);
    s->frames = mX.rows;
    s->bins = (mX.cols + group - 1) / group;
    s->fs = fs;
    s->hopSeconds = H / fs;
    s->binHz = fs / N * group;
    s->frameOffsetSeconds = off;
    s->db.resize ((size_t) s->frames * (size_t) s->bins);
    for (int f = 0; f < mX.rows; ++f)
    {
        const double* r = mX.row (f);
        float* o = s->db.data() + (size_t) f * (size_t) s->bins;
        for (int b = 0; b < s->bins; ++b)
        {
            double m = -1e9;
            for (int k = b * group; k < std::min (mX.cols, (b + 1) * group); ++k) m = std::max (m, r[k]);
            o[b] = (float) m;
        }
    }
    return s;
}

std::shared_ptr<const std::vector<float>> toFloat (const std::vector<double>& v, size_t n)
{
    auto o = std::make_shared<std::vector<float>> (n, 0.0f);
    for (size_t i = 0; i < std::min (n, v.size()); ++i) (*o)[i] = (float) v[i];
    return o;
}

int maxActiveTracks (const Matrix& tf)
{
    int best = 0;
    for (int f = 0; f < tf.rows; ++f)
    {
        int c = 0;
        for (int k = 0; k < tf.cols; ++k) c += tf.at (f, k) > 0;
        best = std::max (best, c);
    }
    return best;
}

void validateOrThrow (const ParameterSchema& schema, const ParamValues& v, const ModelInput& in)
{
    if (! in.x || in.x->empty()) throw std::runtime_error ("no input sound");
    ConstraintContext ctx { in.fs, (int) in.x->size() };
    auto err = ConstraintSolver::validate (schema, v, ctx);
    if (! err.empty()) throw std::runtime_error (err);
}

} // namespace models
} // namespace sms
