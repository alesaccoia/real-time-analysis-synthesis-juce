#include <catch2/catch_test_macros.hpp>
#include "dsp/Windows.h"
#include "../GoldenIO.h"
#include "../TestHelpers.h"

using namespace sms::dsp;

TEST_CASE ("periodic windows match scipy get_window (golden)", "[golden][windows]")
{
    for (auto c : { "stft_default", "stft_bh", "stft_hann", "sine_blackman", "sine_rect" })
    {
        auto p = golden::params (c);
        REQUIRE (! p.empty());
        WindowType t;
        REQUIRE (windowFromName (p["window"], t));
        auto w = getWindow (t, std::stoi (p["M"]));
        auto g = golden::load (c, "w");
        REQUIRE (g.ok);
        REQUIRE (w.size() == g.data.size());
        CHECK (maxAbsDiff (w.data(), g.data.data(), w.size()) < 1e-14);
    }
}

TEST_CASE ("symmetric triang and blackmanharris", "[windows]")
{
    auto t = triangSym (4); // scipy: [0.25, 0.75, 0.75, 0.25]
    REQUIRE (t.size() == 4);
    CHECK (t[0] == 0.25); CHECK (t[1] == 0.75); CHECK (t[3] == 0.25);
    auto t5 = triangSym (5); // [1/3, 2/3, 1, 2/3, 1/3]
    CHECK (std::fabs (t5[2] - 1.0) < 1e-15);
    CHECK (std::fabs (t5[0] - 1.0 / 3.0) < 1e-15);
    auto bh = blackmanharrisSym (512);
    CHECK (std::fabs (bh[0] - 6e-5) < 1e-12);
    CHECK (std::fabs (bh[0] - bh[511]) < 1e-15);
}
