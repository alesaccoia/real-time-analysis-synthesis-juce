#include <catch2/catch_test_macros.hpp>
#include "sms/SineModel.h"
#include "sms/SprModel.h"
#include "sms/UtilFunctions.h"
#include "../GoldenIO.h"
#include "../TestHelpers.h"

using namespace sms;

struct TrackCompare { int framesWithCountMismatch = 0; double maxFreqErr = 0; };

static TrackCompare compareTracks (const Matrix& a, const Matrix& g)
{
    TrackCompare r;
    for (int f = 0; f < g.rows; ++f)
    {
        int ca = 0, cg = 0;
        for (int k = 0; k < g.cols; ++k) { ca += a.at (f, k) > 0; cg += g.at (f, k) > 0; }
        if (ca != cg) ++r.framesWithCountMismatch;
        for (int k = 0; k < g.cols; ++k)
            if (a.at (f, k) > 0 && g.at (f, k) > 0)
                r.maxFreqErr = std::max (r.maxFreqErr, std::fabs (a.at (f, k) - g.at (f, k)));
    }
    return r;
}

static Tracks runAnal (const std::string& c)
{
    auto p = golden::params (c);
    auto x = golden::load (c, "x").data;
    auto w = golden::load (c, "w").data;
    return sineModelAnal (x, std::stod (p["fs"]), w, std::stoi (p["N"]), kSineH, std::stod (p["t"]),
                          std::stoi (p["maxnSines"]), std::stod (p["minSineDur"]),
                          std::stod (p["freqDevOffset"]), std::stod (p["freqDevSlope"]));
}

TEST_CASE ("sineModelAnal + sineModelSynth match sms-tools (golden)", "[golden][sine]")
{
    for (auto c : { "sine_default", "sine_blackman", "sine_rect" })
    {
        INFO (c);
        auto p = golden::params (c);
        auto T = runAnal (c);
        auto gf = golden::toMatrix (golden::load (c, "tfreq"));
        REQUIRE (T.freq.rows == gf.rows);
        REQUIRE (T.freq.cols == gf.cols);
        auto r = compareTracks (T.freq, gf);
        CHECK (r.framesWithCountMismatch == 0);
        CHECK (r.maxFreqErr < 0.05);
        auto y = sineModelSynth (T.freq, T.mag, T.phase, kSineNs, kSineH, std::stod (p["fs"]));
        auto gy = golden::load (c, "y").data;
        REQUIRE (y.size() == gy.size());
        CHECK (snrDb (gy, y) > 60.0);
    }
}

TEST_CASE ("sprModel residual and sines match sms-tools (golden)", "[golden][spr]")
{
    for (auto c : { "spr_default", "spr_hann", "spr_bh" })
    {
        INFO (c);
        auto p = golden::params (c);
        const double fs = std::stod (p["fs"]);
        auto x = golden::load (c, "x").data;
        auto T = runAnal (c);
        auto xr = sineSubtraction (x, kSineNs, kSineH, T.freq, T.mag, T.phase, fs);
        auto gxr = golden::load (c, "xr").data;
        REQUIRE (xr.size() == gxr.size());
        CHECK (snrDb (gxr, xr) > 60.0);
        auto ys = sineModelSynth (T.freq, T.mag, T.phase, kSineNs, kSineH, fs);
        CHECK (snrDb (golden::load (c, "ys").data, ys) > 60.0);
        auto y = sprModelSynthSum (ys, xr);
        auto gy = golden::load (c, "y").data;
        REQUIRE (y.size() == gy.size());
        CHECK (snrDb (gy, y) > 60.0);
    }
}

TEST_CASE ("cleaningSineTracks follows sms-tools run-length rule", "[sine]")
{
    // runs: [1,1] (len 2, not touching end) and [1,1,1] touching the end
    Matrix m (8, 1);
    double v[] = { 0, 5, 5, 0, 0, 5, 5, 5 };
    for (int i = 0; i < 8; ++i) m.at (i, 0) = v[i];
    cleaningSineTracks (m, 3);
    // sms-tools: inner run length counted as 3 -> removed; end run length 3 -> removed
    for (int i = 0; i < 8; ++i) CHECK (m.at (i, 0) == 0);
    Matrix m2 (8, 1);
    for (int i = 0; i < 8; ++i) m2.at (i, 0) = v[i];
    cleaningSineTracks (m2, 2);
    // inner run counted as 3 (> 2) -> kept; end run of 3 -> kept
    CHECK (m2.at (1, 0) == 5);
    CHECK (m2.at (7, 0) == 5);
}
