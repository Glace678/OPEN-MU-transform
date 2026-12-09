// Process CPU overlay sampler. Only the recorder and its snapshot reader share the legacy double.
// The control thread owns Stop(); the sampled platform API and storage must outlive the recorder.
#pragma once

#include <atomic>
#include <cstddef>
#include <thread>

namespace Core::Platform
{
#if defined(__cpp_lib_atomic_ref)
inline constexpr std::size_t CpuAverageAlignment = std::atomic_ref<double>::required_alignment;
#else
inline constexpr std::size_t CpuAverageAlignment = alignof(double);
#endif

[[nodiscard]] double ReadCpuUsageAverage(double& average);

class CpuUsageRecorder
{
public:
    using ReadSample = double (*)();

    CpuUsageRecorder(double& average, ReadSample read);
    ~CpuUsageRecorder();
    CpuUsageRecorder(const CpuUsageRecorder&) = delete;
    CpuUsageRecorder& operator=(const CpuUsageRecorder&) = delete;

    void Stop();

private:
    void Record(double& average, ReadSample read);

    std::atomic<bool> stop_{false};
    std::thread worker_;
};
}
