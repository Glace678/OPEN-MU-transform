#include "doctest.h"
#include "Core/Platform/BundledFonts.h"
#include "Core/Platform/GameTextDC.h"
#include <array>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

using namespace mu::pixel;

TEST_CASE("rotating languages changes regional Han shape but not the packaged font")
{
    REQUIRE(InitializePack());
    CHECK(SelectRegion(L"ko", L"Eng") == Region::Korean);
    CHECK(SelectRegion(L"ja", L"Chs") == Region::Japanese);
    CHECK(SelectRegion(L"zh-TW", L"Jpn") == Region::Traditional);
    CHECK(SelectRegion(L"zh-CN", L"Cht") == Region::Common);
    for (auto l : {L"en", L"de", L"es", L"fr", L"id", L"pl", L"pt", L"ru", L"tl", L"uk", L"vi"})
        CHECK(SelectRegion(l, L"Eng") == Region::Common);
    for (auto r : {Region::Common, Region::Japanese, Region::Traditional})
    {
        for (auto c : std::u32string_view(U"学校返骨直龍臺灣日本語한국어ЁїąćếéÜ"))
            REQUIRE(GameAtlas().contains(c, r));
        CHECK(GameAtlas().find('A', r).rows == GameAtlas().find('A', Region::Common).rows);
    }
    bool diffJP = false, diffTC = false;
    for (auto c : std::u32string_view(U"骨直返海道邊令"))
    {
        diffJP |=
            std::memcmp(GameAtlas().find(c, Region::Common).rows, GameAtlas().find(c, Region::Japanese).rows, 32) != 0;
        diffTC |= std::memcmp(GameAtlas().find(c, Region::Common).rows, GameAtlas().find(c, Region::Traditional).rows,
                              32) != 0;
    }
    CHECK(diffJP);
    CHECK(diffTC);
}
TEST_CASE("width, wrapping, accents, surrogate pairs and replacement are OS independent")
{
    REQUIRE(InitializePack());
    const auto& a = GameAtlas();
    for (int h : {9, 11, 12, 16, 24, 32, 64})
    {
        CHECK(Measure(a, Region::Common, L"00", h) == h);
        CHECK(Measure(a, Region::Common, L"龍", h) == h);
        CHECK(Measure(a, Region::Common, L"é", h) == Measure(a, Region::Common, L"e\u0301", h));
        CHECK(Measure(a, Region::Common, L"A\u200d\ufe0f", h) == Measure(a, Region::Common, L"A", h));
    }
    const wchar_t pair[] = {wchar_t(0xd83d), wchar_t(0xde00), 0};
    CHECK(Measure(a, Region::Common, pair, 16) == Measure(a, Region::Common, L"\U0001f600", 16));
    const wchar_t bad[] = {wchar_t(0xd800), 0};
    CHECK(Measure(a, Region::Common, bad, 16) == Measure(a, Region::Common, L"\ufffd", 16));
    CHECK(a.find(0x10ffff, Region::Japanese).rows == a.find(0xfffd, Region::Common).rows);
}
TEST_CASE("DIB game path actually measures and paints bundled regular and bold text")
{
    REQUIRE(InitializePack());
    HDC dc = CreateCompatibleDC(nullptr);
    REQUIRE(dc != nullptr);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = 128;
    bmi.bmiHeader.biHeight      = -32;
    bmi.bmiHeader.biBitCount    = 24;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* data                  = nullptr;
    auto  dib                   = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &data, nullptr, 0);
    REQUIRE(data != nullptr);
    auto originalBitmap = SelectObject(dc, dib);
    auto font           = MuCreateGameFont(16, FW_NORMAL);
    auto bold           = MuCreateGameFont(16, FW_BOLD);
    auto originalFont   = SelectObject(dc, font);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkColor(dc, RGB(0, 0, 0));
    const wchar_t* label = L"A3龍";
    SIZE           z{};
    CHECK(MuGameTextExtent(dc, label, 3, &z));
    CHECK(z.cx == Core::Text::MeasureLabel(label, {16, false}));
    CHECK(z.cy == 16);
    constexpr std::size_t bytes = 128u * 32u * 3u;
    // Start dirty, as when a previous loot label used the same surface. The
    // CPU draw clears only this label, so it never needs a later native brush.
    std::memset(data, 17, bytes);
    CHECK(MuGameTextOut(dc, 0, 0, label, 3));
    auto                      raw = static_cast<unsigned char*>(data);
    std::vector<std::uint8_t> regular(raw, raw + bytes), reference(bytes, 17);
    Core::Text::PaintLabel(label, {16, false}, {reference.data(), 128, 32, 384}, 0, 0, {255, 255, 255}, {0, 0, 0});
    CHECK(regular == reference);
    CHECK((regular.front() == 0 && regular.back() == 17));
    SelectObject(dc, bold);
    CHECK(MuGameTextOut(dc, 0, 0, label, 3));
    CHECK(std::memcmp(regular.data(), data, bytes) != 0);
    CHECK(MuGameTextExtent(dc, label, 3, &z));
    CHECK(z.cx == Core::Text::MeasureLabel(label, {16, true}));
    // A left-clipped scroll, top clipping and an offscreen draw may never write outside the DIB.
    CHECK(MuGameTextOut(dc, -7, -5, label, 3));
    CHECK(MuGameTextOut(dc, 129, 200, label, 3));
    SelectObject(dc, originalBitmap);
    SelectObject(dc, originalFont);
    DeleteDC(dc);
    DeleteObject(font);
    DeleteObject(bold);
    DeleteObject(dib);
}
TEST_CASE("compacted atlas rejects missing/invalid directory and bounds")
{
    Atlas                        a;
    std::array<std::uint8_t, 32> corrupt{};
    CHECK_FALSE(a.open({}));
    std::memcpy(corrupt.data(), "MUF1", 4);
    corrupt[4] = 200;
    CHECK_FALSE(a.open(corrupt));
    CHECK_FALSE(a.valid());
}

TEST_CASE("combat and HUD digits use the same font without changing the adjacent sprite artwork")
{
    REQUIRE(InitializePack());
    std::vector<std::uint8_t> sheet(256 * 32 * 4, 17);
    ApplyDigitStrip(GameAtlas(), sheet, 256, 32);
    for (int d = 0; d < 10; ++d)
    {
        unsigned filled = 0;
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x)
                filled += sheet[4 * (y * 256 + d * 16 + x) + 3] == 255;
        CHECK(filled > 5);
        CHECK(filled < 230);
    }
    CHECK(sheet[4 * (16 * 256)] == 17);
    CHECK(sheet[4 * 170] == 17);
}

#include "Core/Text/UIFontMetrics.h"
TEST_CASE("font presets change actual baked glyph metrics without replacing the atlas")
{
    REQUIRE(InitializePack());
    for (int h : {600, 720, 768, 1080, 1440, 2160})
    {
        const float scale  = h / 480.f;
        const int   normal = Core::Text::UIPixelHeight(1, scale);
        CHECK(normal < static_cast<int>(std::lround(12 * scale)));
        CHECK(Core::Text::UIPixelHeight(0, scale) < normal);
        CHECK(Core::Text::UIPixelHeight(2, scale) > normal);
        CHECK(Measure(GameAtlas(), Region::Common, L"骑士", normal) == 2 * normal);
    }
    CHECK(Core::Text::UIPixelHeight(1, 3.f) == 26);
    CHECK(Core::Text::UIPixelHeight(1, 3.f, Core::Text::FontRole::Auxiliary) == 23);
}
