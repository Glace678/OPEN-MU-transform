// 职责：独立 C++20 回归测试，验证 MainLoop 渲染后清除鼠标边沿状态与滚轮累计行为。
// 入口：独立 main()，直接以 -std=c++20 -fsanitize=address,undefined 编译执行。
// 协作者：镜像 Winmain.cpp::MainLoop 与 FramePacer::WaitFor(MaximumWaitSliceMs = 10.0) 的时序契约。
// 不变量：
//   1. 30/60/120 Hz 下固定种子双击回放零丢帧（100% 投递）。
//   2. 单次双击仅被单个渲染帧观察到，不会跨两帧残留。
//   3. 非活动窗口跳过 RenderScene 时清除残留鼠标边沿，失焦清理保持有效。
//   4. 连续 3 格滚轮事件（含翻转滚动）累计完整保留。

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

namespace
{
constexpr double kMaximumWaitSliceMs = 10.0;
constexpr double kTimeEpsilonMs      = 1e-9;

enum class EventKind
{
    LeftDoubleClick,
    LeftButtonUp,
    MouseMove,
    MouseWheel,
    FocusLost,
};

struct ScheduledEvent
{
    double    timeMs        = 0.0;
    EventKind kind          = EventKind::LeftDoubleClick;
    int       xPx           = 0;
    int       yPx           = 0;
    int       wheelY        = 0;
    bool      wheelFlipped  = false;
};

struct MainLoopHarness
{
    bool mouseLButton        = false;
    bool mouseLButtonPush    = false;
    bool mouseLButtonPop     = false;
    bool mouseLButtonDBClick = false;
    int  mouseWheel          = 0;
    int  mouseXPx            = 0;
    int  mouseYPx            = 0;
    int  mousePopXPx         = 0;
    int  mousePopYPx         = 0;

    bool useWindowMode          = true;
    bool windowActive           = true;
    bool hasInactiveFpsOverride = false;

    int renderedFrames         = 0;
    int skippedInactiveFrames  = 0;
    int doubleClicksObserved   = 0;
    int consecutiveDblFrames   = 0;
    int maxConsecutiveDblFrame = 0;
    int wheelTotalObserved     = 0;

    bool lastFrameSawPop       = false;
    bool lastFrameSawDBClick   = false;
    int  lastFrameWheelDelta   = 0;

    void ClearMouseFrameEdges()
    {
        mouseLButtonDBClick = false;
        if (mouseLButtonPop && (mousePopXPx != mouseXPx || mousePopYPx != mouseYPx))
        {
            mouseLButtonPop = false;
        }
    }

    void HandleFocusLost()
    {
        windowActive        = false;
        mouseLButton        = false;
        mouseLButtonPush    = false;
        mouseLButtonPop     = false;
        mouseLButtonDBClick = false;
        mouseWheel          = 0;
    }

    void ApplyEvent(const ScheduledEvent& event)
    {
        switch (event.kind)
        {
            case EventKind::LeftDoubleClick:
                mouseXPx            = event.xPx;
                mouseYPx            = event.yPx;
                mouseLButtonPop     = false;
                mouseLButtonPush    = !mouseLButton;
                mouseLButton        = true;
                mouseLButtonDBClick = true;
                break;
            case EventKind::LeftButtonUp:
                mouseXPx         = event.xPx;
                mouseYPx         = event.yPx;
                mouseLButtonPush = false;
                mouseLButtonPop  = true;
                mouseLButton     = false;
                mousePopXPx      = mouseXPx;
                mousePopYPx      = mouseYPx;
                break;
            case EventKind::MouseMove:
                mouseXPx = event.xPx;
                mouseYPx = event.yPx;
                break;
            case EventKind::MouseWheel:
                mouseWheel += event.wheelFlipped ? -event.wheelY : event.wheelY;
                break;
            case EventKind::FocusLost:
                HandleFocusLost();
                break;
        }
    }

    void RunFrameBoundary(bool consumerClearsWheel)
    {
        if (useWindowMode || windowActive || hasInactiveFpsOverride)
        {
            ++renderedFrames;
            lastFrameSawDBClick = mouseLButtonDBClick;
            lastFrameSawPop     = mouseLButtonPop;
            lastFrameWheelDelta = mouseWheel;

            if (mouseLButtonDBClick)
            {
                ++doubleClicksObserved;
                ++consecutiveDblFrames;
                maxConsecutiveDblFrame = std::max(maxConsecutiveDblFrame, consecutiveDblFrames);
            }
            else
            {
                consecutiveDblFrames = 0;
            }

            if (mouseWheel != 0)
            {
                wheelTotalObserved += mouseWheel;
                if (consumerClearsWheel)
                {
                    mouseWheel = 0;
                }
            }

            ClearMouseFrameEdges();
            return;
        }

        ++skippedInactiveFrames;
        ClearMouseFrameEdges();
    }
};

void Require(bool condition, const char* message)
{
    if (condition)
    {
        return;
    }
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
}

void RunFixedSeedDoubleClickReplay(double targetFps, std::uint32_t seed, int eventCount)
{
    const double frameIntervalMs = 1000.0 / targetFps;
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> gapDistMs(frameIntervalMs * 2.15, frameIntervalMs * 4.25);

    std::vector<ScheduledEvent> events;
    events.reserve(static_cast<std::size_t>(eventCount));

    double cursorTimeMs = 1.0;
    for (int index = 0; index < eventCount; ++index)
    {
        cursorTimeMs += gapDistMs(rng);
        events.push_back(ScheduledEvent{
            .timeMs = cursorTimeMs,
            .kind   = EventKind::LeftDoubleClick,
            .xPx    = 320 + index,
            .yPx    = 240,
        });
    }

    const double endTimeMs = cursorTimeMs + frameIntervalMs * 3.0;
    MainLoopHarness loop;

    double      nowMs                  = 0.0;
    double      nextFrameMs            = frameIntervalMs;
    std::size_t nextEventIndex         = 0;
    bool        freshDoubleClickQueued = false;

    while (nowMs < endTimeMs)
    {
        while (nextEventIndex < events.size() && events[nextEventIndex].timeMs <= nowMs + kTimeEpsilonMs)
        {
            loop.ApplyEvent(events[nextEventIndex]);
            freshDoubleClickQueued = true;
            ++nextEventIndex;
        }

        if (nowMs + kTimeEpsilonMs >= nextFrameMs)
        {
            loop.RunFrameBoundary(true);
            Require(loop.lastFrameSawDBClick == freshDoubleClickQueued,
                    "Rendered frame must observe double-click if and only if one arrived since last frame");
            freshDoubleClickQueued = false;
            nextFrameMs += frameIntervalMs;
            continue;
        }

        const double remainingMs = nextFrameMs - nowMs;
        const double sliceMs     = std::min(remainingMs, kMaximumWaitSliceMs);
        nowMs += sliceMs;
    }

    Require(loop.doubleClicksObserved == eventCount,
            "All fixed-seed double-clicks must be delivered without pacing-slice drops");
    Require(loop.maxConsecutiveDblFrame <= 1,
            "Double-click must never persist across two consecutive rendered frames");
    std::printf("PASS: %.0f Hz fixed-seed replay delivered %d/%d double-clicks (max consecutive frames=%d)\n",
                targetFps, loop.doubleClicksObserved, eventCount, loop.maxConsecutiveDblFrame);
}

void TestDoubleClickClearsAfterSingleRenderedFrame()
{
    MainLoopHarness loop;
    loop.ApplyEvent(ScheduledEvent{.kind = EventKind::LeftDoubleClick, .xPx = 100, .yPx = 100});

    loop.RunFrameBoundary(true);
    Require(loop.lastFrameSawDBClick, "First rendered frame must observe the latched double-click");
    Require(!loop.mouseLButtonDBClick, "Double-click must clear immediately after RenderScene");

    loop.RunFrameBoundary(true);
    Require(!loop.lastFrameSawDBClick, "Second consecutive rendered frame must not observe stale double-click");
    std::printf("PASS: double-click clears immediately after a single rendered frame\n");
}

void TestRapidThreeNotchWheelAccumulation()
{
    MainLoopHarness normalLoop;
    for (int notch = 0; notch < 3; ++notch)
    {
        normalLoop.ApplyEvent(ScheduledEvent{
            .kind         = EventKind::MouseWheel,
            .wheelY       = 1,
            .wheelFlipped = false,
        });
    }
    normalLoop.RunFrameBoundary(true);
    Require(normalLoop.lastFrameWheelDelta == 3, "Normal 3-notch wheel burst must accumulate to +3");
    Require(normalLoop.wheelTotalObserved == 3, "Observed normal wheel total must be +3");

    MainLoopHarness flippedLoop;
    for (int notch = 0; notch < 3; ++notch)
    {
        flippedLoop.ApplyEvent(ScheduledEvent{
            .kind         = EventKind::MouseWheel,
            .wheelY       = 1,
            .wheelFlipped = true,
        });
    }
    flippedLoop.RunFrameBoundary(true);
    Require(flippedLoop.lastFrameWheelDelta == -3, "Flipped 3-notch wheel burst must accumulate to -3");
    Require(flippedLoop.wheelTotalObserved == -3, "Observed flipped wheel total must be -3");
    std::printf("PASS: rapid 3-notch mouse wheel bursts accumulate for normal (+3) and flipped (-3) scrolling\n");
}

void TestSkippedInactiveFrameClearsStaleEdges()
{
    MainLoopHarness loop;
    loop.useWindowMode          = false;
    loop.windowActive           = false;
    loop.hasInactiveFpsOverride = false;

    loop.ApplyEvent(ScheduledEvent{.kind = EventKind::LeftDoubleClick, .xPx = 100, .yPx = 100});
    loop.ApplyEvent(ScheduledEvent{.kind = EventKind::LeftButtonUp, .xPx = 100, .yPx = 100});
    loop.ApplyEvent(ScheduledEvent{.kind = EventKind::MouseMove, .xPx = 140, .yPx = 100});
    Require(loop.mouseLButtonDBClick && loop.mouseLButtonPop, "Edges should latch before frame check");

    loop.RunFrameBoundary(true);
    Require(loop.skippedInactiveFrames == 1, "Inactive fullscreen window must skip RenderScene");
    Require(!loop.mouseLButtonDBClick, "Skipped inactive frame must clear MouseLButtonDBClick");
    Require(!loop.mouseLButtonPop, "Skipped inactive frame must clear moved-off MouseLButtonPop");

    loop.windowActive = true;
    loop.RunFrameBoundary(true);
    Require(!loop.lastFrameSawDBClick, "Returning to active window must not fire phantom double-click");
    Require(!loop.lastFrameSawPop, "Returning to active window must not fire phantom pop");
    std::printf("PASS: skipped inactive frame clears stale double-click and moved-off pop\n");
}

void TestMovedOffPopSurvivesPacingSlicesUntilRender()
{
    MainLoopHarness loop;
    loop.ApplyEvent(ScheduledEvent{.kind = EventKind::LeftButtonUp, .xPx = 200, .yPx = 150});
    loop.ApplyEvent(ScheduledEvent{.kind = EventKind::MouseMove, .xPx = 212, .yPx = 150});

    // Cursor moved during a non-rendering pacing slice; pop must stay latched until render.
    Require(loop.mouseLButtonPop, "MouseLButtonPop must stay latched across non-rendering slices");

    loop.RunFrameBoundary(true);
    Require(loop.lastFrameSawPop, "Rendered frame must observe latched MouseLButtonPop");
    Require(!loop.mouseLButtonPop, "Moved-off MouseLButtonPop must clear after render");

    // Stationary pop at same cursor position stays untouched by cursor-move clear.
    loop.ApplyEvent(ScheduledEvent{.kind = EventKind::LeftButtonUp, .xPx = 212, .yPx = 150});
    loop.RunFrameBoundary(true);
    Require(loop.mouseLButtonPop, "Stationary MouseLButtonPop retains existing behavior when cursor has not moved");
    std::printf("PASS: moved-off MouseLButtonPop survives pacing slices and clears after render\n");
}

void TestFocusLossClearsAllMouseEdgesAndWheel()
{
    MainLoopHarness loop;
    loop.ApplyEvent(ScheduledEvent{.kind = EventKind::LeftDoubleClick, .xPx = 50, .yPx = 50});
    loop.ApplyEvent(ScheduledEvent{.kind = EventKind::LeftButtonUp, .xPx = 50, .yPx = 50});
    loop.ApplyEvent(ScheduledEvent{.kind = EventKind::MouseWheel, .wheelY = 2, .wheelFlipped = false});
    loop.ApplyEvent(ScheduledEvent{.kind = EventKind::FocusLost});

    Require(!loop.mouseLButtonDBClick, "Focus loss must clear MouseLButtonDBClick");
    Require(!loop.mouseLButtonPop, "Focus loss must clear MouseLButtonPop");
    Require(loop.mouseWheel == 0, "Focus loss must clear MouseWheel");
    std::printf("PASS: focus loss clears MouseLButtonDBClick, MouseLButtonPop, and MouseWheel\n");
}
}  // namespace

int main()
{
    constexpr std::array<double, 3> kRefreshRatesHz = {30.0, 60.0, 120.0};
    constexpr std::uint32_t         kFixedSeed      = 0x0A12C0DEu;
    constexpr int                   kEventCount     = 200;

    for (double refreshRateHz : kRefreshRatesHz)
    {
        RunFixedSeedDoubleClickReplay(refreshRateHz, kFixedSeed, kEventCount);
    }

    TestDoubleClickClearsAfterSingleRenderedFrame();
    TestRapidThreeNotchWheelAccumulation();
    TestSkippedInactiveFrameClearsStaleEdges();
    TestMovedOffPopSurvivesPacingSlicesUntilRender();
    TestFocusLossClearsAllMouseEdgesAndWheel();
    return 0;
}
