// 职责：在实际场景池中识别挂接的所有者。
// 入口：Capture、Matches 与 SyncAndValidate。
// 上游：特效出生与更新。
// 下游：定长池世代及角色键。
// 不变量：先核对地图与槽位再读取所有者。
#include "stdafx.h"
#include "OwnerLease.h"
#include "EffectStep.h"
#include "EffectPools.h"
#include "ZzzEffect.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include <array>
#include <span>

namespace Render::Effects
{
const CHARACTER* OwnerLease::CharacterFor(const OBJECT* owner)
{
    if (!owner)
        return nullptr;
    if (CharactersClient)
    {
        const int index = SlotIndex(owner, &CharactersClient[0].Object, sizeof(CHARACTER), MAX_CHARACTERS_CLIENT);
        if (index >= 0)
            return &CharactersClient[index];
    }
    if (Hero && owner == &Hero->Object)
        return Hero;
    return owner == &CharacterView.Object ? &CharacterView : nullptr;
}

namespace
{
struct FixedSlotState
{
    std::uint64_t mapEpoch           = 0;
    std::uint64_t explicitGeneration = 0;
    std::uint64_t token              = 0;
    bool          wasLive            = false;
};

std::uint64_t ObserveFixedPoolSlot(FixedSlotState& state, const OBJECT& obj)
{
    const bool mapChanged = (state.mapEpoch != Step::mapGeneration);
    const bool genChanged = (obj.m_uGeneration != state.explicitGeneration);
    const bool reborn     = (!state.wasLive && obj.Live);
    if (mapChanged || genChanged || reborn || state.token == 0)
    {
        state.mapEpoch           = Step::mapGeneration;
        state.explicitGeneration = obj.m_uGeneration;
        state.token              = NextWorldObjectGeneration();
    }
    state.wasLive = obj.Live;
    return state.token;
}

template <class Slot, class Pool>
bool PoolStamp(OBJECT* owner, Slot* slots, int count, Pool& pool, AttachmentKind kind, OwnerStamp& out)
{
    const int index = SlotIndex(owner, slots, sizeof(Slot), count);
    if (index < 0)
        return false;
    out = {slots, pool.Generation(index), kind, slots[index].Live};
    return true;
}

template <class Slot>
bool FixedWorldPoolStamp(
    OBJECT* owner, Slot* first, const OBJECT* firstObject, std::span<FixedSlotState> states, OwnerStamp& out)
{
    const int index = SlotIndex(owner, firstObject, sizeof(Slot), static_cast<int>(states.size()));
    if (index < 0)
        return false;
    const auto token = ObserveFixedPoolSlot(states[static_cast<std::size_t>(index)], *owner);
    out              = {first, token, AttachmentKind::WorldPool, owner->Live};
    return true;
}

OwnerStamp Identify(OBJECT* owner)
{
    if (!owner)
        return {};
    static std::array<FixedSlotState, MAX_ITEMS>  s_itemStates{};
    static std::array<FixedSlotState, MAX_BOIDS>  s_boidStates{};
    static std::array<FixedSlotState, MAX_MOUNTS> s_mountStates{};
    static std::array<FixedSlotState, MAX_FISHS>  s_fishStates{};
    OwnerStamp result;
    if (PoolStamp(owner, ::Effects, MAX_EFFECTS, Pools::effects, AttachmentKind::Effect, result) ||
        PoolStamp(owner, Joints, MAX_JOINTS, Pools::joints, AttachmentKind::Joint, result) ||
        PoolStamp(owner, Particles, MAX_PARTICLES, Pools::particles, AttachmentKind::Particle, result) ||
        PoolStamp(owner, Sprites, MAX_SPRITES, Pools::sprites, AttachmentKind::Sprite, result) ||
        FixedWorldPoolStamp(owner, Items, &Items[0].Object, s_itemStates, result) ||
        FixedWorldPoolStamp(owner, Boids, Boids, s_boidStates, result) ||
        FixedWorldPoolStamp(owner, Mounts, Mounts, s_mountStates, result) ||
        FixedWorldPoolStamp(owner, Fishs, Fishs, s_fishStates, result))
        return result;
    auto*     skills = g_SkillEffects.GetEffect(0);
    const int skill  = SlotIndex(owner, skills, sizeof(OBJECT), MAX_SKILL_EFFECTS);
    if (skill >= 0)
        return {skills, SkillSlotGeneration(skill), AttachmentKind::Skill, skills[skill].Live};
    if (const auto* c = OwnerLease::CharacterFor(owner))
        return {c, static_cast<std::uint64_t>(c->Key), AttachmentKind::Character, c->Object.Live};
    if (const auto worldGen = LookupWorldObjectGeneration(owner); worldGen != 0)
        return {ObjectBlock, worldGen, AttachmentKind::WorldPool, owner->Live};
    return {nullptr, 0, AttachmentKind::External, false};
}
}

void OwnerLease::SyncSecondary(OBJECT* primary, bool retargeted)
{
    OBJECT*    next = primary ? primary->Owner : nullptr;
    const auto id   = Identify(next);
    if (retargeted || next != secondaryPtr)
    {
        secondaryPtr   = next;
        secondaryStamp = id;
        return;
    }
    if (!id.live || !secondaryStamp.SameIdentity(id))
        secondaryStamp.live = false;
}

OBJECT* OwnerLease::ResolveSecondary(OBJECT* primary) const
{
    if (!primary || !Matches(primary) || primary->Owner != secondaryPtr || !secondaryPtr)
        return nullptr;
    const auto id = Identify(secondaryPtr);
    if (id.kind == AttachmentKind::Particle || id.kind == AttachmentKind::Joint)
        return nullptr;
    return secondaryStamp.live && id.live && secondaryStamp.SameIdentity(id) ? secondaryPtr : nullptr;
}

OwnerLease OwnerLease::Capture(OBJECT* owner)
{
    OwnerLease result{owner, Step::mapGeneration, Identify(owner)};
    if (result.Accepts(owner, result.epoch, result.stamp))
        result.SyncSecondary(owner, true);
    return result;
}

bool OwnerLease::SyncAndValidate(OBJECT* owner)
{
    if (epoch != Step::mapGeneration)
        return false;
    const bool retargeted = owner != tracked;
    if (!SyncIdentity(owner, epoch, Identify(owner)))
        return false;
    SyncSecondary(owner, retargeted);
    return true;
}

bool OwnerLease::Matches(OBJECT* owner) const
{
    if (epoch != Step::mapGeneration || owner != tracked)
        return false;
    return Accepts(owner, epoch, Identify(owner));
}
}
