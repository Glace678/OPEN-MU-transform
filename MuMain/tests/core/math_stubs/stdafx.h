// Test-only stub stdafx.h: lets the real Core/Math/ZzzMathLib.cpp compile in a
// headless unit test without pulling in OpenGL/SDL/Win32 headers.
#pragma once

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string.h>

typedef float vec_t;
typedef vec_t vec2_t[2];
typedef vec_t vec3_t[3];
typedef vec_t vec4_t[4];
typedef vec_t vec34_t[3][4];

#include "Core/Math/ZzzMathLib.h"
