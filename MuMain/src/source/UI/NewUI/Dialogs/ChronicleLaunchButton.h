// NPC 对话、商店都通过同一块按钮进入编年史。
// 坐标采用 SidePanel 的美术参考像素，不是物理设备像素。
// 命中和绘制读取同一份矩形，防止宽屏下点击位置漂移。
// 对话/修理店保留各自的留白和标题排版。
// 这里只画底框，不发命令、不打开窗口，也不持有任何 UI 实例。
#pragma once

namespace UI::Layout
{
class SidePanel;
}

namespace UI::Chronicle
{
struct LaunchButton
{
    int leftPx, topPx, widthPx, heightPx;

    static LaunchButton ForDialogue(int panelX, int panelY);
    static LaunchButton ForMerchant(int panelX, int panelY, bool repairShop);
    bool Hit(const Layout::SidePanel& panel) const;
    void DrawFrame(const Layout::SidePanel& panel) const;
};
}
