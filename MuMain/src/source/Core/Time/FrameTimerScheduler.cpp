// 职责：实现主循环帧内重复定时器调度，确保确定性触发顺序、代际防 ABA 与稳态零分配。
// 入口：Instance() / SetRepeating() / SetRepeatingAt() / Kill() / Tick() / TickAt()。
// 协作者：Core/Time/FrameTimerScheduler.h、Winmain.cpp 与各 UI/Buff 定时器调用方。
// 不变量：
//   - 空回调直接移除已有 TimerId，绝不向 m_timers 存入空 std::function；
//   - 回调执行前按 generation、nextDueMs 与 callback 有效性三重校验；
//   - 重入 Tick 时退回局部缓冲，避免破坏外层正在遍历的 m_dueScratch。
#include "Core/Time/FrameTimerScheduler.h"

#include <chrono>
#include <limits>
#include <utility>

namespace Core::Time
{
struct FrameTimerScheduler::TickGuard
{
    FrameTimerScheduler& scheduler;
    bool                 previousInTick;
    std::uint64_t        previousNowMs;

    TickGuard(FrameTimerScheduler& owner, std::uint64_t nowMs)
        : scheduler(owner), previousInTick(owner.m_inTick), previousNowMs(owner.m_activeTickNowMs)
    {
        scheduler.m_inTick          = true;
        scheduler.m_activeTickNowMs = nowMs;
    }

    ~TickGuard()
    {
        scheduler.m_inTick          = previousInTick;
        scheduler.m_activeTickNowMs = previousNowMs;
    }

    TickGuard(const TickGuard&)            = delete;
    TickGuard& operator=(const TickGuard&) = delete;
};

FrameTimerScheduler& FrameTimerScheduler::Instance()
{
    static FrameTimerScheduler instance;
    return instance;
}

std::uint64_t FrameTimerScheduler::NowMs()
{
    using namespace std::chrono;
    return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

std::uint64_t FrameTimerScheduler::AddIntervalMs(std::uint64_t nowMs, unsigned intervalMs)
{
    const auto deltaMs = static_cast<std::uint64_t>(intervalMs);
    if (std::numeric_limits<std::uint64_t>::max() - nowMs < deltaMs)
    {
        return std::numeric_limits<std::uint64_t>::max();
    }
    return nowMs + deltaMs;
}

void FrameTimerScheduler::SetRepeating(TimerId id, unsigned intervalMs, Callback callback)
{
    const std::uint64_t nowMs = m_inTick ? m_activeTickNowMs : NowMs();
    SetRepeatingAt(id, intervalMs, nowMs, std::move(callback));
}

void FrameTimerScheduler::SetRepeatingAt(TimerId id, unsigned intervalMs, std::uint64_t nowMs, Callback callback)
{
    if (!callback)
    {
        m_timers.erase(id);
        return;
    }

    const std::uint64_t generation = ++m_nextGeneration;
    m_timers[id] = Timer{intervalMs, AddIntervalMs(nowMs, intervalMs), generation, std::move(callback)};
}

void FrameTimerScheduler::Kill(TimerId id)
{
    m_timers.erase(id);
}

void FrameTimerScheduler::Tick()
{
    TickAt(NowMs());
}

void FrameTimerScheduler::TickAt(std::uint64_t nowMs)
{
    const bool      isReentrant = m_inTick;
    const TickGuard guard(*this, nowMs);

    if (isReentrant)
    {
        // Re-entrant Tick() must not clobber the outer tick's m_dueScratch buffer.
        std::vector<DueEntry> localDue;
        CollectDueTimers(nowMs, localDue);
        DispatchDueTimers(nowMs, localDue);
        return;
    }

    m_dueScratch.clear();
    CollectDueTimers(nowMs, m_dueScratch);
    DispatchDueTimers(nowMs, m_dueScratch);
}

void FrameTimerScheduler::CollectDueTimers(std::uint64_t nowMs, std::vector<DueEntry>& dueOut) const
{
    for (const auto& [id, timer] : m_timers)
    {
        if (nowMs >= timer.nextDueMs)
        {
            dueOut.push_back(DueEntry{id, timer.generation});
        }
    }
}

void FrameTimerScheduler::DispatchDueTimers(std::uint64_t nowMs, const std::vector<DueEntry>& due)
{
    for (const DueEntry& entry : due)
    {
        auto it = m_timers.find(entry.id);
        if (it == m_timers.end())
        {
            continue;  // killed by an earlier callback this tick
        }

        Timer& timer = it->second;
        if (timer.generation != entry.generation || nowMs < timer.nextDueMs || !timer.callback)
        {
            continue;  // replaced, pushed into the future, or cleared by an earlier callback
        }

        // Reschedule before firing so a callback that re-registers or kills
        // this id wins over the reschedule. No catch-up: the next due time is
        // measured from nowMs, matching WM_TIMER coalescing.
        timer.nextDueMs = AddIntervalMs(nowMs, timer.intervalMs);

        // Copy callback onto the stack before invocation so self-Kill/SetRepeating
        // cannot destroy the callable while it is executing.
        Callback callback = timer.callback;
        callback();
    }
}
}
