// 职责：验证 FrameTimerScheduler 的防 ABA 代际校验、空回调防护、确定性顺序、重入安全与稳态零分配。
// 入口：doctest TEST_CASE 套件，通过 core_frame_timer_scheduler_tests 或独立 C++20 进程执行。
// 协作者：Core/Time/FrameTimerScheduler.h。
// 不变量：所有用例均使用独立 FrameTimerScheduler 实例与确定性时间戳，不依赖真实睡眠。
#include <doctest.h>

#include "Core/Time/FrameTimerScheduler.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <vector>

namespace
{
std::atomic<bool>        g_countAllocations{false};
std::atomic<std::size_t> g_allocationCount{0};

struct AllocationCounterScope
{
    AllocationCounterScope()
    {
        g_allocationCount.store(0, std::memory_order_relaxed);
        g_countAllocations.store(true, std::memory_order_release);
    }

    ~AllocationCounterScope()
    {
        g_countAllocations.store(false, std::memory_order_release);
    }

    AllocationCounterScope(const AllocationCounterScope&)            = delete;
    AllocationCounterScope& operator=(const AllocationCounterScope&) = delete;
};
}  // namespace

#if defined(__GNUC__) || defined(__clang__)
#define MU_TEST_NOINLINE __attribute__((noinline))
#else
#define MU_TEST_NOINLINE
#endif

MU_TEST_NOINLINE void* operator new(std::size_t size)
{
    if (g_countAllocations.load(std::memory_order_acquire))
    {
        g_allocationCount.fetch_add(1, std::memory_order_relaxed);
    }
    void* ptr = std::malloc(size == 0 ? 1 : size);
    if (!ptr)
    {
        throw std::bad_alloc();
    }
    return ptr;
}

MU_TEST_NOINLINE void operator delete(void* ptr) noexcept
{
    std::free(ptr);
}

MU_TEST_NOINLINE void operator delete(void* ptr, std::size_t) noexcept
{
    std::free(ptr);
}

using Core::Time::FrameTimerScheduler;

TEST_CASE("ABA re-registration with 60s interval does not fire prematurely")
{
    FrameTimerScheduler scheduler;
    int                 timer1Fires    = 0;
    int                 oldTimer2Fires = 0;
    int                 newTimer2Fires = 0;

    constexpr std::uint64_t startMs = 1000;
    scheduler.SetRepeatingAt(1, 100, startMs, [&] {
        ++timer1Fires;
        if (timer1Fires == 1)
        {
            scheduler.Kill(2);
            scheduler.SetRepeating(2, 60000, [&] { ++newTimer2Fires; });
        }
    });
    scheduler.SetRepeatingAt(2, 100, startMs, [&] { ++oldTimer2Fires; });

    scheduler.TickAt(startMs + 100);
    CHECK(timer1Fires == 1);
    CHECK(oldTimer2Fires == 0);
    CHECK(newTimer2Fires == 0);

    // Still before the 60s deadline of the newly registered timer 2.
    scheduler.TickAt(startMs + 100 + 59999);
    CHECK(newTimer2Fires == 0);

    // At exactly 60s after re-registration, the new timer 2 fires.
    scheduler.TickAt(startMs + 100 + 60000);
    CHECK(newTimer2Fires == 1);
}

TEST_CASE("ABA re-registration with 0ms interval still skips stale due entry")
{
    FrameTimerScheduler scheduler;
    bool                replaced       = false;
    int                 newTimer2Fires = 0;

    constexpr std::uint64_t startMs = 2000;
    scheduler.SetRepeatingAt(1, 0, startMs, [&] {
        if (!replaced)
        {
            replaced = true;
            scheduler.Kill(2);
            scheduler.SetRepeating(2, 0, [&] { ++newTimer2Fires; });
        }
    });
    scheduler.SetRepeatingAt(2, 0, startMs, [] {});

    scheduler.TickAt(startMs);
    CHECK(newTimer2Fires == 0);

    scheduler.TickAt(startMs);
    CHECK(newTimer2Fires == 1);
}

TEST_CASE("Empty callback does not throw and clears existing timer")
{
    FrameTimerScheduler scheduler;
    int                 fireCount = 0;

    constexpr std::uint64_t startMs = 5000;
    scheduler.SetRepeatingAt(10, 50, startMs, [&] { ++fireCount; });
    scheduler.SetRepeatingAt(10, 50, startMs, FrameTimerScheduler::Callback{});
    scheduler.SetRepeatingAt(11, 50, startMs, FrameTimerScheduler::Callback{});

    CHECK_NOTHROW(scheduler.TickAt(startMs + 100));
    CHECK(fireCount == 0);
}

TEST_CASE("Simultaneous timers fire in deterministic ascending TimerId order")
{
    FrameTimerScheduler                     scheduler;
    std::vector<FrameTimerScheduler::TimerId> order;

    constexpr std::uint64_t startMs = 3000;
    for (const FrameTimerScheduler::TimerId id : {42u, 3u, 19u, 1u, 100u, 7u, 15u, 2u})
    {
        scheduler.SetRepeatingAt(id, 100, startMs, [&order, id] { order.push_back(id); });
    }

    scheduler.TickAt(startMs + 100);
    const std::vector<FrameTimerScheduler::TimerId> expected{1u, 2u, 3u, 7u, 15u, 19u, 42u, 100u};
    CHECK(order == expected);
}

TEST_CASE("Self-kill during callback is safe and stops future firings")
{
    FrameTimerScheduler scheduler;
    int                 fireCount = 0;

    constexpr std::uint64_t startMs = 4000;
    scheduler.SetRepeatingAt(5, 100, startMs, [&] {
        ++fireCount;
        scheduler.Kill(5);
    });

    scheduler.TickAt(startMs + 100);
    scheduler.TickAt(startMs + 200);
    scheduler.TickAt(startMs + 300);
    CHECK(fireCount == 1);
}

TEST_CASE("Zero interval fires once per tick without stalling")
{
    FrameTimerScheduler scheduler;
    int                 fireCount = 0;

    constexpr std::uint64_t startMs = 6000;
    scheduler.SetRepeatingAt(1, 0, startMs, [&] { ++fireCount; });

    scheduler.TickAt(startMs);
    CHECK(fireCount == 1);
    scheduler.TickAt(startMs);
    CHECK(fireCount == 2);
    scheduler.TickAt(startMs + 1);
    CHECK(fireCount == 3);
}

TEST_CASE("WM_TIMER coalescing reschedules from now without catch-up burst")
{
    FrameTimerScheduler scheduler;
    int                 fireCount = 0;

    constexpr std::uint64_t startMs = 10000;
    scheduler.SetRepeatingAt(1, 100, startMs, [&] { ++fireCount; });

    // Stall for 10 seconds: should fire once, then next due is 20000 + 100.
    scheduler.TickAt(startMs + 10000);
    CHECK(fireCount == 1);

    scheduler.TickAt(startMs + 10099);
    CHECK(fireCount == 1);

    scheduler.TickAt(startMs + 10100);
    CHECK(fireCount == 2);
}

TEST_CASE("Re-entrant TickAt inside callback does not clobber outer due buffer")
{
    FrameTimerScheduler                     scheduler;
    std::vector<FrameTimerScheduler::TimerId> order;
    bool                                    reentered = false;

    constexpr std::uint64_t startMs = 8000;
    scheduler.SetRepeatingAt(1, 100, startMs, [&] {
        order.push_back(1);
        if (!reentered)
        {
            reentered = true;
            scheduler.TickAt(startMs + 100);
        }
    });
    scheduler.SetRepeatingAt(2, 100, startMs, [&] { order.push_back(2); });
    scheduler.SetRepeatingAt(3, 100, startMs, [&] { order.push_back(3); });

    scheduler.TickAt(startMs + 100);

    // Timer 1 runs, re-entrant tick fires timers 2 and 3 (rescheduling them to +200),
    // then outer tick skips stale already-rescheduled timers 2 and 3 cleanly.
    const std::vector<FrameTimerScheduler::TimerId> expected{1u, 2u, 3u};
    CHECK(order == expected);

    // Next tick at +200 fires all three in ascending order again.
    order.clear();
    scheduler.TickAt(startMs + 200);
    CHECK(order == expected);
}

TEST_CASE("Steady-state ticking performs zero heap allocations")
{
    FrameTimerScheduler scheduler;
    int                 totalFires = 0;

    constexpr std::uint64_t startMs = 100000;
    for (FrameTimerScheduler::TimerId id = 1; id <= 8; ++id)
    {
        scheduler.SetRepeatingAt(id, 16, startMs, [&totalFires] { ++totalFires; });
    }

    // Warm-up tick to grow m_dueScratch capacity to 8 entries.
    std::uint64_t nowMs = startMs + 16;
    scheduler.TickAt(nowMs);
    REQUIRE(totalFires == 8);

    std::size_t measuredAllocations = 0;
    {
        const AllocationCounterScope scope;
        for (int tick = 0; tick < 1000; ++tick)
        {
            nowMs += 16;
            scheduler.TickAt(nowMs);
        }
        measuredAllocations = g_allocationCount.load(std::memory_order_relaxed);
    }

    CHECK(totalFires == 8 + 8000);
    CHECK(measuredAllocations == 0);
}
