// Purpose: Match independent pet references to current engine pool identities.
// Entry points: Character and loot lease capture and resolution.
// Collaborators: Engine-managed pools and the existing scene generation counter.
// Invariant: Pointer recognition does not dereference arbitrary borrowed addresses.
#include "stdafx.h"
#include "Engine/Object/WorldInstanceStamps.h"

#include "PetEntityRefs.h"

#include <span>

#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzObject.h"
#include "Render/Effects/EffectStep.h"

namespace GameLogic::Pets
{
namespace
{
using Entity::Identity;

std::uint64_t SceneEpoch()
{
    return Render::Effects::Step::mapGeneration;
}

std::span<CHARACTER> Roster()
{
    return CharactersClient ? std::span<CHARACTER>(CharactersClient, MAX_CHARACTERS_CLIENT)
                            : std::span<CHARACTER>{};
}

Identity CharacterIdentity(const CHARACTER& slot)
{
    const auto instance = (static_cast<std::uint64_t>(slot.RosterIncarnation) << 32)
                        | static_cast<std::uint32_t>(slot.Object.InitialSceneTime);
    return {slot.Key, slot.Object.Kind, instance, slot.Object.Live, slot.RosterGeneration};
}

Identity LootIdentity(const ITEM_t& slot)
{
    // A local birth and the wire-visible identity are independent checks.
    const auto instance = (static_cast<std::uint64_t>(slot.Item.Key) << 32)
                        | static_cast<std::uint32_t>(slot.Item.Level);
    using Ground = Engine::WorldInstances::Slots<Engine::WorldInstances::Family::Ground, MAX_ITEMS>;
    const auto generation = Ground::ids[&slot - Items];
    return {slot.Key, slot.Item.Type, instance, generation != 0 && slot.Object.Live, generation};
}
}

Entity::SlotLease CaptureCharacter(int index)
{
    const auto roster = Roster();
    if (index < 0 || static_cast<std::size_t>(index) >= roster.size())
        return {};
    return Entity::SlotLease::Capture(index, CharacterIdentity(roster[index]), SceneEpoch());
}

CHARACTER* ResolveCharacter(Entity::SlotLease lease)
{
    return lease.Resolve(Roster(), SceneEpoch(), CharacterIdentity);
}

CHARACTER* ResolveLivingCharacter(Entity::SlotLease lease)
{
    auto* slot = ResolveCharacter(lease);
    return slot && slot->Dead == 0 ? slot : nullptr;
}

CharacterOwnerLease CharacterOwnerLease::Capture(const CHARACTER* owner)
{
    CharacterOwnerLease lease;
    if (owner == &CharacterView)
    {
        lease.m_preview = true;
        lease.m_slot = Entity::SlotLease::Capture(0, CharacterIdentity(CharacterView), SceneEpoch());
    }
    else
    {
        lease.m_slot = CaptureCharacter(Entity::SlotIndex(owner, std::span<const CHARACTER>(Roster())));
    }
    return lease;
}

CHARACTER* CharacterOwnerLease::Resolve() const
{
    if (m_preview)
        return m_slot.Resolve(std::span<CHARACTER>(&CharacterView, 1), SceneEpoch(), CharacterIdentity);

    return ResolveCharacter(m_slot);
}

LootSlotLease LootSlotLease::Capture(int index)
{
    if (index < 0 || index >= MAX_ITEMS)
        return {};

    const auto& slot = Items[index];
    LootSlotLease lease;
    lease.m_slot = Entity::SlotLease::Capture(index, LootIdentity(slot), SceneEpoch());
    lease.m_x = slot.Object.Position[0];
    lease.m_y = slot.Object.Position[1];
    return lease;
}

int LootSlotLease::ResolveIndex() const
{
    const auto* slot = m_slot.Resolve(std::span<ITEM_t>(Items), SceneEpoch(), LootIdentity);
    if (!slot || slot->Object.Position[0] != m_x || slot->Object.Position[1] != m_y)
        return -1;

    return m_slot.Index();
}
}
