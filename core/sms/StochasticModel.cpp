#include "StochasticModel.h"
#include "UtilFunctions.h"
#include "Dft.h"
#include "../dsp/Fft.h"
#include "../dsp/Resample.h"
#include "../dsp/Windows.h"
#include <cmath>
#include "../dsp/Parallel.h"
#include <random>
#include <stdexcept>

namespace sms {

static const double kPi = 3.14159265358979323846;

RandFn fixedSeedRand (uint64_t seed)
{
    auto gen = std::make_shared<std::mt19937_64> (seed);
    return [gen] { return std::uniform_real_distribution<double> (0.0, 1.0) (*gen); };
}

// sms-tools: stochasticModel.py::hertz_to_mel
static double hz2mel (double f) { return 2595.0 * std::log10 (1.0 + f / 700.0); }

// sms-tools: stochasticModel.py::_mel_grids
static void melGrids (int hN, double fs, int N, std::vector<double>& binMel, std::vector<double>& uniMel)
{
    binMel.resize ((size_t) hN);
    for (int k = 0; k < hN; ++k) binMel[(size_t) k] = hz2mel (k * fs / (double) N);
    uniMel.resize ((size_t) hN);
    const double a = binMel[0], b = binMel[(size_t) hN - 1];
    const double step = (b - a) / (double) (hN - 1); // numpy.linspace
    for (int i = 0; i < hN; ++i) uniMel[(size_t) i] = (double) i * step + a;
    uniMel[(size_t) hN - 1] = b;
}

// sms-tools: stochasticModel.py::stochasticModelAnal (+ _analyze_frame_to_env)
Matrix stochasticModelAnal (const std::vector<double>& xIn, int H, int N, double stocf, double fs, bool melScale,
                            bool (*cancel) (void*), void* ctx)
{
    const int hN = N / 2 + 1, no2 = N / 2;
    if (hN * stocf < 3 || stocf > 1 || H <= 0 || N <= 0 || (N & (N - 1)) != 0)
        throw std::runtime_error ("invalid stochastic parameters");
    std::vector<double> x ((size_t) no2, 0.0);
    x.insert (x.end(), xIn.begin(), xIn.end());
    x.insert (x.end(), (size_t) no2, 0.0);
    int pin = no2;
    const int pend = (int) x.size() - no2;
    std::vector<double> binMel, uniMel;
    if (melScale) melGrids (hN, fs, N, binMel, uniMel);
    const int envSize = (int) (stocf * hN);
    const auto w = dsp::hannSym (N);
    int nFrames = 0;
    for (int p = pin; p <= pend; p += H) ++nFrames;
    Matrix env (nFrames, envSize);
    dsp::parallelChunks (nFrames, 32, [&] (int, int b, int e) {
    std::vector<double> xw ((size_t) N), mX ((size_t) hN), tmp ((size_t) hN);
    std::vector<fft::cplx> X ((size_t) hN);
    for (int f = b; f < e; ++f)
    {
        if (cancel && (f & 31) == 0 && cancel (ctx)) return;
        const int p0 = pin + f * H;
        for (int i = 0; i < N; ++i) xw[(size_t) i] = x[(size_t) (p0 - no2 + i)] * w[(size_t) i];
        fft::rfft (xw.data(), N, X.data());
        for (int k = 0; k < hN; ++k)
        {
            const double a = std::abs (X[(size_t) k]);
            mX[(size_t) k] = std::max (-200.0, 20.0 * std::log10 (a)); // log10(0) = -inf -> clipped
        }
        std::vector<double> e;
        if (melScale)
        {
            dsp::CubicSplineNaK spl (binMel.data(), mX.data(), hN);
            spl.eval (uniMel.data(), hN, tmp.data());
            e = dsp::resampleFft (tmp.data(), hN, envSize);
        }
        else
            e = dsp::resampleFft (mX.data(), hN, envSize);
        std::copy (e.begin(), e.end(), env.row (f));
    }
    });
    return env;
}

// sms-tools: stochasticModel.py::stochasticModelSynth (+ _synthesize_env_to_magnitude, _build_random_phase_spectrum)
std::vector<double> stochasticModelSynth (const Matrix& stocEnv, int H, int N, double fs, bool melScale,
                                          RandFn rand, Matrix* mYOut)
{
    const int hN = N / 2 + 1, no2 = N / 2;
    const int L = stocEnv.rows;
    // sms-tools allocates H*(L+3) samples, which overflows (crashes) when N > 4H; we size the
    // buffer for both cases and trim exactly like the original (no2 at each end).
    std::vector<double> y ((size_t) std::max (H * (L + 3), (L - 1) * H + N), 0.0);
    auto ws = dsp::hannSym (N);
    for (auto& v : ws) v *= 2.0;
    std::vector<double> binMel, uniMel;
    if (melScale) melGrids (hN, fs, N, binMel, uniMel);
    if (mYOut) *mYOut = Matrix (L, hN);
    // the random phases are drawn sequentially (same order as numpy), the frames then run in parallel
    Matrix rnd (L, hN);
    for (auto& r : rnd.data) r = rand();
    std::vector<std::vector<double>> part ((size_t) dsp::numWorkers());
    const int used = dsp::parallelChunks (L, 32, [&] (int c, int b, int e) {
    auto& yc = part[(size_t) c];
    yc.assign (y.size(), 0.0);
    std::vector<fft::cplx> Y ((size_t) N), yt ((size_t) N);
    std::vector<double> pY ((size_t) hN), mY ((size_t) hN);
    for (int idx = b; idx < e; ++idx)
    {
        const int pout = idx * H;
        auto r = dsp::resampleFft (stocEnv.row (idx), stocEnv.cols, hN);
        if (melScale)
        {
            dsp::CubicSplineNaK spl (uniMel.data(), r.data(), hN);
            spl.eval (binMel.data(), hN, mY.data());
        }
        else
            std::copy (r.begin(), r.end(), mY.begin());
        if (mYOut) std::copy (mY.begin(), mY.end(), mYOut->row (idx));
        for (int k = 0; k < hN; ++k) pY[(size_t) k] = 2 * kPi * rnd.at (idx, k);
        for (int k = 0; k < hN; ++k) Y[(size_t) k] = std::pow (10.0, mY[(size_t) k] / 20.0) * std::exp (fft::cplx (0.0, pY[(size_t) k]));
        // Y[hN:] = 10**(mY[-2:0:-1]/20) * exp(-1j*pY[-2:0:-1])
        for (int k = hN; k < N; ++k)
        {
            const int src = N - k; // hN-2 ... 1
            Y[(size_t) k] = std::pow (10.0, mY[(size_t) src] / 20.0) * std::exp (fft::cplx (0.0, -pY[(size_t) src]));
        }
        fft::ifft (Y.data(), N, yt.data());
        if (pout + N > (int) yc.size()) break;
        for (int i = 0; i < N; ++i) yc[(size_t) (pout + i)] += ws[(size_t) i] * yt[(size_t) i].real();
    }
    });
    for (int c = 0; c < used; ++c)
        for (size_t i = 0; i < y.size(); ++i) y[i] += part[(size_t) c][i];
    if ((int) y.size() <= 2 * no2) return {};
    return std::vector<double> (y.begin() + no2, y.end() - no2);
}

// sms-tools: utilFunctions.py::stochasticResidualAnal
Matrix stochasticResidualAnal (const std::vector<double>& xIn, int N, int H, const Matrix& sfreq, const Matrix& smag,
                               const Matrix& sphase, double fs, double stocf)
{
    const int hN = N / 2;
    std::vector<double> x ((size_t) hN, 0.0);
    x.insert (x.end(), xIn.begin(), xIn.end());
    x.insert (x.end(), (size_t) hN, 0.0);
    auto bh = dsp::blackmanharrisSym (N);
    const double s = sumNumpy (bh.data(), N);
    const int envSize = (int) (hN * stocf);
    Matrix env (sfreq.rows, envSize);
    std::vector<double> xw ((size_t) N), mXr ((size_t) hN);
    std::vector<fft::cplx> X ((size_t) N), Yh ((size_t) N);
    int pin = 0;
    for (int idx = 0; idx < sfreq.rows; ++idx, pin += H)
    {
        if (pin + N > (int) x.size()) break;
        for (int i = 0; i < N; ++i) xw[(size_t) i] = x[(size_t) (pin + i)] * bh[(size_t) i] / s;
        fftshiftInPlace (xw.data(), N);
        fft::fftReal (xw.data(), N, X.data());
        genSpecSines (sfreq.row (idx), smag.row (idx), sphase.row (idx), sfreq.cols, N, fs, Yh.data());
        for (int k = 0; k < hN; ++k) mXr[(size_t) k] = std::max (-200.0, 20.0 * std::log10 (std::abs (X[(size_t) k] - Yh[(size_t) k])));
        auto e = dsp::resampleFft (mXr.data(), hN, envSize);
        std::copy (e.begin(), e.end(), env.row (idx));
    }
    return env;
}

} // namespace sms
