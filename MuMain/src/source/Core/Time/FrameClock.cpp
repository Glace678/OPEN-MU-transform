// 解析显示策略并以截止时间驱动客户端帧率。
// ResolveFramePolicy 分清设置、显示器上限、后台和垂直同步。
// FrameClock 存储毫秒，但用户指定的帧率单位为 Hz。
// 正常迟到时保持相位；跨过整帧后重定时而不是连续追帧。
// 垂直同步已经限速的帧不再进行第二次等待。
#include "Core/Time/FrameClock.h"

#include <algorithm>
#include <cmath>

namespace Core::Time
{
namespace
{
constexpr double DefaultRefreshRate = 60.0;
constexpr double MinimumFrameRate   = 1.0;

double SanitizedRefreshRate(DisplayRefreshRate refreshRate)
{
    return refreshRate.hertz >= MinimumFrameRate ? refreshRate.hertz : DefaultRefreshRate;
}
}

EffectiveFramePolicy ResolveFramePolicy(const FrameTimingSettings& settings, DisplayRefreshRate displayRefreshRate,
                                        bool isForeground, bool verticalSyncEngaged,
                                        DisplayRefreshRate maximumDisplayRefreshRate)
{
    displayRefreshRate.hertz = SanitizedRefreshRate(displayRefreshRate);

    EffectiveFramePolicy policy;
    policy.displayRefreshRate  = displayRefreshRate;
    policy.verticalSyncEngaged = settings.verticalSync && verticalSyncEngaged;
    policy.maximumRefreshRate = displayRefreshRate.hertz;
    if (maximumDisplayRefreshRate.detected)
        policy.maximumRefreshRate = SanitizedRefreshRate(maximumDisplayRefreshRate);

    if (settings.mode == FrameRateMode::FollowDisplay)
        policy.requestedFrameRate = displayRefreshRate.hertz;
    else if (settings.mode == FrameRateMode::DisplayMaximum)
        policy.requestedFrameRate = policy.maximumRefreshRate;
    else
        policy.requestedFrameRate = std::max(settings.fixedFrameRate, MinimumFrameRate);

    if (!isForeground)
    {
        policy.effectiveFrameRate =
            std::clamp(settings.backgroundFrameRate, MinimumFrameRate, policy.maximumRefreshRate);
        policy.reason             = FrameLimitReason::Background;
        return policy;
    }

    if (settings.verticalSync && verticalSyncEngaged && policy.requestedFrameRate >= displayRefreshRate.hertz)
    {
        policy.effectiveFrameRate      = displayRefreshRate.hertz;
        policy.verticalSyncPacesFrames = true;
        policy.reason                  = FrameLimitReason::VerticalSync;
        return policy;
    }

    policy.effectiveFrameRate = std::min(policy.requestedFrameRate, policy.maximumRefreshRate);
    policy.reason =
        displayRefreshRate.detected ? FrameLimitReason::FrameLimiter : FrameLimitReason::DisplayRefreshFallback;
    return policy;
}

bool HasUnevenVSyncCadence(const EffectiveFramePolicy& policy)
{
    if (!policy.verticalSyncEngaged || policy.verticalSyncPacesFrames || policy.effectiveFrameRate <= 0.0 ||
        policy.displayRefreshRate.hertz <= policy.effectiveFrameRate)
    {
        return false;
    }

    const double displayIntervalsPerFrame = policy.displayRefreshRate.hertz / policy.effectiveFrameRate;
    constexpr double cadenceToleranceIntervals = 0.01;
    const auto nearestInterval = std::round(displayIntervalsPerFrame);
    return std::abs(displayIntervalsPerFrame - nearestInterval) > cadenceToleranceIntervals;
}

std::string_view ToString(FrameLimitReason reason)
{
    switch (reason)
    {
        case FrameLimitReason::FrameLimiter:
            return "frame limiter";
        case FrameLimitReason::VerticalSync:
            return "vertical sync";
        case FrameLimitReason::DisplayRefreshFallback:
            return "display refresh unavailable; using 60 Hz";
        case FrameLimitReason::Background:
            return "background frame limit";
        case FrameLimitReason::Uncapped:
            return "uncapped";
    }

    return "unknown";
}

void FrameClock::SetTargetFps(double framesPerSecond)
{
    if (framesPerSecond < 0.0)
    {
        m_targetFps       = -1.0;
        m_frameIntervalMs = 0.0;
    }
    else if (framesPerSecond > 0.0 && std::isfinite(framesPerSecond))
    {
        m_targetFps       = framesPerSecond;
        m_frameIntervalMs = 1000.0 / framesPerSecond;
    }
    else
    {
        return;
    }

    m_nextDeadlineMs = FirstFrameDeadline;
}

void FrameClock::UpdateCurrentTime(double nowMs)
{
    if (!std::isfinite(nowMs))
    {
        return;
    }

    if (nowMs < m_currentTimeMs)
    {
        Reset(nowMs);
        return;
    }

    m_currentTimeMs = nowMs;
}

bool FrameClock::ShouldRenderNextFrame() const
{
    constexpr double DeadlineToleranceMs = 0.001;
    return m_frameIntervalMs <= 0.0 || m_nextDeadlineMs == FirstFrameDeadline ||
           m_currentTimeMs + DeadlineToleranceMs >= m_nextDeadlineMs;
}

void FrameClock::MarkFrameRendered()
{
    m_lastRenderTimeMs = m_currentTimeMs;
    if (m_frameIntervalMs <= 0.0)
    {
        m_nextDeadlineMs = FirstFrameDeadline;
        return;
    }

    if (m_nextDeadlineMs == FirstFrameDeadline)
    {
        m_nextDeadlineMs = m_currentTimeMs + m_frameIntervalMs;
        return;
    }

    m_nextDeadlineMs += m_frameIntervalMs;

    // A long stall should not trigger a burst of catch-up frames. Keep the
    // phase for ordinary late frames, but resynchronize once an entire
    // interval was missed.
    if (ShouldRenderNextFrame())
    {
        m_nextDeadlineMs = m_currentTimeMs + m_frameIntervalMs;
    }
}

double FrameClock::GetCurrentFrameTime() const
{
    return std::max(0.0, m_currentTimeMs - m_lastRenderTimeMs);
}

double FrameClock::GetTimeUntilNextFrame() const
{
    if (m_frameIntervalMs <= 0.0 || m_nextDeadlineMs == FirstFrameDeadline)
    {
        return 0.0;
    }

    return std::max(0.0, m_nextDeadlineMs - m_currentTimeMs);
}

void FrameClock::Reset(double nowMs)
{
    m_currentTimeMs    = nowMs;
    m_lastRenderTimeMs = nowMs;
    m_nextDeadlineMs   = FirstFrameDeadline;
}
}
