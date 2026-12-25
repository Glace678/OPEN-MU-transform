// MultiLanguage.cpp: implementation of the CMultiLanguage class.
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"

#include <cstring>

CMultiLanguage* CMultiLanguage::ms_Singleton = NULL;

CMultiLanguage::CMultiLanguage(std::wstring strSelectedML)
{
    ms_Singleton = this;

    if (wcsicmp(strSelectedML.c_str(), L"ENG") == 0)
    {
        byLanguage = 0;
    }
    else if (wcsicmp(strSelectedML.c_str(), L"POR") == 0)
    {
        byLanguage = 1;
    }
    else if (wcsicmp(strSelectedML.c_str(), L"SPN") == 0)
    {
        byLanguage = 2;
    }
    else
    {
        byLanguage = 0;
    }
}

BYTE CMultiLanguage::GetLanguage()
{
    return byLanguage;
}

namespace
{
// Returns a prefix length that drops an incomplete trailing UTF-8 sequence
// (including a dangling multi-byte lead byte with zero continuation bytes).
int TrimIncompleteTrailingUtf8Bytes(const char* utf8Bytes, int byteCount)
{
    if (utf8Bytes == nullptr || byteCount <= 0)
    {
        return 0;
    }

    int continuationByteCount = 0;
    int leadIndex             = byteCount - 1;
    while (leadIndex >= 0 && (static_cast<unsigned char>(utf8Bytes[leadIndex]) & 0xC0) == 0x80)
    {
        ++continuationByteCount;
        --leadIndex;
    }

    if (leadIndex < 0 || continuationByteCount > 3)
    {
        return byteCount;
    }

    const unsigned char leadByte                  = static_cast<unsigned char>(utf8Bytes[leadIndex]);
    int                 expectedContinuationBytes = 0;
    if ((leadByte & 0xE0) == 0xC0)
    {
        expectedContinuationBytes = 1;
    }
    else if ((leadByte & 0xF0) == 0xE0)
    {
        expectedContinuationBytes = 2;
    }
    else if ((leadByte & 0xF8) == 0xF0)
    {
        expectedContinuationBytes = 3;
    }

    if (expectedContinuationBytes > 0 && continuationByteCount < expectedContinuationBytes)
    {
        return leadIndex;
    }

    return byteCount;
}
}  // namespace

/**
 * Converts a UTF-8 byte buffer to UTF-16.
 *
 * Reads up to @p maxSourceLength bytes from @p source (which may or may not
 * be null-terminated) and writes the converted UTF-16 characters to @p target.
 * The required number of UTF-16 characters is determined first using
 * MultiByteToWideChar().
 *
 * If a null terminator exists within the processed byte range, it is copied
 * by the conversion. Otherwise, the function appends one when possible.
 *
 * @param target Destination buffer for the UTF-16 output.
 * @param source UTF-8 encoded byte buffer.
 * @param maxSourceLength Maximum number of bytes to read from @p source.
 *
 * @return Number of UTF-16 characters written (excluding the null terminator
 *         when present). Returns 0 on failure.
 *
 * @note The caller must ensure @p target is large enough to hold the converted
 *       UTF-16 string plus a terminating null character.
 */
int32_t CMultiLanguage::ConvertFromUtf8Buffer(wchar_t* target, size_t targetCapacity, const char* source,
                                              int maxSourceLength)
{
    if (target == nullptr)
    {
        return 0;
    }

    if (source == nullptr || maxSourceLength == 0 || targetCapacity == 1)
    {
        target[0] = L'\0';
        return 0;
    }

    int effectiveLength = maxSourceLength;

    // Fixed-size on-disk text fields are byte-windowed rather than NUL-safe:
    // if the window ends in the middle of a multi-byte UTF-8 sequence, the
    // dangling lead byte converts to U+FFFD (shown as a stray diamond glyph).
    // Stop at the first embedded NUL when present; otherwise walk the end back
    // to the last complete code point boundary.
    if (effectiveLength > 0)
    {
        bool terminatorInside = false;
        for (int i = 0; i < effectiveLength; ++i)
        {
            if (source[i] == '\0')
            {
                effectiveLength  = i;
                terminatorInside = true;
                break;
            }
        }

        if (!terminatorInside)
        {
            effectiveLength = TrimIncompleteTrailingUtf8Bytes(source, effectiveLength);
        }
    }
    else
    {
        effectiveLength = static_cast<int>(std::strlen(source));
    }

    if (effectiveLength <= 0)
    {
        target[0] = L'\0';
        return 0;
    }

    // Determine how many wide characters are needed for the non-NUL prefix
    const int requiredChars = MultiByteToWideChar(CP_UTF8, 0, source, effectiveLength, nullptr, 0);
    if (requiredChars <= 0)
    {
        target[0] = L'\0';
        return 0;
    }

    if (targetCapacity > 0 && static_cast<size_t>(requiredChars) >= targetCapacity)
    {
        std::wstring tmp(static_cast<size_t>(requiredChars), L'\0');
        const int    writtenFull = MultiByteToWideChar(CP_UTF8, 0, source, effectiveLength, tmp.data(), requiredChars);
        if (writtenFull <= 0)
        {
            target[0] = L'\0';
            return 0;
        }

        size_t copyLen = std::min<size_t>(static_cast<size_t>(writtenFull), targetCapacity - 1);
        if constexpr (sizeof(wchar_t) == 2)
        {
            if (copyLen > 0 && tmp[copyLen - 1] >= 0xD800 && tmp[copyLen - 1] <= 0xDBFF)
            {
                --copyLen;
            }
        }

        if (copyLen > 0)
        {
            std::memcpy(target, tmp.data(), copyLen * sizeof(wchar_t));
        }
        target[copyLen] = L'\0';
        return static_cast<int32_t>(copyLen);
    }

    // Perform the conversion directly when destination fits all characters + NUL
    const int written = MultiByteToWideChar(CP_UTF8, 0, source, effectiveLength, target, requiredChars);
    if (written <= 0)
    {
        target[0] = L'\0';
        return 0;
    }

    target[written] = L'\0';
    return written;
}

int32_t CMultiLanguage::ConvertToUtf8(char* target, const wchar_t* source, int maxSourceLength)
{
    if (target == nullptr || source == nullptr)
    {
        return 0;
    }

    // In this codebase, maxSourceLength is effectively used as the destination buffer capacity.
    const int requiredBytesWithNull = WideCharToMultiByte(CP_UTF8, 0, source, -1, nullptr, 0, nullptr, nullptr);
    if (requiredBytesWithNull <= 0)
    {
        target[0] = '\0';
        return 0;
    }

    if (maxSourceLength > 0)
    {
        std::string tmp;
        tmp.resize(requiredBytesWithNull);
        const int writtenWithNull =
            WideCharToMultiByte(CP_UTF8, 0, source, -1, tmp.data(), requiredBytesWithNull, nullptr, nullptr);
        if (writtenWithNull <= 0)
        {
            target[0] = '\0';
            return 0;
        }

        const int available = std::max<int>(0, maxSourceLength - 1);
        const int srcLen    = std::max<int>(0, writtenWithNull - 1);
        int       copyLen   = std::min<int>(srcLen, available);
        if (copyLen < srcLen)
        {
            copyLen = TrimIncompleteTrailingUtf8Bytes(tmp.data(), copyLen);
        }

        if (copyLen > 0)
        {
            std::memcpy(target, tmp.data(), static_cast<size_t>(copyLen));
        }
        target[copyLen] = '\0';
        return copyLen;
    }

    const int requiredBytes = requiredBytesWithNull;
    if (requiredBytes <= 0)
    {
        target[0] = '\0';
        return 0;
    }

    const int written = WideCharToMultiByte(CP_UTF8, 0, source, -1, target, requiredBytes, nullptr, nullptr);
    if (written <= 0)
    {
        target[0] = '\0';
        return 0;
    }

    // When source length is -1, WinAPI includes the null terminator in 'written'.
    return written > 0 ? (written - 1) : 0;
}

WPARAM CMultiLanguage::ConvertFulltoHalfWidthChar(DWORD wParam)
{
    auto Char = (wchar_t)(wParam);

    if (Char >= 0xFF01 && Char <= 0xFF5A)
        wParam -= 0xFEE0;
    else if (Char == 0x3000)
        wParam = 0x0020;

    return wParam;
}