// Purpose: Apply authored caps and Zen fee modes without UI or inventory access.
// Entry points: FinalizeRecipeRate and BaseRecipeZen.
// Collaborators: CMixRecipes, rate program evaluation, and Harmony fee tables.
// Invariant: Apply the recipe cap before the charm bonus; preserve unsigned Zen arithmetic.
#pragma once

#include <algorithm>
#include <cstdint>

namespace GameLogic::Items
{
constexpr int FinalizeRecipeRate(int rate, int recipeCap, bool acceptsCharms, int charmBonus)
{
    rate = std::min(rate, recipeCap);
    if (acceptsCharms)
        rate += charmBonus;
    return std::min(rate, 100);
}

constexpr std::uint32_t BaseRecipeZen(char mode, std::uint32_t listed, int successRate, int harmonyZen)
{
    switch (mode)
    {
        case 'A':
        case 'C':
            return listed;
        case 'B':
            return static_cast<std::uint32_t>(successRate) * listed;
        case 'D':
            return harmonyZen > 0 ? static_cast<std::uint32_t>(harmonyZen) : 0u;
        default:
            return 0u;
    }
}
}
