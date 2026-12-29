#include "stdafx.h"
#include "AnimationTaskPool.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include <algorithm>
#include <cstring>

namespace
{
size_t ResolveWorkerCount(size_t requestedThreads)
{
    if (requestedThreads != 0)
        return std::max<size_t>(2u, static_cast<unsigned int>(requestedThreads));

    const unsigned int hardwareCores = std::thread::hardware_concurrency();
    const unsigned int halfCores     = hardwareCores / 2;
    if (halfCores > 1)
        return std::max<size_t>(2u, halfCores - 1);
    return 2u;
}
} // namespace

AnimationTaskPool& AnimationTaskPool::Instance()
{
    static AnimationTaskPool instance;
    return instance;
}

void AnimationTaskPool::Initialize(size_t threadCount)
{
    std::unique_lock<std::mutex> lock(m_cvMutex);
    m_waiterCV.wait(lock, [this]() { return !m_shuttingDown; });
    if (m_running.load(std::memory_order_relaxed))
        return;

    const size_t resolvedWorkers = ResolveWorkerCount(threadCount);
    m_batchChars.clear();
    m_batchChunkCount = 0;
    m_batchGeneration = 0;
    m_nextChunkIndex.store(0, std::memory_order_relaxed);
    m_remainingChunks.store(0, std::memory_order_relaxed);
    m_workerCount.store(resolvedWorkers, std::memory_order_release);
    m_running.store(true, std::memory_order_release);

    m_workers.reserve(resolvedWorkers);
    for (size_t i = 0; i < resolvedWorkers; ++i)
    {
        m_workers.emplace_back(&AnimationTaskPool::WorkerLoop, this);
    }
}

void AnimationTaskPool::Shutdown()
{
    std::vector<std::thread> workersToJoin;
    {
        std::unique_lock<std::mutex> lock(m_cvMutex);
        m_waiterCV.wait(lock, [this]() { return !m_shuttingDown; });
        if (!m_running.load(std::memory_order_relaxed) && m_workers.empty())
            return;

        m_running.store(false, std::memory_order_release);
        m_shuttingDown = true;
        workersToJoin.swap(m_workers);
    }

    m_workerCV.notify_all();
    m_waiterCV.notify_all();

    for (std::thread& worker : workersToJoin)
    {
        if (worker.joinable())
        {
            worker.join();
        }
    }

    {
        std::lock_guard<std::mutex> lock(m_cvMutex);
        m_batchChars.clear();
        m_batchChunkCount = 0;
        m_nextChunkIndex.store(0, std::memory_order_relaxed);
        m_remainingChunks.store(0, std::memory_order_release);
        m_workerCount.store(0, std::memory_order_release);
        m_shuttingDown = false;
    }
    m_waiterCV.notify_all();
}

void AnimationTaskPool::ProcessChunk(CHARACTER* const* chars, size_t charCount, size_t chunkIndex)
{
    const size_t startIdx = chunkIndex * kChunkSize;
    const size_t endIdx   = std::min(startIdx + kChunkSize, charCount);
    for (size_t i = startIdx; i < endIdx; ++i)
    {
        CHARACTER* c = chars[i];
        if (!c)
            continue;
        OBJECT* o = &c->Object;
        if (!o->Live || !o->Visible || !o->BoneTransform || o->Type < 0 || o->Type >= MAX_MODELS)
            continue;

        BMD* model = &Models[o->Type];
        if (!model || model->NumBones <= 0)
            continue;

        model->Animation(o->BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                         o->HeadAngle, false, false, nullptr, o->CurrentAction);
        o->EnableBoneMatrix = true;
    }
}

void AnimationTaskPool::DrainBatchChunks(CHARACTER* const* chars, size_t charCount, size_t chunkCount,
                                         size_t firstChunkIndex)
{
    size_t chunkIndex = firstChunkIndex;
    while (true)
    {
        ProcessChunk(chars, charCount, chunkIndex);

        // Claim the next chunk before decrementing m_remainingChunks so the batch
        // cannot complete and let DispatchCharacters overwrite m_batchChars mid-claim.
        const bool   keepRunning   = m_running.load(std::memory_order_acquire);
        const size_t nextChunk     = keepRunning ? m_nextChunkIndex.fetch_add(1, std::memory_order_relaxed) : chunkCount;
        const size_t prevRemaining = m_remainingChunks.fetch_sub(1, std::memory_order_acq_rel);
        if (prevRemaining == 1)
        {
            std::lock_guard<std::mutex> notifyLock(m_cvMutex);
            m_waiterCV.notify_all();
        }

        if (nextChunk >= chunkCount)
            break;

        chunkIndex = nextChunk;
    }
}

void AnimationTaskPool::WorkerLoop()
{
    uint64_t lastGeneration = 0;
    while (true)
    {
        CHARACTER* const* chars      = nullptr;
        size_t            charCount  = 0;
        size_t            chunkCount = 0;
        size_t            firstChunk = 0;

        {
            std::unique_lock<std::mutex> lock(m_cvMutex);
            m_workerCV.wait(lock, [this, lastGeneration]() {
                return !m_running.load(std::memory_order_relaxed) || m_batchGeneration != lastGeneration;
            });
            if (!m_running.load(std::memory_order_relaxed))
                break;

            lastGeneration = m_batchGeneration;
            chunkCount     = m_batchChunkCount;
            firstChunk     = m_nextChunkIndex.fetch_add(1, std::memory_order_relaxed);
            if (firstChunk >= chunkCount)
                continue;

            chars     = m_batchChars.data();
            charCount = m_batchChars.size();
        }

        DrainBatchChunks(chars, charCount, chunkCount, firstChunk);
    }
}

void AnimationTaskPool::DispatchCharacters(std::span<CHARACTER* const> activeChars)
{
    if (activeChars.empty())
        return;

    std::unique_lock<std::mutex> lock(m_cvMutex);
    m_waiterCV.wait(lock, [this]() {
        return !m_running.load(std::memory_order_acquire) || m_remainingChunks.load(std::memory_order_acquire) == 0;
    });
    if (!m_running.load(std::memory_order_relaxed) || m_workerCount.load(std::memory_order_relaxed) == 0)
        return;

    m_batchChars.resize(activeChars.size());
    std::memcpy(m_batchChars.data(), activeChars.data(), activeChars.size() * sizeof(CHARACTER*));

    m_batchChunkCount = (m_batchChars.size() + kChunkSize - 1) / kChunkSize;
    m_nextChunkIndex.store(0, std::memory_order_relaxed);
    m_remainingChunks.store(m_batchChunkCount, std::memory_order_release);
    ++m_batchGeneration;

    lock.unlock();
    m_workerCV.notify_all();
}

void AnimationTaskPool::Wait()
{
    if (m_remainingChunks.load(std::memory_order_acquire) == 0)
        return;

    std::unique_lock<std::mutex> lock(m_cvMutex);
    m_waiterCV.wait(lock, [this]() {
        return !m_running.load(std::memory_order_acquire) || m_remainingChunks.load(std::memory_order_acquire) == 0;
    });
}
