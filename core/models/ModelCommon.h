#pragma once
// Shared helpers for the model implementations.
#include "IModel.h"
#include "../dsp/Windows.h"
#include "../sms/SineModel.h"
#include <stdexcept>

namespace sms::models {

// Parameter specs shared by several models (labels as in the sms-tools GUI)
ParamSpec windowSpec (const std::string& def);
ParamSpec mSpec (int def, bool odd);
ParamSpec nSpec (int def, const std::string& label = "FFT size (N) (power of two bigger than M):");
ParamSpec hSpec (int def);
ParamSpec tSpec (int def);
ParamSpec minDurSpec (double def, bool harmonic);
ParamSpec maxnSinesSpec (int def);
ParamSpec freqDevOffsetSpec (int def);
ParamSpec freqDevSlopeSpec (double def);
ParamSpec stocfSpec (double def, const std::string& label);

dsp::WindowType windowParam (const ParameterSchema&, const ParamValues&);
int ip (const ParamValues&, const char* id);    // integer parameter
double dp (const ParamValues&, const char* id); // float parameter

Cancel toCancel (CancelToken&);
inline void checkCancel (CancelToken& c) { if (c.isCancelled()) throw RenderCancelled(); }

// dB matrix -> display spectrogram (max-pooled to <= 2049 bins)
std::shared_ptr<const SpectrogramData> toSpectrogram (const Matrix& mX, double fs, int N, int H,
                                                      double frameOffsetSeconds = 0);
std::shared_ptr<const std::vector<float>> toFloat (const std::vector<double>& v, size_t n);
int maxActiveTracks (const Matrix& tfreq);

// Throws std::runtime_error when the hard constraints are violated (the plugin never
// gets here with bad values; this protects the CLI and future callers).
void validateOrThrow (const ParameterSchema&, const ParamValues&, const ModelInput&);

// Stage helper: returns the cached value or computes, times and stores it.
template <typename T, typename F>
std::shared_ptr<const T> stage (StageCache& cache, RenderStats& stats, CancelToken& cancel,
                                const std::string& name, uint64_t key, F&& compute, bool store = true)
{
    if (auto v = cache.template get<T> (name, key)) { stats.stageMs.push_back ({ name, 0.0 }); return v; }
    std::shared_ptr<const T> v;
    const double ms = timeMs ([&] { v = compute(); });
    checkCancel (cancel); // never store a partial result
    stats.stageMs.push_back ({ name, ms });
    if (store) cache.put<T> (name, key, v);
    return v;
}

std::unique_ptr<IModel> createStftModel();
std::unique_ptr<IModel> createSinusoidalModel (const std::string& id); // sine/harmonic/spr/sps/hpr/hps
std::unique_ptr<IModel> createStochasticModel();

} // namespace sms::models
