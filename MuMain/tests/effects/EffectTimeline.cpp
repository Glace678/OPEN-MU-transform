// 职责：按真实显示频率驱动客户端模拟并生成每步轨迹。
// 入口：Timeline。
// 上游：跨刷新率对照工具。
// 下游：MoveEffects、MoveParticles、MoveJoints 与 SampleEffectDraw。
// 不变量：所有进程从相同种子启动；比较每一边界而非最终帧。
#include "EffectTestScene.h"
#include "Engine/Object/ZzzCharacter.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/ModelPresentation.h"
#include "Render/Effects/OwnerLease.h"
#include "Render/Effects/ZzzEffect.h"
#include "Audio/DSPlaySound.h"
#include "Scenes/MainScene.h"
#include <bit>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace
{
unsigned sounds{};
}
extern "C" HRESULT __wrap__Z10PlayBuffer6ESoundP6OBJECTi(ESound, OBJECT*, BOOL)
{
    ++sounds;
    return 0;
}

namespace FXFixture
{
namespace
{
namespace Pools = Render::Effects::Pools;
struct Census
{
    std::uint64_t              hash{14695981039346656037ULL};
    unsigned                   active{};
    std::uint64_t              births{};
    std::vector<std::uint32_t> exact;
    void                       Word(std::uint32_t v)
    {
        hash = (hash ^ v) * 1099511628211ULL;
        exact.push_back(v);
    }
    template <class T> void Slot(const T& item, int index)
    {
        if (!item.Live)
            return;
        ++active;
        Word(index);
        Word(item.Type);
        Word(item.SubType);
        Word(std::bit_cast<std::uint32_t>(static_cast<float>(item.LifeTime)));
        for (float v : item.Position)
            Word(std::bit_cast<std::uint32_t>(v));
        for (float v : item.Angle)
            Word(std::bit_cast<std::uint32_t>(v));
    }
    template <class P, class Slots> void Pool(P& pool, Slots* slots, int size)
    {
        for (int n = 0; n < size; ++n)
        {
            births += pool.Generation(n);
            Slot(slots[n], n);
        }
    }
};
void Init(OBJECT& o, int type)
{
    o.Live     = true;
    o.Type     = type;
    o.LifeTime = 130.f;
    o.Gravity  = 2.f;
    o.Velocity = 1.f;
    o.Scale = o.Alpha = 1.f;
    o.PKKey           = 1;
    o.SubType         = 0;
    o.CurrentAction   = 255;
    Vector(1.f, 0.f, 0.f, o.Direction);
    Vector(0.f, 0.f, 500.f, o.Position);
}
void Seeds()
{
    Hero                   = &CharacterView;
    Hero->Object.Live      = true;
    Hero->Key              = 51;
    Hero->RosterGeneration = 1;
    const int ballistic = Pools::effects.Acquire(Effects, 0.);
    Init(Effects[ballistic], 9);
    Init(*g_SkillEffects.GetEffect(0), 9);
    Render::Effects::NoteSkillBirth(0, 0.);
    const int homing = Pools::effects.Acquire(Effects, 0.);
    Init(Effects[homing], MODEL_PIER_PART);
    Effects[homing].LifeTime = 7.f;
    BindEffectOwner(&Effects[homing], &Hero->Object);
    vec3_t origin{2.f, 0.f, 500.f}, end{8.f, 2.f, 500.f}, angle{};
    CreateJoint(BITMAP_JOINT_SPARK, origin, end, angle, 4, nullptr, 2.f);
}
bool Smooth(int index, double tick)
{
    const auto& live = index < MAX_EFFECTS ? Effects[index] : *g_SkillEffects.GetEffect(index - MAX_EFFECTS);
    OBJECT      before, sample;
    if (!Render::Effects::SampleEffectDraw(index, tick, before))
        return false;
    const float travel = live.Position[0] - before.Position[0];
    const float arc    = std::remainder(live.Angle[2] - before.Angle[2], 360.f);
    if (travel <= 0.f)
        return false;
    float last = before.Position[0];
    for (int ms : {10, 20, 30})
    {
        if (!Render::Effects::SampleEffectDraw(index, tick + ms, sample))
            return false;
        const float t                = ms / 40.f;
        const float expectedPosition = std::lerp(before.Position[0], live.Position[0], t);
        const float expectedAngle    = before.Angle[2] + arc * t;
        if (sample.Position[0] <= last || std::abs(sample.Position[0] - expectedPosition) > 1.e-5f)
            return false;
        if (std::abs(sample.Angle[2] - expectedAngle) > 1.e-5f)
            return false;
        last = sample.Position[0];
    }
    return true;
}
bool CheckWrappedEndpoint(int index, double tick)
{
    auto&  live = index < MAX_EFFECTS ? Effects[index] : *g_SkillEffects.GetEffect(index - MAX_EFFECTS);
    OBJECT previous, sample;
    if (!Render::Effects::SampleEffectDraw(index, tick, previous))
        return false;
    const auto  savedAngle = live.Angle[2], savedScale = live.Scale, savedAlpha = live.Alpha;
    const float turn = static_cast<int>(tick) % 80 == 0 ? 350.f : -350.f;
    live.Angle[2]    = previous.Angle[2] + turn;
    live.Scale       = previous.Scale + .5f;
    live.Alpha       = previous.Alpha - .5f;
    bool ok          = true;
    for (int delta : {10, 20, 30})
    {
        const float t        = static_cast<float>(delta) / 40.f;
        const float expected = previous.Angle[2] + std::remainder(turn, 360.f) * t;
        ok &= Render::Effects::SampleEffectDraw(index, tick + delta, sample);
        ok &= std::abs(sample.Angle[2] - expected) < 1e-5f;
        ok &= std::abs(sample.Scale - (previous.Scale + .5f * t)) < 1e-5f;
        ok &= std::abs(sample.Alpha - (previous.Alpha - .5f * t)) < 1e-5f;
    }
    live.Angle[2] = savedAngle;
    live.Scale    = savedScale;
    live.Alpha    = savedAlpha;
    return ok;
}
bool TeleportSnaps(int index)
{
    auto& live = index < MAX_EFFECTS ? Effects[index] : *g_SkillEffects.GetEffect(index - MAX_EFFECTS);
    live.Position[0] += 800.f;
    OBJECT sample;
    return Render::Effects::SampleEffectDraw(index, 4000., sample) && sample.Position[0] == live.Position[0];
}
bool Report(int tick)
{
    Census ordinary, particles, joints, skills;
    ordinary.Pool(Pools::effects, Effects, MAX_EFFECTS);
    particles.Pool(Pools::particles, Particles, MAX_PARTICLES);
    joints.Pool(Pools::joints, Joints, MAX_JOINTS);
    for (int i = 0; i < MAX_SKILL_EFFECTS; ++i)
    {
        skills.births += Render::Effects::SkillSlotGeneration(i);
        skills.Slot(*g_SkillEffects.GetEffect(i), i);
    }
    const double now = tick * 40.;
    if (!Smooth(0, now) || !Smooth(MAX_EFFECTS, now))
        return false;
    if (!CheckWrappedEndpoint(0, now) || !CheckWrappedEndpoint(MAX_EFFECTS, now))
        return false;
    std::cout << "S " << tick;
    for (const Census* c : {&ordinary, &particles, &joints, &skills})
    {
        std::cout << " |";
        for (auto word : c->exact)
            std::cout << ' ' << word;
    }
    std::cout << '\n';
    std::cout << "T " << tick;
    for (const Census& c : {ordinary, particles, joints, skills})
        std::cout << ' ' << c.active << ':' << c.births << ':' << c.hash;
    std::cout << " audio=" << sounds << '\n';
    return true;
}
}
int Timeline(int rate)
{
    if (rate <= 0)
        return 1;
    std::srand(21223);
    Seeds();
    int previous = 0;
    for (int frame = 0; frame <= 4 * rate; ++frame)
    {
        WorldTime            = frame * 1000. / rate;
        FPS_ANIMATION_FACTOR = 25.f / rate;
        MoveEffects();
        MoveParticles();
        MoveJoints();
        int tick = static_cast<int>(std::floor((WorldTime + 1.e-6) / 40.));
        if (tick == previous)
            continue;
        if (tick != previous + 1 || !Report(tick))
            return 2;
        previous = tick;
    }
    if (!TeleportSnaps(0) || !TeleportSnaps(MAX_EFFECTS))
        return 3;
    return previous == 100 && sounds > 0 && Pools::particles.Generation(0) > 0 ? 0 : 4;
}
}
