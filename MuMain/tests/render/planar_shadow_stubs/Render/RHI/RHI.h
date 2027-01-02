// Minimal test-only RHI stub for compiling PlanarShadowShader.cpp in isolation.
#pragma once

namespace RHI
{
enum class Topology
{
    TriangleList,
};

void Draw(Topology topology, int vertexCount, int firstVertex);
void DrawIndexed(Topology topology, unsigned indexCount, unsigned firstIndex);
}  // namespace RHI
