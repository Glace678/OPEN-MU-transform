// Purpose: wrap dialog body rows without measuring or splitting half of a Unicode cluster.
// Entry point: AppendDialogRows constructs the owning dialog's native row objects.
// Every iteration consumes at least one cluster even when a glyph exceeds the box width.
#pragma once
#include "Core/Text/UnicodeScalar.h"
#include "Core/Platform/GameTextDC.h"
#include "UI/Legacy/UIControls.h"
#include <memory>
#include <type_traits>

namespace UI::Dialogs
{
struct LineCut { std::size_t length{}, next{}; };
inline LineCut FitDialogRow(std::wstring_view text, int width, bool words)
{
    const float scale = g_fScreenRate_x > 0.f ? g_fScreenRate_x : 1.f;
    for (std::size_t start = 0; start < text.size();)
    {
        const auto end = Core::Text::ClusterEnd(text, start);
        SIZE measured{};
        MuGameTextExtent(g_pRenderText->GetFontDC(), text.data(), static_cast<int>(end), &measured);
        if (static_cast<int>(measured.cx / scale) <= width)
        {
            start = end;
            continue;
        }
        if (!start)
            return {end, end};
        if (words)
        {
            const auto space = text.rfind(L' ', start);
            if (space != 0 && space != text.npos)
                return {space, space + 1};
        }
        return {start, start};
    }
    return {text.size(), text.size()};
}

template <class Rows>
int AppendDialogRows(Rows& output, std::wstring_view source, int width, DWORD color, BYTE font, bool words)
{
    int count = 0;
    do
    {
        const auto cut = FitDialogRow(source, width, words);
        auto row = std::make_unique<std::remove_pointer_t<typename Rows::value_type>>();
        row->strMsg = source.substr(0, cut.length);
        row->dwColor = color;
        row->byFontType = font;
        output.push_back(row.get());
        row.release();
        ++count;
        source.remove_prefix(cut.next);
    } while (!source.empty());
    return count;
}
} // namespace UI::Dialogs
