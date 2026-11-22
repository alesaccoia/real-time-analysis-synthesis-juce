#include "Dft.h"
#include <cmath>
#include <cfloat>
#include <algorithm>
#include "../dsp/Parallel.h"

namespace sms {

static const double kPi = 3.14159265358979323846;

// numpy's pairwise summation (pairwise_sum in loops_utils.h), unroll 8, block 128
static double pairwiseSum (const double* a, int n)
{
    if (n < 8)
    {
        double res = 0.0;
        for (int i = 0; i < n; ++i) res += a[i];
        return res;
    }
    if (n <= 128)
    {
        double r[8];
        for (int k = 0; k < 8; ++k) r[k] = a[k];
        int i = 8;
        for (; i < n - (n % 8); i += 8)
            for (int k = 0; k < 8; ++k) r[k] += a[i + k];
        double res = ((r[0] + r[1]) + (r[2] + r[3])) + ((r[4] + r[5]) + (r[6] + r[7]));
        for (; i < n; ++i) res += a[i];
        return res;
    }
    int n2 = n / 2;
    n2 -= n2 % 8;
    return pairwiseSum (a, n2) + pairwiseSum (a + n2, n - n2);
}

double sumNumpy (const double* x, int n) { return pairwiseSum (x, n); }

// numpy.mod for floats (result has the sign of the divisor)
static double npMod (double a, double b)
{
    double m = std::fmod (a, b);
    if (m != 0.0 && ((b < 0) != (m < 0))) m += b;
    return m;
}

// numpy.unwrap(p) with discont = pi, period = 2*pi
void unwrapPhase (double* p, int n)
{
    double cum = 0.0;
    double prev = p[0];
    for (int i = 1; i < n; ++i)
    {
        const double cur = p[i];
        const double dd = cur - prev;
        if (std::fabs (dd) >= kPi) // otherwise numpy's correction is exactly 0
        {
            double ddmod = npMod (dd + kPi, 2.0 * kPi) - kPi;
            if (ddmod == -kPi && dd > 0) ddmod = kPi;
            cum += ddmod - dd;
        }
        prev = cur;
        p[i] = cur + cum;
    }
}

DftAnalyzer::DftAnalyzer (const std::vector<double>& wIn, int N_)
    : M ((int) wIn.size()), N (N_), hN (N_ / 2 + 1), w (wIn), buf ((size_t) N_), X ((size_t) (N_ / 2 + 1))
{
    const double s = sumNumpy (w.data(), M);
    for (auto& v : w) v /= s;
}

// sms-tools: dftModel.py::dftAnal
void DftAnalyzer::analyze (const double* x, double* mX, double* pX)
{
    const int hM1 = (M + 1) / 2, hM2 = M / 2;
    std::fill (buf.begin(), buf.end(), 0.0);
    for (int i = 0; i < hM1; ++i) buf[(size_t) i] = x[hM2 + i] * w[(size_t) (hM2 + i)];
    for (int i = 0; i < hM2; ++i) buf[(size_t) (N - hM2 + i)] = x[i] * w[(size_t) i];
    fft::rfft (buf.data(), N, X.data());
    const double eps = DBL_EPSILON, tol = 1e-14;
    for (int k = 0; k < hN; ++k)
    {
        double re = X[(size_t) k].real(), im = X[(size_t) k].imag();
        const double a = std::max (std::sqrt (re * re + im * im), eps); // |X| (hypot is much slower)
        mX[k] = 20.0 * std::log10 (a);
        if (pX == nullptr) continue;
        if (std::fabs (re) < tol) re = 0.0;
        if (std::fabs (im) < tol) im = 0.0;
        pX[k] = std::atan2 (im, re);
    }
    if (pX != nullptr) unwrapPhase (pX, hN);
}

// sms-tools: dftModel.py::dftSynth
std::vector<double> dftSynth (const double* mX, const double* pX, int hN, int M)
{
    const int N = (hN - 1) * 2;
    const int hM1 = (M + 1) / 2, hM2 = M / 2;
    std::vector<fft::cplx> Y ((size_t) hN);
    for (int k = 0; k < hN; ++k)
        Y[(size_t) k] = std::pow (10.0, mX[k] / 20.0) * std::exp (fft::cplx (0.0, pX[k]));
    std::vector<double> fb ((size_t) N), y ((size_t) M);
    fft::irfft (Y.data(), N, fb.data());
    for (int i = 0; i < hM2; ++i) y[(size_t) i] = fb[(size_t) (N - hM2 + i)];
    for (int i = 0; i < hM1; ++i) y[(size_t) (hM2 + i)] = fb[(size_t) i];
    return y;
}

// sms-tools: stft.py::stftAnal
void stftAnal (const std::vector<double>& x, const std::vector<double>& wIn, int N, int H,
               Matrix& mX, Matrix& pX)
{
    const int M = (int) wIn.size();
    const int hM1 = (M + 1) / 2, hM2 = M / 2;
    std::vector<double> xp ((size_t) hM2, 0.0);
    xp.insert (xp.end(), x.begin(), x.end());
    xp.insert (xp.end(), (size_t) hM2, 0.0);
    int pin = hM1;
    const int pend = (int) xp.size() - hM1;
    std::vector<double> w = wIn;
    const double s = sumNumpy (w.data(), M);
    for (auto& v : w) v /= s;
    const int hN = N / 2 + 1;
    const int nFrames = pin > pend ? 0 : 1 + (pend - pin) / H;
    mX = Matrix (nFrames, hN);
    pX = Matrix (nFrames, hN);
    dsp::parallelChunks (nFrames, 16, [&] (int, int b, int e) {
        DftAnalyzer dft (w, N);
        for (int f = b; f < e; ++f)
            dft.analyze (xp.data() + pin + f * H - hM1, mX.row (f), pX.row (f));
    });
}

void stftAnalMag (const std::vector<double>& x, const std::vector<double>& wIn, int N, int H, Matrix& mX)
{
    const int M = (int) wIn.size();
    const int hM1 = (M + 1) / 2, hM2 = M / 2;
    std::vector<double> xp ((size_t) hM2, 0.0);
    xp.insert (xp.end(), x.begin(), x.end());
    xp.insert (xp.end(), (size_t) hM2, 0.0);
    const int pin = hM1;
    const int pend = (int) xp.size() - hM1;
    std::vector<double> w = wIn;
    const double s = sumNumpy (w.data(), M);
    for (auto& v : w) v /= s;
    const int nFrames = pin > pend ? 0 : 1 + (pend - pin) / H;
    mX = Matrix (nFrames, N / 2 + 1);
    dsp::parallelChunks (nFrames, 16, [&] (int, int b, int e) {
        DftAnalyzer dft (w, N);
        for (int f = b; f < e; ++f)
            dft.analyze (xp.data() + pin + f * H - hM1, mX.row (f), nullptr);
    });
}

// sms-tools: stft.py::stftSynth
std::vector<double> stftSynth (const Matrix& mY, const Matrix& pY, int M, int H)
{
    const int hM1 = (M + 1) / 2, hM2 = M / 2;
    const int nFrames = mY.rows;
    std::vector<double> y ((size_t) (nFrames * H + hM1 + hM2), 0.0);
    int pin = hM1;
    for (int i = 0; i < nFrames; ++i, pin += H)
    {
        auto y1 = dftSynth (mY.row (i), pY.row (i), mY.cols, M);
        for (int k = 0; k < M; ++k) y[(size_t) (pin - hM1 + k)] += H * y1[(size_t) k];
    }
    return std::vector<double> (y.begin() + hM2, y.end() - hM1);
}

} // namespace sms
