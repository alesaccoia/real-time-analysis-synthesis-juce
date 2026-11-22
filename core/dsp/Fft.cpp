#include "Fft.h"
#include "../third_party/pocketfft/pocketfft_hdronly.h"
#include <map>
#include <memory>
#include <vector>

namespace sms::fft {

using pocketfft::detail::pocketfft_c;
using pocketfft::detail::pocketfft_r;
using pocketfft::detail::cmplx;

// Plans are cached per thread and size (creating a plan costs more than executing it).
static pocketfft_r<double>& rplan (int N)
{
    thread_local std::map<int, std::unique_ptr<pocketfft_r<double>>> cache;
    auto& p = cache[N];
    if (! p) p = std::make_unique<pocketfft_r<double>> ((size_t) N);
    return *p;
}

static pocketfft_c<double>& cplan (int N)
{
    thread_local std::map<int, std::unique_ptr<pocketfft_c<double>>> cache;
    auto& p = cache[N];
    if (! p) p = std::make_unique<pocketfft_c<double>> ((size_t) N);
    return *p;
}

static std::vector<double>& scratch (size_t n)
{
    thread_local std::vector<double> s;
    if (s.size() < n) s.resize (n);
    return s;
}

void rfft (const double* in, int N, cplx* out)
{
    auto& s = scratch ((size_t) N);
    std::copy (in, in + N, s.begin());
    rplan (N).exec (s.data(), 1.0, true); // FFTPACK half-complex order: r0 r1 i1 r2 i2 ...
    out[0] = cplx (s[0], 0.0);
    int k = 1;
    for (; 2 * k < N; ++k) out[k] = cplx (s[(size_t) (2 * k - 1)], s[(size_t) (2 * k)]);
    if (N % 2 == 0) out[N / 2] = cplx (s[(size_t) (N - 1)], 0.0);
}

void irfft (const cplx* in, int N, double* out)
{
    out[0] = in[0].real();
    int k = 1;
    for (; 2 * k < N; ++k) { out[2 * k - 1] = in[k].real(); out[2 * k] = in[k].imag(); }
    if (N % 2 == 0) out[N - 1] = in[N / 2].real();
    rplan (N).exec (out, 1.0 / N, false);
}

void fft (const cplx* in, int N, cplx* out)
{
    if (out != in) std::copy (in, in + N, out);
    cplan (N).exec (reinterpret_cast<cmplx<double>*> (out), 1.0, true);
}

void ifft (const cplx* in, int N, cplx* out)
{
    if (out != in) std::copy (in, in + N, out);
    cplan (N).exec (reinterpret_cast<cmplx<double>*> (out), 1.0 / N, false);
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
