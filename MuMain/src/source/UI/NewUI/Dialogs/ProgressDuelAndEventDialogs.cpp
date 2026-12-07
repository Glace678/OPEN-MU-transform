// Purpose: Progress Duel And Event Dialogs behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
#include "stdafx.h"
#include "UI/NewUI/Dialogs/DialogTextRows.h"
#include "Core/Platform/GameTextDC.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "Data/GameConfig/GameConfig.h"
#include "Audio/DSPlaySound.h"
#include "UI/Legacy/UIControls.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "I18N/All.h"

#include "GameLogic/Items/CComGem.h"
#include "GameLogic/Combat/DuelMgr.h"
#include "GameLogic/Events/MatchEvent.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "GameLogic/Items/MixMgr.h"
#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "GameLogic/NPCs/npcBreeder.h"
#include "Engine/Object/ZzzOpenData.h"
#include "GameLogic/Items/InventoryUtils.h"
#include "UI/NewUI/NewUISystem.h"

extern int  DeleteIndex;
extern int  AppointStatus;
extern bool LogOut;

extern char AppointType;

#define SUBGUILDMASTER 64
#define BATTLEMASTER   32

using namespace SEASON3B;


SEASON3B::CProgressMsgBox::CProgressMsgBox()
{
    m_dwStartTime  = 0;
    m_dwEndTime    = 0;
    m_dwElapseTime = 0;
}

SEASON3B::CProgressMsgBox::~CProgressMsgBox()
{
    Release();
}

bool SEASON3B::CProgressMsgBox::Create(DWORD dwElapseTime, float fPriority)
{
    int x, y, width, height;

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    SetAddCallbackFunc();

    m_dwElapseTime = dwElapseTime;
    m_dwStartTime  = timeGetTime();
    m_dwEndTime    = m_dwStartTime + m_dwElapseTime;

    SetCanMove(true);

    return true;
}

void SEASON3B::CProgressMsgBox::Release()
{
    // #MG-23: release MSGBOX_TEXTDATA nodes allocated in AddMsg (was empty).
    auto vi = m_MsgDataList.begin();
    for (; vi != m_MsgDataList.end(); vi++)
    {
        SafeDelete(*vi);
    }
    m_MsgDataList.clear();
}

void SEASON3B::CProgressMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CProgressMsgBox::ClosingProcess, MSGBOX_EVENT_USER_CUSTOM_PROGRESS_CLOSINGPROCESS);
}

void SEASON3B::CProgressMsgBox::AddMsg(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    int iOrigSize = m_MsgDataList.size();
    int iLine     = SeparateText(strMsg, dwColor, byFontType);
    int iSize     = m_MsgDataList.size();

    if (iSize > 2)
    {
        float height = GetSize().cy;

        if (iOrigSize < 2)
        {
            iLine = iLine + iOrigSize - 2;
        }

        height += (MSGBOX_MIDDLE_HEIGHT * iLine);
        SetSize(GetSize().cx, height);
    }
}

void SEASON3B::CProgressMsgBox::SetElapseTime(DWORD dwElapseTime)
{
    m_dwElapseTime = dwElapseTime;
    m_dwStartTime  = timeGetTime();
    m_dwEndTime    = m_dwStartTime + m_dwElapseTime;
}

int SEASON3B::CProgressMsgBox::SeparateText(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    return UI::Dialogs::AppendDialogRows(m_MsgDataList, strMsg, MSGBOX_TEXT_MAXWIDTH, dwColor, byFontType, false);
}

bool SEASON3B::CProgressMsgBox::Update()
{
    g_pMainFrame->UpdateItemHotKey();

    DWORD dwTime = timeGetTime();
    if (dwTime >= m_dwEndTime)
    {
        g_MessageBox->SendEvent(this, MSGBOX_EVENT_USER_CUSTOM_PROGRESS_CLOSINGPROCESS);
    }

    return true;
}

bool SEASON3B::CProgressMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    RenderFrame();
    RenderTexts();
    RenderProgress();

    DisableAlphaBlend();

    return true;
}

void SEASON3B::CProgressMsgBox::RenderFrame()
{
    float x, y, width, height;

    x = FrameRect().x;
    y = FrameRect().y + 2.f, width = GetSize().cx - MSGBOX_BACK_BLANK_WIDTH;
    height = GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;
    if (m_MsgDataList.size() > 2)
    {
        int iCount = m_MsgDataList.size() - 2;
        for (int i = 0; i < iCount; ++i)
        {
            RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
            y += height;
        }
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CProgressMsgBox::RenderTexts()
{

    float x, y;

    x       = FrameRect().x;
    y       = FrameRect().y + MSGBOX_TEXT_TOP_BLANK;
    auto vi = m_MsgDataList.begin();
    for (; vi != m_MsgDataList.end(); vi++)
    {
        g_pRenderText->SetTextColor((*vi)->dwColor);
        g_pRenderText->SetBgColor(0, 0, 0, 0);
        switch ((*vi)->byFontType)
        {
            case MSGBOX_FONT_NORMAL:
                g_pRenderText->SetFont(g_hFont);
                break;
            case MSGBOX_FONT_BOLD:
                g_pRenderText->SetFont(g_hFontBold);
                break;
        }

        SIZE   TextSize;
        size_t TextExtentWidth, TextExtentHeight;

        MuGameTextExtent(g_pRenderText->GetFontDC(), (*vi)->strMsg.c_str(), (*vi)->strMsg.size(), &TextSize);
        TextExtentWidth  = (size_t)(TextSize.cx / g_fScreenRate_x);
        TextExtentHeight = (size_t)(TextSize.cy / g_fScreenRate_y);

        x = FrameRect().x + (MSGBOX_WIDTH / 2) - (TextExtentWidth / 2);
        g_pRenderText->RenderText((int)x, (int)y, (*vi)->strMsg.c_str());
        y += (TextExtentHeight + 4);
    }
}

void SEASON3B::CProgressMsgBox::RenderProgress()
{
    DWORD dwTime    = timeGetTime();
    float fProgress = (float)(dwTime - m_dwStartTime) / m_dwElapseTime;

    float x, y;
    x = FrameRect().x + MSGBOX_WIDTH / 2 - 160.f / 2;
    y = FrameRect().y + GetSize().cy - 50.f;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_PROGRESS_BG, x, y, 160.f, 18.f);
    x += 5.f;
    y += 5.f;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_PROGRESS_BAR, x, y, 150.f * fProgress, 8.f);
}

CALLBACK_RESULT SEASON3B::CProgressMsgBox::ClosingProcess(class CNewUIMessageBoxBase* pOwner,
                                                          const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_CONTINUE;
}

SEASON3B::CCursedTempleProgressMsgBox::CCursedTempleProgressMsgBox()
{
    m_dwStartTime  = 0;
    m_dwEndTime    = 0;
    m_dwElapseTime = 0;
}

SEASON3B::CCursedTempleProgressMsgBox::~CCursedTempleProgressMsgBox()
{
    Release();
}

bool SEASON3B::CCursedTempleProgressMsgBox::Create(DWORD dwElapseTime, float fPriority)
{
    int x, y, width, height;

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    SetAddCallbackFunc();

    m_dwElapseTime = dwElapseTime;
    m_dwStartTime  = timeGetTime();
    m_dwEndTime    = m_dwStartTime + m_dwElapseTime;

    SetCanMove(true);

    return true;
}

void SEASON3B::CCursedTempleProgressMsgBox::Release()
{
    // #MG-23: release MSGBOX_TEXTDATA nodes allocated in AddMsg (was empty).
    auto vi = m_MsgDataList.begin();
    for (; vi != m_MsgDataList.end(); vi++)
    {
        SafeDelete(*vi);
    }
    m_MsgDataList.clear();
}

void SEASON3B::CCursedTempleProgressMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CCursedTempleProgressMsgBox::ClosingProcess,
                    MSGBOX_EVENT_USER_CUSTOM_PROGRESS_CLOSINGPROCESS);
    AddCallbackFunc(SEASON3B::CCursedTempleProgressMsgBox::CompleteProcess,
                    MSGBOX_EVENT_USER_CUSTOM_PROGRESS_COMPLETEPROCESS);
}

void SEASON3B::CCursedTempleProgressMsgBox::AddMsg(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    int iOrigSize = m_MsgDataList.size();
    int iLine     = SeparateText(strMsg, dwColor, byFontType);
    int iSize     = m_MsgDataList.size();

    if (iSize > 2)
    {
        float height = GetSize().cy;

        if (iOrigSize < 2)
        {
            iLine = iLine + iOrigSize - 2;
        }

        height += (MSGBOX_MIDDLE_HEIGHT * iLine);
        SetSize(GetSize().cx, height);
    }
}

int SEASON3B::CCursedTempleProgressMsgBox::SeparateText(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    return UI::Dialogs::AppendDialogRows(m_MsgDataList, strMsg, MSGBOX_TEXT_MAXWIDTH, dwColor, byFontType, false);
}

bool SEASON3B::CCursedTempleProgressMsgBox::Update()
{
    g_pMainFrame->UpdateItemHotKey();

    DWORD dwTime = timeGetTime();
    if (dwTime >= m_dwEndTime)
    {
        g_MessageBox->SendEvent(this, MSGBOX_EVENT_USER_CUSTOM_PROGRESS_COMPLETEPROCESS);
    }

    if (CheckHeroAction() == false || g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_CURSEDTEMPLE_GAMESYSTEM) == false)
    {
        g_MessageBox->SendEvent(this, MSGBOX_EVENT_USER_CUSTOM_PROGRESS_CLOSINGPROCESS);
    }

    return true;
}

void SEASON3B::CCursedTempleProgressMsgBox::SetNpcIndex(DWORD dwIndex)
{
    m_dwNpcIndex = dwIndex;
}

DWORD SEASON3B::CCursedTempleProgressMsgBox::GetNpcIndex()
{
    return m_dwNpcIndex;
}

CALLBACK_RESULT SEASON3B::CCursedTempleProgressMsgBox::ClosingProcess(class CNewUIMessageBoxBase* pOwner,
                                                                      const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    g_CursedTemple->SetGaugebarEnabled(false);
    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CCursedTempleProgressMsgBox::CompleteProcess(class CNewUIMessageBoxBase* pOwner,
                                                                       const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CCursedTempleProgressMsgBox*>(pOwner);
    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }

    SocketClient->ToGameServer()->SendTalkToNpcRequest(pMsgBox->GetNpcIndex());

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    g_CursedTemple->SetGaugebarCloseTimer();
    return CALLBACK_CONTINUE;
}

bool SEASON3B::CCursedTempleProgressMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderProgress();
    DisableAlphaBlend();
    return true;
}

void SEASON3B::CCursedTempleProgressMsgBox::RenderFrame()
{
    float x, y, width, height;

    x = FrameRect().x;
    y = FrameRect().y + 2.f, width = GetSize().cx - MSGBOX_BACK_BLANK_WIDTH;
    height = GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;
    if (m_MsgDataList.size() > 2)
    {
        int iCount = m_MsgDataList.size() - 2;
        for (int i = 0; i < iCount; ++i)
        {
            RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
            y += height;
        }
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CCursedTempleProgressMsgBox::RenderTexts()
{

    float x, y;

    x       = FrameRect().x;
    y       = FrameRect().y + MSGBOX_TEXT_TOP_BLANK;
    auto vi = m_MsgDataList.begin();
    for (; vi != m_MsgDataList.end(); vi++)
    {
        g_pRenderText->SetTextColor((*vi)->dwColor);
        g_pRenderText->SetBgColor(0, 0, 0, 0);
        switch ((*vi)->byFontType)
        {
            case MSGBOX_FONT_NORMAL:
                g_pRenderText->SetFont(g_hFont);
                break;
            case MSGBOX_FONT_BOLD:
                g_pRenderText->SetFont(g_hFontBold);
                break;
        }

        SIZE   TextSize;
        size_t TextExtentWidth, TextExtentHeight;

        MuGameTextExtent(g_pRenderText->GetFontDC(), (*vi)->strMsg.c_str(), (*vi)->strMsg.size(), &TextSize);
        TextExtentWidth  = (size_t)(TextSize.cx / g_fScreenRate_x);
        TextExtentHeight = (size_t)(TextSize.cy / g_fScreenRate_y);

        x = FrameRect().x + (MSGBOX_WIDTH / 2) - (TextExtentWidth / 2);
        g_pRenderText->RenderText((int)x, (int)y, (*vi)->strMsg.c_str());
        y += (TextExtentHeight + 4);
    }
}

void SEASON3B::CCursedTempleProgressMsgBox::RenderProgress()
{
    DWORD dwTime    = timeGetTime();
    float fProgress = (float)(dwTime - m_dwStartTime) / m_dwElapseTime;

    float x, y;
    x = FrameRect().x + MSGBOX_WIDTH / 2 - 160.f / 2;
    y = FrameRect().y + GetSize().cy - 50.f;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_PROGRESS_BG, x, y, 160.f, 18.f);
    x += 5.f;
    y += 5.f;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_PROGRESS_BAR, x, y, 150.f * fProgress, 8.f);
}

bool SEASON3B::CCursedTempleProgressMsgBox::CheckHeroAction()
{
    if (g_isCharacterBuff((&Hero->Object), eDeBuff_Harden) || g_isCharacterBuff((&Hero->Object), eDeBuff_Stun) ||
        g_isCharacterBuff((&Hero->Object), eDeBuff_CursedTempleRestraint) ||
        g_isCharacterBuff((&Hero->Object), eDeBuff_Sleep))
    {
        return false;
    }

    int action = Hero->Object.CurrentAction;

    if (!(action >= PLAYER_SET && action <= PLAYER_STOP_RIDE_WEAPON) && !(action == PLAYER_SHOCK) &&
        !(action == PLAYER_FENRIR_STAND) && !(action == PLAYER_FENRIR_STAND_TWO_SWORD) &&
        !(action == PLAYER_FENRIR_STAND_ONE_RIGHT) && !(action == PLAYER_FENRIR_STAND_ONE_LEFT) &&
        !(action == PLAYER_DARKLORD_STAND) && !(action == PLAYER_STOP_RIDE_HORSE) &&
        !(action == PLAYER_ATTACK_STRIKE) && !(action == PLAYER_STOP_TWO_HAND_SWORD_TWO) &&
        !(action >= PLAYER_RAGE_FENRIR_STAND && action <= PLAYER_RAGE_FENRIR_STAND_ONE_LEFT) &&
        !(action == PLAYER_RAGE_UNI_STOP_ONE_RIGHT))
    {
        return false;
    }

    return true;
}

SEASON3B::CDuelMsgBox::CDuelMsgBox() {}

SEASON3B::CDuelMsgBox::~CDuelMsgBox() {}

bool SEASON3B::CDuelMsgBox::Create(float fPriority)
{
    int x, y, width, height;

    SetAddCallbackFunc();

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + MSGBOX_MIDDLE_HEIGHT * 7 + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    SetButtonInfo();

    return true;
}

void SEASON3B::CDuelMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CDuelMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CDuelMsgBox::OkBtnDown, MSGBOX_EVENT_USER_CUSTOM_DUEL_OK);
    AddCallbackFunc(SEASON3B::CDuelMsgBox::CancelBtnDown, MSGBOX_EVENT_USER_CUSTOM_DUEL_CANCEL);
    AddCallbackFunc(SEASON3B::CDuelMsgBox::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
}

void SEASON3B::CDuelMsgBox::SetButtonInfo()
{
    float x, y, width, height;
    width  = MSGBOX_BTN_WIDTH;
    height = MSGBOX_BTN_HEIGHT;

    x = FrameRect().x + (((GetSize().cx / 2) - MSGBOX_BTN_WIDTH) / 2);
    y = FrameRect().y + GetSize().cy - (MSGBOX_BTN_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnOk.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_OK, x, y, width, height,
                    CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_OK);
#else   // KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnOk.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_OK, x, y, width, height);
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM

    x = FrameRect().x + (GetSize().cx / 2) + (((GetSize().cx / 2) - MSGBOX_BTN_WIDTH) / 2);
    y = FrameRect().y + GetSize().cy - (MSGBOX_BTN_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnCancel.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_CANCEL, x, y, width, height,
                        CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_OK);
#else   // KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnCancel.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_CANCEL, x, y, width, height);
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM
}

void SEASON3B::CDuelMsgBox::Release() {}

bool SEASON3B::CDuelMsgBox::Update()
{
    m_BtnOk.Update();
    m_BtnCancel.Update();

    return true;
}

bool SEASON3B::CDuelMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButton();
    DisableAlphaBlend();
    return true;
}

void SEASON3B::CDuelMsgBox::RenderFrame()
{
    float x, y, width, height;

    x = FrameRect().x;
    y = FrameRect().y + 2.f, width = GetSize().cx - MSGBOX_BACK_BLANK_WIDTH;
    height = GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x      = FrameRect().x + (GetSize().cx / 2) - 74;
    y      = FrameRect().y + 15;
    width  = 148;
    height = 138;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_DUEL_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;
    for (int i = 0; i < 7; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CDuelMsgBox::RenderTexts()
{
    wchar_t strDuelID[256];
    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 255, 0, 255);
    g_pRenderText->SetFont(g_hFontBold);
    mu_swprintf(strDuelID, L"[%ls]", g_DuelMgr.GetDuelPlayerID(DUEL_ENEMY));
    g_pRenderText->RenderText(FrameRect().x, FrameRect().y + 115, strDuelID, MSGBOX_WIDTH, 0, RT3_SORT_CENTER);

    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->RenderText(FrameRect().x, FrameRect().y + 135, I18N::Game::YouAreChallengedToADuel, MSGBOX_WIDTH, 0,
                              RT3_SORT_CENTER);
    g_pRenderText->RenderText(FrameRect().x, FrameRect().y + 151, I18N::Game::WouldYouLikeToAcceptTheChallenge,
                              MSGBOX_WIDTH,
                              0, RT3_SORT_CENTER);
}

void SEASON3B::CDuelMsgBox::RenderButton()
{
    m_BtnOk.Render();
    m_BtnCancel.Render();
}

CALLBACK_RESULT SEASON3B::CDuelMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner, const leaf::xstreambuf& xParam)
{
    auto* pMsgBox = dynamic_cast<CDuelMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnOk.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_DUEL_OK);
            return CALLBACK_BREAK;
        }
        else if (pMsgBox->m_BtnCancel.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_DUEL_CANCEL);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CDuelMsgBox::OkBtnDown(class CNewUIMessageBoxBase* pOwner, const leaf::xstreambuf& xParam)
{
    g_DuelMgr.SendDuelRequestAnswer(DUEL_ENEMY, TRUE);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    PlayBuffer(SOUND_CLICK01);
    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CDuelMsgBox::CancelBtnDown(class CNewUIMessageBoxBase* pOwner, const leaf::xstreambuf& xParam)
{
    g_DuelMgr.SendDuelRequestAnswer(DUEL_ENEMY, FALSE);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    PlayBuffer(SOUND_CLICK01);
    return CALLBACK_CONTINUE;
}

SEASON3B::CDuelResultMsgBox::CDuelResultMsgBox()
{
    m_szWinnerID[0] = '\0';
    m_szLoserID[0]  = '\0';
}

SEASON3B::CDuelResultMsgBox::~CDuelResultMsgBox() {}

bool SEASON3B::CDuelResultMsgBox::Create(float fPriority)
{
    int x, y, width, height;

    SetAddCallbackFunc();

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + MSGBOX_MIDDLE_HEIGHT * 7 + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    SetButtonInfo();

    return true;
}

void SEASON3B::CDuelResultMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CDuelResultMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CDuelResultMsgBox::OkBtnDown, MSGBOX_EVENT_USER_CUSTOM_DUEL_OK);
    AddCallbackFunc(SEASON3B::CDuelResultMsgBox::OkBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
}

void SEASON3B::CDuelResultMsgBox::SetButtonInfo()
{
    float x, y, width, height;
    width  = MSGBOX_BTN_WIDTH;
    height = MSGBOX_BTN_HEIGHT;

    x = FrameRect().x + (GetSize().cx / 2) - MSGBOX_BTN_WIDTH / 2;
    y = FrameRect().y + GetSize().cy - (MSGBOX_BTN_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnOk.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_OK, x, y, width, height,
                    CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_OK);
#else   // KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnOk.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_OK, x, y, width, height);
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM
}

void SEASON3B::CDuelResultMsgBox::Release() {}

bool SEASON3B::CDuelResultMsgBox::Update()
{
    m_BtnOk.Update();

    return true;
}

bool SEASON3B::CDuelResultMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButton();
    DisableAlphaBlend();
    return true;
}

void SEASON3B::CDuelResultMsgBox::RenderFrame()
{
    float x, y, width, height;

    x = FrameRect().x;
    y = FrameRect().y + 2.f, width = GetSize().cx - MSGBOX_BACK_BLANK_WIDTH;
    height = GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x      = FrameRect().x + (GetSize().cx / 2) - 74;
    y      = FrameRect().y + 15;
    width  = 148;
    height = 138;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_DUEL_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;
    for (int i = 0; i < 7; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CDuelResultMsgBox::RenderTexts()
{
    wchar_t strDuelID[256] = {};
    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 255, 0, 255);
    g_pRenderText->SetFont(g_hFontBold);
    g_pRenderText->RenderText(FrameRect().x, FrameRect().y + 100, I18N::Game::DuelFinished,
                              MSGBOX_WIDTH, 0, RT3_SORT_CENTER);

    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetFont(g_hFont);
    swprintf_s(strDuelID, _countof(strDuelID), I18N::Game::SHasJustWon, m_szWinnerID);
    g_pRenderText->RenderText(FrameRect().x, FrameRect().y + 120, strDuelID, MSGBOX_WIDTH, 0, RT3_SORT_CENTER);
    swprintf_s(strDuelID, _countof(strDuelID), I18N::Game::TheDuelWithS, m_szLoserID);
    g_pRenderText->RenderText(FrameRect().x, FrameRect().y + 135, strDuelID, MSGBOX_WIDTH, 0, RT3_SORT_CENTER);
    g_pRenderText->RenderText(FrameRect().x, FrameRect().y + 151, I18N::Game::Lookup(2697),
                              MSGBOX_WIDTH, 0, RT3_SORT_CENTER);
}

void SEASON3B::CDuelResultMsgBox::RenderButton()
{
    m_BtnOk.Render();
}

CALLBACK_RESULT SEASON3B::CDuelResultMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                       const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CDuelResultMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnOk.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_DUEL_OK);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CDuelResultMsgBox::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                       const leaf::xstreambuf&     xParam)
{
    // 	SendRequestDuelOk(1, g_iDuelPlayerIndex, g_szDuelPlayerID);

    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    PlayBuffer(SOUND_CLICK01);

    return CALLBACK_CONTINUE;
}

void CDuelResultMsgBox::SetIDs(wchar_t* pszWinnerID, wchar_t* pszLoserID)
{
    wcsncpy(m_szWinnerID, pszWinnerID, MAX_USERNAME_SIZE);
    m_szWinnerID[MAX_USERNAME_SIZE] = '\0';
    wcsncpy(m_szLoserID, pszLoserID, MAX_USERNAME_SIZE);
    m_szLoserID[MAX_USERNAME_SIZE] = '\0';
}

CCherryBlossomMsgBox::CCherryBlossomMsgBox()
{
    m_iMiddleCount = 8;
}

CCherryBlossomMsgBox::~CCherryBlossomMsgBox()
{
    Release();
}

bool CCherryBlossomMsgBox::Create(float fPriority)
{
    SetAddCallbackFunc();

    int x, y, width, height;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (m_iMiddleCount * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    SetButtonInfo();

    return true;
}

void CCherryBlossomMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();
}

bool CCherryBlossomMsgBox::Update()
{
    m_BtnWhiteCB.Update();
    m_BtnRedCB.Update();
    m_BtnGoldCB.Update();
    m_BtnExit.Update();

    return true;
}

bool CCherryBlossomMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

CALLBACK_RESULT CCherryBlossomMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner, const leaf::xstreambuf& xParam)
{
    auto* pMsgBox = dynamic_cast<CCherryBlossomMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnWhiteCB.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_CB_WHITE);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnRedCB.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_CB_RED);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnGoldCB.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_CB_GOLD);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnExit.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_CANCEL);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT CCherryBlossomMsgBox::WhiteCBBtnDown(class CNewUIMessageBoxBase* pOwner, const leaf::xstreambuf& xParam)
{
    //	g_pNewUISystem->Show(SEASON3B::INTERFACE_CHERRYBLOSSOM_WINDOW);
    //	g_pCherryBlossom->SetType(SEASON3B::CNewUICherryBlossom::CB_WHITE);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT CCherryBlossomMsgBox::RedCBBtnDown(class CNewUIMessageBoxBase* pOwner, const leaf::xstreambuf& xParam)
{
    //	g_pNewUISystem->Show(SEASON3B::INTERFACE_CHERRYBLOSSOM_WINDOW);
    //	g_pCherryBlossom->SetType(SEASON3B::CNewUICherryBlossom::CB_RED);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT CCherryBlossomMsgBox::GodCBBtnDown(class CNewUIMessageBoxBase* pOwner, const leaf::xstreambuf& xParam)
{
    //	g_pNewUISystem->Show(SEASON3B::INTERFACE_CHERRYBLOSSOM_WINDOW);
    //	g_pCherryBlossom->SetType(SEASON3B::CNewUICherryBlossom::CB_GOLD);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT CCherryBlossomMsgBox::ExitBtnDown(class CNewUIMessageBoxBase* pOwner, const leaf::xstreambuf& xParam)
{
    //	SocketClient->ToGameServer()->SendCraftingDialogCloseRequest();
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    return CALLBACK_CONTINUE;
}

void CCherryBlossomMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CCherryBlossomMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CCherryBlossomMsgBox::WhiteCBBtnDown, MSGBOX_EVENT_USER_CUSTOM_CB_WHITE);
    AddCallbackFunc(SEASON3B::CCherryBlossomMsgBox::RedCBBtnDown, MSGBOX_EVENT_USER_CUSTOM_CB_RED);
    AddCallbackFunc(SEASON3B::CCherryBlossomMsgBox::GodCBBtnDown, MSGBOX_EVENT_USER_CUSTOM_CB_GOLD);
    AddCallbackFunc(SEASON3B::CCherryBlossomMsgBox::ExitBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
}

void CCherryBlossomMsgBox::SetButtonInfo()
{
    float x, y, width, height;


    width        = MSGBOX_BTN_EMPTY_WIDTH + 20;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + 50;
    m_BtnWhiteCB.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                         CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnWhiteCB.SetText(I18N::Game::Lookup(2542));

    y = FrameRect().y + 100;
    m_BtnRedCB.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                       CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnRedCB.SetText(I18N::Game::Lookup(2543));

    y = FrameRect().y + 150;
    m_BtnGoldCB.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                        CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnGoldCB.SetText(I18N::Game::GoldenCherryBlossomsBranches);

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + GetSize().cy - (MSGBOX_BTN_EMPTY_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
    m_BtnExit.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                      CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    // Close
    m_BtnExit.SetText(I18N::Game::Close388);
}

void CCherryBlossomMsgBox::RenderFrame()
{
    float x, y, width, height;

    x = FrameRect().x;
    y = FrameRect().y + 2.f, width = GetSize().cx - MSGBOX_BACK_BLANK_WIDTH;
    height = GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP_TITLEBAR, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;
    for (int i = 0; i < m_iMiddleCount; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void CCherryBlossomMsgBox::RenderTexts()
{
    wchar_t title[256];

    MONSTER_SCRIPT* m = &MonsterScript[450];
    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 255, 0, 255);
    g_pRenderText->SetFont(g_hFontBold);
    mu_swprintf(title, L"%ls", m->Name);
    g_pRenderText->RenderText(FrameRect().x, FrameRect().y + 10, title, MSGBOX_WIDTH, 0, RT3_SORT_CENTER);

    wchar_t titleinfo[256];
    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 255, 0, 255);
    g_pRenderText->SetFont(g_hFontBold);
    mu_swprintf(titleinfo, L"%ls", I18N::Game::GoldenCherryBlossomsBranches);
    g_pRenderText->RenderText(FrameRect().x, FrameRect().y + 70, titleinfo, MSGBOX_WIDTH, 0, RT3_SORT_CENTER);
}

void CCherryBlossomMsgBox::RenderButtons()
{
    m_BtnWhiteCB.Render();
    m_BtnRedCB.Render();
    m_BtnGoldCB.Render();
    m_BtnExit.Render();
}
