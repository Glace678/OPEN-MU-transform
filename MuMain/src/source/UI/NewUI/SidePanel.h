#pragma once

#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "UI/Legacy/UIControls.h"
#include "UI/NewUI/NewUICommon.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Widgets/NewUIButton.h"
#include "UI/Widgets/PanelCanvas.h"

namespace UI::Layout
{
// 2D side panels keep their existing docked right edge. World mouse coordinates,
// camera, item previews and neighbouring legacy columns are left untouched.
class SidePanel
{
    PanelCanvas canvas;
    int right;

public:
    explicit SidePanel(int rightEdge)
        : canvas(PanelCanvas::ForRates(g_fScreenRate_x, g_fScreenRate_y).AtRightEdge(static_cast<float>(rightEdge))),
          right(rightEdge)
    {}

    int X(int x) const { return canvas.TextX(x); }
    int Width(int width) const { return canvas.TextWidth(width); }
    int Span(int start, int width) const { return (std::max)(1, X(start + width) - X(start)); }

    bool Hit(int x, int y, int w, int h) const { return SEASON3B::CheckMouseIn(X(x), y, Span(x, w), h); }

    void Image(GLuint image, float x, float y, float w, float h, float sourceX = 0.f, float sourceY = 0.f) const
    {
        const auto* bitmap = Bitmaps.FindTexture(image);
        if (!bitmap || bitmap->Width <= 0.f || bitmap->Height <= 0.f)
            return;
        // Transform the quad without cropping the original source rect or
        // overwriting the tint set by the calling window.
        RenderBitmap(image, canvas.X(x), y, canvas.W(w), h, (sourceX + 0.5f) / bitmap->Width,
                     (sourceY + 0.5f) / bitmap->Height,
                     (w - 1.f) / bitmap->Width, (h - 1.f) / bitmap->Height);
    }

    void Image(GLuint image, float x, float y, float w, float h, float sourceX, float sourceY, DWORD color) const
    {
        if (!Bitmaps.FindTexture(image))
            return;
        SEASON3B::RenderImageStretch(image, canvas.X(x), y, canvas.W(w), h, sourceX, sourceY, w, h, color);
    }

    void Bitmap(GLuint image, float x, float y, float w, float h, float u = 0.f, float v = 0.f) const
    {
        RenderBitmap(image, canvas.X(x), y, canvas.W(w), h, u, v);
    }

    void Color(float x, float y, float w, float h) const { RenderColor(canvas.X(x), y, canvas.W(w), h); }

    void Text(int x, int y, const wchar_t* text, int width = 0, int height = 0, int sort = RT3_SORT_LEFT) const
    {
        if (!text || !*text)
            return;
        constexpr int kDefaultRightInset = 8;
        const int available = width > 0 ? width : right - x - kDefaultRightInset;
        if (available <= 0)
            return;
        if (sort == RT3_SORT_LEFT)
            sort = RT3_SORT_LEFT_FIT;
        else if (sort == RT3_SORT_CENTER)
            sort = RT3_SORT_CENTER_FIT;
        g_pRenderText->RenderText(X(x), y, text, Span(x, available), height, sort);
    }

    void Button(SEASON3B::CNewUIButton& button, int x, int y, int w, int h) const
    {
        button.SetSourceSize(w, h);
        button.ChangeButtonInfo(X(x), y, Span(x, w), h);
    }

    bool CloseCorner(SEASON3B::CNewUISystem& system, int x, int y, DWORD key) const
    {
        constexpr int kCornerX = 169, kCornerY = 7, kWidth = 13, kHeight = 12;
        return system.HandleFrameCornerClose(X(x + kCornerX), y + kCornerY, Span(x + kCornerX, kWidth), kHeight, key);
    }
};
}
