// Exercises the CPU recorder with real threads and the startup ownership helpers with injected API outcomes.
#include "doctest.h"
#include "Audio/ComInitialization.h"
#include "Scenes/LoadingSceneAttempt.h"
#include "Core/Platform/CpuUsageRecorder.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <thread>

namespace
{
using namespace std::chrono_literals;
using Core::Platform::CpuAverageAlignment;
using Core::Platform::CpuUsageRecorder;
using Core::Platform::ReadCpuUsageAverage;

std::atomic<unsigned> sampleCount{0};

constexpr double ExpectedCpuPercent = 37.5;

double ReadTestCpuUsage()
{
    sampleCount.fetch_add(1, std::memory_order_relaxed);
    return ExpectedCpuPercent;
}

template<typename Predicate>
bool WaitFor(Predicate predicate)
{
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (std::chrono::steady_clock::now() < deadline)
    {
        if (predicate())
            return true;
        std::this_thread::sleep_for(1ms);
    }
    return predicate();
}
}

TEST_CASE("CPU recorder publishes a synchronized snapshot and can stop twice")
{
    alignas(CpuAverageAlignment) double average = -1.0;
    sampleCount = 0;
    CpuUsageRecorder recorder(average, ReadTestCpuUsage);
    REQUIRE(WaitFor([&] { return ReadCpuUsageAverage(average) == ExpectedCpuPercent; }));
    recorder.Stop();
    recorder.Stop();
    CHECK(ReadCpuUsageAverage(average) == ExpectedCpuPercent);
    const auto stoppedSamples = sampleCount.load();
    std::this_thread::sleep_for(35ms);
    CHECK(sampleCount.load() == stoppedSamples);
}

TEST_CASE("CPU recorder joins when unwinding an early loop exit")
{
    alignas(CpuAverageAlignment) double average = 0.0;
    sampleCount = 0;
    const auto exitLoop = [&] {
        CpuUsageRecorder recorder(average, ReadTestCpuUsage);
        REQUIRE(WaitFor([] { return sampleCount.load() != 0; }));
        throw std::runtime_error("test loop exit before Stop()");
    };
    CHECK_THROWS_AS(exitLoop(), std::runtime_error);
    const auto stoppedSamples = sampleCount.load();
    std::this_thread::sleep_for(35ms);
    CHECK(sampleCount.load() == stoppedSamples);
}

TEST_CASE("COM owns one pair for both S_OK and S_FALSE")
{
    for (const std::int32_t result : {0, 1})
    {
        Audio::ComInitialization com;
        int initialized = 0;
        int released = 0;
        const auto initialize = [&] { ++initialized; return result; };
        const auto release = [&] { ++released; };
        REQUIRE(com.Acquire(initialize));
        CHECK(com.Acquire(initialize));
        CHECK(initialized == 1);
        CHECK(com.Release(release));
        CHECK_FALSE(com.Release(release));
        CHECK(released == 1);
    }
}

TEST_CASE("Failed COM initialization does not uninitialize the ambient apartment and can retry")
{
    constexpr std::int32_t ChangedMode = -2147417850; // RPC_E_CHANGED_MODE
    constexpr std::int32_t Failed = -2147467259;      // E_FAIL
    for (const auto failure : {ChangedMode, Failed})
    {
        Audio::ComInitialization com;
        int released = 0;
        const auto release = [&] { ++released; };
        CHECK_FALSE(com.Acquire([=] { return failure; }));
        CHECK_FALSE(com.Release(release));
        CHECK(released == 0);
        REQUIRE(com.Acquire([] { return 0; }));
        CHECK(com.Release(release));
        CHECK(released == 1);
    }
}

TEST_CASE("A different thread cannot consume the COM owner's pair")
{
    Audio::ComInitialization com;
    REQUIRE(com.Acquire([] { return 1; }));
    bool foreignAcquire = true;
    bool foreignRelease = true;
    int foreignCalls = 0;
    std::thread foreign([&] {
        foreignAcquire = com.Acquire([&] { ++foreignCalls; return 0; });
        foreignRelease = com.Release([&] { ++foreignCalls; });
    });
    foreign.join();
    CHECK_FALSE(foreignAcquire);
    CHECK_FALSE(foreignRelease);
    CHECK(foreignCalls == 0);
    CHECK(com.Release([] {}));
}

TEST_CASE("An uncommitted loading pass restores the original world and can retry")
{
    using Scenes::Loading::LoadingSceneAttempt;
    bool initialized = false;
    int world = 30;
    constexpr int Pending = 9999999;
    {
        LoadingSceneAttempt failedLoad(initialized, world, Pending);
        REQUIRE(static_cast<bool>(failedLoad));
        CHECK(initialized);
        CHECK(world == Pending);
    }
    CHECK_FALSE(initialized);
    CHECK(world == 30);
    {
        LoadingSceneAttempt successfulRetry(initialized, world, Pending);
        REQUIRE(static_cast<bool>(successfulRetry));
        successfulRetry.Commit();
    }
    CHECK(initialized);
    CHECK(world == Pending);
}

TEST_CASE("Nested loading observes the active attempt, and construction exceptions allow retry")
{
    using Scenes::Loading::LoadingSceneAttempt;
    bool initialized = false;
    int world = 12;
    constexpr int Pending = 9999999;
    const auto failDuringConstruction = [&] {
        LoadingSceneAttempt outer(initialized, world, Pending);
        REQUIRE(static_cast<bool>(outer));
        {
            LoadingSceneAttempt nested(initialized, world, Pending + 1);
            CHECK_FALSE(static_cast<bool>(nested));
        }
        CHECK(initialized);
        CHECK(world == Pending);
        throw std::runtime_error("test artwork construction failure");
    };
    CHECK_THROWS_AS(failDuringConstruction(), std::runtime_error);
    CHECK_FALSE(initialized);
    CHECK(world == 12);
    const LoadingSceneAttempt retry(initialized, world, Pending);
    CHECK(static_cast<bool>(retry));
}
