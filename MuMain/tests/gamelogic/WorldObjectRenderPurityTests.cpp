// Purpose: challenge real world passes with zero, one and six submissions per tick.
// Entry points: Simulate and the idempotence test.
// Collaborators: Real MoveObjects, real RenderObjects passes and synthetic map endpoints.
// Invariant: Frame values, prop fields, links and the subsequent RNG sequence must match.

#include "doctest.h"
#include "WorldPassFixture.h"
#include "Render/Effects/OwnerLease.h"

#include <cstdint>

namespace
{
struct Observation
{
    float effect;
    std::array<int, 16> nextRandom{};
    std::vector<std::array<float, 12>> state;
    bool operator==(const Observation&) const = default;
};

Observation Capture()
{
    Observation result{Time_Effect, {}, {}};
    for (auto& key : result.nextRandom)
        key = std::rand();
    for (const auto& o : WorldTest::props)
        result.state.push_back({o.Timer, o.BlendMeshLight, o.AlphaTarget, o.Alpha, o.Position[0], o.Position[1],
            o.Position[2], float(o.Visible), float(o.Live), o.AnimationFrame, float(o.CurrentAction), float(o.PKKey)});
    return result;
}

Observation Simulate(int passes, int world)
{
    WorldTest::ResetGrid(world, 5200);
    std::srand(23171);
    for (int frame = 0; frame < 35; ++frame)
    {
        WorldTime = double(frame + 1) * 40.0;
        MoveObjects();
        for (int pass = 0; pass < passes; ++pass)
            WorldTest::EvaluatePasses();
    }
    return Capture();
}
}

TEST_CASE("world objects - opaque and after-character repetitions leave simulation and RNG unchanged")
{
    for (int world : {0, 34, 39, 51, 57, 63, 66, 73, 74})
    {
        CAPTURE(world);
        const auto baseline = Simulate(0, world);
        CHECK(baseline == Simulate(1, world));
        CHECK(baseline == Simulate(6, world));
    }
}

TEST_CASE("world objects - reference ticks own castle smoke, action position and login fade")
{
    WorldTest::ResetGrid(73, 5200);
    const auto before = Capture();
    WorldTime = 40;
    MoveObjects();
    const auto after = Capture();
    CHECK(Time_Effect == 1.0f);
    CHECK(before.state != after.state);
    CHECK(WorldObject::visibleObjects > 0);
    float timer = 0;
    CHECK_FALSE(WorldObject::AdvanceSmokeTimer(timer, 0, false));
    CHECK(WorldObject::AdvanceSmokeTimer(timer, 0, true));
    CHECK(timer == 1.0f);
}

TEST_CASE("world objects - projected legacy fields are visible during a draw and restored on exit")
{
    WorldTest::ResetGrid(51, 0);
    auto& object = WorldTest::props[5];
    const auto position = std::to_array(object.Position);
    const float light = object.BlendMeshLight;
    {
        WorldObject::ScopedDrawFields borrowed(object);
        object.BlendMeshLight = 9.0f;
        object.Position[0] += 7.5f;
        CHECK(object.Position[0] == position[0] + 7.5f);
    }
    CHECK(std::to_array(object.Position) == position);
    CHECK(object.BlendMeshLight == light);
}

TEST_CASE("world objects - monotonic generation registry distinguishes recycled object addresses")
{
    namespace FX = Render::Effects;
    OBJECT& slot = WorldTest::props[0];

    const std::uint64_t genA = FX::NextWorldObjectGeneration();
    const std::uint64_t genB = FX::NextWorldObjectGeneration();
    CHECK(genA != 0u);
    CHECK(genB > genA);

    FX::RegisterWorldObjectGeneration(&slot, genA);
    CHECK(FX::LookupWorldObjectGeneration(&slot) == genA);

    FX::UnregisterWorldObjectGeneration(&slot);
    CHECK(FX::LookupWorldObjectGeneration(&slot) == 0u);

    FX::RegisterWorldObjectGeneration(&slot, genB);
    CHECK(FX::LookupWorldObjectGeneration(&slot) == genB);
    FX::UnregisterWorldObjectGeneration(&slot);
}
