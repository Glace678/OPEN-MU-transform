// 职责：以连续地形块和瓦片的高度包络缩减绘制范围。
// 入口：InvalidateVertex、TestChunk 和 Visit。
// 上游：TerrainVisibilityRuntime 将 CPU/GPU 高度作为采样器传入。
// 下游：ClipFrustum 细化块与瓦片的平面集合。
// 不变量：共享边界影响两侧块；保留透明层所需的 4x4 顺序。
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
        for (int chunkY = 0; chunkY < ChunksPerSide; ++chunkY)
        {
            const int yStart = chunkY * ChunkSide;
            const int yEnd = std::min(yStart + ChunkSide, TileSide);
            const auto row = TestChunkRow(frustum, chunkY, tileSize, specialHeight, pad, sample);

            // Keep the 4x4 block-major order across chunks for transparent draws and emitters.
            for (int blockY = yStart; blockY < yEnd; blockY += DrawBlock)
            {
                const int blockYEnd = std::min(blockY + DrawBlock, yEnd);
                for (int chunkX = 0; chunkX < ChunksPerSide; ++chunkX)
                {
                    if (!row[chunkX].visible)
                        continue;
                    VisitChunkRow(frustum, chunkX, blockY, blockYEnd, tileSize, specialHeight,
                                  pad, row[chunkX].planes, sample, draw);
                }
            }
        }
    }

private:
    struct ChunkTest
    {
        Camera::ClipFrustum::Mask planes;
        bool visible;
    };

    template<class Sample>
    std::array<ChunkTest, ChunksPerSide> TestChunkRow(const Camera::ClipFrustum& frustum,
        int chunkY, float tileSize, float specialHeight, const Padding& pad, const Sample& sample)
    {
        std::array<ChunkTest, ChunksPerSide> row{};
        for (int chunkX = 0; chunkX < ChunksPerSide; ++chunkX)
        {
            auto planes = Camera::ClipFrustum::AllPlanes;
            const bool visible = TestChunk(frustum, chunkX, chunkY, tileSize, specialHeight, pad, sample, planes);
            row[chunkX] = {planes, visible};
        }
        return row;
    }

    template<class Sample>
    static bool TileMayDraw(const Camera::ClipFrustum& frustum,
        int x, int y, float tileSize, float specialHeight, const Padding& pad,
        Camera::ClipFrustum::Mask planes, const Sample& sample)
    {
        if (!planes)
            return true;

        Heights tile = sample(x, y);
        tile.Include(sample(x + 1, y));
        tile.Include(sample(x, y + 1));
        tile.Include(sample(x + 1, y + 1));
        const auto bounds = Box(x, y, x + 1, y + 1, tileSize, specialHeight, pad, tile);
        return frustum.Refine(bounds, planes);
    }

    template<class Sample, class Draw>
    static void VisitChunkRow(const Camera::ClipFrustum& frustum, int chunkX, int blockY, int blockYEnd,
        float tileSize, float specialHeight, const Padding& pad, Camera::ClipFrustum::Mask planes,
        const Sample& sample, const Draw& draw)
    {
        const int xStart = chunkX * ChunkSide;
        const int xEnd = std::min(xStart + ChunkSide, TileSide);
        for (int blockX = xStart; blockX < xEnd; blockX += DrawBlock)
        {
            const int blockXEnd = std::min(blockX + DrawBlock, xEnd);
            for (int y = blockY; y < blockYEnd; ++y)
            {
                for (int x = blockX; x < blockXEnd; ++x)
                {
                    if (!TileMayDraw(frustum, x, y, tileSize, specialHeight, pad, planes, sample))
                        continue;
                    draw(x, y);
                }
            }
        }
    }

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

// Caches maximum grass height across [slotBegin, slotEnd) until invalidated or active world changes.
class GrassPaddingCache
{
public:
    void Invalidate() noexcept { dirty_ = true; }

    template<class LookupHeight>
    float MaxHeight(int activeWorld, int slotBegin, int slotEnd, const LookupHeight& lookupHeight)
    {
        if (!dirty_ && activeWorld == cachedWorld_)
            return cachedMaxHeight_;

        float maxHeight = 0.f;
        for (int slot = slotBegin; slot < slotEnd; ++slot)
        {
            const float textureHeight = lookupHeight(slot);
            if (textureHeight > 0.f)
                maxHeight = std::max(maxHeight, textureHeight * 2.f);
        }
        cachedMaxHeight_ = maxHeight;
        cachedWorld_ = activeWorld;
        dirty_ = false;
        return cachedMaxHeight_;
    }

private:
    float cachedMaxHeight_ = 0.f;
    int cachedWorld_ = -1;
    bool dirty_ = true;
};
}
