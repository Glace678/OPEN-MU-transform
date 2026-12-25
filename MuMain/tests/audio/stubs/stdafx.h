// Minimal test-only stdafx.h so AudioPlayer.cpp compiles in a headless unit
// test without pulling in OpenGL or the full client precompiled header.
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "Core/Platform/WinCompat.h"

using GLvoid = void;
