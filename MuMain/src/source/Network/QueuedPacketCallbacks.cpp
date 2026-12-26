// Only the main loop drains. Closing a session wakes producers and invalidates queued deliveries.
#include "Network/QueuedPacketCallbacks.h"

#include <algorithm>
#include <atomic>
#include <cstring>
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
    std::int32_t                      handle;
    Processor                         process;
    std::atomic<CallbackSessionState> state{CallbackSessionState::Open};
    std::size_t                       pendingPackets = 0;
    Session(std::int32_t value, Processor callback) : handle(value), process(callback) {}
};

struct QueuedPacketCallbacks::Slot
{
    SessionPtr                            session;
    std::array<std::uint8_t, InlineBytes> small{};
    std::unique_ptr<std::uint8_t[]>       large;
    std::size_t                           largeCapacity = 0;
    std::int32_t                          size = 0;
    bool                                  usesLarge = false;

    const std::uint8_t* Data() const { return usesLarge ? large.get() : small.data(); }

    std::uint8_t* PrepareFor(std::size_t bytes)
    {
        if (bytes <= InlineBytes)
        {
            usesLarge = false;
            return small.data();
        }
        if (bytes > largeCapacity)
        {
            large = std::make_unique_for_overwrite<std::uint8_t[]>(bytes);
            largeCapacity = bytes;
        }
        usesLarge = true;
        return large.get();
    }

    void Release()
    {
        session.reset();
        if (largeCapacity > MaxRetainedLargeBytes)
        {
            large.reset();
            largeCapacity = 0;
        }
        usesLarge = false;
        size = 0;
    }
};

QueuedPacketCallbacks::QueuedPacketCallbacks() : m_slots(std::make_unique<std::array<Slot, Capacity>>()) {}

QueuedPacketCallbacks::~QueuedPacketCallbacks() = default;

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
    bool shouldNotify = false;
    {
        // Serialize the predicate transition with wait() to prevent a lost wakeup.
        std::lock_guard lock(m_mutex);
        if (session && session->state.load(std::memory_order_relaxed) == CallbackSessionState::Open)
        {
            const auto nextState = session->pendingPackets == 0
                ? CallbackSessionState::Closed
                : CallbackSessionState::HalfClosed;
            session->state.store(nextState, std::memory_order_release);
        }
        shouldNotify = m_waitingProducers > 0;
    }
    if (shouldNotify)
        m_space.notify_all();
}

void QueuedPacketCallbacks::Close(const SessionPtr& session)
{
    bool shouldNotify = false;
    {
        // Serialize the predicate transition with wait() to prevent a lost close wakeup.
        std::lock_guard lock(m_mutex);
        if (session)
            session->state.store(CallbackSessionState::Closed, std::memory_order_release);
        shouldNotify = m_waitingProducers > 0;
    }
    if (shouldNotify)
        m_space.notify_all();
}

bool QueuedPacketCallbacks::HasPending(const SessionPtr& session)
{
    if (!session)
        return false;
    std::lock_guard lock(m_mutex);
    if (session->state.load(std::memory_order_acquire) == CallbackSessionState::Closed)
        return false;
    return session->pendingPackets > 0;
}

void QueuedPacketCallbacks::Push(const SessionPtr& session, const std::uint8_t* data, std::int32_t size)
{
    if (!session || !data || size <= 0 || size > std::numeric_limits<std::uint16_t>::max())
        return;

    const auto       bytes = static_cast<std::size_t>(size);
    std::unique_lock lock(m_mutex);
    const auto       canPush = [&] {
        return session->state.load(std::memory_order_acquire) != CallbackSessionState::Open ||
               (m_count < Capacity && m_bytes + bytes <= ByteLimit);
    };
    if (!canPush())
    {
        ++m_waitingProducers;
        m_space.wait(lock, canPush);
        --m_waitingProducers;
    }
    if (session->state.load(std::memory_order_acquire) != CallbackSessionState::Open)
        return;

    const auto tail = (m_head + m_count) % Capacity;
    auto&      slot = (*m_slots)[tail];
    auto*      destination = slot.PrepareFor(bytes);
    std::memcpy(destination, data, bytes);
    slot.session = session;
    slot.size = size;
    m_bytes += bytes;
    ++m_count;
    ++session->pendingPackets;
}

void QueuedPacketCallbacks::ReleaseDrainedSlots(std::size_t& releaseHead, std::size_t& pendingUsed,
                                                std::size_t& pendingBytes, bool finishDraining)
{
    if (pendingUsed == 0 && !finishDraining)
        return;

    std::array<SessionPtr, ReleaseSubBatch> releasedSessions{};
    for (std::size_t i = 0; i < pendingUsed; ++i)
    {
        auto& slot = (*m_slots)[(releaseHead + i) % Capacity];
        releasedSessions[i] = std::move(slot.session);
        slot.Release();
    }

    bool shouldNotify = false;
    {
        std::lock_guard lock(m_mutex);
        for (std::size_t i = 0; i < pendingUsed; ++i)
        {
            const auto& session = releasedSessions[i];
            if (!session)
                continue;
            --session->pendingPackets;
            const bool halfClosedEmpty =
                session->state.load(std::memory_order_acquire) == CallbackSessionState::HalfClosed &&
                session->pendingPackets == 0;
            if (halfClosedEmpty)
                session->state.store(CallbackSessionState::Closed, std::memory_order_release);
        }
        m_head = (releaseHead + pendingUsed) % Capacity;
        m_count -= pendingUsed;
        m_bytes -= pendingBytes;
        if (finishDraining)
            m_draining = false;
        shouldNotify = m_waitingProducers > 0;
    }
    releaseHead = (releaseHead + pendingUsed) % Capacity;
    pendingUsed = 0;
    pendingBytes = 0;
    if (shouldNotify)
        m_space.notify_all();
}

std::size_t QueuedPacketCallbacks::Drain(std::size_t limit, std::chrono::microseconds budget)
{
    if (!limit || budget <= std::chrono::microseconds::zero())
        return 0;

    std::size_t available = 0, head = 0;
    {
        std::lock_guard lock(m_mutex);
        if (m_count == 0 || m_draining)
            return 0;
        m_draining = true;
        available = std::min(limit, m_count);
        head = m_head;
    }

    std::size_t        totalUsed = 0, pendingUsed = 0, pendingBytes = 0, releaseHead = head;
    constexpr auto     shortBudget = std::chrono::microseconds(250);
    constexpr unsigned clockSampleMask = 7u;
    const bool         sampleEveryPacket = budget < shortBudget;
    const auto         deadline = std::chrono::steady_clock::now() + budget;
    try
    {
        while (totalUsed < available)
        {
            const auto& slot = (*m_slots)[(head + totalUsed) % Capacity];
            ++totalUsed;
            ++pendingUsed;
            pendingBytes += static_cast<std::size_t>(slot.size);
            if (slot.session &&
                slot.session->state.load(std::memory_order_acquire) != CallbackSessionState::Closed)
                slot.session->process(slot.session->handle, slot.Data(), slot.size);

            if (pendingUsed >= ReleaseSubBatch)
                ReleaseDrainedSlots(releaseHead, pendingUsed, pendingBytes, false);

            const bool shouldReadClock = sampleEveryPacket || (totalUsed & clockSampleMask) == 0;
            if (shouldReadClock && std::chrono::steady_clock::now() >= deadline)
                break;
        }
    }
    catch (...)
    {
        ReleaseDrainedSlots(releaseHead, pendingUsed, pendingBytes, true);
        throw;
    }
    ReleaseDrainedSlots(releaseHead, pendingUsed, pendingBytes, true);
    return totalUsed;
}
}
