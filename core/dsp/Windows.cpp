#include "Windows.h"
#include <cmath>

namespace sms::dsp {

static const double kPi = 3.14159265358979323846;

const char* windowName (WindowType t)
{
    switch (t)
    {
        case WindowType::rectangular:    return "rectangular";
        case WindowType::hann:           return "hann";
        case WindowType::hamming:        return "hamming";
        case WindowType::blackman:       return "blackman";
        case WindowType::blackmanharris: return "blackmanharris";
    }
    return "hamming";
}

bool windowFromName (const std::string& n, WindowType& out)
{
    if (n == "rectangular" || n == "boxcar") { out = WindowType::rectangular; return true; }
    if (n == "hann" || n == "hanning")       { out = WindowType::hann; return true; }
    if (n == "hamming")                      { out = WindowType::hamming; return true; }
    if (n == "blackman")                     { out = WindowType::blackman; return true; }
    if (n == "blackmanharris")               { out = WindowType::blackmanharris; return true; }
    return false;
}

int windowMainLobeBins (WindowType t)
{
    switch (t)
    {
        case WindowType::rectangular:    return 2;
        case WindowType::hann:           return 4;
        case WindowType::hamming:        return 4;
        case WindowType::blackman:       return 6;
        case WindowType::blackmanharris: return 8;
    }
    return 4;
}

// numpy.linspace(start, stop, num) with endpoint=True
static std::vector<double> linspace (double start, double stop, int num)
{
    std::vector<double> y ((size_t) num);
    if (num == 1) { y[0] = start; return y; }
    const double step = (stop - start) / (double) (num - 1);
    for (int i = 0; i < num; ++i)
        y[(size_t) i] = (double) i * step + start;
    y[(size_t) num - 1] = stop;
    return y;
}

// scipy.signal.windows.general_cosine
std::vector<double> generalCosine (int M, const std::vector<double>& a, bool sym)
{
    if (M <= 0) return {};
    if (M == 1) return { 1.0 };
    const int Mx = sym ? M : M + 1; // _extend
    auto fac = linspace (-kPi, kPi, Mx);
    std::vector<double> w ((size_t) Mx, 0.0);
    for (size_t k = 0; k < a.size(); ++k)
        for (int n = 0; n < Mx; ++n)
            w[(size_t) n] += a[k] * std::cos ((double) k * fac[(size_t) n]);
    w.resize ((size_t) M); // _truncate
    return w;
}

std::vector<double> getWindow (WindowType type, int M)
{
    switch (type)
    {
        case WindowType::rectangular:    return std::vector<double> ((size_t) M, 1.0);
        case WindowType::hann:           return generalCosine (M, { 0.5, 0.5 }, false);
        case WindowType::hamming:        return generalCosine (M, { 0.54, 1.0 - 0.54 }, false);
        case WindowType::blackman:       return generalCosine (M, { 0.42, 0.50, 0.08 }, false);
        case WindowType::blackmanharris: return generalCosine (M, { 0.35875, 0.48829, 0.14128, 0.01168 }, false);
    }
    return {};
}

std::vector<double> blackmanharrisSym (int M) { return generalCosine (M, { 0.35875, 0.48829, 0.14128, 0.01168 }, true); }
std::vector<double> hannSym (int M)           { return generalCosine (M, { 0.5, 0.5 }, true); }

// scipy.signal.windows.triang (sym=True)
std::vector<double> triangSym (int M)
{
    if (M <= 0) return {};
    if (M == 1) return { 1.0 };
    std::vector<double> half;
    const int nh = (M + 1) / 2;
    for (int n = 1; n <= nh; ++n)
        half.push_back ((M % 2 == 0) ? (2.0 * n - 1.0) / M : 2.0 * n / (M + 1.0));
    std::vector<double> w = half;
    if (M % 2 == 0)
        for (int i = nh - 1; i >= 0; --i) w.push_back (half[(size_t) i]);
    else
        for (int i = nh - 2; i >= 0; --i) w.push_back (half[(size_t) i]);
    return w;
}

} // namespace sms::dsp
