// Pixel measurements belong to the active UI font and scaling service, not to Core utilities.
#include "stdafx.h"
#include "Core/Platform/GameTextDC.h"
#include "Core/Text/TextLineWrap.h"
#include "Core/Utilities/UsefulDef.h"
#include "UI/Legacy/UIControls.h"
#include <cmath>

bool ReduceStringByPixel(LPTSTR lpszDst, int nDstSize, LPCTSTR lpszSrc, int nPixel)
{
    if (lpszDst == nullptr || lpszSrc == nullptr || nDstSize <= 0)
        return false;
    SIZE size;
    MuGameTextExtent(g_pRenderText->GetFontDC(), lpszSrc, lstrlen(lpszSrc), &size);
    const float screenScale = g_fScreenRate_x > 0 ? g_fScreenRate_x : 1.0f;
    int         nSrcWidth   = int(size.cx / screenScale);

    if (nSrcWidth <= nPixel)
    {
        ::wcsncpy(lpszDst, lpszSrc, nDstSize - 1);
        lpszDst[nDstSize - 1] = '\0';
        return false;
    }

    ::wmemset(lpszDst, L'\0', nDstSize);
    constexpr int EllipsisLength = 3;
    if (nDstSize <= EllipsisLength)
    {
        std::fill_n(lpszDst, nDstSize - 1, L'.');
        return true;
    }
    ::CutText3(lpszSrc, lpszDst, nPixel - 6, 1, nDstSize);
    lpszDst[nDstSize - 4] = L'\0';  // reserve room for L"..."
    ::wcscat(lpszDst, L"...");
    return true;
}

int DivideStringByPixel(wchar_t* alpszDst, int nDstRow, int nDstColumn, const wchar_t* lpszSrc, int nPixelPerLine,
                        bool bSpaceInsert, const wchar_t szNewlineChar)
{
    const auto measure = [](const wchar_t* text, std::size_t length) {
        SIZE size{};
        MuGameTextExtent(g_pRenderText->GetFontDC(), text, static_cast<int>(length), &size);
        const float screenScale = g_fScreenRate_x > 0 ? g_fScreenRate_x : 1.0f;
        return static_cast<int>(std::ceil(size.cx / screenScale));
    };
    return WrapTextToBuffer(lpszSrc, alpszDst, nDstRow, nDstColumn, nPixelPerLine, measure, bSpaceInsert,
                            szNewlineChar);
}
