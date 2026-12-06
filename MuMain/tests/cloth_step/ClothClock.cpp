// 职责：检查固定时钟的相位、异常输入与长暂停后的丢刻策略。
// 不变量：同一时刻多次绘制绝不补刻；暂停后保留真实的刻编号。
#include "Engine/Physics/FixedStep.h"
#include <array>
#include <cmath>
#include <limits>

int main()
{
    using Clock = mu::physics::FixedStep;
    Clock clock;
    clock.align(0.023);
    if (std::abs(clock.alpha() - 0.575f) > 1.e-5f) return 1;
    std::array<Clock::Tick, 8> ticks{};
    int count = 0;
    auto record = [&](auto tick) { ticks[count++] = tick; };
    if (clock.advance(0.017, record) != 1 || ticks[0] != 1) return 1;
    if (clock.advance(0., record) || clock.alpha() != 0.f) return 1;
    if (clock.advance(std::numeric_limits<double>::infinity(), record) || clock.advance(-1., record)) return 1;
    if (clock.advance(2.5, record) != 5 || count != 6 || ticks[1] != 59 || ticks[5] != 63) return 1;
    if (std::abs(clock.alpha() - 0.5f) > 1.e-5f) return 1;
    clock.reset();
    if (clock.tick() || clock.alpha()) return 1;
    return 0;
}
