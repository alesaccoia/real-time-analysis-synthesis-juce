#include <catch2/catch_test_macros.hpp>
#include "sms/HarmonicModel.h"
#include "sms/StochasticModel.h"
#include "sms/SprModel.h"
#include "sms/UtilFunctions.h"
#include "dsp/Resample.h"
#include "models/IModel.h"
#include "../GoldenIO.h"
#include "../TestHelpers.h"
#include <cmath>

using namespace sms;

static double rmsDiff (const Matrix& a, const Matrix& b)
{
    double s = 0;
    for (size_t i = 0; i < a.data.size(); ++i) s += (a.data[i] - b.data[i]) * (a.data[i] - b.data[i]);
    return std::sqrt (s / std::max<size_t> (1, a.data.size()));
}

// Replays numpy's np.random.rand sequence recorded by gen_golden.py
static RandFn replay (const Matrix& r)
{
    auto idx = std::make_shared<size_t> (0);
    auto data = std::make_shared<std::vector<double>> (r.data);
    return [idx, data] { return (*data)[(*idx)++ % data->size()]; };
}

TEST_CASE ("resampleFft matches scipy.signal.resample basics", "[dsp]")
{
    std::vector<double> c (64, 3.0);
    auto d = dsp::resampleFft (c.data(), 64, 13);
    for (double v : d) CHECK (std::fabs (v - 3.0) < 1e-12);
    auto u = dsp::resampleFft (c.data(), 64, 100);
    for (double v : u) CHECK (std::fabs (v - 3.0) < 1e-12);
}

TEST_CASE ("not-a-knot spline reproduces cubics", "[dsp]")
{
    std::vector<double> x, y;
    for (int i = 0; i < 20; ++i) { double xi = i * i * 0.37 + i; x.push_back (xi); y.push_back (0.5 * xi * xi * xi - 2 * xi * xi + xi - 7); }
    dsp::CubicSplineNaK s (x.data(), y.data(), (int) x.size());
    for (double xe = 0; xe < x.back(); xe += 1.7)
        CHECK (std::fabs (s (xe) - (0.5 * xe * xe * xe - 2 * xe * xe + xe - 7)) < 1e-6 * (1 + std::fabs (xe * xe * xe)));
}

static int countMismatch (const Matrix& a, const Matrix& g, double& maxErr)
{
    int mism = 0;
    maxErr = 0;
    for (int f = 0; f < std::min (a.rows, g.rows); ++f)
    {
        int ca = 0, cg = 0;
        for (int k = 0; k < g.cols; ++k) { ca += a.at (f, k) > 0; cg += g.at (f, k) > 0; }
        mism += ca != cg;
        for (int k = 0; k < g.cols; ++k)
            if (a.at (f, k) > 0 && g.at (f, k) > 0) maxErr = std::max (maxErr, std::fabs (a.at (f, k) - g.at (f, k)));
    }
    return mism;
}

TEST_CASE ("f0Detection (TWM) and harmonicModelAnal match sms-tools (golden)", "[golden][harmonic]")
{
    for (auto c : { "harm_default", "harm_hamming", "harm_sax", "hpr_default", "hpr_vignesh", "hps_default", "hps_stocf" })
    {
        INFO (c);
        auto p = golden::params (c);
        auto x = golden::load (c, "x").data;
        auto w = golden::load (c, "w").data;
        const double fs = std::stod (p["fs"]);
        const int N = std::stoi (p["N"]), nH = std::stoi (p["nH"]);
        const double t = std::stod (p["t"]), minf0 = std::stod (p["minf0"]), maxf0 = std::stod (p["maxf0"]), f0et = std::stod (p["f0et"]);
        auto f0 = f0Detection (x, fs, w, N, kSineH, t, minf0, maxf0, f0et);
        auto gf0 = golden::load (c, "f0").data;
        REQUIRE (f0.size() == gf0.size());
        int equal = 0;
        for (size_t i = 0; i < f0.size(); ++i) equal += std::fabs (f0[i] - gf0[i]) < 0.01;
        CHECK (equal >= (int) std::ceil (0.99 * (double) f0.size()));

        auto T = harmonicModelAnal (x, fs, w, N, kSineH, t, nH, minf0, maxf0, f0et, std::stod (p["harmDevSlope"]), std::stod (p["minSineDur"]));
        auto gf = golden::toMatrix (golden::load (c, "tfreq"));
        REQUIRE (T.freq.rows == gf.rows);
        REQUIRE (T.freq.cols == gf.cols);
        double maxErr;
        CHECK (countMismatch (T.freq, gf, maxErr) == 0);
        CHECK (maxErr < 0.05);
        auto ys = sineModelSynth (T.freq, T.mag, T.phase, kSineNs, kSineH, fs);
        auto gys = golden::load (c, "ys").data;
        REQUIRE (ys.size() == gys.size());
        CHECK (snrDb (gys, ys) > 60.0);

        if (p["model"] == "hpr")
        {
            auto xr = sineSubtraction (x, kSineNs, kSineH, T.freq, T.mag, T.phase, fs);
            CHECK (snrDb (golden::load (c, "xr").data, xr) > 60.0);
            auto y = sprModelSynthSum (ys, xr);
            CHECK (snrDb (golden::load (c, "y").data, y) > 60.0);
        }
        if (p["model"] == "hps")
        {
            auto xr = sineSubtraction (x, kSineNs, kSineH, T.freq, T.mag, T.phase, fs);
            auto env = stochasticModelAnal (xr, kSineH, 2 * kSineH, std::stod (p["stocf"]), fs);
            auto genv = golden::toMatrix (golden::load (c, "stocEnv"));
            REQUIRE (env.rows == genv.rows);
            REQUIRE (env.cols == genv.cols);
            CHECK (rmsDiff (env, genv) < 0.5);
            auto yst = stochasticModelSynth (genv, kSineH, 2 * kSineH, 44100, true, replay (golden::toMatrix (golden::load (c, "rands"))));
            auto gyst = golden::load (c, "yst").data;
            REQUIRE (yst.size() == gyst.size());
            CHECK (snrDb (gyst, yst) > 60.0);
        }
    }
}

TEST_CASE ("stochasticModelAnal / Synth match sms-tools (golden)", "[golden][stochastic]")
{
    for (auto c : { "stoc_default", "stoc_linear", "stoc_mel" })
    {
        INFO (c);
        auto p = golden::params (c);
        auto x = golden::load (c, "x").data;
        const int H = std::stoi (p["H"]), N = std::stoi (p["N"]);
        const bool mel = std::stoi (p["melScale"]) == 1;
        const double fs = std::stod (p["fs"]);
        auto env = stochasticModelAnal (x, H, N, std::stod (p["stocf"]), fs, mel);
        auto genv = golden::toMatrix (golden::load (c, "stocEnv"));
        REQUIRE (env.rows == genv.rows);
        REQUIRE (env.cols == genv.cols);
        CHECK (rmsDiff (env, genv) < 0.5);
        CHECK (maxAbsDiff (env.data.data(), genv.data.data(), env.data.size()) < 1e-6);
        auto y = stochasticModelSynth (genv, H, N, fs, mel, replay (golden::toMatrix (golden::load (c, "rands"))));
        auto gy = golden::load (c, "y").data;
        REQUIRE (y.size() == gy.size());
        CHECK (snrDb (gy, y) > 60.0);
    }
}

TEST_CASE ("SPS stochastic envelope and residual-envelope helper (golden)", "[golden][sps]")
{
    for (auto c : { "sps_default", "sps_bh" })
    {
        INFO (c);
        auto p = golden::params (c);
        auto x = golden::load (c, "x").data;
        auto w = golden::load (c, "w").data;
        const double fs = std::stod (p["fs"]), stocf = std::stod (p["stocf"]);
        auto T = sineModelAnal (x, fs, w, std::stoi (p["N"]), kSineH, std::stod (p["t"]), std::stoi (p["maxnSines"]),
                                std::stod (p["minSineDur"]), std::stod (p["freqDevOffset"]), std::stod (p["freqDevSlope"]));
        double maxErr;
        CHECK (countMismatch (T.freq, golden::toMatrix (golden::load (c, "tfreq")), maxErr) == 0);
        auto xr = sineSubtraction (x, kSineNs, kSineH, T.freq, T.mag, T.phase, fs);
        auto env = stochasticModelAnal (xr, kSineH, 2 * kSineH, stocf, fs);
        auto genv = golden::toMatrix (golden::load (c, "stocEnv"));
        REQUIRE (env.rows == genv.rows);
        CHECK (rmsDiff (env, genv) < 0.5);
        auto yst = stochasticModelSynth (genv, kSineH, 2 * kSineH, 44100, true, replay (golden::toMatrix (golden::load (c, "rands"))));
        CHECK (snrDb (golden::load (c, "yst").data, yst) > 60.0);
        auto renv = stochasticResidualAnal (x, kSineNs, kSineH, T.freq, T.mag, T.phase, fs, stocf);
        auto grenv = golden::toMatrix (golden::load (c, "resEnv"));
        REQUIRE (renv.rows == grenv.rows);
        REQUIRE (renv.cols == grenv.cols);
        CHECK (rmsDiff (renv, grenv) < 0.5);
    }
}

TEST_CASE ("every model renders its default sound with default parameters", "[models]")
{
    const char* sounds[] = { "piano", "bendir", "vignesh", "ocean", "bendir", "bendir", "sax-phrase-short", "sax-phrase-short" };
    const char* cases[] = { "stft_default", "sine_default", "harm_default", "stoc_default", "spr_default", "sps_default", "hpr_default", "hps_default" };
    auto ids = modelIds();
    for (size_t i = 0; i < ids.size(); ++i)
    {
        INFO (ids[i] << " " << sounds[i]);
        auto m = createModel (ids[i]);
        REQUIRE (m);
        auto x = golden::load (cases[i], "x").data;
        ModelInput in { std::make_shared<std::vector<double>> (x), 44100.0, 100 + i };
        StageCache cache;
        CancelToken cancel;
        auto r = m->render (in, m->schema().defaults(), cache, cancel);
        REQUIRE (r);
        REQUIRE (r->components.count (Component::output));
        CHECK (r->components.at (Component::output)->size() == x.size());
        CHECK (r->spectrograms.count (r->defaultBackground));
        double e = 0;
        for (float v : *r->components.at (Component::output)) e += (double) v * v;
        CHECK (e > 0);
        for (auto c : m->components()) CHECK (r->components.count (c));
    }
}
