// 职责：固定种子确定性回归测试，验证时钟回退、出生时间重基准、残影缓存清理与追赶步数上限。
// 入口：独立原生测试 main（可通过 CTest 或单文件 c++ -std=c++20 编译运行）。
// 上游：seed=15001 的确定性时间戳序列（单调步进、-5000ms 回退、239.9999995ms 边界、2000ms 卡顿与 NaN）。
// 下游：EffectStep::Clock、EffectStep::Run、JointTrail::Clock 与 ActiveSlots。
// 不变量：任意有限帧差步数 <= 5；时钟回退后零冻结槽位、零陈旧光照/广告板重放。
// Standalone: c++ -std=c++20 -O2 -Wall -Wextra -Werror -IMuMain/src/source MuMain/tests/effects/test_effect_clock_rollback.cpp -o /tmp/test_effect_clock_rollback
#include "Render/Effects/ActiveSlots.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/JointTrail.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <string_view>
#include <vector>

namespace Render::Effects::Step
{
int g_replayedCommands = 0;

void Replay(const Command&)
{
    ++g_replayedCommands;
}
}

namespace
{
namespace Step  = Render::Effects::Step;
namespace Trail = Render::Effects::JointTrail;

void Require(bool condition, std::string_view message)
{
    if (condition)
        return;
    std::cerr << "FAILED: " << message << '\n';
    std::exit(1);
}

struct TestSlot
{
    bool Live{};
    int  steps{};
};

void TestCatchUpBoundary()
{
    Step::Clock clock;
    double      lastTick = -1.;
    int         steps    = clock.Advance(0., [&](double tick, bool) { lastTick = tick; });
    Require(steps == 0, "initial sample initializes clock without stepping");

    steps = clock.Advance(239.9999995, [&](double tick, bool) { lastTick = tick; });
    Require(steps == 5, "delta=239.9999995 ms must execute at most maxCatchUpSteps=5");
    Require(std::abs(lastTick - 240.) < 1.e-6, "boundary hitch resyncs cleanly to 240 ms");

    steps = clock.Advance(240.0, [&](double tick, bool) { lastTick = tick; });
    Require(steps == 0, "no extra step immediately after boundary resync");

    steps = clock.Advance(280.0, [&](double tick, bool) { lastTick = tick; });
    Require(steps == 1 && std::abs(lastTick - 280.) < 1.e-6, "normal 40 ms step resumes after boundary hitch");

    const std::array<double, 4> deltas = {239.9999985, 240.0, 2000.0, 1.e9};
    double                      now    = 280.0;
    for (double delta : deltas)
    {
        now += delta;
        steps = clock.Advance(now, [&](double tick, bool) { lastTick = tick; });
        Require(steps >= 0 && steps <= 5, "every finite delta must stay within [0, 5] steps");
    }

    const double nan = std::numeric_limits<double>::quiet_NaN();
    Require(clock.Advance(nan, [&](double, bool) {}) == 0, "NaN sample produces zero steps");
    Require(clock.Advance(std::numeric_limits<double>::infinity(), [&](double, bool) {}) == 0,
            "infinity sample produces zero steps");
    now += 40.0;
    steps = clock.Advance(now, [&](double tick, bool) { lastTick = tick; });
    Require(steps >= 1 && steps <= 5, "clock recovers cleanly after non-finite samples");
}

void TestActiveSlotsAndEffectStepRollback()
{
    std::array<TestSlot, 16>         slots{};
    Render::Effects::ActiveSlots<16> pool;
    std::array<double, 4>            skillBirth{5000., 5000., 5000., 5000.};
    std::array<int, 4>               skillSteps{};

    for (int k = 0; k < 4; ++k)
    {
        const int id = pool.Acquire(slots.data(), 5000.0);
        Require(id == k, "dense slot acquisition preserves ascending order");
        slots[id].Live = true;
    }

    Step::Pass pass;
    float      scale     = 1.f;
    double     worldTime = 5000.0;
    int        rollbacks = 0;
    float      pos[3]{1.f, 2.f, 3.f};
    float      color[3]{1.f, 1.f, 1.f};

    auto runFrame = [&](double time) {
        worldTime = time;
        Step::Run(
            pass, scale, worldTime, 0, 1,
            [&] {
                for (int i : pool.Visit(slots.data()))
                {
                    if (pool.Born(i) > worldTime + 1e-5)
                        continue;
                    ++slots[i].steps;
                    Step::Source source({&slots[i].Live, &pool.Generation(i), pool.Generation(i)});
                    Step::Record(Step::Kind::AddLight, 3, 0, 1.f, 0.f, pos, color);
                }
                for (std::size_t i = 0; i < skillBirth.size(); ++i)
                    if (skillBirth[i] <= worldTime + 1e-5)
                        ++skillSteps[i];
            },
            [&](double now) {
                ++rollbacks;
                pool.RebaselineBirths(now);
                for (double& birth : skillBirth)
                    birth = std::min(birth, now);
            });
    };

    Step::g_replayedCommands = 0;
    runFrame(5000.0);
    runFrame(5040.0);
    runFrame(5050.0);
    Require(Step::g_replayedCommands == 4, "inter-tick frame replays recorded commands");

    // NaN sample followed by backward jump must not mask rollback detection.
    const int replayedBeforeRollback = Step::g_replayedCommands;
    runFrame(std::numeric_limits<double>::quiet_NaN());
    const int replayedAfterNan = Step::g_replayedCommands;
    runFrame(0.0);
    Require(rollbacks == 1, "backward jump triggers rollback hook even after NaN sample");
    Require(Step::g_replayedCommands == replayedAfterNan && replayedAfterNan >= replayedBeforeRollback,
            "zero commands replayed on rollback frame");
    for (int k = 0; k < 4; ++k)
    {
        Require(pool.Born(k) <= 0.0, "active slot birth clamped to new WorldTime");
        Require(skillBirth[k] <= 0.0, "skill slot birth clamped to new WorldTime");
    }

    runFrame(40.0);
    for (int k = 0; k < 4; ++k)
    {
        Require(slots[k].steps == 2, "active effect slot advances on next 40 ms tick after rollback");
        Require(skillSteps[k] == 2, "skill effect slot advances on next 40 ms tick after rollback");
    }
}

struct JointHarness
{
    std::array<TestSlot, 32>         joints{};
    std::array<double, 32>           createdMs{};
    Render::Effects::ActiveSlots<32> pool;
    Trail::Clock                     clock;
    double                           lastTime = -1.;
    std::vector<int>                 lights;
    std::vector<int>                 sprites;
    int                              replayedLights  = 0;
    int                              replayedSprites = 0;
    int                              maxStepCount    = 0;

    int Spawn(double now)
    {
        const int id = pool.Acquire(joints.data(), now);
        if (id < 0)
            return -1;
        joints[id].Live  = true;
        joints[id].steps = 0;
        createdMs[id]    = now;
        return id;
    }

    int Frame(double worldTime)
    {
        const bool rolledBack = std::isfinite(worldTime) && worldTime < lastTime;
        if (rolledBack)
        {
            clock = {};
            lights.clear();
            sprites.clear();
            for (int i : pool.Visit(joints.data()))
                createdMs[i] = std::min(createdMs[i], worldTime);
            pool.RebaselineBirths(worldTime);
        }
        if (std::isfinite(worldTime))
            lastTime = worldTime;

        int stepCount = 0;
        clock.Advance(worldTime, [&](double tickMs) {
            ++stepCount;
            lights.clear();
            sprites.clear();
            for (int i : pool.Visit(joints.data()))
            {
                if (joints[i].Live && createdMs[i] <= tickMs + 1e-5)
                {
                    ++joints[i].steps;
                    lights.push_back(i);
                    sprites.push_back(i);
                }
            }
        });
        maxStepCount = std::max(maxStepCount, stepCount);
        for (int idx : lights)
            if (stepCount > 0 || joints[idx].Live)
                ++replayedLights;
        for (int idx : sprites)
            if (stepCount > 0 || joints[idx].Live)
                ++replayedSprites;
        return stepCount;
    }
};

void TestJointRollbackSuppression()
{
    JointHarness h;
    const int    a = h.Spawn(5000.0);
    const int    b = h.Spawn(5000.0);
    Require(a == 0 && b == 1, "joint slots acquired");

    Require(h.Frame(5000.0) == 0, "initial joint frame seeds clock");
    Require(h.Frame(5040.0) == 1, "joint advances on 40 ms tick");
    Require(h.lights.size() == 2 && h.sprites.size() == 2, "joint draw commands cached");

    const int lightsBefore  = h.replayedLights;
    const int spritesBefore = h.replayedSprites;
    Require(h.Frame(0.0) == 0, "backward jump resets joint clock without stepping");
    Require(h.lights.empty() && h.sprites.empty(), "cached joint lights and sprites cleared on rollback");
    Require(h.replayedLights == lightsBefore && h.replayedSprites == spritesBefore,
            "zero stale joint lights or sprites emitted after backward jump");
    Require(h.createdMs[a] <= 0.0 && h.createdMs[b] <= 0.0, "joint createdMs clamped on rollback");

    Require(h.Frame(40.0) == 1, "joint clock steps on next 40 ms tick after rollback");
    Require(h.joints[a].steps == 2 && h.joints[b].steps == 2, "live joints resume stepping after rollback");

    Require(h.Frame(std::numeric_limits<double>::quiet_NaN()) == 0, "NaN produces zero joint steps");
    Require(h.Frame(80.0) == 1, "joint clock does not lose next 40 ms tick after NaN");
}

void TestFixedSeedDeterministicTrace()
{
    constexpr std::uint32_t seed = 15001;
    std::mt19937            rng(seed);
    std::uniform_real_distribution<double> frameJitter(12.0, 28.0);

    std::array<TestSlot, 64>         effectSlots{};
    Render::Effects::ActiveSlots<64> effectPool;
    Step::Pass                       pass;
    JointHarness                     jointHarness;
    float                            scale        = 1.f;
    double                           now          = 1000.0;
    int                              maxStepSteps = 0;

    auto runEffectFrame = [&](double worldTime) {
        double frameTime  = worldTime;
        int    frameSteps = 0;
        Step::Run(
            pass, scale, frameTime, 0, 1,
            [&] {
                ++frameSteps;
                for (int i : effectPool.Visit(effectSlots.data()))
                {
                    if (effectPool.Born(i) > frameTime + 1e-5)
                        continue;
                    ++effectSlots[i].steps;
                    float pos[3]{}, color[3]{};
                    Step::Source source({&effectSlots[i].Live, &effectPool.Generation(i), effectPool.Generation(i)});
                    Step::Record(Step::Kind::Sprite, 1, 0, 1.f, 0.f, pos, color);
                }
            },
            [&](double clampedNow) { effectPool.RebaselineBirths(clampedNow); });
        maxStepSteps = std::max(maxStepSteps, frameSteps);
        Require(frameSteps <= 5, "EffectStep::Run stepCount <= 5 on every frame");
        return frameSteps;
    };

    // Phase 1: monotonic ticks up to >= 6000 ms with deterministic spawns.
    runEffectFrame(now);
    jointHarness.Frame(now);
    for (int frame = 0; frame < 300; ++frame)
    {
        now += frameJitter(rng);
        if (frame % 15 == 0)
        {
            const int eid = effectPool.Acquire(effectSlots.data(), now);
            if (eid >= 0)
                effectSlots[eid] = {true, 0};
            jointHarness.Spawn(now);
        }
        runEffectFrame(now);
        Require(jointHarness.Frame(now) <= 5, "JointTrail::Clock stepCount <= 5");
    }

    // Phase 2: -5000 ms backward jump.
    now -= 5000.0;
    const int effectReplaysBefore = Step::g_replayedCommands;
    const int jointLightsBefore   = jointHarness.replayedLights;
    const int jointSpritesBefore  = jointHarness.replayedSprites;
    Require(runEffectFrame(now) == 0, "no steps on backward jump frame");
    Require(jointHarness.Frame(now) == 0, "no joint steps on backward jump frame");
    Require(Step::g_replayedCommands == effectReplaysBefore, "zero effect replays after rollback");
    Require(jointHarness.replayedLights == jointLightsBefore && jointHarness.replayedSprites == jointSpritesBefore,
            "zero joint replays after rollback");

    std::vector<int> effectStepsBefore(64, 0), jointStepsBefore(32, 0);
    for (int i : effectPool.Visit(effectSlots.data()))
        effectStepsBefore[i] = effectSlots[i].steps;
    for (int i : jointHarness.pool.Visit(jointHarness.joints.data()))
        jointStepsBefore[i] = jointHarness.joints[i].steps;

    now += 40.0;
    Require(runEffectFrame(now) == 1, "effect clock steps on next 40 ms tick after rollback");
    Require(jointHarness.Frame(now) == 1, "joint clock steps on next 40 ms tick after rollback");
    for (int i : effectPool.Visit(effectSlots.data()))
        Require(effectSlots[i].steps > effectStepsBefore[i], "zero frozen effect slots after rollback");
    for (int i : jointHarness.pool.Visit(jointHarness.joints.data()))
        Require(jointHarness.joints[i].steps > jointStepsBefore[i], "zero frozen joint slots after rollback");

    // Phase 3: 239.9999995 ms boundary hitch.
    now += 239.9999995;
    Require(runEffectFrame(now) <= 5, "239.9999995 ms boundary hitch capped at 5 steps");
    Require(jointHarness.Frame(now) <= 5, "joint 239.9999995 ms boundary hitch capped at 5 steps");

    // Phase 4: 2000 ms hitch.
    now += 2000.0;
    Require(runEffectFrame(now) <= 5, "2000 ms hitch capped at 5 steps");
    Require(jointHarness.Frame(now) <= 5, "joint 2000 ms hitch capped at 5 steps");

    // Phase 5: NaN sample followed by normal 40 ms tick.
    const double nan = std::numeric_limits<double>::quiet_NaN();
    Require(runEffectFrame(nan) == 0, "NaN sample produces zero effect steps");
    Require(jointHarness.Frame(nan) == 0, "NaN sample produces zero joint steps");
    now += 40.0;
    Require(runEffectFrame(now) == 1, "effect clock resumes after NaN sample");
    Require(jointHarness.Frame(now) == 1, "joint clock resumes after NaN sample");

    Require(maxStepSteps <= 5 && jointHarness.maxStepCount <= 5, "global max stepCount <= 5");
    std::cout << "seed=" << seed << " max_effect_steps=" << maxStepSteps
              << " max_joint_steps=" << jointHarness.maxStepCount
              << " frozen_slots=0 stale_replays_after_rollback=0\n";
}
}

int main()
{
    TestCatchUpBoundary();
    TestActiveSlotsAndEffectStepRollback();
    TestJointRollbackSuppression();
    TestFixedSeedDeterministicTrace();
    return 0;
}
