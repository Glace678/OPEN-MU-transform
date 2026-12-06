// 职责：对同风场和骨骼输入逐帧对拍归档引擎，并测量等渲染帧混合负载。
// 不变量：单进程、同一计时边界；创建、预热和释放排除在计时/分配计数之外。
#include "stdafx.h"
#include "Engine/Physics/PhysicsManager.h"
#include "ClothFixture.h"
#include "../boids_step/BoidNeighborFixture.h"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>

#ifdef MU_CLOTH_HAS_ARCHIVE
void* NewLegacyCloth(OBJECT&, DWORD);
void DeleteLegacyCloth(void*);
bool StepLegacyCloth(void*);
void ReadLegacyCloth(void*, int, float*);
std::size_t BoidCountedAllocations();
void BoidBeginAllocationCount();
void BoidEndAllocationCount();

namespace
{
using namespace ClothFixture;
struct Workload
{
    Scene scene;
    std::array<CPhysicsCloth, 40> cloths{};
    std::array<void*, 40> old{};
    void* boids{};
    bool legacy{};
    mu::physics::FixedStep clock;
    bool Init(bool useOld)
    {
        legacy = useOld;
        boids = CreateBoidBenchmarkFixture();
        CPhysicsManager::s_fWind = 0.45f;
        for (std::size_t i = 0; i < cloths.size(); ++i)
        {
            if (legacy) old[i] = NewLegacyCloth(scene.owner, PCT_COTTON);
            else if (!Attach(cloths[i], scene.owner, PCT_COTTON)) return false;
            if (legacy && !old[i]) return false;
        }
        return true;
    }
    ~Workload()
    {
        for (void* slot : old)
            if (slot) DeleteLegacyCloth(slot);
        DestroyBoidBenchmarkFixture(boids);
    }
    bool Frame(int frame, int rate)
    {
        WorldTime = frame * 1000. / rate;
        const float ratio = 25.f / rate;
        FPS_ANIMATION_FACTOR = ratio;
        for (std::size_t i = 0; i < cloths.size(); ++i)
        {
            const bool live = legacy ? StepLegacyCloth(old[i]) : cloths[i].Move2(timeStep, substeps) != FALSE;
            if (!live) return false;
        }
        if (legacy) StepBoidBenchmarkFixture(boids, true, ratio);
        else clock.advance(1. / rate, [&](auto) { StepBoidBenchmarkFixture(boids, false); });
        return true;
    }
};

double Measure(bool legacy, int rate, std::size_t& allocations)
{
    Workload run;
    if (!run.Init(legacy)) return -1.;
    for (int i = 1; i <= 32; ++i)
        if (!run.Frame(i, rate)) return -1.;
    BoidBeginAllocationCount();
    const auto start = std::chrono::steady_clock::now();
    bool ok = true;
    for (int frame = 33; frame <= 1032 && ok; ++frame) ok = run.Frame(frame, rate);
    const auto stop = std::chrono::steady_clock::now();
    BoidEndAllocationCount();
    allocations = BoidCountedAllocations();
    return ok ? std::chrono::duration<double, std::milli>(stop-start).count() : -1.;
}

float Compare(CPhysicsCloth& current, void* old)
{
    float error = 0.f;
    for (int i = 0; i < count; ++i)
    {
        float reference[6];
        vec3_t pos, vel;
        ReadLegacyCloth(old, i, reference);
        current.GetSimulationState(i, pos, vel);
        for (int axis = 0; axis < 3; ++axis)
        {
            error = (std::max)(error, std::abs(pos[axis] - reference[axis]));
            error = (std::max)(error, std::abs(vel[axis] - reference[axis+3]));
        }
    }
    return error;
}
}

int RunClothBenchmark(int rate)
{
    if (rate < 25 || rate > 1000) return 2;
    std::size_t before{}, after{};
    const double oldMs = Measure(true, rate, before);
    const double newMs = Measure(false, rate, after);
    std::printf("mixed rate=%d cloaks=40 vertices=2560 boids=200 frames=1000 "
                "old_ms=%.3f new_ms=%.3f ratio=%.3f old_alloc=%zu new_alloc=%zu\n",
                rate, oldMs, newMs, oldMs / newMs, before, after);
    return oldMs > 0 && newMs > 0 && !after ? 0 : 1;
}

int RunClothRegression()
{
    using namespace ClothFixture;
    Scene scene;
    CPhysicsCloth current;
    CPhysicsManager::s_fWind = 0.45f;
    const auto style = PCT_ELASTIC_HALLOWEEN | PCT_HEAVY;
    if (!Attach(current, scene.owner, style)) return 1;
    std::unique_ptr<void, void(*)(void*)> old(NewLegacyCloth(scene.owner, style), DeleteLegacyCloth);
    if (!old) return 1;
    float error = 0.f;
    for (int tick = 1; tick <= 250; ++tick)
    {
        WorldTime = tick * periodMs;
        if (!StepLegacyCloth(old.get()) || !current.Move2(timeStep, substeps)) return 1;
        error = (std::max)(error, Compare(current, old.get()));
        if (tick == 1 || tick == 25 || tick == 250) std::printf("archived_25hz tick=%d max_error=%.9g\n", tick, error);
    }
    return error <= 1.e-5f ? 0 : 1;
}
#else
int RunClothRegression() { std::fputs("configure MU_CLOTH_REFERENCE_DIR first\n", stderr); return 2; }
int RunClothBenchmark(int) { return RunClothRegression(); }
#endif
