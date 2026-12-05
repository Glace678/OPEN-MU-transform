// 编年史入口的规格来自原 NPC 对话/商店美术。
// ForDialogue、ForMerchant 同时服务鼠标命中和绘制。
// 一像素内描边和悬停配色沿用原图层顺序。
// 结束时恢复白色，后续文字与修理费不继承按钮颜色。
// 只使用栈上的颜色与矩形，不为每帧按钮分配资源。
#include "stdafx.h"
#include "ChronicleLaunchButton.h"
#include "UI/NewUI/SidePanel.h"

namespace UI::Chronicle
{
LaunchButton LaunchButton::ForDialogue(int panelX, int panelY)
{
    return {panelX + 45, panelY + 34, 100, 18};
}

LaunchButton LaunchButton::ForMerchant(int panelX, int panelY, bool repairShop)
{
    constexpr int topOffsetPx = 395;
    if (repairShop)
        return {panelX + 138, panelY + topOffsetPx, 44, 20};
    return {panelX + 45, panelY + topOffsetPx, 100, 20};
}

bool LaunchButton::Hit(const Layout::SidePanel& panel) const
{
    return panel.Hit(leftPx, topPx, widthPx, heightPx);
}

void LaunchButton::DrawFrame(const Layout::SidePanel& panel) const
{
    const bool hovered = Hit(panel);
    if (hovered)
        glColor4ub(214, 180, 117, 255);
    else
        glColor4ub(125, 98, 56, 255);
    panel.Color(float(leftPx), float(topPx), float(widthPx), float(heightPx));

    if (hovered)
        glColor4ub(58, 48, 36, 248);
    else
        glColor4ub(34, 32, 38, 248);
    constexpr int borderPx = 1;
    panel.Color(float(leftPx + borderPx), float(topPx + borderPx), float(widthPx - 2 * borderPx),
                float(heightPx - 2 * borderPx));
    EndRenderColor();
    glColor4f(1.f, 1.f, 1.f, 1.f);
}
}
