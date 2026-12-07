// Purpose: Castle And Seasonal Confirmations behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
// NewUICommonMessageBox.cpp: implementation of the NewUICommonMessageBox class.
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Core/Platform/GameTextDC.h"
#include "UI/NewUI/Dialogs/NewUICommonMessageBox.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "Guild/NewUIGuildMakeWindow.h"
#include "Guild/NewUIGuildInfoWindow.h"
#include "UI/NewUI/Inventory/NewUIMyInventory.h"
#include "UI/Legacy/UIControls.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Guild/UIGuildInfo.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "GameLogic/Items/CComGem.h"
#include "GameLogic/Items/MixMgr.h"
#include "GameLogic/Quests/CSQuest.h"
#include "World/MapInfra/PortalMgr.h"
#include "GameLogic/Social/GambleSystem.h"
#include "Character/CharacterManager.h"
#include "Audio/DSPlaySound.h"
#include "UI/NewUI/Inventory/NewUILuckyItemWnd.h"
#include "UI/NewUI/NewUISystem.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Engine/Object/ZzzInterface.h"
#include "I18N/All.h"

using namespace SEASON3B;

extern int DoBreakUpGuildAction_New(POPUP_RESULT Result);

extern int     DeleteGuildIndex;
extern wchar_t DeleteID[];
extern int     DeleteIndex, AppointStatus;
extern int     s_nTargetFireMemberIndex;
extern int     Button_Down;
extern int     BackUp_Key;
extern BYTE    m_AltarState[];

extern BYTE       Rank;
extern int        Exp;
extern BYTE       Ranking[5];
extern CLASS_TYPE HeroClass[5];
extern int        HeroScore[5];
extern wchar_t    HeroName[5][MAX_USERNAME_SIZE + 1];
extern char       View_Suc_Or_Fail;

extern int BuyCost;


bool SEASON3B::CCry_Wolf_Result_Set_Temple::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return false;

    wchar_t Text[300];

    mu_swprintf(Text, L"%ls    %ls    %ls    %ls", I18N::Game::Rank, I18N::Game::Character, I18N::Game::Class,
                I18N::Game::Score);

    int TextColor = (255 << 24) + (21 << 16) + (148 << 8) + (255);
    pMsgBox->AddMsg(Text, TextColor);

    TextColor = (255 << 24) + (255 << 16) + (255 << 8) + (255);

    for (int i = 0; i < 5; i++)
    {
        if (HeroScore[i] == -1)
            continue;

        mu_swprintf(Text, L"%d      %ls      %ls      %d", i + 1, HeroName[i],
                    gCharacterManager.GetCharacterClassText(HeroClass[i]), HeroScore[i]);

        pMsgBox->AddMsg(Text, TextColor);
    }

    TextColor = (255 << 24) + (255 << 16) + (0 << 8) + (255);
    pMsgBox->AddMsg(L"    ", TextColor);
    pMsgBox->AddMsg(L"    ", TextColor);
    pMsgBox->AddMsg(L"    ", TextColor);
    pMsgBox->AddMsg(L"    ", TextColor);

    if (View_Suc_Or_Fail == 1)
    {
        pMsgBox->AddMsg(I18N::Game::MonsterStrengthDecreased10, TextColor);
        pMsgBox->AddMsg(I18N::Game::_5IncreaseInCastleAndArenaInvitationCombineRate, TextColor);
    }
    else
    {
        pMsgBox->AddMsg(I18N::Game::AllNPCsInCrywolfHaveBeenDeleted, TextColor);
    }

    pMsgBox->AddCallbackFunc(CCry_Wolf_Result_Set_Temple::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    return true;
}

CALLBACK_RESULT SEASON3B::CCry_Wolf_Result_Set_Temple::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                 const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CCry_Wolf_Ing_Set_Temple::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return false;

    pMsgBox->AddMsg(I18N::Game::ContractIsOngoingThereforeDualCompactIsNotPossible);

    pMsgBox->AddCallbackFunc(CCry_Wolf_Ing_Set_Temple::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    return true;
}

CALLBACK_RESULT SEASON3B::CCry_Wolf_Ing_Set_Temple::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CCry_Wolf_Destroy_Set_Temple::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return false;

    pMsgBox->AddMsg(I18N::Game::FurtherContractCanTBeDoneSinceTheAltarHasBeenDestroyed);

    pMsgBox->AddCallbackFunc(CCry_Wolf_Destroy_Set_Temple::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    return true;
}

CALLBACK_RESULT SEASON3B::CCry_Wolf_Destroy_Set_Temple::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                  const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CCry_Wolf_Wat_Set_Temple1::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return false;

    pMsgBox->AddMsg(I18N::Game::PleaseTryAgainInAWhile);

    pMsgBox->AddCallbackFunc(CCry_Wolf_Wat_Set_Temple1::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    return true;
}

CALLBACK_RESULT SEASON3B::CCry_Wolf_Wat_Set_Temple1::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                               const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CCry_Wolf_Dont_Set_Temple1::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return false;

    pMsgBox->AddMsg(I18N::Game::DisqualifiedForTheContractRequirement);
    pMsgBox->AddMsg(I18N::Game::OnlyLevelAbove350IsAllowedToMakeAContract);

    pMsgBox->AddCallbackFunc(CCry_Wolf_Dont_Set_Temple1::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    return true;
}

CALLBACK_RESULT SEASON3B::CCry_Wolf_Dont_Set_Temple1::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CCry_Wolf_Dont_Set_Temple::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return false;

    pMsgBox->AddMsg(I18N::Game::ContractCanTBeMadeWhenYouAreOnAMount);

    pMsgBox->AddCallbackFunc(CCry_Wolf_Dont_Set_Temple::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    return true;
}

CALLBACK_RESULT SEASON3B::CCry_Wolf_Dont_Set_Temple::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                               const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CCry_Wolf_Set_Temple1::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return false;

    pMsgBox->AddMsg(I18N::Game::WeNeedAGuardianToProtectTheWolf);

    pMsgBox->AddCallbackFunc(CCry_Wolf_Set_Temple1::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    return true;
}

CALLBACK_RESULT SEASON3B::CCry_Wolf_Set_Temple1::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                           const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CCry_Wolf_Set_Temple::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return false;

    pMsgBox->AddMsg(I18N::Game::YouHaveBeenRegisteredToBeAGuardianToProtectTheWolf);
    pMsgBox->AddMsg(I18N::Game::YourRoleAsAGuardianWillBeCancelledWhenYouWarp);
    BackUp_Key = CharactersClient[TargetNpc].Key;

    pMsgBox->AddCallbackFunc(CCry_Wolf_Get_Temple::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    return true;
}

CALLBACK_RESULT SEASON3B::CCry_Wolf_Set_Temple::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                          const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}
//CMaster_Level_Interface
bool SEASON3B::CMaster_Level_Interface::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return false;

    auto    Need_Point = g_pMasterLevelInterface->GetConsumePoint();
    wchar_t szText[256];
    pMsgBox->AddMsg(I18N::Game::WouldYouLikeToStrengthenTheSkill);
    mu_swprintf(szText, I18N::Game::MasterLevelPointRequirementD, Need_Point);
    pMsgBox->AddMsg(szText);

    pMsgBox->AddCallbackFunc(CMaster_Level_Interface::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CMaster_Level_Interface::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CMaster_Level_Interface::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    pMsgBox->AddCallbackFunc(CMaster_Level_Interface::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CMaster_Level_Interface::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                 const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    MouseLButton     = false;
    MouseLButtonPop  = false;
    MouseLButtonPush = false;
    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CMaster_Level_Interface::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    auto In_Skill = g_pMasterLevelInterface->GetCurSkillID();
    SocketClient->ToGameServer()->SendAddMasterSkillPoint(In_Skill);
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    MouseLButton     = false;
    MouseLButtonPop  = false;
    MouseLButtonPush = false;
    return CALLBACK_BREAK;
}

bool SEASON3B::CCry_Wolf_Get_Temple::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return false;

    if (TargetNpc < 0 || TargetNpc >= MAX_CHARACTERS_CLIENT)
        return false;

    int Num = CharactersClient[TargetNpc].Object.Type - MODEL_CRYWOLF_ALTAR1;
    if (Num < 0 || Num >= 5)
        return false;

    wchar_t szText[256] = {};
    BYTE    State       = (m_AltarState[Num] & 0x0f);
    swprintf_s(szText, _countof(szText), I18N::Game::ContractCanBeMadeForDTimes, State);
    pMsgBox->AddMsg(szText);
    pMsgBox->AddMsg(I18N::Game::WouldYouLikeToProceedWithTheContract);
    BackUp_Key = CharactersClient[TargetNpc].Key;
    pMsgBox->AddCallbackFunc(CCry_Wolf_Get_Temple::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CCry_Wolf_Get_Temple::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    pMsgBox->AddCallbackFunc(CCry_Wolf_Get_Temple::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CCry_Wolf_Get_Temple::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CCry_Wolf_Get_Temple::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    Button_Down = 1;
    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CCry_Wolf_Set_Temple1));
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CCry_Wolf_Get_Temple::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                          const leaf::xstreambuf&     xParam)
{
    if (Hero->Helper.Type == MODEL_HORN_OF_UNIRIA || Hero->Helper.Type == MODEL_HORN_OF_DINORANT ||
        Hero->Helper.Type == MODEL_HORN_OF_FENRIR)
    {
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CCry_Wolf_Dont_Set_Temple));
    }
    else
    {
        Button_Down = 2;
        SocketClient->ToGameServer()->SendCrywolfContractRequest(BackUp_Key);
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CUnionGuild_Break_MsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return false;

    wchar_t szText[256];
    mu_swprintf(szText, I18N::Game::SGuildFromTheAlliance, DeleteID);
    pMsgBox->AddMsg(szText);
    pMsgBox->AddMsg(I18N::Game::WouldYouLikeToRelease);
    pMsgBox->AddCallbackFunc(CUnionGuild_Break_MsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CUnionGuild_Break_MsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    pMsgBox->AddCallbackFunc(CUnionGuild_Break_MsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    pMsgBox->AddCallbackFunc(CUnionGuild_Break_MsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    return true;
}

CALLBACK_RESULT SEASON3B::CUnionGuild_Break_MsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                        const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CUnionGuild_Break_MsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                    const leaf::xstreambuf&     xParam)
{
    SocketClient->ToGameServer()->SendRemoveAllianceGuildRequest(DeleteID);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CUnionGuild_Out_MsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return false;

    pMsgBox->AddMsg(I18N::Game::AllianceMasterCanTWithdrawTheGuild, RGBA(255, 255, 255, 255), MSGBOX_FONT_BOLD);
    pMsgBox->AddCallbackFunc(CUnionGuild_Out_MsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CUnionGuild_Out_MsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CUnionGuild_Out_MsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                  const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CUseSantaInvitationMsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return FALSE;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return FALSE;

    pMsgBox->AddMsg(I18N::Game::WouldYouLikeToMoveToTheSantaSVillage);
    pMsgBox->AddCallbackFunc(CUseSantaInvitationMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CUseSantaInvitationMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    pMsgBox->AddCallbackFunc(CUseSantaInvitationMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CUseSantaInvitationMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return TRUE;
}

CALLBACK_RESULT SEASON3B::CUseSantaInvitationMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                     const leaf::xstreambuf&     xParam)
{
    ITEM* pItem = g_pMyInventory->GetStandbyItem();

    if (pItem)
    {
        int iSrcIndex = g_pMyInventory->GetStandbyItemIndex();
        SendManualRequestUse(iSrcIndex, 0);
    }
    else
    {
        //N/A
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CUseSantaInvitationMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                         const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool CSantaTownLeaveMsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return FALSE;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return FALSE;

    pMsgBox->AddMsg(I18N::Game::WouldYouLikeToReturnToDevias);
    pMsgBox->AddCallbackFunc(CSantaTownLeaveMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CSantaTownLeaveMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    pMsgBox->AddCallbackFunc(CSantaTownLeaveMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CSantaTownLeaveMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return TRUE;
}

CALLBACK_RESULT CSantaTownLeaveMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                       const leaf::xstreambuf&     xParam)
{
    SocketClient->ToGameServer()->SendMoveToDeviasBySnowmanRequest();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT CSantaTownLeaveMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                           const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool CSantaTownSantaMsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return FALSE;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return FALSE;

    pMsgBox->AddCallbackFunc(CSantaTownSantaMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CSantaTownSantaMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    pMsgBox->AddCallbackFunc(CSantaTownSantaMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CSantaTownSantaMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return TRUE;
}

CALLBACK_RESULT CSantaTownSantaMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                       const leaf::xstreambuf&     xParam)
{
    SocketClient->ToGameServer()->SendSantaClausItemRequest();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT CSantaTownSantaMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                           const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CUseRegistLuckyCoinMsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return FALSE;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return FALSE;

    wchar_t szText[100] = {
        0,
    };
    mu_swprintf(szText, I18N::Game::YouAreLackOfSItems, I18N::Game::Register);
    pMsgBox->AddMsg(szText);
    pMsgBox->AddCallbackFunc(CUseRegistLuckyCoinMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    return TRUE;
}

CALLBACK_RESULT SEASON3B::CUseRegistLuckyCoinMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                     const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CRegistOverLuckyCoinMsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return FALSE;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return FALSE;

    pMsgBox->AddMsg(I18N::Game::YouCanOnlyApplyOncePerYourAccount);

    pMsgBox->AddCallbackFunc(CRegistOverLuckyCoinMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);

    return TRUE;
}
CALLBACK_RESULT SEASON3B::CRegistOverLuckyCoinMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                      const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CExchangeLuckyCoinMsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return FALSE;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return FALSE;

    wchar_t szText[100] = {
        0,
    };
    mu_swprintf(szText, I18N::Game::YouAreLackOfSItems, I18N::Game::Exchange1940);
    pMsgBox->AddMsg(szText);

    pMsgBox->AddCallbackFunc(CExchangeLuckyCoinMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);

    return TRUE;
}

CALLBACK_RESULT SEASON3B::CExchangeLuckyCoinMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                    const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CExchangeLuckyCoinInvenErrMsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return FALSE;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return FALSE;

    pMsgBox->AddMsg(I18N::Game::MoreThan2X4SpaceInInventoryIsNeeded);

    pMsgBox->AddCallbackFunc(CExchangeLuckyCoinInvenErrMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);

    return TRUE;
}

CALLBACK_RESULT SEASON3B::CExchangeLuckyCoinInvenErrMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                            const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CGambleBuyMsgBoxLayout::SetLayout()
{
    CNewUI3DItemCommonMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return false;

    ITEM* pItem = g_pNPCShop->GetStandbyItem();
    if (pItem == NULL)
    {
        return false;
    }
    pMsgBox->Set3DItem(pItem);
    pMsgBox->AddMsg(I18N::Game::WouldYouLikeToPurchase);
    pMsgBox->AddCallbackFunc(CGambleBuyMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CGambleBuyMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    pMsgBox->AddCallbackFunc(CGambleBuyMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CGambleBuyMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CGambleBuyMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                            const leaf::xstreambuf&     xParam)
{
    GambleSystem& gambleSys = GambleSystem::Instance();
    if (gambleSys.IsGambleShop() && BuyCost != 0)
    {
        const auto& itemInfo = gambleSys.GetBuyItemInfoConst();
        SocketClient->ToGameServer()->SendBuyItemFromNpcRequest(itemInfo.ItemIndex);
        BuyCost = itemInfo.ItemCost;
        g_ConsoleDebug->Write(MCD_SEND, L"0x32 [SendRequestBuy(%d)]", itemInfo.ItemIndex);
    }
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGambleBuyMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CEmpireGuardianMsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return FALSE;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return FALSE;

    pMsgBox->AddCallbackFunc(CEmpireGuardianMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);

    return TRUE;
}

CALLBACK_RESULT SEASON3B::CEmpireGuardianMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                 const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CUnitedMarketPlaceMsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return FALSE;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return FALSE;

    pMsgBox->AddCallbackFunc(CUnitedMarketPlaceMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);

    return TRUE;
}
CALLBACK_RESULT SEASON3B::CUnitedMarketPlaceMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                    const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}
