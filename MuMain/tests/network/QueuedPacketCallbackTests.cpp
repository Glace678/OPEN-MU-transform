#include "doctest.h"
#include "Network/QueuedPacketCallbacks.h"
#include <array>
#include <future>
#include <thread>
#include <vector>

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
