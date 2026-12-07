// 职责：保留有序多条件飘带策略的首个匹配。
// 入口：RibbonRule 与 FirstRibbonRule。
// 上游：关节出生与移动。
// 下游：条件判断和对应动作。
// 不变量：不匹配不修改槽；原有条件编译与优先级不变。
#pragma once
#include "Outcome.h"
#include <type_traits>
#include <cstddef>
namespace EffectFamilies
{
template <class Frame> struct RibbonVariant
{
    bool (*test)(const Frame&);
    Outcome (*apply)(Frame&);
};
template <class Frame, auto Method, class Predicate> constexpr RibbonVariant<Frame> RibbonRule(Predicate target)
{
    return {target, [](Frame& f) {
                if constexpr (std::is_void_v<decltype((f.*Method)())>)
                {
                    (f.*Method)();
                    return Outcome::Resume;
                }
                else
                    return (f.*Method)();
            }};
}
template <class Frame, std::size_t N> Outcome FirstRibbonRule(Frame& frame, const RibbonVariant<Frame> (&rules)[N])
{
    for (const auto& rule : rules)
        if (rule.test(frame))
            return rule.apply(frame);
    return Outcome::Resume;
}
}
