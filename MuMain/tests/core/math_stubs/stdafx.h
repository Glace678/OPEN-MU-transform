// Purpose: Provide a minimal preamble for isolated Core/Math unit tests.
// Entry points: Compilation of the real ZzzMathLib.cpp implementation.
// Collaborators: Core/Math/ZzzMathLib.h.
// Invariant: No platform, rendering, or game-state headers are pulled in.
#pragma once

#include <cassert>
#include <cmath>
#include <cstdint>

typedef float vec_t;
typedef vec_t vec2_t[2];
typedef vec_t vec3_t[3];
typedef vec_t vec4_t[4];
typedef vec_t vec34_t[3][4];

#include "Core/Math/ZzzMathLib.h"
