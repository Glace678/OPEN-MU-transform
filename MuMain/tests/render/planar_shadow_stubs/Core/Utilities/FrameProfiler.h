// Minimal test-only FrameProfiler stub for compiling PlanarShadowShader.cpp in isolation.
#pragma once

namespace FrameProfiler
{
enum class Counter
{
    UniformWrites,
    BufferUpdates,
};

inline void CountGLCall(Counter) {}
inline void TagBufferOrphan() {}
}  // namespace FrameProfiler
