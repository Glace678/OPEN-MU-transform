// Only the main loop drains. Closing a session wakes producers and invalidates queued deliveries.
#include "Network/QueuedPacketCallbacks.h"

#include <atomic>
#include <limits>

namespace Network
{
enum class CallbackSessionState : std::uint8_t
{
    Open,
    HalfClosed,
    Closed,
};

struct QueuedPacketCallbacks::Session
{
    std::int32_t handle;
    Processor process;
    std::atomic<CallbackSessionState> state{CallbackSessionState::Open};
    std::size_t pendingPackets = 0;
    std::size_t inFlightDeliveries = 0;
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

void QueuedPacketCallbacks::HalfClose(const SessionPtr& session)
{
    {
        // Serialize the predicate transition with wait() to prevent a lost wakeup.
        std::lock_guard lock(m_mutex);
        if (session && session->state.load(std::memory_order_relaxed) == CallbackSessionState::Open)
            session->state.store(CallbackSessionState::HalfClosed, std::memory_order_release);
    }
    m_space.notify_all();
}

void QueuedPacketCallbacks::Close(const SessionPtr& session)
{
    {
        // Serialize the predicate transition with wait() to prevent a lost close wakeup.
        std::lock_guard lock(m_mutex);
        if (session)
            session->state.store(CallbackSessionState::Closed, std::memory_order_release);
    }
    m_space.notify_all();
}

bool QueuedPacketCallbacks::HasPending(const SessionPtr& session)
{
    if (!session)
        return false;
    std::lock_guard lock(m_mutex);
    if (session->state.load(std::memory_order_acquire) == CallbackSessionState::Closed)
        return false;
    return session->pendingPackets > 0 || session->inFlightDeliveries > 0;
}

void QueuedPacketCallbacks::Push(const SessionPtr& session, const std::uint8_t* data, std::int32_t size)
{
    if (!session || !data || size <= 0 || size > std::numeric_limits<std::uint16_t>::max())
        return;
    const auto bytes = static_cast<std::size_t>(size);
    std::unique_lock lock(m_mutex);
    m_space.wait(lock, [&] {
        return session->state.load(std::memory_order_acquire) != CallbackSessionState::Open
            || (m_packets.size() < Capacity && m_bytes + bytes <= ByteLimit);
    });
    if (session->state.load(std::memory_order_acquire) != CallbackSessionState::Open)
        return;
    m_packets.push_back({session, std::vector<std::uint8_t>(data, data + bytes)});
    m_bytes += bytes;
    ++session->pendingPackets;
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
        bool shouldDeliver = false;
        {
            std::lock_guard lock(m_mutex);
            if (m_packets.empty())
                break;
            packet = std::move(m_packets.front());
            m_packets.pop_front();
            m_bytes -= packet.bytes.size();
            --packet.session->pendingPackets;
            shouldDeliver = packet.session->state.load(std::memory_order_acquire) != CallbackSessionState::Closed;
            if (shouldDeliver)
                ++packet.session->inFlightDeliveries;
        }
        m_space.notify_all();
        if (shouldDeliver)
        {
            struct DeliveryGuard
            {
                std::mutex& mutex;
                Session& session;
                ~DeliveryGuard()
                {
                    std::lock_guard lock(mutex);
                    --session.inFlightDeliveries;
                }
            } guard{m_mutex, *packet.session};
            packet.session->process(packet.session->handle, packet.bytes.data(),
                                    static_cast<std::int32_t>(packet.bytes.size()));
        }
        ++count;
    }
    return count;
}
}
