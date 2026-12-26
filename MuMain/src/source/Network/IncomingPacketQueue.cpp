// 在 NativeAOT 回调线程与游戏主线程之间转交入站包。
// Push 受数量与字节上限约束；小包复用槽，大包独占缓冲。
// DrainTo 预留一批槽，调用处理器期间不持有生产者锁。
// 槽在消费者完成读取前不可覆盖；异常也要归还保留容量。
// Open/Close 用会话句柄隔离重连前后的入站队列。
#include "Network/IncomingPacketQueue.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <limits>

namespace Network
{
enum class IncomingSessionState : std::uint8_t
{
    Open,
    HalfClosed,
    Closed,
};

struct IncomingPacketQueue::Session
{
    struct Slot
    {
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
            if (largeCapacity > MaxRetainedLargeBytes)
            {
                large.reset();
                largeCapacity = 0;
            }
            usesLarge = false;
            size = 0;
        }
    };

    explicit Session(std::int32_t h) : handle(h) {}
    const std::int32_t                handle;
    std::atomic<IncomingSessionState> state{IncomingSessionState::Open};
    std::array<Slot, Capacity>        slots;
    std::size_t                       head = 0, count = 0, bytes = 0;
    bool                              draining = false;
};

IncomingPacketQueue& IncomingPacketQueue::Instance()
{
    // Native callbacks can still finish during process teardown.
    static auto* instance = new IncomingPacketQueue;
    return *instance;
}

void IncomingPacketQueue::Open(std::int32_t handle)
{
    auto next = std::make_shared<Session>(handle);
    bool shouldNotify = false;
    {
        std::lock_guard lock(m_mutex);
        m_current.swap(next);
        if (next)
            next->state.store(IncomingSessionState::Closed, std::memory_order_release);
        shouldNotify = m_waitingProducers > 0;
    }
    if (shouldNotify)
        m_space.notify_all();
}

void IncomingPacketQueue::HalfClose(std::int32_t handle)
{
    std::shared_ptr<Session> drained;
    bool                     shouldNotify = false;
    {
        std::lock_guard lock(m_mutex);
        if (!m_current || m_current->handle != handle)
            return;
        if (m_current->count == 0 && !m_current->draining)
        {
            drained.swap(m_current);
            drained->state.store(IncomingSessionState::Closed, std::memory_order_release);
        }
        else if (m_current->state.load(std::memory_order_relaxed) == IncomingSessionState::Open)
        {
            m_current->state.store(IncomingSessionState::HalfClosed, std::memory_order_release);
        }
        shouldNotify = m_waitingProducers > 0;
    }
    if (shouldNotify)
        m_space.notify_all();
}

void IncomingPacketQueue::Close(std::int32_t handle)
{
    std::shared_ptr<Session> old;
    bool                     shouldNotify = false;
    {
        std::lock_guard lock(m_mutex);
        if (!m_current || m_current->handle != handle)
            return;
        old.swap(m_current);
        old->state.store(IncomingSessionState::Closed, std::memory_order_release);
        shouldNotify = m_waitingProducers > 0;
    }
    if (shouldNotify)
        m_space.notify_all();
}

bool IncomingPacketQueue::HasPending(std::int32_t handle)
{
    std::lock_guard lock(m_mutex);
    return m_current && m_current->handle == handle && (m_current->count > 0 || m_current->draining);
}

void IncomingPacketQueue::Push(std::int32_t handle, const std::uint8_t* data, std::int32_t size)
{
    if (!data || size <= 0 || size > std::numeric_limits<std::uint16_t>::max())
        return;

    std::unique_lock lock(m_mutex);
    const auto       bytes = static_cast<std::size_t>(size);
    const auto canPush = [&] {
        return !m_current || m_current->handle != handle ||
               m_current->state.load(std::memory_order_acquire) != IncomingSessionState::Open ||
               (m_current->count < Capacity && m_current->bytes + bytes <= ByteLimit);
    };
    if (!canPush())
    {
        ++m_waitingProducers;
        m_space.wait(lock, canPush);
        --m_waitingProducers;
    }
    if (!m_current || m_current->handle != handle ||
        m_current->state.load(std::memory_order_acquire) != IncomingSessionState::Open)
        return;

    auto&      session = *m_current;
    const auto tail = (session.head + session.count) % Capacity;
    auto&      slot = session.slots[tail];
    auto*      destination = slot.PrepareFor(bytes);
    std::memcpy(destination, data, bytes);
    slot.size = size;
    session.bytes += bytes;
    ++session.count;
}

void IncomingPacketQueue::ReleaseDrainedSlots(const std::shared_ptr<Session>& current, std::size_t& releaseHead,
                                              std::size_t& pendingUsed, std::size_t& pendingBytes, bool finishDraining)
{
    if (pendingUsed == 0 && !finishDraining)
        return;
    for (std::size_t i = 0; i < pendingUsed; ++i)
        current->slots[(releaseHead + i) % Capacity].Release();

    bool                     shouldNotify = false;
    std::shared_ptr<Session> retired;
    {
        std::lock_guard lock(m_mutex);
        current->head = (releaseHead + pendingUsed) % Capacity;
        current->count -= pendingUsed;
        current->bytes -= pendingBytes;
        if (finishDraining)
        {
            current->draining = false;
            const bool halfClosedEmpty =
                current->state.load(std::memory_order_acquire) == IncomingSessionState::HalfClosed &&
                current->count == 0;
            if (halfClosedEmpty)
            {
                current->state.store(IncomingSessionState::Closed, std::memory_order_release);
                if (m_current == current)
                    retired.swap(m_current);
            }
        }
        shouldNotify = m_waitingProducers > 0;
    }
    releaseHead = (releaseHead + pendingUsed) % Capacity;
    pendingUsed = 0;
    pendingBytes = 0;
    if (shouldNotify)
        m_space.notify_all();
}

std::size_t IncomingPacketQueue::DrainTo(Processor process, std::size_t limit, std::chrono::microseconds budget)
{
    if (!process || !limit || budget <= std::chrono::microseconds::zero())
        return 0;
    std::shared_ptr<Session> current;
    std::size_t              available = 0, head = 0;
    {
        std::lock_guard lock(m_mutex);
        if (!m_current || m_current->count == 0 || m_current->draining)
            return 0;
        current = m_current;
        current->draining = true;
        available = std::min(limit, current->count);
        head = current->head;
    }

    std::size_t        totalUsed = 0, pendingUsed = 0, pendingBytes = 0, releaseHead = head;
    constexpr auto     shortBudget = std::chrono::microseconds(250);
    constexpr unsigned clockSampleMask = 7u;
    const bool         sampleEveryPacket = budget < shortBudget;
    const auto         deadline = std::chrono::steady_clock::now() + budget;
    try
    {
        while (totalUsed < available && current->state.load(std::memory_order_acquire) != IncomingSessionState::Closed)
        {
            const auto& slot = current->slots[(head + totalUsed) % Capacity];
            ++totalUsed;
            ++pendingUsed;
            pendingBytes += static_cast<std::size_t>(slot.size);
            process(slot.Data(), slot.size);

            if (pendingUsed >= ReleaseSubBatch)
                ReleaseDrainedSlots(current, releaseHead, pendingUsed, pendingBytes, false);

            const bool shouldReadClock = sampleEveryPacket || (totalUsed & clockSampleMask) == 0;
            if (shouldReadClock && std::chrono::steady_clock::now() >= deadline)
                break;
        }
    }
    catch (...)
    {
        ReleaseDrainedSlots(current, releaseHead, pendingUsed, pendingBytes, true);
        throw;
    }
    ReleaseDrainedSlots(current, releaseHead, pendingUsed, pendingBytes, true);
    return totalUsed;
}
}
