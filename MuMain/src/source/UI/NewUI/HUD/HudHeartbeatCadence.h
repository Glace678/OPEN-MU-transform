// Purpose: keep the low-health warning independent of drawing and refresh rate.
// Entry point: an update consumes at most one beat, never a backlog.
// Invariant: the first low-health sample after a recovery starts a new cadence.
#pragma once
#include <cstdint>

namespace UI::HUD
{
class HeartbeatCadence
{
public:
    bool Update(std::uint32_t now, std::uint32_t life, std::uint32_t maximum)
    {
        if (life == 0 || std::uint64_t{life} * 5 >= maximum)
        {
            active_ = false;
            return false;
        }
        if (active_ && now - last_ < 1000u)
            return false;
        active_ = true;
        last_ = now;
        return true;
    }

private:
    bool active_{};
    std::uint32_t last_{};
};
}
