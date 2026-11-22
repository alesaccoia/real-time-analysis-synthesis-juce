#pragma once
#include <cmath>
#include <vector>
#include <algorithm>

inline double maxAbsDiff (const double* a, const double* b, size_t n)
{
    double m = 0;
    for (size_t i = 0; i < n; ++i) m = std::max (m, std::fabs (a[i] - b[i]));
    return m;
}

// SNR in dB of y against reference r over the first min(n) samples
inline double snrDb (const std::vector<double>& r, const std::vector<double>& y)
{
    const size_t n = std::min (r.size(), y.size());
    double s = 0, e = 0;
    for (size_t i = 0; i < n; ++i) { s += r[i] * r[i]; e += (r[i] - y[i]) * (r[i] - y[i]); }
    if (e == 0) return 300.0;
    return 10.0 * std::log10 (s / e);
}
