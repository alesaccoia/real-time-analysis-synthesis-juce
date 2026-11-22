#pragma once
// sms-tools: dftModel.py / stft.py
#include "../dsp/Fft.h"
#include "../dsp/Matrix.h"
#include <vector>

namespace sms {

double sumNumpy (const double* x, int n); // numpy pairwise sum (np.sum)
void unwrapPhase (double* p, int n);      // numpy.unwrap (period 2*pi)

// Analysis of one frame with zero-phase buffering.
// sms-tools: dftModel.py::dftAnal
// The window passed to the constructor is the window the *caller* passes to
// dftAnal; it is normalised (w / sum(w)) here, exactly as dftAnal does.
class DftAnalyzer
{
public:
    DftAnalyzer (const std::vector<double>& w, int N);
    // x: M samples; mX, pX: N/2+1 values each (dB, unwrapped rad). pX may be null
    // (magnitude only, for display spectrograms).
    void analyze (const double* x, double* mX, double* pX);
    int M, N, hN;

private:
    std::vector<double> w, buf;
    std::vector<fft::cplx> X;
};

// sms-tools: dftModel.py::dftSynth -> M samples
std::vector<double> dftSynth (const double* mX, const double* pX, int hN, int M);

// sms-tools: stft.py::stftAnal (w: raw window, normalised inside). Loop: pin <= pend.
void stftAnal (const std::vector<double>& x, const std::vector<double>& w, int N, int H,
               Matrix& mX, Matrix& pX);
// stftAnal magnitudes only (display spectrograms; same frames as stftAnal)
void stftAnalMag (const std::vector<double>& x, const std::vector<double>& w, int N, int H, Matrix& mX);
// sms-tools: stft.py::stftSynth
std::vector<double> stftSynth (const Matrix& mY, const Matrix& pY, int M, int H);

} // namespace sms
