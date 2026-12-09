// Only the main loop drains. Closing a session wakes producers and invalidates queued deliveries.
#include "Network/QueuedPacketCallbacks.h"

#include <atomic>
#include <limits>

namespace Network
{
struct QueuedPacketCallbacks::Session
{
    std::int32_t handle;
    Processor process;
    std::atomic<bool> active{true};
    Session(std::int32_t value, Processor callback) : handle(value), process(callback) {}
};

QueuedPacketCallbacks& QueuedPacketCallbacks::Instance()
{
    // Native callbacks may finish during static teardown.
    static auto* queue = new QueuedPacketCallbacks;
    return *queue;
}

QueuedPacketCallbacks::SessionPtr QueuedPacketCallbacks::Open(std::int32_t handle, Processor process)
{
    return handle > 0 && process ? std::make_shared<Session>(handle, process) : nullptr;
}

void QueuedPacketCallbacks::Close(const SessionPtr& session)
{
    {
        // Serialize the predicate transition with wait() to prevent a lost close wakeup.
        std::lock_guard lock(m_mutex);
        if (session)
            session->active.store(false, std::memory_order_release);
    }
    m_space.notify_all();
}

void QueuedPacketCallbacks::Push(const SessionPtr& session, const std::uint8_t* data, std::int32_t size)
{
    if (!session || !data || size <= 0 || size > std::numeric_limits<std::uint16_t>::max())
        return;
    const auto bytes = static_cast<std::size_t>(size);
    std::unique_lock lock(m_mutex);
    m_space.wait(lock, [&] {
        return !session->active.load(std::memory_order_acquire)
            || (m_packets.size() < Capacity && m_bytes + bytes <= ByteLimit);
    });
    if (!session->active.load(std::memory_order_acquire))
        return;
    m_packets.push_back({session, std::vector<std::uint8_t>(data, data + bytes)});
    m_bytes += bytes;
}

std::size_t QueuedPacketCallbacks::Drain(std::size_t limit, std::chrono::microseconds budget)
{
    if (!limit || budget <= std::chrono::microseconds::zero())
        return 0;
    const auto deadline = std::chrono::steady_clock::now() + budget;
    std::size_t count = 0;
    while (count < limit && std::chrono::steady_clock::now() < deadline)
    {
        Packet packet;
        {
            std::lock_guard lock(m_mutex);
            if (m_packets.empty())
                break;
            packet = std::move(m_packets.front());
            m_packets.pop_front();
            m_bytes -= packet.bytes.size();
        }
        m_space.notify_all();
        if (packet.session->active.load(std::memory_order_acquire))
            packet.session->process(packet.session->handle, packet.bytes.data(),
                                    static_cast<std::int32_t>(packet.bytes.size()));
        ++count;
    }
    return count;
}
}
