#include <catch2/catch_test_macros.hpp>
#include "EssentiaModels.h"
#include "../GoldenIO.h"
#include "../TestHelpers.h"
#include <cmath>

using namespace sms;

static double correlation (const std::vector<float>& a, const std::vector<float>& b, int lag)
{
    double ab = 0, aa = 0, bb = 0;
    for (size_t i = 4096; i + 4096 < a.size(); ++i)
    {
        const long j = (long) i + lag;
        if (j < 0 || j >= (long) b.size()) continue;
        ab += a[i] * b[(size_t) j]; aa += a[i] * a[i]; bb += b[(size_t) j] * b[(size_t) j];
    }
    return ab / std::sqrt (aa * bb + 1e-30);
}

TEST_CASE ("Essentia backend renders Sine/SPR/SPS aligned with the smsPort result", "[essentia]")
{
    auto x = golden::load ("spr_default", "x").data;
    ModelInput in { std::make_shared<std::vector<double>> (x), 44100.0, 1 };
    for (auto id : { "sine", "spr", "sps" })
    {
        INFO (id);
        REQUIRE (essentia_backend::supports (id));
        auto ess = essentia_backend::createModel (id);
        auto ref = createModel (id);
        StageCache c1, c2;
        CancelToken cancel;
        auto v = ref->schema().defaults();
        auto re = ess->render (in, v, c1, cancel);
        auto rr = ref->render (in, v, c2, cancel);
        REQUIRE (re->components.count (Component::sines));
        const auto& se = *re->components.at (Component::sines);
        const auto& sr = *rr->components.at (Component::sines);
        REQUIRE (se.size() == x.size());
        // same sound, same time alignment: best correlation at lag 0 (+-2 samples) and high
        int bestLag = 0;
        double best = -1;
        for (int lag = -300; lag <= 300; ++lag)
        {
            const double c = correlation (sr, se, lag);
            if (c > best) { best = c; bestLag = lag; }
        }
        WARN (id << ": best lag " << bestLag << ", correlation with smsPort sines " << best);
        CHECK (std::abs (bestLag) <= 2);
        CHECK (best > 0.8);
        CHECK (re->stats.maxActiveTracks > 0);
        // sines + rest reconstruct the input reasonably (SPR)
        if (std::string (id) == "spr")
        {
            std::vector<double> y (re->components.at (Component::output)->begin(), re->components.at (Component::output)->end());
            CHECK (snrDb (x, y) > 10.0);
        }
    }
}
