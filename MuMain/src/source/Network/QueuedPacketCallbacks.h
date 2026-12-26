// Transfers non-game connection callbacks to the main loop without retaining Connection pointers.
#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>

namespace Network
{
class QueuedPacketCallbacks
{
public:
    using Processor = void (*)(std::int32_t, const std::uint8_t*, std::int32_t);
    struct Session;
    using SessionPtr = std::shared_ptr<Session>;
    static constexpr std::size_t Capacity = 256;
    static constexpr std::size_t ByteLimit = 2u * 1024u * 1024u;

    static QueuedPacketCallbacks& Instance();
    SessionPtr Open(std::int32_t handle, Processor process);
    // Remote half-close stops new pushes and wakes producers while letting queued packets drain.
    void HalfClose(const SessionPtr& session);
    void Close(const SessionPtr& session);
    bool HasPending(const SessionPtr& session);
    void Push(const SessionPtr& session, const std::uint8_t* data, std::int32_t size);
    // A delivery that has already started is not preempted by Close.
    std::size_t Drain(std::size_t limit = 128,
                      std::chrono::microseconds budget = std::chrono::microseconds{750});

private:
    struct Packet
    {
        SessionPtr session;
        std::vector<std::uint8_t> bytes;
    };
    std::mutex m_mutex;
    std::condition_variable m_space;
    std::deque<Packet> m_packets;
    std::size_t m_bytes = 0;
};
}
