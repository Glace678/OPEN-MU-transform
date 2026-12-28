// Purpose: Verify production Render/Effects/OwnerLease.cpp character ABA rejection via RosterGeneration.
// Entry points: Doctest cases in effects_owner_lease_character_aba_tests.
// Collaborators: Production OwnerLease.cpp and minimal owner_lease_stubs pool globals.
// Invariant: Recycled character slots with identical Key or Key == 0 never pass an existing OwnerLease.
#include "doctest.h"
#include "stdafx.h"
#include "Render/Effects/EffectLimits.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/OwnerLease.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Skills/SkillEffectMgr.h"

#include <array>
#include <cstdint>
#include <random>

OBJECT          Effects[MAX_EFFECTS]{};
OBJECT          Sprites[MAX_SPRITES]{};
JOINT           Joints[MAX_JOINTS]{};
PARTICLE        Particles[MAX_PARTICLES]{};
ITEM_t          Items[MAX_ITEMS]{};
OBJECT          Boids[MAX_BOIDS]{};
OBJECT          Mounts[MAX_MOUNTS]{};
OBJECT          Fishs[MAX_FISHS]{};
CSkillEffectMgr g_SkillEffects{};

namespace
{
std::array<CHARACTER, MAX_CHARACTERS_CLIENT> g_roster{};
CHARACTER                                    g_heroStorage{};
std::array<std::uint64_t, MAX_SKILL_EFFECTS> g_skillGenerations{};
std::uint64_t                                g_nextRosterGeneration = 1;

std::uint64_t NextRosterGeneration()
{
    return g_nextRosterGeneration++;
}

void ResetCharacterFixture()
{
    ++Render::Effects::Step::mapGeneration;
    g_roster.fill({});
    g_heroStorage   = {};
    CharacterView   = {};
    CharactersClient = g_roster.data();
    Hero             = &g_heroStorage;
}

void SpawnCharacter(CHARACTER& slot, int key)
{
    slot.Key              = key;
    slot.RosterGeneration = NextRosterGeneration();
    slot.Object.Live      = true;
    slot.Object.Owner     = nullptr;
}

void RecycleCharacter(CHARACTER& slot, int nextKey)
{
    slot.Object.Live      = false;
    slot.RosterGeneration = NextRosterGeneration();
    slot.Key              = nextKey;
    slot.RosterGeneration = NextRosterGeneration();
    slot.Object.Live      = true;
    slot.Object.Owner     = nullptr;
}

CHARACTER& PickStressSlot(std::mt19937_64& rng)
{
    const std::uint64_t bucket = rng() % 10;
    if (bucket == 0)
        return *Hero;
    if (bucket == 1)
        return CharacterView;
    return g_roster[rng() % 16];
}
}  // namespace

CHARACTER* CharactersClient = g_roster.data();
CHARACTER* Hero             = &g_heroStorage;
CHARACTER  CharacterView{};

namespace Render::Effects
{
const std::uint64_t& SkillSlotGeneration(int index)
{
    return g_skillGenerations[static_cast<std::size_t>(index)];
}
}  // namespace Render::Effects

TEST_CASE("OwnerLease rejects zero RosterGeneration across CharactersClient, Hero, and CharacterView")
{
    using Render::Effects::OwnerLease;
    ResetCharacterFixture();

    CHARACTER* slots[3] = {&g_roster[2], Hero, &CharacterView};
    for (CHARACTER* slot : slots)
    {
        slot->Key              = 42;
        slot->RosterGeneration = 0;
        slot->Object.Live      = true;

        auto lease = OwnerLease::Capture(&slot->Object);
        CHECK_FALSE(lease.Matches(&slot->Object));
        CHECK_FALSE(lease.SyncAndValidate(&slot->Object));
    }

    SpawnCharacter(CharacterView, 77);
    g_roster[4].Key              = 99;
    g_roster[4].RosterGeneration = 0;
    g_roster[4].Object.Live      = true;
    CharacterView.Object.Owner   = &g_roster[4].Object;

    auto chainLease = OwnerLease::Capture(&CharacterView.Object);
    CHECK(chainLease.Matches(&CharacterView.Object));
    CHECK(chainLease.ResolveSecondary(&CharacterView.Object) == nullptr);
}

TEST_CASE("OwnerLease rejects same-key and zero-key ABA recycling on CharactersClient, Hero, and CharacterView")
{
    using Render::Effects::OwnerLease;
    ResetCharacterFixture();

    const int keysToVerify[2] = {1042, 0};
    CHARACTER* slots[3]       = {&g_roster[7], Hero, &CharacterView};

    for (int key : keysToVerify)
    {
        for (CHARACTER* slot : slots)
        {
            SpawnCharacter(*slot, key);
            auto lease = OwnerLease::Capture(&slot->Object);
            REQUIRE(lease.Matches(&slot->Object));
            REQUIRE(lease.SyncAndValidate(&slot->Object));

            RecycleCharacter(*slot, key);
            CHECK_FALSE(lease.Matches(&slot->Object));
            CHECK_FALSE(lease.SyncAndValidate(&slot->Object));

            auto freshLease = OwnerLease::Capture(&slot->Object);
            CHECK(freshLease.Matches(&slot->Object));
            CHECK(freshLease.SyncAndValidate(&slot->Object));
        }
    }
}

TEST_CASE("OwnerLease secondary chains reject recycled character owners and allow clean retargeting")
{
    using Render::Effects::OwnerLease;
    ResetCharacterFixture();

    SpawnCharacter(CharacterView, 0);
    SpawnCharacter(g_roster[3], 515);
    SpawnCharacter(*Hero, 0);
    CharacterView.Object.Owner = &g_roster[3].Object;

    auto lease = OwnerLease::Capture(&CharacterView.Object);
    REQUIRE(lease.ResolveSecondary(&CharacterView.Object) == &g_roster[3].Object);

    RecycleCharacter(g_roster[3], 515);
    CHECK(lease.ResolveSecondary(&CharacterView.Object) == nullptr);
    CHECK(lease.SyncAndValidate(&CharacterView.Object));
    CHECK(lease.ResolveSecondary(&CharacterView.Object) == nullptr);

    CharacterView.Object.Owner = &Hero->Object;
    CHECK(lease.SyncAndValidate(&CharacterView.Object));
    CHECK(lease.ResolveSecondary(&CharacterView.Object) == &Hero->Object);

    RecycleCharacter(*Hero, 0);
    CHECK(lease.ResolveSecondary(&CharacterView.Object) == nullptr);
    CHECK(lease.SyncAndValidate(&CharacterView.Object));
    CHECK(lease.ResolveSecondary(&CharacterView.Object) == nullptr);
}

TEST_CASE("OwnerLease fixed-seed ABA stress reports zero stale reads across recycled character slots")
{
    using Render::Effects::OwnerLease;
    ResetCharacterFixture();

    constexpr std::uint64_t seed   = 0x5EED2026ULL;
    constexpr int           cycles = 50000;
    std::mt19937_64         rng(seed);

    std::uint64_t staleMatches     = 0;
    std::uint64_t staleSyncs       = 0;
    std::uint64_t staleSecondaries = 0;
    std::uint64_t validChecks      = 0;

    for (int step = 0; step < cycles; ++step)
    {
        CHARACTER& primary   = PickStressSlot(rng);
        CHARACTER& secondary = (&primary == &g_roster[0]) ? g_roster[1] : g_roster[0];

        const int primaryKey   = (rng() & 1U) ? 0 : static_cast<int>(rng() % 32);
        const int secondaryKey = (rng() & 1U) ? 0 : static_cast<int>(rng() % 32);
        SpawnCharacter(primary, primaryKey);
        SpawnCharacter(secondary, secondaryKey);
        primary.Object.Owner = &secondary.Object;

        auto lease = OwnerLease::Capture(&primary.Object);
        if (lease.Matches(&primary.Object) && lease.ResolveSecondary(&primary.Object) == &secondary.Object)
            ++validChecks;

        const int recycledSecondaryKey = (rng() & 1U) ? secondaryKey : 0;
        RecycleCharacter(secondary, recycledSecondaryKey);
        if (lease.ResolveSecondary(&primary.Object) != nullptr)
            ++staleSecondaries;

        const int recycledPrimaryKey = (rng() & 1U) ? primaryKey : 0;
        RecycleCharacter(primary, recycledPrimaryKey);
        if (lease.Matches(&primary.Object))
            ++staleMatches;
        if (lease.SyncAndValidate(&primary.Object))
            ++staleSyncs;
    }

    CHECK(validChecks == static_cast<std::uint64_t>(cycles));
    CHECK(staleMatches == 0);
    CHECK(staleSyncs == 0);
    CHECK(staleSecondaries == 0);
}
