// Purpose: Bridge the HUD layout to runtime rendering and pointer checks.
// Entry points: HudLayout, CheckHudMouseIn, and shared image and number drawing.
// Collaborators: The HUD, action icon atlas, reference canvas, and UI drawing functions.
// Invariant: Draw and pointer queries use the same snapped rectangle.
#pragma once

#include "UI/NewUI/HUD/HudBarLayoutSpec.h"
#include "UI/NewUI/NewUICommon.h"
#include "UI/NewUI/Widgets/NewUIRenderNumber.h"

namespace UI::HUD::Presentation
{
inline UI::HUD::HudBarLayoutSpec HudLayout()
{
    return UI::HUD::HudBarLayoutSpec::ForDisplay(WindowHeight, g_fScreenRate_x, g_fScreenRate_y);
}

inline float HudX(float x) { return HudLayout().X(x); }
inline float HudY(float y) { return HudLayout().Y(y); }
inline float HudW(float w) { return HudLayout().Width(w); }
inline float HudH(float h) { return HudLayout().Height(h); }

inline bool CheckHudMouseIn(float x, float y, float w, float h)
{
    return HudLayout().Rect(x, y, w, h).Contains(MouseX, MouseY);
}

inline void RenderHudImage(GLuint uiImageType, float x, float y, float width, float height)
{
    const auto r = HudLayout().Rect(x, y, width, height);
    SEASON3B::RenderImageStretch(uiImageType, r.left, r.top, r.Width(), r.Height(), 0.0f, 0.0f, width, height);
}

inline void RenderHudImageSub(GLuint uiImageType, float x, float y, float width, float height,
                              float su, float sv)
{
    const auto r = HudLayout().Rect(x, y, width, height);
    SEASON3B::RenderImageStretch(uiImageType, r.left, r.top, r.Width(), r.Height(), su, sv, width, height);
}

inline void RenderHudNumber(float baseX, float baseY, int iNum)
{
    (void)SEASON3B::CNewUIRenderNumber::GetInstance();
    EnableAlphaTest();

    const float width  = HudW(8.4f);
    const float height = HudH(11.2f);
    const float y      = HudY(baseY);

    wchar_t strText[32]{};
    _itow(iNum, strText, 10);
    const int iLength = static_cast<int>(wcslen(strText));

    float x = HudX(baseX) - width * static_cast<float>(iLength) * 0.5f;
    for (int i = 0; i < iLength; ++i)
    {
        const float fU = static_cast<float>(strText[i] - L'0') * 12.0f / 128.0f;
        RenderBitmap(SEASON3B::CNewUIRenderNumber::IMAGE_NUMBER1, x, y, width, height, fU, 0.0f, 12.0f / 128.0f,
                     14.0f / 16.0f);
        x += width * 0.8f;
    }
}
}
