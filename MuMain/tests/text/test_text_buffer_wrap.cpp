#include "doctest.h"
#include "Core/Text/TextLineWrap.h"
#include <algorithm>
#include <cwchar>

namespace
{
int MeasureCharacters(const wchar_t*, std::size_t count)
{
    return static_cast<int>(count);
}
}

TEST_CASE("shop notices terminate every row in a previously uninitialized buffer")
{
    wchar_t output[4][64];
    std::fill_n(output[0], 4 * 64, L'Z');
    const auto count =
        WrapTextToBuffer(L"购买成功#物品已放入背包", output[0], 4, 64, 50, MeasureCharacters, false, L'#');
    REQUIRE(count == 2);
    CHECK(std::wstring(output[0]) == L"购买成功");
    CHECK(std::wstring(output[1]) == L"物品已放入背包");
    CHECK(output[2][0] == L'\0');
    CHECK(output[3][63] == L'\0');
}

TEST_CASE("paragraphs cannot write past the remaining rows")
{
    struct GuardedBuffer
    {
        wchar_t before = L'A';
        wchar_t rows[2][8]{};
        wchar_t after = L'B';
    } output;
    const auto count =
        WrapTextToBuffer(L"one#two#three#four", output.rows[0], 2, 8, 50, MeasureCharacters, false, L'#');
    CHECK(count == 2);
    CHECK(output.before == L'A');
    CHECK(output.after == L'B');
    CHECK(std::wstring(output.rows[1]) == L"two");
}

TEST_CASE("pixel wrapping also respects the capacity of each destination row")
{
    wchar_t    output[3][5]{};
    const auto count = WrapTextToBuffer(L"abcdefghijk", output[0], 3, 5, 100, MeasureCharacters);
    REQUIRE(count == 3);
    CHECK(std::wstring(output[0]) == L"abcd");
    CHECK(std::wstring(output[1]) == L"efgh");
    CHECK(std::wstring(output[2]) == L"ijk");
}

TEST_CASE("paragraph delimiters and measured wrapping coexist")
{
    wchar_t    output[4][16]{};
    const auto count = WrapTextToBuffer(L"one two#three", output[0], 4, 16, 5, MeasureCharacters, false, L'#');
    REQUIRE(count == 3);
    CHECK(std::wstring(output[0]) == L"one");
    CHECK(std::wstring(output[1]) == L"two");
    CHECK(std::wstring(output[2]) == L"three");
}

TEST_CASE("empty notices clear the previous contents")
{
    wchar_t output[2][8];
    std::fill_n(output[0], 16, L'Z');
    CHECK(WrapTextToBuffer(L"", output[0], 2, 8, 30, MeasureCharacters) == 0);
    CHECK(output[0][0] == L'\0');
    CHECK(output[1][7] == L'\0');
}

TEST_CASE("an indented long word does not waste a row on an empty prefix")
{
    wchar_t    output[3][8]{};
    const auto count = WrapTextToBuffer(L"abcdef", output[0], 3, 8, 4, MeasureCharacters, true);
    REQUIRE(count == 2);
    CHECK(std::wstring(output[0]) == L"abcd");
    CHECK(std::wstring(output[1]) == L"ef");
}

TEST_CASE("legacy chat indentation only reduces the first line width")
{
    wchar_t    output[3][16]{};
    const auto count = WrapTextToBuffer(L"one two three", output[0], 3, 16, 9, MeasureCharacters, false, L'\n', 6);
    REQUIRE(count == 2);
    CHECK(std::wstring(output[0]) == L"one");
    CHECK(std::wstring(output[1]) == L"two three");
}

TEST_CASE("a name occupying the first line leaves the message for the next line")
{
    wchar_t    output[3][16]{};
    const auto count = WrapTextToBuffer(L"hello", output[0], 3, 16, 9, MeasureCharacters, false, L'\n', 12);
    REQUIRE(count == 2);
    CHECK(output[0][0] == L'\0');
    CHECK(std::wstring(output[1]) == L"hello");
}

TEST_CASE("a full-width closing stop or an opening quote does not get stranded at a forced CJK break")
{
    const auto measure = [](const wchar_t*, size_t n) { return static_cast<int>(n); };
    const auto stop    = WrapTextToWidth(L"甲乙丙。", 3, measure);
    REQUIRE(stop.size() == 2);
    CHECK(stop[0] == L"甲乙");
    CHECK(stop[1] == L"丙。");
    const auto start = WrapTextToWidth(L"甲乙「丙丁」", 3, measure);
    REQUIRE(start.size() >= 2);
    CHECK(start[0] == L"甲乙");
}

TEST_CASE("wrap to buffer: stops streaming immediately once output rows are full")
{
    wchar_t output[2][16]{};
    bool    sawExcessRow = false;
    const auto measure   = [&](const wchar_t* text, std::size_t length) {
        const std::wstring_view slice(text, length);
        if (slice.find(L"row3") != std::wstring_view::npos || slice.find(L"row4") != std::wstring_view::npos)
            sawExcessRow = true;
        return static_cast<int>(length);
    };

    const auto count =
        WrapTextToBuffer(L"row1#row2#row3#row4#row5", output[0], 2, 16, 50, measure, false, L'#');
    REQUIRE(count == 2);
    CHECK(std::wstring(output[0]) == L"row1");
    CHECK(std::wstring(output[1]) == L"row2");
    CHECK_FALSE(sawExcessRow);
}

TEST_CASE("wrap to buffer: strips CRLF line endings while preserving paragraph breaks")
{
    wchar_t    output[4][16]{};
    const auto count = WrapTextToBuffer(L"first\r\nsecond\r\nthird", output[0], 4, 16, 32, MeasureCharacters);
    REQUIRE(count == 3);
    CHECK(std::wstring(output[0]) == L"first");
    CHECK(std::wstring(output[1]) == L"second");
    CHECK(std::wstring(output[2]) == L"third");
    CHECK(output[3][0] == L'\0');

    CHECK(WrapTextToBuffer(L"\r\r", output[0], 4, 16, 32, MeasureCharacters) == 0);
    CHECK(output[0][0] == L'\0');
}

TEST_CASE("wrap to buffer: paragraph separator breaks before combining marks and ZWJ")
{
    wchar_t    output[4][16]{};
    const auto countMark =
        WrapTextToBuffer(L"first#\u0301second", output[0], 4, 16, 32, MeasureCharacters, false, L'#');
    REQUIRE(countMark == 2);
    CHECK(std::wstring(output[0]) == L"first");
    CHECK(std::wstring(output[1]) == L"\u0301second");

    const auto countZwj =
        WrapTextToBuffer(L"first#\u200Dsecond", output[0], 4, 16, 32, MeasureCharacters, false, L'#');
    REQUIRE(countZwj == 2);
    CHECK(std::wstring(output[0]) == L"first");
    CHECK(std::wstring(output[1]) == L"\u200Dsecond");

    const auto countCr =
        WrapTextToBuffer(L"alpha\rbeta", output[0], 4, 16, 32, MeasureCharacters, false, L'\r');
    REQUIRE(countCr == 2);
    CHECK(std::wstring(output[0]) == L"alpha");
    CHECK(std::wstring(output[1]) == L"beta");
}
