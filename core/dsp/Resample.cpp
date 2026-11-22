#include "Resample.h"
#include "Fft.h"
#include <algorithm>
#include <cmath>

namespace sms::dsp {

// scipy.signal.resample (real input, domain='time', window=None)
std::vector<double> resampleFft (const double* x, int nx, int num)
{
    std::vector<fft::cplx> X ((size_t) (nx / 2 + 1));
    fft::rfft (x, nx, X.data());
    const double sFac = (double) nx / (double) num;
    const int m = std::min (num, nx);
    const int m2 = m / 2 + 1;
    std::vector<fft::cplx> Y ((size_t) (num / 2 + 1), fft::cplx (0.0, 0.0));
    for (int k = 0; k < std::min (m2, (int) Y.size()); ++k) Y[(size_t) k] = X[(size_t) k];
    if (m % 2 == 0 && num != nx)
        Y[(size_t) (m / 2)] *= (num < nx) ? 2.0 : 0.5;
    for (auto& v : Y) v /= sFac;
    std::vector<double> y ((size_t) num);
    fft::irfft (Y.data(), num, y.data());
    return y;
}

// Same construction as scipy.interpolate.CubicSpline(bc_type='not-a-knot'):
// solve a tridiagonal system for the first derivatives, then Hermite coefficients.
CubicSplineNaK::CubicSplineNaK (const double* x, const double* y, int n) : xs (x, x + n)
{
    const int nI = n - 1;
    c0.resize ((size_t) std::max (1, nI)); c1 = c0; c2 = c0; c3 = c0;
    if (n < 2) { c0.assign (1, n == 1 ? y[0] : 0.0); return; }
    std::vector<double> dx ((size_t) nI), slope ((size_t) nI), s ((size_t) n);
    for (int i = 0; i < nI; ++i) { dx[(size_t) i] = x[i + 1] - x[i]; slope[(size_t) i] = (y[i + 1] - y[i]) / dx[(size_t) i]; }
    if (n == 2)
        s[0] = s[1] = slope[0];
    else if (n == 3)
    {
        // not-a-knot with 3 points = the parabola through them (scipy special case)
        const double a = (slope[1] - slope[0]) / (x[2] - x[0]);
        s[0] = slope[0] - a * dx[0];
        s[1] = slope[0] + a * dx[0];
        s[2] = slope[1] + a * dx[1];
    }
    else
    {
        std::vector<double> lo ((size_t) n, 0.0), di ((size_t) n, 0.0), up ((size_t) n, 0.0), b ((size_t) n, 0.0);
        for (int i = 1; i < n - 1; ++i)
        {
            lo[(size_t) i] = dx[(size_t) i];
            di[(size_t) i] = 2.0 * (dx[(size_t) (i - 1)] + dx[(size_t) i]);
            up[(size_t) i] = dx[(size_t) (i - 1)];
            b[(size_t) i] = 3.0 * (dx[(size_t) i] * slope[(size_t) (i - 1)] + dx[(size_t) (i - 1)] * slope[(size_t) i]);
        }
        double d = x[2] - x[0];
        di[0] = dx[1]; up[0] = d;
        b[0] = ((dx[0] + 2.0 * d) * dx[1] * slope[0] + dx[0] * dx[0] * slope[1]) / d;
        d = x[n - 1] - x[n - 3];
        di[(size_t) (n - 1)] = dx[(size_t) (nI - 2)]; lo[(size_t) (n - 1)] = d;
        b[(size_t) (n - 1)] = (dx[(size_t) (nI - 1)] * dx[(size_t) (nI - 1)] * slope[(size_t) (nI - 2)]
                               + (2.0 * d + dx[(size_t) (nI - 1)]) * dx[(size_t) (nI - 2)] * slope[(size_t) (nI - 1)]) / d;
        // Thomas algorithm (row i: lo[i]*s[i-1] + di[i]*s[i] + up[i]*s[i+1] = b[i])
        for (int i = 1; i < n; ++i)
        {
            const double w = lo[(size_t) i] / di[(size_t) (i - 1)];
            di[(size_t) i] -= w * up[(size_t) (i - 1)];
            b[(size_t) i] -= w * b[(size_t) (i - 1)];
        }
        s[(size_t) (n - 1)] = b[(size_t) (n - 1)] / di[(size_t) (n - 1)];
        for (int i = n - 2; i >= 0; --i) s[(size_t) i] = (b[(size_t) i] - up[(size_t) i] * s[(size_t) (i + 1)]) / di[(size_t) i];
    }
    for (int i = 0; i < nI; ++i)
    {
        const double h = dx[(size_t) i], t = (s[(size_t) i] + s[(size_t) (i + 1)] - 2.0 * slope[(size_t) i]) / h;
        c0[(size_t) i] = y[i];
        c1[(size_t) i] = s[(size_t) i];
        c2[(size_t) i] = (slope[(size_t) i] - s[(size_t) i]) / h - t;
        c3[(size_t) i] = t / h;
    }
}

double CubicSplineNaK::operator() (double xe) const
{
    const int nI = (int) xs.size() - 1;
    if (nI < 1) return c0[0];
    int i = lastSeg;
    if (! (i < nI && xs[(size_t) i] <= xe && xe < xs[(size_t) (i + 1)]))
    {
        auto it = std::upper_bound (xs.begin(), xs.end(), xe);
        i = (int) (it - xs.begin()) - 1;
        i = std::clamp (i, 0, nI - 1);
        lastSeg = i;
    }
    const double t = xe - xs[(size_t) i];
    return c0[(size_t) i] + t * (c1[(size_t) i] + t * (c2[(size_t) i] + t * c3[(size_t) i]));
}

void CubicSplineNaK::eval (const double* xe, int m, double* out) const
{
    for (int k = 0; k < m; ++k) out[k] = (*this) (xe[k]);
}

} // namespace sms::dsp
