#pragma once

#include <cstdint>

namespace RHI
{
enum class Topology : uint8_t
{
    TriangleList,
};

void Draw(Topology topology, uint32_t vertexCount, uint32_t firstVertex);
void DrawIndexed(Topology topology, uint32_t indexCount, uint32_t firstIndex);
}  // namespace RHI
