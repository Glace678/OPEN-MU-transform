// 职责：推进 25 Hz 生态时钟并维护显示位姿。
// 不变量：模拟与显示位姿分开；物种规则和调用顺序保持 25 Hz 基准。
#include "stdafx.h"
#include "GOBoidInternal.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Physics/FixedStep.h"
#include "World/MapInfra/MapManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Scenes/MainScene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

extern OBJECT Mounts[MAX_MOUNTS];
extern OBJECT Boids[MAX_BOIDS];
extern OBJECT Fishs[MAX_FISHS];


namespace mu::boid
{
namespace
{
class RandomStream
{
public:
    int Next()
    {
        // 独立于画面粒子等随机调用；32 位整数环绕固定，不依赖 C 库的 rand() 算法。
        ++draws_;
        state_ = state_ * 1664525u + 1013904223u;
        return static_cast<int>(state_ >> 1);
    }
    std::uint64_t Draws() const { return draws_; }
private:
    std::uint64_t draws_{};
    std::uint32_t state_ = 0xb01d3345u;
};

thread_local RandomStream* activeRandom = nullptr;

class SimulationScope
{
public:
    SimulationScope(double tickMs, RandomStream& random)
        : oldTime_(WorldTime), oldScale_(FPS_ANIMATION_FACTOR), oldRandom_(activeRandom)
    {
        WorldTime = tickMs;
        FPS_ANIMATION_FACTOR = 1.f;
        activeRandom = &random;
    }
    ~SimulationScope()
    {
        activeRandom = oldRandom_;
        FPS_ANIMATION_FACTOR = oldScale_;
        WorldTime = oldTime_;
    }

private:
    double oldTime_;
    float oldScale_;
    RandomStream* oldRandom_;
};

struct Pose
{
    vec3_t position{}, angle{};
    const OBJECT* owner{};
    int type{};
    unsigned short action{};
    float animation{};
    bool live{};
};

Pose ReadPose(const OBJECT& object)
{
    Pose pose{};
    VectorCopy(object.Position, pose.position);
    VectorCopy(object.Angle, pose.angle);
    pose.type = object.Type;
    pose.owner = object.Owner;
    pose.action = object.CurrentAction;
    pose.animation = object.AnimationFrame;
    pose.live = object.Live;
    return pose;
}

bool SameEntity(const Pose& previous, const Pose& current)
{
    return previous.live && current.live && previous.type == current.type && previous.owner == current.owner;
}

bool IsDiscontinuous(const Pose& from, const Pose& to)
{
    constexpr float snapDistance = 500.f;
    vec3_t offset;
    VectorSubtract(to.position, from.position, offset);
    return DotProduct(offset, offset) >= snapDistance * snapDistance;
}

struct History
{
    Pose previous{}, current{};
    bool valid{};
};

struct Timeline
{
    mu::physics::FixedStep clock;
    RandomStream random;
    double lastMs = -1.0;
    int world = -1;
    int scene = -1;

    bool MatchesScene() const
    {
        return world == gMapManager.WorldActive && scene == SceneFlag && WorldTime >= lastMs;
    }

    template<typename Update>
    void Advance(Update step)
    {
        const double nowMs = WorldTime;
        if (!std::isfinite(nowMs))
            return;

        if (lastMs < 0.0 || !MatchesScene())
        {
            Reset();
            world = gMapManager.WorldActive;
            scene = SceneFlag;
            lastMs = nowMs;
            clock.align(nowMs / 1000.0);
            return;
        }

        const double elapsed = (nowMs - lastMs) / 1000.0;
        lastMs = nowMs;
        clock.advance(elapsed, [&](auto tick) {
            // 积分最多追赶五刻；周期事件按真实世界的离散刻相位继续。
            SimulationScope scope(mu::physics::FixedStep::milliseconds(tick), random);
            step();
        });
    }

    void Reset()
    {
        clock.reset();
        random = {};
        lastMs = -1.0;
        world = -1;
        scene = -1;
    }
};

struct Preview
{
    const OBJECT* object{};
    Timeline timeline;
    History pose;
};

Timeline flockTime, fishTime, mountTime;
std::array<History, MAX_BOIDS> flockPoses{};
std::array<History, MAX_FISHS> fishPoses{};
std::array<History, MAX_MOUNTS> mountPoses{};
std::array<Preview, MAX_MOUNTS> previews{};

Preview* FindPreview(const OBJECT* object)
{
    for (auto& preview : previews)
        if (preview.object == object)
            return &preview;
    return nullptr;
}

Preview& FindOrAddPreview(const OBJECT* object)
{
    if (auto* current = FindPreview(object))
        return *current;

    auto* oldest = &previews.front();
    for (auto& candidate : previews)
    {
        if (!candidate.object)
        {
            oldest = &candidate;
            break;
        }
        if (candidate.timeline.lastMs < oldest->timeline.lastMs)
            oldest = &candidate;
    }

    *oldest = {};
    oldest->object = object;
    return *oldest;
}

template<std::size_t slots>
History* HistoryFor(const OBJECT* object, const OBJECT (&pool)[slots], std::array<History, slots>& histories)
{
    // 界面可传入池外对象；先验证字节区间与元素对齐，不做跨数组指针差。
    const auto address = reinterpret_cast<std::uintptr_t>(object);
    const auto base = reinterpret_cast<std::uintptr_t>(pool);
    const auto offset = address - base;
    if (address < base || offset >= sizeof(pool) || offset % sizeof(OBJECT) != 0)
        return nullptr;
    return &histories[offset / sizeof(OBJECT)];
}

void RecordPose(History& history, const OBJECT& object, const Pose& old)
{
    history.current = ReadPose(object);
    if (SameEntity(old, history.current) && !IsDiscontinuous(old, history.current))
        history.previous = old;
    else
        history.previous = history.current;
    history.valid = history.current.live;
}

template<std::size_t slots, typename Step>
void Advance(Timeline& timeline, OBJECT (&pool)[slots], std::array<History, slots>& poses, Step step)
{
    if (!timeline.MatchesScene())
        poses = {};

    timeline.Advance([&] {
        std::array<Pose, slots> before{};
        for (std::size_t slot = 0; slot < slots; ++slot)
            if (pool[slot].Live)
                before[slot] = ReadPose(pool[slot]);
        step();
        for (std::size_t slot = 0; slot < slots; ++slot)
            if (pool[slot].Live || poses[slot].valid)
                RecordPose(poses[slot], pool[slot], before[slot]);
    });
}

struct DisplaySample
{
    const Timeline* timeline;
    const History* history;
};

DisplaySample SampleFor(const OBJECT* object, Population population)
{
    switch (population)
    {
        case Population::Flock:
            return {&flockTime, HistoryFor(object, Boids, flockPoses)};
        case Population::Fish:
            return {&fishTime, HistoryFor(object, Fishs, fishPoses)};
        case Population::Mounts:
            if (const auto* history = HistoryFor(object, Mounts, mountPoses); history && history->valid)
                return {&mountTime, history};
            [[fallthrough]];
        case Population::Preview:
            if (const auto* preview = FindPreview(object))
                return {&preview->timeline, &preview->pose};
            break;
    }
    return {};
}

void InterpolatePose(OBJECT& object, const Pose& previous, const Pose& current, float alpha)
{
    const float yawPeriod = object.Type == MODEL_SPEARSKILL ? static_cast<float>(2.0 * Q_PI) : 360.f;
    for (int axis = 0; axis < 3; ++axis)
    {
        object.Position[axis] = std::lerp(previous.position[axis], current.position[axis], alpha);
        const float period = axis == 2 ? yawPeriod : 360.f;
        const float delta = std::remainder(current.angle[axis] - previous.angle[axis], period);
        object.Angle[axis] = previous.angle[axis] + alpha * delta;
    }

    if (current.action == previous.action && previous.animation <= current.animation)
        object.AnimationFrame = std::lerp(previous.animation, current.animation, alpha);
}
}  // namespace

std::array<std::uint64_t, 3> RandomDrawCounts()
{
    return {flockTime.random.Draws(), fishTime.random.Draws(), mountTime.random.Draws()};
}

int SimRandom()
{
    if (activeRandom)
        return activeRandom->Next();
    return rand();
}

bool SimChance(int interval)
{
    if (!activeRandom)
        return rand_fps_check(interval);
    constexpr double scale = 1.0 / 2147483648.0;
    return interval > 0 && activeRandom->Next() * scale < 1.0 / interval;
}

DisplayPose::DisplayPose(OBJECT& object, Population population) : object_(object), animation_(object.AnimationFrame)
{
    VectorCopy(object.Position, position_);
    VectorCopy(object.Angle, angle_);
    const auto sample = SampleFor(&object, population);
    if (!sample.history || !sample.history->valid || !sample.timeline->MatchesScene())
        return;

    const auto& history = *sample.history;
    const auto current = ReadPose(object);
    if (!SameEntity(history.current, current))
        return;

    // 地图脚本可能直接重生同槽同类型对象，即使它重生在旧位置附近。
    if (!std::equal(std::begin(current.position), std::end(current.position), std::begin(history.current.position)) ||
        !std::equal(std::begin(current.angle), std::end(current.angle), std::begin(history.current.angle)))
        return;

    InterpolatePose(object, history.previous, history.current, sample.timeline->clock.alpha());
}

DisplayPose::~DisplayPose()
{
    VectorCopy(position_, object_.Position);
    VectorCopy(angle_, object_.Angle);
    object_.AnimationFrame = animation_;
}

void InvalidateMountPose(const OBJECT* object)
{
    if (auto* pose = HistoryFor(object, Mounts, mountPoses))
        pose->valid = false;
    if (auto* preview = FindPreview(object))
        *preview = {};
}
}  // namespace mu::boid

void MoveBoids()
{
    using namespace mu::boid;
    if (!g_pOption->GetRenderAllEffects())
    {
        flockTime.Reset();
        flockPoses = {};
        return;
    }

    if (!flockTime.MatchesScene())
        ResetFlockWorld();
    Advance(flockTime, Boids, flockPoses, TickFlock);
    DrawEventLight();
}

void MoveFishs()
{
    using namespace mu::boid;
    if (!g_pOption->GetRenderAllEffects())
    {
        fishTime.Reset();
        fishPoses = {};
        return;
    }

    Advance(fishTime, Fishs, fishPoses, TickFish);
}

void DeleteBoids()
{
    using namespace mu::boid;
    for (auto& object : Boids)
        object.Live = false;
    flockTime.Reset();
    fishTime.Reset();
    flockPoses = {};
    fishPoses = {};
}

bool MoveMount(OBJECT* object, bool bForceRender)
{
    using namespace mu::boid;
    if (!object || !object->Live)
        return true;
    auto& preview = FindOrAddPreview(object);
    if (!preview.timeline.MatchesScene())
        preview.pose = {};

    bool result = true;
    preview.timeline.Advance([&] {
        if (!result)
            return;
        const Pose previous = ReadPose(*object);
        result = StepMount(object, bForceRender);
        RecordPose(preview.pose, *object, previous);
    });
    return result;
}

void MoveMounts()
{
    using namespace mu::boid;
    Advance(mountTime, Mounts, mountPoses, [] {
        for (auto& object : Mounts)
        {
            if (object.Live && !StepMount(&object, false))
                return;
        }
    });
}
