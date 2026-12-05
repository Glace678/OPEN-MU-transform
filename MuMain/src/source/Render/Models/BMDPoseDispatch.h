// 职责：为同一帧的骨骼工作分配常驻线程与参与运算的提交线程。
// 入口：Dispatch::Run，提交者等待所有工作线程完成。
// 上游：场景骨骼求值与角色批处理。
// 下游：作业回调，以固定批次消耗原子工作游标。
// 不变量：每次只允许一个提交者；禁止在收齐前改动源对象。
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <system_error>
#include <thread>

namespace Render::Skeletal::Pose
{
// One submitting thread. Workers persist across frames. The submitter
// participates and waits at this boundary so the next gameplay pass cannot
// mutate a character/model while the workers read it.
class Dispatch
{
public:
    using Job = void (*)(void*, std::size_t);

    Dispatch()
    {
        const auto hardwareThreads = std::thread::hardware_concurrency();
        if (hardwareThreads <= 1)
            return;
        const auto desired = std::min<std::size_t>(hardwareThreads - 1, m_workers.size());
        for (; m_workerCount < desired; ++m_workerCount)
        {
            try
            {
                m_workers[m_workerCount] = std::thread([this] { WorkerLoop(); });
            }
            catch (const std::system_error&)
            {
                break;  // CPU affinity/quota/thread-limit: the available lanes are still safe
            }
        }
    }

    ~Dispatch()
    {
        {
            const std::lock_guard lock(m_mutex);
            m_stop = true;
        }
        m_start.notify_all();
        for (std::size_t i = 0; i < m_workerCount; ++i)
            m_workers[i].join();
    }

    [[nodiscard]] bool Run(void* input, std::size_t size, Job job)
    {
        if (m_workerCount == 0 || size == 0)
            return false;

        {
            const std::lock_guard lock(m_mutex);
            m_input = input;
            m_size = size;
            m_job = job;
            m_doneCount = 0;
            m_next.store(0, std::memory_order_relaxed);
            ++m_generation;
        }
        m_start.notify_all();
        RunChunks();
        std::unique_lock lock(m_mutex);
        m_done.wait(lock, [this] { return m_doneCount == m_workerCount; });
        return true;
    }

private:
    void RunChunks()
    {
        constexpr std::size_t kChunkSize = 4;
        while (true)
        {
            const auto first = m_next.fetch_add(kChunkSize, std::memory_order_relaxed);
            if (first >= m_size)
                return;

            const auto end = std::min(m_size, first + kChunkSize);
            for (auto index = first; index < end; ++index)
                m_job(m_input, index);
        }
    }

    void WorkerLoop()
    {
        std::size_t generation = 0;
        std::unique_lock lock(m_mutex);
        while (true)
        {
            m_start.wait(lock, [this, generation] { return m_stop || generation != m_generation; });
            if (m_stop)
                return;
            generation = m_generation;
            lock.unlock();
            RunChunks();
            lock.lock();
            if (++m_doneCount == m_workerCount)
                m_done.notify_one();
        }
    }

    static constexpr std::size_t kMaxWorkers = 3;
    std::array<std::thread, kMaxWorkers> m_workers;
    std::mutex m_mutex;
    std::condition_variable m_start;
    std::condition_variable m_done;
    std::size_t m_workerCount = 0;
    std::size_t m_generation = 0;
    std::size_t m_doneCount = 0;
    std::atomic<std::size_t> m_next{};
    bool m_stop = false;
    void* m_input = nullptr;
    std::size_t m_size = 0;
    Job m_job = nullptr;
};
}
