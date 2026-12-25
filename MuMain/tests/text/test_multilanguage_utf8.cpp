#include "doctest.h"
#include "stdafx.h"

#include <cstring>
#include <string>

namespace
{
bool IsValidUtf8(const char* bytes, size_t byteCount)
{
    size_t index = 0;
    while (index < byteCount)
    {
        const unsigned char lead = static_cast<unsigned char>(bytes[index]);
        if (lead < 0x80)
        {
            ++index;
            continue;
        }

        size_t expectedContinuations = 0;
        if ((lead & 0xE0) == 0xC0)
        {
            expectedContinuations = 1;
        }
        else if ((lead & 0xF0) == 0xE0)
        {
            expectedContinuations = 2;
        }
        else if ((lead & 0xF8) == 0xF0)
        {
            expectedContinuations = 3;
        }
        else
        {
            return false;
        }

        if (index + expectedContinuations >= byteCount)
        {
            return false;
        }

        for (size_t offset = 1; offset <= expectedContinuations; ++offset)
        {
            if ((static_cast<unsigned char>(bytes[index + offset]) & 0xC0) != 0x80)
            {
                return false;
            }
        }
        index += expectedContinuations + 1;
    }
    return true;
}
}  // namespace

TEST_CASE("ConvertFromUtf8Buffer trims dangling 2-, 3-, and 4-byte lead bytes")
{
    wchar_t out[16] = {};

    const char dangling2Byte[] = {'A', 'B', static_cast<char>(0xC3)};
    CHECK(CMultiLanguage::ConvertFromUtf8(out, dangling2Byte, 3) == 2);
    CHECK(std::wstring(out) == L"AB");

    const char dangling3Byte[] = {'A', 'B', static_cast<char>(0xE4)};
    CHECK(CMultiLanguage::ConvertFromUtf8(out, dangling3Byte, 3) == 2);
    CHECK(std::wstring(out) == L"AB");

    const char dangling4Byte[] = {'A', 'B', static_cast<char>(0xF0)};
    CHECK(CMultiLanguage::ConvertFromUtf8(out, dangling4Byte, 3) == 2);
    CHECK(std::wstring(out) == L"AB");

    const char singleDanglingLead[] = {static_cast<char>(0xE4)};
    CHECK(CMultiLanguage::ConvertFromUtf8(out, singleDanglingLead, 1) == 0);
    CHECK(std::wstring(out) == L"");
}

TEST_CASE("ConvertFromUtf8Buffer trims partial continuation tails")
{
    wchar_t out[16] = {};

    // 3-byte sequence with 1 of 2 continuation bytes.
    const char partial3Byte[] = {'A', static_cast<char>(0xE4), static_cast<char>(0xB8)};
    CHECK(CMultiLanguage::ConvertFromUtf8(out, partial3Byte, 3) == 1);
    CHECK(std::wstring(out) == L"A");

    // 4-byte sequence with 1 of 3 continuation bytes.
    const char partial4ByteOne[] = {'A', static_cast<char>(0xF0), static_cast<char>(0x9F)};
    CHECK(CMultiLanguage::ConvertFromUtf8(out, partial4ByteOne, 3) == 1);
    CHECK(std::wstring(out) == L"A");

    // 4-byte sequence with 2 of 3 continuation bytes.
    const char partial4ByteTwo[] = {'A', static_cast<char>(0xF0), static_cast<char>(0x9F), static_cast<char>(0x98)};
    CHECK(CMultiLanguage::ConvertFromUtf8(out, partial4ByteTwo, 4) == 1);
    CHECK(std::wstring(out) == L"A");
}

TEST_CASE("ConvertFromUtf8Buffer preserves complete multi-byte sequences")
{
    wchar_t out[16] = {};

    // U+00E9 (2-byte UTF-8: C3 A9).
    const char complete2Byte[] = {'A', static_cast<char>(0xC3), static_cast<char>(0xA9)};
    const std::wstring expected2Byte = L"A\u00E9";
    CHECK(CMultiLanguage::ConvertFromUtf8(out, complete2Byte, 3) == static_cast<int32_t>(expected2Byte.size()));
    CHECK(std::wstring(out) == expected2Byte);

    // U+4E2D (3-byte UTF-8: E4 B8 AD).
    const char complete3Byte[] = {'A', static_cast<char>(0xE4), static_cast<char>(0xB8), static_cast<char>(0xAD)};
    const std::wstring expected3Byte = L"A\u4E2D";
    CHECK(CMultiLanguage::ConvertFromUtf8(out, complete3Byte, 4) == static_cast<int32_t>(expected3Byte.size()));
    CHECK(std::wstring(out) == expected3Byte);

    // U+1F600 (4-byte UTF-8: F0 9F 98 80).
    const char complete4Byte[] = {
        'A', static_cast<char>(0xF0), static_cast<char>(0x9F), static_cast<char>(0x98), static_cast<char>(0x80)};
    const std::wstring expected4Byte = L"A\U0001F600";
    CHECK(CMultiLanguage::ConvertFromUtf8(out, complete4Byte, 5) == static_cast<int32_t>(expected4Byte.size()));
    CHECK(std::wstring(out) == expected4Byte);
}

TEST_CASE("ConvertFromUtf8Buffer stops at embedded NUL and handles orphan continuations")
{
    wchar_t out[16] = {};

    const char embeddedNul[] = {'O', 'K', '\0', static_cast<char>(0xE4), 'X'};
    CHECK(CMultiLanguage::ConvertFromUtf8(out, embeddedNul, 5) == 2);
    CHECK(std::wstring(out) == L"OK");

    // Orphan continuation bytes with no lead byte fall back to MultiByteToWideChar.
    const char orphanContinuations[] = {static_cast<char>(0x80), static_cast<char>(0x80)};
    const int32_t written = CMultiLanguage::ConvertFromUtf8(out, orphanContinuations, 2);
    CHECK(written > 0);
    CHECK(out[0] == static_cast<wchar_t>(0xFFFD));
}

TEST_CASE("ConvertToUtf8 truncates on codepoint boundaries for fixed-width buffers")
{
    // 10 CJK characters = 30 UTF-8 bytes; a 30-byte buffer holds 29 bytes + NUL -> trims to 27 bytes (9 chars).
    const std::wstring tenCjk = L"\u5251\u58eb\u5251\u58eb\u5251\u58eb\u5251\u58eb\u5251\u58eb";
    char fixed30[30] = {};
    const int32_t written30 = CMultiLanguage::ConvertToUtf8(fixed30, tenCjk.c_str(), 30);
    CHECK(written30 == 27);
    CHECK(fixed30[written30] == '\0');
    CHECK(std::strlen(fixed30) == 27);
    CHECK(IsValidUtf8(fixed30, static_cast<size_t>(written30)));

    // 29-byte buffer has 28 available bytes (dangling lead byte at index 27) -> trims to 27 bytes.
    char fixed29[29] = {};
    const int32_t written29 = CMultiLanguage::ConvertToUtf8(fixed29, tenCjk.c_str(), 29);
    CHECK(written29 == 27);
    CHECK(fixed29[written29] == '\0');
    CHECK(IsValidUtf8(fixed29, static_cast<size_t>(written29)));

    // Round-trip back to wide string confirms 9 intact CJK characters and no U+FFFD.
    wchar_t roundTrip[16] = {};
    CHECK(CMultiLanguage::ConvertFromUtf8(roundTrip, fixed30, 30) == 9);
    CHECK(std::wstring(roundTrip) == tenCjk.substr(0, 9));

    // Exact fit (31-byte buffer holds all 30 bytes + NUL).
    char fixed31[31] = {};
    const int32_t written31 = CMultiLanguage::ConvertToUtf8(fixed31, tenCjk.c_str(), 31);
    CHECK(written31 == 30);
    CHECK(fixed31[written31] == '\0');
    CHECK(IsValidUtf8(fixed31, static_cast<size_t>(written31)));

    // 4-byte emoji truncation at 2-, 3-, and 4-byte capacities leaves only the preceding ASCII character.
    const std::wstring asciiAndEmoji = L"A\U0001F600";
    for (int capacity : {3, 4, 5})
    {
        char outBuf[8] = {};
        const int32_t written = CMultiLanguage::ConvertToUtf8(outBuf, asciiAndEmoji.c_str(), capacity);
        CHECK(written == 1);
        CHECK(std::string(outBuf) == "A");
        CHECK(IsValidUtf8(outBuf, static_cast<size_t>(written)));
    }
}

TEST_CASE("ConvertToUtf8 handles small capacities and unbounded output")
{
    char smallBuf[8] = {'X', 'X', 'X', 'X', 'X', 'X', 'X', 'X'};

    // Capacity 1 can only store the NUL terminator.
    CHECK(CMultiLanguage::ConvertToUtf8(smallBuf, L"ABC", 1) == 0);
    CHECK(smallBuf[0] == '\0');

    // Capacity 2 fits a single ASCII byte + NUL.
    CHECK(CMultiLanguage::ConvertToUtf8(smallBuf, L"ABC", 2) == 1);
    CHECK(std::string(smallBuf) == "A");

    // Capacity 2 cannot fit a 2-byte or 3-byte leading character -> writes empty NUL-terminated string.
    CHECK(CMultiLanguage::ConvertToUtf8(smallBuf, L"\u00E9", 2) == 0);
    CHECK(smallBuf[0] == '\0');
    CHECK(CMultiLanguage::ConvertToUtf8(smallBuf, L"\u4E2D", 2) == 0);
    CHECK(smallBuf[0] == '\0');

    // Unbounded path (maxSourceLength <= 0) writes the complete UTF-8 string.
    char unbounded[32] = {};
    const int32_t unboundedLen = CMultiLanguage::ConvertToUtf8(unbounded, L"AB\u4E2D", -1);
    CHECK(unboundedLen == 5);
    CHECK(unbounded[5] == '\0');
    CHECK(IsValidUtf8(unbounded, static_cast<size_t>(unboundedLen)));
}
