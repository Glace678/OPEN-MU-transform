// Samples on an owned thread and publishes the independently synchronized debug overlay value.
#include "CpuUsageRecorder.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <mutex>

namespace Core::Platform
{
namespace
{
constexpr std::size_t WindowSamples = 60;
constexpr auto SampleInterval = std::chrono::milliseconds(16);
constexpr auto PublishInterval = std::chrono::milliseconds(250);

#if !defined(__cpp_lib_atomic_ref)
// Older mobile C++ libraries lack atomic_ref. Only debug overlay reads and 250 ms publications use this lock.
std::mutex snapshotMutex;
#endif

void PublishAverage(double& average, double value)
{
#if defined(__cpp_lib_atomic_ref)
    std::atomic_ref<double>(average).store(value, std::memory_order_relaxed);
#else
    const std::lock_guard lock(snapshotMutex);
    average = value;
#endif
}
}

double ReadCpuUsageAverage(double& average)
{
#if defined(__cpp_lib_atomic_ref)
    return std::atomic_ref<double>(average).load(std::memory_order_relaxed);
#else
    const std::lock_guard lock(snapshotMutex);
    return average;
#endif
}

CpuUsageRecorder::CpuUsageRecorder(double& average, ReadSample read)
    : worker_(&CpuUsageRecorder::Record, this, std::ref(average), read)
{
}

CpuUsageRecorder::~CpuUsageRecorder()
{
    Stop();
}

void CpuUsageRecorder::Stop()
{
    stop_.store(true, std::memory_order_release);
    if (worker_.joinable())
        worker_.join();
}

void CpuUsageRecorder::Record(double& average, ReadSample read)
{
    std::array<double, WindowSamples> window{};
    std::size_t nextSample = 0;
    std::size_t filled = 0;
    double sum = 0.0;
    auto lastPublish = std::chrono::steady_clock::now();
    while (!stop_.load(std::memory_order_acquire))
    {
        const double usage = std::max(0.0, std::min(100.0, read()));
        sum -= window[nextSample];
        sum += usage;
        window[nextSample] = usage;
        nextSample = (nextSample + 1) % window.size();
        filled = std::min(filled + 1, window.size());

        const auto now = std::chrono::steady_clock::now();
        if (now - lastPublish >= PublishInterval)
        {
            PublishAverage(average, sum / static_cast<double>(filled));
            lastPublish = now;
        }
        std::this_thread::sleep_for(SampleInterval);
    }
}
}
