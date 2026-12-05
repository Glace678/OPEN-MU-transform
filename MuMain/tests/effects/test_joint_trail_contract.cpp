// Standalone: c++ -std=c++20 -O2 -Wall -Wextra -Werror -Isrc/source tests/effects/test_joint_trail_contract.cpp -o joint_contract
#include "Render/Effects/JointTrail.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <string_view>

namespace
{
namespace Trail = Render::Effects::JointTrail;
constexpr int Capacity = 200;
constexpr int StormCount = 500;

void Require(bool condition, std::string_view message)
{
    if (condition) return;
    std::cerr << "FAILED: " << message << '\n';
    std::exit(1);
}

using Quad = float[4][3];

void Place(Quad& quad, float x)
{
    for (int corner = 0; corner < 4; ++corner)
    {
        quad[corner][0] = x;
        quad[corner][1] = float(corner);
        quad[corner][2] = float(corner & 1);
    }
}

struct Ribbon
{
    Trail::Ring<Capacity> ring;
    Quad data[Capacity]{};
    int last = -1;

    void Push(float x, int budget = Capacity)
    {
        ring.Push(last, budget);
        Place(data[ring.Index(0)], x);
    }

    const Quad& At(int age) const { return data[ring.Index(age)]; }
};

void TestRing()
{
    Ribbon ribbon;
    for (int i = 0; i < 921; ++i)
        ribbon.Push(static_cast<float>(i));
    Require(ribbon.last == Capacity - 1, "history remains at cap after multiple wraps");
    for (int age = 0; age < Capacity; ++age)
        Require(ribbon.At(age)[0][0] == 920 - age, "logical order preserved");

    ribbon.ring.Reset();
    ribbon.last = -1;
    ribbon.Push(0.f);
    Require(ribbon.last == 0, "newly reused pool slot has one fresh vertex group");
    Require(ribbon.At(0)[0][0] == 0.f, "a valid trail may start at origin");
    ribbon.Push(100.f);
    Require(Trail::SegmentUsable(ribbon.At(0), ribbon.At(1), 100.f), "100-unit fast trail is not erased by 60 threshold");
    ribbon.Push(17000.f);
    Require(Trail::AttachmentSampleCount(ribbon.At(2)[0], ribbon.At(1)[0], 800.f, 3) == 3,
            "ordinary attachment movement retains subdivisions");
    Require(Trail::AttachmentSampleCount(ribbon.At(1)[0], ribbon.At(0)[0], 800.f, 3) == 1,
            "skip interpolated samples between teleport endpoints");
    Require(!Trail::SegmentUsable(ribbon.At(0), ribbon.At(1), 700.f), "teleport must not produce a cross-map strip");
    ribbon.data[ribbon.ring.Index(0)][3][1] = std::numeric_limits<float>::quiet_NaN();
    Require(!Trail::SegmentUsable(ribbon.At(0), ribbon.At(1), 700.f), "reject non-finite vertices");
    ribbon.Push(140.f, 1);
    Require(ribbon.last == 0 && ribbon.At(0)[0][0] == 140.f, "one-entry strip cannot render a stale segment");
}

struct State
{
    int steps = 0;
    int age = 0;
    float x = 0.f;
    float light = 1.f;
    int lifetime = 60;

    friend bool operator==(const State&, const State&) = default;
};

State Simulate(int fps)
{
    Trail::Clock clock;
    Ribbon ribbon;
    State state;
    for (int frame = 0; frame <= fps * 2; ++frame)
    {
        const double time = frame * (1000. / fps);
        clock.Advance(time, [&](double stepTime) {
            ++state.steps;
            state.x += 16.f;
            state.light *= 0.94f;
            --state.lifetime;
            ribbon.Push(state.x, 30);
            Require(stepTime == state.steps * Trail::Clock::TickMs, "fixed simulation timestamps");
        });
    }
    state.age = ribbon.last;
    Require(ribbon.At(0)[0][0] == state.x && ribbon.At(29)[0][0] == state.x - 29 * 16.f,
            "spatial trail length is independent of refresh rate");
    return state;
}

void TestTime()
{
    const auto reference = Simulate(30);
    Require(reference.steps == 50 && reference.age == 29 && reference.lifetime == 10, "25Hz reference");
    for (int fps : {60, 144, 240})
        Require(Simulate(fps) == reference, "equal lifetime, light, position and history at every frame rate");
    Trail::Clock clock;
    int steps = 0;
    double lastTime = 0.;
    clock.Advance(0., [&](double) { ++steps; });
    clock.Advance(2000., [&](double at) { ++steps; lastTime = at; });
    Require(steps == 5 && lastTime == 2000., "long-hitch limit and resync");
    clock.Advance(2010., [&](double) { ++steps; });
    Require(steps == 5, "no simulation between reference ticks");
    clock.Advance(2040., [&](double) { ++steps; });
    Require(steps == 6, "resume expected tick after hitch");
    std::cout << "Joint 30/60/144/240 FPS: x=" << reference.x << ", life=" << reference.lifetime
              << ", luminance=" << reference.light << ", history=" << reference.age + 1 << " samples\n";
}

int Runs(const Trail::Draw* order, int count)
{
    int runs = 0;
    for (int i = 0; i < count; ++i)
        if (i == 0 || !order[i].commutative || !order[i - 1].commutative || order[i].texture != order[i - 1].texture)
            ++runs;
    return runs;
}

void TestBatching()
{
    std::array<Trail::Draw, StormCount> order{};
    for (int i = 0; i < StormCount; ++i)
        order[i] = {i, i % 8, i != 180 && i != 350};
    const int before = Runs(order.data(), StormCount);
    Trail::GroupAdditive(order.data(), StormCount);
    const int after = Runs(order.data(), StormCount);

    Require(order[180].index == 180 && order[350].index == 350, "side-effect and blend barriers stay put");
    Require(order[179].index == 179 && order[349].index == 349 && order[499].index == 499,
            "last colour/texture side effect of each batch stays put");
    for (int i = 0; i < StormCount; ++i)
    {
        if (i < 180) Require(order[i].index < 180, "first run must not cross a barrier");
        if (i > 180 && i < 350) Require(order[i].index > 180 && order[i].index < 350, "middle run must stay");
        if (i > 350) Require(order[i].index > 350, "last run must stay");
    }
    Require(before == 500 && after < 32, "interleaved additive textures batch without touching barriers");
    std::cout << "500-joint synthetic texture/blend runs: " << before << " -> " << after << '\n';
}

void Benchmark()
{
    constexpr int iterations = 200;
    static Quad old[StormCount][Capacity];
    static Ribbon current[StormCount];
    using Clock = std::chrono::steady_clock;

    const auto t0 = Clock::now();
    float legacyChecksum = 0.f;
    for (int tick = 0; tick < iterations; ++tick)
        for (int i = 0; i < StormCount; ++i)
        {
            std::memmove(&old[i][1], &old[i][0], (Capacity - 1) * sizeof(Quad));
            Place(old[i][0], float(i + tick));
            legacyChecksum += old[i][Capacity / 2][0][0];
        }
    const auto t1 = Clock::now();
    float ringChecksum = 0.f;
    for (int tick = 0; tick < iterations; ++tick)
        for (int i = 0; i < StormCount; ++i)
        {
            current[i].Push(float(i + tick));
            ringChecksum += current[i].At(Capacity / 2)[0][0];
        }
    const auto t2 = Clock::now();
    Require(legacyChecksum == ringChecksum, "ring preserves baseline sample payload");
    using Milliseconds = std::chrono::duration<double, std::milli>;
    std::cout << "500 saturated histories, 200 ticks, local storage update only: "
              << Milliseconds(t1 - t0).count() << " ms legacy -> " << Milliseconds(t2 - t1).count()
              << " ms ring; byte writes per tick " << StormCount * Capacity * sizeof(Quad)
              << " -> " << StormCount * sizeof(Quad) << '\n';
}
}

int main()
{
    TestRing();
    TestTime();
    TestBatching();
    Benchmark();
}
