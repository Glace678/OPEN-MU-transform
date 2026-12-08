// Purpose: RHI texture-upload stub recording BITMAP_FONT sub-rect updates in unit tests.
// Entry points: RHI::TextureHandle and RHI::UpdateTexture.
// Collaborators: ChatGlyphPainter.cpp and ChatGlyphPainterFlushTests.cpp.
// Invariant: Matches production RHI::UpdateTexture signature without requiring OpenGL.
#pragma once

#include <cstdint>

namespace RHI
{
template <typename Tag>
struct Handle
{
    std::uint32_t id = 0;
    bool IsValid() const { return id != 0; }
    bool operator==(const Handle&) const = default;
};
using TextureHandle = Handle<struct TextureTag>;

void UpdateTexture(TextureHandle handle, int x, int y, int w, int h, const void* pixelsRGBA);
} // namespace RHI
