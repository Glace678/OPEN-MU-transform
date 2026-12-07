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

bool M34CryWolf1st::Render_Mvp_Interface()
{
    if (M34CryWolf1st::IsCyrWolf1st() == false)
        return false;

    EnableAlphaTest();

    wchar_t Text[300];

    float Main[]          = {518.f, 278.f, 122.f, 119.f, 120.f / 128.f, 118.f / 128.f};
    float Number[5][6]    = {{565.f, 280.f, 13.f, 13.f, 12.f / 16.f, 12.f / 16.f},
                             {582.f, 282.f, 13.f, 13.f, 12.f / 16.f, 12.f / 16.f},
                             {598.f, 286.f, 13.f, 13.f, 12.f / 16.f, 12.f / 16.f},
                             {613.f, 294.f, 13.f, 13.f, 12.f / 16.f, 12.f / 16.f},
                             {625.f, 306.f, 13.f, 13.f, 12.f / 16.f, 12.f / 16.f}};
    float bar[]           = {0.f, 98.f, 97.f, 21.f, 97.f / 128.f, 21.f / 32.f};
    float Dark_Elf_Icon[] = {623.f, 358.f, 15.f, 15.f, 14.f / 16.f, 14.f / 16.f};
    float Val_Icon[]      = {4.f, 101.f, 15.f, 15.f, 14.f / 16.f, 14.f / 16.f};

    int TotDelay = 400;

    if (View_End_Result == true)
    {
        g_pCryWolfInterface->Render(200, 110, 252, 240, 0.f, 0.f, 252.f / 256.f, 323.f / 512.f, 44);
        g_pRenderText->SetFont(g_hFont);
        g_pRenderText->SetTextColor(255, 148, 21, 255);
        g_pRenderText->SetBgColor(0x00000000);

        mu_swprintf(Text, L"%ls", I18N::Game::Rank);
        g_pRenderText->RenderText(240, 160, Text, 0, 0, RT3_WRITE_CENTER);
        mu_swprintf(Text, L"%ls", I18N::Game::Character);
        g_pRenderText->RenderText(285, 160, Text, 0, 0, RT3_WRITE_CENTER);
        mu_swprintf(Text, L"%ls", I18N::Game::Class);
        g_pRenderText->RenderText(333, 160, Text, 0, 0, RT3_WRITE_CENTER);
        mu_swprintf(Text, L"%ls", I18N::Game::Score);
        g_pRenderText->RenderText(387, 160, Text, 0, 0, RT3_WRITE_CENTER);
        g_pRenderText->SetTextColor(255, 255, 255, 255);
        g_pRenderText->SetBgColor(0x00000000);

        int icntIndex = 0;
        for (int i = 0; i < 5; i++)
        {
            icntIndex = i;
            if (HeroScore[i] == -1)
                continue;

            mu_swprintf(Text, L"%d", i + 1);
            g_pRenderText->RenderText(240, 175 + i * 15, Text, 0, 0, RT3_WRITE_CENTER);
            mu_swprintf(Text, L"%ls", HeroName[i]);
            g_pRenderText->RenderText(285, 175 + i * 15, Text, 0, 0, RT3_WRITE_CENTER);

            mu_swprintf(Text, L"%ls", gCharacterManager.GetCharacterClassText(HeroClass[i]));

            g_pRenderText->RenderText(335, 175 + i * 15, Text, 0, 0, RT3_WRITE_CENTER);
            mu_swprintf(Text, L"%d", HeroScore[i]);
            g_pRenderText->RenderText(385, 175 + i * 15, Text, 0, 0, RT3_WRITE_CENTER);
        }

        g_pRenderText->SetTextColor(255, 0, 255, 255);
        g_pRenderText->SetBgColor(0);

        if (View_Suc_Or_Fail == 1)
        {
            g_pRenderText->RenderText(330, 175 + icntIndex * 17, I18N::Game::MonsterStrengthDecreased10, 0, 0,
                                      RT3_WRITE_CENTER);
            icntIndex++;
            g_pRenderText->RenderText(328, 175 + icntIndex * 17,
                                      I18N::Game::_5IncreaseInCastleAndArenaInvitationCombineRate, 0, 0,
                                      RT3_WRITE_CENTER);
        }
        else
        {
            g_pRenderText->RenderText(330, 175 + icntIndex * 17, I18N::Game::AllNPCsInCrywolfHaveBeenDeleted, 0, 0,
                                      RT3_WRITE_CENTER);
        }

        if (MouseX > 300 && MouseX < 300 + 54 && MouseY > 300 && MouseY < 300 + 30)
        {
            if (Button_Down == 5)
            {
                g_pCryWolfInterface->Render(300, 300, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 21);
                Message_Box     = 0;
                Button_Down     = 0;
                View_End_Result = false;
            }
            else
            {
                g_pCryWolfInterface->Render(300, 300, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 20);
            }
        }
        else
        {
            g_pCryWolfInterface->Render(300, 300, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 19);
        }
    }

    if (Suc_Or_Fail == 1)
    {
        Delay++;
        if (Delay >= TotDelay)
        {
            Delay       = 0;
            Suc_Or_Fail = 0;
        }
    }

    if (Suc_Or_Fail >= 0)
    {
        float A_Value = 0.f;
        int   aa      = (Delay * 2) % 140;

        if (aa > 70)
            A_Value = 1.f - ((aa - 70) * 0.01f);
        else
            A_Value = 0.3f + (aa * 0.01f);

        if (Delay_Add_inter <= 0)
            Delay_Add_inter = 0;
        else
            Delay_Add_inter -= 15;

        if ((Delay * 15) > 479)
        {
            g_pCryWolfInterface->Render(150, 50, 329, 94, 0.f, 0.f, 328.f / 512.f, 93.f / 128.f, Add_Num, false, false,
                                        A_Value);
        }
        else if (Suc_Or_Fail == 0)
        {
            g_pCryWolfInterface->Render(150 + (Delay * 15), 50, 329, 94, 0.f, 0.f, 329.f / 512.f, 94.f / 128.f, Add_Num,
                                        false, false, A_Value);

            Delay++;
            if ((Delay * 15) > 479)
            {
                Delay       = 0;
                Suc_Or_Fail = -1;

                Delay_Add_inter = 390;
                View_End_Result = true;
            }
        }
        else
        {
            g_pCryWolfInterface->Render(-329 + (Delay * 15), 50, 329, 94, 0.f, 0.f, 329.f / 512.f, 94.f / 128.f,
                                        Add_Num, false, false, A_Value);
        }

        g_pCryWolfInterface->Render(230, 150, 196, 141, 0.f, 0.f, 195.f / 256.f, 140.f / 256.f, 26);
        g_pCryWolfInterface->Render(250 + Delay_Add_inter, 188, 110, 28, 0.f, 0.f, 110.f / 128.f, 27.f / 32.f, 27);

        if (Delay_Add_inter == 0)
        {
            int Exp_val[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0}, Exp_Dummy = 0, Val = 0;

            g_pCryWolfInterface->Render(250 + 120, 188, 29, 28, 0.f, 0.f, 29.f / 32.f, 27.f / 32.f, 28 + Rank);

            for (int i = 0; i < 9; i++)
            {
                if (Exp >= Val)
                {
                    if (Val > 0)
                    {
                        Exp_Dummy      = Exp / Val;
                        Exp_val[8 - i] = Exp_Dummy % 10;
                    }
                    else
                    {
                        Exp_val[8 - i] = Exp % 10;
                        Val            = 1;
                    }
                }
                else
                    break;

                Val *= 10;
            }
            int Move_X = 29;
            g_pCryWolfInterface->Render(200 + Move_X, 235, 60, 19, 0.f, 0.f, 60.f / 64.f, 19.f / 32.f, 43);
            g_pCryWolfInterface->Render(250 + 130 + Move_X, 235, 15, 19, 0.f, 0.f, 15.f / 16.f, 19.f / 32.f,
                                        33 + Exp_val[8]);
            g_pCryWolfInterface->Render(250 + 115 + Move_X, 235, 15, 19, 0.f, 0.f, 15.f / 16.f, 19.f / 32.f,
                                        33 + Exp_val[7]);
            g_pCryWolfInterface->Render(250 + 100 + Move_X, 235, 15, 19, 0.f, 0.f, 15.f / 16.f, 19.f / 32.f,
                                        33 + Exp_val[6]);
            g_pCryWolfInterface->Render(250 + 85 + Move_X, 235, 15, 19, 0.f, 0.f, 15.f / 16.f, 19.f / 32.f,
                                        33 + Exp_val[5]);
            g_pCryWolfInterface->Render(250 + 70 + Move_X, 235, 15, 19, 0.f, 0.f, 15.f / 16.f, 19.f / 32.f,
                                        33 + Exp_val[4]);
            g_pCryWolfInterface->Render(250 + 55 + Move_X, 235, 15, 19, 0.f, 0.f, 15.f / 16.f, 19.f / 32.f,
                                        33 + Exp_val[3]);
            g_pCryWolfInterface->Render(250 + 40 + Move_X, 235, 15, 19, 0.f, 0.f, 15.f / 16.f, 19.f / 32.f,
                                        33 + Exp_val[2]);
            g_pCryWolfInterface->Render(250 + 25 + Move_X, 235, 15, 19, 0.f, 0.f, 15.f / 16.f, 19.f / 32.f,
                                        33 + Exp_val[1]);
            g_pCryWolfInterface->Render(250 + 10 + Move_X, 235, 15, 19, 0.f, 0.f, 15.f / 16.f, 19.f / 32.f,
                                        33 + Exp_val[0]);
        }
    }

    if (M34CryWolf1st::Get_State_Only_Elf() == false || M34CryWolf1st::IsCyrWolf1st() == false)
        return false;

    g_pCryWolfInterface->Render(Main[0], Main[1], Main[2], Main[3], 0.f, 0.f, Main[4], Main[5], 3);

    for (int ia = 0; ia < 5; ia++)
    {
        BYTE Use   = (m_AltarState[ia] & 0xf0) >> 4;
        BYTE State = (m_AltarState[ia] & 0x0f);
        if (Use == CRYWOLF_ALTAR_STATE_CONTRACTED)
        {
            if (State == 1)
            {
                g_pCryWolfInterface->Render(Number[ia][0], Number[ia][1], Number[ia][2], Number[ia][3], 0.f, 0.f,
                                            Number[ia][4], Number[ia][5], 23);
            }
            else if (State == 2)
            {
                g_pCryWolfInterface->Render(Number[ia][0], Number[ia][1], Number[ia][2], Number[ia][3], 0.f, 0.f,
                                            Number[ia][4], Number[ia][5], 24);
            }
            else
            {
                g_pCryWolfInterface->Render(Number[ia][0], Number[ia][1], Number[ia][2], Number[ia][3], 0.f, 0.f,
                                            Number[ia][4], Number[ia][5], 25);
            }
        }
        else
        {
            if (State == 1)
            {
                g_pCryWolfInterface->Render(Number[ia][0], Number[ia][1], Number[ia][2], Number[ia][3], 0.f, 0.f,
                                            Number[ia][4], Number[ia][5], 7);
            }
            else if (State == 2)
            {
                g_pCryWolfInterface->Render(Number[ia][0], Number[ia][1], Number[ia][2], Number[ia][3], 0.f, 0.f,
                                            Number[ia][4], Number[ia][5], 8);
            }
        }
    }

    if (Dark_elf_Num == 0)
    {
        g_pCryWolfInterface->Render(Dark_Elf_Icon[0], Dark_Elf_Icon[1], Dark_Elf_Icon[2], Dark_Elf_Icon[3], 0.f, 0.f,
                                    Dark_Elf_Icon[4], Dark_Elf_Icon[5], 6);
    }
    else
    {
        g_pCryWolfInterface->Render(Dark_Elf_Icon[0], Dark_Elf_Icon[1], Dark_Elf_Icon[2], Dark_Elf_Icon[3], 0.f, 0.f,
                                    Dark_Elf_Icon[4], Dark_Elf_Icon[5], 5);
    }

    g_pCryWolfInterface->Render(538, 392, 104, 37, 0.f, 0.f, 104.f / 128.f, 36.f / 64.f, 12);
    glColor3f(1.f, 0.6f, 0.3f);
    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetTextColor(255, 148, 21, 255);
    g_pRenderText->SetBgColor(0);
    mu_swprintf(Text, I18N::Game::DarkElfD12, Dark_elf_Num);
    g_pRenderText->RenderText(582, 359, Text, 0, 0, RT3_WRITE_CENTER);

    if (View_Bal == true)
    {
        if (Deco_Insert < 21.f)
            Deco_Insert += 1.f;
        else
        {
            g_pCryWolfInterface->Render(bar[0], bar[1], bar[2], bar[3], 0.f, 0.f, bar[4], bar[5], 0);
            g_pCryWolfInterface->Render(Val_Icon[0], Val_Icon[1], Val_Icon[2], Val_Icon[3], 0.f, 0.f, Val_Icon[4],
                                        Val_Icon[5], 4);
            mu_swprintf(Text, I18N::Game::Balgass);
            g_pRenderText->RenderText(38, 101, Text, 0, 0, RT3_WRITE_CENTER);

            float Hp = ((67.f / 100.f) * (float)Val_Hp);
            float nx = ((68.f / 100.f) * (float)Val_Hp);
            g_pCryWolfInterface->Render(25, 109, nx, 8, 0.f, 0.f, Hp / 128.f, 8.f / 8.f, 1);
        }
    }
    if (View_Bal == false)
    {
        if (Deco_Insert > 0.f)
            Deco_Insert -= 1.f;
    }

    if (TimeStart == true)
    {
        int nPastHour = m_iHour;
        int nPastMinute;

        if (m_iMinute > 0)
        {
            int   Time_Add = 0;
            float Tim      = GetTickCount() - m_dwSyncTime;
            nPastMinute    = m_iMinute - (GetTickCount() - m_dwSyncTime) / 60000;

            Time_Add = (Tim / 60000) * 60;

            if (BackUpTick != Time_Add)
            {
                BackUpTick = Time_Add;
                nPastTick++;
                if (nPastTick >= 60)
                    nPastTick = 0;
            }
        }
        else
            nPastMinute = 0;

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
            glColor3f(1.f, 1.0f, 1.0f);
        else
            glColor3f(1.f, 0.3f, 0.3f);
        RenderNumber2D(510 + 60, 384 + 18, nPastMinute, 14, 14);
        if (nPastTick == 0)
            RenderNumber2D(520 + 87, 384 + 18, nPastTick, 14, 14);
        else
            RenderNumber2D(520 + 87, 384 + 18, 60 - nPastTick, 14, 14);
    }

    float Hp = ((88.f / 100.f) * (float)m_StatueHP);
    float nx = ((89.f / 100.f) * (float)m_StatueHP);

    g_pCryWolfInterface->Render(548 + (89.f - nx), 323, nx, 30, (Hp / 128.f), 0.f, Hp / 128.f, 29.f / 32.f, 9);

    RenderNoticesCryWolf();
    DisableAlphaBlend();
    return true;
}
