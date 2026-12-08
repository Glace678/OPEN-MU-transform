// Purpose: Exercise the production character/loot adapters against small synthetic pools.
// Entry points: Doctest cases from gamelogic_pet_entity_adapter_tests.
// Collaborators: PetEntityRefs.cpp and render scene-generation ownership.
// Invariant: Unrelated and newly recycled slots cannot pass an existing lease.
#include "doctest.h"
#include "Engine/Object/WorldInstanceStamps.h"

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
    roster[1] = {17, {2, 1230, true}};
    CHECK(CaptureCharacter(-1).Captured() == false);
    CHECK(CaptureCharacter(MAX_CHARACTERS_CLIENT).Captured() == false);
    const auto lease = CaptureCharacter(1);
    const auto owner = CharacterOwnerLease::Capture(&roster[1]);
    REQUIRE(ResolveCharacter(lease) == &roster[1]);
    REQUIRE(owner.Resolve() == &roster[1]);

    roster[1].Object.Live = false;
    CHECK(ResolveCharacter(lease) == nullptr);
    roster[1] = {34, {2, 1230, true}};
    CHECK(ResolveCharacter(lease) == nullptr);
    CHECK(owner.Resolve() == nullptr);

    roster[1] = {17, {2, 1240, true}};
    CHECK(ResolveCharacter(lease) == nullptr);
    const auto current = CaptureCharacter(1);
    CHECK(ResolveCharacter(current) == &roster[1]);
    ++epoch;
    CHECK(ResolveCharacter(current) == nullptr);

    CHARACTER unrelated{17, {2, 1240, true}};
    CHECK(CharacterOwnerLease::Capture(&unrelated).Resolve() == nullptr);
    CharacterView = {81, {3, 1100, true}};
    CHECK(CharacterOwnerLease::Capture(&CharacterView).Resolve() == &CharacterView);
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
    roster[0] = {23, {1, 700, true}};
    roster[1] = {74, {2, 755, true}};
    const auto combo = RageComboTarget::Capture(&roster[0], 1, 263);
    REQUIRE(combo.Resolve(&roster[0], 1, 263) == &roster[1]);
    CHECK(combo.Resolve(&roster[0], 1, 264) == nullptr);
    CHECK(combo.Resolve(&roster[0], 2, 263) == nullptr);
    CHECK(combo.Resolve(&roster[2], 1, 263) == nullptr);

    roster[1].Dead = 1;
    CHECK(combo.Resolve(&roster[0], 1, 263) == nullptr);
    roster[1] = {75, {2, 755, true}};
    CHECK(combo.Resolve(&roster[0], 1, 263) == nullptr);

    roster[1] = {74, {2, 755, true}};
    roster[0].Key = 24;
    CHECK(combo.Resolve(&roster[0], 1, 263) == nullptr);
    roster[0].Key = 23;
    ++epoch;
    CHECK(combo.Resolve(&roster[0], 1, 263) == nullptr);
}
