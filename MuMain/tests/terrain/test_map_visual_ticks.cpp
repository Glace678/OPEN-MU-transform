// Purpose: exercise the production reference clock across presentation schedules.
// Entry points: MapVisualTicks doctest cases.
// Collaborators: the per-object map update gate.
// Invariant: extra frames do not change the observed list of simulation ticks.
#include "doctest.h"

#include <array>
#include <cmath>
#include "World/GameMaps/MapVisualTicks.h"

namespace
{
using World::Maps::MapVisualTicks;

struct Trace
{
    int ticks = 0;
    int emissions = 0;
    float amplitude = 1.0f;
};

Trace RunTimeline(int refreshRate)
{
    MapVisualTicks clock;
    constexpr int seconds = 5;
    Trace snapshot;
    for (int frame = 0; frame <= refreshRate * seconds; ++frame)
    {
        const double now = static_cast<double>(frame) * 1000.0 / refreshRate;
        const int count = clock.Consume(now);
        CHECK(clock.Consume(now) == 0);
        for (int i = 0; i < count; ++i)
        {
            ++snapshot.ticks;
            snapshot.emissions += snapshot.ticks % 7 == 0;
            snapshot.amplitude *= 0.99f;
        }
    }
    return snapshot;
}
}

TEST_CASE("map visual ticks give equal five-second simulation traces across refresh rates")
{
    const Trace reference = RunTimeline(25);
    CHECK(reference.ticks == 126);
    for (const auto rate : {60, 144, 240})
    {
        const Trace trace = RunTimeline(rate);
        CHECK(trace.ticks == reference.ticks);
        CHECK(trace.emissions == reference.emissions);
        CHECK(trace.amplitude == doctest::Approx(reference.amplitude).epsilon(1.0e-3));
    }
}

TEST_CASE("map visual ticks reset at a new map or rewound world clock")
{
    MapVisualTicks clock;
    CHECK(clock.Consume(3000.0) == 1);
    CHECK(clock.Consume(3001.0) == 0);
    CHECK(clock.Consume(3500.0) == MapVisualTicks::MaxCatchUpTicks);
    clock.Reset();
    CHECK(clock.Consume(3500.0) == 1);
    CHECK(clock.Consume(0.0) == 1);
    CHECK(clock.Consume(0.0) == 0);
    CHECK(clock.Consume(-10.0) == 0);
}
