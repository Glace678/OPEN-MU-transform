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
#include <time.h>

#ifdef MU_CLOTH_HAS_ARCHIVE
void ArchivedMoveBoid(OBJECT*, int, OBJECT*, int);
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

double ThreadMilliseconds()
{
    timespec stamp{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &stamp);
    return stamp.tv_sec * 1000. + stamp.tv_nsec * 1.e-6;
}

double Measure(bool legacy, int rate, std::size_t& allocations, double& cpu)
{
    Workload run;
    if (!run.Init(legacy)) return -1.;
    for (int i = 1; i <= 32; ++i)
        if (!run.Frame(i, rate)) return -1.;
    BoidBeginAllocationCount();
    const double cpuStart = ThreadMilliseconds();
    const auto start = std::chrono::steady_clock::now();
    bool ok = true;
    for (int frame = 33; frame <= 1032 && ok; ++frame) ok = run.Frame(frame, rate);
    const auto stop = std::chrono::steady_clock::now();
    cpu = ThreadMilliseconds() - cpuStart;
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
            if (!std::isfinite(pos[axis]) || !std::isfinite(vel[axis])) return INFINITY;
            if (!std::isfinite(reference[axis]) || !std::isfinite(reference[axis+3])) return INFINITY;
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
    SetBoidBenchmarkReference(ArchivedMoveBoid);
    constexpr int samples = 5;
    std::array<double, samples> before{}, after{}, cpuBefore{}, cpuAfter{};
    std::size_t oldAllocations = 0, newAllocations = 0;
    for (int trial = 0; trial < samples; ++trial)
    {
        std::size_t allocations{};
        if (trial % 2 == 0)
        {
            before[trial] = Measure(true, rate, allocations, cpuBefore[trial]);
            oldAllocations += allocations;
        }
        after[trial] = Measure(false, rate, allocations, cpuAfter[trial]);
        newAllocations += allocations;
        if (trial % 2 != 0)
        {
            before[trial] = Measure(true, rate, allocations, cpuBefore[trial]);
            oldAllocations += allocations;
        }
        if (before[trial] <= 0. || after[trial] <= 0.) return 1;
    }
    std::sort(before.begin(), before.end());
    std::sort(after.begin(), after.end());
    std::sort(cpuBefore.begin(), cpuBefore.end());
    std::sort(cpuAfter.begin(), cpuAfter.end());
    const auto oldMs = before[samples / 2];
    const auto newMs = after[samples / 2];
    std::fprintf(stderr, "mixed rate=%d cloaks=40 vertices=2560 boids=200 frames=1000 trials=%d "
                 "old_ms=%.3f new_ms=%.3f ratio=%.3f old_alloc=%zu new_alloc=%zu\n",
                 rate, samples, oldMs, newMs, oldMs / newMs, oldAllocations, newAllocations);
    const double oldCpu = cpuBefore[samples / 2], newCpu = cpuAfter[samples / 2];
    std::fprintf(stderr, "thread_cpu rate=%d median_old_ms=%.3f median_new_ms=%.3f ratio=%.3f\n",
                 rate, oldCpu, newCpu, oldCpu / newCpu);
    return newAllocations == 0 ? 0 : 1;
}

static int CheckMaterial(DWORD style)
{
    using namespace ClothFixture;
    Scene scene;
    CPhysicsCloth current;
    CPhysicsManager::s_fWind = 0.45f;
    if (!Attach(current, scene.owner, style)) return 1;
    std::unique_ptr<void, void(*)(void*)> old(NewLegacyCloth(scene.owner, style), DeleteLegacyCloth);
    if (!old) return 1;
    float error = 0.f;
    for (int tick = 1; tick <= 250; ++tick)
    {
        WorldTime = tick * periodMs;
        if (!StepLegacyCloth(old.get()) || !current.Move2(timeStep, substeps)) return 1;
        error = (std::max)(error, Compare(current, old.get()));
        if (tick == 1 || tick == 25 || tick == 250)
            std::fprintf(stderr, "archived_25hz material=%u tick=%d max_error=%.9g\n",
                         static_cast<unsigned>(style), tick, error);
    }
    return error <= 1.e-5f ? 0 : 1;
}

int RunClothRegression()
{
    const DWORD materials[]{PCT_COTTON, PCT_ELASTIC_HALLOWEEN | PCT_HEAVY,
                            PCT_RUBBER | PCT_CURVED, PCT_RUBBER2 | PCT_ELASTIC_RAGE_L};
    for (DWORD type : materials)
        if (CheckMaterial(type)) return 1;
    return 0;
}
#else
int RunClothRegression() { std::fputs("configure MU_CLOTH_REFERENCE_DIR first\n", stderr); return 2; }
int RunClothBenchmark(int) { return RunClothRegression(); }
#endif
