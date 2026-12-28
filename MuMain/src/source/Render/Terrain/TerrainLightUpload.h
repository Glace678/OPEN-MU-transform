// Purpose: stream dirty terrain light vertex spans through a single mapped GPU range.
// Entry points: ComputeLightUploadRange and StreamLightSpans.
// Collaborators: TerrainGpuStream and DirtyGrid.
// Invariant: clean gap vertices inside the mapped bounding range are never overwritten.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <vector>

namespace Render::Terrain::Lighting
{
struct LightVertexSpan
{
    int firstVertex = 0;
    int vertexCount = 0;
};

struct LightUploadRange
{
    std::size_t offsetBytes = 0;
    std::size_t lengthBytes = 0;
    int minVertex = 0;
};

inline LightUploadRange ComputeLightUploadRange(
    const std::vector<LightVertexSpan>& spans,
    std::size_t vertexStrideBytes)
{
    if (spans.empty() || vertexStrideBytes == 0)
        return {};

    int minVertex = spans.front().firstVertex;
    int maxEndVertex = spans.front().firstVertex + spans.front().vertexCount;
    for (const auto& span : spans)
    {
        if (span.vertexCount <= 0)
            continue;
        minVertex = std::min(minVertex, span.firstVertex);
        maxEndVertex = std::max(maxEndVertex, span.firstVertex + span.vertexCount);
    }

    if (maxEndVertex <= minVertex)
        return {};

    LightUploadRange range;
    range.minVertex = minVertex;
    range.offsetBytes = static_cast<std::size_t>(minVertex) * vertexStrideBytes;
    range.lengthBytes = static_cast<std::size_t>(maxEndVertex - minVertex) * vertexStrideBytes;
    return range;
}

// Uploads dirty spans via one mapped range when available, falling back to per-span
// sub-data uploads if mapping is unavailable or rejected. If unmap reports a corrupted
// store (e.g. context loss or driver reset), recoverStore restores the full buffer.
template <class MapRange, class Unmap, class RecoverStore, class SubData>
bool StreamLightSpans(
    const std::vector<LightVertexSpan>& spans,
    const void* sourceBuffer,
    std::size_t vertexStrideBytes,
    MapRange mapRange,
    Unmap unmap,
    RecoverStore recoverStore,
    SubData subData)
{
    if (spans.empty() || !sourceBuffer || vertexStrideBytes == 0)
        return false;

    const auto range = ComputeLightUploadRange(spans, vertexStrideBytes);
    if (range.lengthBytes == 0)
        return false;

    const auto* srcBytes = static_cast<const unsigned char*>(sourceBuffer);
    if (void* mapped = mapRange(range.offsetBytes, range.lengthBytes))
    {
        auto* dstBytes = static_cast<unsigned char*>(mapped);
        for (const auto& span : spans)
        {
            if (span.vertexCount <= 0)
                continue;
            const std::size_t dstOffset =
                static_cast<std::size_t>(span.firstVertex - range.minVertex) * vertexStrideBytes;
            const std::size_t srcOffset =
                static_cast<std::size_t>(span.firstVertex) * vertexStrideBytes;
            const std::size_t copyBytes =
                static_cast<std::size_t>(span.vertexCount) * vertexStrideBytes;
            std::memcpy(dstBytes + dstOffset, srcBytes + srcOffset, copyBytes);
        }
        if (!unmap())
            recoverStore();
        return true;
    }

    for (const auto& span : spans)
    {
        if (span.vertexCount <= 0)
            continue;
        const std::size_t byteOffset =
            static_cast<std::size_t>(span.firstVertex) * vertexStrideBytes;
        const std::size_t copyBytes =
            static_cast<std::size_t>(span.vertexCount) * vertexStrideBytes;
        subData(byteOffset, copyBytes, srcBytes + byteOffset);
    }
    return true;
}
} // namespace Render::Terrain::Lighting
