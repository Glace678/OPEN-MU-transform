// Portable selectable DC / 24-bit DIB storage. Pixel glyphs and their metrics
// are shared bit-for-bit with the Windows adapter, independent of installed fonts.
#ifndef _WIN32
#include "Core/Platform/GameTextDC.h"
#include "Core/Platform/BundledFonts.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <limits>
#include <memory>
#include <new>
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
    int                     width  = 0;
    int                     height = 0;  // rows; stored top-down like a negative-height DIB
    int                     pitch  = 0;  // bytes per row, DWORD-aligned like a DIB
    std::unique_ptr<BYTE[]> pixels;
};

MuGdiFont& StockFont()
{
    static MuGdiFont stockFont{{MuGdiKind::Font}, 0, false};
    return stockFont;
}

MuGdiBitmap& StockBitmap()
{
    static MuGdiBitmap stockBitmap{{MuGdiKind::Bitmap}, 0, 0, 0, {}};
    return stockBitmap;
}

bool IsStockObject(const MuGdiObject* obj)
{
    return obj == &StockFont() || obj == &StockBitmap();
}

struct MuGdiDC : MuGdiObject
{
    MuGdiBitmap* bitmap    = &StockBitmap();
    MuGdiFont*   font      = &StockFont();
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

    constexpr std::int64_t kMaxDimensionPx = static_cast<std::int64_t>(std::numeric_limits<int>::max());
    const std::int64_t     rawWidthPx      = static_cast<std::int64_t>(pbmi->bmiHeader.biWidth);
    const std::int64_t     rawHeightPx     = static_cast<std::int64_t>(pbmi->bmiHeader.biHeight);
    if (rawWidthPx <= 0 || rawWidthPx > kMaxDimensionPx || rawHeightPx == 0 ||
        rawHeightPx < -kMaxDimensionPx || rawHeightPx > kMaxDimensionPx)
    {
        return nullptr;
    }

    const int               widthPx       = static_cast<int>(rawWidthPx);
    const int               heightPx      = static_cast<int>(rawHeightPx < 0 ? -rawHeightPx : rawHeightPx);
    constexpr std::uint64_t kBitsPerPixel = 24;
    const std::uint64_t     rowBits       = static_cast<std::uint64_t>(widthPx) * kBitsPerPixel;
    const std::uint64_t     strideBytes   = ((rowBits + 31u) & ~std::uint64_t{31}) >> 3;
    if (strideBytes == 0 || strideBytes > static_cast<std::uint64_t>(std::numeric_limits<int>::max()))
        return nullptr;

    constexpr std::uint64_t kMaxBufferBytes = static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max());
    const std::uint64_t     heightRows      = static_cast<std::uint64_t>(heightPx);
    if (heightRows > kMaxBufferBytes / strideBytes)
        return nullptr;
    const std::uint64_t pixelBufferBytes = strideBytes * heightRows;

    try
    {
        auto bitmap    = std::make_unique<MuGdiBitmap>();
        bitmap->kind   = MuGdiKind::Bitmap;
        bitmap->width  = widthPx;
        bitmap->height = heightPx;
        bitmap->pitch  = static_cast<int>(strideBytes);
        bitmap->pixels.reset(new (std::nothrow) BYTE[static_cast<std::size_t>(pixelBufferBytes)]());
        if (!bitmap->pixels)
            return nullptr;

        if (ppvBits)
            *ppvBits = bitmap->pixels.get();
        return reinterpret_cast<HBITMAP>(bitmap.release());
    }
    catch (const std::bad_alloc&)
    {
        if (ppvBits)
            *ppvBits = nullptr;
        return nullptr;
    }
}

HDC CreateCompatibleDC(HDC /*hdc*/)
{
    auto* dc   = new MuGdiDC();
    dc->kind   = MuGdiKind::Dc;
    dc->font   = &StockFont();
    dc->bitmap = &StockBitmap();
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
    if (IsStockObject(obj))
        return TRUE;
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

Core::Text::LabelFont MuSelectedLabelFont(HDC hdc)
{
    auto* dc = AsGdi<MuGdiDC>(hdc, MuGdiKind::Dc);
    if (!dc || !dc->font || dc->font == &StockFont())
        return {};
    return MuResolveFontRole(reinterpret_cast<HFONT>(dc->font), {dc->font->cellHeight, dc->font->bold});
}
BOOL MuGameTextOutAt(HDC hdc, int x, int y, std::wstring_view text, Core::Text::LabelFont font)
{
    auto* dc = AsGdi<MuGdiDC>(hdc, MuGdiKind::Dc);
    if (!dc || !dc->bitmap || dc->bitmap == &StockBitmap())
        return FALSE;
    auto& bmp = *dc->bitmap;
    const auto bgr = [](COLORREF c) -> mu::pixel::Color { return {GetBValue(c), GetGValue(c), GetRValue(c)}; };
    Core::Text::PaintLabel(text, font, {bmp.pixels.get(), bmp.width, bmp.height, bmp.pitch}, x, y,
                           bgr(dc->textColor), bgr(dc->bkColor));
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
