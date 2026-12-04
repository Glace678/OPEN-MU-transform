#pragma once
#include "UI/NewUI/Options/OptionsLayout.h"

namespace UI::Help
{
inline constexpr int Width = 322, Top = 58, RowPitch = 16, Left = (640 - Width) / 2;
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
