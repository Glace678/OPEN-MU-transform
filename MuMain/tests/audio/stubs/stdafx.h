// Minimal test-only stdafx.h for compiling AudioPlayer.cpp and SdlSfxPlayer.cpp
// in headless unit tests without pulling in OpenGL or the full client PCH.
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <atomic>

#include "Core/Platform/WinCompat.h"

using GLvoid = void;

constexpr int MCD_ERROR = 1;

struct TestErrorReport
{
    std::atomic<int> writeCount{0};

    template <typename... Args>
    void Write(const wchar_t*, Args&&...)
    {
        writeCount.fetch_add(1, std::memory_order_relaxed);
    }
};

struct TestConsoleDebug
{
    std::atomic<int> writeCount{0};

    template <typename... Args>
    void Write(int, const wchar_t*, Args&&...)
    {
        writeCount.fetch_add(1, std::memory_order_relaxed);
    }
};

extern TestErrorReport   g_ErrorReport;
extern TestConsoleDebug* g_ConsoleDebug;
