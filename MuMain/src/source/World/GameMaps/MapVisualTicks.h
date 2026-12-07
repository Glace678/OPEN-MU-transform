// Purpose: schedule map visual events at the reference simulation rate.
// Entry points: MapVisualTicks::Consume and Reset.
// Collaborators: world clock and the per-object map simulation state.
// Invariant: repeated samples at a single timestamp never advance the state twice.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace World::Maps
{
class MapVisualTicks
{
public:
    static constexpr double StepMs = 40.0;
    static constexpr std::int64_t MaxCatchUpTicks = 5;

    int Consume(double nowMs) noexcept
    {
        constexpr double MaxClockMs = 1.0e15;
        if (!std::isfinite(nowMs) || nowMs < 0.0 || nowMs > MaxClockMs)
            return 0;

        constexpr double clockToleranceMs = 1.0e-7;
        const auto tick = static_cast<std::int64_t>(std::floor((nowMs + clockToleranceMs) / StepMs));
        if (_lastTick < 0 || tick < _lastTick)
        {
            _lastTick = tick;
            return 1;
        }

        const auto due = std::min(tick - _lastTick, MaxCatchUpTicks);
        _lastTick = tick;
        return static_cast<int>(due);
    }

    void Reset() noexcept { _lastTick = -1; }

private:
    std::int64_t _lastTick = -1;
};
}
