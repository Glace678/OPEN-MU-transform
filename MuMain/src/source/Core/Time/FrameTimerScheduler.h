#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <vector>

namespace Core::Time
{
// 职责：跨平台替代 Win32 SetTimer/WM_TIMER，在主循环中按帧触发重复定时器。
// 入口：Instance() / SetRepeating() / Kill() / Tick()，以及确定性测试入口 SetRepeatingAt() / TickAt()。
// 协作者：主循环 Winmain.cpp 与各 UI/Buff 定时模块。
// 不变量：
//   - 同时到期的定时器按 TimerId 升序确定性触发；
//   - 每次注册或替换都会分配严格单调递增的 generation，防止回调内 Kill+SetRepeating 引发 ABA 误触发；
//   - 空回调不会入表，而是清理对应 TimerId；
//   - 非重入 Tick 复用 m_dueScratch 缓冲，稳态下不产生额外堆分配。
class FrameTimerScheduler
{
public:
    using TimerId  = std::uintptr_t;
    using Callback = std::function<void()>;

    FrameTimerScheduler() = default;
    FrameTimerScheduler(const FrameTimerScheduler&)            = delete;
    FrameTimerScheduler& operator=(const FrameTimerScheduler&) = delete;

    static FrameTimerScheduler& Instance();

    // Register or replace a repeating timer firing every intervalMs.
    // An empty callback removes any existing timer for id.
    void SetRepeating(TimerId id, unsigned intervalMs, Callback callback);

    // Deterministic registration helper for unit tests and internal use.
    void SetRepeatingAt(TimerId id, unsigned intervalMs, std::uint64_t nowMs, Callback callback);

    // Remove a timer. No-op if the id is not registered.
    void Kill(TimerId id);

    // Fire all timers whose interval has elapsed. Call once per frame.
    void Tick();

    // Deterministic tick helper for unit tests and internal use.
    void TickAt(std::uint64_t nowMs);

private:
    struct Timer
    {
        unsigned      intervalMs;
        std::uint64_t nextDueMs;
        std::uint64_t generation;
        Callback      callback;
    };

    struct DueEntry
    {
        TimerId       id;
        std::uint64_t generation;
    };

    struct TickGuard;

    static std::uint64_t NowMs();
    static std::uint64_t AddIntervalMs(std::uint64_t nowMs, unsigned intervalMs);

    void CollectDueTimers(std::uint64_t nowMs, std::vector<DueEntry>& dueOut) const;
    void DispatchDueTimers(std::uint64_t nowMs, const std::vector<DueEntry>& due);

    std::map<TimerId, Timer> m_timers;
    std::vector<DueEntry>    m_dueScratch;
    std::uint64_t            m_nextGeneration  = 0;
    std::uint64_t            m_activeTickNowMs = 0;
    bool                     m_inTick          = false;
};
}
