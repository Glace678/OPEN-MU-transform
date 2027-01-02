// Responsibility: Standalone C++20 unit, deterministic replay, and A/B microbenchmark
//                 suite for OMU-12 (login UI frame delta tracking & CUIMng buffer reuse).
// Entry point:    main() — runs unit/replay checks by default; pass --bench for A/B stats.
// Collaborators:  Mirrors UpdateLoginAndCharacterScenes (SceneManager.cpp) and
//                 CUIMng::Update snapshot loop (UIMng.cpp).
// Invariants:     1) Summed login UI delta over a 2000 ms window equals 2000 ms (1x real time)
//                    across 30, 60, 120, 144, and 240 Hz.
//                 2) First frame returns 0 ms; backward steps clamp to 0 ms; long gaps clamp
//                    to 200 ms.
//                 3) Steady-state CUIMng::Update snapshot reuse performs 0 heap allocations
//                    per frame and leaves no stale window pointers after each frame.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <new>
#include <sstream>
#include <string>
#include <vector>

#if defined(__SANITIZE_ADDRESS__)
#define MU_OMU12_HAS_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define MU_OMU12_HAS_ASAN 1
#else
#define MU_OMU12_HAS_ASAN 0
#endif
#else
#define MU_OMU12_HAS_ASAN 0
#endif

namespace
{

constexpr double kMaxLoginUiDeltaMs = 200.0;

std::atomic<bool>          g_trackAllocs{false};
std::atomic<std::uint64_t> g_allocCount{0};
std::atomic<std::uint64_t> g_allocBytes{0};

struct AllocScope
{
    AllocScope()
    {
        g_allocCount.store(0, std::memory_order_relaxed);
        g_allocBytes.store(0, std::memory_order_relaxed);
        g_trackAllocs.store(true, std::memory_order_release);
    }

    ~AllocScope()
    {
        g_trackAllocs.store(false, std::memory_order_release);
    }

    std::uint64_t Count() const { return g_allocCount.load(std::memory_order_acquire); }
    std::uint64_t Bytes() const { return g_allocBytes.load(std::memory_order_acquire); }
};

void Require(bool condition, const char* message)
{
    if (!condition)
    {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

struct LoginDeltaTracker
{
    bool   hasPreviousTimestamp = false;
    double previousTimestampMs  = 0.0;

    double Step(double currentTimestampMs)
    {
        double deltaMs = 0.0;
        if (hasPreviousTimestamp)
        {
            deltaMs = std::clamp(currentTimestampMs - previousTimestampMs, 0.0, kMaxLoginUiDeltaMs);
        }
        else
        {
            hasPreviousTimestamp = true;
        }
        previousTimestampMs = currentTimestampMs;
        return deltaMs;
    }
};

struct FakeWin
{
    int    id             = 0;
    bool   buttonsActive  = false;
    bool   cursorInside   = false;
    int    updateCalls    = 0;
    double lastDeltaMs    = 0.0;

    void ActiveBtns(bool active) { buttonsActive = active; }
    bool CursorInWin() const { return cursorInside; }
    void Update(double deltaMs)
    {
        ++updateCalls;
        lastDeltaMs = deltaMs;
    }
};

void UpdateSnapshotBaseline(const std::vector<FakeWin*>& winList, double deltaMs)
{
    const std::size_t     windowCount = winList.size();
    std::vector<FakeWin*> apTempWin(windowCount);

    for (std::size_t i = 0; i < windowCount; ++i)
    {
        apTempWin[i] = winList[i];
        apTempWin[i]->ActiveBtns(false);
    }

    for (FakeWin* pWin : winList)
    {
        if (pWin->CursorInWin())
        {
            pWin->ActiveBtns(true);
            break;
        }
    }

    for (std::size_t i = 0; i < windowCount; ++i)
    {
        apTempWin[i]->Update(deltaMs);
    }
}

void UpdateSnapshotReused(const std::vector<FakeWin*>& winList,
                          std::vector<FakeWin*>&       snapshotBuffer,
                          double                       deltaMs)
{
    const std::size_t windowCount = winList.size();
    snapshotBuffer.clear();
    if (windowCount > 0)
    {
        snapshotBuffer.reserve(windowCount);
    }

    for (FakeWin* pSnapshotWin : winList)
    {
        snapshotBuffer.push_back(pSnapshotWin);
        pSnapshotWin->ActiveBtns(false);
    }

    for (FakeWin* pWin : winList)
    {
        if (pWin->CursorInWin())
        {
            pWin->ActiveBtns(true);
            break;
        }
    }

    for (FakeWin* pSnapshotWin : snapshotBuffer)
    {
        pSnapshotWin->Update(deltaMs);
    }
    snapshotBuffer.clear();
}

void TestLoginDeltaEdgeCases()
{
    LoginDeltaTracker tracker;

    // First frame must initialize timestamp and emit 0 ms instead of process uptime.
    Require(tracker.Step(12345.0) == 0.0, "first frame must return 0.0 ms");

    // Steady 60 Hz step.
    const double step60Ms = 1000.0 / 60.0;
    const double secondDeltaMs = tracker.Step(12345.0 + step60Ms);
    Require(std::fabs(secondDeltaMs - step60Ms) < 1e-9, "second frame must equal true delta");

    // Backward timer step must clamp to 0 ms and recover on the next frame.
    const double backwardDeltaMs = tracker.Step(500.0);
    Require(backwardDeltaMs == 0.0, "backward timer step must clamp to 0.0 ms");
    const double recoveredDeltaMs = tracker.Step(516.5);
    Require(std::fabs(recoveredDeltaMs - 16.5) < 1e-9, "frame after backward step must recover");

    // Long scene re-entry gap must clamp to 200 ms.
    const double reentryDeltaMs = tracker.Step(15516.5);
    Require(reentryDeltaMs == kMaxLoginUiDeltaMs, "long scene re-entry gap must clamp to 200.0 ms");
}

void TestDeterministicReplayAllRefreshRates()
{
    constexpr double               kWindowMs = 2000.0;
    constexpr double               kStartupUptimeMs = 5000.0;
    constexpr std::array<int, 5>   kRefreshRatesHz = {30, 60, 120, 144, 240};

    for (int refreshHz : kRefreshRatesHz)
    {
        LoginDeltaTracker tracker;
        const double      frameStepMs = 1000.0 / static_cast<double>(refreshHz);
        const int         frameCount  = refreshHz * 2;

        // Frame 0 primes the timestamp at startup uptime.
        Require(tracker.Step(kStartupUptimeMs) == 0.0, "replay prime frame must be 0.0 ms");

        double summedDeltaMs = 0.0;
        for (int frame = 1; frame <= frameCount; ++frame)
        {
            const double timestampMs = kStartupUptimeMs + static_cast<double>(frame) * frameStepMs;
            const double deltaMs     = tracker.Step(timestampMs);
            Require(deltaMs >= 0.0 && deltaMs <= kMaxLoginUiDeltaMs, "replay delta out of bounds");
            summedDeltaMs += deltaMs;
        }

        const double driftMs = std::fabs(summedDeltaMs - kWindowMs);
        Require(driftMs < 1e-6, "summed delta over 2000 ms window must match 1x real time");
        std::printf("[PASS] replay %3d Hz: frames=%d summed_delta=%.6f ms (ratio=%.6fx)\n",
                    refreshHz, frameCount, summedDeltaMs, summedDeltaMs / kWindowMs);
    }
}

void TestUiBufferReuseAndZeroSteadyAllocations()
{
    constexpr std::size_t kWindowCount = 64;
    std::vector<FakeWin>  storage(kWindowCount);
    std::vector<FakeWin*> winList;
    winList.reserve(kWindowCount);

    for (std::size_t i = 0; i < kWindowCount; ++i)
    {
        storage[i].id           = static_cast<int>(i);
        storage[i].cursorInside = (i == 7);
        winList.push_back(&storage[i]);
    }

    std::vector<FakeWin*> snapshotBuffer;
    // Warm-up frame allocates initial capacity.
    UpdateSnapshotReused(winList, snapshotBuffer, 16.67);
    Require(snapshotBuffer.empty(), "snapshot buffer must be cleared after update");
    Require(snapshotBuffer.capacity() >= kWindowCount, "snapshot capacity must retain reserve");

    const FakeWin* const* steadyDataPtr     = snapshotBuffer.data();
    const std::size_t     steadyCapacity    = snapshotBuffer.capacity();
    constexpr int         kSteadyFrameCount = 1000;

    AllocScope allocScope;
    for (int frame = 0; frame < kSteadyFrameCount; ++frame)
    {
        UpdateSnapshotReused(winList, snapshotBuffer, 16.67);
        Require(snapshotBuffer.empty(), "snapshot buffer must be empty between frames");
        Require(snapshotBuffer.data() == steadyDataPtr, "snapshot buffer must not reallocate");
        Require(snapshotBuffer.capacity() == steadyCapacity, "snapshot capacity must remain stable");
    }

#if !MU_OMU12_HAS_ASAN
    Require(allocScope.Count() == 0, "reused snapshot buffer must perform 0 heap allocations");
    Require(allocScope.Bytes() == 0, "reused snapshot buffer must allocate 0 bytes");
#endif

    for (std::size_t i = 0; i < kWindowCount; ++i)
    {
        Require(storage[i].updateCalls == kSteadyFrameCount + 1, "each window updated once per frame");
        Require(storage[i].buttonsActive == (i == 7), "only hovered window has active buttons");
    }
    std::printf("[PASS] uimng snapshot reuse: frames=%d allocs=%llu bytes=%llu\n",
                kSteadyFrameCount,
                static_cast<unsigned long long>(allocScope.Count()),
                static_cast<unsigned long long>(allocScope.Bytes()));
}

std::string ReadFileText(const char* path)
{
    std::ifstream input(path);
    if (!input.is_open())
    {
        return {};
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

void TestSourceContracts()
{
    const std::string sceneSrc = ReadFileText("MuMain/src/source/Scenes/SceneManager.cpp");
    const std::string uiSrc    = ReadFileText("MuMain/src/source/UI/Legacy/UIMng.cpp");
    if (sceneSrc.empty() || uiSrc.empty())
    {
        return;
    }

    const std::size_t fnStart = sceneSrc.find("static void UpdateLoginAndCharacterScenes()");
    Require(fnStart != std::string::npos, "UpdateLoginAndCharacterScenes must exist");
    const std::size_t fnEnd = sceneSrc.find("\n}", fnStart);
    Require(fnEnd != std::string::npos, "UpdateLoginAndCharacterScenes body end must exist");
    const std::string fnBody = sceneSrc.substr(fnStart, fnEnd - fnStart);

    Require(fnBody.find("GetTimeElapsed()") != std::string::npos, "must sample g_pTimer->GetTimeElapsed()");
    Require(fnBody.find("GetCurrentFrameTime()") == std::string::npos, "must not read zeroed frame timing");
    Require(fnBody.find("FPS_ANIMATION_FACTOR") == std::string::npos, "must not clamp with FPS_ANIMATION_FACTOR");
    Require(uiSrc.find("std::vector<CWin*> apTempWin(nlist)") == std::string::npos,
            "UIMng::Update must not heap-allocate apTempWin every frame");
    Require(uiSrc.find("s_winUpdateSnapshot.clear();") != std::string::npos,
            "UIMng::Update must clear reused snapshot buffer");
    std::printf("[PASS] source contracts verified\n");
}

double Percentile(const std::vector<double>& sorted, double fraction)
{
    const std::size_t rawIndex = static_cast<std::size_t>(std::ceil(fraction * sorted.size()));
    const std::size_t clamped  = rawIndex == 0 ? 0 : std::min(rawIndex - 1, sorted.size() - 1);
    return sorted[clamped];
}

struct BenchStats
{
    double p50Us         = 0.0;
    double p95Us         = 0.0;
    double p99Us         = 0.0;
    double allocsPerCall = 0.0;
    double bytesPerCall  = 0.0;
};

BenchStats RunSingleBenchTrial(bool useReused, const std::vector<FakeWin*>& winList)
{
    constexpr int            kBatchCalls  = 64;
    constexpr int            kSampleCount = 500;
    std::vector<double>      samplesUs;
    samplesUs.reserve(kSampleCount);
    std::vector<FakeWin*>    reusedBuffer;

    if (useReused)
    {
        UpdateSnapshotReused(winList, reusedBuffer, 16.67);
    }

    AllocScope allocScope;
    for (int sample = 0; sample < kSampleCount; ++sample)
    {
        const auto startTime = std::chrono::steady_clock::now();
        for (int iter = 0; iter < kBatchCalls; ++iter)
        {
            if (useReused)
            {
                UpdateSnapshotReused(winList, reusedBuffer, 16.67);
            }
            else
            {
                UpdateSnapshotBaseline(winList, 16.67);
            }
        }
        const auto   endTime = std::chrono::steady_clock::now();
        const double elapsedUs =
            std::chrono::duration<double, std::micro>(endTime - startTime).count();
        samplesUs.push_back(elapsedUs / static_cast<double>(kBatchCalls));
    }

    std::sort(samplesUs.begin(), samplesUs.end());
    const double totalCalls = static_cast<double>(kSampleCount * kBatchCalls);
    return BenchStats{
        Percentile(samplesUs, 0.50),
        Percentile(samplesUs, 0.95),
        Percentile(samplesUs, 0.99),
        static_cast<double>(allocScope.Count()) / totalCalls,
        static_cast<double>(allocScope.Bytes()) / totalCalls,
    };
}

void RunAbBenchmark(int trialCount)
{
    constexpr std::size_t kWindowCount = 64;
    std::vector<FakeWin>  storage(kWindowCount);
    std::vector<FakeWin*> winList;
    winList.reserve(kWindowCount);
    for (std::size_t i = 0; i < kWindowCount; ++i)
    {
        storage[i].id           = static_cast<int>(i);
        storage[i].cursorInside = (i == 7);
        winList.push_back(&storage[i]);
    }

    std::printf("benchmark,variant,trial,p50_us,p95_us,p99_us,allocs_per_frame,bytes_per_frame\n");
    for (int trial = 1; trial <= trialCount; ++trial)
    {
        const BenchStats baseStats  = RunSingleBenchTrial(false, winList);
        const BenchStats reuseStats = RunSingleBenchTrial(true, winList);
        std::printf("uimng_update_temp_vec,baseline,%d,%.4f,%.4f,%.4f,%.2f,%.1f\n",
                    trial, baseStats.p50Us, baseStats.p95Us, baseStats.p99Us,
                    baseStats.allocsPerCall, baseStats.bytesPerCall);
        std::printf("uimng_update_temp_vec,reused,%d,%.4f,%.4f,%.4f,%.2f,%.1f\n",
                    trial, reuseStats.p50Us, reuseStats.p95Us, reuseStats.p99Us,
                    reuseStats.allocsPerCall, reuseStats.bytesPerCall);
    }
}

}  // namespace

#if !MU_OMU12_HAS_ASAN
void* operator new(std::size_t size)
{
    if (g_trackAllocs.load(std::memory_order_relaxed))
    {
        g_allocCount.fetch_add(1, std::memory_order_relaxed);
        g_allocBytes.fetch_add(size, std::memory_order_relaxed);
    }
    void* ptr = std::malloc(size == 0 ? 1 : size);
    if (ptr == nullptr)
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
#endif

int main(int argc, char** argv)
{
    bool runBench   = false;
    int  trialCount = 5;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--bench") == 0)
        {
            runBench = true;
        }
        else if (std::strcmp(argv[i], "--trials") == 0 && i + 1 < argc)
        {
            trialCount = std::max(1, std::atoi(argv[++i]));
        }
    }

    TestLoginDeltaEdgeCases();
    TestDeterministicReplayAllRefreshRates();
    TestUiBufferReuseAndZeroSteadyAllocations();
    TestSourceContracts();

    if (runBench)
    {
        RunAbBenchmark(trialCount);
    }
    return 0;
}
