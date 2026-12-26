#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>

namespace Network
{
// One ordered stream per game connection. The producing thread may wait for
// space, but never holds the native connection registry lock while doing so.
// A borrowed managed span is copied exactly once to a slot owned by the inbox.
class IncomingPacketQueue
{
public:
    using Processor = void (*)(const std::uint8_t*, std::int32_t);
    static constexpr std::size_t Capacity = 1024;
    static constexpr std::size_t ByteLimit = 2u * 1024u * 1024u;
    static constexpr std::size_t InlineBytes = 128;
    static constexpr std::size_t MaxRetainedLargeBytes = 4096;
    static constexpr std::size_t ReleaseSubBatch = 16;

    static IncomingPacketQueue& Instance();

    // Open and close are lifecycle operations. A late close cannot invalidate
    // a newer handle, and replacing a session wakes producers of the old one.
    // HalfClose stops new pushes on remote disconnect while letting queued packets drain.
    void Open(std::int32_t handle);
    void HalfClose(std::int32_t handle);
    void Close(std::int32_t handle);
    bool HasPending(std::int32_t handle);
    void Push(std::int32_t handle, const std::uint8_t* data, std::int32_t size);

    // Only the main loop consumes. Processors are synchronous and may close
    // or replace their own session. A handler already running is not preempted.
    std::size_t DrainTo(Processor process, std::size_t limit = 128,
                        std::chrono::microseconds budget = std::chrono::microseconds{750});

private:
    struct Session;
    void ReleaseDrainedSlots(const std::shared_ptr<Session>& current, std::size_t& releaseHead,
                             std::size_t& pendingUsed, std::size_t& pendingBytes, bool finishDraining);

    std::mutex               m_mutex;
    std::condition_variable  m_space;
    std::shared_ptr<Session> m_current;
    std::size_t              m_waitingProducers = 0;
};
}
