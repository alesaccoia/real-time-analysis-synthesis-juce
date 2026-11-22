#include "SprModel.h"
#include <algorithm>

namespace sms {

// sms-tools: sprModel.py::sprModelSynth
std::vector<double> sprModelSynthSum (const std::vector<double>& ys, const std::vector<double>& xr)
{
    const size_t n = std::min (ys.size(), xr.size());
    std::vector<double> y (n);
    for (size_t i = 0; i < n; ++i) y[i] = ys[i] + xr[i];
    return y;
}

std::vector<double> fitLength (std::vector<double> v, size_t n)
{
    v.resize (n, 0.0);
    return v;
}

} // namespace sms
