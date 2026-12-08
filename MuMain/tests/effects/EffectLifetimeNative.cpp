// 职责：在真实游戏对象池执行十万次生命周期压力测试。
// 入口：main。
// 上游：CTest 与地址、未定义行为检测器。
// 下游：OwnerLease、HandPosition 与实际池回收。
// 不变量：过期对象不再影响手部位置。
#include "stdafx.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/HandAttachment.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/ZzzBMD.h"
#include "World/MapInfra/MapManager.h"
#include <cstdio>
#include <cstdlib>
#include <memory>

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
    Items[2].Object.Live          = true;
    Items[2].Object.m_uGeneration = FX::NextWorldObjectGeneration();
    Items[2].Object.Position[0]   = 55.f;
    Boids[2].Live                 = true;
    Boids[2].Position[0]          = 66.f;
    Mounts[2].Live                = true;
    Fishs[2].Live                 = true;

    auto itemLease  = FX::OwnerLease::Capture(&Items[2].Object);
    auto boidLease  = FX::OwnerLease::Capture(&Boids[2]);
    auto mountLease = FX::OwnerLease::Capture(&Mounts[2]);
    auto fishLease  = FX::OwnerLease::Capture(&Fishs[2]);
    Require(itemLease.Matches(&Items[2].Object) && boidLease.Matches(&Boids[2]));
    Require(mountLease.Matches(&Mounts[2]) && fishLease.Matches(&Fishs[2]));

    // Recycling slot 2 in Boids must not invalidate slot 2 in Items, Mounts, or Fishs.
    Boids[2].Live = false;
    Require(!boidLease.Matches(&Boids[2]));
    Boids[2].Live = true;
    Require(!boidLease.Matches(&Boids[2]) && !boidLease.SyncAndValidate(&Boids[2]));
    Require(itemLease.Matches(&Items[2].Object) && mountLease.Matches(&Mounts[2]) && fishLease.Matches(&Fishs[2]));

    // Same-slot ABA respawn on Items[2] without an observed Live=false frame still invalidates old leases.
    Items[2].Object.m_uGeneration = FX::NextWorldObjectGeneration();
    Require(!itemLease.Matches(&Items[2].Object) && !itemLease.SyncAndValidate(&Items[2].Object));
    auto freshItemLease = FX::OwnerLease::Capture(&Items[2].Object);
    Require(freshItemLease.Matches(&Items[2].Object));

    Items[2].Object.Live = false;
    Boids[2].Live        = false;
    Mounts[2].Live       = false;
    Fishs[2].Live        = false;
    Require(!freshItemLease.SyncAndValidate(&Items[2].Object));

    auto& dying       = CharactersClient[5];
    dying.Object.Live = true;
    dying.Dead        = 12;
    auto dyingLease   = FX::OwnerLease::Capture(&dying.Object);
    Require(dyingLease.Matches(&dying.Object));
    dying.Object.Live = false;
    Require(!dyingLease.SyncAndValidate(&dying.Object));
}

void WorldObjectHeapGenerationIsolation()
{
    const int previousWorld = gMapManager.WorldActive;
    gMapManager.WorldActive = WD_0LORENCIA;

    vec3_t  pos{500.f, 500.f, 0.f};
    vec3_t  ang{};
    OBJECT* first = CreateObject(0, pos, ang, 1.0f);
    Require(first != nullptr && first->m_uGeneration != 0);
    const std::uint64_t firstGen   = first->m_uGeneration;
    auto                worldLease = FX::OwnerLease::Capture(first);
    Require(worldLease.Matches(first) && worldLease.SyncAndValidate(first));

    DeleteObject(first, &ObjectBlock[first->Block]);
    Require(FX::LookupWorldObjectGeneration(first) == 0);

    OBJECT* second = CreateObject(0, pos, ang, 1.0f);
    Require(second != nullptr && second->m_uGeneration > firstGen);
    Require(!worldLease.Matches(second) && !worldLease.SyncAndValidate(second));
    auto secondLease = FX::OwnerLease::Capture(second);
    Require(secondLease.Matches(second));
    DeleteObject(second, &ObjectBlock[second->Block]);

    gMapManager.WorldActive = previousWorld;
}
}
int main()
{
    auto roster      = std::make_unique<CHARACTER[]>(MAX_CHARACTERS_CLIENT);
    auto hero        = std::make_unique<CHARACTER>();
    auto model       = std::make_unique<BMD>();
    CharactersClient = roster.get();
    Hero             = hero.get();
    Models           = model.get();
    model->NumBones  = 3;
    model->BodyScale = 1.f;
    vec34_t bones[3]{};
    for (int i = 0; i < 3; ++i)
        bones[i][0][3] = 100.f + i;
    DetachedFactoryOwner();
    WorldPoolsAndDeathAnimation();
    WorldObjectHeapGenerationIsolation();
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
    CharactersClient = Hero = nullptr;
    model->NumBones         = 0;
    std::puts("real pools: 100000 cycles, stale reads=0, wrong-hero reads=0");
}
