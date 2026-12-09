// Purpose: Exercise the production character/loot adapters against small synthetic pools.
// Entry points: Doctest cases from gamelogic_pet_entity_adapter_tests.
// Collaborators: PetEntityRefs.cpp and render scene-generation ownership.
// Invariant: Unrelated and newly recycled slots cannot pass an existing lease.
#include "doctest.h"
#include "Engine/Object/WorldInstanceStamps.h"

#include <limits>

#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Pets/PetEntityRefs.h"
#include "GameLogic/Social/RageComboTarget.h"
#include "Render/Effects/EffectStep.h"

namespace
{
CHARACTER roster[MAX_CHARACTERS_CLIENT]{};
}

CHARACTER* CharactersClient = roster;
CHARACTER CharacterView;
ITEM_t Items[MAX_ITEMS]{};

TEST_CASE("Production character adapter rejects a replaced or out-of-epoch roster entry")
{
    using namespace GameLogic::Pets;
    auto& epoch = Render::Effects::Step::mapGeneration;
    ++epoch;
    roster[1] = {17, {2, 1230, true}, 0, 1u, 1ULL};
    CHECK(CaptureCharacter(-1).Captured() == false);
    CHECK(CaptureCharacter(MAX_CHARACTERS_CLIENT).Captured() == false);
    const auto lease = CaptureCharacter(1);
    const auto owner = CharacterOwnerLease::Capture(&roster[1]);
    REQUIRE(ResolveCharacter(lease) == &roster[1]);
    REQUIRE(owner.Resolve() == &roster[1]);

    roster[1].Object.Live = false;
    CHECK(ResolveCharacter(lease) == nullptr);
    roster[1] = {34, {2, 1230, true}, 0, 2u, 2ULL};
    CHECK(ResolveCharacter(lease) == nullptr);
    CHECK(owner.Resolve() == nullptr);

    roster[1] = {17, {2, 1240, true}, 0, 1u, 3ULL};
    CHECK(ResolveCharacter(lease) == nullptr);
    const auto current = CaptureCharacter(1);
    CHECK(ResolveCharacter(current) == &roster[1]);
    ++epoch;
    CHECK(ResolveCharacter(current) == nullptr);

    CHARACTER unrelated{17, {2, 1240, true}, 0, 1u, 3ULL};
    CHECK(CharacterOwnerLease::Capture(&unrelated).Resolve() == nullptr);
    CharacterView = {81, {3, 1100, true}, 0, 5u, 5ULL};
    CHECK(CharacterOwnerLease::Capture(&CharacterView).Resolve() == &CharacterView);
}

TEST_CASE("Character lease rejects same-tick ABA reuse via RosterIncarnation and accepts wide 32-bit keys")
{
    using namespace GameLogic::Pets;
    using GameLogic::Social::RageComboTarget;
    auto& epoch = Render::Effects::Step::mapGeneration;
    ++epoch;

    roster[0] = {70000, {1, 900, true}, 0, 10u, 10ULL};
    roster[2] = {-32768, {2, 900, true}, 0, 20u, 20ULL};

    const auto wideLease = CaptureCharacter(0);
    const auto negLease = CaptureCharacter(2);
    const auto combo = RageComboTarget::Capture(&roster[0], 2, 263);
    REQUIRE(ResolveCharacter(wideLease) == &roster[0]);
    REQUIRE(ResolveCharacter(negLease) == &roster[2]);
    REQUIRE(combo.Resolve(&roster[0], 2, 263) == &roster[2]);

    // Same Key, same Kind, same InitialSceneTime (same-frame respawn), but new RosterIncarnation: must reject!
    roster[2].RosterGeneration += (1ULL << 32);
    CHECK(ResolveCharacter(negLease) == nullptr);
    roster[2].RosterGeneration = 20;
    roster[2].RosterIncarnation = 21u;
    CHECK(ResolveCharacter(negLease) == nullptr);
    CHECK(combo.Resolve(&roster[0], 2, 263) == nullptr);

    roster[0] = {std::numeric_limits<int>::max(), {1, 905, true}, 0, 30u, 30ULL};
    const auto maxLease = CaptureCharacter(0);
    CHECK(ResolveCharacter(maxLease) == &roster[0]);
}

TEST_CASE("Production collector adapter rejects a recycled, moved or retired ground item")
{
    using GameLogic::Pets::LootSlotLease;
    auto& epoch = Render::Effects::Step::mapGeneration;
    ++epoch;
    Items[3] = {20, {225, 995, 17}, {0, 0, true, {20.0f, 30.0f, 50.0f}}};
    using Ground = Engine::WorldInstances::Slots<Engine::WorldInstances::Family::Ground, MAX_ITEMS>;
    Ground::Birth(Items, &Items[3]);
    const auto loot = LootSlotLease::Capture(3);
    REQUIRE(loot.ResolveIndex() == 3);
    CHECK(LootSlotLease::Capture(MAX_ITEMS).ResolveIndex() == -1);
    Items[3].Object.Position[2] = 45.0f;
    CHECK(loot.ResolveIndex() == 3);
    Items[3].Item.Key = 226;
    CHECK(loot.ResolveIndex() == -1);
    Items[3].Item.Key = 225;
    Items[3].Object.Position[0] = 21.0f;
    CHECK(loot.ResolveIndex() == -1);
    Items[3].Object.Position[0] = 20.0f;
    Items[3].Object.Live = false;
    CHECK(loot.ResolveIndex() == -1);
    Items[3].Object.Live = true;
    Ground::Birth(Items, &Items[3]);
    CHECK(loot.ResolveIndex() == -1); // Same position, key, type and level in the same tick.
    const auto next = LootSlotLease::Capture(3);
    REQUIRE(next.ResolveIndex() == 3);
    ++epoch;
    CHECK(next.ResolveIndex() == -1);
}

TEST_CASE("A delayed rage fighter strike never follows a different live roster occupant")
{
    using GameLogic::Social::RageComboTarget;
    auto& epoch = Render::Effects::Step::mapGeneration;
    ++epoch;
    roster[0] = {23, {1, 700, true}, 0, 1u, 1ULL};
    roster[1] = {74, {2, 755, true}, 0, 2u, 2ULL};
    const auto combo = RageComboTarget::Capture(&roster[0], 1, 263);
    REQUIRE(combo.Resolve(&roster[0], 1, 263) == &roster[1]);
    CHECK(combo.Resolve(&roster[0], 1, 264) == nullptr);
    CHECK(combo.Resolve(&roster[0], 2, 263) == nullptr);
    CHECK(combo.Resolve(&roster[2], 1, 263) == nullptr);

    roster[1].Dead = 1;
    CHECK(combo.Resolve(&roster[0], 1, 263) == nullptr);
    roster[1] = {75, {2, 755, true}, 0, 3u, 3ULL};
    CHECK(combo.Resolve(&roster[0], 1, 263) == nullptr);

    roster[1] = {74, {2, 755, true}, 0, 2u, 2ULL};
    roster[0].Key = 24;
    CHECK(combo.Resolve(&roster[0], 1, 263) == nullptr);
    roster[0].Key = 23;
    ++epoch;
    CHECK(combo.Resolve(&roster[0], 1, 263) == nullptr);
}
