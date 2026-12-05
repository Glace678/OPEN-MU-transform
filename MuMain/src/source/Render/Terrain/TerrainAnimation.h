#pragma once

#include <cmath>

namespace Render::Terrain
{
inline float WaterScroll(double milliseconds, double period)
{
    return static_cast<float>(std::fmod(milliseconds, period) / period);
}

struct GrassMotion
{
    float amplitude;
    double radiansPerMillisecond;
    float radiansPerTile;

    float At(double milliseconds, int column) const
    {
        constexpr double tau = 6.2831853071795864769;
        const double phase = std::fmod(milliseconds * radiansPerMillisecond, tau);
        return static_cast<float>(std::sin(phase + column * static_cast<double>(radiansPerTile)) * amplitude);
    }
};
}

namespace Render::Terrain
{
// The ripple recurrence is an integer 25 Hz solver, not a velocity. Scaling
// its height at 240 Hz changes damping, speed and even truncates the impulse.
class RippleClock
{
public:
    static constexpr double TickMs = 40.;

    template<class Step>
    void Advance(double nowMs, const Step& step)
    {
        constexpr int maxCatchUp = 5;
        if (!initialized_ || nowMs < lastTick_)
        {
            lastTick_ = nowMs;
            initialized_ = true;
            return;
        }
        if (nowMs - lastTick_ > TickMs * maxCatchUp)
            lastTick_ = nowMs - TickMs * maxCatchUp;
        while (nowMs - lastTick_ >= TickMs - 1e-7)
        {
            lastTick_ += TickMs;
            step(lastTick_);
        }
    }

private:
    double lastTick_ = 0.;
    bool initialized_ = false;
};

template<int Side>
void StepRipple(int* next, const int* current)
{
    for (int y = 1; y < Side - 1; ++y)
        for (int x = 1; x < Side - 1; ++x)
        {
            const int i = y * Side + x;
            const int height = ((current[i + Side] + current[i - Side] + current[i + 1] + current[i - 1]) >> 1) -
                               next[i];
            next[i] = height - (height >> 4);
        }
}
}
