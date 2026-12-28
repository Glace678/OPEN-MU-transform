// 职责：在真实游戏对象池执行十万次生命周期压力测试。
// 入口：main。
// 上游：CTest 与地址、未定义行为检测器。
// 下游：OwnerLease、HandPosition 与实际池回收。
// 不变量：过期对象不再影响手部位置。
#include "stdafx.h"
#include "Engine/Object/WorldInstanceStamps.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzObject.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/HandAttachment.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/ZzzBMD.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

extern float FPS_ANIMATION_FACTOR;

extern "C" void* __wrap__ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv(const void*)
{
    return nullptr;  // bootstrap: the engine can create a particle before a UI exists
}
void HandPosition(PARTICLE*);
namespace
{
namespace FX = Render::Effects;
void Require(bool ok)
{
    if (!ok)
    {
        std::fputs("managed lifetime invariant failed\n", stderr);
        std::abort();
    }
}

void Sample(PARTICLE& particle, OBJECT& target, bool live, float expected)
{
    particle.Live        = true;
    particle.Target      = &target;
    particle.Position[0] = -99.f;
    HandPosition(&particle);
    Require(particle.Live == live);
    Require(particle.Position[0] == (live ? expected : -99.f));
}

void CharacterSteps(int i, PARTICLE& particle, vec34_t* matrices)
{
    CHARACTER& actor  = CharactersClient[i % MAX_CHARACTERS_CLIENT];
    CHARACTER& other  = i % 2 ? *Hero : CharacterView;
    actor.Object.Live = other.Object.Live = true;
    actor.Dead = other.Dead = 0;
    actor.Object.Type = other.Object.Type = 0;
    actor.Object.Position[0]              = 10.f;
    other.Object.Position[0]              = 20.f;
    actor.Object.BoneTransform            = i % 3 ? matrices : nullptr;
    other.Object.BoneTransform            = matrices;
    const int bone                        = i % 5;
    actor.Weapon[0].LinkBone              = bone;
    other.Weapon[0].LinkBone              = 1;
    FX::ParticleLease(0)                  = FX::OwnerLease::Capture(&actor.Object);
    const bool validBone                  = i % 3 && bone < 3;
    Sample(particle, actor.Object, true, 10.f + (validBone ? 100.f + bone : 0.f));
    Sample(particle, other.Object, true, 121.f);
    other.Object.Live = false;
    Sample(particle, other.Object, false, 0.f);
    ++other.Key;
    other.Object.Live = true;
    Sample(particle, other.Object, false, 0.f);
    actor.Object.BoneTransform = other.Object.BoneTransform = nullptr;
}

void OtherPools(PARTICLE& particle)
{
    auto&     pool = FX::Pools::effects;
    const int id   = pool.Acquire(Effects, 0.);
    Require(id >= 0);
    auto& effect       = Effects[id];
    effect.Live        = true;
    effect.Position[0] = 31.f;
    Sample(particle, effect, true, 31.f);
    effect.Live = false;
    {
        auto retired = pool.Visit(Effects);
    }
    const int recycled = pool.Acquire(Effects, 0.);
    Require(recycled == id);
    effect.Live = true;
    Sample(particle, effect, false, 0.f);
    effect.Live = false;
    {
        auto retired = pool.Visit(Effects);
    }
    OBJECT* skill      = g_SkillEffects.GetEffect(0);
    skill->Live        = true;
    skill->Position[0] = 44.f;
    FX::NoteSkillBirth(0, 0.);
    Sample(particle, *skill, true, 44.f);
    FX::NoteSkillBirth(0, 0.);
    Sample(particle, *skill, false, 0.f);
    ++FX::Step::mapGeneration;
    Sample(particle, *skill, false, 0.f);
}

void TypedTokens()
{
    auto lease        = FX::OwnerLease::Capture(nullptr);
    Joints[0].Live    = true;
    Particles[1].Live = true;
    Require(!lease.SyncAndValidate(reinterpret_cast<OBJECT*>(&Joints[0])));
    Require(!lease.SyncAndValidate(reinterpret_cast<OBJECT*>(&Particles[1])));
}

void LinkedGeneration()
{
    OBJECT& root       = Effects[4];
    auto&   parent     = CharacterView;
    auto&   child      = CharactersClient[3];
    parent.Object.Live = child.Object.Live = true;
    parent.Dead = child.Dead = 0;
    parent.Object.Owner      = &child.Object;
    root.Live                = true;
    auto lease               = FX::OwnerLease::Capture(&parent.Object);
    Require(lease.ResolveSecondary(&parent.Object) == &child.Object);
    ++child.Key;
    Require(lease.ResolveSecondary(&parent.Object) == nullptr);
    Require(lease.SyncAndValidate(&parent.Object));
    Require(lease.ResolveSecondary(&parent.Object) == nullptr);
    parent.Object.Owner = &Hero->Object;
    Hero->Object.Live   = true;
    Hero->Dead          = 0;
    Require(lease.SyncAndValidate(&parent.Object));
    Require(lease.ResolveSecondary(&parent.Object) == &Hero->Object);
    parent.Object.Owner = nullptr;
}
void MovingRegisteredPlacement()
{
    const int previousWorld = gMapManager.WorldActive;
    gMapManager.WorldActive = WD_0LORENCIA;
    vec3_t location{200.f, 200.f, 0.f}, angle{};
    auto* prop = CreateObject(MODEL_BRIDGE, location, angle, 1.f);
    Require(prop != nullptr);
    auto lease = FX::OwnerLease::Capture(prop);
    const auto first = lease.stamp.generation;
    Require(first != 0 && lease.Matches(prop));
    prop->Position[0] += 40.f;
    Require(lease.SyncAndValidate(prop));
    DeleteObject(prop, &ObjectBlock[prop->Block]);
    Require(!lease.Matches(prop));
    auto* successor = CreateObject(MODEL_BRIDGE, location, angle, 1.f);
    Require(successor != nullptr && FX::OwnerLease::Capture(successor).stamp.generation > first);
    Require(!lease.Matches(successor));
    DeleteObject(successor, &ObjectBlock[successor->Block]);
    gMapManager.WorldActive = previousWorld;
}

void DetachedFactoryOwner()
{
    int index = -1;
    {
        auto world  = std::make_unique<OBJECT>();
        world->Live = true;
        Vector(73.f, 2.f, 4.f, world->Position);
        vec3_t angle{}, light{1.f, 1.f, 1.f};
        index = CreateParticle(BITMAP_SHINY + 2, world->Position, angle, light, 0, 1.f, world.get());
        Require(index >= 0 && index < MAX_PARTICLES);
        Require(Particles[index].Live && Particles[index].Type == BITMAP_SHINY + 2 && !Particles[index].Target);
    }
    // The heap object is now destroyed. A genuine factory birth retained values, not its address.
    auto& particle       = Particles[index];
    particle.Position[0] = -99.f;
    HandPosition(&particle);
    Require(particle.Position[0] == 73.f);
    ++FX::Step::mapGeneration;
    HandPosition(&particle);
    Require(!particle.Live);
    auto retired = FX::Pools::particles.Visit(Particles);
}
void DetachedWorld()
{
    vec3_t point{33.f, 1.f, 2.f};
    auto&  particle      = Particles[0];
    FX::ParticleLease(0) = FX::OwnerLease::Capture(nullptr);
    FX::SetHandAnchor(0, point);
    particle.Target      = nullptr;
    particle.Position[0] = -1;
    HandPosition(&particle);
    Require(particle.Position[0] == 33.f);
    ++FX::Step::mapGeneration;
    particle.Live = true;
    HandPosition(&particle);
    Require(!particle.Live);
    FX::SetHandAnchor(0, nullptr);
}
void WorldPoolsAndDeathAnimation()
{
    Items[2].Object.Live        = true;
    Items[2].Object.Position[0] = 55.f;
    Boids[1].Live               = true;
    Boids[1].Position[0]        = 66.f;
    using Ground = Engine::WorldInstances::Slots<Engine::WorldInstances::Family::Ground, MAX_ITEMS>;
    using Flock = Engine::WorldInstances::Slots<Engine::WorldInstances::Family::Boid, MAX_BOIDS>;
    Ground::Birth(Items, &Items[2]);
    Flock::Birth(Boids, &Boids[1]);
    auto itemLease              = FX::OwnerLease::Capture(&Items[2].Object);
    auto boidLease              = FX::OwnerLease::Capture(&Boids[1]);
    Require(itemLease.Matches(&Items[2].Object) && boidLease.Matches(&Boids[1]));
    Flock::Birth(Boids, &Boids[1]);
    Ground::Birth(Items, &Items[2]);
    Require(!boidLease.Matches(&Boids[1]));
    Require(!itemLease.Matches(&Items[2].Object));
    itemLease = FX::OwnerLease::Capture(&Items[2].Object);
    Items[2].Object.Live = false;
    Require(!itemLease.SyncAndValidate(&Items[2].Object));

    auto& dying       = CharactersClient[5];
    dying.Object.Live = true;
    dying.Dead        = 12;
    auto dyingLease   = FX::OwnerLease::Capture(&dying.Object);
    Require(dyingLease.Matches(&dying.Object));
    dying.Object.Live = false;
    Require(!dyingLease.SyncAndValidate(&dying.Object));
}
void ClearEffectsAndParticles()
{
    for (int i = 0; i < MAX_PARTICLES; ++i)
        Particles[i].Live = false;
    for (int i = 0; i < MAX_JOINTS; ++i)
        Joints[i].Live = false;
    for (int i = 0; i < MAX_EFFECTS; ++i)
    {
        Effects[i].Live = false;
        Effects[i].Type = 0;
    }
    auto retiredParticles = FX::Pools::particles.Visit(Particles);
    auto retiredJoints    = FX::Pools::joints.Visit(Joints);
    auto retiredEffects   = FX::Pools::effects.Visit(Effects);
    (void)retiredParticles;
    (void)retiredJoints;
    (void)retiredEffects;
}

bool Near(float a, float b)
{
    return std::fabs(a - b) < 1e-3f;
}

void AssertParticlesAt(int type, int expectedCount, const vec3_t expectedPos)
{
    int count = 0;
    for (int i = 0; i < MAX_PARTICLES; ++i)
    {
        if (!Particles[i].Live || Particles[i].Type != type)
            continue;
        Require(Near(Particles[i].Position[0], expectedPos[0]));
        Require(Near(Particles[i].Position[1], expectedPos[1]));
        Require(Near(Particles[i].Position[2], expectedPos[2]));
        ++count;
    }
    Require(count == expectedCount);
}

int CountJointsAt(int type, const vec3_t expectedPos)
{
    int count = 0;
    for (int i = 0; i < MAX_JOINTS; ++i)
    {
        if (!Joints[i].Live || Joints[i].Type != type)
            continue;
        Require(Near(Joints[i].Position[0], expectedPos[0]));
        Require(Near(Joints[i].Position[1], expectedPos[1]));
        Require(Near(Joints[i].Position[2], expectedPos[2]));
        ++count;
    }
    return count;
}

void MagicShinyGuardsAndTransform(BMD* model, vec34_t* bones)
{
    ClearEffectsAndParticles();
    CHARACTER& actor = CharactersClient[1];
    actor.Object.Live = true;
    actor.Dead = 0;
    actor.Object.Type = 0;
    actor.Object.Scale = 2.f;
    Vector(10.f, 20.f, 30.f, actor.Object.Position);
    actor.Object.BoneTransform = bones;
    actor.Weapon[0].LinkBone = 1;
    actor.Weapon[1].LinkBone = 2;

    CreateMagicShiny(nullptr, 0);
    CreateMagicShiny(&actor, -1);
    CreateMagicShiny(&actor, 2);
    AssertParticlesAt(BITMAP_SHINY + 1, 0, actor.Object.Position);

    Vector(999.f, 888.f, 777.f, model->BodyOrigin);
    model->BodyScale = 5.f;
    CreateMagicShiny(&actor, 0);
    vec3_t expectedValid{212.f, 20.f, 30.f};
    AssertParticlesAt(BITMAP_SHINY + 1, 2, expectedValid);
    Require(Near(model->BodyOrigin[0], 10.f) && Near(model->BodyScale, 2.f));

    ClearEffectsAndParticles();
    actor.Object.BoneTransform = nullptr;
    CreateMagicShiny(&actor, 0);
    AssertParticlesAt(BITMAP_SHINY + 1, 2, actor.Object.Position);

    const int invalidTypes[] = {-1, MAX_MODELS};
    for (int badType : invalidTypes)
    {
        ClearEffectsAndParticles();
        actor.Object.BoneTransform = bones;
        actor.Object.Type = badType;
        CreateMagicShiny(&actor, 0);
        AssertParticlesAt(BITMAP_SHINY + 1, 2, actor.Object.Position);
    }

    const int invalidBones[] = {-1, model->NumBones, MAX_BONES};
    for (int badBone : invalidBones)
    {
        ClearEffectsAndParticles();
        actor.Object.Type = 0;
        actor.Object.BoneTransform = bones;
        actor.Weapon[0].LinkBone = badBone;
        CreateMagicShiny(&actor, 0);
        AssertParticlesAt(BITMAP_SHINY + 1, 2, actor.Object.Position);
    }

    ClearEffectsAndParticles();
    actor.Weapon[0].LinkBone = 1;
    Models = nullptr;
    CreateMagicShiny(&actor, 0);
    Models = model;
    AssertParticlesAt(BITMAP_SHINY + 1, 2, actor.Object.Position);
    actor.Object.BoneTransform = nullptr;
    ClearEffectsAndParticles();
}

void CreateArrowsGuardsAndSparkRng(BMD* model, vec34_t* bones)
{
    ClearEffectsAndParticles();
    CHARACTER& actor = CharactersClient[2];
    actor.Object.Live = true;
    actor.Dead = 0;
    actor.Object.Type = 0;
    actor.Object.Scale = 2.f;
    Vector(10.f, 20.f, 30.f, actor.Object.Position);
    actor.Object.BoneTransform = bones;
    actor.Weapon[0].Type = MODEL_GREAT_REIGN_CROSSBOW;
    actor.Weapon[0].LinkBone = 1;
    actor.Weapon[1].Type = -1;

    CreateArrows(nullptr, &actor.Object, nullptr, 0, 0, 0);
    CreateArrows(&actor, nullptr, nullptr, 0, 0, 0);
    AssertParticlesAt(BITMAP_SPARK, 0, actor.Object.Position);

    Vector(-500.f, -500.f, -500.f, model->BodyOrigin);
    model->BodyScale = 9.f;
    CreateArrows(&actor, &actor.Object, nullptr, 0, 0, 0);
    vec3_t expectedValid{212.f, 40.f, -230.f};
    AssertParticlesAt(BITMAP_SPARK, 15, expectedValid);
    (void)CountJointsAt(BITMAP_JOINT_SPARK, expectedValid);
    Require(Near(model->BodyOrigin[0], 10.f) && Near(model->BodyScale, 2.f));

    ClearEffectsAndParticles();
    actor.Object.BoneTransform = nullptr;
    CreateArrows(&actor, &actor.Object, nullptr, 0, 0, 0);
    AssertParticlesAt(BITMAP_SPARK, 15, actor.Object.Position);

    ClearEffectsAndParticles();
    actor.Object.BoneTransform = bones;
    actor.Object.Type = MAX_MODELS;
    CreateArrows(&actor, &actor.Object, nullptr, 0, 0, 0);
    AssertParticlesAt(BITMAP_SPARK, 15, actor.Object.Position);

    ClearEffectsAndParticles();
    actor.Object.Type = 0;
    actor.Weapon[0].LinkBone = model->NumBones;
    CreateArrows(&actor, &actor.Object, nullptr, 0, 0, 0);
    AssertParticlesAt(BITMAP_SPARK, 15, actor.Object.Position);

    actor.Weapon[0].LinkBone = 1;
    const float savedFactor = FPS_ANIMATION_FACTOR;
    FPS_ANIMATION_FACTOR = 25.f / 240.f;
    int totalJointSparks = 0;
    for (int burst = 0; burst < 40; ++burst)
    {
        ClearEffectsAndParticles();
        CreateArrows(&actor, &actor.Object, nullptr, 0, 0, 0);
        totalJointSparks += CountJointsAt(BITMAP_JOINT_SPARK, expectedValid);
    }
    FPS_ANIMATION_FACTOR = savedFactor;
    // 600 trials at 50% (Random::FpsCheck(2)): rand_fps_check(2) at 240 FPS would yield ~31.
    Require(totalJointSparks >= 220 && totalJointSparks <= 380);

    actor.Object.BoneTransform = nullptr;
    ClearEffectsAndParticles();
}
}
int main()
{
    auto roster      = std::make_unique<CHARACTER[]>(MAX_CHARACTERS_CLIENT);
    auto hero        = std::make_unique<CHARACTER>();
    auto machine     = std::make_unique<CHARACTER_MACHINE>();
    auto model       = std::make_unique<BMD>();
    CharactersClient = roster.get();
    Hero             = hero.get();
    CharacterMachine = machine.get();
    Models           = model.get();
    model->NumBones  = 3;
    model->BodyScale = 1.f;
    vec34_t bones[3]{};
    for (int i = 0; i < 3; ++i)
    {
        bones[i][0][0] = 1.f;
        bones[i][1][1] = 1.f;
        bones[i][2][2] = 1.f;
        bones[i][0][3] = 100.f + i;
    }
    MovingRegisteredPlacement();
    DetachedFactoryOwner();
    WorldPoolsAndDeathAnimation();
    MagicShinyGuardsAndTransform(model.get(), bones);
    CreateArrowsGuardsAndSparkRng(model.get(), bones);
    model->BodyScale = 1.f;
    Vector(0.f, 0.f, 0.f, model->BodyOrigin);
    Particles[0].Type = BITMAP_SHINY + 2;
    for (int i = 0; i < 100000; ++i)
    {
        CharacterSteps(i, Particles[0], bones);
        OtherPools(Particles[0]);
        TypedTokens();
        LinkedGeneration();
        DetachedWorld();
    }
    Models           = nullptr;
    CharacterMachine = nullptr;
    CharactersClient = Hero = nullptr;
    model->NumBones         = 0;
    std::puts("real pools: 100000 cycles, stale reads=0, wrong-hero reads=0");
}
