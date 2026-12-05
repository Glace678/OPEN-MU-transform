#pragma once
#include "BillboardBasis.h"
#include "Camera/CameraState.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Textures/ZzzOpenglUtil.h"

namespace Render::Effects
{
// Explicit state boundaries: a fallback sprite, different blend/depth or texture
// MUST end the open QUADS call before changing renderer state.
class BillboardStream
{
    BillboardBasis basis{g_Camera.Matrix};
    bool opened = false;
public:
    ~BillboardStream() { Close(); }
    void Close() { if (opened) { IR::End(); opened = false; } }
    void Begin(int texture) { BindTexture(texture); IR::Begin(GL_QUADS); opened = true; }
    void Emit(const float* pos, float width, float height, float rotation, const float* rgb, float alpha)
    {
        IR::Color4f(rgb[0], rgb[1], rgb[2], alpha);
        basis.Quad(pos, width*.5f, height*.5f, rotation, [](float u, float v, float x, float y, float z) {
            IR::TexCoord2f(u,v); IR::Vertex3f(x,y,z);
        });
    }
};
}
