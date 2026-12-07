// Purpose: Provide a reusable 25 Hz clock and presentation-only pet pose sampling.
// Entry points: FixedClock::Advance, Blend, CollectorSpeed and ConsumeInterval.
// Collaborators: Pet movement, loot collection and afterimage presentation.
// Invariant: Move decisions depend on tick time, never on how often a model is drawn.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace GameLogic::Pets
{
class FixedClock
{
public:
    static constexpr double TickMs = 40.0;

    template <class Tick>
    void Advance(double nowMs, Tick step)
    {
        if (!std::isfinite(nowMs))
            return;
        if (!m_ready || nowMs < m_previousMs)
        {
            m_ready = true;
            m_lastTickMs = std::floor(nowMs / TickMs) * TickMs;
            m_previousMs = nowMs;
            return;
        }
        m_previousMs = nowMs;

        constexpr int maxCatchUp = 5;
        if (nowMs - m_lastTickMs >= TickMs * (maxCatchUp + 1))
            m_lastTickMs = (std::floor(nowMs / TickMs) - maxCatchUp) * TickMs;

        while (m_lastTickMs + TickMs <= nowMs + 1.0e-6)
        {
            m_lastTickMs += TickMs;
            step(m_lastTickMs);
        }
    }

    [[nodiscard]] float Blend(double nowMs) const
    {
        if (!m_ready || !std::isfinite(nowMs))
            return 1.0f;
        return static_cast<float>(std::clamp((nowMs - m_lastTickMs) / TickMs, 0.0, 1.0));
    }

private:
    bool m_ready = false;
    double m_previousMs{};
    double m_lastTickMs{};
};

inline float CollectorSpeed(float distance, float startDistance, float speedScale)
{
    if (!std::isfinite(distance) || distance <= std::max(1.0f, startDistance))
        return 0.0f;
    return std::log(distance) * speedScale;
}

inline bool ConsumeInterval(double nowMs, double intervalMs, double& stampMs)
{
    if (nowMs < stampMs)
        stampMs = nowMs;
    if (nowMs - stampMs < intervalMs)
        return false;
    stampMs = nowMs;
    return true;
}

class RenderPose
{
public:
    RenderPose(const float* position, const float* angle)
    {
        std::copy_n(position, 3, m_position.begin());
        std::copy_n(angle, 3, m_angle.begin());
    }

    void Write(float* position, float* angle) const
    {
        std::copy(m_position.begin(), m_position.end(), position);
        std::copy(m_angle.begin(), m_angle.end(), angle);
    }

    [[nodiscard]] RenderPose Sample(const RenderPose& latest, float blend) const
    {
        RenderPose result = latest;
        float distanceSquared = 0.0f;
        for (int axis = 0; axis < 3; ++axis)
        {
            const float change = latest.m_position[axis] - m_position[axis];
            distanceSquared += change * change;
            result.m_position[axis] = std::lerp(m_position[axis], latest.m_position[axis], blend);
            const float turn = std::remainder(latest.m_angle[axis] - m_angle[axis], 360.0f);
            result.m_angle[axis] = m_angle[axis] + turn * blend;
        }
        constexpr float teleportDistance = 800.0f;
        return distanceSquared >= teleportDistance * teleportDistance ? latest : result;
    }

private:
    std::array<float, 3> m_position{};
    std::array<float, 3> m_angle{};
};

// Borrows only the draw pose. Other callers keep the authoritative movement values.
class ScopedDrawPose
{
public:
    ScopedDrawPose(float* position, float* angle, const RenderPose& earlier, float blend)
        : m_position(position), m_angle(angle), m_latest(position, angle)
    {
        earlier.Sample(m_latest, blend).Write(position, angle);
    }

    ~ScopedDrawPose() { m_latest.Write(m_position, m_angle); }
    ScopedDrawPose(const ScopedDrawPose&) = delete;
    ScopedDrawPose& operator=(const ScopedDrawPose&) = delete;

private:
    float* m_position;
    float* m_angle;
    RenderPose m_latest;
};
}
