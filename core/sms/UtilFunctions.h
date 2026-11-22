#pragma once
// sms-tools: utilFunctions.py (+ utilFunctions_C/utilFunctions.c)
#include "../dsp/Fft.h"
#include "../dsp/Matrix.h"
#include <vector>

namespace sms {

// sms-tools: utilFunctions.py::peakDetection -> bin indices of local maxima above t
std::vector<int> peakDetection (const double* mX, int n, double t);

// sms-tools: utilFunctions.py::peakInterp (parabolic interpolation; phase by linear interp)
void peakInterp (const double* mX, const double* pX, int n, const std::vector<int>& ploc,
                 std::vector<double>& iploc, std::vector<double>& ipmag, std::vector<double>& ipphase);

// sms-tools: utilFunctions_C/utilFunctions.c::genspecsines_C (the C version is the one
// sms-tools actually runs). iploc in bins. Y (size N) is overwritten.
void genSpecSinesLoc (const double* iploc, const double* ipmag, const double* ipphase, int nPeaks,
                      int N, fft::cplx* Y);

// sms-tools: utilFunctions.py::genSpecSines (freq in Hz -> N*f/fs -> C version)
void genSpecSines (const double* ipfreq, const double* ipmag, const double* ipphase, int nPeaks,
                   int N, double fs, fft::cplx* Y);

// sms-tools: utilFunctions.py::sineSubtraction -> residual, same length as x
std::vector<double> sineSubtraction (const std::vector<double>& x, int N, int H,
                                     const Matrix& sfreq, const Matrix& smag, const Matrix& sphase,
                                     double fs);

// In-place fftshift for even N
template <typename T> void fftshiftInPlace (T* a, int N)
{
    const int h = N / 2;
    for (int i = 0; i < h; ++i) { T t = a[i]; a[i] = a[i + h]; a[i + h] = t; }
}

// Python round(): round half to even
double roundHalfEven (double v);

} // namespace sms
