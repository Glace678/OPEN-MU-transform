#pragma once

#include "Camera/ClipFrustum.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace Render::Terrain
{
// 256 vertices per side address 255 real tiles, not 256. A chunk includes
// the last vertex at its upper edge, which is shared by its neighbour.
class TerrainVisibility
{
public:
    static constexpr int VertexSide = 256;
    static constexpr int TileSide = VertexSide - 1;
    static constexpr int ChunkSide = 16;
    static constexpr int ChunksPerSide = VertexSide / ChunkSide;
    static constexpr int DrawBlock = 4;
    static_assert(ChunkSide % DrawBlock == 0);

    struct Heights
    {
        float low = std::numeric_limits<float>::infinity();
        float high = -std::numeric_limits<float>::infinity();
        bool special = false;

        void Add(float z)
        {
            if (!std::isfinite(z))
            {
                low = -std::numeric_limits<float>::infinity();
                high = std::numeric_limits<float>::infinity();
                return;
            }
            low = std::min(low, z);
            high = std::max(high, z);
        }

        void Include(const Heights& other)
        {
            low = std::min(low, other.low);
            high = std::max(high, other.high);
            special |= other.special;
        }
    };

    struct Padding
    {
        float left = 0.f;
        float y = 0.f;
        float above = 0.f;
    };

    void InvalidateAll() { dirty_.fill(true); }

    void InvalidateVertex(int x, int y)
    {
        for (int cy = std::max(y - 1, 0) / ChunkSide; cy <= y / ChunkSide; ++cy)
            for (int cx = std::max(x - 1, 0) / ChunkSide; cx <= x / ChunkSide; ++cx)
                dirty_[cy * ChunksPerSide + cx] = true;
    }

    template<class Sample>
    bool TestChunk(const Camera::ClipFrustum& frustum, int cx, int cy, float tileSize, float specialHeight,
                   const Padding& pad, const Sample& sample, Camera::ClipFrustum::Mask& mask)
    {
        const int x0 = cx * ChunkSide;
        const int y0 = cy * ChunkSide;
        const int x1 = std::min(x0 + ChunkSide, TileSide);
        const int y1 = std::min(y0 + ChunkSide, TileSide);
        const int index = cy * ChunksPerSide + cx;
        if (dirty_[index])
        {
            Heights heights;
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                    heights.Include(sample(x, y));
            envelopes_[index] = heights;
            dirty_[index] = false;
        }
        return frustum.Refine(Box(x0, y0, x1, y1, tileSize, specialHeight, pad, envelopes_[index]), mask);
    }

    template<class Sample, class Draw>
    void Visit(const Camera::ClipFrustum& frustum, float tileSize, float specialHeight,
               const Padding& pad, const Sample& sample, const Draw& draw)
    {
        struct ChunkTest
        {
            Camera::ClipFrustum::Mask planes;
            bool visible;
        };
        std::array<ChunkTest, ChunksPerSide> row{};
        for (int cy = 0; cy < ChunksPerSide; ++cy)
        {
            const int y0 = cy * ChunkSide;
            const int y1 = std::min(y0 + ChunkSide, TileSide);
            for (int cx = 0; cx < ChunksPerSide; ++cx)
            {
                auto mask = Camera::ClipFrustum::AllPlanes;
                const bool visible = TestChunk(frustum, cx, cy, tileSize, specialHeight, pad, sample, mask);
                row[cx] = {mask, visible};
            }

            // Retain the old 4x4 block-major draw order across chunks:
            // needed by the transparent after-pass and render-time emitters.
            for (int by = y0; by < y1; by += DrawBlock)
                for (int cx = 0; cx < ChunksPerSide; ++cx)
                {
                    if (!row[cx].visible)
                        continue;
                    const int x0 = cx * ChunkSide;
                    const int x1 = std::min(x0 + ChunkSide, TileSide);
                    for (int bx = x0; bx < x1; bx += DrawBlock)
                        for (int y = by; y < std::min(by + DrawBlock, y1); ++y)
                            for (int x = bx; x < std::min(bx + DrawBlock, x1); ++x)
                            {
                                auto mask = row[cx].planes;
                                if (mask)
                                {
                                    Heights tile = sample(x, y);
                                    tile.Include(sample(x + 1, y));
                                    tile.Include(sample(x, y + 1));
                                    tile.Include(sample(x + 1, y + 1));
                                    if (!frustum.Refine(Box(x, y, x + 1, y + 1, tileSize, specialHeight, pad, tile),
                                                        mask))
                                        continue;
                                }
                                draw(x, y);
                            }
                }
        }
    }

private:
    std::array<Heights, ChunksPerSide * ChunksPerSide> envelopes_{};
    std::array<bool, ChunksPerSide * ChunksPerSide> dirty_ = [] {
        std::array<bool, ChunksPerSide * ChunksPerSide> dirty{};
        dirty.fill(true);
        return dirty;
    }();

    static Camera::ClipFrustum::Box Box(int x0, int y0, int x1, int y1, float tileSize, float specialHeight,
                                        const Padding& pad, Heights heights)
    {
        if (heights.special)
            heights.Add(specialHeight);
        return {{x0 * tileSize - pad.left, y0 * tileSize - pad.y, heights.low},
                {x1 * tileSize, y1 * tileSize + pad.y, heights.high + pad.above}};
    }
};
}
