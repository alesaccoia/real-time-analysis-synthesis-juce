#include "UtilFunctions.h"
#include "BhLobeTable.h"
#include "../dsp/Windows.h"
#include "Dft.h"
#include <cmath>
#include "../dsp/Parallel.h"

namespace sms {

double roundHalfEven (double v) { return std::nearbyint (v); } // default FE_TONEAREST

// sms-tools: utilFunctions.py::peakDetection
std::vector<int> peakDetection (const double* mX, int n, double t)
{
    std::vector<int> ploc;
    for (int i = 1; i < n - 1; ++i)
        if (mX[i] > t && mX[i] > mX[i + 1] && mX[i] > mX[i - 1])
            ploc.push_back (i);
    return ploc;
}

// sms-tools: utilFunctions.py::peakInterp
void peakInterp (const double* mX, const double* pX, int n, const std::vector<int>& ploc,
                 std::vector<double>& iploc, std::vector<double>& ipmag, std::vector<double>& ipphase)
{
    const size_t np = ploc.size();
    iploc.resize (np); ipmag.resize (np); ipphase.resize (np);
    for (size_t i = 0; i < np; ++i)
    {
        const int p = ploc[i];
        const double val = mX[p], lval = mX[p - 1], rval = mX[p + 1];
        double denom = lval - 2 * val + rval;
        if (denom == 0) denom = 1e-10;
        const double ip = p + 0.5 * (lval - rval) / denom;
        iploc[i] = ip;
        ipmag[i] = val - 0.25 * (lval - rval) * (ip - p);
        // np.interp(iploc, arange(n), pX)
        if (ip <= 0) ipphase[i] = pX[0];
        else if (ip >= n - 1) ipphase[i] = pX[n - 1];
        else
        {
            const int j = (int) std::floor (ip);
            const double slope = (pX[j + 1] - pX[j]) / 1.0;
            ipphase[i] = slope * (ip - j) + pX[j];
        }
    }
}

// sms-tools: utilFunctions_C/utilFunctions.c::genspecsines_C
// Float/double types follow the C code so the rounding matches.
void genSpecSinesLoc (const double* iploc, const double* ipmag, const double* ipphase, int nPeaks,
                      int N, fft::cplx* Y)
{
    std::vector<double> re ((size_t) N, 0.0), im ((size_t) N, 0.0);
    const int half = N / 2;
    auto bh = [] (float binRem, int jj) { return kBh92_1001[(int) ((binRem + (float) jj) * 100) + kBhSizeBy2]; };
    for (int ii = 0; ii < nPeaks; ++ii)
    {
        const float loc = (float) iploc[ii];
        const float binRem = (float) (std::floor ((double) loc + 0.5) - (double) loc);
        const int pl = (int) std::floor ((double) loc + 0.5);
        if (loc >= 5 && loc < half - 4)
        {
            const float mag = (float) std::pow (10.0, ipmag[ii] / 20.0);
            const double c = std::cos (ipphase[ii]), s = std::sin (ipphase[ii]);
            for (int jj = -4; jj < 5; ++jj)
            {
                const float mb = mag * bh (binRem, jj);
                re[(size_t) (pl + jj)] += mb * c;
                im[(size_t) (pl + jj)] += mb * s;
            }
        }
        else if (loc > 0 && loc < 5)
        {
            const float mag = (float) std::pow (10.0, ipmag[ii] / 20.0);
            const double c = std::cos (ipphase[ii]), s = std::sin (ipphase[ii]);
            for (int jj = -4; jj < 5; ++jj)
            {
                const float mb = mag * bh (binRem, jj);
                const int b = pl + jj;
                if (b < 0)       { re[(size_t) -b] += mb * c; im[(size_t) -b] += -1 * mb * s; }
                else if (b == 0) { re[(size_t) b] += 2 * mb * c; }
                else             { re[(size_t) b] += mb * c; im[(size_t) b] += mb * s; }
            }
        }
        else if (loc >= half - 4 && loc < half - 1)
        {
            const float mag = (float) std::pow (10.0, ipmag[ii] / 20.0);
            const double c = std::cos (ipphase[ii]), s = std::sin (ipphase[ii]);
            for (int jj = -4; jj < 5; ++jj)
            {
                const float mb = mag * bh (binRem, jj);
                const int b = pl + jj;
                if (b > half)       { re[(size_t) (N - b)] += mb * c; im[(size_t) (N - b)] += -1 * mb * s; }
                else if (b == half) { re[(size_t) b] += 2 * mb * c; }
                else                { re[(size_t) b] += mb * c; im[(size_t) b] += mb * s; }
            }
        }
    }
    for (int i = 1; i < half; ++i) { re[(size_t) (half + i)] = re[(size_t) (half - i)]; im[(size_t) (half + i)] = -im[(size_t) (half - i)]; }
    for (int i = 0; i < N; ++i) Y[i] = fft::cplx (re[(size_t) i], im[(size_t) i]);
}

// sms-tools: utilFunctions.py::genSpecSines
void genSpecSines (const double* ipfreq, const double* ipmag, const double* ipphase, int nPeaks,
                   int N, double fs, fft::cplx* Y)
{
    std::vector<double> loc ((size_t) nPeaks);
    for (int i = 0; i < nPeaks; ++i) loc[(size_t) i] = N * ipfreq[i] / fs;
    genSpecSinesLoc (loc.data(), ipmag, ipphase, nPeaks, N, Y);
}

// sms-tools: utilFunctions.py::sineSubtraction
std::vector<double> sineSubtraction (const std::vector<double>& xIn, int N, int H,
                                     const Matrix& sfreq, const Matrix& smag, const Matrix& sphase,
                                     double fs)
{
    const int hN = N / 2;
    std::vector<double> x ((size_t) hN, 0.0);
    x.insert (x.end(), xIn.begin(), xIn.end());
    x.insert (x.end(), (size_t) hN, 0.0);
    auto bh = dsp::blackmanharrisSym (N);
    const double s = sumNumpy (bh.data(), N);
    std::vector<double> w ((size_t) N);
    for (int i = 0; i < N; ++i) w[(size_t) i] = bh[(size_t) i] / s;
    std::vector<double> sw ((size_t) N, 0.0);
    auto tri = dsp::triangSym (2 * H);
    for (int i = 0; i < 2 * H; ++i) sw[(size_t) (hN - H + i)] = tri[(size_t) i] / w[(size_t) (hN - H + i)];

    std::vector<double> xr (x.size(), 0.0);
    // frame chunks in parallel, private overlap-add buffers summed in chunk order
    std::vector<std::vector<double>> part ((size_t) dsp::numWorkers());
    const int used = dsp::parallelChunks (sfreq.rows, 64, [&] (int c, int b, int e) {
        auto& xc = part[(size_t) c];
        xc.assign (x.size(), 0.0);
        std::vector<double> xw ((size_t) N);
        std::vector<fft::cplx> X ((size_t) N), Yh ((size_t) N), xrw ((size_t) N);
        for (int idx = b; idx < e; ++idx)
        {
            const int pin = idx * H;
            if (pin + N > (int) x.size()) break;
            for (int i = 0; i < N; ++i) xw[(size_t) i] = x[(size_t) (pin + i)] * w[(size_t) i];
            fftshiftInPlace (xw.data(), N);
            fft::fftReal (xw.data(), N, X.data());
            genSpecSines (sfreq.row (idx), smag.row (idx), sphase.row (idx), sfreq.cols, N, fs, Yh.data());
            for (int i = 0; i < N; ++i) X[(size_t) i] -= Yh[(size_t) i];
            fft::ifft (X.data(), N, xrw.data());
            fftshiftInPlace (xrw.data(), N);
            for (int i = 0; i < N; ++i) xc[(size_t) (pin + i)] += xrw[(size_t) i].real() * sw[(size_t) i];
        }
    });
    for (int c = 0; c < used; ++c)
        for (size_t i = 0; i < xr.size(); ++i) xr[i] += part[(size_t) c][i];
    return std::vector<double> (xr.begin() + hN, xr.end() - hN);
}

} // namespace sms
