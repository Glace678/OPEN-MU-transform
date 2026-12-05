#include <doctest.h>

#include "Network/IncomingPacketQueue.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <future>
#include <thread>
#include <vector>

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
