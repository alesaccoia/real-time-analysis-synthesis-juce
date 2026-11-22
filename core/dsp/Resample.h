#pragma once
#include <vector>

namespace sms::dsp {

// scipy.signal.resample(x, num) for real input (FFT method, no window).
std::vector<double> resampleFft (const double* x, int n, int num);

// Interpolating cubic spline with not-a-knot end conditions. This is what
// scipy.interpolate.splrep(x, y) (s=0) + splev compute (checked: max diff ~1e-11).
// x must be strictly increasing, n >= 2. Evaluation outside [x0, xn] extrapolates
// with the end polynomials, like splev(ext=0).
class CubicSplineNaK
{
public:
    CubicSplineNaK (const double* x, const double* y, int n);
    double operator() (double xe) const;
    void eval (const double* xe, int m, double* out) const;

private:
    std::vector<double> xs, c0, c1, c2, c3; // per-interval coefficients (local variable t = x - x_i)
    mutable int lastSeg = 0;
};

} // namespace sms::dsp
