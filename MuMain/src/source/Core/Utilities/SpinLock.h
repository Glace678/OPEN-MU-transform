// Lightweight non-recursive spinlock for short critical sections (PATH_t, MuHelper, render lock).
// Invariants: lock/unlock are acquire/release paired, allocation-free, and BasicLockable-compatible.
#pragma once

#include <atomic>
#include <cstdint>
#include <thread>

#if defined(_M_X64) || defined(_M_IX86) || defined(__x86_64__) || defined(__i386__)
#include <emmintrin.h>
#elif defined(_MSC_VER) && defined(_M_ARM64)
#include <intrin.h>
#endif

class SpinLock
{
    static constexpr std::uint32_t kPauseIterationsBeforeYield = 64;

    std::atomic_flag locked = ATOMIC_FLAG_INIT;

    static void cpuPause() noexcept
    {
#if defined(_M_X64) || defined(_M_IX86) || defined(__x86_64__) || defined(__i386__)
        _mm_pause();
#elif defined(_MSC_VER) && defined(_M_ARM64)
        __yield();
#elif defined(__aarch64__)
        __asm__ __volatile__("yield" ::: "memory");
#endif
    }

    void waitUntilFree() const noexcept
    {
        std::uint32_t pauseIterations = 0;
        while (locked.test(std::memory_order_relaxed))
        {
            if (pauseIterations < kPauseIterationsBeforeYield)
            {
                cpuPause();
                ++pauseIterations;
                continue;
            }
            std::this_thread::yield();
            pauseIterations = 0;
        }
    }

public:
    void lock() noexcept
    {
        while (locked.test_and_set(std::memory_order_acquire))
        {
            waitUntilFree();
        }
    }

    void unlock() noexcept { locked.clear(std::memory_order_release); }
};
