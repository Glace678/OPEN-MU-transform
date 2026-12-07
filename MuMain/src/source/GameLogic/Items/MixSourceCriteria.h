// Purpose: Compare a classified item to the authored recipe constraints.
// Entry points: FitsMixSource for the actual recipe and similarity matchers.
// Collaborators: CMixItem classification and binary Mix.bmd recipe records.
// Invariant: Only the documented five special bits participate in this match.
#pragma once

#include <cstdint>

namespace GameLogic::Items
{
struct MixValueRange
{
    int minimum{};
    int maximum{};
    [[nodiscard]] constexpr bool Contains(int value) const { return minimum <= value && value <= maximum; }
};

struct MixSourceCriteria
{
    MixValueRange itemType;
    MixValueRange level;
    MixValueRange durability;
    MixValueRange option;
    std::uint32_t requiredFlags;
};

struct MixSourceValues
{
    int itemType;
    int level;
    int durability;
    int option;
    std::uint32_t flags;
};

[[nodiscard]] constexpr bool FitsMixSource(MixSourceCriteria criteria, MixSourceValues source,
                                           std::uint32_t allowedFlags)
{
    const auto required = criteria.requiredFlags & allowedFlags;
    return criteria.itemType.Contains(source.itemType) && criteria.level.Contains(source.level)
        && criteria.durability.Contains(source.durability) && criteria.option.Contains(source.option)
        && (source.flags & required) == required;
}
}
