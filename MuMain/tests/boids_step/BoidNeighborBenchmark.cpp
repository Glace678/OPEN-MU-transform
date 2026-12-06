// 职责：比较相同 200 只实体、相同刻数的旧/新生产转向数学。
// 不变量：只测真实 MoveBoid 热循环，不把 240 Hz 少做模拟的收益计入算法加速。
#include "stdafx.h"
#include "Engine/AI/ZzzAI.h"
#include "BoidNeighborFixture.h"
#include "Engine/Object/ZzzObject.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

std::size_t BoidCountedAllocations();
void BoidBeginAllocationCount();
void BoidEndAllocationCount();

namespace
{
constexpr int groupSize = 40;
constexpr int groups = 5;
constexpr int frames = 1000;
using Pool = std::array<OBJECT, groupSize>;
using Actors = std::array<Pool, groups>;

bool LegacyContribution(const OBJECT& o, const OBJECT& neighbor, float& x, float& y)
{
    vec3_t offset;
    VectorSubtract(o.Position, neighbor.Position, offset);
    const float distance = VectorLength(offset);
    if (!(distance < 400.f))
        return false;

    float dx = neighbor.Direction[0] - neighbor.Position[0];
    float dy = neighbor.Direction[1] - neighbor.Position[1];
    if (distance < 80.f)
    {
        dx -= neighbor.Direction[0] - o.Position[0];
        dy -= neighbor.Direction[1] - o.Position[1];
    }
    else
    {
        dx += neighbor.Direction[0] - o.Position[0];
        dy += neighbor.Direction[1] - o.Position[1];
    }
    dx *= FPS_ANIMATION_FACTOR;
    dy *= FPS_ANIMATION_FACTOR;
    const float length = std::sqrt(dx * dx + dy * dy);
    if (!(length > 1.e-5f))
        return false;

    x += dx / length;
    y += dy / length;
    return true;
}

void LegacyMoveBoid(OBJECT* o, int slot, OBJECT* neighbors, int count)
{
    int contributing = 0;
    float targetX = 0.f;
    float targetY = 0.f;
    for (int neighbor = 0; neighbor < count; ++neighbor)
        if (neighbor != slot && neighbors[neighbor].Live &&
            LegacyContribution(*o, neighbors[neighbor], targetX, targetY))
            ++contributing;

    if (!contributing)
        return;

    targetX = o->Position[0] + targetX / contributing;
    targetY = o->Position[1] + targetY / contributing;
    const int desiredHeading = CalcAngle(o->Position[0], o->Position[1], targetX, targetY);
    o->Angle[2] = static_cast<float>(
        TurnAngle(static_cast<int>(o->Angle[2]), desiredHeading, static_cast<int>(o->Gravity)));
}

BoidTurn referenceTurn = LegacyMoveBoid;

void InitActors(Actors& actors)
{
    for (auto& school : actors)
    {
        for (int slot = 0; slot < groupSize; ++slot)
        {
            auto& o = school[slot];
            o.Live = true;
            o.Type = MODEL_FISH01;
            o.Gravity = 13.f;
            Vector(3000.f + 145.f * (slot % 8), 3600.f + 120.f * (slot / 8), 110.f, o.Position);
            Vector(0.f, 0.f, static_cast<float>((slot * 37) % 360), o.Angle);
            Vector(o.Position[0] + 12.f, o.Position[1] - 12.f, 0.f, o.Direction);
        }
    }
}

void MoveActors(Actors& actors, void (*turn)(OBJECT*, int, OBJECT*, int))
{
    for (auto& school : actors)
    {
        for (int slot = 0; slot < groupSize; ++slot)
        {
            auto& object = school[slot];
            turn(&object, slot, school.data(), groupSize);
            vec3_t velocity = {0.f, -1.f, 0.f};
            MovePosition(object.Position, object.Angle, velocity);
            object.Direction[0] = object.Position[0] + 12.f;
            object.Direction[1] = object.Position[1] - 12.f;
        }
    }
}

double Time(Actors& actors, void (*turn)(OBJECT*, int, OBJECT*, int))
{
    InitActors(actors);
    BoidBeginAllocationCount();
    const auto begin = std::chrono::steady_clock::now();
    for (int frame = 0; frame < frames; ++frame)
        MoveActors(actors, turn);
    const auto measured = std::chrono::steady_clock::now() - begin;
    BoidEndAllocationCount();
    return std::chrono::duration<double, std::milli>(measured).count();
}
}

void SetBoidBenchmarkReference(BoidTurn turn)
{
    referenceTurn = turn;
}

void* CreateBoidBenchmarkFixture()
{
    auto* fixture = new Actors;
    InitActors(*fixture);
    return fixture;
}

void ResetBoidBenchmarkFixture(void* fixture)
{
    InitActors(*static_cast<Actors*>(fixture));
}

void StepBoidBenchmarkFixture(void* fixture, bool legacy, float frameScale)
{
    const float saved = FPS_ANIMATION_FACTOR;
    FPS_ANIMATION_FACTOR = legacy ? frameScale : 1.f;
    MoveActors(*static_cast<Actors*>(fixture), legacy ? referenceTurn : MoveBoid);
    FPS_ANIMATION_FACTOR = saved;
}

void DestroyBoidBenchmarkFixture(void* fixture)
{
    delete static_cast<Actors*>(fixture);
}

int RunBoidNeighborBenchmark()
{
    Actors legacy, current;
    FPS_ANIMATION_FACTOR = 1.f;
    constexpr int runs = 7;
    std::array<double, runs> legacyMs{}, currentMs{};
    std::size_t legacyAllocations = 0, fixedAllocations = 0;
    const auto measureOld = [&](int run) {
        legacyMs[run] = Time(legacy, LegacyMoveBoid);
        legacyAllocations += BoidCountedAllocations();
    };
    const auto measureNew = [&](int run) {
        currentMs[run] = Time(current, MoveBoid);
        fixedAllocations += BoidCountedAllocations();
    };
    for (int run = 0; run < runs; ++run)
    {
        if (run % 2 == 0)
        {
            measureOld(run);
            measureNew(run);
            continue;
        }
        measureNew(run);
        measureOld(run);
    }
    std::sort(legacyMs.begin(), legacyMs.end());
    std::sort(currentMs.begin(), currentMs.end());
    const double medianOldMs = legacyMs[runs / 2], medianNewMs = currentMs[runs / 2];
    float maxDelta = 0.f;
    for (int group = 0; group < groups; ++group)
        for (int slot = 0; slot < groupSize; ++slot)
            for (int axis = 0; axis < 3; ++axis)
                maxDelta = std::max(maxDelta, std::abs(legacy[group][slot].Position[axis] -
                                                       current[group][slot].Position[axis]));

    std::fprintf(stderr, "BOID_NEIGHBORS,actors=%d,frames=%d,runs=%d,old_median_ms=%.3f,new_median_ms=%.3f,",
                 groups * groupSize, frames, runs, medianOldMs, medianNewMs);
    std::fprintf(stderr, "speedup=%.3f,max_delta=%.9g,", medianOldMs / medianNewMs, maxDelta);
    std::fprintf(stderr, "old_allocations=%zu,new_allocations=%zu\n", legacyAllocations, fixedAllocations);
    return maxDelta <= 1.e-5f && fixedAllocations == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
