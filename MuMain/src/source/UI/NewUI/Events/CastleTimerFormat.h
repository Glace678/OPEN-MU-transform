// Purpose: Format Blood Castle and Chaos Castle countdown text and imminence state.
// Entry points: SEASON3B::FormatCastleCountdown.
// Collaborators: CNewUIBloodCastle::SetTime and CNewUIChaosCastleTime::SetTime.
// Invariant: Preserves the leading space in " %.2d:%.2d:%.2d", (int)worldTime % 60, and minutes < 5 imminence.
#pragma once

#include <cwchar>
#include <iterator>

namespace SEASON3B
{
inline bool FormatCastleCountdown(wchar_t (&outText)[256], int timeSeconds, double worldTime)
{
    constexpr int kImminenceThresholdMinutes = 5;

    const int remainingMinutes = timeSeconds / 60;
    const int remainingSecPart = timeSeconds % 60;
    const int subSecondTicks   = static_cast<int>(worldTime) % 60;

    // Keep the leading space: the legacy Blood/Chaos Castle HUD layout relies on this horizontal offset.
    std::swprintf(outText, std::size(outText), L" %.2d:%.2d:%.2d", remainingMinutes, remainingSecPart, subSecondTicks);

    return remainingMinutes < kImminenceThresholdMinutes;
}
}  // namespace SEASON3B
