#pragma once

#include <cstddef>
#include <cstdint>

class CMultiLanguage
{
public:
    static std::int32_t ConvertFromUtf8Buffer(wchar_t* target, std::size_t targetCapacity, const char* source,
                                              int maxSourceLength);
    static std::int32_t ConvertToUtf8(char* target, const wchar_t* source, int maxSourceLength = -1);
};
