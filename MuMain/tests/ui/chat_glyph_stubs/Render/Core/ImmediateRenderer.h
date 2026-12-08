// Purpose: ImmediateRenderer stub capturing flush barriers for ChatGlyphPainter unit tests.
// Entry points: IR::Flush with production IR::FlushCause tags.
// Collaborators: ChatGlyphPainter.cpp and ChatGlyphPainterFlushTests.cpp.
// Invariant: Signature and FlushCause enumerators match Render/Core/ImmediateRenderer.h.
#pragma once

namespace IR
{
enum class FlushCause
{
    Texture,
    Blend,
    Depth,
    Program,
    Uniform,
    Matrix,
    Draw,
    Other,
};

void Flush(FlushCause cause = FlushCause::Other);
} // namespace IR
