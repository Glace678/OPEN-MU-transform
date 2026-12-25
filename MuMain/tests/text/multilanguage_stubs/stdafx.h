// Minimal test-only stdafx.h stub for compiling MultiLanguage.cpp in isolation.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cwchar>
#include <windows.h>
#ifdef _MSC_VER
#ifndef wcsicmp
#define wcsicmp _wcsicmp
#endif
#endif
#else
#include <wchar.h>
#include "Core/Platform/WinCompat.h"
#include "Core/Platform/WinNls.h"

inline int wcsicmp(const wchar_t* lhs, const wchar_t* rhs)
{
    return wcscasecmp(lhs, rhs);
}
#endif

#include "Data/Translation/MultiLanguage.h"
