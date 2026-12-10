// Drives the real model effect pool and ground pass without requiring a GL context or game assets.
#include "stdafx.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/ModelPresentation.h"
#include "Render/Effects/ZzzEffect.h"
#include "Scenes/SceneCore.h"
#include "UI/NewUI/NewUISystem.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace
{
namespace EffectsPool = Render::Effects::Pools;
constexpr int TrailSubtype = 1;
constexpr int Lightning = BITMAP_LIGHTNING + 1;
constexpr int TimelineTicks = 50;
constexpr std::array<float, 3> BirthLight{0.8f, 0.55f, 0.25f};

struct Decal
{
    int                    texture{};
    float                  width{}, height{};
    std::array<float, 3>   rgb{};
    bool operator==(const Decal&) const = default;
};
std::vector<Decal> submissions;

struct State
{
    bool                 live{};
    float                life{}, scale{}, alpha{};
    std::array<float, 3> rgb{};
    bool operator==(const State&) const = default;
};
struct Ticket
{
    int           slot;
    std::uint64_t generation;

    State Read() const
    {
        const auto& effect = Effects[slot];
        if (!effect.Live || EffectsPool::effects.Generation(slot) != generation)
            return {};
        return {true, effect.LifeTime, effect.Scale, effect.Alpha, {effect.Light[0], effect.Light[1], effect.Light[2]}};
    }
};
using Frame = std::array<State, 3>;
using Timeline = std::array<Frame, TimelineTicks>;

void Require(bool ok, const char* message)
{
    if (ok)
        return;
    std::cerr << message << " at simulation time " << WorldTime << " ms\n";
    std::exit(EXIT_FAILURE);
}

bool Near(float a, float b)
{
    return std::abs(a - b) < 1.e-5f;
}

Ticket FindLive(int type, int subtype)
{
    for (int slot : EffectsPool::effects.Visit(Effects))
    {
        if (Effects[slot].Type == type && Effects[slot].SubType == subtype)
            return {slot, EffectsPool::effects.Generation(slot)};
    }
    Require(false, "Expected effect was not born");
    std::abort();
}

void Spawn(int type, int subtype)
{
    vec3_t position{1000.f, 1000.f, 0.f}, angle{}, light{BirthLight[0], BirthLight[1], BirthLight[2]};
    CreateEffect(type, position, angle, light, subtype);
}

void CheckLifetime(const State& effect, int tick, int lifetime)
{
    Require(effect.live == (tick < lifetime), "Wrong fixed-step expiry");
    if (effect.live)
        Require(Near(effect.life, static_cast<float>(lifetime - tick)), "Wrong fixed-step lifetime");
}

void CheckMagic(const State& magic, int tick)
{
    CheckLifetime(magic, tick, 20);
    if (!magic.live)
        return;
    Require(Near(magic.scale, 0.5f + 0.05f * tick), "Magic trail failed to grow on simulation ticks");
    const float retention = std::pow(1.f / 1.1f, static_cast<float>(tick));
    for (std::size_t channel = 0; channel < BirthLight.size(); ++channel)
        Require(Near(magic.rgb[channel], BirthLight[channel] * retention), "Magic trail failed to fade");
}

void CheckLightning(const State& fast, const State& sustained, int tick)
{
    CheckLifetime(fast, tick, 10);
    CheckLifetime(sustained, tick, 50);
    if (fast.live)
        Require(Near(fast.scale, 1.5f + 0.2f * tick), "Lightning subtype 0 failed to expand");
    if (sustained.live)
    {
        Require(Near(sustained.scale, 0.9f + 0.2f * tick), "Lightning subtype 1 failed to expand");
        Require(Near(sustained.alpha, 0.01f + 0.01f * tick), "Lightning subtype 1 alpha changed");
    }
}

std::vector<Decal> ExpectedDecals()
{
    std::vector<Decal> expected;
    OBJECT sample;
    for (int slot : EffectsPool::effects.Visit(Effects))
    {
        Require(Render::Effects::SampleEffectDraw(slot, WorldTime, sample), "Live effect was not sampled");
        if (sample.Type == BITMAP_MAGIC && sample.SubType == TrailSubtype)
            expected.push_back({sample.Type, sample.Scale, sample.Scale, {sample.Light[0], sample.Light[1],
                                                                        sample.Light[2]}});
        if (sample.Type == Lightning)
        {
            const float brightness = sample.LifeTime * 0.1f;
            expected.push_back({sample.Type, sample.Scale, sample.Scale, {brightness, brightness, brightness}});
        }
    }
    return expected;
}

void CheckRenderedFrame(const std::array<Ticket, 3>& tracked, const Frame& expectedState, int passes)
{
    if (passes == 0)
        return;
    constexpr double SampleOffsetMs = Render::Effects::Step::Clock::Period / 2.;
    const double tickTime = WorldTime;
    WorldTime += SampleOffsetMs;
    const auto expectedDraws = ExpectedDecals();
    for (int pass = 0; pass < passes; ++pass)
    {
        // Deliberately vary display timing without advancing the fixed step.
        FPS_ANIMATION_FACTOR = 0.25f + 0.5f * pass;
        submissions.clear();
        RenderEffectShadows();
        Require(submissions == expectedDraws, "Ground render did not submit the sampled size and color");
        for (std::size_t i = 0; i < tracked.size(); ++i)
            Require(tracked[i].Read() == expectedState[i], "Ground render changed live simulation state");
    }
    WorldTime = tickTime;
}

Timeline Run(int passes, double start)
{
    constexpr double TickMs = Render::Effects::Step::Clock::Period;
    WorldTime = start;
    ++Render::Effects::Step::mapGeneration;
    Spawn(BITMAP_MAGIC, 0);
    Spawn(Lightning, 0);
    Spawn(Lightning, 1);
    const auto parent = FindLive(BITMAP_MAGIC, 0);
    const auto lightning = FindLive(Lightning, 0);
    const auto sustained = FindLive(Lightning, 1);

    MoveEffects();
    WorldTime = start + TickMs / 2.;
    MoveEffects();
    CheckLifetime(parent.Read(), 0, 15);
    CheckLightning(lightning.Read(), sustained.Read(), 0);

    WorldTime = start + TickMs;
    MoveEffects();
    const auto firstTrail = FindLive(BITMAP_MAGIC, TrailSubtype);
    const std::array<Ticket, 3> tracked{firstTrail, lightning, sustained};

    Timeline trace{};
    for (int tick = 1; tick <= TimelineTicks; ++tick)
    {
        if (tick > 1)
        {
            WorldTime = start + TickMs * tick;
            MoveEffects();
        }
        auto& frame = trace[tick - 1];
        frame = {firstTrail.Read(), lightning.Read(), sustained.Read()};
        CheckLifetime(parent.Read(), tick, 15);
        CheckMagic(frame[0], tick);
        CheckLightning(frame[1], frame[2], tick);
        CheckRenderedFrame(tracked, frame, passes);
    }
    auto remaining = EffectsPool::effects.Visit(Effects);
    Require(!(remaining.begin() != remaining.end()), "Ground effects did not all expire");
    return trace;
}
}

// Intercept only the final graphics submission boundary; model birth, ticking and visibility are the real client.
extern "C" void __wrap__Z16EnableAlphaBlendv() {}
extern "C" void __wrap__Z24RenderTerrainAlphaBitmapiffffPffff(int texture, float, float, float width, float height,
                                                           const float* light, float, float, float)
{
    submissions.push_back({texture, width, height, {light[0], light[1], light[2]}});
}
extern "C" SEASON3B::CNewUIOptionWindow* __wrap__ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv(const void*)
{
    return nullptr;
}

int main()
{
    SceneFlag = CHARACTER_SCENE;
    Hero = nullptr;
    const auto noDraw = Run(0, 0.);
    Require(Run(1, 4000.) == noDraw, "One render per tick altered the simulation timeline");
    Require(Run(8, 8000.) == noDraw, "Eight renders per tick altered the simulation timeline");
    std::cout << "PASS 50 fixed ticks with 0/1/8 ground draws, production birth, sampling and expiry\n";
}
