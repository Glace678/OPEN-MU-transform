// Purpose: Translate client entity pools to checked leases for delayed pet work.
// Entry points: CaptureCharacter, CharacterOwnerLease and LootSlotLease.
// Collaborators: The character roster, ground-item array and map lifetime.
// Invariant: No caller may resolve a lease outside its original scene generation.
#pragma once

#include "GameLogicEntityRef.h"

class CHARACTER;
struct tagITEM;

namespace GameLogic::Pets
{
Entity::SlotLease CaptureCharacter(int index);
CHARACTER* ResolveCharacter(Entity::SlotLease lease);
CHARACTER* ResolveLivingCharacter(Entity::SlotLease lease);

class CharacterOwnerLease
{
public:
    static CharacterOwnerLease Capture(const CHARACTER* owner);
    [[nodiscard]] CHARACTER* Resolve() const;

private:
    Entity::SlotLease m_slot;
    bool m_preview = false;
};

class LootSlotLease
{
public:
    static LootSlotLease Capture(int index);
    [[nodiscard]] int ResolveIndex() const;

private:
    Entity::SlotLease m_slot;
    float m_x{};
    float m_y{};
};
}
