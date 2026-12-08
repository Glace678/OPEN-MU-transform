// Exercise the linked production CutStr and CutText3, not an imitation of their cache.
#include "stdafx.h"
#include "UI/Legacy/UIControls.h"
#include "UI/Legacy/WrappedTextCache.h"
#include "Core/Platform/BundledFonts.h"
#include "Core/Platform/GameTextDC.h"
#include <doctest.h>
#include <array>
#include <cmath>
#include <iostream>

float g_fScreenRate_x = 1.f;
WrapTestRenderText backend;
WrapTestRenderText* g_pRenderText = &backend;
namespace
{
unsigned extentCalls{}, generation{};
WrapTestFont font{11, false};
int DeviceExtent(const wchar_t* text, std::size_t length)
{
    int width = 0;
    for (std::size_t i = 0; i < length; ++i)
        width += text[i] > 127 ? 13 : 6 + int(text[i] % 3);
    return static_cast<int>(std::ceil(width * (font.height + int(font.bold)) * g_fScreenRate_x / 11.f));
}
using Buffer = std::array<wchar_t, 8 * 48>;
int Reference(const wchar_t* text, Buffer& out, int width, int inset)
{
    auto measure = [](const wchar_t* text, std::size_t n) {
        ++extentCalls;
        return static_cast<int>(std::ceil(DeviceExtent(text, n) / g_fScreenRate_x));
    };
    const int effective = width - int(std::ceil(5.f / g_fScreenRate_x));
    return WrapTextToBuffer(text, out.data(), 8, 48, effective, measure, false, L'\n', inset);
}

void Compare(const wchar_t* text, int width, int inset)
{
    Buffer baseline{}, current{};
    baseline.fill(L'?');
    const int count = Reference(text, baseline, width, inset);
    current.fill(L'?');
    REQUIRE(CutStr(text, current.data(), width, 8, 48, inset) == count);
    CHECK(current == baseline);
    current.fill(L'?');
    const unsigned before = extentCalls;
    REQUIRE(CutText3(text, current.data(), width, 8, 48, inset, 1) == count);
    CHECK(current == baseline);
    CHECK(extentCalls == before);
}
}
std::uint32_t mu::pixel::Revision() { return generation; }
WrapTestFont MuSelectedLabelFont(HDC) { return font; }
void MuGameTextExtent(HDC, const wchar_t* text, int n, SIZE* size)
{
    ++extentCalls;
    size->cx = DeviceExtent(text, n);
}

TEST_CASE("counted CutStr and CutText3 preserve every output cell across scale and content")
{
    constexpr const wchar_t* paragraphs[] = {
        L"", L"two  spaces\n\nthen a new line", L"longunbrokentokenwithnospacesandmanyglyphs",
        L"\u57ce\u9547\u4efb\u52a1\u7559\u8a00\n\u7b2c\u4e8c\u884c\u8bf4\u660e\u3002"
    };
    for (float scale : {1.f, 1.5f, 2.25f, 3.f})
    {
        g_fScreenRate_x = scale;
        for (const auto text : paragraphs)
            for (int width : {9, 63, 240})
            {
                Compare(text, width, 0);
                Compare(text, width, 17);
            }
    }
}

TEST_CASE("font identity, revision, metrics and scale invalidate a stable buffer")
{
    Buffer output{};
    const auto write = [&] { CutStr(L"identity-sensitive font", output.data(), 91, 8, 48, 0); };
    write();
    const auto miss = [&] {
        const auto before = extentCalls;
        write();
        CHECK(extentCalls > before);
        const auto measured = extentCalls;
        write();
        CHECK(extentCalls == measured);
    };
    ++generation;
    miss();
    UI::Text::SelectLegacyWrapFont(&font);
    miss();
    ++font.height;
    miss();
    font.bold = !font.bold;
    miss();
    g_fScreenRate_x = 1.75f;
    miss();
}

TEST_CASE("240 steady frames amortize actual device extent calls and bound owned data")
{
    ++generation;
    const wchar_t* label = L"steady label that wraps at a measured word boundary";
    Buffer out{};
    extentCalls = 0;
    for (int i = 0; i < 240; ++i)
        Reference(label, out, 88, 5);
    const unsigned without = extentCalls;
    extentCalls = 0;
    for (int i = 0; i < 240; ++i)
        CutStr(label, out.data(), 88, 8, 48, 5);
    REQUIRE(extentCalls > 0);
    CHECK(without >= 8 * extentCalls);
    std::cout << "240 frames: uncached extent calls=" << without << "; cached=" << extentCalls << '\n';
    UI::Text::WrappedTextCache cache;
    const auto measure = [](const wchar_t*, std::size_t n) { return static_cast<int>(n); };
    for (unsigned i = 0; i < 400; ++i)
        cache.Wrap(std::to_wstring(i).c_str(), out.data(), {8, 48, 80, 0}, {}, measure);
    CHECK(cache.Entries() == cache.MaxEntries);
    CHECK(cache.Units() <= cache.MaxCodeUnits);
}

TEST_CASE("multi-font interleaved frames do not evict one another and LRU retains touched entries at 384 capacity")
{
    UI::Text::WrappedTextCache cache;
    Buffer out{};
    unsigned measures = 0;
    const auto measure = [&](const wchar_t*, std::size_t n) {
        ++measures;
        return static_cast<int>(n * 6);
    };
    constexpr std::array<UI::Text::WrapMetrics, 3> fonts{{
        {1u, 1u, 0x3f800000u, 11, false},
        {2u, 1u, 0x3f800000u, 11, true},
        {3u, 1u, 0x3f800000u, 10, false},
    }};

    for (int i = 0; i < 120; ++i)
        cache.Wrap((L"item tooltip row " + std::to_wstring(i)).c_str(), out.data(), {4, 32, 90, 0},
                   fonts[static_cast<std::size_t>(i % 3)], measure);
    const unsigned warmup = measures;
    REQUIRE(warmup > 0);
    CHECK(cache.Entries() == 120);

    for (int frame = 0; frame < 60; ++frame)
        for (int i = 0; i < 120; ++i)
            cache.Wrap((L"item tooltip row " + std::to_wstring(i)).c_str(), out.data(), {4, 32, 90, 0},
                       fonts[static_cast<std::size_t>(i % 3)], measure);
    CHECK(measures == warmup);

    // Fill to MaxEntries (384), touch entry 0, insert one more, and verify entry 0 survives while entry 1 evicts.
    UI::Text::WrappedTextCache lru;
    measures = 0;
    for (std::size_t i = 0; i < UI::Text::WrappedTextCache::MaxEntries; ++i)
        lru.Wrap(std::to_wstring(i).c_str(), out.data(), {2, 16, 60, 0}, fonts[0], measure);
    const unsigned filled = measures;
    lru.Wrap(L"0", out.data(), {2, 16, 60, 0}, fonts[0], measure);
    CHECK(measures == filled);
    lru.Wrap(L"384", out.data(), {2, 16, 60, 0}, fonts[0], measure);
    const unsigned afterEvict = measures;
    lru.Wrap(L"0", out.data(), {2, 16, 60, 0}, fonts[0], measure);
    CHECK(measures == afterEvict);
    lru.Wrap(L"1", out.data(), {2, 16, 60, 0}, fonts[0], measure);
    CHECK(measures > afterEvict);
}
