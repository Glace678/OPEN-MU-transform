// Test-only stub stdafx.h: lets the real CommonDataSaver.cpp and
// CommonDataSaver.inl compile in a standalone doctest binary without pulling
// in the full game precompiled header, SDL3, or OpenGL.
#pragma once

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <functional>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include "Core/Platform/WinCompat.h"
#include "Core/Platform/SecureCrt.h"
#include "Core/Platform/WinFile.h"
#include "Core/Platform/WinFileFind.h"
#include "Core/Platform/WinApiShims.h"
#endif

// Declarations required by two-phase lookup in CreateStandardSaveConfig (CommonDataSaver.inl).
inline void BuxConvert(BYTE*, std::size_t) {}
inline DWORD GenerateCheckSum2(BYTE*, DWORD, DWORD) { return 0; }
