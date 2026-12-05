#include "Core/Platform/GameTextDC.h"
#include "Core/Platform/BundledFonts.h"
#include <algorithm>
#include <array>
#include <cwchar>

HFONT MuCreateGameFont(int height, int weight)
{
    // Windows uses HFONT only as a selectable descriptor for height/weight.
    // No native font ever measures or draws the text, including missing glyphs.
    return CreateFontW(std::clamp(height, 1, 256), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, mu::pixel::kFamily);
}
namespace
{
struct RoleEntry
{
    HFONT                 handle{};
    Core::Text::LabelFont font;
};
std::array<RoleEntry, 4> roles{};
}
HFONT MuConfigureFontRole(Core::Text::FontRole role, HFONT handle, int height, int weight)
{
    if (!handle)
        handle = MuCreateGameFont(height, weight);
    roles[static_cast<unsigned>(role)] = {handle, {std::clamp(height, 1, 256), weight >= FW_SEMIBOLD}};
    return handle;
}
void MuReleaseFontRole(HFONT& handle)
{
    if (!handle)
        return;
    for (auto& entry : roles)
        if (entry.handle == handle)
            entry = {};
    DeleteObject(reinterpret_cast<HGDIOBJ>(handle));
    handle = nullptr;
}
Core::Text::LabelFont MuResolveFontRole(HFONT handle, Core::Text::LabelFont fallback)
{
    if (handle)
        for (const auto& entry : roles)
            if (entry.handle == handle)
                return entry.font;
    return fallback;
}
#ifdef _WIN32
Core::Text::LabelFont MuSelectedLabelFont(HDC dc)
{
    LOGFONTW lf{};
    if (dc && GetObjectW(GetCurrentObject(dc, OBJ_FONT), sizeof(lf), &lf) == sizeof(lf))
        return MuResolveFontRole(reinterpret_cast<HFONT>(GetCurrentObject(dc, OBJ_FONT)),
                                 {std::clamp(int(lf.lfHeight), 1, 256), lf.lfWeight >= FW_SEMIBOLD});
    return {};
}
namespace
{
mu::pixel::Color bgr(COLORREF c)
{
    return {GetBValue(c), GetGValue(c), GetRValue(c)};
}
}
BOOL MuGameTextOutAt(HDC dc, int x, int y, std::wstring_view text, Core::Text::LabelFont font)
{
    if (!dc)
        return FALSE;
    DIBSECTION dib{};
    if (GetObjectW(GetCurrentObject(dc, OBJ_BITMAP), sizeof(dib), &dib) != sizeof(dib) || !dib.dsBm.bmBits ||
        dib.dsBm.bmBitsPixel != 24)
        return FALSE;
    // The game owns one dedicated top-down DIB (CUIRenderTextOriginal::Create, negative biHeight).
    // GetObject may normalize DIBSECTION heights; do not infer storage orientation from its sign.
    const int stride = dib.dsBm.bmWidthBytes, h = dib.dsBm.bmHeight;
    auto*     data = static_cast<std::uint8_t*>(dib.dsBm.bmBits);
    Core::Text::PaintLabel(text, font, {data, int(dib.dsBm.bmWidth), h, stride}, x, y, bgr(GetTextColor(dc)),
                           bgr(GetBkColor(dc)));
    return TRUE;
}
#endif

BOOL MuGameTextExtent(HDC dc, LPCWSTR text, int n, LPSIZE size)
{
    if (!size || (!text && n != 0))
        return FALSE;
    const auto              font = MuSelectedLabelFont(dc);
    const std::wstring_view value{text ? text : L"", n < 0 ? std::wcslen(text) : static_cast<std::size_t>(n)};
    size->cy = font.height;
    size->cx = Core::Text::MeasureLabel(value, font);
    return TRUE;
}
BOOL MuGameTextOut(HDC dc, int x, int y, LPCWSTR text, int n)
{
    if (!dc || !text)
        return FALSE;
    return MuGameTextOutAt(dc, x, y, {text, n < 0 ? std::wcslen(text) : static_cast<std::size_t>(n)},
                           MuSelectedLabelFont(dc));
}
