#include <catch2/catch_test_macros.hpp>
#include "params/MidiMap.h"
#include "models/IModel.h"
#include <cmath>

using namespace sms;

TEST_CASE ("relative encoder decoding (MiniLab relative modes)", "[midi]")
{
    CHECK (MidiMap::relativeDelta (65, CcMode::Relative64) == 1);
    CHECK (MidiMap::relativeDelta (63, CcMode::Relative64) == -1);
    CHECK (MidiMap::relativeDelta (1, CcMode::RelativeTwos) == 1);
    CHECK (MidiMap::relativeDelta (127, CcMode::RelativeTwos) == -1);
    CHECK (MidiMap::relativeDelta (64, CcMode::Absolute) == 0);
}

TEST_CASE ("learn binds the first controller and replaces older bindings", "[midi]")
{
    MidiMap m;
    CHECK_FALSE (m.handleLearn (1, 74));
    m.startLearn ("param:t", CcMode::Relative64);
    CHECK (m.isLearning());
    CHECK (m.handleLearn (1, 74));
    CHECK_FALSE (m.isLearning());
    REQUIRE (m.find (1, 74).size() == 1);
    CHECK (m.find (1, 74)[0].target == "param:t");
    CHECK (m.find (2, 74).empty());
    // same controller learned for another target -> moves
    m.startLearn ("param:M", CcMode::Absolute);
    m.handleLearn (1, 74);
    REQUIRE (m.find (1, 74).size() == 1);
    CHECK (m.find (1, 74)[0].target == "param:M");
    CHECK (m.forTarget ("param:t") == nullptr);
    // serialization round trip (saved with the plugin state)
    m.startLearn ("mix.dryWet", CcMode::RelativeTwos);
    m.handleLearn (3, 20);
    MidiMap m2;
    m2.deserialize (m.serialize());
    REQUIRE (m2.mappings.size() == 2);
    CHECK (m2.forTarget ("mix.dryWet")->mode == CcMode::RelativeTwos);
    CHECK (m2.forTarget ("mix.dryWet")->channel == 3);
}

TEST_CASE ("CC values always produce valid parameters after snapping", "[midi]")
{
    auto model = createModel ("sine");
    auto& schema = model->schema();
    ConstraintContext ctx { 44100, 100000 };
    for (auto mode : { CcMode::Absolute, CcMode::Relative64, CcMode::RelativeTwos })
        for (auto& spec : schema.specs)
            for (int value = 0; value < 128; value += 7)
            {
                auto v = schema.defaults();
                ConstraintSolver::solve (schema, v, ctx);
                auto r = ConstraintSolver::dynamicRange (schema, v, spec, ctx);
                v[spec.id] = MidiMap::applyCc (spec, r, v[spec.id], value, mode);
                ConstraintSolver::solve (schema, v, ctx, spec.id);
                INFO (spec.id << " value " << value << " mode " << (int) mode);
                CHECK (ConstraintSolver::validate (schema, v, ctx).empty());
            }
}

TEST_CASE ("absolute CC covers the dynamic range; pow2 for N", "[midi]")
{
    auto model = createModel ("spr");
    auto& schema = model->schema();
    ConstraintContext ctx { 44100, 100000 };
    auto v = schema.defaults();
    auto& n = *schema.find ("N");
    auto r = ConstraintSolver::dynamicRange (schema, v, n, ctx);
    CHECK (MidiMap::applyCc (n, r, v["N"], 0, CcMode::Absolute) == 2048);   // N >= nextPow2(M=2001)
    CHECK (MidiMap::applyCc (n, r, v["N"], 127, CcMode::Absolute) == 16384);
    CHECK (MidiMap::applyCc (n, r, 2048, 65, CcMode::Relative64) == 4096);  // one encoder step = x2
    auto& t = *schema.find ("t");
    auto rt = ConstraintSolver::dynamicRange (schema, v, t, ctx);
    CHECK (MidiMap::applyCc (t, rt, -80, 65, CcMode::Relative64) > -80);
    CHECK (importantParams ("spr").size() == 8);
    for (auto& id : modelIds())
        for (auto& p : importantParams (id)) CHECK (createModel (id)->schema().has (p));
}
