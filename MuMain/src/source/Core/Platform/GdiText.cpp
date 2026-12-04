// Portable selectable DC / 24-bit DIB storage. Pixel glyphs and their metrics
// are shared bit-for-bit with the Windows adapter, independent of installed fonts.
#ifndef _WIN32
#include "Core/Platform/GameTextDC.h"
#include "Core/Platform/BundledFonts.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <vector>
namespace
{
enum class MuGdiKind : unsigned
{
    Font   = 0x464F4E54,
    Bitmap = 0x424D5031,
    Dc     = 0x44432020
};
struct MuGdiObject
{
    MuGdiKind kind;
};
struct MuGdiFont : MuGdiObject
{
    int  cellHeight;
    bool bold;
};
struct MuGdiBitmap : MuGdiObject
{
    int               width  = 0;
    int               height = 0;  // rows; stored top-down like a negative-height DIB
    int               pitch  = 0;  // bytes per row, DWORD-aligned like a DIB
    std::vector<BYTE> pixels;
};

struct MuGdiDC : MuGdiObject
{
    MuGdiBitmap* bitmap    = nullptr;
    MuGdiFont*   font      = nullptr;
    COLORREF     textColor = RGB(255, 255, 255);
    COLORREF     bkColor   = RGB(0, 0, 0);
};

template <typename T> T* AsGdi(void* handle, MuGdiKind kind)
{
    auto* obj = static_cast<MuGdiObject*>(handle);
    return (obj && obj->kind == kind) ? static_cast<T*>(obj) : nullptr;
}

}

HFONT CreateFontW(int height, int, int, int, int weight, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD,
                  LPCWSTR)
{
    return reinterpret_cast<HFONT>(new MuGdiFont{{MuGdiKind::Font}, std::clamp(height, 1, 256), weight >= FW_SEMIBOLD});
}
HBITMAP CreateDIBSection(HDC /*hdc*/, const BITMAPINFO* pbmi, UINT /*usage*/, void** ppvBits, HANDLE /*hSection*/,
                         DWORD /*offset*/)
{
    if (ppvBits)
        *ppvBits = nullptr;
    if (!pbmi || pbmi->bmiHeader.biBitCount != 24)
        return nullptr;

    const int width  = static_cast<int>(pbmi->bmiHeader.biWidth);
    const int height = static_cast<int>(std::abs(pbmi->bmiHeader.biHeight));
    if (width <= 0 || height <= 0)
        return nullptr;

    auto* bitmap   = new MuGdiBitmap();
    bitmap->kind   = MuGdiKind::Bitmap;
    bitmap->width  = width;
    bitmap->height = height;
    bitmap->pitch  = ((width * 24 + 31) & ~31) >> 3;
    bitmap->pixels.assign(static_cast<size_t>(bitmap->pitch) * height, 0);

    if (ppvBits)
        *ppvBits = bitmap->pixels.data();
    return reinterpret_cast<HBITMAP>(bitmap);
}

HDC CreateCompatibleDC(HDC /*hdc*/)
{
    auto* dc = new MuGdiDC();
    dc->kind = MuGdiKind::Dc;
    return reinterpret_cast<HDC>(dc);
}

BOOL DeleteDC(HDC hdc)
{
    auto* dc = AsGdi<MuGdiDC>(hdc, MuGdiKind::Dc);
    if (!dc)
        return FALSE;
    delete dc;
    return TRUE;
}

namespace
{
BOOL DeleteGdiObject(void* handle)
{
    auto* obj = static_cast<MuGdiObject*>(handle);
    if (!obj)
        return FALSE;
    switch (obj->kind)
    {
        case MuGdiKind::Font:
            delete static_cast<MuGdiFont*>(obj);
            return TRUE;
        case MuGdiKind::Bitmap:
            delete static_cast<MuGdiBitmap*>(obj);
            return TRUE;
        // A DC is not a GDI object; deleting it here would be a caller bug.
        case MuGdiKind::Dc:
            return FALSE;
    }
    return FALSE;
}

HGDIOBJ SelectIntoDC(HDC hdc, void* handle)
{
    auto* dc  = AsGdi<MuGdiDC>(hdc, MuGdiKind::Dc);
    auto* obj = static_cast<MuGdiObject*>(handle);
    if (!dc || !obj)
        return nullptr;
    switch (obj->kind)
    {
        case MuGdiKind::Font: {
            auto* prev = dc->font;
            dc->font   = static_cast<MuGdiFont*>(obj);
            return reinterpret_cast<HGDIOBJ>(prev);
        }
        case MuGdiKind::Bitmap: {
            auto* prev = dc->bitmap;
            dc->bitmap = static_cast<MuGdiBitmap*>(obj);
            return reinterpret_cast<HGDIOBJ>(prev);
        }
        case MuGdiKind::Dc:
            return nullptr;
    }
    return nullptr;
}
}

BOOL DeleteObject(HFONT hObject)
{
    return DeleteGdiObject(hObject);
}
BOOL DeleteObject(HGDIOBJ hObject)
{
    return DeleteGdiObject(hObject);
}
BOOL DeleteObject(HBITMAP hObject)
{
    return DeleteGdiObject(hObject);
}
BOOL DeleteObject(HBRUSH hObject)
{
    return DeleteGdiObject(hObject);
}

HGDIOBJ SelectObject(HDC hdc, HGDIOBJ h)
{
    return SelectIntoDC(hdc, h);
}
HGDIOBJ SelectObject(HDC hdc, HBITMAP h)
{
    return SelectIntoDC(hdc, h);
}
HGDIOBJ SelectObject(HDC hdc, HFONT h)
{
    return SelectIntoDC(hdc, h);
}

COLORREF SetBkColor(HDC hdc, COLORREF color)
{
    auto* dc = AsGdi<MuGdiDC>(hdc, MuGdiKind::Dc);
    if (!dc)
        return 0;
    const COLORREF prev = dc->bkColor;
    dc->bkColor         = color;
    return prev;
}

COLORREF SetTextColor(HDC hdc, COLORREF color)
{
    auto* dc = AsGdi<MuGdiDC>(hdc, MuGdiKind::Dc);
    if (!dc)
        return 0;
    const COLORREF prev = dc->textColor;
    dc->textColor       = color;
    return prev;
}

BOOL MuGameTextExtent(HDC hdc, LPCWSTR text, int n, LPSIZE size)
{
    if (!size || (!text && n != 0))
        return FALSE;
    auto*      dc     = AsGdi<MuGdiDC>(hdc, MuGdiKind::Dc);
    const auto height = dc && dc->font ? dc->font->cellHeight : 16;
    size->cy          = height;
    size->cx = mu::pixel::Measure(mu::pixel::GameAtlas(), mu::pixel::ActiveRegion(),
                                  {text ? text : L"", n < 0 ? std::wcslen(text) : static_cast<std::size_t>(n)}, height);
    return TRUE;
}

BOOL MuGameTextOut(HDC hdc, int x, int y, LPCWSTR text, int n)
{
    auto* dc = AsGdi<MuGdiDC>(hdc, MuGdiKind::Dc);
    if (!dc || !dc->bitmap || !dc->font || !text)
        return FALSE;
    auto& bmp = *dc->bitmap;
    auto  bgr = [](COLORREF c) -> mu::pixel::Color { return {GetBValue(c), GetGValue(c), GetRValue(c)}; };
    mu::pixel::Paint(mu::pixel::GameAtlas(), mu::pixel::ActiveRegion(),
                     {text, n < 0 ? std::wcslen(text) : static_cast<std::size_t>(n)}, dc->font->cellHeight,
                     dc->font->bold, {bmp.pixels.data(), bmp.width, bmp.height, bmp.pitch}, x, y, bgr(dc->textColor),
                     bgr(dc->bkColor));
    return TRUE;
}
// The portable GDI spellings remain usable by out-of-tree callers.
BOOL GetTextExtentPoint32W(HDC dc, LPCWSTR t, int n, LPSIZE z)
{
    return MuGameTextExtent(dc, t, n, z);
}
BOOL TextOut(HDC dc, int x, int y, LPCWSTR t, int n)
{
    return MuGameTextOut(dc, x, y, t, n);
}
#endif
