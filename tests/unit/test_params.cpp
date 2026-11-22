#include <catch2/catch_test_macros.hpp>
#include "params/ParamSpec.h"
#include "models/IModel.h"
#include <cmath>

using namespace sms;

static bool isPow2 (double v) { int n = (int) v; return n > 0 && (n & (n - 1)) == 0 && n == v; }

TEST_CASE ("rule 1: N snaps to a power of two in 512..16384", "[params]")
{
    auto m = createModel ("sine");
    auto v = m->schema().defaults();
    ConstraintContext ctx { 44100, 200000 };
    v["N"] = 1000; // sms-tools error scenario
    ConstraintSolver::solve (m->schema(), v, ctx, "N");
    CHECK (isPow2 (v["N"]));
    CHECK (v["N"] >= 2048); // must also stay >= M (2001)
    v["N"] = 100000;
    ConstraintSolver::solve (m->schema(), v, ctx, "N");
    CHECK (v["N"] == 16384);
}

TEST_CASE ("rules 2+3: M odd and N follows M", "[params]")
{
    auto m = createModel ("spr");
    auto v = m->schema().defaults();
    ConstraintContext ctx { 44100, 200000 };
    v["M"] = 3000; // M > N (2048): sms-tools error scenario
    ConstraintSolver::solve (m->schema(), v, ctx, "M");
    CHECK ((int) v["M"] % 2 == 1);
    CHECK (v["N"] >= v["M"]);
    CHECK (isPow2 (v["N"]));
    // moving N below M is clamped back up
    v["N"] = 512;
    ConstraintSolver::solve (m->schema(), v, ctx, "N");
    CHECK (v["N"] >= v["M"]);
    CHECK (ConstraintSolver::validate (m->schema(), v, ctx).empty());
}

TEST_CASE ("rule 11: M never exceeds the file length", "[params]")
{
    auto m = createModel ("sine");
    auto v = m->schema().defaults();
    ConstraintContext ctx { 44100, 1500 };
    ConstraintSolver::solve (m->schema(), v, ctx);
    CHECK (v["M"] <= 1500);
    CHECK ((int) v["M"] % 2 == 1);
    CHECK (ConstraintSolver::validate (m->schema(), v, ctx).empty());
}

TEST_CASE ("STFT: M may be even (sms-tools default 1024); H > 0 and soft overlap warning", "[params]")
{
    auto m = createModel ("stft");
    auto v = m->schema().defaults();
    ConstraintContext ctx { 44100, 200000 };
    ConstraintSolver::solve (m->schema(), v, ctx);
    CHECK (v["M"] == 1024);
    v["H"] = 0;
    ConstraintSolver::solve (m->schema(), v, ctx, "H");
    CHECK (v["H"] >= 1);
    v["H"] = 1000; // > M/(Bs/2) = 512 for hamming -> soft warning, allowed
    ConstraintSolver::solve (m->schema(), v, ctx, "H");
    CHECK (v["H"] == 1000);
    auto w = ConstraintSolver::softWarnings (m->schema(), v, ctx);
    REQUIRE (w.size() == 1);
    CHECK (w[0].id == "H");
}

TEST_CASE ("snap: int, float step, choice", "[params]")
{
    ParamSpec s; s.type = ParamType::Int; s.hardMin = -150; s.hardMax = 0;
    CHECK (ConstraintSolver::snap (s, -80.4, { -150, 0 }) == -80);
    CHECK (ConstraintSolver::snap (s, 5, { -150, 0 }) == 0);
    ParamSpec f; f.type = ParamType::Float; f.hardMin = 0; f.hardMax = 1; f.step = 0.001;
    CHECK (std::fabs (ConstraintSolver::snap (f, 0.02049, { 0, 1 }) - 0.020) < 1e-12);
    CHECK (ConstraintSolver::snap (f, NAN, { 0, 1 }) == f.def);
    ParamSpec c; c.type = ParamType::Choice; c.choices = { "a", "b", "c" }; c.hardMax = 2;
    CHECK (ConstraintSolver::snap (c, 7, { 0, 2 }) == 2);
}

TEST_CASE ("rules 6, 7, 9 with a synthetic harmonic/stochastic schema", "[params]")
{
    ParamSpec mn; mn.id = "minf0"; mn.type = ParamType::Int; mn.def = 130; mn.hardMin = 0; mn.hardMax = 20000;
    ParamSpec mx; mx.id = "maxf0"; mx.type = ParamType::Int; mx.def = 300; mx.hardMin = 1; mx.hardMax = 20000;
    ParamSpec sf; sf.id = "stocf"; sf.type = ParamType::Float; sf.def = 0.2; sf.hardMin = 0.001; sf.hardMax = 1; sf.step = 0.0001;
    ParamSpec M; M.id = "M"; M.type = ParamType::Int; M.def = 601; M.hardMin = 3; M.hardMax = 16383; M.quant = Quantizer::Odd;
    ParameterSchema schema ({ M, mn, mx, sf });
    auto v = schema.defaults();
    ConstraintContext ctx8k { 8000, 100000 }; // 8 kHz file
    v["maxf0"] = 5000; // >= fs/2: sms-tools error scenario
    ConstraintSolver::solve (schema, v, ctx8k, "maxf0");
    CHECK (v["maxf0"] < 4000);
    v["minf0"] = 4500;
    ConstraintSolver::solve (schema, v, ctx8k, "minf0");
    CHECK (v["minf0"] < v["maxf0"]);
    CHECK (v["maxf0"] < 4000);
    v["stocf"] = 0.02; // sms-tools error scenario (SPS/HPS: needs >= 0.0233)
    ConstraintSolver::solve (schema, v, ctx8k, "stocf");
    CHECK (v["stocf"] >= 0.0233 - 1e-12);
    CHECK ((int) (v["stocf"] * 129) >= 3);
    CHECK (ConstraintSolver::validate (schema, v, ctx8k).empty());
}

TEST_CASE ("rule 4 soft warning: M < Bs*fs/minf0", "[params]")
{
    ParamSpec w; w.id = "window"; w.type = ParamType::Choice; w.choices = { "rectangular", "hann", "hamming", "blackman", "blackmanharris" }; w.def = 3; w.hardMax = 4;
    ParamSpec M; M.id = "M"; M.type = ParamType::Int; M.def = 601; M.hardMin = 3; M.hardMax = 16383; M.quant = Quantizer::Odd;
    ParamSpec mn; mn.id = "minf0"; mn.type = ParamType::Int; mn.def = 350; mn.hardMax = 20000;
    ParamSpec nh; nh.id = "nH"; nh.type = ParamType::Int; nh.def = 100; nh.hardMin = 1; nh.hardMax = 500;
    ParameterSchema schema ({ w, M, mn, nh });
    auto v = schema.defaults();
    ConstraintContext ctx { 44100, 100000 };
    auto warn = ConstraintSolver::softWarnings (schema, v, ctx);
    // blackman Bs=6: 6*44100/350 = 756 > 601 -> warning. nH 100 > floor(22050/350)=63 -> warning (rule 8)
    REQUIRE (warn.size() == 2);
    CHECK (warn[0].id == "M");
    CHECK (warn[1].id == "nH");
}
