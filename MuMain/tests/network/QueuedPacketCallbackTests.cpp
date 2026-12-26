#include "doctest.h"
#include "Network/QueuedPacketCallbacks.h"
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <future>
#include <new>
#include <thread>
#include <vector>

namespace
{
thread_local bool        g_trackAllocations = false;
thread_local std::size_t g_allocationCount = 0;
}

#if defined(__GNUC__) || defined(__clang__)
#define TEST_NOINLINE __attribute__((noinline))
#else
#define TEST_NOINLINE
#endif

TEST_NOINLINE void* operator new(std::size_t size)
{
    if (g_trackAllocations)
        ++g_allocationCount;
    void* ptr = std::malloc(size == 0 ? 1 : size);
    if (!ptr)
        throw std::bad_alloc();
    return ptr;
}

TEST_NOINLINE void* operator new[](std::size_t size)
{
    return ::operator new(size);
}

TEST_NOINLINE void operator delete(void* ptr) noexcept
{
    std::free(ptr);
}

TEST_NOINLINE void operator delete(void* ptr, std::size_t) noexcept
{
    ::operator delete(ptr);
}

TEST_NOINLINE void operator delete[](void* ptr) noexcept
{
    ::operator delete(ptr);
}

TEST_NOINLINE void operator delete[](void* ptr, std::size_t) noexcept
{
    ::operator delete(ptr);
}

namespace
{
std::vector<std::pair<std::int32_t, std::uint8_t>> delivered;
std::thread::id callbackThread;
Network::QueuedPacketCallbacks* current = nullptr;
Network::QueuedPacketCallbacks::SessionPtr retiring;

void Record(std::int32_t handle, const std::uint8_t* bytes, std::int32_t size)
{
    CHECK(size > 0);
    callbackThread = std::this_thread::get_id();
    delivered.emplace_back(handle, bytes[0]);
}
void Retire(std::int32_t handle, const std::uint8_t* bytes, std::int32_t size)
{
    Record(handle, bytes, size);
    current->Close(retiring);
}
}

TEST_CASE("Callback packets copy borrowed bytes and run only on the draining thread")
{
    Network::QueuedPacketCallbacks queue;
    auto session = queue.Open(7, Record);
    delivered.clear();
    std::thread producer([&] {
        std::array<std::uint8_t, 2> bytes{19, 20};
        queue.Push(session, bytes.data(), bytes.size());
        bytes[0] = 99;
    });
    producer.join();
    CHECK(delivered.empty());
    CHECK(queue.Drain() == 1);
    CHECK(callbackThread == std::this_thread::get_id());
    CHECK(delivered == std::vector<std::pair<std::int32_t, std::uint8_t>>{{7, 19}});
}

TEST_CASE("Closed callback sessions cannot deliver queued or late packets to a replacement")
{
    Network::QueuedPacketCallbacks queue;
    auto old = queue.Open(7, Record);
    std::uint8_t byte = 1;
    delivered.clear();
    queue.Push(old, &byte, 1);
    queue.Close(old);
    auto replacement = queue.Open(7, Record);
    queue.Push(old, &byte, 1);
    byte = 2;
    queue.Push(replacement, &byte, 1);
    CHECK(queue.Drain() == 2);
    CHECK(delivered == std::vector<std::pair<std::int32_t, std::uint8_t>>{{7, 2}});
}

TEST_CASE("Callback delivery can close its own session without holding queue or registry locks")
{
    Network::QueuedPacketCallbacks queue;
    current = &queue;
    retiring = queue.Open(9, Retire);
    delivered.clear();
    std::uint8_t byte = 1;
    queue.Push(retiring, &byte, 1);
    queue.Push(retiring, &byte, 1);
    CHECK(queue.Drain() == 2);
    CHECK(delivered.size() == 1);
    retiring.reset();
    current = nullptr;
}

TEST_CASE("Closing a full callback inbox wakes a blocked producer")
{
    Network::QueuedPacketCallbacks queue;
    auto session = queue.Open(12, Record);
    std::uint8_t byte = 1;
    for (std::size_t i = 0; i < Network::QueuedPacketCallbacks::Capacity; ++i)
        queue.Push(session, &byte, 1);
    auto producer = std::async(std::launch::async, [&] { queue.Push(session, &byte, 1); });
    queue.Close(session);
    REQUIRE(producer.wait_for(std::chrono::seconds{2}) == std::future_status::ready);
    producer.get();
    delivered.clear();
    queue.Drain(Network::QueuedPacketCallbacks::Capacity, std::chrono::seconds{1});
    CHECK(delivered.empty());
}

TEST_CASE("Interleaved callback connections preserve each connection's packet order")
{
    Network::QueuedPacketCallbacks queue;
    const auto first = queue.Open(13, Record);
    const auto second = queue.Open(14, Record);
    auto produce = [&](const auto& session) {
        for (std::uint8_t i = 1; i <= 20; ++i)
            queue.Push(session, &i, 1);
    };
    delivered.clear();
    std::thread one(produce, first), two(produce, second);
    one.join(); two.join();
    CHECK(delivered.empty());
    CHECK(queue.Drain(100, std::chrono::seconds{1}) == 40);
    std::array<std::uint8_t, 2> next{1, 1};
    for (const auto& [handle, byte] : delivered)
        CHECK(byte == next[handle == 13 ? 0 : 1]++);
}

TEST_CASE("Callback Drain releases slots incrementally so blocked producers wake mid-drain")
{
    using Queue = Network::QueuedPacketCallbacks;
    Queue queue;

    static std::atomic<bool> producerWoke{false};
    static std::size_t       drainedCount = 0;
    producerWoke.store(false, std::memory_order_release);
    drainedCount = 0;

    auto session = queue.Open(21, [](std::int32_t, const std::uint8_t*, std::int32_t) {
        ++drainedCount;
        if (drainedCount == Queue::ReleaseSubBatch + 1)
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
            while (!producerWoke.load(std::memory_order_acquire) &&
                   std::chrono::steady_clock::now() < deadline)
            {
                std::this_thread::yield();
            }
        }
    });

    std::uint8_t byte = 7;
    for (std::size_t i = 0; i < Queue::Capacity; ++i)
        queue.Push(session, &byte, 1);

    auto blocked = std::async(std::launch::async, [&] {
        queue.Push(session, &byte, 1);
        producerWoke.store(true, std::memory_order_release);
    });
    CHECK(blocked.wait_for(std::chrono::milliseconds{5}) != std::future_status::ready);

    const auto drained = queue.Drain(128, std::chrono::seconds{5});
    CHECK(producerWoke.load(std::memory_order_acquire));
    CHECK(drained == 128);
    blocked.get();
    queue.Close(session);
}

TEST_CASE("Callback Push performs zero heap allocations in steady state after slot buffers warm up")
{
    using Queue = Network::QueuedPacketCallbacks;
    Queue queue;
    auto  session = queue.Open(22, [](std::int32_t, const std::uint8_t* data, std::int32_t size) {
        CHECK(data != nullptr);
        CHECK(size > 0);
    });

    std::array<std::uint8_t, 512> largePayload{};
    largePayload.fill(0x42);
    std::array<std::uint8_t, 32> smallPayload{};
    smallPayload.fill(0x24);

    // Warm up every slot with a 512-byte retained overflow buffer.
    for (std::size_t i = 0; i < Queue::Capacity; ++i)
        queue.Push(session, largePayload.data(), static_cast<std::int32_t>(largePayload.size()));
    while (queue.Drain(Queue::Capacity, std::chrono::seconds{1}) > 0)
    {}

    g_allocationCount = 0;
    g_trackAllocations = true;
    for (std::size_t round = 0; round < 2; ++round)
    {
        for (std::size_t i = 0; i < Queue::Capacity; ++i)
        {
            if (i % 2 == 0)
                queue.Push(session, largePayload.data(), static_cast<std::int32_t>(largePayload.size()));
            else
                queue.Push(session, smallPayload.data(), static_cast<std::int32_t>(smallPayload.size()));
        }
        while (queue.Drain(Queue::Capacity, std::chrono::seconds{1}) > 0)
        {}
    }
    g_trackAllocations = false;
    CHECK(g_allocationCount == 0);
    queue.Close(session);
}

TEST_CASE("Remote half-close drains callback tail packets in FIFO order across bounded calls")
{
    Network::QueuedPacketCallbacks queue;
    const auto session = queue.Open(15, Record);
    delivered.clear();
    for (std::uint8_t i = 1; i <= 6; ++i)
        queue.Push(session, &i, 1);

    queue.HalfClose(session);
    const std::uint8_t late = 99;
    queue.Push(session, &late, 1);
    CHECK(queue.HasPending(session));

    CHECK(queue.Drain(2, std::chrono::seconds{1}) == 2);
    CHECK(queue.HasPending(session));
    CHECK(queue.Drain(2, std::chrono::seconds{1}) == 2);
    CHECK(queue.HasPending(session));
    CHECK(queue.Drain(2, std::chrono::seconds{1}) == 2);
    CHECK(!queue.HasPending(session));
    CHECK(queue.Drain(2, std::chrono::seconds{1}) == 0);

    const std::vector<std::pair<std::int32_t, std::uint8_t>> expected{
        {15, 1}, {15, 2}, {15, 3}, {15, 4}, {15, 5}, {15, 6},
    };
    CHECK(delivered == expected);
}

TEST_CASE("Remote half-close wakes blocked callback producer and local close discards remaining tail")
{
    Network::QueuedPacketCallbacks queue;
    const auto session = queue.Open(16, Record);
    for (std::size_t i = 0; i < Network::QueuedPacketCallbacks::Capacity; ++i)
    {
        const auto byte = static_cast<std::uint8_t>(i & 0xFFu);
        queue.Push(session, &byte, 1);
    }

    const std::uint8_t overflow = 250;
    auto producer = std::async(std::launch::async, [&] { queue.Push(session, &overflow, 1); });
    queue.HalfClose(session);
    REQUIRE(producer.wait_for(std::chrono::seconds{2}) == std::future_status::ready);
    producer.get();
    CHECK(queue.HasPending(session));

    delivered.clear();
    CHECK(queue.Drain(2, std::chrono::seconds{1}) == 2);
    CHECK(delivered == std::vector<std::pair<std::int32_t, std::uint8_t>>{{16, 0}, {16, 1}});
    CHECK(queue.HasPending(session));

    queue.Close(session);
    CHECK(!queue.HasPending(session));
    queue.Drain(Network::QueuedPacketCallbacks::Capacity, std::chrono::seconds{1});
    CHECK(delivered.size() == 2);
}

TEST_CASE("HasPending stays true while final half-closed callback packet is in flight")
{
    static Network::QueuedPacketCallbacks* activeQueue = nullptr;
    static Network::QueuedPacketCallbacks::SessionPtr activeSession;
    static bool pendingDuringLastDelivery = false;

    Network::QueuedPacketCallbacks queue;
    activeQueue = &queue;
    activeSession = queue.Open(17, [](std::int32_t handle, const std::uint8_t* bytes, std::int32_t size) {
        Record(handle, bytes, size);
        pendingDuringLastDelivery = activeQueue->HasPending(activeSession);
    });
    delivered.clear();
    pendingDuringLastDelivery = false;

    const std::uint8_t tail = 42;
    queue.Push(activeSession, &tail, 1);
    queue.HalfClose(activeSession);

    CHECK(queue.Drain(1, std::chrono::seconds{1}) == 1);
    CHECK(pendingDuringLastDelivery);
    CHECK(!queue.HasPending(activeSession));
    CHECK(delivered == std::vector<std::pair<std::int32_t, std::uint8_t>>{{17, 42}});

    activeSession.reset();
    activeQueue = nullptr;
}
