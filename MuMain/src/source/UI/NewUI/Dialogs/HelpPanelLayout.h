#pragma once
#include "UI/NewUI/Options/OptionsLayout.h"

namespace UI::Help
{
inline constexpr int        Width = 264, Top = 58, RowPitch = 16, Left = (640 - Width) / 2;
inline constexpr std::array ReferenceCounts{25, 16, 24, 18};
inline constexpr int        EntriesPerCard = 10, TutorialWidth = 322;
constexpr int               cardCount(int section)
{
    return (ReferenceCounts[section] + EntriesPerCard - 1) / EntriesPerCard;
}
constexpr int entriesOnCard(int section, int card)
{
    return std::min(EntriesPerCard, ReferenceCounts[section] - card * EntriesPerCard);
}
constexpr Options::Rect arrow(bool next, int width = Width)
{
    return {(640 - width) / 2 + width - (next ? 27 : 85), Top + 6, 19, 18};
}
inline constexpr int ColumnWidth = (Width - 23) / 2;
constexpr int        referenceHeight(int count)
{
    return 39 + ((count + 1) / 2) * RowPitch;
}
constexpr Options::Rect entry(int index, int count)
{
    int rows = (count + 1) / 2;
    return {Left + 10 + (index / rows) * (ColumnWidth + 3), Top + 33 + (index % rows) * RowPitch, ColumnWidth,
            RowPitch - 1};
}
}
