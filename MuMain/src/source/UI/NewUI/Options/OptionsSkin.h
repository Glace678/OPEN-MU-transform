#pragma once
#include "UI/NewUI/Options/OptionsLayout.h"
#include "UI/Legacy/UIControls.h"
#include "Render/Textures/ZzzOpenglUtil.h"

namespace UI::Options::Skin
{
using Color                 = unsigned int;
inline constexpr Color Edge = 0x766344, Gold = 0xd6b475, Panel = 0x16181e, Row = 0x23262d, Dark = 0x111318,
                       Hot = 0x3d3931, Pressed = 0x594a35, Ivory = 0xece5d7, Muted = 0xb5babf, Accent = 0x91bdb5;
inline void fill(Rect r, Color rgb)
{
    glColor4ub((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, 255);
    RenderColor(r.x, r.y, r.w, r.h);
    EndRenderColor();
}
inline void box(Rect r, Color edge, Color body)
{
    fill(r, edge);
    fill(r.inset(1), body);
}
inline void text(Rect r, const wchar_t* s, Color rgb = Ivory, bool centered = false, bool bold = false)
{
    g_pRenderText->SetFont(bold ? g_hFontBold : g_hFont);
    g_pRenderText->SetBgColor(0);
    g_pRenderText->SetTextColor((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, 255);
    g_pRenderText->RenderText(r.x, r.y, s, r.w, r.h, centered ? RT3_SORT_CENTER_FIT : RT3_SORT_LEFT_FIT);
}
inline void button(Rect r, const wchar_t* s, bool chosen = false)
{
    const bool  over   = r.contains(MouseX, MouseY);
    const bool  active = over || chosen;
    const Color edge   = active ? Gold : Edge;
    Color       body   = Row;
    if (over && SEASON3B::IsRepeat(VK_LBUTTON))
    {
        body = Pressed;
    }
    else if (active)
    {
        body = Hot;
    }
    box(r, edge, body);
    text(r.inset(3), s, chosen ? Gold : Ivory, true);
}
inline void frame(Rect r)
{
    box(r, Gold, Dark);
    box(r.inset(3), Edge, Panel);
    for (int x : {r.x + 2, r.x + r.w - 8})
        for (int y : {r.y + 2, r.y + r.h - 4})
            fill({x, y, 6, 2}, Gold);
}
}
