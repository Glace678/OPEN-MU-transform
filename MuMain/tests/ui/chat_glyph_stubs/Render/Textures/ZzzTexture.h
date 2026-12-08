// Purpose: Font texture descriptor stub for ChatGlyphPainter unit tests.
// Entry points: BITMAP_FONT, BITMAP_t, and Bitmaps.FindTexture.
// Collaborators: ChatGlyphPainter.cpp and ChatGlyphPainterFlushTests.cpp.
// Invariant: Exposes the shared 256px-wide BITMAP_FONT atlas metadata used by DrawCachedChatRow.
#pragma once

#include <cstdint>

inline constexpr int BITMAP_FONT = 30001;

struct BITMAP_t
{
    std::uint32_t TextureNumber{};
    float Width{};
    float Height{};
};

struct StubBitmapRegistry
{
    BITMAP_t fontAtlas{7u, 256.f, 64.f};
    const BITMAP_t* FindTexture(int id) const { return id == BITMAP_FONT ? &fontAtlas : nullptr; }
};

extern StubBitmapRegistry Bitmaps;
