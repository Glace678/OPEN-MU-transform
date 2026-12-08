// Purpose: Verify entity leases, reference-rate timelines, and indexed set queries with synthetic data.
// Entry points: Doctest cases registered by gamelogic_fixed_step_entity_and_item_tests.
// Collaborators: Production game-logic lease, pet-clock, event and item helpers.
// Invariant: No server, game resources, or real-time sleeps are needed.
#include "doctest.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <limits>
#include <span>

#include "Engine/Object/GroundItemWorld.h"
#include "GameLogic/Events/EventReferenceTiming.h"
#include "GameLogic/Items/ActiveSetOptionIndex.h"
#include "GameLogic/Items/MixSourceCriteria.h"
#include "GameLogic/Items/MixRateProgram.h"
#include "GameLogic/Items/MixRecipeAmounts.h"
#include "GameLogic/Pets/GameLogicEntityRef.h"
#include "GameLogic/Pets/PetFixedStep.h"
#include "GameLogic/Pets/PetMotionRandom.h"
#include "GameLogic/Social/MonkDummyMotion.h"

namespace
{
namespace Entity = GameLogic::Entity;
namespace Events = GameLogic::Events;
namespace Items = GameLogic::Items;
namespace Pets = GameLogic::Pets;

struct SimSlot
{
    Entity::Identity id;
    int payload;
};

constexpr auto identify = [](const SimSlot& slot) { return slot.id; };

struct FlightResult
{
    float position{};
    int ticks{};
    float darkSpiritHeading{};
    int darkSpiritTurns{};
    double arrivalMs{};
    double closeMs{};
    int pulses{};
    friend bool operator==(const FlightResult&, const FlightResult&) = default;
};

FlightResult RunTimeline(int fps)
{
    FlightResult result;
    Pets::FixedClock clock;
    Pets::PetMotionRandom motion;
    motion.Reset(18431u);
    Events::EventDeadline gate;
    gate.Arm(200.0, 3000.0);
    double sendStampMs = 200.0;
    float pulsePhase = 0;
    for (int frame = 0; frame <= fps * 10; ++frame)
    {
        const double nowMs = 1000.0 * frame / fps;
        clock.Advance(nowMs, [&](double tickMs) {
            ++result.ticks;
            if (motion.OneIn(10))
            {
                result.darkSpiritHeading = motion.Range(0, 360);
                ++result.darkSpiritTurns;
            }
            const float remaining = 500.0f - result.position;
            result.position += Pets::CollectorSpeed(remaining, 1.0f, 0.3f);
            if (tickMs >= 200.0 && result.arrivalMs == 0.0
                && Pets::ConsumeInterval(tickMs, 1000.0, sendStampMs))
                result.arrivalMs = tickMs;
            if (result.closeMs == 0.0 && gate.Reached(tickMs))
                result.closeMs = tickMs;
            if (Events::StepAmbientPulse(pulsePhase, 2, result.ticks % 3 != 0))
                ++result.pulses;
        });
    }
    return result;
}

struct DashSample
{
    GameLogic::Social::MonkDummyMotion::Point position;
    float animation;
    float alpha;
    friend bool operator==(const DashSample&, const DashSample&) = default;
};

std::array<DashSample, 2> RunDummyTimeline(int fps, bool rescale)
{
    GameLogic::Social::MonkDummyMotion dummy;
    const GameLogic::Social::MonkDummyMotion::Point start{80.0f, 15.0f, 2.0f}, target{140.0f, 100.0f, 2.0f};
    dummy.Start(start, target, 0.0);
    std::array<DashSample, 2> samples{};
    for (int frame = 0; frame <= fps * 10; ++frame)
    {
        dummy.Advance(1000.0 * frame / fps, rescale);
        if (frame == fps)
            samples[0] = {dummy.Position(), dummy.Animation(rescale), dummy.Alpha()};
    }
    samples[1] = {dummy.Position(), dummy.Animation(rescale), dummy.Alpha()};
    return samples;
}

struct SetRow
{
    std::uint8_t option;
    int value;
    bool active;
};

Items::ActiveSetOptionIndex::Total ScanOption(std::span<const SetRow> rows, int option)
{
    Items::ActiveSetOptionIndex::Total result{};
    for (const auto& row : rows)
    {
        if (row.active && row.value != 0 && row.option == option)
        {
            result.value += row.value;
            ++result.count;
        }
    }
    return result;
}

template <class Lookup>
auto TimeQueries(std::span<const std::uint8_t> queries, Lookup lookup)
{
    int checksum = 0;
    const auto start = std::chrono::steady_clock::now();
    for (const auto option : queries)
    {
        const auto total = lookup(option);
        checksum += total.value + total.count;
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    return std::pair{checksum, std::chrono::duration<double, std::micro>(elapsed).count()};
}
}

TEST_CASE("Entity lease observes key, kind, incarnation, liveness and scene")
{
    std::array slots{SimSlot{{11, 1, 7, true}, 123}, SimSlot{{91, 2, 8, true}, 456}};
    constexpr auto scene = std::uint64_t{42};
    const auto owner = Entity::SlotLease::Capture(0, slots[0].id, scene);
    const auto target = Entity::SlotLease::Capture(1, slots[1].id, scene);
    const auto view = std::span<SimSlot>(slots);
    REQUIRE(owner.Resolve(view, scene, identify) == &slots[0]);
    REQUIRE(target.Resolve(view, scene, identify) == &slots[1]);

    slots[1].id.live = false;
    CHECK(target.Resolve(view, scene, identify) == nullptr);
    slots[1] = {{92, 2, 8, true}, 777};
    CHECK(target.Resolve(view, scene, identify) == nullptr);
    slots[1] = {{91, 2, 9, true}, 888};
    CHECK(target.Resolve(view, scene, identify) == nullptr);
    slots[1] = {{91, 3, 8, true}, 999};
    CHECK(target.Resolve(view, scene, identify) == nullptr);

    CHECK(owner.Resolve(view, scene + 1, identify) == nullptr);
    CHECK(owner.Resolve(std::span<SimSlot>{}, scene, identify) == nullptr);
    CHECK(Entity::SlotIndex(&slots[1], std::span<const SimSlot>(slots)) == 1);
    CHECK(Entity::SlotIndex(slots.data() + slots.size(), std::span<const SimSlot>(slots)) == -1);
}

TEST_CASE("Ten seconds of reference motion and timers agree across refresh rates")
{
    const auto reference = RunTimeline(25);
    CHECK(reference.ticks == 250);
    CHECK(reference.darkSpiritTurns > 0);
    CHECK(reference.darkSpiritHeading >= 0);
    CHECK(reference.darkSpiritHeading < 360);
    CHECK(reference.arrivalMs == 1200.0);
    CHECK(reference.closeMs == 3200.0);
    CHECK(reference.pulses == 42);
    CHECK(RunTimeline(60) == reference);
    CHECK(RunTimeline(144) == reference);
    CHECK(RunTimeline(240) == reference);

    CHECK(Pets::CollectorSpeed(0.0f, 0.0f, 2.3f) == 0.0f);
    CHECK(Pets::CollectorSpeed(0.5f, 0.0f, 2.3f) == 0.0f);
    CHECK(Pets::CollectorSpeed(1.0f, 0.0f, 2.3f) == 0.0f);
    CHECK(Pets::CollectorSpeed(std::numeric_limits<float>::quiet_NaN(), 0.0f, 2.3f) == 0.0f);
}

TEST_CASE("Production Monk dash and fade match at 25, 60, 144 and 240 FPS")
{
    for (const bool rescale : {false, true})
    {
        const auto reference = RunDummyTimeline(25, rescale);
        CHECK(RunDummyTimeline(60, rescale) == reference);
        CHECK(RunDummyTimeline(144, rescale) == reference);
        CHECK(RunDummyTimeline(240, rescale) == reference);
        CHECK(reference[0].position[0] > 80.0f);
        CHECK(reference[1].position[1] > 350.0f);
        CHECK(reference[0].animation > 0.0f);
        CHECK(reference[1].alpha >= 0.0f);
        CHECK(reference[1].alpha <= 0.6f);
    }
}

TEST_CASE("Pet pose samples the short turn, restores simulation data, and snaps at warp distance")
{
    float startPosition[3]{0, 0, 0};
    float startAngle[3]{0, 0, 350};
    float position[3]{100, 0, 0};
    float angle[3]{0, 0, 10};
    const Pets::RenderPose earlier(startPosition, startAngle);
    {
        const Pets::ScopedDrawPose draw(position, angle, earlier, 0.5f);
        CHECK(position[0] == 50.0f);
        CHECK(angle[2] == 360.0f);
    }
    CHECK(position[0] == 100.0f);
    CHECK(angle[2] == 10.0f);
    position[0] = 800.0f;
    const Pets::ScopedDrawPose snap(position, angle, earlier, 0.5f);
    CHECK(position[0] == 800.0f);
}

TEST_CASE("Mix source criteria preserve inclusive ranges and documented item flags")
{
    constexpr std::uint32_t knownFlags = 31;
    constexpr Items::MixSourceCriteria criteria{{601, 700}, {7, 13}, {1, 255}, {4, 16}, 2u | 8u | 256u};
    CHECK(Items::FitsMixSource(criteria, {601, 7, 1, 4, 10u}, knownFlags));
    CHECK(Items::FitsMixSource(criteria, {700, 13, 255, 16, 31u}, knownFlags));
    CHECK_FALSE(Items::FitsMixSource(criteria, {701, 13, 255, 16, 31u}, knownFlags));
    CHECK_FALSE(Items::FitsMixSource(criteria, {700, 6, 255, 16, 31u}, knownFlags));
    CHECK_FALSE(Items::FitsMixSource(criteria, {700, 13, 0, 16, 31u}, knownFlags));
    CHECK_FALSE(Items::FitsMixSource(criteria, {700, 13, 255, 17, 31u}, knownFlags));
    CHECK_FALSE(Items::FitsMixSource(criteria, {700, 13, 255, 16, 2u}, knownFlags));
}

TEST_CASE("Active set index preserves contributor count, total, and no stale values after rebuilding")
{
    std::array<SetRow, 96> rows{};
    Items::ActiveSetOptionIndex index;
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        auto& row = rows[i];
        row = {static_cast<std::uint8_t>(i * 17 % 61), static_cast<int>(i % 21) - 9, i % 7 != 0};
        index.Add(row.option, row.value, row.active);
    }

    for (int option = -1; option <= 256; ++option)
        CHECK(index.Find(option) == ScanOption(rows, option));

    std::array<std::uint8_t, 100000> queries{};
    std::uint32_t generator = 192719;
    for (auto& option : queries)
    {
        generator = generator * 1664525u + 1013904223u;
        option = static_cast<std::uint8_t>((generator >> 16) % 61);
    }
    const auto [scanSum, scanUs] = TimeQueries(queries, [&](int opt) { return ScanOption(rows, opt); });
    const auto [indexSum, indexUs] = TimeQueries(queries, [&](int opt) { return index.Find(opt); });
    CHECK(indexSum == scanSum);
    std::cout << "100000 synthetic set queries: linear_us=" << scanUs << " indexed_us=" << indexUs
              << " ratio=" << scanUs / indexUs << '\n';
    index.Clear();
    CHECK(index.Find(0).count == 0);
    CHECK(index.Find(7).value == 0);
}

TEST_CASE("Mix rates use production token precedence, truncation, and authored inputs")
{
    using namespace SEASON3A;
    const Items::MixRateInputs sample{80, 12345, 3876, 625, 1040, 90, 12, 3012, true};
    const std::array precedence{
        MIXRATE_TOKEN{MRCP_NUMBER, 3}, MIXRATE_TOKEN{MRCP_ADD, 0}, MIXRATE_TOKEN{MRCP_INT, 0},
        MIXRATE_TOKEN{MRCP_LP, 0}, MIXRATE_TOKEN{MRCP_WING, 0}, MIXRATE_TOKEN{MRCP_DIV, 0},
        MIXRATE_TOKEN{MRCP_NUMBER, 1000}, MIXRATE_TOKEN{MRCP_RP, 0}, MIXRATE_TOKEN{MRCP_MUL, 0},
        MIXRATE_TOKEN{MRCP_NUMBER, 5}, MIXRATE_TOKEN{MRCP_ADD, 0}, MIXRATE_TOKEN{MRCP_LUCKOPT, 0},
    };
    CHECK(Items::EvaluateMixRate(precedence, sample) == 43.0f);
    const std::array divideByZero{
        MIXRATE_TOKEN{MRCP_MAXRATE, 0}, MIXRATE_TOKEN{MRCP_DIV, 0}, MIXRATE_TOKEN{MRCP_NUMBER, 0},
        MIXRATE_TOKEN{MRCP_ADD, 0}, MIXRATE_TOKEN{MRCP_LEVEL1, 0},
    };
    CHECK(Items::EvaluateMixRate(divideByZero, sample) == 12.0f);
    const std::array nested{
        MIXRATE_TOKEN{MRCP_INT, 0}, MIXRATE_TOKEN{MRCP_LP, 0}, MIXRATE_TOKEN{MRCP_NUMBER, -5.75f},
        MIXRATE_TOKEN{MRCP_RP, 0}, MIXRATE_TOKEN{MRCP_MUL, 0}, MIXRATE_TOKEN{MRCP_NUMBER, 2},
    };
    CHECK(Items::EvaluateMixRate(nested, sample) == -10.0f);
    CHECK(Items::EvaluateMixRate(std::span<const MIXRATE_TOKEN>{}, sample) == 0.0f);
}

TEST_CASE("Synthetic weapon, wing, Fenrir and option recipes preserve caps, charms and Zen modes")
{
    struct GoldenRecipe
    {
        const char* category;
        std::uint32_t required;
        std::uint32_t available;
        int rawRate;
        int cap;
        int charm;
        bool acceptsCharm;
        char priceType;
        std::uint32_t price;
        int harmonyZen;
        bool valid;
        int rate;
        std::uint32_t zen;
    };
    // In-memory anchors for the legacy arithmetic, not data from a commercial client.
    constexpr std::array recipes{
        GoldenRecipe{"weapon", 1, 1, 59, 50, 4, true, 'A', 130000, 0, true, 54, 130000},
        GoldenRecipe{"first wings", 0, 0, 67, 60, 2, false, 'B', 1200, 0, true, 60, 72000},
        GoldenRecipe{"second wings", 1, 1, 91, 90, 14, true, 'B', 6200, 0, true, 100, 620000},
        GoldenRecipe{"third wings", 0, 0, 34, 50, 6, true, 'C', 4200000, 0, true, 40, 4200000},
        GoldenRecipe{"Fenrir", 0, 0, 14, 70, 0, false, 'A', 930000, 0, true, 14, 930000},
        GoldenRecipe{"380 option", 2, 2, 66, 70, 5, true, 'B', 3000, 0, true, 71, 213000},
        GoldenRecipe{"ancient set", 4, 5, 61, 70, 7, true, 'B', 720, 0, true, 68, 48960},
        GoldenRecipe{"Harmony", 8, 9, 92, 80, 0, false, 'D', 1, 840000, true, 80, 840000},
        GoldenRecipe{"socket", 16, 16, 28, 40, 1, false, 'C', 790000, 0, true, 28, 790000},
        GoldenRecipe{"missing socket and invalid fee", 16, 2, 25, 90, 2, false, '?', 10000, 0, false, 25, 0},
    };
    for (const auto& recipe : recipes)
    {
        CAPTURE(recipe.category);
        const Items::MixSourceCriteria criteria{{100, 200}, {5, 12}, {1, 100}, {1, 4}, recipe.required};
        CHECK(Items::FitsMixSource(criteria, {123, 7, 51, 2, recipe.available}, 31u) == recipe.valid);
        const int rate = Items::FinalizeRecipeRate(recipe.rawRate, recipe.cap, recipe.acceptsCharm, recipe.charm);
        CHECK(rate == recipe.rate);
        CHECK(Items::BaseRecipeZen(recipe.priceType, recipe.price, rate, recipe.harmonyZen) == recipe.zen);
    }
    CHECK(Items::BaseRecipeZen('D', 1, 80, -1) == 0);
}

TEST_CASE("Ground item instance keys advance monotonically and skip zero on wrap")
{
    const std::uint32_t first  = NextGroundItemInstanceKey();
    const std::uint32_t second = NextGroundItemInstanceKey();
    const std::uint32_t third  = NextGroundItemInstanceKey();
    CHECK(first != 0u);
    CHECK(second == first + 1u);
    CHECK(third == second + 1u);

    std::atomic<std::uint32_t> wrapping{0xFFFFFFFEu};
    CHECK(AdvanceGroundItemInstanceKey(wrapping) == 0xFFFFFFFFu);
    CHECK(AdvanceGroundItemInstanceKey(wrapping) == 1u);
    CHECK(AdvanceGroundItemInstanceKey(wrapping) == 2u);
}

TEST_CASE("Ground item active slot tracker deduplicates spawns and compacts retired slots")
{
    GroundItemActiveSlots<1000> active;
    std::array<bool, 1000>      live{};
    live[7]   = true;
    live[42]  = true;
    live[511] = true;

    active.Activate(-1);
    active.Activate(1000);
    active.Activate(7);
    active.Activate(42);
    active.Activate(7);
    active.Activate(511);

    const auto initial = active.Compact([&](int slot) { return live[static_cast<std::size_t>(slot)]; });
    REQUIRE(initial.size() == 3);
    CHECK(initial[0] == 7);
    CHECK(initial[1] == 42);
    CHECK(initial[2] == 511);

    live[42]           = false;
    const auto trimmed = active.Compact([&](int slot) { return live[static_cast<std::size_t>(slot)]; });
    REQUIRE(trimmed.size() == 2);
    CHECK(trimmed[0] == 7);
    CHECK(trimmed[1] == 511);

    live[42] = true;
    active.Activate(42);
    const auto respawned = active.Compact([&](int slot) { return live[static_cast<std::size_t>(slot)]; });
    REQUIRE(respawned.size() == 3);
    CHECK(respawned[2] == 42);

    active.Clear();
    CHECK(active.Compact([&](int slot) { return live[static_cast<std::size_t>(slot)]; }).empty());
}
