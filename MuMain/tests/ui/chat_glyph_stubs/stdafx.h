// Purpose: Minimal precompiled-header stub for standalone ChatGlyphPainter unit tests.
// Entry points: Provides standard C++ headers and color wrapper declarations without GL context.
// Collaborators: ChatGlyphPainter.cpp and ChatGlyphPainterFlushTests.cpp.
// Invariant: Macro-safe NOMINMAX environment on Windows and POSIX toolchains.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

void glColor4ub(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a);
void glColor4f(float r, float g, float b, float a);
