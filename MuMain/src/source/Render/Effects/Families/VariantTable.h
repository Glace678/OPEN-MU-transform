// 职责：按常数子类型选择动作，不展开大型运行时 switch。
// 入口：SortVariants 与 PickVariant。
// 上游：粒子、模型、飘带的策略族。
// 下游：具名的子类型行为。
// 不变量：排序在编译期完成，未知类型回到原收尾。
#pragma once
#include <algorithm>
#include <array>
#include <utility>
namespace EffectFamilies
{
template <class F, std::size_t N> constexpr auto SortVariants(const std::pair<int, F> (&items)[N])
{
    auto result = std::to_array(items);
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return result;
}

template <class Index> auto PickVariant(const Index& index, int key)
{
    auto it =
        std::lower_bound(index.begin(), index.end(), key, [](const auto& entry, int k) { return entry.first < k; });
    using Fn = typename Index::value_type::second_type;
    return it != index.end() && it->first == key ? it->second : Fn{};
}
}
