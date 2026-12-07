// Purpose: adapt legacy label buffers to the bounded measured text cache.
// Entry points: CutStr and CutText3.
// Collaborators: game text measurement, current glyph atlas, and WrappedTextCache.
// Invariant: cache keys reflect all metrics used by the active renderer.
#include "stdafx.h"
#include "UI/Legacy/UIControls.h"
#include "UI/Legacy/WrappedTextCache.h"
#include "Core/Platform/BundledFonts.h"
#include "Core/Platform/GameTextDC.h"
#include <bit>
#include <cmath>

namespace UI::Text
{
thread_local std::uintptr_t selectedFont{};
void SelectLegacyWrapFont(HFONT font)
{
    selectedFont = reinterpret_cast<std::uintptr_t>(font);
}
}

int CutStr(const wchar_t* pszSrcText, wchar_t* pTextOut, const int iTargetPixelWidth, const int iMaxOutLine,
           const int iOutStrLength, const int iFirstLineTab /* = 0 */)
{
    if (iFirstLineTab < 0)
        return 0;
    const float screenScale = g_fScreenRate_x > 0 ? g_fScreenRate_x : 1.0f;
    const auto  measure     = [screenScale](const wchar_t* text, std::size_t length) {
        SIZE size{};
        MuGameTextExtent(g_pRenderText->GetFontDC(), text, static_cast<int>(length), &size);
        return static_cast<int>(std::ceil(size.cx / screenScale));
    };
    constexpr int RightPaddingPixels = 5;
    const int     width = iTargetPixelWidth - static_cast<int>(std::ceil(RightPaddingPixels / screenScale));
    const auto font = MuSelectedLabelFont(g_pRenderText->GetFontDC());
    thread_local UI::Text::WrappedTextCache cache;
    const UI::Text::WrapMetrics metrics{UI::Text::selectedFont, mu::pixel::Revision(),
                                        std::bit_cast<std::uint32_t>(screenScale), font.height, font.bold};
    return cache.Wrap(pszSrcText, pTextOut, {iMaxOutLine, iOutStrLength, width, iFirstLineTab}, metrics, measure);
}

int CutText3(const wchar_t* pszText, wchar_t* pTextOut, const int TargetWidth, const int iMaxOutLine,
             const int iOutStrLength, const int iFirstLineTab, const BOOL bReverseWrite)
{
    return CutStr(pszText, pTextOut, TargetWidth, iMaxOutLine, iOutStrLength, iFirstLineTab);
}
