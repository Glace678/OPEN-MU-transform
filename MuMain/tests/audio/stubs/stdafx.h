// Test-only stub stdafx.h for compiling SdlSfxPlayer.cpp in headless unit tests.
// Uses real Core/Platform/WinCompat.h types and thread-safe diagnostic sinks so
// concurrent TSan runs do not race on logging globals.
#pragma once

#include <atomic>

#include "Core/Platform/WinCompat.h"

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
