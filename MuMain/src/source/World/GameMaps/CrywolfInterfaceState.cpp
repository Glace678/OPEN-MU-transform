// Purpose: Crywolf countdown, announcements, and ranking data.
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

bool M34CryWolf1st::Get_State()
{
    if (m_CrywolfState == CRYWOLF_STATE_START)
        return true;
    return false;
}

bool M34CryWolf1st::Get_State_Only_Elf()
{
    if (m_CrywolfState == CRYWOLF_STATE_START || m_CrywolfState == CRYWOLF_STATE_READY)
        return true;
    return false;
}

void M34CryWolf1st::SetTime(BYTE byHour, BYTE byMinute)
{
    if (M34CryWolf1st::Get_State() == false || M34CryWolf1st::IsCyrWolf1st() == false)
        return;
    m_iHour      = byHour;
    m_iMinute    = byMinute;
    m_dwSyncTime = GetTickCount();

    if (TimeStart == false)
        TimeStart = true;
}

void M34CryWolf1st::Set_BossMonster(int Val_Hp, int Dl_Num)
{
    if (M34CryWolf1st::Get_State_Only_Elf() == false || M34CryWolf1st::IsCyrWolf1st() == false)
        return;
    Dark_elf_Num = Dl_Num;

    if (Val_Hp > 0 && View_Bal == false)
        View_Bal = true;
    else if (Val_Hp <= 0 && View_Bal == true)
        View_Bal = false;

    Set_Val_Hp(Val_Hp);
}

void M34CryWolf1st::Check_AltarState(int Num, int State)
{
    if (M34CryWolf1st::Get_State_Only_Elf() == false || M34CryWolf1st::IsCyrWolf1st() == false)
        return;
    if (Num < 1 || Num > 5)
        return;  // #MG-32: m_AltarState[5]
    m_AltarState[Num - 1] = State;
}

void M34CryWolf1st::Set_Message_Box(int Str, int Num, int Key, int ObjNum)
{
    if (M34CryWolf1st::Get_State_Only_Elf() == false || M34CryWolf1st::IsCyrWolf1st() == false || LogOut)
        return;
    if (Num < 0 || Num >= 2)
        return;  // #MG-32: Box_String[2][200]
    if (Str < 0 || Str > 100)
        return;

    if (Str == 56)
    {
        if (ObjNum < 0 || ObjNum >= 5)
            return;  // #MG-32: m_AltarState[5]

        BYTE           State = (m_AltarState[ObjNum] & 0x0f);
        const wchar_t* fmt   = I18N::Game::ContractCanBeMadeForDTimes;
        bool           valid = (fmt != nullptr);
        int            specs = 0;
        for (const wchar_t* p = fmt; valid && *p != L'\0'; ++p)
        {
            if (*p == L'%')
            {
                ++p;
                if (*p == L'%')
                    continue;
                if ((*p == L'd' || *p == L'i' || *p == L'u') && specs == 0)
                    ++specs;
                else
                    valid = false;
            }
        }
        swprintf_s(Box_String[Num], _countof(Box_String[Num]),
                   valid ? fmt : L"Contract can be made for %d times.", static_cast<int>(State));
    }
    else
    {
        const wchar_t* text = I18N::Game::Lookup(1950 + Str);
        wcsncpy_s(Box_String[Num], _countof(Box_String[Num]), text ? text : L"", _TRUNCATE);
    }
    if (Str == 56 || Str == 57)
        Message_Box = 1;
    else
        Message_Box = 2;
    if (Num == 0)
        Box_String[Num + 1][0] = 0;

    BackUp_Key = Key;
}

void M34CryWolf1st::MoveMvp_Interface()
{
    int Yes = 250;
    int No  = 330;

    if (M34CryWolf1st::IsCyrWolf1st() == false)
        return;
    /*
    int AltarContract_Loc[5][2] = {{125,27},{126,35},{120,38},{115,35},{117,27}};

    for(int i = 0; i < 5; i++)
    {
        int Key = 205+i;
        if((Hero->PositionX) == AltarContract_Loc[i][0] && (Hero->PositionY) == AltarContract_Loc[i][1] && Key != BackUp_Key)
        {
            Set_Message_Box(0,0,Key);
            break;
        }
    }
*/
    if (View_End_Result == true)
    {
        if (MouseX > 300 && MouseX < 300 + 54 && MouseY > 300 && MouseY < 300 + 30)
        {
            if (MouseLButton == true)
            {
                CryWolfMVPInit();
                Button_Down = 5;
            }
        }
        if (MouseLButton == true)
        {
            MouseLButton     = false;
            MouseLButtonPush = false;
        }
    }

    if (Message_Box == 1)
    {
        if (MouseX > No && MouseX < No + 54 && MouseY > 250 && MouseY < 250 + 30)
        {
            if (MouseLButton == true)
            {
                Button_Down = 1;
                Set_Message_Box(2, 0, 0);
            }
        }
        if (MouseX > Yes && MouseX < Yes + 54 && MouseY > 250 && MouseY < 250 + 30)
        {
            if (MouseLButton == true)
            {
                if (Hero->Helper.Type == MODEL_HORN_OF_UNIRIA || Hero->Helper.Type == MODEL_HORN_OF_DINORANT ||
                    Hero->Helper.Type == MODEL_HORN_OF_FENRIR)
                {
                    Set_Message_Box(6, 0, 0);
                }
                else
                {
                    Button_Down = 2;
                    SocketClient->ToGameServer()->SendCrywolfContractRequest(BackUp_Key);
                }
            }
        }
        if (MouseLButton == true)
        {
            MouseLButton     = false;
            MouseLButtonPush = false;
        }
    }
    else if (Message_Box == 2)
    {
        if (MouseX > 290 && MouseX < 290 + 54 && MouseY > 250 && MouseY < 250 + 30)
        {
            if (MouseLButton == true)
            {
                MouseLButton     = false;
                MouseLButtonPush = false;
                Button_Down      = 3;
            }
        }
    }
}

void M34CryWolf1st::Sub_Interface()
{
    if (M34CryWolf1st::Get_State_Only_Elf() == false || M34CryWolf1st::IsCyrWolf1st() == false)
        return;

    int Yes = 250;
    int No  = 330;

    g_pRenderText->SetTextColor(255, 148, 21, 255);
    g_pRenderText->SetBgColor(0x00000000);

    if (Message_Box == 1)
    {
        g_pCryWolfInterface->Render(212, 206, 209, 80, 0.f, 0.f, 207.f / 256.f, 77.f / 128.f, 22);
        if (MouseX > No && MouseX < No + 54 && MouseY > 250 && MouseY < 250 + 30)
        {
            if (Button_Down == 1)
            {
                g_pCryWolfInterface->Render(No, 250, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 15);
                Message_Box = 0;
                Button_Down = 0;
            }
            else
            {
                g_pCryWolfInterface->Render(No, 250, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 14);
            }
        }
        else
        {
            g_pCryWolfInterface->Render(No, 250, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 13);
        }

        if (MouseX > Yes && MouseX < Yes + 54 && MouseY > 250 && MouseY < 250 + 30)
        {
            if (Button_Down == 2)
            {
                g_pCryWolfInterface->Render(Yes, 250, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 21);
                Message_Box = 0;
                Button_Down = 0;
            }
            else
            {
                g_pCryWolfInterface->Render(Yes, 250, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 20);
            }
        }
        else
        {
            g_pCryWolfInterface->Render(Yes, 250, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 19);
        }

        if (Box_String[0][0] != 0)
        {
            int Y_loc = 239;
            if (Box_String[1][0] != 0)
                Y_loc = 227;
            g_pRenderText->RenderText(317, Y_loc, Box_String[0], 0, 0, RT3_WRITE_CENTER);
        }
        if (Box_String[1][0] != 0)
            g_pRenderText->RenderText(317, 238, Box_String[1], 0, 0, RT3_WRITE_CENTER);
    }
    else if (Message_Box == 2)
    {
        g_pCryWolfInterface->Render(212, 206, 209, 80, 0.f, 0.f, 207.f / 256.f, 77.f / 128.f, 22);

        if (MouseX > 290 && MouseX < 290 + 54 && MouseY > 250 && MouseY < 250 + 30)
        {
            if (Button_Down == 3)
            {
                g_pCryWolfInterface->Render(290, 250, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 18);

                Message_Box = 0;
                Button_Down = 0;
            }
            else
            {
                g_pCryWolfInterface->Render(290, 250, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 17);
            }
        }
        else
        {
            g_pCryWolfInterface->Render(290, 250, 54, 30, 0.f, 0.f, 54.f / 64.f, 30.f / 32.f, 16);
        }

        if (Box_String[0][0] != 0)
        {
            int Y_loc = 239;
            if (Box_String[1][0] != 0)
                Y_loc = 227;
            g_pRenderText->RenderText(317, Y_loc, Box_String[0], 0, 0, RT3_WRITE_CENTER);
        }
        if (Box_String[1][0] != 0)
            g_pRenderText->RenderText(317, 238, Box_String[1], 0, 0, RT3_WRITE_CENTER);
    }
}

void M34CryWolf1st::Set_Hp(int State)
{
    m_StatueHP = State;
}

void M34CryWolf1st::Set_Val_Hp(int State)
{
    Val_Hp = State;
}

bool M34CryWolf1st::Get_AltarState_State(int Num)
{
    BYTE Use = (m_AltarState[Num] & 0xf0) >> 4;
    //	BYTE State = (m_AltarState[Num] & 0x0f);
    if (Use == CRYWOLF_ALTAR_STATE_CONTRACTED)
        return true;
    else
        return false;
}

void M34CryWolf1st::Set_MyRank(BYTE MyRank, int GettingExp)
{
    Rank = MyRank;
    Exp  = GettingExp;
}

void M34CryWolf1st::Set_WorldRank(BYTE Rank, CLASS_TYPE Class, int Score, wchar_t* szHeroName)
{
    if (Rank >= 5 || szHeroName == nullptr)
        return;  // #MG-33: HeroScore/HeroClass/HeroName[5]
    HeroScore[Rank] = Score;
    HeroClass[Rank] = Class;
    wcsncpy_s(HeroName[Rank], szHeroName, MAX_USERNAME_SIZE);
}
