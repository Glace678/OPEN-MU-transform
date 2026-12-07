#pragma once
inline void EnableAlphaTestRaw() {}
inline void glColor4f(float, float, float, float) {}
using DialogTestOverlay = void (*)(float, float, float, float);
inline DialogTestOverlay observeDialogOverlay{};
inline void RenderColor(float x, float y, float w, float h)
{
    if (observeDialogOverlay)
        observeDialogOverlay(x, y, w, h);
}
inline void EndRenderColor() {}
inline void EnableTexture2D() {}
inline void DisableBlend() {}

using DialogTestPaint = void (*)(float, float, float, float);
inline DialogTestPaint observeDialogPaint{};
inline void RenderBitmap(int, float x, float y, float w, float h, float, float, float, float)
{
    if (observeDialogPaint)
        observeDialogPaint(x, y, w, h);
}
