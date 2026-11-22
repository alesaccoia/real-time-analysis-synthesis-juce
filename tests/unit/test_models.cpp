#include <catch2/catch_test_macros.hpp>
#include "models/IModel.h"
#include "../GoldenIO.h"
#include "../TestHelpers.h"
#include <cmath>

using namespace sms;

static ModelInput goldenInput (const char* c, uint64_t id)
{
    auto x = golden::load (c, "x").data;
    return { std::make_shared<std::vector<double>> (x), std::stod (golden::params (c)["fs"]), id };
}

TEST_CASE ("SPR model render matches sms-tools sprModel and reuses the stage cache", "[models][golden]")
{
    auto m = createModel ("spr");
    auto in = goldenInput ("spr_default", 7);
    StageCache cache;
    CancelToken cancel;
    auto v = m->schema().defaults();
    auto r = m->render (in, v, cache, cancel);
    REQUIRE (r->components.count (Component::sines));
    REQUIRE (r->components.count (Component::residual));
    auto gxr = golden::load ("spr_default", "xr").data;
    std::vector<double> xr (r->components.at (Component::residual)->begin(), r->components.at (Component::residual)->end());
    CHECK (snrDb (gxr, xr) > 60.0);
    CHECK (r->spectrograms.count ("residual"));
    CHECK (r->defaultBackground == "residual");

    // changing t must not recompute the spectra
    v["t"] = -70;
    auto r2 = m->render (in, v, cache, cancel);
    for (auto& [name, ms] : r2->stats.stageMs)
        if (name == "spectra" || name == "inputImage") CHECK (ms == 0.0);
    // changing minSineDur keeps peaks and tracks
    v["minSineDur"] = 0.05;
    auto r3 = m->render (in, v, cache, cancel);
    for (auto& [name, ms] : r3->stats.stageMs)
        if (name == "peaks" || name == "tracks") CHECK (ms == 0.0);
}

TEST_CASE ("cancelled render throws and stores nothing", "[models]")
{
    auto m = createModel ("sine");
    auto in = goldenInput ("sine_default", 9);
    StageCache cache;
    CancelToken cancel;
    cancel.cancelled = true;
    CHECK_THROWS_AS (m->render (in, m->schema().defaults(), cache, cancel), RenderCancelled);
    cancel.cancelled = false;
    auto r = m->render (in, m->schema().defaults(), cache, cancel);
    for (auto& [name, ms] : r->stats.stageMs)
        if (name == "spectra") CHECK (ms > 0.0); // recomputed: nothing partial was cached
}

TEST_CASE ("invalid parameters never reach the DSP", "[models]")
{
    auto m = createModel ("sine");
    auto in = goldenInput ("sine_default", 11);
    StageCache cache;
    CancelToken cancel;
    auto v = m->schema().defaults();
    v["N"] = 1000;
    CHECK_THROWS_AS (m->render (in, v, cache, cancel), std::runtime_error);
    v = m->schema().defaults();
    v["M"] = 4001; // > N
    CHECK_THROWS_AS (m->render (in, v, cache, cancel), std::runtime_error);
}

TEST_CASE ("STFT model output equals stft() of sms-tools", "[models][golden]")
{
    auto m = createModel ("stft");
    auto in = goldenInput ("stft_default", 13);
    StageCache cache;
    CancelToken cancel;
    auto r = m->render (in, m->schema().defaults(), cache, cancel);
    auto gy = golden::load ("stft_default", "y").data;
    auto& y = *r->components.at (Component::output);
    double e = 0;
    for (size_t i = 0; i < std::min (y.size(), gy.size()); ++i) e = std::max (e, std::fabs (y[i] - gy[i]));
    CHECK (e < 1e-5);
    CHECK (y.size() == in.x->size());
}

TEST_CASE ("parallel rendering is deterministic", "[models]")
{
    for (auto id : { "spr", "hps", "stochastic" })
    {
        INFO (id);
        auto m = createModel (id);
        const char* c = std::string (id) == "stochastic" ? "stoc_default" : std::string (id) == "hps" ? "hps_default" : "spr_default";
        auto in = goldenInput (c, 21);
        StageCache c1, c2;
        CancelToken cancel;
        auto a = m->render (in, m->schema().defaults(), c1, cancel);
        auto b = m->render (in, m->schema().defaults(), c2, cancel);
        CHECK (*a->components.at (Component::output) == *b->components.at (Component::output));
    }
}
