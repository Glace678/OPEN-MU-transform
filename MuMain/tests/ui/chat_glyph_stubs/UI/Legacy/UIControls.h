// Purpose: Minimal legacy text-color state stub for ChatGlyphPainter unit tests.
// Entry points: g_pRenderText and GetRed/GetGreen/GetBlue/GetAlpha channel extractors.
// Collaborators: ChatGlyphPainter.cpp and ChatGlyphPainterFlushTests.cpp.
// Invariant: Supplies deterministic foreground/background RGBA values without GDI/SDL.
#pragma once

#include <cstdint>

struct StubRenderText
{
    std::uint32_t bgColor{};
    std::uint32_t textColor{0xFFFFFFFFu};
    std::uint32_t GetBgColor() const { return bgColor; }
    std::uint32_t GetTextColor() const { return textColor; }
};

extern StubRenderText* g_pRenderText;

inline std::uint8_t GetRed(std::uint32_t c) { return static_cast<std::uint8_t>(c & 0xFFu); }
inline std::uint8_t GetGreen(std::uint32_t c) { return static_cast<std::uint8_t>((c >> 8) & 0xFFu); }
inline std::uint8_t GetBlue(std::uint32_t c) { return static_cast<std::uint8_t>((c >> 16) & 0xFFu); }
inline std::uint8_t GetAlpha(std::uint32_t c) { return static_cast<std::uint8_t>((c >> 24) & 0xFFu); }
