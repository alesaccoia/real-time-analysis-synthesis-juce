#include <catch2/catch_test_macros.hpp>
#include "sms/Dft.h"
#include "sms/UtilFunctions.h"
#include "dsp/Windows.h"
#include "../GoldenIO.h"
#include "../TestHelpers.h"

using namespace sms;

// Max abs error of phases, ignoring whole-2pi offsets introduced by unwrap.
static double phaseErr (const double* a, const double* b, size_t n)
{
    double m = 0;
    for (size_t i = 0; i < n; ++i)
    {
        double d = std::fmod (std::fabs (a[i] - b[i]), 2 * M_PI);
        d = std::min (d, 2 * M_PI - d);
        m = std::max (m, d);
    }
    return m;
}

TEST_CASE ("numpy unwrap", "[dft]")
{
    double p[] = { 0.0, 3.0, -3.0, 0.5, 3.1, -3.1 };
    unwrapPhase (p, 6);
    CHECK (std::fabs (p[2] - (-3.0 + 2 * M_PI)) < 1e-12);
    CHECK (std::fabs (p[3] - 0.5) < 1e-12);           // 3.5 jump from -3 is corrected back
    CHECK (std::fabs (p[5] - (-3.1 + 2 * M_PI)) < 1e-12);
}

TEST_CASE ("stftAnal / stftSynth match sms-tools (golden)", "[golden][stft]")
{
    for (auto c : { "stft_default", "stft_bh", "stft_hann" })
    {
        INFO (c);
        auto p = golden::params (c);
        auto x = golden::load (c, "x").data;
        auto w = golden::load (c, "w").data;
        const int N = std::stoi (p["N"]), H = std::stoi (p["H"]);
        Matrix mX, pX;
        stftAnal (x, w, N, H, mX, pX);
        auto gm = golden::toMatrix (golden::load (c, "mX"));
        auto gp = golden::toMatrix (golden::load (c, "pX"));
        REQUIRE (mX.rows == gm.rows);
        REQUIRE (mX.cols == gm.cols);
        CHECK (maxAbsDiff (mX.data.data(), gm.data.data(), mX.data.size()) < 1e-4);
        // phases are compared only where the magnitude is meaningful (> -200 dB);
        // below that the phase is numerically undefined in both implementations
        double pe = 0;
        for (size_t i = 0; i < pX.data.size(); ++i)
            if (gm.data[i] > -200) pe = std::max (pe, phaseErr (&pX.data[i], &gp.data[i], 1));
        CHECK (pe < 1e-4);
        auto y = stftSynth (mX, pX, (int) w.size(), H);
        auto gy = golden::load (c, "y").data;
        REQUIRE (y.size() == gy.size());
        CHECK (maxAbsDiff (y.data(), gy.data(), y.size()) < 1e-6);
    }
}

TEST_CASE ("dftAnal + peakDetection + peakInterp + genSpecSines on one frame (golden)", "[golden][peaks]")
{
    const char* c = "sine_default";
    auto p = golden::params (c);
    auto x = golden::load (c, "x").data;
    auto w = golden::load (c, "w").data;
    const int M = (int) w.size(), N = std::stoi (p["N"]), H = 128;
    const double t = std::stod (p["t"]), fs = std::stod (p["fs"]);
    const int hM1 = (M + 1) / 2, hM2 = M / 2;
    std::vector<double> xp ((size_t) hM2, 0.0);
    xp.insert (xp.end(), x.begin(), x.end());
    xp.insert (xp.end(), (size_t) hM2, 0.0);
    std::vector<double> wn = w;
    double s = sumNumpy (wn.data(), M);
    for (auto& v : wn) v /= s;
    DftAnalyzer dft (wn, N);
    std::vector<double> mX ((size_t) dft.hN), pX ((size_t) dft.hN);
    const int pin = hM1 + 200 * H;
    dft.analyze (xp.data() + pin - hM1, mX.data(), pX.data());
    auto gm = golden::load (c, "frame_mX").data;
    auto gp = golden::load (c, "frame_pX").data;
    CHECK (maxAbsDiff (mX.data(), gm.data(), mX.size()) < 1e-4);
    CHECK (maxAbsDiff (pX.data(), gp.data(), pX.size()) < 1e-4);

    auto ploc = peakDetection (mX.data(), (int) mX.size(), t);
    auto gploc = golden::load (c, "frame_ploc").data;
    REQUIRE (ploc.size() == gploc.size());
    for (size_t i = 0; i < ploc.size(); ++i) CHECK (ploc[i] == (int) gploc[i]);

    std::vector<double> iploc, ipmag, ipphase;
    peakInterp (mX.data(), pX.data(), (int) mX.size(), ploc, iploc, ipmag, ipphase);
    auto gil = golden::load (c, "frame_iploc").data;
    auto gim = golden::load (c, "frame_ipmag").data;
    auto gip = golden::load (c, "frame_ipphase").data;
    double fe = 0;
    for (size_t i = 0; i < iploc.size(); ++i) fe = std::max (fe, std::fabs (fs * (iploc[i] - gil[i]) / N));
    CHECK (fe < 0.01);
    CHECK (maxAbsDiff (ipmag.data(), gim.data(), ipmag.size()) < 0.01);
    CHECK (maxAbsDiff (ipphase.data(), gip.data(), ipphase.size()) < 1e-4);

    std::vector<double> ipfreq (iploc.size());
    for (size_t i = 0; i < iploc.size(); ++i) ipfreq[i] = fs * gil[i] / N;
    std::vector<fft::cplx> Y (512);
    genSpecSines (ipfreq.data(), gim.data(), gip.data(), (int) ipfreq.size(), 512, fs, Y.data());
    auto gre = golden::load (c, "frame_Yre").data;
    auto gim2 = golden::load (c, "frame_Yim").data;
    double ye = 0;
    for (int i = 0; i < 512; ++i) ye = std::max (ye, std::abs (Y[(size_t) i] - fft::cplx (gre[(size_t) i], gim2[(size_t) i])));
    CHECK (ye < 1e-9);
}
