#include "HarmonicModel.h"
#include "Dft.h"
#include "UtilFunctions.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace sms {

namespace {
constexpr double kTwmP = 0.5, kTwmQ = 1.4, kTwmR = 0.5, kTwmRho = 0.33;
constexpr int kMaxNPeaks = 10;

// utilFunctions.c::nearestElement
int nearestElement (double val, const double* data, int len, double& minVal)
{
    int minInd = 0;
    double d1 = FLT_MAX;
    for (int i = 0; i < len; ++i)
    {
        const double d2 = std::fabs (data[i] - val);
        if (d2 < d1) { d1 = d2; minInd = i; }
    }
    minVal = d1;
    return minInd;
}
} // namespace

// sms-tools: utilFunctions_C/utilFunctions.c::TWM_C
void twmC (const std::vector<double>& pfreq, const std::vector<double>& pmag, const std::vector<double>& f0c,
           double& f0, double& f0error)
{
    const int nPeaks = (int) pfreq.size(), nf0c = (int) f0c.size();
    double Amax = -FLT_MAX;
    for (int i = 0; i < nPeaks; ++i) if (Amax < pmag[(size_t) i]) Amax = pmag[(size_t) i];
    double minF0 = FLT_MAX;
    for (int i = 0; i < nf0c; ++i) if (minF0 > f0c[(size_t) i]) minF0 = f0c[(size_t) i];
    double maxMeas = -FLT_MAX;
    for (int i = 0; i < nPeaks; ++i) if (maxMeas < pfreq[(size_t) i]) maxMeas = pfreq[(size_t) i];
    const int canLen = (int) std::max ((double) kMaxNPeaks, std::ceil (maxMeas / minF0));

    std::vector<double> pmagLocal ((size_t) nPeaks), pred ((size_t) canLen);
    for (int i = 0; i < nPeaks; ++i) pmagLocal[(size_t) i] = std::pow (10.0, (pmag[(size_t) i] - Amax) / 20.0);
    const int maxnpeaks = std::min (kMaxNPeaks, nPeaks);
    std::vector<double> err ((size_t) nf0c, 0.0);
    for (int ii = 0; ii < nf0c; ++ii)
    {
        for (int j = 0; j < canLen; ++j) pred[(size_t) j] = (j + 1) * f0c[(size_t) ii];
        double errPM = 0.0, errMP = 0.0, dist;
        // predicted-to-measured (PMorMP = 1)
        for (int jj = 0; jj < maxnpeaks; ++jj)
        {
            const int mi = nearestElement (pred[(size_t) jj], pfreq.data(), nPeaks, dist);
            const double pond = dist * std::pow (pred[(size_t) jj], -kTwmP);
            const double mf = pmagLocal[(size_t) mi];
            errPM = errPM + pond + mf * (kTwmQ * pond - kTwmR);
        }
        // measured-to-predicted (PMorMP = 0)
        for (int jj = 0; jj < maxnpeaks; ++jj)
        {
            nearestElement (pfreq[(size_t) jj], pred.data(), canLen, dist);
            const double pond = dist * std::pow (pfreq[(size_t) jj], -kTwmP);
            const double mf = pmagLocal[(size_t) jj];
            errMP = errMP + mf * (pond + mf * (kTwmQ * pond - kTwmR));
        }
        err[(size_t) ii] = (errPM + kTwmRho * errMP) / maxnpeaks;
    }
    double minVal = FLT_MAX;
    int minInd = 0;
    for (int i = 0; i < nf0c; ++i) if (minVal > err[(size_t) i]) { minVal = err[(size_t) i]; minInd = i; }
    f0error = minVal;
    f0 = f0c[(size_t) minInd];
}

// Python float modulo
static double pyMod (double a, double b)
{
    double m = std::fmod (a, b);
    if (m != 0.0 && ((b < 0) != (m < 0))) m += b;
    return m;
}

// sms-tools: utilFunctions.py::f0Twm
double f0Twm (const std::vector<double>& pfreq, const std::vector<double>& pmag, double ef0max, double minf0,
              double maxf0, double f0t, double fs)
{
    if (minf0 < 0 || maxf0 <= minf0 || maxf0 >= fs / 2.0) return 0.0; // the Python raises; never reached via the UI
    if (pfreq.size() < 3 && f0t == 0) return 0.0;
    std::vector<int> cidx;
    for (size_t i = 0; i < pfreq.size(); ++i) if (pfreq[i] > minf0 && pfreq[i] < maxf0) cidx.push_back ((int) i);
    if (cidx.empty()) return 0.0;
    std::vector<double> cand, candMag;
    for (int i : cidx) { cand.push_back (pfreq[(size_t) i]); candMag.push_back (pmag[(size_t) i]); }
    if (f0t > 0)
    {
        std::vector<int> shortlist;
        for (size_t i = 0; i < cand.size(); ++i) if (std::fabs (cand[i] - f0t) < f0t / 2.0) shortlist.push_back ((int) i);
        const int maxc = (int) (std::max_element (candMag.begin(), candMag.end()) - candMag.begin());
        double maxcfd = pyMod (cand[(size_t) maxc], f0t);
        if (maxcfd > f0t / 2) maxcfd = f0t - maxcfd;
        const bool inList = std::find (shortlist.begin(), shortlist.end(), maxc) != shortlist.end();
        if (! inList && maxcfd > f0t / 4) shortlist.insert (shortlist.begin(), maxc);
        std::vector<double> c2;
        for (int i : shortlist) c2.push_back (cand[(size_t) i]);
        cand = c2;
    }
    if (cand.empty()) return 0.0;
    double f0 = 0, f0err = 0;
    twmC (pfreq, pmag, cand, f0, f0err);
    return (f0 > 0 && f0err < ef0max) ? f0 : 0.0;
}

std::vector<double> f0Track (const std::vector<Peaks>& peaks, double f0et, double minf0, double maxf0, double fs,
                             const Cancel& cancel)
{
    std::vector<double> f0 (peaks.size(), 0.0);
    double f0stable = 0;
    for (size_t f = 0; f < peaks.size(); ++f)
    {
        if ((f & 31) == 0 && cancel()) return f0;
        const double f0t = f0Twm (peaks[f].freq, peaks[f].mag, f0et, minf0, maxf0, f0stable, fs);
        f0stable = (f0t > 0 && std::fabs (f0t - f0stable) < f0et) ? f0t : 0.0;
        f0[f] = f0t;
    }
    return f0;
}

static double pythonSum (const std::vector<double>& w)
{
    double s = 0.0;
    for (double v : w) s += v; // builtin sum(): sequential
    return s;
}

// sms-tools: harmonicModel.py::f0Detection
std::vector<double> f0Detection (const std::vector<double>& x, double fs, const std::vector<double>& wIn, int N, int H,
                                 double t, double minf0, double maxf0, double f0et)
{
    const int M = (int) wIn.size(), hM1 = (M + 1) / 2, hM2 = M / 2;
    std::vector<double> xp ((size_t) hM2, 0.0);
    xp.insert (xp.end(), x.begin(), x.end());
    xp.insert (xp.end(), (size_t) hM1, 0.0);
    int pin = hM1;
    const int pend = (int) xp.size() - hM1;
    std::vector<double> w = wIn;
    const double s = pythonSum (w);
    for (auto& v : w) v /= s;
    DftAnalyzer dft (w, N);
    std::vector<double> mX ((size_t) dft.hN), pX ((size_t) dft.hN), iploc;
    std::vector<Peaks> peaks;
    while (pin < pend)
    {
        dft.analyze (xp.data() + pin - hM1, mX.data(), pX.data());
        auto ploc = peakDetection (mX.data(), dft.hN, t);
        Peaks P;
        peakInterp (mX.data(), pX.data(), dft.hN, ploc, iploc, P.mag, P.phase);
        for (double l : iploc) P.freq.push_back (fs * l / N);
        peaks.push_back (std::move (P));
        pin += H;
    }
    return f0Track (peaks, f0et, minf0, maxf0, fs);
}

// sms-tools: harmonicModel.py::harmonicDetection
void harmonicDetection (const Peaks& p, double f0, int nH, const std::vector<double>& hfreqpIn, double fs,
                        double harmDevSlope, double* hfreq, double* hmag, double* hphase)
{
    for (int i = 0; i < nH; ++i) { hfreq[i] = 0.0; hmag[i] = -100.0; hphase[i] = 0.0; }
    if (f0 <= 0) { for (int i = 0; i < nH; ++i) hmag[i] = 0.0; return; } // np.zeros(nH) for all three
    if (p.freq.empty()) return;
    std::vector<double> hf ((size_t) nH);
    for (int i = 0; i < nH; ++i) hf[(size_t) i] = f0 * (i + 1);
    const std::vector<double>& hfreqp = hfreqpIn.empty() ? hf : hfreqpIn;
    int hi = 0;
    while (f0 > 0 && hi < nH && hf[(size_t) hi] < fs / 2)
    {
        // np.argmin(abs(pfreq - hf)): peaks come from ascending bins, so pfreq is sorted ->
        // binary search; on a tie argmin returns the lower index
        const double target = hf[(size_t) hi];
        size_t pei = (size_t) (std::lower_bound (p.freq.begin(), p.freq.end(), target) - p.freq.begin());
        if (pei == p.freq.size()) pei = p.freq.size() - 1;
        else if (pei > 0 && std::fabs (p.freq[pei - 1] - target) <= std::fabs (p.freq[pei] - target)) pei = pei - 1;
        const double dev1 = std::fabs (p.freq[pei] - hf[(size_t) hi]);
        const double dev2 = hfreqp[(size_t) hi] > 0 ? std::fabs (p.freq[pei] - hfreqp[(size_t) hi]) : fs;
        const double threshold = f0 / 3 + harmDevSlope * p.freq[pei];
        if (dev1 < threshold || dev2 < threshold)
        {
            hfreq[hi] = p.freq[pei];
            hmag[hi] = p.mag[pei];
            hphase[hi] = p.phase[pei];
        }
        ++hi;
    }
}

Tracks harmonicTracks (const std::vector<Peaks>& peaks, const std::vector<double>& f0, int nH, double fs,
                       double harmDevSlope, const Cancel& cancel)
{
    const int L = (int) peaks.size();
    Tracks T { Matrix (L, nH), Matrix (L, nH), Matrix (L, nH) };
    std::vector<double> hfreqp;
    for (int f = 0; f < L; ++f)
    {
        if ((f & 31) == 0 && cancel()) return T;
        harmonicDetection (peaks[(size_t) f], f0[(size_t) f], nH, hfreqp, fs, harmDevSlope, T.freq.row (f), T.mag.row (f), T.phase.row (f));
        hfreqp.assign (T.freq.row (f), T.freq.row (f) + nH);
    }
    return T;
}

void cleanHarmonicTracks (Tracks& T, int minTrackLength)
{
    cleaningSineTracks (T.freq, minTrackLength);
    for (size_t i = 0; i < T.freq.data.size(); ++i)
        if (T.freq.data[i] == 0) { T.mag.data[i] = 0; T.phase.data[i] = 0; }
}

// sms-tools: harmonicModel.py::harmonicModelAnal
Tracks harmonicModelAnal (const std::vector<double>& x, double fs, const std::vector<double>& w, int N, int H,
                          double t, int nH, double minf0, double maxf0, double f0et, double harmDevSlope,
                          double minSineDur, std::vector<double>* f0Out)
{
    Matrix mX, pX;
    analysisSpectra (x, w, N, H, true, mX, pX, {}, true);
    auto peaks = detectPeaks (mX, pX, fs, N, t);
    auto f0 = f0Track (peaks, f0et, minf0, maxf0, fs);
    auto T = harmonicTracks (peaks, f0, nH, fs, harmDevSlope);
    cleanHarmonicTracks (T, minTrackFrames (fs, minSineDur, H));
    if (f0Out) *f0Out = f0;
    return T;
}

} // namespace sms
