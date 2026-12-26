#include <doctest.h>

#include "Network/IncomingPacketQueue.h"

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

using namespace std::chrono_literals;
namespace
{
using Inbox = Network::IncomingPacketQueue;
std::vector<int> seen;
void Remember(const std::uint8_t* data, std::int32_t size)
{
    int value;
    std::memcpy(&value, data, sizeof(value));
    CHECK(size == (value % 2 ? 512 : 16));
    CHECK(data[size - 1] == static_cast<std::uint8_t>(value));
    seen.push_back(value);
}
void Push(int h, int value)
{
    std::array<std::uint8_t, 512> frame{};
    auto size = value % 2 ? 512 : 16;
    std::memcpy(frame.data(), &value, sizeof(value));
    frame[size - 1] = static_cast<std::uint8_t>(value);
    Inbox::Instance().Push(h, frame.data(), size);
}
}
TEST_CASE("Budgeted ring preserves FIFO and owned bytes over wraps with producer backpressure")
{
    auto& q = Inbox::Instance();
    q.Open(11);
    seen.clear();
    auto producer = std::async(std::launch::async, [] {
        for (int i = 0; i < 12000; ++i) Push(11, i);
    });
    const auto until = std::chrono::steady_clock::now() + 15s;
    while (seen.size() < 12000 && std::chrono::steady_clock::now() < until)
    {
        const auto n = q.DrainTo(Remember, 37, 2ms);
        CHECK(n <= 37);
        if (!n) std::this_thread::yield();
    }
    q.Close(11);
    producer.get();
    REQUIRE(seen.size() == 12000);
    for (int i = 0; i < 12000; ++i) CHECK(seen[i] == i);
}
TEST_CASE("A processor can replace a full session mid-drain without processing its detached tail")
{
    auto& q = Inbox::Instance();
    for (int storm = 0; storm < 50; ++storm)
    {
        q.Open(21);
        for (std::size_t i = 0; i < Inbox::Capacity; ++i) Push(21, 1);
        auto late = std::async(std::launch::async, [] { Push(21, 7); });
        CHECK(late.wait_for(1ms) != std::future_status::ready);
        const auto first = q.DrainTo([](const std::uint8_t*, std::int32_t) {
            auto& inbox = Inbox::Instance();
            CHECK(inbox.DrainTo(Remember) == 0);
            inbox.Close(21);
            inbox.Open(22);
            Push(22, 9);
        });
        q.Close(21); // The old destructor must leave the new inbox alone.
        late.get();
        CHECK(first == 1);
        seen.clear();
        CHECK(q.DrainTo(Remember) == 1);
        CHECK(seen == std::vector<int>{9});
        q.Close(22);
    }
}
TEST_CASE("Byte cap applies before slot cap and teardown wakes a blocked large producer")
{
    auto& q = Inbox::Instance();
    q.Open(31);
    std::vector<std::uint8_t> frame(65535);
    for (std::size_t i = 0; i < Inbox::ByteLimit / frame.size(); ++i)
        q.Push(31, frame.data(), static_cast<std::int32_t>(frame.size()));
    auto late = std::async(std::launch::async, [&] { q.Push(31, frame.data(), static_cast<std::int32_t>(frame.size())); });
    CHECK(late.wait_for(5ms) != std::future_status::ready);
    q.Close(31);
    late.get();
    CHECK(q.DrainTo(Remember) == 0);
}

TEST_CASE("DrainTo releases slots incrementally so blocked producers wake mid-drain")
{
    auto& q = Inbox::Instance();
    q.Open(41);
    for (std::size_t i = 0; i < Inbox::Capacity; ++i)
        Push(41, 0);

    static std::atomic<bool> producerWoke{false};
    producerWoke.store(false, std::memory_order_release);
    auto blocked = std::async(std::launch::async, [] {
        Push(41, 0);
        producerWoke.store(true, std::memory_order_release);
    });
    CHECK(blocked.wait_for(5ms) != std::future_status::ready);

    static std::size_t drainedBeforeWake = 0;
    drainedBeforeWake = 0;
    const auto processed = q.DrainTo(
        [](const std::uint8_t*, std::int32_t) {
            ++drainedBeforeWake;
            if (drainedBeforeWake == Inbox::ReleaseSubBatch + 1)
            {
                const auto deadline = std::chrono::steady_clock::now() + 2s;
                while (!producerWoke.load(std::memory_order_acquire) &&
                       std::chrono::steady_clock::now() < deadline)
                {
                    std::this_thread::yield();
                }
            }
        },
        128, std::chrono::seconds{5});

    CHECK(producerWoke.load(std::memory_order_acquire));
    CHECK(processed == 128);
    blocked.get();
    q.Close(41);
}

TEST_CASE("Push performs zero heap allocations in steady state after slot buffers warm up")
{
    auto& q = Inbox::Instance();
    q.Open(51);

    std::array<std::uint8_t, 512> largePayload{};
    largePayload.fill(0x5A);
    std::array<std::uint8_t, 32> smallPayload{};
    smallPayload.fill(0x3C);

    // Warm up every slot with a 512-byte retained overflow buffer.
    for (std::size_t i = 0; i < Inbox::Capacity; ++i)
        q.Push(51, largePayload.data(), static_cast<std::int32_t>(largePayload.size()));
    while (q.DrainTo([](const std::uint8_t*, std::int32_t) {}, Inbox::Capacity, std::chrono::seconds{1}) > 0)
    {}

    g_allocationCount = 0;
    g_trackAllocations = true;
    for (std::size_t round = 0; round < 2; ++round)
    {
        for (std::size_t i = 0; i < Inbox::Capacity; ++i)
        {
            if (i % 2 == 0)
                q.Push(51, largePayload.data(), static_cast<std::int32_t>(largePayload.size()));
            else
                q.Push(51, smallPayload.data(), static_cast<std::int32_t>(smallPayload.size()));
        }
        while (q.DrainTo([](const std::uint8_t*, std::int32_t) {}, Inbox::Capacity, std::chrono::seconds{1}) > 0)
        {}
    }
    g_trackAllocations = false;
    CHECK(g_allocationCount == 0);

    // Oversized packets above MaxRetainedLargeBytes are released after draining and reallocated when needed again.
    std::vector<std::uint8_t> oversized(Inbox::MaxRetainedLargeBytes + 512, 0xAB);
    q.Push(51, oversized.data(), static_cast<std::int32_t>(oversized.size()));
    CHECK(q.DrainTo([](const std::uint8_t*, std::int32_t) {}, 1, std::chrono::seconds{1}) == 1);

    q.Close(51);
}

TEST_CASE("Remote half-close drains tail packets in FIFO order across bounded calls")
{
    auto& q = Inbox::Instance();
    q.Open(61);
    seen.clear();
    for (int i = 0; i < 10; ++i)
        Push(61, i);

    q.HalfClose(61);
    Push(61, 999);
    CHECK(q.HasPending(61));

    CHECK(q.DrainTo(Remember, 4, 1s) == 4);
    CHECK(q.HasPending(61));
    CHECK(q.DrainTo(Remember, 4, 1s) == 4);
    CHECK(q.HasPending(61));
    CHECK(q.DrainTo(Remember, 4, 1s) == 2);
    CHECK(!q.HasPending(61));
    CHECK(q.DrainTo(Remember, 4, 1s) == 0);

    REQUIRE(seen.size() == 10);
    for (int i = 0; i < 10; ++i)
        CHECK(seen[i] == i);
}

TEST_CASE("Remote half-close wakes blocked producer while preserving queued tail and local close discards")
{
    auto& q = Inbox::Instance();
    q.Open(62);
    for (std::size_t i = 0; i < Inbox::Capacity; ++i)
        Push(62, static_cast<int>(i));

    auto blocked = std::async(std::launch::async, [] { Push(62, 9999); });
    CHECK(blocked.wait_for(5ms) != std::future_status::ready);

    q.HalfClose(62);
    REQUIRE(blocked.wait_for(2s) == std::future_status::ready);
    blocked.get();
    CHECK(q.HasPending(62));

    seen.clear();
    CHECK(q.DrainTo(Remember, 3, 1s) == 3);
    CHECK(seen == std::vector<int>{0, 1, 2});
    CHECK(q.HasPending(62));

    // Local close after half-close must immediately discard unread tail packets.
    q.Close(62);
    CHECK(!q.HasPending(62));
    CHECK(q.DrainTo(Remember, 16, 1s) == 0);
}

TEST_CASE("Remote half-close mid-drain keeps draining remaining tail packets")
{
    auto& q = Inbox::Instance();
    q.Open(63);
    for (int i = 0; i < 5; ++i)
        Push(63, i);

    seen.clear();
    const auto drained = q.DrainTo([](const std::uint8_t* data, std::int32_t size) {
        Remember(data, size);
        if (seen.size() == 1)
            Inbox::Instance().HalfClose(63);
    }, 10, 1s);

    CHECK(drained == 5);
    CHECK(!q.HasPending(63));
    CHECK(seen == std::vector<int>{0, 1, 2, 3, 4});
}
