#include "Core/Platform/GameTextDC.h"
#include "Core/Platform/BundledFonts.h"
#include <algorithm>
#include <cwchar>

HFONT MuCreateGameFont(int height, int weight)
{
    // Windows uses HFONT only as a selectable descriptor for height/weight.
    // No native font ever measures or draws the text, including missing glyphs.
    return CreateFontW(std::clamp(height, 1, 256), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, mu::pixel::kFamily);
}
#ifdef _WIN32
namespace
{
struct Style
{
    int  height{16};
    bool bold{};
};
Style style(HDC dc)
{
    LOGFONTW lf{};
    if (dc && GetObjectW(GetCurrentObject(dc, OBJ_FONT), sizeof(lf), &lf) == sizeof(lf))
        return {std::clamp(int(lf.lfHeight), 1, 256), lf.lfWeight >= FW_SEMIBOLD};
    return {};
}
mu::pixel::Color bgr(COLORREF c)
{
    return {GetBValue(c), GetGValue(c), GetRValue(c)};
}
}
BOOL MuGameTextExtent(HDC dc, LPCWSTR text, int n, LPSIZE size)
{
    if (!size || (!text && n != 0))
        return FALSE;
    const auto s = style(dc);
    size->cy     = s.height;
    size->cx =
        mu::pixel::Measure(mu::pixel::GameAtlas(), mu::pixel::ActiveRegion(),
                           {text ? text : L"", n < 0 ? std::wcslen(text) : static_cast<std::size_t>(n)}, s.height);
    return TRUE;
}
BOOL MuGameTextOut(HDC dc, int x, int y, LPCWSTR text, int n)
{
    if (!dc || !text)
        return FALSE;
    DIBSECTION dib{};
    if (GetObjectW(GetCurrentObject(dc, OBJ_BITMAP), sizeof(dib), &dib) != sizeof(dib) || !dib.dsBm.bmBits ||
        dib.dsBm.bmBitsPixel != 24)
        return FALSE;
    const auto s      = style(dc);
    // The game owns one dedicated top-down DIB (CUIRenderTextOriginal::Create, negative biHeight).
    // GetObject may normalize DIBSECTION heights; do not infer storage orientation from its sign.
    const int stride = dib.dsBm.bmWidthBytes, h = dib.dsBm.bmHeight;
    auto* data = static_cast<std::uint8_t*>(dib.dsBm.bmBits);
    mu::pixel::Paint(mu::pixel::GameAtlas(), mu::pixel::ActiveRegion(),
                     {text, n < 0 ? std::wcslen(text) : static_cast<std::size_t>(n)}, s.height, s.bold,
                     {data, int(dib.dsBm.bmWidth), h, stride}, x, y, bgr(GetTextColor(dc)), bgr(GetBkColor(dc)));
    return TRUE;
}
#endif
