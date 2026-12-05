#include "stdafx.h"
#include <Guild/NewUIGuildInfoWindow.h>
#include "Guild/UIGuildInfo.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/RHI/RHI.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Scenes/WebzenScene.h"
#include "Scenes/SceneCore.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/Widgets/PanelCanvas.h"
#include <fstream>

extern MARK_t GuildMark[MAX_MARKS];

namespace SEASON3B
{
struct GuildFramebufferAccess
{
    static void Tab(CNewUIGuildInfoWindow& guild, int tab) { guild.m_nCurrentTab = tab; }
    static bool PressScrollbar(CNewUIGuildInfoWindow& guild, int x, int y) { return !guild.Check_Mouse(x, y); }
    static int ScrollbarOffset(const CNewUIGuildInfoWindow& guild) { return guild.m_Loc; }
    static int MemberSelection(CNewUIGuildInfoWindow& guild) { return guild.m_GuildMember.SLGetSelectLineNum(); }
    static int MemberCount(CNewUIGuildInfoWindow& guild) { return guild.m_GuildMember.GetLineNum(); }
};
}

int RunGuildFramebufferProof()
{
    using namespace SEASON3B;
    g_bWndActive = true;
    WebzenScene(g_hDC);
    if (SceneFlag != LOG_IN_SCENE || !Hero)
        return 80;
    SceneFlag = MAIN_SCENE;
    Hero->GuildStatus = G_PERSON;
    Hero->GuildMarkIndex = 1;
    std::wcsncpy(GuildMark[1].GuildName, L"Castellan", std::size(GuildMark[1].GuildName) - 1);
    std::wcsncpy(GuildMark[1].UnionName, L"Union", std::size(GuildMark[1].UnionName) - 1);
    CNewUIManager ui;
    constexpr int PanelWidth = 190;
    const int right = GetScreenWidth(), x = right - PanelWidth;
    CNewUIGuildInfoWindow guild;
    if (!guild.Create(&ui, x, 0))
        return 81;
    BYTE mark[64]{};
    std::fill_n(mark, 64, 1);
    wchar_t alliance[] = L"联盟长名称", notice[] = L"欢迎来到瓦尔哈拉战盟。我们有长期活动。";
    guild.AddGuildNotice(notice);
    for (int i = 0; i < 25; ++i)
    {
        GUILD_LIST_t member{};
        std::swprintf(member.Name, std::size(member.Name), L"成员%02d", i);
        member.Server = i % 10;
        member.GuildStatus = i > 0 ? 32 : 128;
        guild.AddGuildMember(&member);
    }
    g_nGuildMemberCount = 25;
    guild.AddUnionList(mark, alliance, 25);
    if (GuildFramebufferAccess::MemberCount(guild) != 25 || guild.GetUnionCount() != 1)
        return 82;
    const auto panel = UI::Layout::PanelCanvas::ForRates(g_fScreenRate_x, g_fScreenRate_y).AtRightEdge(right);
    std::vector<unsigned char> frame(static_cast<std::size_t>(WindowWidth) * WindowHeight * 3);
    for (int tab = 0; tab < 3; ++tab)
    {
        GuildFramebufferAccess::Tab(guild, tab);
        if (tab == 1)
        {
            MouseY = 127;
            MouseX = panel.TextX(x + 166) - 1;
            if (GuildFramebufferAccess::PressScrollbar(guild, MouseX, MouseY))
                return 90;
            MouseX = panel.TextX(x + 166) + 1;
            if (!GuildFramebufferAccess::PressScrollbar(guild, MouseX, MouseY))
                return 88;
            MouseY += 100;
        }
        RHI::BeginFrame();
        BeginOpengl();
        SetClearColor(.12f, .17f, .21f, 1.f);
        ClearColorAndDepthBuffers();
        BeginBitmap();
        guild.Render();
        EndBitmap();
        EndOpengl();
        IR::Flush();
        if (!RHI::ReadWindowBackbuffer(WindowWidth, WindowHeight, frame.data()))
            return 83;
        const unsigned py = 240 * g_fScreenRate_y;
        auto pixel = [&](unsigned px) { return &frame[3 * (static_cast<std::size_t>(py) * WindowWidth + px)]; };
        const int expected = std::lround(panel.X(x) * g_fScreenRate_x);
        auto* background = pixel(expected - 5);
        int boundary = expected - 8;
        for (; boundary < expected + 5; ++boundary)
            if (!std::equal(background, background + 3, pixel(boundary)))
                break;
        if (std::abs(boundary - expected) > 3)
            return 84;
        // Interior content and decorations must not paint beyond the frame.
        for (unsigned row = 0; row < 428 * g_fScreenRate_y; ++row)
        {
            const auto offset = 3 * static_cast<std::size_t>(row) * WindowWidth;
            if (!std::equal(frame.begin() + offset, frame.begin() + offset + 3,
                            frame.begin() + offset + 3 * (expected - 5)))
                return 91;
        }
        std::ofstream out("guild-" + std::to_string(tab) + ".ppm", std::ios::binary);
        out << "P6\n" << WindowWidth << " " << WindowHeight << "\n255\n";
        out.write(reinterpret_cast<const char*>(frame.data()), frame.size());
        if (!out.good())
            return 85;
        std::fprintf(stderr, "guild tab=%d viewport=%ux%u left=%d expected=%d\n", tab, WindowWidth, WindowHeight, boundary, expected);
        if (tab == 1)
        {
            if (GuildFramebufferAccess::ScrollbarOffset(guild) != 100)
                return 89;
            const int previous = GuildFramebufferAccess::MemberSelection(guild);
            MouseX = panel.TextX(x + 30);
            MouseY = 140;
            MouseLButtonPush = true;
            guild.UpdateMouseEvent();
            if (GuildFramebufferAccess::MemberSelection(guild) == previous)
                return 86;
            MouseWheel = 1;
            guild.UpdateMouseEvent();
            if (MouseWheel != 0)
                return 87;
            MouseX = MouseY = 0;
        }
    }
    return 0;
}
