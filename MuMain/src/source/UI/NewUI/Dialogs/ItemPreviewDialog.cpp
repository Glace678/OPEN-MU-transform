// Purpose: Item Preview Dialog behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
// NewUICommonMessageBox.cpp: implementation of the NewUICommonMessageBox class.
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "UI/NewUI/Dialogs/DialogTextRows.h"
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


SEASON3B::CNewUI3DItemCommonMsgBox::CNewUI3DItemCommonMsgBox()
{
    ZeroMemory(&m_Item, sizeof(m_Item));
    m_iItemValue = 0;
}

SEASON3B::CNewUI3DItemCommonMsgBox::~CNewUI3DItemCommonMsgBox()
{
    Release();
}

DWORD SEASON3B::CNewUI3DItemCommonMsgBox::GetType()
{
    return m_dwType;
}

bool SEASON3B::CNewUI3DItemCommonMsgBox::Create(DWORD dwType, float fPriority)
{
    int x, y, width, height;

    m_dwType = dwType;

    SetAddCallbackFunc();

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + MSGBOX_MIDDLE_HEIGHT + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    SetButtonInfo();

    if (g_pNewUI3DRenderMng)
    {
        g_pNewUI3DRenderMng->Add3DRenderObj(this);
    }

    return true;
}

bool SEASON3B::CNewUI3DItemCommonMsgBox::Create(DWORD dwType, const type_string& strMsg, DWORD dwColor, BYTE byFontType,
                                                float fPriority)
{
    int x, y, width, height;

    m_dwType = dwType;
    SetAddCallbackFunc();

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + MSGBOX_MIDDLE_HEIGHT + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    SetButtonInfo();

    AddMsg(strMsg, dwColor, byFontType);

    if (g_pNewUI3DRenderMng)
        g_pNewUI3DRenderMng->Add3DRenderObj(this);

    return true;
}
void SEASON3B::CNewUI3DItemCommonMsgBox::Release()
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

void SEASON3B::CNewUI3DItemCommonMsgBox::Set3DItem(ITEM* pItem)
{
    if (pItem)
    {
        memcpy(&m_Item, pItem, sizeof(ITEM));
    }
}

void SEASON3B::CNewUI3DItemCommonMsgBox::SetItemValue(int iValue)
{
    m_iItemValue = iValue;
}

int SEASON3B::CNewUI3DItemCommonMsgBox::GetItemValue()
{
    return m_iItemValue;
}

void SEASON3B::CNewUI3DItemCommonMsgBox::AddMsg(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    int iOrigSize = m_MsgDataList.size();
    int iLine     = SeparateText(strMsg, dwColor, byFontType);
    int iSize     = m_MsgDataList.size();

    if (iSize > 3)
    {
        float height = GetSize().cy;

        if (iOrigSize < 3)
        {
            iLine = iLine + iOrigSize - 3;
        }

        height += (MSGBOX_MIDDLE_HEIGHT * iLine);
        ResizeCentered(GetSize().cx, height);
        SetButtonInfo();
    }
}

CALLBACK_RESULT SEASON3B::CNewUI3DItemCommonMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUI3DItemCommonMsgBox*>(pOwner);
    if (pMsgBox)
    {
        switch (pMsgBox->GetType())
        {
            case MSGBOX_COMMON_TYPE_OK:
                if (pMsgBox->m_BtnOk.IsMouseIn() == true)
                {
                    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_OK);
                    return CALLBACK_BREAK;
                }
                break;
            case MSGBOX_COMMON_TYPE_OKCANCEL:
                if (pMsgBox->m_BtnOk.IsMouseIn() == true)
                {
                    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_OK);
                    return CALLBACK_BREAK;
                }
                if (pMsgBox->m_BtnCancel.IsMouseIn() == true)
                {
                    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_CANCEL);
                    return CALLBACK_BREAK;
                }
                break;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CNewUI3DItemCommonMsgBox::Close(class CNewUIMessageBoxBase* pOwner,
                                                          const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CNewUI3DItemCommonMsgBox::Update()
{
    switch (m_dwType)
    {
        case MSGBOX_COMMON_TYPE_OK:
            m_BtnOk.Update();
            break;
        case MSGBOX_COMMON_TYPE_OKCANCEL:
            m_BtnOk.Update();
            m_BtnCancel.Update();
            break;
    }

    return true;
}

void SEASON3B::CNewUI3DItemCommonMsgBox::SetAddCallbackFunc()
{
    switch (m_dwType)
    {
        case MSGBOX_COMMON_TYPE_OK:
            AddCallbackFunc(SEASON3B::CNewUI3DItemCommonMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
            AddCallbackFunc(SEASON3B::CNewUI3DItemCommonMsgBox::Close, MSGBOX_EVENT_USER_COMMON_OK);
            AddCallbackFunc(SEASON3B::CNewUI3DItemCommonMsgBox::Close, MSGBOX_EVENT_PRESSKEY_ESC);
            //AddCallbackFunc(SEASON3B::CNewUICommonMessageBox::Close, MSGBOX_EVENT_PRESSKEY_RETURN);
            break;
        case MSGBOX_COMMON_TYPE_OKCANCEL:
            AddCallbackFunc(SEASON3B::CNewUI3DItemCommonMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
            AddCallbackFunc(SEASON3B::CNewUI3DItemCommonMsgBox::Close, MSGBOX_EVENT_USER_COMMON_OK);
            AddCallbackFunc(SEASON3B::CNewUI3DItemCommonMsgBox::Close, MSGBOX_EVENT_USER_COMMON_CANCEL);
            //AddCallbackFunc(SEASON3B::CNewUICommonMessageBox::Close, MSGBOX_EVENT_PRESSKEY_ESC);
            //AddCallbackFunc(SEASON3B::CNewUICommonMessageBox::Close, MSGBOX_EVENT_PRESSKEY_RETURN);
            break;
    }
}

int SEASON3B::CNewUI3DItemCommonMsgBox::SeparateText(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    return UI::Dialogs::AppendDialogRows(m_MsgDataList, strMsg, MSGBOX_TEXT_MAXWIDTH_3DITEM,
                                         dwColor, byFontType, false);
}

void SEASON3B::CNewUI3DItemCommonMsgBox::SetButtonInfo()
{
    using namespace UI::Dialogs;
    const auto preset = m_dwType == MSGBOX_COMMON_TYPE_OK ? ButtonPreset::Ok : ButtonPreset::OkCancel;
    const auto layout = MessageBoxLayoutSpec::Place(FrameRect(), preset);
    const auto set = [](CNewUIMessageBoxButton& button, DWORD tex, DialogRect rect) {
        button.SetInfo(tex, rect.x, rect.y, rect.width, rect.height, CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_OK);
    };
    set(m_BtnOk, CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_OK, layout.actions[0]);
    if (layout.count > 1)
        set(m_BtnCancel, CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_CANCEL, layout.actions[1]);
}

void SEASON3B::CNewUI3DItemCommonMsgBox::AddButtonBlank(int iAddLine)
{
    switch (m_dwType)
    {
        case MSGBOX_COMMON_TYPE_OK:
            m_BtnOk.AddBlank(iAddLine * MSGBOX_MIDDLE_HEIGHT);
            break;
        case MSGBOX_COMMON_TYPE_OKCANCEL:
            m_BtnOk.AddBlank(iAddLine * MSGBOX_MIDDLE_HEIGHT);
            m_BtnCancel.AddBlank(iAddLine * MSGBOX_MIDDLE_HEIGHT);
            break;
    }
}

bool SEASON3B::CNewUI3DItemCommonMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

void SEASON3B::CNewUI3DItemCommonMsgBox::Render3D()
{
    float x, y, width, height;

    x      = FrameRect().x + 30;
    y      = FrameRect().y + 30;
    width  = MSGBOX_3DITEM_WIDTH;
    height = MSGBOX_3DITEM_HEIGHT;

    RenderItem3D(x, y, width, height, m_Item.Type, m_Item.Level, m_Item.ExcellentFlags, m_Item.AncientDiscriminator,
                 true);  // PickUp
}

bool SEASON3B::CNewUI3DItemCommonMsgBox::IsVisible() const
{
    return true;
}

void SEASON3B::CNewUI3DItemCommonMsgBox::RenderFrame()
{
    RenderStandardMessageFrame(FrameRect());
}

void SEASON3B::CNewUI3DItemCommonMsgBox::RenderTexts()
{
    float x, y;

    x       = FrameRect().x + MSGBOX_TEXT_LEFT_BLANK_3DITEM;
    y       = UI::Dialogs::MessageBoxLayoutSpec::Place(FrameRect(), UI::Dialogs::ButtonPreset::Ok).text.y;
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

void SEASON3B::CNewUI3DItemCommonMsgBox::RenderButtons()
{
    switch (m_dwType)
    {
        case MSGBOX_COMMON_TYPE_OK:
            m_BtnOk.Render();
            break;
        case MSGBOX_COMMON_TYPE_OKCANCEL:
            m_BtnOk.Render();
            m_BtnCancel.Render();
            break;
    }
}
