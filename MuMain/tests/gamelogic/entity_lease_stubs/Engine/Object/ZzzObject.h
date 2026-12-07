// Purpose: Project only the ground-item fields consumed by the collector lease.
// Entry points: ITEM_t and the synthetic viewport slot array.
// Collaborators: LeaseFixtureObject and the real PetEntityRefs resolver.
// Invariant: Viewport indexes stay stable while drop contents may be recycled.
#pragma once
#include "ZzzCharacter.h"

struct tagITEM
{
    unsigned Key{};
    int Type{};
    int Level{};
};

struct ITEM_t
{
    int Key{};
    tagITEM Item{};
    LeaseFixtureObject Object{};
};

inline constexpr int MAX_ITEMS = 8;
extern ITEM_t Items[MAX_ITEMS];
