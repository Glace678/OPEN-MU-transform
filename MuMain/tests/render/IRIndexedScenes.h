#pragma once

// Shared scene stream: only the IR quad encoding changes between reference and candidate.
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Shaders/PassthroughShader.h"
#include <array>

namespace IRFixture
{
constexpr int Width = 144;
constexpr int Height = 96;
constexpr int BenchmarkQuads = 10000;

// The oracle submits one unindexed draw per Begin/End; it cannot accidentally share a batching bug.
template <bool DrawEach>
inline void Finish()
{
    IR::End();
    if constexpr (DrawEach)
        IR::Flush();
}

inline void Corner(float x, float y, float u, float v)
{
    IR::TexCoord2f(u, v);
    IR::Vertex2f(x, y);
}

inline void Quad(float x, float y, float width, float height)
{
    Corner(x, y, 0.f, 0.f);
    Corner(x + width, y, 1.f, 0.f);
    Corner(x + width, y + height, 1.f, 1.f);
    Corner(x, y + height, 0.f, 1.f);
}

template <bool DrawEach = false>
inline void Grid(int count, bool singleBegin)
{
    if (singleBegin)
        IR::Begin(GL_QUADS);
    for (int quad = 0; quad < count; ++quad)
    {
        if (!singleBegin)
            IR::Begin(GL_QUADS);
        IR::Color4ub(60 + (quad & 127), 80 + ((quad >> 1) & 127), 95 + ((quad >> 3) & 127), 255);
        Quad(float(quad & 127) + .25f, float((quad >> 7) % 90) + .25f, 2.f, 2.f);
        if (!singleBegin)
            Finish<DrawEach>();
    }
    if (singleBegin)
        Finish<DrawEach>();
}

template <bool DrawEach = false>
inline void Triangle()
{
    IR::Begin(GL_TRIANGLES);
    IR::Color4f(.9f, .35f, .64f, .7f);
    Corner(10.f, 7.f, 0.f, 0.f);
    Corner(72.f, 22.f, 1.f, 0.f);
    Corner(49.f, 74.f, .5f, 1.f);
    Finish<DrawEach>();
}

template <bool DrawEach = false>
inline void Fan()
{
    IR::Begin(GL_TRIANGLE_FAN);
    IR::Color4f(.65f, .44f, .18f, .8f);
    Corner(64, 42, .5f, .5f);
    Quad(32, 16, 50, 50);
    Corner(32, 16, 0, 0);
    Finish<DrawEach>();
}

template <bool DrawEach = false>
inline void IsolatedStrips()
{
    IR::Color4f(1, 1, 1, 1);
    for (float x : {20.f, 100.f})
    {
        IR::Begin(GL_LINE_STRIP);
        Corner(x, 49.5f, 0, 0);
        Corner(x + 8, 49.5f, 0, 0);
        Corner(x + 8, 56.5f, 0, 0);
        Finish<DrawEach>();
    }
    IR::Begin(GL_LINES);
    Corner(10, 10, 0, 0);
    Corner(130, 10, 0, 0);
    Finish<DrawEach>();
}

template <bool DrawEach = false>
inline void Mixed()
{
    for (int run = 0; run < 4; ++run)
    {
        if (run & 1) // Expand a live indexed prefix into the mixed run, not just quads following triangles.
        {
            IR::Begin(GL_QUADS);
            IR::Color4f(.67f, .31f, .79f, .7f);
            Quad(5.f, 9.f, 24.f, 36.f);
            Finish<DrawEach>();
        }
        Triangle<DrawEach>();
        IR::Begin(GL_QUADS);
        IR::Color4f(.3f, .8f, .55f, .6f);
        Quad(22.f + run, 22.f, 62.f, 31.f);
        Finish<DrawEach>();
        Fan<DrawEach>();
        IsolatedStrips<DrawEach>();
    }
}

template <bool DrawEach = false>
inline void Incomplete()
{
    for (GLenum mode : {GL_QUADS, GL_TRIANGLES, GL_LINES, GL_LINE_STRIP})
    {
        IR::Begin(mode);
        Corner(130, 80, 1, 1);
        Finish<DrawEach>();
    }
    Triangle<DrawEach>();
    IR::Begin(GL_QUADS);
    Quad(16.f, 10.f, 65.f, 36.f);
    Corner(128, 76, 1, 1);
    Finish<DrawEach>();
}

template <bool DrawEach = false>
inline void SpriteBlock(float x)
{
    IR::Begin(GL_QUADS);
    IR::Color4f(.75f, .6f, .4f, .7f);
    Quad(x, 8.f, 80.f, 72.f);
    Finish<DrawEach>();
}

template <bool DrawEach = false>
inline void Emit(int scene)
{
    switch (scene)
    {
        case 0: Grid<DrawEach>(4000, false); break;
        case 1: Mixed<DrawEach>(); break;
        case 2: SetAlphaFuncRef(.5f); EnableAlphaTest(false); SpriteBlock<DrawEach>(8.f); break;
        case 3: EnableAlphaBlend(); SpriteBlock<DrawEach>(8.f); SpriteBlock<DrawEach>(25.f); break;
        case 4: IsolatedStrips<DrawEach>(); break;
        case 5:
            Triangle<DrawEach>();
            IR::Flush(); // seed a 3-vertex ring offset, then force a genuinely indexed oversize run
            Grid<DrawEach>(18003, true); // exceeds the static index pattern inside a *single* Begin
            for (int burst = 0; burst < 3; ++burst)
            {
                IR::Flush();
                Grid<DrawEach>(6000, false);
            }
            break;
        case 6: Incomplete<DrawEach>(); break;
        case 7:
            Triangle<DrawEach>();
            IR::Begin(GL_TRIANGLES);
            Corner(12, 12, 0, 0); // Flush an ended triangle while a second triangle is open.
            IR::Flush();
            Corner(92, 22, 1, 0);
            Corner(32, 85, 0, 1);
            Finish<DrawEach>();
            break;
        case 8:
            SpriteBlock<DrawEach>(4.f);
            IR::Begin(GL_QUADS);
            PassthroughShader::Instance().SetUseTexture(false);
            Quad(23.f, 13.f, 28.f, 41.f);
            Finish<DrawEach>();
            SpriteBlock<DrawEach>(47.f); // next Begin must restore textured drawing
            break;
        case 9:
            EnableAlphaTest(false);
            SetAlphaFuncRef(.95f);
            SpriteBlock<DrawEach>(4.f);
            SetAlphaFuncRef(.5f); // A pending textured run must still pick up a dirty alpha uniform.
            SpriteBlock<DrawEach>(53.f);
            break;
    }
}
}
