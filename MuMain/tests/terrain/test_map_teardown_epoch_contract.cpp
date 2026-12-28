// Purpose: verify mapGeneration bumps reset cached Step::Pass state on teardown.
// Entry points: standalone C++20 doctest cases for Render::Effects::Step::Run.
// Collaborators: Render/Effects/EffectStep.h.
// Invariant: bumping mapGeneration drops cached replay commands even if world, scene and worldTime stay unchanged.
#include "doctest.h"

#include <cstdint>
#include "Render/Effects/EffectStep.h"

namespace
{
int replayCount = 0;

struct GenerationGuard
{
    std::uint64_t saved = Render::Effects::Step::mapGeneration;
    ~GenerationGuard() { Render::Effects::Step::mapGeneration = saved; }
};
}

namespace Render::Effects::Step
{
void Replay(const Command&)
{
    ++replayCount;
}
}

TEST_CASE("bumping mapGeneration resets a populated Step::Pass even when world, scene and worldTime stay unchanged")
{
    using namespace Render::Effects;
    const GenerationGuard guard;
    replayCount = 0;

    Step::Pass pass;
    float frameScale = 1.0f;
    double worldTime = 0.0;
    constexpr int world = 0;
    constexpr int scene = 5;
    int updateCalls = 0;
    constexpr float origin[3]{10.0f, 20.0f, 30.0f};
    constexpr float color[3]{1.0f, 0.5f, 0.25f};

    auto recordEffect = [&]()
    {
        ++updateCalls;
        Step::Record(Step::Kind::AddLight, 120, 0, 1.0f, 0.0f, origin, color);
    };

    Step::Run(pass, frameScale, worldTime, world, scene, recordEffect);
    CHECK(updateCalls == 0);
    CHECK(pass.output.empty());

    worldTime = Step::Clock::Period;
    Step::Run(pass, frameScale, worldTime, world, scene, recordEffect);
    CHECK(updateCalls == 1);
    REQUIRE(pass.output.size() == 1);
    CHECK(replayCount == 0);

    worldTime = Step::Clock::Period + 10.0;
    Step::Run(pass, frameScale, worldTime, world, scene, recordEffect);
    CHECK(updateCalls == 1);
    CHECK(replayCount == 1);
    REQUIRE(pass.output.size() == 1);

    ++Step::mapGeneration;
    Step::Run(pass, frameScale, worldTime, world, scene, recordEffect);
    CHECK(pass.epoch == Step::mapGeneration);
    CHECK(pass.output.empty());
    CHECK(updateCalls == 1);
    CHECK(replayCount == 1);
}
