// Purpose: Crywolf encounter overlay and ranking draw pass.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Crywolf encounter state, visuals and legacy client entry points.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "UI/Legacy/UIWindows.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Engine/Object/ZzzInterface.h"
#include "Audio/DSPlaySound.h"
#include "Render/Models/BoneManager.h"
#include "GameLogic/Events/Cinematic/CMVP1stDirection.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "GameLogic/Skills/SkillManager.h"
#include "I18N/All.h"

extern void MonsterMoveSandSmoke(OBJECT* o);
extern void MonsterDieSandSmoke(OBJECT* o);
#include "UI/Legacy/UIControls.h"
#include "World/GameMaps/CrywolfState.h"

namespace
{
constexpr float kAltarHudPanel[6]      = {518.f, 278.f, 122.f, 119.f, 120.f / 128.f, 118.f / 128.f};
constexpr float kAltarBadgeSlots[5][6] = {
    {565.f, 280.f, 13.f, 13.f, 12.f / 16.f, 12.f / 16.f},
    {582.f, 282.f, 13.f, 13.f, 12.f / 16.f, 12.f / 16.f},
    {598.f, 286.f, 13.f, 13.f, 12.f / 16.f, 12.f / 16.f},
    {613.f, 294.f, 13.f, 13.f, 12.f / 16.f, 12.f / 16.f},
    {625.f, 306.f, 13.f, 13.f, 12.f / 16.f, 12.f / 16.f},
};
constexpr float kBalgassHpBar[6] = {0.f, 98.f, 97.f, 21.f, 97.f / 128.f, 21.f / 32.f};
constexpr float kDarkElfIcon[6]  = {623.f, 358.f, 15.f, 15.f, 14.f / 16.f, 14.f / 16.f};
constexpr float kBalgassIcon[6]  = {4.f, 101.f, 15.f, 15.f, 14.f / 16.f, 14.f / 16.f};

void RenderEndResultRankingTable()
{
    wchar_t text[300];
    g_pCryWolfInterface->Render(200, 110, 252, 240, 0.f, 0.f, 252.f / 256.f, 323.f / 512.f, 44);
    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetTextColor(255, 148, 21, 255);
    g_pRenderText->SetBgColor(0x00000000);

    mu_swprintf(text, L"%ls", I18N::Game::Rank);
    g_pRenderText->RenderText(240, 160, text, 0, 0, RT3_WRITE_CENTER);
    mu_swprintf(text, L"%ls", I18N::Game::Character);
    g_pRenderText->RenderText(285, 160, text, 0, 0, RT3_WRITE_CENTER);
    mu_swprintf(text, L"%ls", I18N::Game::Class);
    g_pRenderText->RenderText(333, 160, text, 0, 0, RT3_WRITE_CENTER);
    mu_swprintf(text, L"%ls", I18N::Game::Score);
    g_pRenderText->RenderText(387, 160, text, 0, 0, RT3_WRITE_CENTER);
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetBgColor(0x00000000);

    int lastRowIndex = 0;
    for (int i = 0; i < 5; i++)
    {
        lastRowIndex = i;
        if (HeroScore[i] == -1)
        {
            continue;
        }

        const int rowY = 175 + i * 15;
        mu_swprintf(text, L"%d", i + 1);
        g_pRenderText->RenderText(240, rowY, text, 0, 0, RT3_WRITE_CENTER);
        mu_swprintf(text, L"%ls", HeroName[i]);
        g_pRenderText->RenderText(285, rowY, text, 0, 0, RT3_WRITE_CENTER);
        mu_swprintf(text, L"%ls", gCharacterManager.GetCharacterClassText(HeroClass[i]));
        g_pRenderText->RenderText(335, rowY, text, 0, 0, RT3_WRITE_CENTER);
        mu_swprintf(text, L"%d", HeroScore[i]);
        g_pRenderText->RenderText(385, rowY, text, 0, 0, RT3_WRITE_CENTER);
    }

    g_pRenderText->SetTextColor(255, 0, 255, 255);
    g_pRenderText->SetBgColor(0);

    if (View_Suc_Or_Fail == 1)
    {
        g_pRenderText->RenderText(
            330, 175 + lastRowIndex * 17, I18N::Game::MonsterStrengthDecreased10, 0, 0, RT3_WRITE_CENTER);
        lastRowIndex++;
        g_pRenderText->RenderText(
            328, 175 + lastRowIndex * 17,
            I18N::Game::_5IncreaseInCastleAndArenaInvitationCombineRate, 0, 0, RT3_WRITE_CENTER);
    }
    else
    {
        g_pRenderText->RenderText(
            330, 175 + lastRowIndex * 17, I18N::Game::AllNPCsInCrywolfHaveBeenDeleted, 0, 0, RT3_WRITE_CENTER);
    }
}

void RenderEndResultConfirmButton()
{
    if (MouseX > 300 && MouseX < 300 + 54 && MouseY > 300 && MouseY < 300 + 30)
    {
        if (Button_Down == 5)
        {
            g_pCryWolfInterface->Render(300, 300, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 21);
            Message_Box     = 0;
            Button_Down     = 0;
            View_End_Result = false;
            return;
        }
        g_pCryWolfInterface->Render(300, 300, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 20);
        return;
    }
    g_pCryWolfInterface->Render(300, 300, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 19);
}

void RenderPersonalRankAndExpDigits()
{
    int expDigits[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    int divisor      = 0;

    g_pCryWolfInterface->Render(250 + 120, 188, 29, 28, 0.f, 0.f, 29.f / 32.f, 27.f / 32.f, 28 + Rank);

    for (int i = 0; i < 9; i++)
    {
        if (Exp < divisor)
        {
            break;
        }
        if (divisor > 0)
        {
            expDigits[8 - i] = (Exp / divisor) % 10;
        }
        else
        {
            expDigits[8 - i] = Exp % 10;
            divisor          = 1;
        }
        divisor *= 10;
    }

    constexpr int offsetX = 29;
    g_pCryWolfInterface->Render(200 + offsetX, 235, 60, 19, 0.f, 0.f, 60.f / 64.f, 19.f / 32.f, 43);
    for (int digitIndex = 8; digitIndex >= 0; --digitIndex)
    {
        g_pCryWolfInterface->Render(
            250 + 10 + digitIndex * 15 + offsetX, 235, 15, 19,
            0.f, 0.f, 15.f / 16.f, 19.f / 32.f, 33 + expDigits[digitIndex]);
    }
}

void RenderCrywolfResultBanner()
{
    const int pulseStep = (Delay * 2) % 140;
    float     alpha     = 0.3f + (pulseStep * 0.01f);
    if (pulseStep > 70)
    {
        alpha = 1.f - ((pulseStep - 70) * 0.01f);
    }

    if (Delay_Add_inter <= 0)
    {
        Delay_Add_inter = 0;
    }
    else
    {
        Delay_Add_inter -= 15;
    }

    if ((Delay * 15) > 479)
    {
        g_pCryWolfInterface->Render(
            150, 50, 329, 94, 0.f, 0.f, 328.f / 512.f, 93.f / 128.f, Add_Num, false, false, alpha);
    }
    else if (Suc_Or_Fail == 0)
    {
        g_pCryWolfInterface->Render(
            150 + (Delay * 15), 50, 329, 94, 0.f, 0.f, 329.f / 512.f, 94.f / 128.f, Add_Num, false, false, alpha);

        Delay++;
        if ((Delay * 15) > 479)
        {
            Delay           = 0;
            Suc_Or_Fail     = -1;
            Delay_Add_inter = 390;
            View_End_Result = true;
        }
    }
    else
    {
        g_pCryWolfInterface->Render(
            -329 + (Delay * 15), 50, 329, 94, 0.f, 0.f, 329.f / 512.f, 94.f / 128.f, Add_Num, false, false, alpha);
    }

    g_pCryWolfInterface->Render(230, 150, 196, 141, 0.f, 0.f, 195.f / 256.f, 140.f / 256.f, 26);
    g_pCryWolfInterface->Render(250 + Delay_Add_inter, 188, 110, 28, 0.f, 0.f, 110.f / 128.f, 27.f / 32.f, 27);

    if (Delay_Add_inter == 0)
    {
        RenderPersonalRankAndExpDigits();
    }
}

void RenderAltarSlotBadge(int altarIndex)
{
    const BYTE   useState    = (m_AltarState[altarIndex] & 0xf0) >> 4;
    const BYTE   remainCount = (m_AltarState[altarIndex] & 0x0f);
    const float* slot        = kAltarBadgeSlots[altarIndex];

    if (useState == CRYWOLF_ALTAR_STATE_CONTRACTED)
    {
        int badgeSprite = 25;
        if (remainCount == 1)
        {
            badgeSprite = 23;
        }
        else if (remainCount == 2)
        {
            badgeSprite = 24;
        }
        g_pCryWolfInterface->Render(slot[0], slot[1], slot[2], slot[3], 0.f, 0.f, slot[4], slot[5], badgeSprite);
        return;
    }

    if (remainCount == 1)
    {
        g_pCryWolfInterface->Render(slot[0], slot[1], slot[2], slot[3], 0.f, 0.f, slot[4], slot[5], 7);
    }
    else if (remainCount == 2)
    {
        g_pCryWolfInterface->Render(slot[0], slot[1], slot[2], slot[3], 0.f, 0.f, slot[4], slot[5], 8);
    }
}

void RenderCrywolfAltarHud()
{
    g_pCryWolfInterface->Render(
        kAltarHudPanel[0], kAltarHudPanel[1], kAltarHudPanel[2],
        kAltarHudPanel[3], 0.f, 0.f, kAltarHudPanel[4], kAltarHudPanel[5], 3);

    for (int altarIndex = 0; altarIndex < 5; altarIndex++)
    {
        RenderAltarSlotBadge(altarIndex);
    }

    int darkElfSprite = 5;
    if (Dark_elf_Num == 0)
    {
        darkElfSprite = 6;
    }
    g_pCryWolfInterface->Render(
        kDarkElfIcon[0], kDarkElfIcon[1], kDarkElfIcon[2],
        kDarkElfIcon[3], 0.f, 0.f, kDarkElfIcon[4], kDarkElfIcon[5], darkElfSprite);

    g_pCryWolfInterface->Render(538, 392, 104, 37, 0.f, 0.f, 104.f / 128.f, 36.f / 64.f, 12);
    glColor3f(1.f, 0.6f, 0.3f);
    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetTextColor(255, 148, 21, 255);
    g_pRenderText->SetBgColor(0);

    wchar_t text[300];
    mu_swprintf(text, I18N::Game::DarkElfD12, Dark_elf_Num);
    g_pRenderText->RenderText(582, 359, text, 0, 0, RT3_WRITE_CENTER);
}

void RenderBalgassHealthBar()
{
    if (View_Bal == true)
    {
        if (Deco_Insert < 21.f)
        {
            Deco_Insert += 1.f;
            return;
        }

        g_pCryWolfInterface->Render(
            kBalgassHpBar[0], kBalgassHpBar[1], kBalgassHpBar[2],
            kBalgassHpBar[3], 0.f, 0.f, kBalgassHpBar[4], kBalgassHpBar[5], 0);
        g_pCryWolfInterface->Render(
            kBalgassIcon[0], kBalgassIcon[1], kBalgassIcon[2],
            kBalgassIcon[3], 0.f, 0.f, kBalgassIcon[4], kBalgassIcon[5], 4);

        wchar_t text[300];
        mu_swprintf(text, I18N::Game::Balgass);
        g_pRenderText->RenderText(38, 101, text, 0, 0, RT3_WRITE_CENTER);

        const float hpTexWidth = ((67.f / 100.f) * (float)Val_Hp);
        const float hpBarWidth = ((68.f / 100.f) * (float)Val_Hp);
        g_pCryWolfInterface->Render(25, 109, hpBarWidth, 8, 0.f, 0.f, hpTexWidth / 128.f, 8.f / 8.f, 1);
        return;
    }

    if (Deco_Insert > 0.f)
    {
        Deco_Insert -= 1.f;
    }
}

void RenderCrywolfCountdownTimer()
{
    if (TimeStart == false)
    {
        return;
    }

    int nPastHour   = m_iHour;
    int nPastMinute = 0;

    if (m_iMinute > 0)
    {
        const float elapsedMs = GetTickCount() - m_dwSyncTime;
        nPastMinute           = m_iMinute - (GetTickCount() - m_dwSyncTime) / 60000;
        const int timeAdd     = (elapsedMs / 60000) * 60;

        if (BackUpTick != timeAdd)
        {
            BackUpTick = timeAdd;
            nPastTick++;
            if (nPastTick >= 60)
            {
                nPastTick = 0;
            }
        }
    }

    if (nPastMinute < 0)
    {
        nPastMinute = nPastMinute + 60;
        --nPastHour;
    }

    if (BackUpMin != nPastMinute)
    {
        BackUpMin = nPastMinute;
        nPastTick = 0;
    }

    if (View_Bal == false)
    {
        glColor3f(1.f, 1.0f, 1.0f);
    }
    else
    {
        glColor3f(1.f, 0.3f, 0.3f);
    }

    RenderNumber2D(510 + 60, 384 + 18, nPastMinute, 14, 14);
    if (nPastTick == 0)
    {
        RenderNumber2D(520 + 87, 384 + 18, nPastTick, 14, 14);
    }
    else
    {
        RenderNumber2D(520 + 87, 384 + 18, 60 - nPastTick, 14, 14);
    }
}
}

bool M34CryWolf1st::Render_Mvp_Interface()
{
    if (M34CryWolf1st::IsCyrWolf1st() == false)
        return false;

    EnableAlphaTest();

    if (View_End_Result == true)
    {
        RenderEndResultRankingTable();
        RenderEndResultConfirmButton();
    }

    if (Suc_Or_Fail == 1)
    {
        Delay++;
        if (Delay >= 400)
        {
            Delay       = 0;
            Suc_Or_Fail = 0;
        }
    }

    if (Suc_Or_Fail >= 0)
    {
        RenderCrywolfResultBanner();
    }

    if (M34CryWolf1st::Get_State_Only_Elf() == false || M34CryWolf1st::IsCyrWolf1st() == false)
        return false;

    RenderCrywolfAltarHud();
    RenderBalgassHealthBar();
    RenderCrywolfCountdownTimer();

    const float statueTexWidth = ((88.f / 100.f) * (float)m_StatueHP);
    const float statueBarWidth = ((89.f / 100.f) * (float)m_StatueHP);
    g_pCryWolfInterface->Render(
        548 + (89.f - statueBarWidth), 323, statueBarWidth, 30,
        (statueTexWidth / 128.f), 0.f, statueTexWidth / 128.f, 29.f / 32.f, 9);

    RenderNoticesCryWolf();
    DisableAlphaBlend();
    return true;
}
