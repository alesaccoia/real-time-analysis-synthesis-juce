#pragma once
// sms-tools: stochasticModel.py, spsModel.py, hpsModel.py (stochastic part)
#include "../dsp/Matrix.h"
#include <cstdint>
#include <functional>
#include <vector>

namespace sms {

// Uniform [0,1) random numbers for the synthesis phases (np.random.rand).
// The plugin uses a fixed-seed generator (deterministic); tests can inject the
// exact numbers numpy produced.
using RandFn = std::function<double()>;
RandFn fixedSeedRand (uint64_t seed = 0x5EED);

// sms-tools: stochasticModel.py::stochasticModelAnal -> frames x int(stocf*(N/2+1))
// fs is used for the mel mapping (see docs/deviations.md: sps/hps pass the real fs).
Matrix stochasticModelAnal (const std::vector<double>& x, int H, int N, double stocf, double fs = 44100,
                            bool melScale = true, bool (*cancel) (void*) = nullptr, void* cancelCtx = nullptr);

// sms-tools: stochasticModel.py::stochasticModelSynth. If mYOut is given it receives the
// per-frame synthesis magnitude (dB, N/2+1 bins) for display.
std::vector<double> stochasticModelSynth (const Matrix& stocEnv, int H, int N, double fs, bool melScale,
                                          RandFn rand, Matrix* mYOut = nullptr);

// sms-tools: utilFunctions.py::stochasticResidualAnal
Matrix stochasticResidualAnal (const std::vector<double>& x, int N, int H, const Matrix& sfreq, const Matrix& smag,
                               const Matrix& sphase, double fs, double stocf);

} // namespace sms
