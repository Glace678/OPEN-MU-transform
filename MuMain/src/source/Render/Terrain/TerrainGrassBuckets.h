// Purpose: bucket visible terrain grass quads by grass texture layer without per-frame heap churn.
// Entry points: GrassBucketTable::Push, Flush, Reset and Release.
// Collaborators: TerrainTilePass and ZzzLodTerrain during the TERRAIN_MAP_GRASS pass.
// Invariant: active bucket count resets after Flush/Reset while vector capacities persist across frames.
#pragma once

#include <cstddef>
#include <vector>

namespace Render::Terrain
{
struct GrassQuadVertex
{
    float position[3];
    float color[3];
    float texCoord[2];
};

struct GrassQuad
{
    GrassQuadVertex corners[4];
};

struct GrassLayerBucket
{
    int layer = 0;
    std::vector<GrassQuad> quads;
};

class GrassBucketTable
{
public:
    void Push(int layer, const GrassQuad& quad)
    {
        GrassLayerBucket& bucket = FindOrAcquireBucket(layer);
        bucket.quads.push_back(quad);
    }

    template <class SubmitBucket>
    void Flush(SubmitBucket&& submit)
    {
        for (int index = 0; index < activeBucketCount_; ++index)
        {
            const GrassLayerBucket& bucket = buckets_[static_cast<std::size_t>(index)];
            if (bucket.quads.empty())
                continue;
            submit(bucket.layer, bucket.quads);
        }
        Reset();
    }

    void Reset() noexcept
    {
        activeBucketCount_ = 0;
    }

    void Release() noexcept
    {
        buckets_.clear();
        activeBucketCount_ = 0;
    }

    [[nodiscard]] bool Empty() const noexcept
    {
        return activeBucketCount_ == 0;
    }

    [[nodiscard]] int ActiveBucketCount() const noexcept
    {
        return activeBucketCount_;
    }

    [[nodiscard]] const GrassLayerBucket& BucketAt(int index) const
    {
        return buckets_[static_cast<std::size_t>(index)];
    }

    [[nodiscard]] std::size_t SlotCapacity() const noexcept
    {
        return buckets_.size();
    }

private:
    GrassLayerBucket& FindOrAcquireBucket(int layer)
    {
        for (int index = 0; index < activeBucketCount_; ++index)
        {
            GrassLayerBucket& existing = buckets_[static_cast<std::size_t>(index)];
            if (existing.layer == layer)
                return existing;
        }
        if (activeBucketCount_ >= static_cast<int>(buckets_.size()))
            buckets_.emplace_back();
        GrassLayerBucket& acquired = buckets_[static_cast<std::size_t>(activeBucketCount_++)];
        acquired.layer = layer;
        acquired.quads.clear();
        return acquired;
    }

    std::vector<GrassLayerBucket> buckets_;
    int activeBucketCount_ = 0;
};
}
