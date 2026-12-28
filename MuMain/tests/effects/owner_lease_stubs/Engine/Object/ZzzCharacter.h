// Purpose: Project only the CHARACTER fields consumed by Render::Effects::OwnerLease.
// Entry points: CHARACTER class and synthetic roster globals (CharactersClient, Hero, CharacterView).
// Collaborators: Production Render/Effects/OwnerLease.cpp and OwnerLeaseCharacterAbaTests.cpp.
// Invariant: Character slots may recycle at the same address with unchanged Key and bumped RosterGeneration.
#pragma once

#include <cstdint>

class CHARACTER
{
public:
    int           Key{};
    OBJECT        Object{};
    std::uint64_t RosterGeneration{};
};

extern CHARACTER* CharactersClient;
extern CHARACTER* Hero;
extern CHARACTER  CharacterView;
