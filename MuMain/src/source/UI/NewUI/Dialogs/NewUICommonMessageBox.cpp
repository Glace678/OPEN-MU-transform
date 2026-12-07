// Purpose: New UI Common Message Box behavior and layout.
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


SEASON3B::CNewUICommonMessageBox::CNewUICommonMessageBox() {}

SEASON3B::CNewUICommonMessageBox::~CNewUICommonMessageBox()
{
    auto vi = m_MsgDataList.begin();
    for (; vi != m_MsgDataList.end(); vi++)
    {
        SafeDelete(*vi);
    }
    m_MsgDataList.clear();
}

DWORD SEASON3B::CNewUICommonMessageBox::GetType()
{
    return m_dwType;
}

bool SEASON3B::CNewUICommonMessageBox::Create(DWORD dwType, float fPriority)
{
    m_dwType = dwType;

    SetAddCallbackFunc();

    const int width  = MSGBOX_WIDTH;
    const int height = MSGBOX_TOP_HEIGHT + MSGBOX_BOTTOM_HEIGHT;

    if (!CNewUIMessageBoxBase::CreateCentered(width, height, fPriority))
        return false;

    SetButtonInfo();

    return true;
}

bool SEASON3B::CNewUICommonMessageBox::Create(DWORD dwType, const type_string& strMsg, DWORD dwColor, BYTE byFontType,
                                              float fPriority)
{
    int x, y, width, height;

    m_dwType = dwType;

    SetAddCallbackFunc();

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    SetButtonInfo();

    AddMsg(strMsg, dwColor, byFontType);

    return true;
}

void SEASON3B::CNewUICommonMessageBox::SetPos(int x, int y)
{
    CNewUIMessageBoxBase::SetPos(x, y);
    SetButtonInfo();
}

void SEASON3B::CNewUICommonMessageBox::SetAddCallbackFunc()
{
    switch (m_dwType)
    {
        case MSGBOX_COMMON_TYPE_OK:
            AddCallbackFunc(SEASON3B::CNewUICommonMessageBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
            AddCallbackFunc(SEASON3B::CNewUICommonMessageBox::Close, MSGBOX_EVENT_USER_COMMON_OK);
            AddCallbackFunc(SEASON3B::CNewUICommonMessageBox::Close, MSGBOX_EVENT_PRESSKEY_ESC);
            //AddCallbackFunc(SEASON3B::CNewUICommonMessageBox::Close, MSGBOX_EVENT_PRESSKEY_RETURN);
            break;
        case MSGBOX_COMMON_TYPE_OKCANCEL:
            AddCallbackFunc(SEASON3B::CNewUICommonMessageBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
            AddCallbackFunc(SEASON3B::CNewUICommonMessageBox::Close, MSGBOX_EVENT_USER_COMMON_OK);
            AddCallbackFunc(SEASON3B::CNewUICommonMessageBox::Close, MSGBOX_EVENT_USER_COMMON_CANCEL);
            //AddCallbackFunc(SEASON3B::CNewUICommonMessageBox::Close, MSGBOX_EVENT_PRESSKEY_ESC);
            //AddCallbackFunc(SEASON3B::CNewUICommonMessageBox::Close, MSGBOX_EVENT_PRESSKEY_RETURN);
            break;
    }
}

void SEASON3B::CNewUICommonMessageBox::SetButtonInfo()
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

void SEASON3B::CNewUICommonMessageBox::AddButtonBlank(int iAddLine)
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

void SEASON3B::CNewUICommonMessageBox::AddButtonBlank(int iAddLine, int _iImgSize)
{
    switch (m_dwType)
    {
        case MSGBOX_COMMON_TYPE_OK:
            m_BtnOk.AddBlank(iAddLine * _iImgSize);
            break;
        case MSGBOX_COMMON_TYPE_OKCANCEL:
            m_BtnOk.AddBlank(iAddLine * _iImgSize);
            m_BtnCancel.AddBlank(iAddLine * _iImgSize);
            break;
    }
}

void SEASON3B::CNewUICommonMessageBox::AddMsg(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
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
        ResizeCentered(GetSize().cx, height);
        SetButtonInfo();
    }
}

int SEASON3B::CNewUICommonMessageBox::SeparateText(const type_string& strMsg, DWORD dwColor, BYTE byFontType,
                                                   int _TextSize)
{
    return UI::Dialogs::AppendDialogRows(m_MsgDataList, strMsg, _TextSize, dwColor, byFontType, true);
}

bool SEASON3B::CNewUICommonMessageBox::Update()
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

bool SEASON3B::CNewUICommonMessageBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

void SEASON3B::RenderStandardMessageFrame(UI::Dialogs::DialogRect frame)
{
    using Skin = CNewUIMessageBoxMng;
    RenderImage(Skin::IMAGE_MSGBOX_BACK, frame.x, frame.y + 2, frame.width - MSGBOX_BACK_BLANK_WIDTH,
                frame.height - MSGBOX_BACK_BLANK_HEIGHT);
    RenderImage(Skin::IMAGE_MSGBOX_TOP, frame.x, frame.y, frame.width, MSGBOX_TOP_HEIGHT);
    const float bottom = frame.y + frame.height - MSGBOX_BOTTOM_HEIGHT;
    for (float y = frame.y + MSGBOX_TOP_HEIGHT; y < bottom; y += MSGBOX_MIDDLE_HEIGHT)
        RenderImage(Skin::IMAGE_MSGBOX_MIDDLE, frame.x, y, frame.width, std::min(MSGBOX_MIDDLE_HEIGHT, bottom - y));
    RenderImage(Skin::IMAGE_MSGBOX_BOTTOM, frame.x, bottom, frame.width, MSGBOX_BOTTOM_HEIGHT);
}

void SEASON3B::CNewUICommonMessageBox::RenderFrame()
{
    RenderStandardMessageFrame(FrameRect());
}

void SEASON3B::CNewUICommonMessageBox::RenderTexts()
{
    float x, y;

    x       = FrameRect().x;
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

        x = FrameRect().x + (MSGBOX_WIDTH / 2) - (TextExtentWidth / 2);
        g_pRenderText->RenderText((int)x, (int)y, (*vi)->strMsg.c_str());
        y += (TextExtentHeight + 4);
    }
}

void SEASON3B::CNewUICommonMessageBox::RenderButtons()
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

void SEASON3B::CNewUICommonMessageBox::LockOkButton()
{
    m_BtnOk.SetEnable(false);
}

CALLBACK_RESULT SEASON3B::CNewUICommonMessageBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                            const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUICommonMessageBox*>(pOwner);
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

CALLBACK_RESULT SEASON3B::CNewUICommonMessageBox::Close(class CNewUIMessageBoxBase* pOwner,
                                                        const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}
