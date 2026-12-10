#pragma once

class CGlobalBitmap;
struct BITMAP_t;

namespace Render::Sprites
{
// The global bitmap store calls these on the render owner thread before releasing
// a published bitmap. Sprites do not acquire a reference or follow a reused slot.
void DetachSpriteTexture(const CGlobalBitmap& store, const BITMAP_t& bitmap) noexcept;
void DetachAllSpriteTextures(const CGlobalBitmap& store) noexcept;
}
