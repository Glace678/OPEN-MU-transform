// 职责：在真实引擎入口验证十秒生态锁步、显示位姿恢复和卡顿预算。
// 不变量：不把简化运动物体当作 GOBoid；只为无窗口进程提供游戏配置。
#include "stdafx.h"
#include "Engine/AI/GOBoidInternal.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Physics/FixedStep.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneConstants.h"
#include "UI/NewUI/Options/NewUIOptionWindow.h"
#include "World/MapInfra/MapManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string_view>

extern EGameScene SceneFlag;
extern WORD TerrainWall[TERRAIN_SIZE * TERRAIN_SIZE];
extern float BackTerrainHeight[TERRAIN_SIZE * TERRAIN_SIZE];

int RunBoidNeighborBenchmark();
bool VerifyBoidSlotReuse();

extern "C" SEASON3B::CNewUIOptionWindow* __wrap__ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv(const void*)
{
    static SEASON3B::CNewUIOptionWindow option;
    option.SetRenderAllEffects(true);
    return &option;
}

namespace
{
constexpr double startMs = 1000.0;
constexpr double periodMs = 40.0;
constexpr int matchTicks = 250;
constexpr float comparisonTolerance = 1.e-5f;
constexpr auto poseWidth = 12U;
constexpr auto entityCount = MAX_BOIDS + MAX_FISHS + MAX_MOUNTS;
using States = std::array<std::array<float, poseWidth>, entityCount>;
using Recording = std::array<States, matchTicks + 1>;
using Position = std::array<float, 3>;

Action_t animation{};

void Reset(int world)
{
    DeleteBoids();
    // 坐骑在接收网络/界面创建指令时按旧规则选择初始偏移；各次输入保持一致。
    std::srand(314159);
    SceneFlag = MAIN_SCENE;
    gMapManager.WorldActive = world;
    Hero->Object.Initialize();
    Hero->Object.Live = true;
    Hero->Object.Type = MODEL_PLAYER;
    Hero->Object.Kind = KIND_PLAYER;
    Hero->SafeZone = false;
    Vector(6000.f, 6000.f, 100.f, Hero->Object.Position);
    std::fill(std::begin(TerrainWall), std::end(TerrainWall), 0);
    std::fill(std::begin(BackTerrainHeight), std::end(BackTerrainHeight), 0.f);
    for (int slot = 0; slot < MAX_FISHS; ++slot)
        Fishs[slot].Initialize();

    DeleteMount(&Hero->Object);
    for (int slot = 0; slot < MAX_MOUNTS; ++slot)
        Mounts[slot].Initialize();
    CreateMount(MODEL_IMP, Hero->Object.Position, &Hero->Object, 0, 0);
}

void MoveSceneActors(double elapsedMs, double frameMs)
{
    WorldTime = startMs + elapsedMs;
    FPS_ANIMATION_FACTOR = static_cast<float>(std::min(1.0, frameMs / periodMs));
    MoveBoids();
    MoveFishs();
    MoveMounts();
}

std::array<float, poseWidth> State(const OBJECT& o)
{
    if (!o.Live)
        return {};
    return {
        o.Position[0], o.Position[1], o.Position[2], o.Angle[0], o.Angle[1], o.Angle[2],
        o.Direction[0], o.Direction[1], o.Direction[2], o.AnimationFrame, o.Velocity,
        static_cast<float>(o.Type) + 1.f,
    };
}

States Snapshot()
{
    States states{};
    for (int slot = 0; slot < MAX_BOIDS; ++slot)
        states[slot] = State(Boids[slot]);
    for (int slot = 0; slot < MAX_FISHS; ++slot)
        states[MAX_BOIDS + slot] = State(Fishs[slot]);
    for (int slot = 0; slot < MAX_MOUNTS; ++slot)
        states[MAX_BOIDS + MAX_FISHS + slot] = State(Mounts[slot]);
    return states;
}

Position ReadPosition(const OBJECT& o)
{
    return {o.Position[0], o.Position[1], o.Position[2]};
}

float MaxDelta(const States& a, const States& b)
{
    float maximum = 0.f;
    for (std::size_t actor = 0; actor < a.size(); ++actor)
    {
        for (std::size_t field = 0; field < a[actor].size(); ++field)
        {
            const float difference = std::abs(a[actor][field] - b[actor][field]);
            if (!std::isfinite(difference))
                return INFINITY;
            maximum = std::max(maximum, difference);
        }
    }
    return maximum;
}

bool TraceDisplay(OBJECT& o, const Recording& trace, double elapsedMs, int tick, bool& interpolated)
{
    const auto before = State(o);
    const auto& previous = trace[std::max(0, tick - 1)][0];
    const float alpha = static_cast<float>((elapsedMs - tick * periodMs) / periodMs);
    {
        mu::boid::DisplayPose draw(o, mu::boid::Population::Flock);
        const auto raw = ReadPosition(o);
        if (!std::all_of(raw.begin(), raw.end(), [](float value) { return std::isfinite(value); }))
            return false;

        const float dx = before[0] - previous[0], dy = before[1] - previous[1], dz = before[2] - previous[2];
        const float distanceSquared = dx * dx + dy * dy + dz * dz;
        if (before.back() > 0.f && previous.back() == before.back() && distanceSquared < 500.f * 500.f)
        {
            constexpr float renderingTolerance = 6.e-4f;
            for (std::size_t axis = 0; axis < raw.size(); ++axis)
                if (std::abs(raw[axis] - std::lerp(previous[axis], before[axis], alpha)) > renderingTolerance)
                    return false;

            const float headingDelta = std::remainder(before[5] - previous[5], 360.f);
            const float expectedHeading = previous[5] + alpha * headingDelta;
            if (std::abs(std::remainder(o.Angle[2] - expectedHeading, 360.f)) > renderingTolerance)
                return false;
            interpolated = interpolated || (distanceSquared > 1.f && alpha > 0.1f && alpha < 0.9f);
        }
    }

    return before == State(o) && WorldTime == startMs + elapsedMs;
}

using RandomTrace = std::array<std::array<std::uint64_t, 3>, matchTicks + 1>;

bool Capture(Recording& trace, RandomTrace& draws, int rate, int world)
{
    Reset(world);
    MoveSceneActors(0.0, 40.0);
    trace[0] = Snapshot();
    draws[0] = mu::boid::RandomDrawCounts();

    double previous = 0.0;
    int lastTick = 0;
    bool interpolated = false;
    for (int frame = 1; frame <= rate * 10; ++frame)
    {
        const double elapsed = (1000.0 * frame) / rate;
        // 模拟第三方渲染器在高刷下消耗更多独立随机值。
        std::rand();
        MoveSceneActors(elapsed, elapsed - previous);
        const int tick = static_cast<int>(std::floor((elapsed + 1.e-7) / periodMs));
        if (tick != lastTick)
        {
            trace[tick] = Snapshot();
            draws[tick] = mu::boid::RandomDrawCounts();
            lastTick = tick;
        }
        previous = elapsed;
        if (rate == 240 && !TraceDisplay(Boids[0], trace, elapsed, tick, interpolated))
            return false;
    }
    return lastTick == matchTicks && (rate != 240 || interpolated);
}

bool FiniteAfterStall()
{
    Reset(WD_3NORIA);
    MoveSceneActors(0.0, periodMs);
    for (int tick = 1; tick <= 10; ++tick)
        MoveSceneActors(tick * periodMs, periodMs);

    const auto mountBefore = ReadPosition(Mounts[0]);
    MoveSceneActors(2900.0, 2500.0);
    const auto mountAfter = ReadPosition(Mounts[0]);
    for (int axis = 0; axis < 3; ++axis)
    {
        const float distance = std::abs(mountBefore[axis] - mountAfter[axis]);
        if (!std::isfinite(distance) || distance > 150.f)
            return false;
    }
    return MaxDelta(Snapshot(), Snapshot()) == 0.f;
}

bool VerifyRates(int world)
{
    auto trace25 = std::make_unique<Recording>();
    auto current = std::make_unique<Recording>();
    RandomTrace expected{}, actual{};
    if (!Capture(*trace25, expected, 25, world))
        return false;

    unsigned liveSamples = 0;
    for (const auto& tick : *trace25)
        for (const auto& state : tick)
            liveSamples += state.back() > 0.f;
    if (liveSamples <= matchTicks * 2)
        return false;

    for (int rate : {25, 30, 60, 144, 240})
    {
        if (!Capture(*current, actual, rate, world) || actual != expected)
            return false;

        float maximum = 0.f;
        for (int tick = 0; tick <= matchTicks; ++tick)
            maximum = std::max(maximum, MaxDelta((*trace25)[tick], (*current)[tick]));
        std::fprintf(stderr, "BOID_LOCKSTEP,world=%d,rate=%d,ticks=%d,max_delta=%.9g,live_samples=%u\n",
                    world, rate, matchTicks, maximum, liveSamples);
        std::fprintf(stderr, "boid draws[flying/fish/mount]=%llu/%llu/%llu\n",
                     static_cast<unsigned long long>(actual.back()[0]),
                     static_cast<unsigned long long>(actual.back()[1]),
                     static_cast<unsigned long long>(actual.back()[2]));
        if (maximum > comparisonTolerance)
            return false;
    }
    return true;
}

void SeedAnimation(int type)
{
    Models[type].NumActions = 1;
    Models[type].Actions = &animation;
}
}

int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "--benchmark")
        return RunBoidNeighborBenchmark();

    auto modelPool = std::make_unique<BMD[]>(MAX_MODELS);
    Models = modelPool.get();
    auto player = std::make_unique<CHARACTER>();
    Hero = player.get();
    animation.NumAnimationKeys = 10;
    animation.Loop = true;
    SeedAnimation(MODEL_BUTTERFLY01);
    SeedAnimation(MODEL_IMP);
    for (int type = MODEL_FISH01; type < MODEL_FISH01 + 10; ++type)
        SeedAnimation(type);

    const bool ok = VerifyRates(WD_3NORIA) && VerifyRates(WD_7ATLANSE) && FiniteAfterStall() && VerifyBoidSlotReuse();
    for (int type = 0; type < MAX_MODELS; ++type)
        Models[type].Actions = nullptr;
    Models = nullptr;
    Hero = nullptr;
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
