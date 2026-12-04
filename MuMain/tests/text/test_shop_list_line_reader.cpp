#include "doctest.h"
#include "GameShop/ShopListManager/ShopListLineReader.h"

TEST_CASE("UTF-16LE shop catalog treats CRLF as one delimiter")
{
    // BOM, A, CRLF, blank line, B, LF, C with no final delimiter.
    constexpr char bytes[] = "\xff\xfe" "A\0\r\0\n\0\r\0\n\0" "B\0\n\0" "C\0";
    const std::vector<std::wstring> expected{L"A", L"", L"B", L"C"};
    CHECK(GameLogic::Shop::Text::SplitUtf16LeLines({bytes, sizeof(bytes) - 1}) == expected);
}

TEST_CASE("UTF-16LE shop catalog keeps a CR before a non-LF code unit")
{
    // A, CR, U+0A15 (high byte 0A, but not an LF), LF, B.
    constexpr char bytes[] = "A\0\r\0\x15\x0a\n\0" "B\0";
    const std::vector<std::wstring> expected{L"A", L"\u0A15", L"B"};
    CHECK(GameLogic::Shop::Text::SplitUtf16LeLines({bytes, sizeof(bytes) - 1}) == expected);
}
