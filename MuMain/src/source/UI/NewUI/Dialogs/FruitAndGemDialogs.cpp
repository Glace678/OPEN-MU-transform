// Purpose: Fruit And Gem Dialogs behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
#include "stdafx.h"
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


SEASON3B::CUseFruitCheckMsgBox::CUseFruitCheckMsgBox()
{
    ZeroMemory(&m_Item, sizeof(m_Item));
}

SEASON3B::CUseFruitCheckMsgBox::~CUseFruitCheckMsgBox()
{
    Release();
}

bool SEASON3B::CUseFruitCheckMsgBox::Create(float fPriority)
{
    int x, y, width, height;

    SetAddCallbackFunc();

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + MSGBOX_MIDDLE_HEIGHT + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    SetButtonInfo();

    if (g_pNewUI3DRenderMng)
    {
        g_pNewUI3DRenderMng->Add3DRenderObj(this);
    }

    ITEM* pItem = g_pMyInventory->GetStandbyItem();
    if (pItem == NULL)
    {
        return false;
    }

    Set3DItem(pItem);

    wchar_t strName[50] = {
        0,
    };
    if (pItem->Type == ITEM_FRUITS)
    {
        switch (pItem->Level)
        {
            case 0:
                mu_swprintf(strName, L"%ls", I18N::Game::ENG);
                break;
            case 1:
                mu_swprintf(strName, L"%ls", I18N::Game::STA);
                break;
            case 2:
                mu_swprintf(strName, L"%ls", I18N::Game::AGI);
                break;
            case 3:
                mu_swprintf(strName, L"%ls", I18N::Game::STR);
                break;
            case 4:
                mu_swprintf(strName, L"%ls", I18N::Game::Command);
                break;
        }
    }

    wchar_t strText[128] = {
        0,
    };
    mu_swprintf(strText, L"( %ls%ls )", strName, I18N::Game::Fruit);
    AddMsg(strText, RGBA(255, 255, 0, 255), MSGBOX_FONT_BOLD);
    AddMsg(I18N::Game::Choose, RGBA(255, 255, 0, 255), MSGBOX_FONT_BOLD);

    return true;
}

void SEASON3B::CUseFruitCheckMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();

    if (g_pNewUI3DRenderMng)
        g_pNewUI3DRenderMng->Remove3DRenderObj(this);

    auto vi = m_MsgDataList.begin();
    for (; vi != m_MsgDataList.end(); vi++)
    {
        SafeDelete(*vi);
    }
    m_MsgDataList.clear();
}

void SEASON3B::CUseFruitCheckMsgBox::AddMsg(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    auto* pMsg       = new MSGBOX_TEXTDATA;
    pMsg->strMsg     = strMsg;
    pMsg->dwColor    = dwColor;
    pMsg->byFontType = byFontType;
    m_MsgDataList.push_back(pMsg);
}

void SEASON3B::CUseFruitCheckMsgBox::Set3DItem(ITEM* pItem)
{
    if (pItem)
    {
        memcpy(&m_Item, pItem, sizeof(ITEM));
    }
}

bool SEASON3B::CUseFruitCheckMsgBox::Update()
{
    m_BtnAdd.Update();
    m_BtnMinus.Update();
    m_BtnCancel.Update();

    return true;
}

bool SEASON3B::CUseFruitCheckMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    RenderFrame();
    RenderTexts();
    RenderButtons();

    DisableAlphaBlend();
    return true;
}

void SEASON3B::CUseFruitCheckMsgBox::Render3D()
{
    float x, y, width, height;

    x      = FrameRect().x + 30;
    y      = FrameRect().y + 30;
    width  = MSGBOX_3DITEM_WIDTH;
    height = MSGBOX_3DITEM_HEIGHT;

    RenderItem3D(x, y, width, height, m_Item.Type, m_Item.Level, m_Item.ExcellentFlags, m_Item.AncientDiscriminator,
                 true);  // PickUp
}

bool SEASON3B::CUseFruitCheckMsgBox::IsVisible() const
{
    return true;
}

CALLBACK_RESULT SEASON3B::CUseFruitCheckMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                          const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CUseFruitCheckMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnAdd.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_USE_FRUIT_ADD);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnMinus.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_USE_FRUIT_MINUS);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnCancel.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_CANCEL);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CUseFruitCheckMsgBox::AddBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                           const leaf::xstreambuf&     xParam)
{
    BYTE byIndex = g_pMyInventory->GetStandbyItemIndex();
    SendManualRequestUse(byIndex, 0, true);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CUseFruitCheckMsgBox::MinusBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    BYTE byIndex = g_pMyInventory->GetStandbyItemIndex();
    SendManualRequestUse(byIndex, 0, false);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CUseFruitCheckMsgBox::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

void SEASON3B::CUseFruitCheckMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CUseFruitCheckMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CUseFruitCheckMsgBox::AddBtnDown, MSGBOX_EVENT_USER_CUSTOM_USE_FRUIT_ADD);
    AddCallbackFunc(SEASON3B::CUseFruitCheckMsgBox::MinusBtnDown, MSGBOX_EVENT_USER_CUSTOM_USE_FRUIT_MINUS);
    AddCallbackFunc(SEASON3B::CUseFruitCheckMsgBox::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
}

void SEASON3B::CUseFruitCheckMsgBox::SetButtonInfo()
{
    using namespace UI::Dialogs;
    const auto layout = MessageBoxLayoutSpec::Place(FrameRect(), ButtonPreset::Three);
    const auto place = [](CNewUIMessageBoxButton& b, DialogRect r, const wchar_t* label) {
        b.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, r.x, r.y, r.width, r.height,
                  CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
        b.SetText(label);
    };
    place(m_BtnAdd, layout.actions[0], I18N::Game::Create);
    place(m_BtnMinus, layout.actions[1], I18N::Game::Decrease);
    place(m_BtnCancel, layout.actions[2], I18N::Game::Cancel);
}

void SEASON3B::CUseFruitCheckMsgBox::RenderFrame()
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
    for (int i = 0; i < 1; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CUseFruitCheckMsgBox::RenderTexts()
{

    float x, y;

    x       = FrameRect().x + MSGBOX_TEXT_LEFT_BLANK_3DITEM;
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

        x = FrameRect().x + 60 + ((GetSize().cx - 60) / 2) - (TextExtentWidth / 2);
        g_pRenderText->RenderText((int)x, (int)y, (*vi)->strMsg.c_str());
        y += (TextExtentHeight + 4);
    }
}

void SEASON3B::CUseFruitCheckMsgBox::RenderButtons()
{
    m_BtnAdd.Render();
    m_BtnMinus.Render();
    m_BtnCancel.Render();
}

//////////////////////////////////////////////////////////////////////////

SEASON3B::CGemIntegrationMsgBox::CGemIntegrationMsgBox() {};

SEASON3B::CGemIntegrationMsgBox::~CGemIntegrationMsgBox()
{
    Release();
};

bool SEASON3B::CGemIntegrationMsgBox::Create(float fPriority)
{
    int x, y, width, height;

    SetAddCallbackFunc();

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (MIDDLE_COUNT * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    AddMsg(I18N::Game::JewelCombination, RGBA(255, 128, 0, 255), MSGBOX_FONT_BOLD);

    AddMsg(I18N::Game::YouCanCombineOrDissolve);
    AddMsg(I18N::Game::VariousJewels);

    SetButtonInfo();

    return true;
}

void SEASON3B::CGemIntegrationMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();

    auto vi = m_MsgDataList.begin();
    for (; vi != m_MsgDataList.end(); vi++)
    {
        SafeDelete(*vi);
    }
    m_MsgDataList.clear();
}

bool SEASON3B::CGemIntegrationMsgBox::Update()
{
    m_BtnUnity.Update();
    m_BtnDisjoint.Update();
    m_BtnCancel.Update();

    return true;
}

bool SEASON3B::CGemIntegrationMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

void SEASON3B::CGemIntegrationMsgBox::AddMsg(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    auto* pMsg       = new MSGBOX_TEXTDATA;
    pMsg->strMsg     = strMsg;
    pMsg->dwColor    = dwColor;
    pMsg->byFontType = byFontType;
    m_MsgDataList.push_back(pMsg);
}

void SEASON3B::CGemIntegrationMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CGemIntegrationMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CGemIntegrationMsgBox::UnityBtnDown, MSGBOX_EVENT_USER_CUSTOM_GEM_UNITY);
    AddCallbackFunc(SEASON3B::CGemIntegrationMsgBox::DisjointBtnDown, MSGBOX_EVENT_USER_CUSTOM_GEM_DISJOINT);
    AddCallbackFunc(SEASON3B::CGemIntegrationMsgBox::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
}

CALLBACK_RESULT SEASON3B::CGemIntegrationMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                           const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CGemIntegrationMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnUnity.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_GEM_UNITY);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnDisjoint.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_GEM_DISJOINT);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnCancel.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_CANCEL);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CGemIntegrationMsgBox::UnityBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    COMGEM::SetMode(COMGEM::ATTACH);

    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(CGemIntegrationUnityMsgBoxLayout));

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGemIntegrationMsgBox::DisjointBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                 const leaf::xstreambuf&     xParam)
{
    COMGEM::SetMode(COMGEM::DETACH);

    if (!COMGEM::FindWantedList())
    {
        g_pSystemLogBox->AddText(I18N::Game::CanTBeDismantled, SEASON3B::TYPE_ERROR_MESSAGE);
        return CALLBACK_BREAK;
    }

    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(CGemIntegrationDisjointMsgBoxLayout));

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGemIntegrationMsgBox::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                               const leaf::xstreambuf&     xParam)
{
    COMGEM::Exit();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

void SEASON3B::CGemIntegrationMsgBox::SetButtonInfo()
{
    float x, y, width, height;


    x      = UI::Dialogs::CenteredX(FrameRect(), MSGBOX_BTN_EMPTY_WIDTH);
    y      = FrameRect().y + BTN_TOP_BLANK;
    width  = MSGBOX_BTN_EMPTY_WIDTH;
    height = MSGBOX_BTN_EMPTY_HEIGHT;
    m_BtnUnity.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                       CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);

    m_BtnUnity.SetText(I18N::Game::JewelCombination);

    x = UI::Dialogs::CenteredX(FrameRect(), MSGBOX_BTN_EMPTY_WIDTH);
    y += BTN_GAP;
    m_BtnDisjoint.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                          CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);

    m_BtnDisjoint.SetText(I18N::Game::DismantleJewel);

    x       = UI::Dialogs::CenteredX(FrameRect(), MSGBOX_BTN_EMPTY_SMALL_WIDTH);
    y += BTN_GAP;
    width = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    m_BtnCancel.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                        CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnCancel.SetCancelAction();

    m_BtnCancel.SetText(I18N::Game::Close388);
}

void SEASON3B::CGemIntegrationMsgBox::RenderFrame()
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
    for (int i = 0; i < MIDDLE_COUNT; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CGemIntegrationMsgBox::RenderTexts()
{

    float x, y;

    x       = FrameRect().x;
    y       = FrameRect().y + (MSGBOX_TEXT_TOP_BLANK / 2);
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

        x = FrameRect().x + (GetSize().cx / 2) - (TextExtentWidth / 2);
        g_pRenderText->RenderText((int)x, (int)y, (*vi)->strMsg.c_str());
        y += (TextExtentHeight + 4);
    }
}

void SEASON3B::CGemIntegrationMsgBox::RenderButtons()
{
    m_BtnUnity.Render();
    m_BtnDisjoint.Render();
    m_BtnCancel.Render();
}

SEASON3B::CGemIntegrationUnityMsgBox::CGemIntegrationUnityMsgBox() {}

SEASON3B::CGemIntegrationUnityMsgBox::~CGemIntegrationUnityMsgBox()
{
    Release();
}

bool SEASON3B::CGemIntegrationUnityMsgBox::Create(float fPriority)
{
    int x, y, width, height;

    SetAddCallbackFunc();

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (MIDDLE_COUNT * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    AddMsg(I18N::Game::JewelCombination, RGBA(255, 128, 0, 255), MSGBOX_FONT_BOLD);
    SetText();
    SetButtonInfo();

    return true;
}

void SEASON3B::CGemIntegrationUnityMsgBox::SetText(void)
{
    m_MsgDataList.clear();
    if (COMGEM::m_cGemType == COMGEM::NOGEM)
    {
        AddMsg(I18N::Game::JewelCombination, RGBA(255, 128, 0, 255), MSGBOX_FONT_BOLD);
        AddMsg(I18N::Game::SelectAJewelToCombine);
    }
    else
    {
        AddMsg(I18N::Game::JewelCombination, RGBA(255, 128, 0, 255), MSGBOX_FONT_BOLD);
        AddMsg(I18N::Game::ChooseANumberButtonToCombine);
    }
}

void SEASON3B::CGemIntegrationUnityMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();

    auto vi = m_MsgDataList.begin();
    for (; vi != m_MsgDataList.end(); vi++)
    {
        SafeDelete(*vi);
    }
    m_MsgDataList.clear();
}

bool SEASON3B::CGemIntegrationUnityMsgBox::Update()
{
    int i;
    switch (COMGEM::m_cGemType)
    {
        case COMGEM::eNOGEM:
            for (i = 0; i < COMGEM::eGEMTYPE_END; i++)
                m_cJewelButton[i].Update();
            break;
        default:
            for (i = 0; i < COMGEM::eCOMTYPE_END; i++)
                m_cMixButton[i].Update();
            break;
    }
    m_BtnCancel.Update();

    return true;
}

bool SEASON3B::CGemIntegrationUnityMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    RenderFrame();

    RenderTexts();

    RenderButtons();

    DisableAlphaBlend();
    return true;
}

void SEASON3B::CGemIntegrationUnityMsgBox::AddMsg(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    auto* pMsg       = new MSGBOX_TEXTDATA;
    pMsg->strMsg     = strMsg;
    pMsg->dwColor    = dwColor;
    pMsg->byFontType = byFontType;
    m_MsgDataList.push_back(pMsg);
}

void SEASON3B::CGemIntegrationUnityMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CGemIntegrationUnityMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CGemIntegrationUnityMsgBox::BlessingBtnDown, MSGBOX_EVENT_USER_CUSTOM_GEM_UNITY_BLESSING);
    AddCallbackFunc(SEASON3B::CGemIntegrationUnityMsgBox::SoulBtnDown, MSGBOX_EVENT_USER_CUSTOM_GEM_UNITY_SOUL);
    AddCallbackFunc(SEASON3B::CGemIntegrationUnityMsgBox::TenBtnDown, MSGBOX_EVENT_USER_CUSTOM_GEM_UNITY_TEN);
    AddCallbackFunc(SEASON3B::CGemIntegrationUnityMsgBox::TwentyBtnDown, MSGBOX_EVENT_USER_CUSTOM_GEM_UNITY_TWENTY);
    AddCallbackFunc(SEASON3B::CGemIntegrationUnityMsgBox::ThirtyBtnDown, MSGBOX_EVENT_USER_CUSTOM_GEM_UNITY_THIRTY);
    AddCallbackFunc(SEASON3B::CGemIntegrationUnityMsgBox::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    AddCallbackFunc(SEASON3B::CGemIntegrationUnityMsgBox::SelectMixBtnDown, MSGBOX_EVENT_USER_CUSTOM_GEM_SELECTMIX);
}

void SEASON3B::CGemIntegrationUnityMsgBox::ResetWndSize(int _nType)
{
    int height;

    if (_nType)
    {
        m_nMiddleCount = 7;
    }
    else
    {
        m_nMiddleCount = MIDDLE_COUNT;
    }

    height = MSGBOX_TOP_HEIGHT + (m_nMiddleCount * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;
    SetSize(GetSize().cx, height);
    m_BtnCancel.SetPos(m_BtnCancel.GetPosX(), FrameRect().y + GetSize().cy - 50);
}

void SEASON3B::CGemIntegrationUnityMsgBox::SetButtonInfo()
{
    float x, y, width, height;


    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH + 20;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;

    int     nNum                            = 0;
    int     nBtnIndex[COMGEM::eGEMTYPE_END] = {1806, 1807, 3312, 3313, 3314, 2081, 3315, 3316, 3317, 3318};
    wchar_t szTemp[256]                     = {
        0,
    };
    CNewUIMessageBoxButton cButton;
    x = FrameRect().x;
    y = FrameRect().y + 50;
    for (int i = 0; i < (int)COMGEM::eGEMTYPE_END; i++)
    {
        cButton.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x + 20.0f + (i % 2) * (20 + width),
                        y + (height + 5.0f) * int(i / 2), width, height,
                        CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
        cButton.SetText(I18N::Game::Lookup(nBtnIndex[i]));
        m_cJewelButton.push_back(cButton);
    }

    for (int k = 0; k < (int)COMGEM::eCOMTYPE_END; k++)
    {
        cButton.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x + 50.0f, y + (height + 10.0f) * k,
                        MSGBOX_BTN_EMPTY_WIDTH + 20, height, CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
        // Localized combination count and Zen fee.
        const int fee = static_cast<int>(GameConfig::GetInstance().ScaleSoloPrice(500000 * (k + 1)));
        mu_swprintf(szTemp, I18N::Game::CombineDDZenIsRequired, 10 * (k + 1), fee);
        cButton.SetText(szTemp);
        m_cMixButton.push_back(cButton);
    }

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y += 15.0f + (height + 10.0f) * (int)COMGEM::eCOMTYPE_END;
    m_BtnCancel.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                        CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnCancel.SetCancelAction();
    m_BtnCancel.SetText(I18N::Game::Close388);

    ResetWndSize(0);
}

void SEASON3B::CGemIntegrationUnityMsgBox::RenderFrame()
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

    for (int i = 0; i < m_nMiddleCount; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CGemIntegrationUnityMsgBox::RenderTexts()
{

    float x, y;

    x       = FrameRect().x;
    y       = FrameRect().y + (MSGBOX_TEXT_TOP_BLANK / 2);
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

        x = FrameRect().x + (GetSize().cx / 2) - (TextExtentWidth / 2);
        g_pRenderText->RenderText((int)x, (int)y, (*vi)->strMsg.c_str());
        y += (TextExtentHeight + 4);
    }
}

void SEASON3B::CGemIntegrationUnityMsgBox::RenderButtons()
{
    int i;
    switch (COMGEM::m_cGemType)
    {
        case COMGEM::eNOGEM:
            for (i = 0; i < COMGEM::eGEMTYPE_END; i++)
                m_cJewelButton[i].Render();
            break;
        default:
            for (i = 0; i < COMGEM::eCOMTYPE_END; i++)
                m_cMixButton[i].Render();
            break;
    }
    m_BtnCancel.Render();
}

CALLBACK_RESULT SEASON3B::CGemIntegrationUnityMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                                const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CGemIntegrationUnityMsgBox*>(pOwner);
    if (pMsgBox)
    {
        int i;
        switch (COMGEM::m_cGemType)
        {
            case COMGEM::eNOGEM:
                for (i = 0; i < COMGEM::eGEMTYPE_END; i++)
                {
                    if (!pMsgBox->m_cJewelButton[i].IsMouseIn())
                        continue;
                    COMGEM::SetGem(i * 2);
                    pMsgBox->ResetWndSize(1);
                    //	SetText();
                    break;
                }
                break;
            default:
                for (i = 0; i < COMGEM::eCOMTYPE_END; i++)
                {
                    if (!pMsgBox->m_cMixButton[i].IsMouseIn())
                        continue;
                    COMGEM::m_cComType = COMGEM::GetJewelRequireCount(i);
                    pMsgBox->ResetWndSize(0);
                    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_GEM_SELECTMIX);
                    return CALLBACK_BREAK;
                }
                break;
        }

        if (pMsgBox->m_BtnCancel.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_CANCEL);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CGemIntegrationUnityMsgBox::BlessingBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                      const leaf::xstreambuf&     xParam)
{
    COMGEM::SetGem(COMGEM::CELE);

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CGemIntegrationUnityMsgBox::SoulBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                  const leaf::xstreambuf&     xParam)
{
    COMGEM::SetGem(COMGEM::SOUL);

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CGemIntegrationUnityMsgBox::SelectMixBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                       const leaf::xstreambuf&     xParam)
{
    if (!COMGEM::CheckInv())
    {
        return CALLBACK_BREAK;
    }

    SEASON3B::CNewUICommonMessageBox* pMsgBox = NULL;
    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGemIntegrationUnityCheckMsgBoxLayout), &pMsgBox);
    if (pMsgBox)
    {
        wchar_t strText[256] = {
            0,
        };
        mu_swprintf(strText, I18N::Game::Lookup(COMGEM::GetJewelIndex(COMGEM::m_cGemType, 0)), I18N::Game::JewelOfSoul,
                    COMGEM::m_cCount);
        pMsgBox->AddMsg(strText, CLRDW_YELLOW, MSGBOX_FONT_BOLD);

        mu_swprintf(strText, I18N::Game::CombinationCostDZen, COMGEM::m_iValue);
        pMsgBox->AddMsg(strText, CLRDW_YELLOW, MSGBOX_FONT_BOLD);
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGemIntegrationUnityMsgBox::TenBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                 const leaf::xstreambuf&     xParam)
{
    COMGEM::SetComType(COMGEM::FIRST);

    if (COMGEM::CheckInv())
    {
        SEASON3B::CNewUICommonMessageBox* pMsgBox = NULL;
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGemIntegrationUnityCheckMsgBoxLayout), &pMsgBox);
        if (pMsgBox)
        {
            wchar_t strText[256] = {
                0,
            };
            if (COMGEM::m_cGemType == COMGEM::CELE)
            {
                mu_swprintf(strText, I18N::Game::AreYouSureToCombineSXD, I18N::Game::JewelOfBless, COMGEM::m_cCount);
            }
            else if (COMGEM::m_cGemType == COMGEM::SOUL)
            {
                mu_swprintf(strText, I18N::Game::AreYouSureToCombineSXD, I18N::Game::JewelOfSoul, COMGEM::m_cCount);
            }
            pMsgBox->AddMsg(strText, RGBA(255, 255, 0, 255), MSGBOX_FONT_BOLD);
            mu_swprintf(strText, I18N::Game::CombinationCostDZen, COMGEM::m_iValue);
            pMsgBox->AddMsg(strText, RGBA(255, 255, 0, 255), MSGBOX_FONT_BOLD);
        }

        PlayBuffer(SOUND_CLICK01);
        g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    }
    else
    {
        auto* pMsgBox = dynamic_cast<CGemIntegrationUnityMsgBox*>(pOwner);
        if (pMsgBox)
        {
            pMsgBox->m_BtnTen.ClearEventState();
        }
        PlayBuffer(SOUND_CLICK01);
    }

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGemIntegrationUnityMsgBox::TwentyBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                    const leaf::xstreambuf&     xParam)
{
    COMGEM::SetComType(COMGEM::SECOND);

    if (COMGEM::CheckInv())
    {
        SEASON3B::CNewUICommonMessageBox* pMsgBox = NULL;
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGemIntegrationUnityCheckMsgBoxLayout), &pMsgBox);
        if (pMsgBox)
        {
            wchar_t strText[256] = {
                0,
            };
            if (COMGEM::m_cGemType == COMGEM::CELE)
            {
                mu_swprintf(strText, I18N::Game::AreYouSureToCombineSXD, I18N::Game::JewelOfBless, COMGEM::m_cCount);
            }
            else if (COMGEM::m_cGemType == COMGEM::SOUL)
            {
                mu_swprintf(strText, I18N::Game::AreYouSureToCombineSXD, I18N::Game::JewelOfSoul, COMGEM::m_cCount);
            }
            pMsgBox->AddMsg(strText, RGBA(255, 255, 0, 255), MSGBOX_FONT_BOLD);
            mu_swprintf(strText, I18N::Game::CombinationCostDZen, COMGEM::m_iValue);
            pMsgBox->AddMsg(strText, RGBA(255, 255, 0, 255), MSGBOX_FONT_BOLD);
        }

        PlayBuffer(SOUND_CLICK01);
        g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    }
    else
    {
        auto* pMsgBox = dynamic_cast<CGemIntegrationUnityMsgBox*>(pOwner);
        if (pMsgBox)
        {
            pMsgBox->m_BtnTwenty.ClearEventState();
        }
        PlayBuffer(SOUND_CLICK01);
    }

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGemIntegrationUnityMsgBox::ThirtyBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                    const leaf::xstreambuf&     xParam)
{
    COMGEM::SetComType(COMGEM::THIRD);

    if (COMGEM::CheckInv())
    {
        SEASON3B::CNewUICommonMessageBox* pMsgBox = NULL;
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGemIntegrationUnityCheckMsgBoxLayout), &pMsgBox);
        if (pMsgBox)
        {
            wchar_t strText[256] = {
                0,
            };
            if (COMGEM::m_cGemType == COMGEM::CELE)
            {
                mu_swprintf(strText, I18N::Game::AreYouSureToCombineSXD, I18N::Game::JewelOfBless, COMGEM::m_cCount);
            }
            else if (COMGEM::m_cGemType == COMGEM::SOUL)
            {
                mu_swprintf(strText, I18N::Game::AreYouSureToCombineSXD, I18N::Game::JewelOfSoul, COMGEM::m_cCount);
            }
            pMsgBox->AddMsg(strText, RGBA(255, 255, 0, 255), MSGBOX_FONT_BOLD);
            mu_swprintf(strText, I18N::Game::CombinationCostDZen, COMGEM::m_iValue);
            pMsgBox->AddMsg(strText, RGBA(255, 255, 0, 255), MSGBOX_FONT_BOLD);
        }

        PlayBuffer(SOUND_CLICK01);
        g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    }
    else
    {
        auto* pMsgBox = dynamic_cast<CGemIntegrationUnityMsgBox*>(pOwner);
        if (pMsgBox)
        {
            pMsgBox->m_BtnThirty.ClearEventState();
        }
        PlayBuffer(SOUND_CLICK01);
    }

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGemIntegrationUnityMsgBox::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                    const leaf::xstreambuf&     xParam)
{
    COMGEM::Exit();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}
