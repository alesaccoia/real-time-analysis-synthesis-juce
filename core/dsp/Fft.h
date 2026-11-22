#pragma once
// Thin wrapper over pocketfft (the same FFT library scipy.fft uses), so the
// results match scipy as closely as possible. Normalisation follows scipy's
// default "backward" convention: forward unscaled, inverse scaled by 1/N.
#include <complex>
#include <vector>

namespace sms::fft {

using cplx = std::complex<double>;

// scipy.fft.rfft: N real -> N/2+1 complex
void rfft (const double* in, int N, cplx* out);
// scipy.fft.irfft: N/2+1 complex -> N real
void irfft (const cplx* in, int N, double* out);
// scipy.fft.fft / ifft on complex data (any N)
void fft  (const cplx* in, int N, cplx* out);
void ifft (const cplx* in, int N, cplx* out);
// Real-input full complex FFT (scipy.fft.fft on real input)
void fftReal (const double* in, int N, cplx* out);

} // namespace sms::fft
