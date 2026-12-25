// Regression tests for the non-Windows GDI text shim (stock sentinels and safe DIB math).
#include <doctest.h>

#include "Core/Platform/BundledFonts.h"
#include "Core/Platform/GameTextDC.h"

#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

#if defined(__SANITIZE_ADDRESS__)
extern "C" const char* __asan_default_options()
{
    return "allocator_may_return_null=1";
}
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
extern "C" const char* __asan_default_options()
{
    return "allocator_may_return_null=1";
}
#endif
#endif

namespace
{
BITMAPINFO Make24BitDibInfo(LONG widthPx, LONG heightPx)
{
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = widthPx;
    bmi.bmiHeader.biHeight      = heightPx;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 24;
    bmi.bmiHeader.biCompression = BI_RGB;
    return bmi;
}
}

TEST_CASE("SelectObject font save-restore-delete uses stock sentinel without UAF")
{
    HDC dc = CreateCompatibleDC(nullptr);
    REQUIRE(dc != nullptr);

    const Core::Text::LabelFont defaultFont{};
    const Core::Text::LabelFont initialFont = MuSelectedLabelFont(dc);
    CHECK(initialFont.height == defaultFont.height);
    CHECK(initialFont.bold == defaultFont.bold);

    HFONT customFont = MuCreateGameFont(18, FW_BOLD);
    REQUIRE(customFont != nullptr);

    HGDIOBJ stockFont = SelectObject(dc, customFont);
    REQUIRE(stockFont != nullptr);

    const Core::Text::LabelFont activeFont = MuSelectedLabelFont(dc);
    CHECK(activeFont.height == 18);
    CHECK(activeFont.bold);

    // Passing nullptr directly returns nullptr without mutating the selected font.
    CHECK(SelectObject(dc, static_cast<HGDIOBJ>(nullptr)) == nullptr);
    CHECK(MuSelectedLabelFont(dc).height == 18);

    CHECK(SelectObject(dc, stockFont) == reinterpret_cast<HGDIOBJ>(customFont));
    CHECK(DeleteObject(customFont) == TRUE);

    // After restoring the stock font and deleting the custom font, querying the DC must stay safe.
    const Core::Text::LabelFont restoredFont = MuSelectedLabelFont(dc);
    CHECK(restoredFont.height == defaultFont.height);
    CHECK(restoredFont.bold == defaultFont.bold);

    SIZE textExtent{};
    CHECK(MuGameTextExtent(dc, L"A", 1, &textExtent) == TRUE);
    CHECK(textExtent.cy == defaultFont.height);

    // Deleting a stock handle is a non-owning no-op that returns TRUE.
    CHECK(DeleteObject(stockFont) == TRUE);
    CHECK(DeleteDC(dc) == TRUE);
}

TEST_CASE("SelectObject bitmap save-restore-delete uses stock sentinel without UAF")
{
    HDC dc = CreateCompatibleDC(nullptr);
    REQUIRE(dc != nullptr);

    CHECK(MuGameTextOutAt(dc, 0, 0, L"A", {16, false}) == FALSE);

    const BITMAPINFO bmi   = Make24BitDibInfo(32, -16);
    void*            bits  = nullptr;
    HBITMAP          dib   = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    REQUIRE(dib != nullptr);
    REQUIRE(bits != nullptr);

    HGDIOBJ stockBitmap = SelectObject(dc, dib);
    REQUIRE(stockBitmap != nullptr);

    // Passing nullptr directly returns nullptr without mutating the selected bitmap.
    CHECK(SelectObject(dc, static_cast<HBITMAP>(nullptr)) == nullptr);

    CHECK(SelectObject(dc, stockBitmap) == reinterpret_cast<HGDIOBJ>(dib));
    CHECK(DeleteObject(dib) == TRUE);

    // After restoring the stock bitmap and deleting the DIB, painting must return FALSE without UAF.
    CHECK(MuGameTextOutAt(dc, 0, 0, L"A", {16, false}) == FALSE);

    // Deleting a stock bitmap handle is a non-owning no-op that returns TRUE.
    CHECK(DeleteObject(stockBitmap) == TRUE);
    CHECK(DeleteDC(dc) == TRUE);
}

TEST_CASE("CreateDIBSection rejects INT32_MIN height, overflowing width, and allocation failure")
{
    HDC dc = CreateCompatibleDC(nullptr);
    REQUIRE(dc != nullptr);

    void* sentinelBits = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x1234));

    const BITMAPINFO minHeightBmi = Make24BitDibInfo(16, std::numeric_limits<std::int32_t>::min());
    void*            bits         = sentinelBits;
    CHECK(CreateDIBSection(dc, &minHeightBmi, DIB_RGB_COLORS, &bits, nullptr, 0) == nullptr);
    CHECK(bits == nullptr);

    // Width 178956971 overflows signed 32-bit (width * 24 + 31); with large height it also exercises bad_alloc.
    const BITMAPINFO overflowWidthBmi = Make24BitDibInfo(178956971, 1000000);
    bits                              = sentinelBits;
    CHECK(CreateDIBSection(dc, &overflowWidthBmi, DIB_RGB_COLORS, &bits, nullptr, 0) == nullptr);
    CHECK(bits == nullptr);

    // Stride exceeds INT_MAX (715827883 * 3 > INT_MAX) and is rejected before allocation.
    const BITMAPINFO hugeStrideBmi = Make24BitDibInfo(715827883, 1);
    bits                           = sentinelBits;
    CHECK(CreateDIBSection(dc, &hugeStrideBmi, DIB_RGB_COLORS, &bits, nullptr, 0) == nullptr);
    CHECK(bits == nullptr);

    // Non-positive dimensions and unsupported bit depths are rejected cleanly.
    const BITMAPINFO zeroWidthBmi  = Make24BitDibInfo(0, 16);
    const BITMAPINFO negWidthBmi   = Make24BitDibInfo(-16, 16);
    const BITMAPINFO zeroHeightBmi = Make24BitDibInfo(16, 0);
    BITMAPINFO       bpp32Bmi      = Make24BitDibInfo(16, -16);
    bpp32Bmi.bmiHeader.biBitCount  = 32;

    const BITMAPINFO* const invalidBmis[] = {&zeroWidthBmi, &negWidthBmi, &zeroHeightBmi, &bpp32Bmi};
    for (const BITMAPINFO* invalidBmi : invalidBmis)
    {
        bits = sentinelBits;
        CHECK(CreateDIBSection(dc, invalidBmi, DIB_RGB_COLORS, &bits, nullptr, 0) == nullptr);
        CHECK(bits == nullptr);
    }
    bits = sentinelBits;
    CHECK(CreateDIBSection(dc, nullptr, DIB_RGB_COLORS, &bits, nullptr, 0) == nullptr);
    CHECK(bits == nullptr);

    CHECK(DeleteDC(dc) == TRUE);
}

TEST_CASE("CreateDIBSection rasterizes valid 24-bit top-down and bottom-up DIBs cleanly")
{
    REQUIRE(mu::pixel::InitializePack());
    HDC dc = CreateCompatibleDC(nullptr);
    REQUIRE(dc != nullptr);

    HFONT font = MuCreateGameFont(16, FW_NORMAL);
    REQUIRE(font != nullptr);
    HGDIOBJ stockFont = SelectObject(dc, font);
    REQUIRE(stockFont != nullptr);

    SetTextColor(dc, RGB(255, 255, 255));
    SetBkColor(dc, RGB(0, 0, 0));

    // Width 17px has 51 raw bytes per row -> 52-byte DWORD-aligned stride.
    constexpr int         widthPx       = 17;
    constexpr int         heightPx      = 24;
    constexpr std::size_t strideBytes   = 52;
    constexpr std::size_t bufferBytes   = strideBytes * static_cast<std::size_t>(heightPx);

    for (const LONG signedHeightPx : {-heightPx, heightPx})
    {
        const BITMAPINFO bmi  = Make24BitDibInfo(widthPx, signedHeightPx);
        void*            bits = nullptr;
        HBITMAP          dib  = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        REQUIRE(dib != nullptr);
        REQUIRE(bits != nullptr);

        HGDIOBJ stockBitmap = SelectObject(dc, dib);
        REQUIRE(stockBitmap != nullptr);

        std::memset(bits, 0x11, bufferBytes);
        CHECK(MuGameTextOut(dc, 0, 0, L"A", 1) == TRUE);

        const auto*               bytes = static_cast<const std::uint8_t*>(bits);
        std::vector<std::uint8_t> actual(bytes, bytes + bufferBytes);
        std::vector<std::uint8_t> untouched(bufferBytes, 0x11);
        std::vector<std::uint8_t> expected(bufferBytes, 0x11);
        Core::Text::PaintLabel(L"A", {16, false}, {expected.data(), widthPx, heightPx, static_cast<int>(strideBytes)},
                               0, 0, {255, 255, 255}, {0, 0, 0});
        CHECK(actual == expected);
        CHECK(actual != untouched);

        CHECK(SelectObject(dc, stockBitmap) == reinterpret_cast<HGDIOBJ>(dib));
        CHECK(DeleteObject(dib) == TRUE);
    }

    CHECK(SelectObject(dc, stockFont) == reinterpret_cast<HGDIOBJ>(font));
    CHECK(DeleteObject(font) == TRUE);
    CHECK(DeleteDC(dc) == TRUE);
}
