// Ordered full-slot oracle vs the same compact roster and actual client OBJECT layout used at runtime.
#include "stdafx.h"
#include "Engine/Object/CharacterFrameRoster.h"
#include "Engine/Object/w_CharacterInfo.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <vector>

namespace
{
using Engine::Characters::CaptureLiveEntry;
using Engine::Characters::FrameEntry;
constexpr int Slots = 400;
using Roster = Engine::Characters::FrameRoster<Slots>;
constexpr float Camera[3] = {23.f, 15.f, -7.f};
using Clock = std::chrono::steady_clock;

void Require(bool ok, const char* why)
{
    if (!ok)
        throw std::runtime_error(why);
}

void CheckHudProjection(CHARACTER* pool)
{
    for (int i = 0; i < Slots; ++i)
        pool[i].Object.Live = (i == 0 || i == 64 || i == Slots - 1);
    Roster authoritative;
    auto& hud = Engine::Characters::HudRoster<Slots>::Shared();
    auto capture = [&](FrameEntry& e) { return CaptureLiveEntry(e, pool[e.slot].Object, Camera); };
    hud.Observe(pool, false, [&] { authoritative.Ensure(capture); });
    auto visit = [&](std::initializer_list<int> expected, int reads) {
        int checked = 0;
        std::vector<int> found;
        hud.ForEach(pool, [&](std::size_t i) { ++checked; return pool[i].Object.Live; },
            [&](std::size_t i) { found.push_back(static_cast<int>(i)); });
        Require(found == std::vector<int>(expected) && checked == reads, "HUD live list or visit cost");
    };
    visit({0, 64, 399}, 3);
    // Preserving the end-of-render scratch invalidation must also work on the siege fallback.
    hud.Observe(pool, true, [&] { authoritative.Invalidate(); });
    visit({0, 64, 399}, 3);
    pool[64].Object.Live = false;
    pool[65].Object.Live = true;
    authoritative.Invalidate();
    visit({0, 65, 399}, Slots + 3);
    visit({0, 65, 399}, 3);
    hud.Observe(pool, false, [&] { authoritative.Ensure(capture); });
    visit({0, 65, 399}, 3);
}

void Populate(CHARACTER* pool, int population)
{
    for (int i = 0; i < Slots; ++i)
    {
        auto& object = pool[i].Object;
        object.Live = false;
        object.Visible = (i & 3) != 0;
        object.Position[0] = static_cast<float>(i);
        object.Position[1] = static_cast<float>(2 * i % 55);
        object.Position[2] = static_cast<float>(3 * i % 37);
    }
    for (int i = 0; i < population; ++i)
        pool[(i * 173 + 19) % Slots].Object.Live = true;
}

void CheckMembership(CHARACTER* pool, int population)
{
    Populate(pool, population);
    Roster roster;
    int visits = 0;
    auto capture = [&](FrameEntry& e) { ++visits; return CaptureLiveEntry(e, pool[e.slot].Object, Camera); };
    std::vector<int> expectedLive, expectedVisible, actualLive, actualVisible;
    for (int slot = 0; slot < Slots; ++slot)
    {
        const auto& object = pool[slot].Object;
        if (!object.Live)
            continue;
        expectedLive.push_back(slot);
        if (object.Visible)
            expectedVisible.push_back(slot);
    }
    for (int pass = 0; pass < 5; ++pass)
    {
        actualLive.clear();
        actualVisible.clear();
        roster.ForEach(capture, [&](const FrameEntry& e) {
            actualLive.push_back(e.slot);
            if (e.visible)
                actualVisible.push_back(e.slot);
            const auto& p = pool[e.slot].Object.Position;
            float squared = 0.f;
            for (int axis = 0; axis < 3; ++axis)
                squared += (p[axis] - Camera[axis]) * (p[axis] - Camera[axis]);
            Require(e.cameraDistanceSquared == squared, "distance semantics differ");
        });
        Require(expectedLive == actualLive, "active membership or slot order differs");
        Require(expectedVisible == actualVisible, "visible membership or slot order differs");
    }
    Require(visits == Slots && roster.Entries().size() == static_cast<size_t>(population), "not a single gather");
}

void CheckReentrantSpawn(CHARACTER* pool)
{
    Populate(pool, 0);
    for (int slot : {2, 4, 12})
        pool[slot].Object.Live = true;
    auto capture = [&](FrameEntry& entry) { return CaptureLiveEntry(entry, pool[entry.slot].Object, Camera); };
    Roster roster;
    std::vector<int> order;
    roster.ForEach(capture, [&](const FrameEntry& entry) {
        const int current = entry.slot;
        if (current == 4)
        {
            pool[2].Object.Live = false;
            pool[3].Object.Live = true; // already passed
            pool[8].Object.Live = true; // later this pass
            pool[12].Object.Live = false;
            roster.Invalidate();
            roster.Ensure(capture); // a nested consumer may have already rebuilt our storage
        }
        order.push_back(current);
    });
    Require(order == std::vector<int>{2, 4, 8}, "reentrant roster skipped/repeated slots");
}

constexpr int Passes = 5;

// The consumer combines the original slot and identical view data, never pointer addresses.
unsigned Observe(int slot, bool visible, float squared, int pass)
{
    if (pass % 2 && !visible)
        return 0;
    return static_cast<unsigned>(slot + 1) * static_cast<unsigned>(1 + pass) + static_cast<unsigned>(squared);
}

unsigned FullScan(CHARACTER* pool)
{
    unsigned total = 0;
    for (int pass = 0; pass < Passes; ++pass)
    {
        for (int slot = 0; slot < Slots; ++slot)
        {
            const auto& o = pool[slot].Object;
            if (!o.Live)
                continue;
            const float x = o.Position[0] - Camera[0], y = o.Position[1] - Camera[1], z = o.Position[2] - Camera[2];
            total += Observe(slot, o.Visible, x*x + y*y + z*z, pass);
        }
    }
    return total;
}

unsigned GatherScan(CHARACTER* pool, Roster& roster)
{
    unsigned total = 0;
    roster.Invalidate();
    auto capture = [&](FrameEntry& e) { return CaptureLiveEntry(e, pool[e.slot].Object, Camera); };
    for (int pass = 0; pass < Passes; ++pass)
        roster.ForEach(capture, [&](const FrameEntry& e) {
            total += Observe(e.slot, e.visible, e.cameraDistanceSquared, pass);
        });
    return total;
}

template <class Measure> double Time(Measure measure, CHARACTER* pool)
{
    constexpr int frames = 160;
    const auto start = Clock::now();
    volatile unsigned result = 0;
    for (int i = 0; i < frames; ++i)
    {
        pool[19].Object.Position[0] = static_cast<float>(i & 7); // reject loop-invariant hoisting
        result = result + measure();
    }
    Require(result != 0, "empty work");
    return std::chrono::duration<double, std::nano>(Clock::now() - start).count() / frames;
}

void Benchmark(CHARACTER* pool, int population)
{
    Populate(pool, population);
    Roster roster;
    Require(FullScan(pool) == GatherScan(pool, roster), "benchmark consumers differ");
    std::array<double, 17> before{}, after{};
    for (size_t i = 0; i < before.size(); ++i)
    {
        auto old = [&] { return Time([&] { return FullScan(pool); }, pool); };
        auto compact = [&] { return Time([&] { return GatherScan(pool, roster); }, pool); };
        if (i % 2 == 0) { before[i] = old(); after[i] = compact(); }
        else { after[i] = compact(); before[i] = old(); }
    }
    std::sort(before.begin(), before.end());
    std::sort(after.begin(), after.end());
    std::fprintf(stderr, "%d/%d, %d view consumers, including gather: %.0f -> %.0f ns/frame (%.2fx)\n",
                population, Slots, Passes, before[8], after[8], before[8] / after[8]);
}
}

int main()
{
    try
    {
        auto pool = std::make_unique<CHARACTER[]>(Slots);
        CheckHudProjection(pool.get());
        for (int live : {0, 1, 12, 200, Slots})
            CheckMembership(pool.get(), live);
        CheckReentrantSpawn(pool.get());
        Benchmark(pool.get(), 12);
        Benchmark(pool.get(), 200);
        std::fputs("ordered membership, visibility, movement snapshots, and spawn/reuse: exact\n", stderr);
    }
    catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()); return 1; }
    return 0;
}
