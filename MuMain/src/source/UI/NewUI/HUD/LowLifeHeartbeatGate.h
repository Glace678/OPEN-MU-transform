// Purpose: Throttle low-life heartbeat audio to deterministic wall-clock ticks.
// Entry points: Step evaluates current/max life at nowMs; Reset clears timer state.
// Collaborators: CNewUIMainFrameWindow::UpdateLowLifeHeartbeat.
// Invariant: Render paths never emit heartbeat audio; intervals are >= 1000 ms.
#pragma once

#include <cstdint>

namespace UI::HUD
{
class LowLifeHeartbeatGate
{
public:
    static constexpr std::uint64_t IntervalMs = 1000;

    bool Step(int life, int maxLife, std::uint64_t nowMs)
    {
        if (maxLife <= 0 || life <= 0 ||
            static_cast<std::int64_t>(life) * 5 >= static_cast<std::int64_t>(maxLife))
        {
            armed_ = false;
            return false;
        }
        if (!armed_ || nowMs < lastPlayedMs_ || nowMs - lastPlayedMs_ >= IntervalMs)
        {
            armed_ = true;
            lastPlayedMs_ = nowMs;
            return true;
        }
        return false;
    }

    void Reset()
    {
        armed_ = false;
        lastPlayedMs_ = 0;
    }

private:
    std::uint64_t lastPlayedMs_{};
    bool armed_{};
};
} // namespace UI::HUD
