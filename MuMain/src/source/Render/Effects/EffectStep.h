// 职责：25 Hz 固定步长效果模拟和帧间重放。
// 入口：Run、Clock::Advance、Record。
// 上游：主场景更新与同步特效派发。
// 下游：仅重放可见的光照和广告板命令。
// 不变量：地图世代和发射器身份有效才重放；随机逻辑不重跑。
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Render::Effects::Step
{
// RenderScene calls UpdateSceneState once per rendered frame. The original effects
// use integral timeline events and random per-step decisions authored at 25 Hz.
// Run them in that time domain instead of attempting to scale their discrete state.
class Clock
{
public:
    static constexpr double Period = 40.;
    template <class F> int  Advance(double now, F step)
    {
        if (!std::isfinite(now))
            return 0;
        if (!started || now < previous)
        {
            started  = true;
            last     = std::floor(now / Period) * Period;
            previous = now;
            return 0;
        }
        previous                         = now;
        constexpr int    maxCatchUpSteps = 5;
        constexpr double tickRoundingMs  = 1.e-6;
        if (now - last + tickRoundingMs >= Period * (maxCatchUpSteps + 1))
            last = (std::floor((now + tickRoundingMs) / Period) - maxCatchUpSteps) * Period;

        const double rawSteps  = std::floor((now - last + tickRoundingMs) / Period);
        const int    stepCount = static_cast<int>(std::clamp(rawSteps, 0., static_cast<double>(maxCatchUpSteps)));
        for (int i = 0; i < stepCount; ++i)
        {
            last += Period;
            step(last, i + 1 == stepCount);
        }
        return stepCount;
    }
    float Blend(double now) const { return static_cast<float>(std::clamp((now - last) / Period, 0., 1.)); }

private:
    bool   started{};
    double last{}, previous{};
};

struct Identity
{
    const bool*          live{};
    const std::uint64_t* generation{};
    std::uint64_t        saved{};
    bool                 Valid() const { return !live || (*live && *generation == saved); }
};

enum class Kind
{
    Sprite,
    AddLight,
    SetLight,
    ClipLight
};
struct Command
{
    Identity             emitter{};
    Kind                 kind{};
    int                  typeOrRange{}, subtype{};
    float                scale{}, rotation{};
    std::array<float, 3> position{}, color{};
};

struct Pass
{
    Clock                clock;
    std::vector<Command> output;
    int                  world = -1, scene = -1;
    double               previous = -1.;
    std::uint64_t        epoch{};
    void                 Reset()
    {
        clock = {};
        output.clear();
        previous = -1.;
    }
};

inline Pass                  particles, effects, leaves;
inline std::uint64_t         mapGeneration{};
inline thread_local Pass*    recording = nullptr;
inline thread_local bool     mute      = false;
inline thread_local Identity emitter{};

class Source
{
    Identity prior;

public:
    explicit Source(Identity id) : prior(emitter) { emitter = id; }
    ~Source() { emitter = prior; }
};

// The scene joins the character animation workers before its effects phase.
// Scope the legacy globals ONLY during synchronous main-thread dispatch: external
// movement/helpers read the same 25 Hz step and absolute simulation time too.
inline thread_local unsigned referenceDepth{};

class ReferenceTime
{
    float&  scale;
    double& time;
    float   oldScale;
    double  oldTime;

public:
    ReferenceTime(float& s, double& t, double tick) : scale(s), time(t), oldScale(s), oldTime(t)
    {
        ++referenceDepth;
        scale = 1.f;
        time  = tick;
    }
    ~ReferenceTime()
    {
        --referenceDepth;
        scale = oldScale;
        time  = oldTime;
    }
};

inline bool Record(Kind kind, int typeOrRange, int subtype, float scale, float rotation, const float* position,
                   const float* color)
{
    if (!recording)
        return false;
    if (!mute)
        recording->output.push_back({emitter,
                                     kind,
                                     typeOrRange,
                                     subtype,
                                     scale,
                                     rotation,
                                     {position[0], position[1], position[2]},
                                     {color[0], color[1], color[2]}});
    // The final simulation tick also produces this render frame's output live.
    return mute;
}

void Replay(const Command&);

template <class F, class OnRollback>
void Run(Pass& pass, float& frameScale, double& worldTime, int world, int scene, F update, OnRollback onRollback)
{
    const bool rolledBack = std::isfinite(worldTime) && worldTime < pass.previous;
    if (pass.world != world || pass.scene != scene || pass.epoch != mapGeneration || rolledBack)
    {
        pass.Reset();
        pass.world = world;
        pass.scene = scene;
        pass.epoch = mapGeneration;
        if (rolledBack)
            onRollback(worldTime);
    }
    if (std::isfinite(worldTime))
        pass.previous = worldTime;
    const int ticks = pass.clock.Advance(worldTime, [&](double tick, bool last) {
        ReferenceTime reference(frameScale, worldTime, tick);
        struct Scope
        {
            Pass*    prior;
            bool     oldMute;
            Identity oldEmitter;
            ~Scope()
            {
                recording = prior;
                mute      = oldMute;
                emitter   = oldEmitter;
            }
        } scope{recording, mute, emitter};
        recording = &pass;
        mute      = !last;
        emitter   = {};
        pass.output.clear();
        update();
    });
    // Ephemeral light / billboard requests would otherwise vanish on the render
    // frames between ticks. Never replay sounds, damage, particle births or RNG.
    if (!ticks)
        for (const auto& command : pass.output)
            if (command.emitter.Valid())
                Replay(command);
}

template <class F> void Run(Pass& pass, float& frameScale, double& worldTime, int world, int scene, F update)
{
    Run(pass, frameScale, worldTime, world, scene, update, [](double) {});
}
}
