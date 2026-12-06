// 职责：把渲染帧的时间增量分配给 25 Hz 物理刻；布料与群落共用。
// 不变量：重复采样不走时；长时间中断跳过过旧刻，只重放最后五刻，保留小数相位。
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mu::physics
{
class FixedStep
{
public:
    static constexpr double period = 0.04;
    static constexpr int maxCatchUp = 5;
    using Tick = std::uint64_t;

    void reset() { tick_ = 0; phase_ = 0.; }

    // 新对象继承世界的刻边界，不补算出生前的运动。
    void align(double seconds)
    {
        reset();
        if (!valid(seconds)) return;
        const double ticks = seconds / period;
        tick_ = static_cast<Tick>(std::floor(ticks + rounding));
        phase_ = std::max(0., ticks - static_cast<double>(tick_));
    }

    template<class Step>
    int advance(double elapsedSeconds, Step&& step)
    {
        if (!valid(elapsedSeconds)) return 0;
        const double ticks = phase_ + elapsedSeconds / period;
        const auto due = static_cast<Tick>(std::floor(ticks + rounding));
        phase_ = std::max(0., ticks - static_cast<double>(due));
        const auto count = (std::min)(due, static_cast<Tick>(maxCatchUp));
        tick_ += due - count;
        for (Tick index = 0; index < count; ++index)
            step(++tick_);
        return static_cast<int>(count);
    }

    float alpha() const { return static_cast<float>(phase_); }
    Tick tick() const { return tick_; }
    static double milliseconds(Tick tick) { return static_cast<double>(tick) * 40.; }

private:
    // 只吸收边界舍入误差；拒绝非有限时间和不可表示的异常时钟。
    static bool valid(double seconds) { return seconds >= 0. && seconds < 1.e14; }
    static constexpr double rounding = 1.e-9;
    double phase_{};
    Tick tick_{};
};
}
