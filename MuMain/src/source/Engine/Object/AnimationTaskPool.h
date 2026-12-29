#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>
#include <thread>
#include <vector>

class CHARACTER;

/**
 * @brief Reusable flat-buffer task pool for parallel skeletal animation.
 *
 * The main thread copies active CHARACTER* pointers into a reusable batch buffer,
 * advances the batch generation under m_cvMutex, and wakes worker threads.
 * Workers claim fixed-size chunks with an atomic counter without per-frame heap
 * allocations or steal-loop spinning.
 */
class AnimationTaskPool
{
public:
    static AnimationTaskPool& Instance();

    /**
     * @brief Initializes the worker thread pool.
     * @param threadCount Number of worker threads (0 = auto-calculate based on cores)
     */
    void Initialize(size_t threadCount = 0);

    /**
     * @brief Shuts down all worker threads cleanly and unblocks any thread in Wait().
     */
    void Shutdown();

    /**
     * @brief Non-blocking dispatch of character animation chunks using a reusable flat buffer.
     */
    void DispatchCharacters(std::span<CHARACTER* const> activeChars);

    /**
     * @brief Hard synchronization barrier blocking until all dispatched chunks finish or Shutdown runs.
     */
    void Wait();

    /**
     * @brief Returns number of active worker threads.
     */
    size_t GetWorkerCount() const { return m_workerCount.load(std::memory_order_acquire); }

private:
    static constexpr size_t kChunkSize = 5;

    AnimationTaskPool() = default;
    ~AnimationTaskPool() { Shutdown(); }

    AnimationTaskPool(const AnimationTaskPool&)            = delete;
    AnimationTaskPool& operator=(const AnimationTaskPool&) = delete;

    void        WorkerLoop();
    void        DrainBatchChunks(CHARACTER* const* chars, size_t charCount, size_t chunkCount, size_t firstChunkIndex);
    static void ProcessChunk(CHARACTER* const* chars, size_t charCount, size_t chunkIndex);

    std::vector<std::thread> m_workers;
    std::vector<CHARACTER*>  m_batchChars;

    size_t              m_batchChunkCount{0};
    uint64_t            m_batchGeneration{0};
    std::atomic<size_t> m_nextChunkIndex{0};
    std::atomic<size_t> m_remainingChunks{0};
    std::atomic<size_t> m_workerCount{0};
    std::atomic<bool>   m_running{false};
    bool                m_shuttingDown{false};

    std::mutex              m_cvMutex;
    std::condition_variable m_workerCV;
    std::condition_variable m_waiterCV;
};
