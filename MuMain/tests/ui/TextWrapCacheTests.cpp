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

TEST_CASE("a busy screen retains 160 distinct measured layouts across frames")
{
    ++generation;
    Buffer out{};
    auto paint = [&] {
        for (int i = 0; i < 160; ++i)
        {
            const auto label = std::wstring(L"chat label ") + std::to_wstring(i);
            CutText3(label.c_str(), out.data(), 82, 8, 48, 4, 1);
        }
    };
    const auto cold = extentCalls;
    paint();
    const auto warm = extentCalls;
    REQUIRE(warm > cold);
    for (int frame = 0; frame < 8; ++frame)
        paint();
    CHECK(extentCalls == warm);
}

TEST_CASE("multi-font frames share one cache without cross-eviction")
{
    ++generation;
    Buffer out{};
    WrapTestFont boldFont{13, true};
    const auto paintMixed = [&] {
        font = {11, false};
        UI::Text::SelectLegacyWrapFont(&font);
        CutStr(L"regular hud header label", out.data(), 88, 8, 48, 0);
        font = boldFont;
        UI::Text::SelectLegacyWrapFont(&boldFont);
        CutStr(L"bold tooltip body label", out.data(), 88, 8, 48, 0);
    };
    const auto cold = extentCalls;
    paintMixed();
    const auto warm = extentCalls;
    REQUIRE(warm > cold);
    for (int frame = 0; frame < 6; ++frame)
        paintMixed();
    CHECK(extentCalls == warm);
}

TEST_CASE("100 mixed 80x257 mail, guild and dialog entries stay resident with bit-identical buffers")
{
    constexpr int rows = 80;
    constexpr int columns = 257;
    constexpr std::size_t cellCount = static_cast<std::size_t>(rows) * columns;
    constexpr int entryCount = 100;

    std::vector<std::wstring> messages;
    messages.reserve(entryCount);
    for (int i = 0; i < entryCount; ++i)
    {
        const auto id = std::to_wstring(i);
        if (i % 4 == 0)
            messages.push_back(L"[Mail #" + id + L"] Auction payout delivered.\n\nCollect your Zen in Lorencia.");
        else if (i % 4 == 1)
            messages.push_back(L"[Guild #" + id + L"] Siege rally at Valley of Loren gate before 20:00.");
        else if (i % 4 == 2)
            messages.push_back(L"\u57ce\u9547\u516c\u544a #" + id + L"\n\u8bf7\u6309\u65f6\u62a5\u5230\u3002");
        else
            messages.push_back(L"Dialog entry " + id + L": inspect quest reward and confirm trade.");
    }

    UI::Text::WrappedTextCache cache;
    unsigned measureCalls = 0;
    const auto measure = [&](const wchar_t* text, std::size_t n) {
        ++measureCalls;
        return DeviceExtent(text, n);
    };
    const UI::Text::WrapShape shape{rows, columns, 160, 0};
    const UI::Text::WrapMetrics metrics{1, 1, 0x3f800000u, 11, false};

    std::vector<std::vector<wchar_t>> expectedBuffers(entryCount, std::vector<wchar_t>(cellCount));
    std::vector<int> expectedCounts(entryCount);
    for (int i = 0; i < entryCount; ++i)
    {
        std::fill(expectedBuffers[i].begin(), expectedBuffers[i].end(), L'?');
        expectedCounts[i] = cache.Wrap(messages[i].c_str(), expectedBuffers[i].data(), shape, metrics, measure);
        CHECK(expectedCounts[i] > 0);
    }

    const unsigned warmMeasures = measureCalls;
    REQUIRE(warmMeasures > 0);
    CHECK(cache.Entries() == entryCount);
    CHECK(cache.Units() < (cellCount * entryCount) / 20);

    std::vector<wchar_t> replay(cellCount);
    for (int i = 0; i < entryCount; ++i)
    {
        std::fill(replay.begin(), replay.end(), L'?');
        const int count = cache.Wrap(messages[i].c_str(), replay.data(), shape, metrics, measure);
        CHECK(count == expectedCounts[i]);
        CHECK(replay == expectedBuffers[i]);
    }
    CHECK(measureCalls == warmMeasures);
}

TEST_CASE("packed cache handles zero-line returns and wide column counts safely")
{
    UI::Text::WrappedTextCache cache;
    unsigned measureCalls = 0;
    const auto measure = [&](const wchar_t*, std::size_t n) {
        ++measureCalls;
        return static_cast<int>(n);
    };
    const UI::Text::WrapMetrics metrics{1, 1, 0x3f800000u, 11, false};

    // Zero-line return: empty input zero-fills every cell on both miss and hit.
    constexpr int rows = 8;
    constexpr int columns = 48;
    std::vector<wchar_t> out(static_cast<std::size_t>(rows) * columns, L'?');
    const std::vector<wchar_t> allZero(out.size(), L'\0');
    CHECK(cache.Wrap(L"", out.data(), {rows, columns, 120, 0}, metrics, measure) == 0);
    CHECK(out == allZero);
    const unsigned afterEmpty = measureCalls;
    std::fill(out.begin(), out.end(), L'?');
    CHECK(cache.Wrap(L"", out.data(), {rows, columns, 120, 0}, metrics, measure) == 0);
    CHECK(out == allZero);
    CHECK(measureCalls == afterEmpty);

    // Wide columns (> uint16_t max): short line caches; >65535-char line falls back uncached safely.
    constexpr int wideColumns = 70000;
    std::vector<wchar_t> wideOut(wideColumns, L'?');
    const UI::Text::WrapShape wideShape{1, wideColumns, wideColumns, 0};
    const int shortCount = cache.Wrap(L"short wide row", wideOut.data(), wideShape, metrics, measure);
    REQUIRE(shortCount == 1);
    const std::vector<wchar_t> expectedShort = wideOut;
    const unsigned afterShort = measureCalls;
    std::fill(wideOut.begin(), wideOut.end(), L'?');
    CHECK(cache.Wrap(L"short wide row", wideOut.data(), wideShape, metrics, measure) == 1);
    CHECK(wideOut == expectedShort);
    CHECK(measureCalls == afterShort);

    const std::wstring longLine(66000, L'x');
    std::fill(wideOut.begin(), wideOut.end(), L'?');
    const int longCount = cache.Wrap(longLine.c_str(), wideOut.data(), wideShape, metrics, measure);
    REQUIRE(longCount == 1);
    CHECK(std::wstring_view(wideOut.data(), 66000) == longLine);
    CHECK(wideOut[66000] == L'\0');
    CHECK(wideOut[wideColumns - 1] == L'\0');
}
