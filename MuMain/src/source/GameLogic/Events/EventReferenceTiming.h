// Purpose: Store scene-time deadlines and 25 Hz pulse phases without frame-scale drift.
// Entry points: EventDeadline and StepAmbientPulse.
// Collaborators: Cursed Temple and the Balgass ambient simulation.
// Invariant: Call pulse progression exactly once on each authorized reference opportunity.
#pragma once

#include <cmath>

namespace GameLogic::Events
{
class EventDeadline
{
public:
    void Arm(double nowMs, double durationMs)
    {
        m_dueMs = nowMs + durationMs;
        m_armed = true;
    }

    void Clear() { m_armed = false; }

    [[nodiscard]] bool Reached(double nowMs) const
    {
        return m_armed && nowMs >= m_dueMs;
    }

private:
    double m_dueMs{};
    bool m_armed = false;
};

inline bool StepAmbientPulse(float& counter, unsigned phase, bool selected)
{
    if (!selected)
        return false;

    // Only the authored modulo-four phase is observable, not the total counter.
    const float previous = std::isfinite(counter) ? std::fmod(counter, 4.0f) : 0.0f;
    counter = previous < 0.0f ? 0.0f : std::fmod(previous + 1.0f, 4.0f);
    return (static_cast<unsigned>(counter) + phase) % 4 == 0;
}
}
