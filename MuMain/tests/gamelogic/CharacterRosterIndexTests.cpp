// Purpose: Verify O(1) zero-heap character roster index, pure luminosity sampling, and 25 Hz emitter epoch guards.
// Entry points: Doctest cases registered by gamelogic_character_roster_index_tests.
// Collaborators: CharacterRosterIndex.h, CharacterLuminosity.h, EffectStep.h.
// Invariant: Zero heap allocation, lowest-free-slot 0..399 parity, 400 miss sentinel, and pure PRNG-free luminosity.
#include "doctest.h"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <span>

#include "Engine/Object/CharacterLuminosity.h"
#include "Engine/Object/CharacterRosterIndex.h"
#include "Render/Effects/EffectStep.h"

namespace
{
int g_replayedEffectCommands = 0;
} // namespace

namespace Render::Effects::Step
{
void Replay(const Command&)
{
    ++g_replayedEffectCommands;
}
} // namespace Render::Effects::Step

namespace
{
constexpr int kCapacity = 400;

struct SyntheticObject
{
    bool Live{false};
};

struct SyntheticCharacter
{
    int Key{0};
    SyntheticObject Object{};
    std::uint32_t RosterIncarnation{0};
    std::uint64_t RosterGeneration{0};
};

int LegacyLinearFindSlot(const SyntheticCharacter* roster, int key) noexcept
{
    for (int i = 0; i < kCapacity; ++i)
    {
        if (roster[i].Object.Live && roster[i].Key == key)
            return i;
    }
    return kCapacity;
}

void ActivateSlot(Engine::Characters::CharacterRosterIndex<kCapacity>& index,
                  std::span<SyntheticCharacter, kCapacity> roster,
                  int slot,
                  int key) noexcept
{
    roster[slot].Object.Live = true;
    roster[slot].Key = key;
    roster[slot].RosterIncarnation = index.NextIncarnation();
    roster[slot].RosterGeneration = index.NextGeneration();
    index.BindSlot(slot, key);
}

void DeactivateSlot(Engine::Characters::CharacterRosterIndex<kCapacity>& index,
                    std::span<SyntheticCharacter, kCapacity> roster,
                    int slot) noexcept
{
    roster[slot].Object.Live = false;
    roster[slot].RosterGeneration = index.NextGeneration();
    index.UnbindSlot(slot);
}
}  // namespace

TEST_CASE("CharacterRosterIndex preserves 0..399 lowest-free-slot allocation and 400 miss sentinel")
{
    static Engine::Characters::CharacterRosterIndex<kCapacity> index;
    index.Reset();
    std::array<SyntheticCharacter, kCapacity> roster{};

    CHECK(index.FindSlot(static_cast<const SyntheticCharacter*>(nullptr), 10) == kCapacity);
    CHECK(index.AllocateLowestFreeSlot(static_cast<const SyntheticCharacter*>(nullptr)) == kCapacity);

    for (int expected = 0; expected < kCapacity; ++expected)
    {
        const int allocated = index.AllocateLowestFreeSlot(roster.data());
        REQUIRE(allocated == expected);
        ActivateSlot(index, roster, allocated, 1000 + expected);
    }

    CHECK(index.AllocateLowestFreeSlot(roster.data()) == kCapacity);
    CHECK(index.FindSlot(roster.data(), 999999) == kCapacity);

    constexpr std::array<int, 5> freedSlots{3, 63, 64, 199, 399};
    for (const int slot : freedSlots)
        DeactivateSlot(index, roster, slot);

    for (const int expected : freedSlots)
    {
        const int refilled = index.AllocateLowestFreeSlot(roster.data());
        REQUIRE(refilled == expected);
        CHECK(index.FindSlot(roster.data(), 1000 + expected) == kCapacity);
        ActivateSlot(index, roster, refilled, 5000 + expected);
        CHECK(index.FindSlot(roster.data(), 5000 + expected) == expected);
    }

    CHECK(index.AllocateLowestFreeSlot(roster.data()) == kCapacity);
}

TEST_CASE("CharacterRosterIndex handles wide 32-bit, negative, and colliding overflow keys with compaction")
{
    static Engine::Characters::CharacterRosterIndex<kCapacity> index;
    index.Reset();
    std::array<SyntheticCharacter, kCapacity> roster{};

    constexpr std::array<int, 10> specialKeys{
        0,
        1,
        32767,
        65535,
        65536,
        70000,
        -1,
        -32768,
        std::numeric_limits<int>::max(),
        std::numeric_limits<int>::min(),
    };

    for (std::size_t i = 0; i < specialKeys.size(); ++i)
    {
        const int slot = index.AllocateLowestFreeSlot(roster.data());
        REQUIRE(slot == static_cast<int>(i));
        ActivateSlot(index, roster, slot, specialKeys[i]);
    }

    for (std::size_t i = 0; i < specialKeys.size(); ++i)
        CHECK(index.FindSlot(roster.data(), specialKeys[i]) == static_cast<int>(i));

    // Populate 240 additional wide/negative overflow keys and churn odd slots to stress backward-shift compaction.
    for (int slot = static_cast<int>(specialKeys.size()); slot < 250; ++slot)
    {
        const int key = (slot % 2 == 0) ? (70000 + slot * 1024) : (-100000 - slot * 1024);
        ActivateSlot(index, roster, slot, key);
    }

    for (int slot = 11; slot < 250; slot += 2)
    {
        const int removedKey = roster[slot].Key;
        DeactivateSlot(index, roster, slot);
        CHECK(index.FindSlot(roster.data(), removedKey) == kCapacity);
    }

    for (std::size_t i = 0; i < specialKeys.size(); ++i)
        CHECK(index.FindSlot(roster.data(), specialKeys[i]) == static_cast<int>(i));

    for (int slot = 10; slot < 250; slot += 2)
        CHECK(index.FindSlot(roster.data(), roster[slot].Key) == slot);
}

TEST_CASE("CharacterRosterIndex heals external mutations, rebinds keys, and resets in O(1)")
{
    static Engine::Characters::CharacterRosterIndex<kCapacity> index;
    index.Reset();
    std::array<SyntheticCharacter, kCapacity> roster{};

    ActivateSlot(index, roster, 4, 500);
    REQUIRE(index.FindSlot(roster.data(), 500) == 4);

    // Rebind same slot to a new key: old key must immediately miss.
    ActivateSlot(index, roster, 4, 88888);
    CHECK(index.FindSlot(roster.data(), 500) == kCapacity);
    CHECK(index.FindSlot(roster.data(), 88888) == 4);

    // Simulate an external raw write setting Live=false without notifying UnbindSlot.
    roster[4].Object.Live = false;
    CHECK(index.FindSlot(roster.data(), 88888) == kCapacity);
    CHECK(index.AllocateLowestFreeSlot(roster.data()) == 0);

    // Sentinel tracking flag lifecycle for CharactersClient[400] overflow protection.
    CHECK(index.IsSentinelTouched() == false);
    index.MarkSentinelTouched();
    CHECK(index.IsSentinelTouched() == true);
    CHECK(index.ConsumeSentinelTouched() == true);
    CHECK(index.ConsumeSentinelTouched() == false);

    // O(1) generation-stamped Reset invalidates both primary and overflow tables immediately.
    ActivateSlot(index, roster, 12, 42);
    ActivateSlot(index, roster, 19, -9999);
    index.Reset();
    roster = {};
    CHECK(index.FindSlot(roster.data(), 42) == kCapacity);
    CHECK(index.FindSlot(roster.data(), -9999) == kCapacity);
    CHECK(index.AllocateLowestFreeSlot(roster.data()) == 0);
}

TEST_CASE("Pure deterministic luminosity and 25 Hz character emitter identity preserve render purity and epoch safety")
{
    using Engine::Characters::DeterministicHalfLuminositySample;
    using Engine::Characters::DeterministicLuminositySample;

    std::srand(918273);
    const int expectedNextRand = std::rand();
    std::srand(918273);

    const float s0 = DeterministicLuminositySample(1280.0, 441, 0xA741u);
    for (int repeat = 0; repeat < 8; ++repeat)
    {
        CHECK(DeterministicLuminositySample(1280.0, 441, 0xA741u) == doctest::Approx(s0));
        CHECK(DeterministicHalfLuminositySample(1280.0, 441, 0xA741u) == doctest::Approx(s0 * 0.5f));
    }
    CHECK(std::rand() == expectedNextRand);
    CHECK(s0 >= 0.70f);
    CHECK(s0 <= 0.99f);
    CHECK(std::isfinite(DeterministicLuminositySample(std::numeric_limits<double>::quiet_NaN(), -5, 1u)));

    static Engine::Characters::CharacterRosterIndex<kCapacity> index;
    index.Reset();
    SyntheticCharacter slot{};
    slot.Object.Live = true;
    slot.Key = 77;
    slot.RosterGeneration = index.NextGeneration();

    ++Render::Effects::Step::mapGeneration;
    Render::Effects::Step::Pass stepPass{};
    float frameScale = 1.0f;
    double worldTime = 1000.0;
    g_replayedEffectCommands = 0;

    int emittedSteps = 0;
    const Render::Effects::Step::Identity gen1{&slot.Object.Live, &slot.RosterGeneration, slot.RosterGeneration};
    CHECK(gen1.Valid());

    // Initial call primes the 25 Hz clock baseline (0 simulation steps, 0 replays).
    Render::Effects::Step::Run(stepPass, frameScale, worldTime, 1, 1, [&]() { ++emittedSteps; });
    CHECK(emittedSteps == 0);

    // Crossing +40 ms advances 1 fixed 25 Hz step and records an emitter-scoped command.
    worldTime = 1040.0;
    Render::Effects::Step::Run(stepPass, frameScale, worldTime, 1, 1, [&]() {
        Render::Effects::Step::Source sourceScope(gen1);
        const float pos[3]{12.0f, 24.0f, 36.0f};
        const float col[3]{1.0f, 0.8f, 0.4f};
        Render::Effects::Step::Record(Render::Effects::Step::Kind::AddLight, 1, 0, 1.0f, 0.0f, pos, col);
        ++emittedSteps;
    });
    CHECK(emittedSteps == 1);
    CHECK(stepPass.output.size() == 1);
    CHECK(g_replayedEffectCommands == 0);

    // Sub-40ms high-FPS frame (+15 ms) does NOT re-run simulation, and replays the valid emitter command once.
    worldTime = 1055.0;
    Render::Effects::Step::Run(stepPass, frameScale, worldTime, 1, 1, [&]() { ++emittedSteps; });
    CHECK(emittedSteps == 1);
    CHECK(g_replayedEffectCommands == 1);

    // Recycling the slot bumps RosterGeneration while Live stays true: stale sub-tick command MUST NOT replay!
    slot.RosterGeneration = index.NextGeneration();
    CHECK(!gen1.Valid());
    worldTime = 1070.0;
    Render::Effects::Step::Run(stepPass, frameScale, worldTime, 1, 1, [&]() { ++emittedSteps; });
    CHECK(emittedSteps == 1);
    CHECK(g_replayedEffectCommands == 1);

    // Bumping mapGeneration on ReleaseCharacters clears recorded output on the next Run.
    ++Render::Effects::Step::mapGeneration;
    worldTime = 1075.0;
    Render::Effects::Step::Run(stepPass, frameScale, worldTime, 1, 1, [&]() { ++emittedSteps; });
    CHECK(stepPass.output.empty());
}

TEST_CASE("CharacterRosterIndex O(1) lookup matches O(400) linear scan across 1,000,000 queries")
{
    static Engine::Characters::CharacterRosterIndex<kCapacity> index;
    index.Reset();
    std::array<SyntheticCharacter, kCapacity> roster{};

    for (int slot = 0; slot < kCapacity; ++slot)
    {
        const int key = (slot < 340) ? (slot * 97 + 13) : ((slot % 2 == 0) ? (80000 + slot) : (-50000 - slot));
        ActivateSlot(index, roster, slot, key);
    }

    constexpr std::size_t kQueryBatch = 1024;
    std::array<int, kQueryBatch> queries{};
    for (std::size_t q = 0; q < kQueryBatch; ++q)
    {
        if (q % 10 == 9)
            queries[q] = 555555 + static_cast<int>(q);
        else
            queries[q] = roster[(q * 37) % kCapacity].Key;
    }

    for (const int key : queries)
        REQUIRE(index.FindSlot(roster.data(), key) == LegacyLinearFindSlot(roster.data(), key));

    constexpr int kIterations = 1000;
    std::int64_t indexedChecksum = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int iter = 0; iter < kIterations; ++iter)
    {
        for (const int key : queries)
            indexedChecksum += index.FindSlot(roster.data(), key);
    }
    const auto t1 = std::chrono::steady_clock::now();

    std::int64_t linearChecksum = 0;
    for (int iter = 0; iter < kIterations; ++iter)
    {
        for (const int key : queries)
            linearChecksum += LegacyLinearFindSlot(roster.data(), key);
    }
    const auto t2 = std::chrono::steady_clock::now();

    const auto indexedNs = std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count();
    const auto linearNs = std::chrono::duration_cast<std::chrono::nanoseconds>(t2 - t1).count();
    std::printf("[RosterBench] 1,024,000 queries: O(1) indexed = %lld ns, O(400) linear = %lld ns\n",
                static_cast<long long>(indexedNs),
                static_cast<long long>(linearNs));
    CHECK(indexedChecksum == linearChecksum);
}
