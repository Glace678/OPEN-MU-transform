// Verifies deterministic FramePacer wait-slice planning across invalid inputs,
// sub-reserve waits, exact 10 ms boundaries, spin-reserve encroachment, and long slices.
#include <doctest.h>

#include "Core/Time/FramePacer.h"

#include <limits>

using Core::Time::FramePacer;

TEST_CASE("FramePacer returns a zero wait plan for non-positive or non-finite remaining time")
{
    const double invalidInputsMs[] = {
        0.0,
        -0.5,
        -100.0,
        std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity(),
    };

    constexpr bool timerModes[] = {false, true};
    for (const bool usesHighResolutionTimer : timerModes)
    {
        for (const double remainingMs : invalidInputsMs)
        {
            const auto plan = FramePacer::ComputeWaitSlicePlan(remainingMs, usesHighResolutionTimer);
            CHECK(plan.sliceMs == 0.0);
            CHECK(plan.coarseWaitMs == 0.0);
            CHECK_FALSE(plan.reachesFrameDeadline);
        }
    }
}

TEST_CASE("FramePacer skips coarse sleep when remaining time is within the spin reserve")
{
    const auto fallbackPlan = FramePacer::ComputeWaitSlicePlan(1.5, false);
    CHECK(fallbackPlan.sliceMs == doctest::Approx(1.5));
    CHECK(fallbackPlan.coarseWaitMs == doctest::Approx(0.0));
    CHECK(fallbackPlan.reachesFrameDeadline);

    const auto highResAboveReserve = FramePacer::ComputeWaitSlicePlan(1.5, true);
    CHECK(highResAboveReserve.sliceMs == doctest::Approx(1.5));
    CHECK(highResAboveReserve.coarseWaitMs == doctest::Approx(1.0));
    CHECK(highResAboveReserve.reachesFrameDeadline);

    const auto highResSubReserve = FramePacer::ComputeWaitSlicePlan(0.4, true);
    CHECK(highResSubReserve.sliceMs == doctest::Approx(0.4));
    CHECK(highResSubReserve.coarseWaitMs == doctest::Approx(0.0));
    CHECK(highResSubReserve.reachesFrameDeadline);
}

TEST_CASE("FramePacer preserves full spin reserve at the exact 10 ms slice boundary")
{
    const auto fallbackPlan = FramePacer::ComputeWaitSlicePlan(10.0, false);
    CHECK(fallbackPlan.sliceMs == doctest::Approx(10.0));
    CHECK(fallbackPlan.coarseWaitMs == doctest::Approx(8.0));
    CHECK(fallbackPlan.reachesFrameDeadline);

    const auto highResPlan = FramePacer::ComputeWaitSlicePlan(10.0, true);
    CHECK(highResPlan.sliceMs == doctest::Approx(10.0));
    CHECK(highResPlan.coarseWaitMs == doctest::Approx(9.5));
    CHECK(highResPlan.reachesFrameDeadline);
}

TEST_CASE("FramePacer caps coarse wait when a 10 ms slice would encroach on the spin reserve")
{
    const auto fallbackPlan = FramePacer::ComputeWaitSlicePlan(10.07, false);
    CHECK(fallbackPlan.sliceMs == doctest::Approx(10.0));
    CHECK(fallbackPlan.coarseWaitMs == doctest::Approx(8.07));
    CHECK_FALSE(fallbackPlan.reachesFrameDeadline);

    const auto highResPlan = FramePacer::ComputeWaitSlicePlan(10.2, true);
    CHECK(highResPlan.sliceMs == doctest::Approx(10.0));
    CHECK(highResPlan.coarseWaitMs == doctest::Approx(9.7));
    CHECK_FALSE(highResPlan.reachesFrameDeadline);
}

TEST_CASE("FramePacer caps long waits at 10 ms without spinning on intermediate slices")
{
    const auto fallbackPlan = FramePacer::ComputeWaitSlicePlan(16.0, false);
    CHECK(fallbackPlan.sliceMs == doctest::Approx(10.0));
    CHECK(fallbackPlan.coarseWaitMs == doctest::Approx(10.0));
    CHECK_FALSE(fallbackPlan.reachesFrameDeadline);

    const auto highResPlan = FramePacer::ComputeWaitSlicePlan(16.0, true);
    CHECK(highResPlan.sliceMs == doctest::Approx(10.0));
    CHECK(highResPlan.coarseWaitMs == doctest::Approx(10.0));
    CHECK_FALSE(highResPlan.reachesFrameDeadline);
}
