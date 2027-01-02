#pragma once

namespace FrameProfiler
{
enum class Counter
{
    UniformWrites,
    BufferUpdates,
};

void CountGLCall(Counter counter);
void TagBufferOrphan();
}  // namespace FrameProfiler
