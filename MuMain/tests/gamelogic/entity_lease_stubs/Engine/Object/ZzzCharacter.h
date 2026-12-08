// Purpose: Project only the character fields consumed by pet identity bindings.
// Entry points: CHARACTER and the synthetic roster globals.
// Collaborators: PetEntityRefs.cpp and Engine/Object/ZzzObject.h test projections.
// Invariant: The roster can reuse the same address with a new character identity.
#pragma once

#include <cstdint>

struct LeaseFixtureObject
{
    int Kind{};
    int InitialSceneTime{};
    bool Live{};
    float Position[3]{};
};

class CHARACTER
{
public:
    int Key{};
    LeaseFixtureObject Object{};
    int Dead{};
    std::uint32_t RosterIncarnation{};
    std::uint64_t RosterGeneration{};
};

inline constexpr int MAX_CHARACTERS_CLIENT = 4;
extern CHARACTER* CharactersClient;
extern CHARACTER CharacterView;
