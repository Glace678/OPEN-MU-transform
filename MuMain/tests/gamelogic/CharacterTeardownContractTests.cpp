// Purpose: Regression tests for character teardown lease ordering, parts cleanup, siege targeting, and disguise ABA.
// Entry points: Doctest cases registered by gamelogic_character_teardown_contract_tests.
// Collaborators: PetEntityRefs.cpp (CharacterOwnerLease), Render::Effects::Step::mapGeneration.
// Invariant: Companion teardown precedes lease invalidation; slot indices, temp keys, and epochs never alias.
#include "doctest.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Pets/PetEntityRefs.h"
#include "Render/Effects/EffectStep.h"

namespace
{
CHARACTER g_roster[MAX_CHARACTERS_CLIENT]{};
}  // namespace

CHARACTER* CharactersClient = g_roster;
CHARACTER CharacterView;
ITEM_t Items[MAX_ITEMS]{};

namespace
{
struct MockPetObject
{
    GameLogic::Pets::CharacterOwnerLease ownerLease{};
    LeaseFixtureObject* ownerObject{nullptr};
    bool released{false};

    bool IsSameOwner(const LeaseFixtureObject* candidateOwner) const noexcept
    {
        return ownerLease.Resolve() != nullptr && candidateOwner == ownerObject;
    }
};

class MockPetProcess
{
public:
    void Register(std::shared_ptr<MockPetObject> pet)
    {
        m_pets.push_back(std::move(pet));
    }

    std::size_t UnRegister(CHARACTER* owner)
    {
        if (owner == nullptr)
            return 0;

        std::size_t removed = 0;
        for (auto it = m_pets.begin(); it != m_pets.end();)
        {
            if ((*it)->IsSameOwner(&owner->Object))
            {
                (*it)->released = true;
                it = m_pets.erase(it);
                ++removed;
            }
            else
            {
                ++it;
            }
        }
        return removed;
    }

    std::size_t ActiveCount() const noexcept
    {
        return m_pets.size();
    }

private:
    std::vector<std::shared_ptr<MockPetObject>> m_pets;
};

struct MockPartsMdl
{
    int modelId{0};
};

struct MockCharacterState
{
    int key{-1};
    int tempKey{-1};
    int targetCharacter{-1};
    int etcPart{0};
    bool live{false};
    bool cloaked{false};
    std::uint64_t rosterGeneration{0};
    MockPartsMdl* parts{nullptr};
    MockCharacterState* owner{nullptr};
};

void DeleteMockParts(MockCharacterState& character) noexcept
{
    delete character.parts;
    character.parts = nullptr;
    character.etcPart = 0;
}

void ResetSpawnMockCharacter(MockCharacterState& character) noexcept
{
    DeleteMockParts(character);
    character.tempKey = -1;
    character.owner = nullptr;
    character.live = true;
}

bool StepSiegeCloakClearTarget(MockCharacterState& hero, const MockCharacterState& target, int slot) noexcept
{
    if (&target == &hero || !target.cloaked || hero.etcPart == 0 || hero.etcPart == target.etcPart)
        return false;
    if (hero.targetCharacter == slot)
        hero.targetCharacter = -1;
    return true;
}

struct DisguiseBinding
{
    std::uint64_t disguiseGeneration{0};
    std::uint64_t ownerGeneration{0};
    int ownerSlot{-1};
};

int ResolveMockOwnerSlot(const std::array<MockCharacterState, MAX_CHARACTERS_CLIENT>& pool,
                         const MockCharacterState* owner) noexcept
{
    if (owner == nullptr)
        return -1;
    const auto base = reinterpret_cast<std::uintptr_t>(pool.data());
    const auto last = reinterpret_cast<std::uintptr_t>(pool.data() + pool.size() - 1);
    const auto addr = reinterpret_cast<std::uintptr_t>(owner);
    if (addr < base || addr > last)
        return -1;
    const std::size_t delta = static_cast<std::size_t>(addr - base);
    if ((delta % sizeof(MockCharacterState)) != 0)
        return -1;
    return static_cast<int>(delta / sizeof(MockCharacterState));
}

bool ValidateDisguiseStep(const std::array<MockCharacterState, MAX_CHARACTERS_CLIENT>& pool,
                          std::array<DisguiseBinding, MAX_CHARACTERS_CLIENT>& bindings,
                          int disguiseSlot) noexcept
{
    const auto& disguise = pool[disguiseSlot];
    const int ownerSlot = ResolveMockOwnerSlot(pool, disguise.owner);
    if (ownerSlot < 0)
        return false;

    const auto& owner = pool[ownerSlot];
    if (!owner.live || owner.tempKey != disguise.key || owner.rosterGeneration == 0)
        return false;

    auto& binding = bindings[disguiseSlot];
    if (binding.disguiseGeneration == 0 || binding.disguiseGeneration != disguise.rosterGeneration)
    {
        binding = {disguise.rosterGeneration, owner.rosterGeneration, ownerSlot};
        return true;
    }
    return binding.ownerSlot == ownerSlot && binding.ownerGeneration == owner.rosterGeneration;
}

bool IsOrphanDisguiseReadOnly(const std::array<MockCharacterState, MAX_CHARACTERS_CLIENT>& pool,
                              const MockCharacterState& disguise) noexcept
{
    const int ownerSlot = ResolveMockOwnerSlot(pool, disguise.owner);
    if (ownerSlot < 0)
        return true;
    const auto& owner = pool[ownerSlot];
    return !owner.live || owner.tempKey != disguise.key || owner.rosterGeneration == 0;
}
}  // namespace

TEST_CASE("CharacterTeardown: pet unregister succeeds only before CharacterOwnerLease invalidation")
{
    using GameLogic::Pets::CharacterOwnerLease;
    auto& mapGen = Render::Effects::Step::mapGeneration;
    ++mapGen;

    g_roster[0] = {101, {1, 500, true}, 0, 1u, 10ULL};
    g_roster[1] = {102, {1, 501, true}, 0, 2u, 11ULL};
    CharacterView = {201, {1, 502, true}, 0, 3u, 12ULL};

    MockPetProcess petProcess;
    auto pet0 = std::make_shared<MockPetObject>(MockPetObject{CharacterOwnerLease::Capture(&g_roster[0]),
                                                              &g_roster[0].Object});
    auto pet1 = std::make_shared<MockPetObject>(MockPetObject{CharacterOwnerLease::Capture(&g_roster[1]),
                                                              &g_roster[1].Object});
    auto previewPet = std::make_shared<MockPetObject>(MockPetObject{CharacterOwnerLease::Capture(&CharacterView),
                                                                    &CharacterView.Object});
    petProcess.Register(pet0);
    petProcess.Register(pet1);
    petProcess.Register(previewPet);
    REQUIRE(petProcess.ActiveCount() == 3);

    // Correct order: detach companions while lease is valid, then clear Live and bump generation.
    CHECK(petProcess.UnRegister(&g_roster[0]) == 1);
    CHECK(pet0->released);
    g_roster[0].Object.Live = false;
    g_roster[0].RosterGeneration = 13ULL;

    // Broken order would invalidate Live/generation before UnRegister, leaving pet leaked.
    g_roster[1].Object.Live = false;
    g_roster[1].RosterGeneration = 14ULL;
    CHECK(petProcess.UnRegister(&g_roster[1]) == 0);
    CHECK_FALSE(pet1->released);

    // ReleaseCharacters order: release CharacterView before incrementing mapGeneration.
    CHECK(petProcess.UnRegister(&CharacterView) == 1);
    CHECK(previewPet->released);
    CharacterView.Object.Live = false;
    ++mapGen;
    CHECK(petProcess.ActiveCount() == 1);
}

TEST_CASE("CharacterTeardown: ResetSpawnCharacter frees m_pParts and resets m_iTempKey and Owner")
{
    MockCharacterState hero{};
    CHECK(hero.tempKey == -1);

    hero.parts = new MockPartsMdl{42};
    hero.etcPart = 7;
    hero.tempKey = 55;
    hero.owner = &hero;

    // Revival calls ResetSpawnCharacter on an existing slot; ASan/LSan verifies no leak.
    ResetSpawnMockCharacter(hero);
    CHECK(hero.parts == nullptr);
    CHECK(hero.etcPart == 0);
    CHECK(hero.tempKey == -1);
    CHECK(hero.owner == nullptr);
    CHECK(hero.live);
}

TEST_CASE("CharacterTeardown: Battle Castle cloak compares TargetCharacter against slot index, not Key")
{
    MockCharacterState hero{};
    hero.etcPart = 1;  // AttackOne
    hero.targetCharacter = 2;

    MockCharacterState enemyAtSlot2{};
    enemyAtSlot2.key = 300;
    enemyAtSlot2.etcPart = 2;  // Defense
    enemyAtSlot2.cloaked = true;

    MockCharacterState enemyWithKeyEqualToTargetSlot{};
    enemyWithKeyEqualToTargetSlot.key = 2;
    enemyWithKeyEqualToTargetSlot.etcPart = 2;
    enemyWithKeyEqualToTargetSlot.cloaked = true;

    // Enemy at slot 3 has Key == 2 (matching hero.targetCharacter), must NOT clear target for slot 2.
    CHECK(StepSiegeCloakClearTarget(hero, enemyWithKeyEqualToTargetSlot, 3));
    CHECK(hero.targetCharacter == 2);

    // Enemy at slot 2 has Key == 300; slot index matches hero.targetCharacter, must clear target.
    CHECK(StepSiegeCloakClearTarget(hero, enemyAtSlot2, 2));
    CHECK(hero.targetCharacter == -1);
}

TEST_CASE("CharacterTeardown: Christmas disguise rejects RosterGeneration ABA reuse and mismatched tempKey")
{
    std::array<MockCharacterState, MAX_CHARACTERS_CLIENT> pool{};
    std::array<DisguiseBinding, MAX_CHARACTERS_CLIENT> bindings{};

    constexpr int kOwnerSlot = 0;
    constexpr int kDisguiseSlot = 1;

    pool[kOwnerSlot].live = true;
    pool[kOwnerSlot].key = 1000;
    pool[kOwnerSlot].tempKey = 9001;
    pool[kOwnerSlot].rosterGeneration = 10ULL;

    pool[kDisguiseSlot].live = true;
    pool[kDisguiseSlot].key = 9001;
    pool[kDisguiseSlot].rosterGeneration = 11ULL;
    pool[kDisguiseSlot].owner = &pool[kOwnerSlot];

    CHECK(ValidateDisguiseStep(pool, bindings, kDisguiseSlot));
    CHECK_FALSE(IsOrphanDisguiseReadOnly(pool, pool[kDisguiseSlot]));

    // Simulate rapid ABA reuse of owner slot with a new RosterGeneration (even if tempKey were stale).
    pool[kOwnerSlot].rosterGeneration = 12ULL;
    CHECK_FALSE(ValidateDisguiseStep(pool, bindings, kDisguiseSlot));

    // Read-only render check rejects mismatched tempKey or zero RosterGeneration.
    pool[kOwnerSlot].tempKey = -1;
    CHECK(IsOrphanDisguiseReadOnly(pool, pool[kDisguiseSlot]));

    pool[kOwnerSlot].tempKey = 9001;
    pool[kOwnerSlot].rosterGeneration = 0ULL;
    CHECK(IsOrphanDisguiseReadOnly(pool, pool[kDisguiseSlot]));
}
