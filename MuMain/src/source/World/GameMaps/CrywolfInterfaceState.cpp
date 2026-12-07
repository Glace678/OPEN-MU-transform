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

namespace
{
constexpr int kYesButtonX    = 250;
constexpr int kOkButtonX     = 290;
constexpr int kResultButtonX = 300;
constexpr int kNoButtonX     = 330;
constexpr int kDialogButtonY = 250;
constexpr int kResultButtonY = 300;
constexpr int kButtonWidth   = 54;
constexpr int kButtonHeight  = 30;

bool IsCursorInsideButton(int buttonX, int buttonY)
{
    return MouseX > buttonX && MouseX < buttonX + kButtonWidth
        && MouseY > buttonY && MouseY < buttonY + kButtonHeight;
}

bool IsHeroRidingBlockedMount()
{
    return Hero->Helper.Type == MODEL_HORN_OF_UNIRIA
        || Hero->Helper.Type == MODEL_HORN_OF_DINORANT
        || Hero->Helper.Type == MODEL_HORN_OF_FENRIR;
}

void HandleEndResultDialogInput()
{
    if (IsCursorInsideButton(kResultButtonX, kResultButtonY) && MouseLButton == true)
    {
        CryWolfMVPInit();
        Button_Down = 5;
    }
    if (MouseLButton == true)
    {
        MouseLButton     = false;
        MouseLButtonPush = false;
    }
}

void HandleContractConfirmDialogInput()
{
    if (IsCursorInsideButton(kNoButtonX, kDialogButtonY) && MouseLButton == true)
    {
        Button_Down = 1;
        M34CryWolf1st::Set_Message_Box(2, 0, 0);
    }
    if (IsCursorInsideButton(kYesButtonX, kDialogButtonY) && MouseLButton == true)
    {
        if (IsHeroRidingBlockedMount())
        {
            M34CryWolf1st::Set_Message_Box(6, 0, 0);
        }
        else
        {
            Button_Down = 2;
            SocketClient->ToGameServer()->SendCrywolfContractRequest(BackUp_Key);
        }
    }
    if (MouseLButton == true)
    {
        MouseLButton     = false;
        MouseLButtonPush = false;
    }
}

void RenderDialogButton(int buttonX, int buttonY, int expectedButtonDown, int baseSpriteIndex)
{
    if (!IsCursorInsideButton(buttonX, buttonY))
    {
        g_pCryWolfInterface->Render(
            buttonX, buttonY, kButtonWidth, kButtonHeight,
            0.f, 0.f, 54.f / 64.f, 30.f / 32.f, baseSpriteIndex);
        return;
    }
    if (Button_Down == expectedButtonDown)
    {
        g_pCryWolfInterface->Render(
            buttonX, buttonY, kButtonWidth, kButtonHeight,
            0.f, 0.f, 54.f / 64.f, 30.f / 32.f, baseSpriteIndex + 2);
        Message_Box = 0;
        Button_Down = 0;
        return;
    }
    g_pCryWolfInterface->Render(
        buttonX, buttonY, kButtonWidth, kButtonHeight,
        0.f, 0.f, 54.f / 64.f, 30.f / 32.f, baseSpriteIndex + 1);
}

void RenderDialogBoxText()
{
    if (Box_String[0][0] != 0)
    {
        int firstLineY = 239;
        if (Box_String[1][0] != 0)
        {
            firstLineY = 227;
        }
        g_pRenderText->RenderText(317, firstLineY, Box_String[0], 0, 0, RT3_WRITE_CENTER);
    }
    if (Box_String[1][0] != 0)
    {
        g_pRenderText->RenderText(317, 238, Box_String[1], 0, 0, RT3_WRITE_CENTER);
    }
}
}

void M34CryWolf1st::MoveMvp_Interface()
{
    if (M34CryWolf1st::IsCyrWolf1st() == false)
        return;

    if (View_End_Result == true)
    {
        HandleEndResultDialogInput();
    }

    if (Message_Box == 1)
    {
        HandleContractConfirmDialogInput();
    }
    else if (Message_Box == 2)
    {
        if (IsCursorInsideButton(kOkButtonX, kDialogButtonY) && MouseLButton == true)
        {
            MouseLButton     = false;
            MouseLButtonPush = false;
            Button_Down      = 3;
        }
    }
}

void M34CryWolf1st::Sub_Interface()
{
    if (M34CryWolf1st::Get_State_Only_Elf() == false || M34CryWolf1st::IsCyrWolf1st() == false)
        return;

    g_pRenderText->SetTextColor(255, 148, 21, 255);
    g_pRenderText->SetBgColor(0x00000000);

    if (Message_Box == 1)
    {
        g_pCryWolfInterface->Render(212, 206, 209, 80, 0.f, 0.f, 207.f / 256.f, 77.f / 128.f, 22);
        RenderDialogButton(kNoButtonX, kDialogButtonY, 1, 13);
        RenderDialogButton(kYesButtonX, kDialogButtonY, 2, 19);
        RenderDialogBoxText();
    }
    else if (Message_Box == 2)
    {
        g_pCryWolfInterface->Render(212, 206, 209, 80, 0.f, 0.f, 207.f / 256.f, 77.f / 128.f, 22);
        RenderDialogButton(kOkButtonX, kDialogButtonY, 3, 16);
        RenderDialogBoxText();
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
