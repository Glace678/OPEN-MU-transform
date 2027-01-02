// Standalone unit, replay, and 5-trial A/B microbenchmark for OMU-12:
// O(1) modular water animation catch-up and backward-clock resync.
//
// Build & run (ASan + UBSan unit & replay):
//   g++ -std=c++20 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined
//       -IMuMain/src/source MuMain/tests/performance/water_animation_catchup_test.cpp
//       MuMain/src/source/Core/Time/FrameClock.cpp -o /tmp/water_anim_test && /tmp/water_anim_test
//
// Build & run (5-trial A/B microbenchmark, no sanitizers):
//   g++ -std=c++20 -O2 -Wall -Wextra -Werror
//       -IMuMain/src/source MuMain/tests/performance/water_animation_catchup_test.cpp
//       MuMain/src/source/Core/Time/FrameClock.cpp -o /tmp/water_anim_bench && /tmp/water_anim_bench --bench

#include "Scenes/SceneManager.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <vector>

namespace
{
constexpr double ReferenceFps          = 25.0;
constexpr int    NumberOfWaterTextures = 32;

std::atomic<std::uint64_t> g_allocCount{0};
}  // namespace

void* operator new(std::size_t size)
{
    g_allocCount.fetch_add(1, std::memory_order_relaxed);
    void* ptr = std::malloc(size == 0 ? 1 : size);
    if (!ptr)
    {
        throw std::bad_alloc();
    }
    return ptr;
}

void operator delete(void* ptr) noexcept
{
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept
{
    std::free(ptr);
}

namespace
{
void Check(bool condition, const char* expr, int line)
{
    if (!condition)
    {
        std::fprintf(stderr, "FAIL at line %d: %s\n", line, expr);
        std::exit(1);
    }
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

// Legacy O(dt) loop mirrored from pre-fix SceneManager.cpp:L340-L352.
std::uint64_t UpdateWaterAnimationLegacy(FrameTimingState& timing, int& waterTextureNumber)
{
    const double  timePerFrameMs     = 1000.0 / ReferenceFps;
    double        timeSinceLastMs    = timing.GetCurrentTime() - timing.lastWaterChange;
    std::uint64_t iterationsExecuted = 0;
    while (timeSinceLastMs > timePerFrameMs)
    {
        waterTextureNumber++;
        waterTextureNumber %= NumberOfWaterTextures;
        timeSinceLastMs -= timePerFrameMs;
        timing.lastWaterChange += timePerFrameMs;
        ++iterationsExecuted;
    }
    return iterationsExecuted;
}

// Exercises the production FrameTimingState::AdvanceWaterAnimation() directly.
void UpdateWaterAnimationModular(FrameTimingState& timing, int& waterTextureNumber)
{
    timing.AdvanceWaterAnimation(waterTextureNumber, ReferenceFps);
}

void TestDefaultInitializationAndFirstCallResync()
{
    FrameTimingState timing;
    int              waterTexture = 0;
    CHECK(timing.lastWaterChange == 0.0);
    CHECK(!timing.waterChangeInitialized);

    timing.UpdateCurrentTime(5000.0);
    UpdateWaterAnimationModular(timing, waterTexture);
    CHECK(timing.waterChangeInitialized);
    CHECK(timing.lastWaterChange == 5000.0);
    CHECK(waterTexture == 0);

    // Next frame at +40.0 ms exact: strict `>` means 0 steps.
    timing.UpdateCurrentTime(5040.0);
    UpdateWaterAnimationModular(timing, waterTexture);
    CHECK(waterTexture == 0);
    CHECK(timing.lastWaterChange == 5000.0);

    // Next frame at +40.001 ms: 1 step.
    timing.UpdateCurrentTime(5040.001);
    UpdateWaterAnimationModular(timing, waterTexture);
    CHECK(waterTexture == 1);
    CHECK(timing.lastWaterChange == 5040.0);
}

void TestNormalCadenceParity()
{
    FrameTimingState legacyTiming;
    FrameTimingState modularTiming;
    int              legacyTexture  = 0;
    int              modularTexture = 0;

    legacyTiming.UpdateCurrentTime(0.0);
    modularTiming.UpdateCurrentTime(0.0);
    UpdateWaterAnimationModular(modularTiming, modularTexture);

    constexpr double frameIntervalMs = 1000.0 / 60.0;
    for (int frame = 1; frame <= 6000; ++frame)
    {
        const double nowMs = frame * frameIntervalMs;
        legacyTiming.UpdateCurrentTime(nowMs);
        modularTiming.UpdateCurrentTime(nowMs);

        UpdateWaterAnimationLegacy(legacyTiming, legacyTexture);
        UpdateWaterAnimationModular(modularTiming, modularTexture);

        CHECK(modularTexture == legacyTexture);
        CHECK(std::fabs(modularTiming.lastWaterChange - legacyTiming.lastWaterChange) < 1e-9);
    }
}

void TestPauseParity(double pauseMs, std::uint64_t expectedLegacyIterations)
{
    FrameTimingState legacyTiming;
    FrameTimingState modularTiming;
    int              legacyTexture  = 7;
    int              modularTexture = 7;

    constexpr double startMs = 1000.0;
    legacyTiming.lastWaterChange = startMs;
    modularTiming.UpdateCurrentTime(startMs);
    UpdateWaterAnimationModular(modularTiming, modularTexture);

    const double resumeMs = startMs + pauseMs;
    legacyTiming.UpdateCurrentTime(resumeMs);
    modularTiming.UpdateCurrentTime(resumeMs);

    const std::uint64_t legacyIters = UpdateWaterAnimationLegacy(legacyTiming, legacyTexture);
    CHECK(legacyIters == expectedLegacyIterations);

    const std::uint64_t allocBefore = g_allocCount.load(std::memory_order_relaxed);
    UpdateWaterAnimationModular(modularTiming, modularTexture);
    const std::uint64_t allocAfter = g_allocCount.load(std::memory_order_relaxed);

    CHECK(allocAfter == allocBefore);
    CHECK(modularTexture == legacyTexture);
    CHECK(modularTiming.lastWaterChange == legacyTiming.lastWaterChange);

    // Verify subsequent normal frame after resume also stays in lockstep.
    const double nextFrameMs = resumeMs + 16.6667;
    legacyTiming.UpdateCurrentTime(nextFrameMs);
    modularTiming.UpdateCurrentTime(nextFrameMs);
    UpdateWaterAnimationLegacy(legacyTiming, legacyTexture);
    UpdateWaterAnimationModular(modularTiming, modularTexture);
    CHECK(modularTexture == legacyTexture);
    CHECK(std::fabs(modularTiming.lastWaterChange - legacyTiming.lastWaterChange) < 1e-9);
}

void TestBackwardClockResync()
{
    FrameTimingState legacyTiming;
    FrameTimingState modularTiming;
    int              legacyTexture  = 0;
    int              modularTexture = 0;

    legacyTiming.lastWaterChange = 50000.0;
    modularTiming.UpdateCurrentTime(50000.0);
    UpdateWaterAnimationModular(modularTiming, modularTexture);

    // Clock resets backward to 100.0 ms.
    legacyTiming.UpdateCurrentTime(100.0);
    modularTiming.UpdateCurrentTime(100.0);
    UpdateWaterAnimationLegacy(legacyTiming, legacyTexture);
    UpdateWaterAnimationModular(modularTiming, modularTexture);
    CHECK(modularTiming.lastWaterChange == 100.0);
    CHECK(modularTexture == 0);

    // Advance 50 ms forward: legacy stays frozen, modular resumes immediately.
    legacyTiming.UpdateCurrentTime(150.0);
    modularTiming.UpdateCurrentTime(150.0);
    UpdateWaterAnimationLegacy(legacyTiming, legacyTexture);
    UpdateWaterAnimationModular(modularTiming, modularTexture);
    CHECK(legacyTexture == 0);
    CHECK(modularTexture == 1);
    CHECK(modularTiming.lastWaterChange == 140.0);
}

void TestNonFiniteAndBoundaryGuards()
{
    FrameTimingState timing;
    int              waterTexture = 5;

    timing.UpdateCurrentTime(1000.0);
    UpdateWaterAnimationModular(timing, waterTexture);

    const double nonFiniteValues[] = {
        std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity(),
    };
    for (double badTime : nonFiniteValues)
    {
        timing.UpdateCurrentTime(badTime);
        UpdateWaterAnimationModular(timing, waterTexture);
        CHECK(timing.waterChangeInitialized);
        CHECK(timing.lastWaterChange == 1000.0);
        CHECK(waterTexture == 5);
    }

    // Negative WaterTextureNumber is normalized before modulo.
    waterTexture = -35;
    timing.UpdateCurrentTime(1050.0);
    UpdateWaterAnimationModular(timing, waterTexture);
    CHECK(waterTexture >= 0 && waterTexture < NumberOfWaterTextures);
    CHECK(waterTexture == ((-35 % 32 + 32) % 32 + 1) % 32);

    // Extreme multi-year jumps must not overflow uint64_t or trigger UBSan.
    const double extremeJumpsMs[] = {1.0e18, 1.0e30, std::numeric_limits<double>::max()};
    for (double jumpMs : extremeJumpsMs)
    {
        FrameTimingState extremeTiming;
        int              extremeTexture = 3;
        extremeTiming.UpdateCurrentTime(0.0);
        UpdateWaterAnimationModular(extremeTiming, extremeTexture);

        extremeTiming.UpdateCurrentTime(jumpMs);
        UpdateWaterAnimationModular(extremeTiming, extremeTexture);
        CHECK(extremeTexture >= 0 && extremeTexture < NumberOfWaterTextures);
        CHECK(std::isfinite(extremeTiming.lastWaterChange));
    }

    // Non-finite elapsed (large negative to large positive) resyncs safely.
    FrameTimingState overflowDiffTiming;
    int              overflowDiffTexture = 2;
    overflowDiffTiming.UpdateCurrentTime(-1.0e308);
    UpdateWaterAnimationModular(overflowDiffTiming, overflowDiffTexture);
    overflowDiffTiming.UpdateCurrentTime(1.0e308);
    UpdateWaterAnimationModular(overflowDiffTiming, overflowDiffTexture);
    CHECK(overflowDiffTiming.lastWaterChange == 1.0e308);
    CHECK(overflowDiffTexture == 2);
}

double Percentile(const std::vector<double>& sorted, double p)
{
    const std::size_t idx = static_cast<std::size_t>(std::ceil(p * static_cast<double>(sorted.size())));
    return sorted[std::min(sorted.size() - 1, idx > 0 ? idx - 1 : 0)];
}

void RunAbBenchmark()
{
    using Clock                 = std::chrono::steady_clock;
    constexpr int    Trials     = 5;
    constexpr int    Samples    = 200;
    constexpr double OneHourMs  = 3600.0 * 1000.0;
    constexpr double StartMs    = 1000.0;
    volatile int     sink       = 0;

    std::printf("benchmark=water_anim_1h_resume trials=%d samples_per_trial=%d\n", Trials, Samples);
    std::printf("trial,variant,p50_us,p95_us,p99_us,allocs_per_frame\n");

    std::vector<double> legacyP99s;
    std::vector<double> modularP99s;
    legacyP99s.reserve(Trials);
    modularP99s.reserve(Trials);

    for (int trial = 1; trial <= Trials; ++trial)
    {
        std::vector<double> legacyUs;
        std::vector<double> modularUs;
        legacyUs.reserve(Samples);
        modularUs.reserve(Samples);

        std::uint64_t legacyAllocs  = 0;
        std::uint64_t modularAllocs = 0;

        for (int s = 0; s < Samples; ++s)
        {
            FrameTimingState legacyTiming;
            int              legacyTexture = s % NumberOfWaterTextures;
            legacyTiming.lastWaterChange   = StartMs;
            legacyTiming.UpdateCurrentTime(StartMs + OneHourMs);

            const std::uint64_t alloc0 = g_allocCount.load(std::memory_order_relaxed);
            const auto          t0     = Clock::now();
            UpdateWaterAnimationLegacy(legacyTiming, legacyTexture);
            const auto          t1     = Clock::now();
            legacyAllocs += g_allocCount.load(std::memory_order_relaxed) - alloc0;
            sink = legacyTexture;
            legacyUs.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());

            FrameTimingState modularTiming;
            int              modularTexture = s % NumberOfWaterTextures;
            modularTiming.UpdateCurrentTime(StartMs);
            UpdateWaterAnimationModular(modularTiming, modularTexture);
            modularTiming.UpdateCurrentTime(StartMs + OneHourMs);

            const std::uint64_t alloc1 = g_allocCount.load(std::memory_order_relaxed);
            const auto          m0     = Clock::now();
            UpdateWaterAnimationModular(modularTiming, modularTexture);
            const auto          m1     = Clock::now();
            modularAllocs += g_allocCount.load(std::memory_order_relaxed) - alloc1;
            sink = modularTexture;
            modularUs.push_back(std::chrono::duration<double, std::micro>(m1 - m0).count());
        }

        std::sort(legacyUs.begin(), legacyUs.end());
        std::sort(modularUs.begin(), modularUs.end());

        const double legP50 = Percentile(legacyUs, 0.50);
        const double legP95 = Percentile(legacyUs, 0.95);
        const double legP99 = Percentile(legacyUs, 0.99);
        const double modP50 = Percentile(modularUs, 0.50);
        const double modP95 = Percentile(modularUs, 0.95);
        const double modP99 = Percentile(modularUs, 0.99);

        legacyP99s.push_back(legP99);
        modularP99s.push_back(modP99);

        std::printf("%d,legacy,%.4f,%.4f,%.4f,%.2f\n",
                    trial, legP50, legP95, legP99,
                    static_cast<double>(legacyAllocs) / Samples);
        std::printf("%d,o1_modular,%.4f,%.4f,%.4f,%.2f\n",
                    trial, modP50, modP95, modP99,
                    static_cast<double>(modularAllocs) / Samples);
    }

    std::sort(legacyP99s.begin(), legacyP99s.end());
    std::sort(modularP99s.begin(), modularP99s.end());
    std::printf("median_p99_us: legacy=%.4f o1_modular=%.4f speedup=%.1fx (sink=%d)\n",
                legacyP99s[Trials / 2], modularP99s[Trials / 2],
                legacyP99s[Trials / 2] / std::max(modularP99s[Trials / 2], 1e-6),
                static_cast<int>(sink));
}
}  // namespace

int main(int argc, char** argv)
{
    TestDefaultInitializationAndFirstCallResync();
    TestNormalCadenceParity();
    TestPauseParity(3600.0 * 1000.0, 89999);
    TestPauseParity(24.0 * 3600.0 * 1000.0, 2159999);
    TestPauseParity(3600.0 * 1000.0 + 17.5, 90000);
    TestBackwardClockResync();
    TestNonFiniteAndBoundaryGuards();
    std::printf("PASS: all water animation O(1) modular catch-up and resync tests passed.\n");

    if (argc > 1 && std::strcmp(argv[1], "--bench") == 0)
    {
        RunAbBenchmark();
    }
    return 0;
}
