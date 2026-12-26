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
        static constexpr std::size_t InlineBytes = 128;
        std::array<std::uint8_t, InlineBytes> small;
        std::unique_ptr<std::uint8_t[]> large;
        std::int32_t size = 0;
        const std::uint8_t* Data() const { return large ? large.get() : small.data(); }
    };

    explicit Session(std::int32_t h) : handle(h) {}
    const std::int32_t handle;
    std::atomic<IncomingSessionState> state{IncomingSessionState::Open};
    std::array<Slot, Capacity> slots;
    std::size_t head = 0, count = 0, bytes = 0;
    bool draining = false;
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
    {
        std::lock_guard lock(m_mutex);
        m_current.swap(next);
        if (next)
            next->state.store(IncomingSessionState::Closed, std::memory_order_release);
    }
    m_space.notify_all();
}

void IncomingPacketQueue::HalfClose(std::int32_t handle)
{
    std::shared_ptr<Session> drained;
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
    }
    m_space.notify_all();
}

void IncomingPacketQueue::Close(std::int32_t handle)
{
    std::shared_ptr<Session> old;
    {
        std::lock_guard lock(m_mutex);
        if (!m_current || m_current->handle != handle)
            return;
        old.swap(m_current);
        old->state.store(IncomingSessionState::Closed, std::memory_order_release);
    }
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
    const auto bytes = static_cast<std::size_t>(size);
    // Only the exceptional full path sleeps. Do not acquire/release a shared
    // ownership reference to the session for every packet in the hot path.
    m_space.wait(lock, [&] {
        return !m_current || m_current->handle != handle ||
               m_current->state.load(std::memory_order_acquire) != IncomingSessionState::Open ||
               (m_current->count < Capacity && m_current->bytes + bytes <= ByteLimit);
    });
    if (!m_current || m_current->handle != handle ||
        m_current->state.load(std::memory_order_acquire) != IncomingSessionState::Open)
        return;
    auto& session = *m_current;
    const auto tail = (session.head + session.count) % Capacity;
    auto& slot = session.slots[tail];
    if (bytes > slot.small.size())
        slot.large = std::make_unique_for_overwrite<std::uint8_t[]>(bytes);

    auto* destination = slot.large ? slot.large.get() : slot.small.data();
    std::memcpy(destination, data, bytes);
    slot.size = size;
    session.bytes += bytes;
    ++session.count;
}

std::size_t IncomingPacketQueue::DrainTo(Processor process, std::size_t limit, std::chrono::microseconds budget)
{
    if (!process || !limit || budget <= std::chrono::microseconds::zero())
        return 0;
    std::shared_ptr<Session> current;
    std::size_t available, head;
    {
        std::lock_guard lock(m_mutex);
        if (!m_current || m_current->count == 0 || m_current->draining)
            return 0;
        current = m_current;
        current->draining = true;
        available = std::min(limit, current->count);
        head = current->head;
    }

    std::size_t used = 0, bytes = 0;
    const auto release = [&] {
        // The batch remains reserved until head advances. No producer can
        // overwrite even an inline slot while the processor borrows its bytes.
        for (std::size_t i = 0; i < used; ++i)
            current->slots[(head + i) % Capacity].large.reset();
        {
            std::lock_guard lock(m_mutex);
            current->head = (head + used) % Capacity;
            current->count -= used;
            current->bytes -= bytes;
            current->draining = false;
            if (current->state.load(std::memory_order_acquire) == IncomingSessionState::HalfClosed &&
                current->count == 0)
            {
                current->state.store(IncomingSessionState::Closed, std::memory_order_release);
                if (m_current == current)
                    m_current.reset();
            }
        }
        m_space.notify_all();
    };
    constexpr auto shortBudget = std::chrono::microseconds(250);
    constexpr unsigned clockSampleMask = 7u; // Sample every eighth packet for normal budgets.
    const bool sampleEveryPacket = budget < shortBudget;
    const auto deadline = std::chrono::steady_clock::now() + budget;
    try
    {
        while (used < available && current->state.load(std::memory_order_acquire) != IncomingSessionState::Closed)
        {
            const auto& slot = current->slots[(head + used) % Capacity];
            ++used;
            bytes += static_cast<std::size_t>(slot.size);
            process(slot.Data(), slot.size);
            const bool shouldReadClock = sampleEveryPacket || (used & clockSampleMask) == 0;
            if (shouldReadClock && std::chrono::steady_clock::now() >= deadline)
                break;
        }
    }
    catch (...)
    {
        release();
        throw;
    }
    release();
    return used;
}
}
