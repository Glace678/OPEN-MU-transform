// Responsibility: Minimal StringUtils::WideToNarrow stub for isolated CSV exporter tests.
// Entry: Included by ItemDataExportAsCSV.cpp and SkillDataExportAsCSV.cpp via target-local stubs/.
// Invariant: Uses platform WideCharToMultiByte(CP_UTF8) for deterministic UTF-8 conversion.
#pragma once

#include "Core/Platform/WinCompat.h"
#include "Core/Platform/WinNls.h"
#include <string>

namespace StringUtils
{
inline std::string WideToNarrow(const wchar_t* wideStr)
{
    if (!wideStr || !wideStr[0])
    {
        return std::string();
    }
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wideStr, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1)
    {
        return std::string();
    }
    std::string out(static_cast<size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wideStr, -1, out.data(), needed, nullptr, nullptr);
    return out;
}
}  // namespace StringUtils
