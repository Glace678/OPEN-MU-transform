#pragma once

#include "Core/Platform/WinCompat.h"

extern HWND g_hWnd;

#ifndef _WIN32
inline HWND GetFocus()
{
    return g_hWnd;
}
#endif

#if defined(_DEBUG)
template <typename... Args>
inline void __TraceF(const wchar_t*, Args&&...)
{
}
#endif
