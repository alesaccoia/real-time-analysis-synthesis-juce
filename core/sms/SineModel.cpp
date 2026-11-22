#include "SineModel.h"
#include "Dft.h"
#include "UtilFunctions.h"
#include "../dsp/Windows.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include "../dsp/Parallel.h"

namespace sms {

void analysisSpectra (const std::vector<double>& x, const std::vector<double>& wIn, int N, int H,
                      bool inclusiveEnd, Matrix& mX, Matrix& pX, const Cancel& cancel, bool pythonSum)
{
    const int M = (int) wIn.size();
    const int hM1 = (M + 1) / 2, hM2 = M / 2;
    std::vector<double> xp ((size_t) hM2, 0.0);
    xp.insert (xp.end(), x.begin(), x.end());
    xp.insert (xp.end(), (size_t) hM2, 0.0);
    int pin = hM1;
    const int pend = (int) xp.size() - hM1;
    // the caller normalises w; dftAnal normalises it again
    std::vector<double> w = wIn;
    double s = 0.0;
    if (pythonSum) for (double v : w) s += v;
    else s = sumNumpy (w.data(), M);
    for (auto& v : w) v /= s;
    int nFrames = 0;
    for (int p = pin; inclusiveEnd ? p <= pend : p < pend; p += H) ++nFrames;
    const int hN = N / 2 + 1;
    mX = Matrix (nFrames, hN);
    pX = Matrix (nFrames, hN);
    dsp::parallelChunks (nFrames, 16, [&] (int, int b, int e) {
        DftAnalyzer dft (w, N);
        for (int f = b; f < e; ++f)
        {
            if ((f & 31) == 0 && cancel()) return;
            dft.analyze (xp.data() + pin + f * H - hM1, mX.row (f), pX.row (f));
        }
    });
}

std::vector<Peaks> detectPeaks (const Matrix& mX, const Matrix& pX, double fs, int N, double t,
                                const Cancel& cancel)
{
    std::vector<Peaks> out ((size_t) mX.rows);
    dsp::parallelChunks (mX.rows, 64, [&] (int, int b, int e) {
        std::vector<double> iploc;
        for (int f = b; f < e; ++f)
        {
            if ((f & 31) == 0 && cancel()) return;
            auto ploc = peakDetection (mX.row (f), mX.cols, t);
            auto& P = out[(size_t) f];
            peakInterp (mX.row (f), pX.row (f), mX.cols, ploc, iploc, P.mag, P.phase);
            P.freq.resize (iploc.size());
            for (size_t i = 0; i < iploc.size(); ++i) P.freq[i] = fs * iploc[i] / (double) N;
        }
    });
    return out;
}

// indices sorted by descending value (np.argsort(-v))
static std::vector<int> argsortDesc (const std::vector<double>& v, const std::vector<int>& idx)
{
    std::vector<int> order (idx.size());
    std::iota (order.begin(), order.end(), 0);
    std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return -v[(size_t) idx[(size_t) a]] < -v[(size_t) idx[(size_t) b]]; });
    return order;
}

// sms-tools: sineModel.py::sineTracking
void sineTracking (const Peaks& p, const std::vector<double>& tfreq, double freqDevOffset,
                   double freqDevSlope, std::vector<double>& tfreqn, std::vector<double>& tmagn,
                   std::vector<double>& tphasen)
{
    const size_t nT = tfreq.size(), nP = p.freq.size();
    tfreqn.assign (nT, 0.0); tmagn.assign (nT, 0.0); tphasen.assign (nT, 0.0);
    std::vector<int> pindexes, available;
    for (size_t i = 0; i < nP; ++i) if (p.freq[i] != 0) pindexes.push_back ((int) i);
    for (size_t i = 0; i < nT; ++i) if (tfreq[i] != 0) available.push_back ((int) i);
    std::vector<int> newTracks (nT, -1);
    std::vector<char> used (nP, 0);
    auto magOrder = argsortDesc (p.mag, pindexes);
    for (int i : magOrder)
    {
        if (available.empty()) break;
        const int peak = pindexes[(size_t) i];
        size_t best = 0;
        double bestD = std::fabs (p.freq[(size_t) peak] - tfreq[(size_t) available[0]]);
        for (size_t k = 1; k < available.size(); ++k)
        {
            const double d = std::fabs (p.freq[(size_t) peak] - tfreq[(size_t) available[k]]);
            if (d < bestD) { bestD = d; best = k; }
        }
        const int track = available[best];
        const double freqDistance = std::fabs (p.freq[(size_t) peak] - tfreq[(size_t) track]);
        if (freqDistance < freqDevOffset + freqDevSlope * p.freq[(size_t) peak])
        {
            newTracks[(size_t) track] = peak;
            used[(size_t) peak] = 1;
            available.erase (available.begin() + (long) best);
        }
    }
    for (size_t t = 0; t < nT; ++t)
        if (newTracks[t] != -1)
        {
            tfreqn[t] = p.freq[(size_t) newTracks[t]];
            tmagn[t] = p.mag[(size_t) newTracks[t]];
            tphasen[t] = p.phase[(size_t) newTracks[t]];
        }
    std::vector<int> left;
    for (size_t i = 0; i < nP; ++i) if (! used[i] && p.freq[i] > 0) left.push_back ((int) i);
    auto lo = argsortDesc (p.mag, left);
    std::vector<int> peaksleft;
    for (int k : lo) peaksleft.push_back (left[(size_t) k]);
    std::vector<int> emptyt;
    for (size_t i = 0; i < nT; ++i) if (tfreq[i] == 0) emptyt.push_back ((int) i);
    if (! peaksleft.empty())
    {
        const size_t nA = std::min (emptyt.size(), peaksleft.size());
        for (size_t k = 0; k < nA; ++k)
        {
            tfreqn[(size_t) emptyt[k]] = p.freq[(size_t) peaksleft[k]];
            tmagn[(size_t) emptyt[k]] = p.mag[(size_t) peaksleft[k]];
            tphasen[(size_t) emptyt[k]] = p.phase[(size_t) peaksleft[k]];
        }
        for (size_t k = nA; k < peaksleft.size(); ++k)
        {
            tfreqn.push_back (p.freq[(size_t) peaksleft[k]]);
            tmagn.push_back (p.mag[(size_t) peaksleft[k]]);
            tphasen.push_back (p.phase[(size_t) peaksleft[k]]);
        }
    }
}

// sms-tools: sineModel.py::sineModelAnal (tracking loop)
Tracks trackSines (const std::vector<Peaks>& peaks, int maxnSines, double freqDevOffset,
                   double freqDevSlope, const Cancel& cancel)
{
    const int L = (int) peaks.size();
    Tracks T { Matrix (L, maxnSines), Matrix (L, maxnSines), Matrix (L, maxnSines) };
    std::vector<double> tfreq, tf, tm, tp;
    for (int f = 0; f < L; ++f)
    {
        if ((f & 31) == 0 && cancel()) return T;
        sineTracking (peaks[(size_t) f], tfreq, freqDevOffset, freqDevSlope, tf, tm, tp);
        tfreq = tf;
        const int n = std::min (maxnSines, (int) tf.size());
        for (int k = 0; k < n; ++k)
        {
            T.freq.at (f, k) = tf[(size_t) k];
            T.mag.at (f, k) = tm[(size_t) k];
            T.phase.at (f, k) = tp[(size_t) k];
        }
    }
    return T;
}

// sms-tools: sineModel.py::cleaningSineTracks
void cleaningSineTracks (Matrix& tfreq, int minTrackLength)
{
    const int nFrames = tfreq.rows;
    if (tfreq.cols == 0 || nFrames == 0) return;
    for (int t = 0; t < tfreq.cols; ++t)
    {
        int f = 0;
        while (f < nFrames)
        {
            if (tfreq.at (f, t) > 0)
            {
                const int beg = f;
                while (f < nFrames && tfreq.at (f, t) > 0) ++f;
                // trackEnds in sms-tools is the first index after the run, except for a
                // run touching the last frame, where it is nFrames-1 (inclusive).
                const int end = (f < nFrames) ? f : nFrames - 1;
                const int len = 1 + end - beg;
                if (len <= minTrackLength)
                    for (int k = beg; k < std::min (beg + len, nFrames); ++k) tfreq.at (k, t) = 0;
            }
            else ++f;
        }
    }
}

int minTrackFrames (double fs, double minSineDur, int H) { return (int) roundHalfEven (fs * minSineDur / H); }

// sms-tools: sineModel.py::sineModelAnal
Tracks sineModelAnal (const std::vector<double>& x, double fs, const std::vector<double>& w, int N,
                      int H, double t, int maxnSines, double minSineDur, double freqDevOffset,
                      double freqDevSlope)
{
    Matrix mX, pX;
    analysisSpectra (x, w, N, H, false, mX, pX);
    auto peaks = detectPeaks (mX, pX, fs, N, t);
    auto T = trackSines (peaks, maxnSines, freqDevOffset, freqDevSlope);
    cleaningSineTracks (T.freq, minTrackFrames (fs, minSineDur, H));
    return T;
}

// sms-tools: sineModel.py::_build_synthesis_window
std::vector<double> synthesisWindow (int N, int H)
{
    const int hN = N / 2;
    std::vector<double> sw ((size_t) N, 0.0);
    auto ow = dsp::triangSym (2 * H);
    auto bh = dsp::blackmanharrisSym (N);
    const double s = sumNumpy (bh.data(), N);
    for (auto& v : bh) v /= s;
    for (int i = 0; i < 2 * H; ++i) sw[(size_t) (hN - H + i)] = ow[(size_t) i] / bh[(size_t) (hN - H + i)];
    return sw;
}

// sms-tools: sineModel.py::sineModelSynth
std::vector<double> sineModelSynth (const Matrix& tfreq, const Matrix& tmag, const Matrix& tphase,
                                    int N, int H, double fs, const Cancel& cancel)
{
    const int hN = N / 2;
    const int L = tfreq.rows;
    std::vector<double> y ((size_t) (H * (L + 3)), 0.0);
    auto sw = synthesisWindow (N, H);
    // frames are independent (analysis phases are used): chunked overlap-add into private
    // buffers, then summed in chunk order (deterministic)
    std::vector<std::vector<double>> part ((size_t) dsp::numWorkers());
    const int used = dsp::parallelChunks (L, 64, [&] (int c, int b, int e) {
        auto& yc = part[(size_t) c];
        yc.assign (y.size(), 0.0);
        std::vector<fft::cplx> Y ((size_t) N), yw ((size_t) N);
        for (int idx = b; idx < e; ++idx)
        {
            if ((idx & 31) == 0 && cancel()) return;
            const int pout = idx * H;
            genSpecSines (tfreq.row (idx), tmag.row (idx), tphase.row (idx), tfreq.cols, N, fs, Y.data());
            fft::ifft (Y.data(), N, yw.data());
            fftshiftInPlace (yw.data(), N);
            if (pout >= (int) yc.size()) break;
            const int valid = std::min (N, (int) yc.size() - pout);
            for (int i = 0; i < valid; ++i) yc[(size_t) (pout + i)] += sw[(size_t) i] * yw[(size_t) i].real();
        }
    });
    for (int c = 0; c < used; ++c)
        for (size_t i = 0; i < y.size(); ++i) y[i] += part[(size_t) c][i];
    if ((int) y.size() <= 2 * hN) return {};
    return std::vector<double> (y.begin() + hN, y.end() - hN);
}

} // namespace sms
