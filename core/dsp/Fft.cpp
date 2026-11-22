#include "Fft.h"
#include "../third_party/pocketfft/pocketfft_hdronly.h"

namespace sms::fft {

void rfft (const double* in, int N, cplx* out)
{
    pocketfft::shape_t shape { (size_t) N };
    pocketfft::stride_t sIn { sizeof (double) }, sOut { sizeof (cplx) };
    pocketfft::r2c (shape, sIn, sOut, 0, pocketfft::FORWARD, in, out, 1.0);
}

void irfft (const cplx* in, int N, double* out)
{
    pocketfft::shape_t shape { (size_t) N };
    pocketfft::stride_t sIn { sizeof (cplx) }, sOut { sizeof (double) };
    pocketfft::c2r (shape, sIn, sOut, 0, pocketfft::BACKWARD, in, out, 1.0 / N);
}

void fft (const cplx* in, int N, cplx* out)
{
    pocketfft::shape_t shape { (size_t) N };
    pocketfft::stride_t s { sizeof (cplx) };
    pocketfft::c2c (shape, s, s, { 0 }, pocketfft::FORWARD, in, out, 1.0);
}

void ifft (const cplx* in, int N, cplx* out)
{
    pocketfft::shape_t shape { (size_t) N };
    pocketfft::stride_t s { sizeof (cplx) };
    pocketfft::c2c (shape, s, s, { 0 }, pocketfft::BACKWARD, in, out, 1.0 / N);
}

void fftReal (const double* in, int N, cplx* out)
{
    // scipy.fft.fft on real input == rfft + Hermitian completion
    const int hN = N / 2 + 1;
    rfft (in, N, out);
    for (int k = hN; k < N; ++k)
        out[k] = std::conj (out[N - k]);
}

} // namespace sms::fft
