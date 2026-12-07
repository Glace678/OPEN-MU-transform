// Purpose: New UI Custom Message Box behavior and layout.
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


SEASON3B::CNewUITextInputMsgBox::CNewUITextInputMsgBox()
{
    m_pInputBox = NULL;
}

SEASON3B::CNewUITextInputMsgBox::~CNewUITextInputMsgBox()
{
    Release();
}

bool SEASON3B::CNewUITextInputMsgBox::Create(DWORD dwMsgBoxType, DWORD dwInputType, int iInputBoxWidth,
                                             int iInputBoxHeight, int iTextLimit, bool bIsPassword)
{
    m_dwMsgBoxType = dwMsgBoxType;
    m_dwInputType  = dwInputType;

    AddCallbackFunc(SEASON3B::CNewUITextInputMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);

    int x, y, width, height;

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + MSGBOX_MIDDLE_HEIGHT + MSGBOX_BOTTOM_HEIGHT;
    if (CNewUIMessageBoxBase::CreateCentered(width, height) == false)
    {
        return false;
    }

    m_pInputBox = new CUITextInputBox;

    if (m_pInputBox)
    {
        m_pInputBox->Init(g_hWnd, iInputBoxWidth, iInputBoxHeight, iTextLimit, bIsPassword);
        const auto layout = UI::Dialogs::MessageBoxLayoutSpec::Place(
            FrameRect(), UI::Dialogs::ButtonPreset::TextInput, iInputBoxWidth, iInputBoxHeight);
        x = static_cast<int>(layout.input.x);
        y = static_cast<int>(layout.input.y);
        m_pInputBox->SetPosition(x, y);
        m_pInputBox->SetTextColor(255, 255, 230, 210);
        m_pInputBox->SetBackColor(255, 0, 0, 0);
        m_pInputBox->SetFont(g_hFont);
        m_pInputBox->SetState(UISTATE_NORMAL);
        m_pInputBox->GiveFocus();
    }

    SetButtonInfo();

    return true;
}

void SEASON3B::CNewUITextInputMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();

    auto vi = m_MsgTextList.begin();
    for (; vi != m_MsgTextList.end(); vi++)
    {
        SafeDelete(*vi);
    }
    m_MsgTextList.clear();

    SafeDelete(m_pInputBox);

    g_MessageBox->SetRelatedWnd(g_hWnd);
    SetFocus(g_hWnd);
}

void SEASON3B::CNewUITextInputMsgBox::SetButtonInfo()
{
    using namespace UI::Dialogs;
    const auto preset = m_dwMsgBoxType == MSGBOX_COMMON_TYPE_OK ? ButtonPreset::Ok : ButtonPreset::OkCancel;
    const int width = m_pInputBox ? m_pInputBox->GetWidth() : 0;
    const int height = m_pInputBox ? m_pInputBox->GetHeight() : 0;
    const auto layout = MessageBoxLayoutSpec::Place(FrameRect(), preset, width, height);
    if (m_pInputBox)
        m_pInputBox->SetPosition(layout.input.x, layout.input.y);
    const auto set = [](CNewUIMessageBoxButton& button, DWORD tex, DialogRect rect) {
        button.SetInfo(tex, rect.x, rect.y, rect.width, rect.height, CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_OK);
    };
    set(m_BtnOk, CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_OK, layout.actions[0]);
    if (layout.count > 1)
        set(m_BtnCancel, CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_CANCEL, layout.actions[1]);
}

CALLBACK_RESULT SEASON3B::CNewUITextInputMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                           const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUITextInputMsgBox*>(pOwner);
    if (pMsgBox && pMsgBox->CanFocusField() && pMsgBox->InputBounds().Contains(MouseX, MouseY))
    {
        pMsgBox->m_pInputBox->GiveFocus();
        return CALLBACK_BREAK;
    }
    if (pMsgBox)
    {
        switch (pMsgBox->GetMsgBoxType())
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

void SEASON3B::CNewUITextInputMsgBox::AddMsg(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    int iOrigSize = m_MsgTextList.size();
    int iLine     = SeparateText(strMsg, dwColor, byFontType);
    int iSize     = m_MsgTextList.size();

    if (iSize > 1)
    {
        float height = GetSize().cy;

        if (iOrigSize < 1)
        {
            iLine = iLine + iOrigSize - 1;
        }

        height += (MSGBOX_MIDDLE_HEIGHT * iLine);
        ResizeCentered(GetSize().cx, height);
        SetButtonInfo();
    }
}

void SEASON3B::CNewUITextInputMsgBox::AddButtonBlank(int iAddLine)
{
    switch (m_dwMsgBoxType)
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

int SEASON3B::CNewUITextInputMsgBox::SeparateText(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    return UI::Dialogs::AppendDialogRows(m_MsgTextList, strMsg, MSGBOX_TEXT_MAXWIDTH, dwColor, byFontType, false);
}

DWORD SEASON3B::CNewUITextInputMsgBox::GetMsgBoxType()
{
    return m_dwMsgBoxType;
}

bool SEASON3B::CNewUITextInputMsgBox::Update()
{
    switch (m_dwMsgBoxType)
    {
        case MSGBOX_COMMON_TYPE_OK:
            m_BtnOk.Update();
            break;
        case MSGBOX_COMMON_TYPE_OKCANCEL:
            m_BtnOk.Update();
            m_BtnCancel.Update();
            break;
    }

    if (m_pInputBox)
    {
        m_pInputBox->DoAction();

        if (m_pInputBox->HaveFocus() && g_MessageBox->GetRelatedWnd() != m_pInputBox->GetHandle())
        {
            g_MessageBox->SetRelatedWnd(m_pInputBox->GetHandle());
        }
        if (false == m_pInputBox->HaveFocus() && g_MessageBox->GetRelatedWnd() != g_hWnd)
        {
            g_MessageBox->SetRelatedWnd(g_hWnd);
        }
    }

    return true;
}

UI::Dialogs::DialogRect SEASON3B::CNewUITextInputMsgBox::InputBounds() const
{
    if (!m_pInputBox)
        return {};
    return {float(m_pInputBox->GetPosition_x()), float(m_pInputBox->GetPosition_y()),
            float(m_pInputBox->GetWidth()), float(m_pInputBox->GetHeight())};
}

bool SEASON3B::CNewUITextInputMsgBox::CanFocusField() const
{
    return m_pInputBox && !m_pInputBox->IsLocked() && m_pInputBox->GetState() != UISTATE_DISABLE &&
           m_pInputBox->GetState() != UISTATE_HIDE;
}

bool SEASON3B::CNewUITextInputMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.f, 1.f, 1.f, 1.f);
    RenderStandardMessageFrame(FrameRect());
    RenderTexts();

    if (m_pInputBox)
    {
        m_pInputBox->Render();
        if (CanFocusField())
            g_MessageBox->RegisterDrawnControl(InputBounds(), true);
    }

    RenderButtons();

    DisableAlphaBlend();
    return true;
}

void SEASON3B::CNewUITextInputMsgBox::RenderTexts()
{

    float x, y;
    x       = FrameRect().x;
    y       = UI::Dialogs::MessageBoxLayoutSpec::Place(FrameRect(), UI::Dialogs::ButtonPreset::Ok).text.y;
    auto vi = m_MsgTextList.begin();
    for (; vi != m_MsgTextList.end(); vi++)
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

void SEASON3B::CNewUITextInputMsgBox::RenderButtons()
{
    switch (m_dwMsgBoxType)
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

void SEASON3B::CNewUITextInputMsgBox::GetInputBoxText(wchar_t* strText)
{
    if (m_pInputBox)
    {
        m_pInputBox->GetText(strText);
    }
}

void SEASON3B::CNewUITextInputMsgBox::SetInputBoxOption(int iOption)
{
    if (m_pInputBox)
    {
        m_pInputBox->SetOption(iOption);
    }
}

void SEASON3B::CNewUITextInputMsgBox::SetInputBoxPosition(int x, int y)
{
    if (m_pInputBox)
    {
        m_pInputBox->SetPosition(x, y);
    }
}

void SEASON3B::CNewUITextInputMsgBox::SetInputBoxSize(int width, int height)
{
    if (m_pInputBox)
    {
        m_pInputBox->SetSize(width, height);
        SetButtonInfo();
    }
}

void SEASON3B::CNewUIKeyPadButton::Render()
{
    PublishDrawnBounds();
    if (GetEventState() == EVENT_BTN_HOVER)
    {
        RenderImage(BITMAP_INVENTORY + 17, GetPosX(), GetPosY(), GetWidth(), GetHeight());
    }
    else if (GetEventState() == EVENT_BTN_DOWN)
    {
        RenderImage(BITMAP_INVENTORY + 18, GetPosX(), GetPosY(), GetWidth(), GetHeight());
    }
    else
    {
        glColor3f(0.80f, 0.80f, 0.80f);
        RenderImage(BITMAP_INVENTORY + 17, GetPosX(), GetPosY(), GetWidth(), GetHeight());
        glColor3f(1.f, 1.f, 1.f);
    }
}

void SEASON3B::CNewUIDeleteKeyPadButton::Render()
{
    PublishDrawnBounds();
    if (GetEventState() == EVENT_BTN_HOVER)
    {
        RenderImage(BITMAP_INTERFACE + 25, GetPosX(), GetPosY(), GetWidth(), GetHeight());
    }
    else if (GetEventState() == EVENT_BTN_DOWN)
    {
        RenderImage(BITMAP_INTERFACE + 26, GetPosX(), GetPosY(), GetWidth(), GetHeight());
    }
    else
    {
        RenderImage(BITMAP_INTERFACE + 24, GetPosX(), GetPosY(), GetWidth(), GetHeight());
    }
}

//////////////////////////////////////////////////////////////////////////

SEASON3B::CNewUIKeyPadMsgBox::CNewUIKeyPadMsgBox()
{
    ClearInput();

    ZeroMemory(m_strCheckKeyPadInput, sizeof(m_strCheckKeyPadInput));

    m_iInputLimit = 0;
}

SEASON3B::CNewUIKeyPadMsgBox::~CNewUIKeyPadMsgBox() {}

bool SEASON3B::CNewUIKeyPadMsgBox::Create(DWORD dwType, int iInputLimit)
{
    const int maxLimit =
        static_cast<int>((std::min)(_countof(m_strKeyPadInput), _countof(m_strCheckKeyPadInput)) - 1);
    m_iInputLimit = (std::max)(0, (std::min)(iInputLimit, maxLimit));

    AddCallbackFunc(SEASON3B::CNewUIKeyPadMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CNewUIKeyPadMsgBox::KeyPadBtnDown, MSGBOX_EVENT_USER_CUSTOM_KEYPAD_INPUT);
    AddCallbackFunc(SEASON3B::CNewUIKeyPadMsgBox::DeleteBtnDown, MSGBOX_EVENT_USER_CUSTOM_KEYPAD_DELETE);

    int x, y, width, height;

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + MSGBOX_MIDDLE_HEIGHT * MSGBOX_MIDDLE_FRAME_NUM + MSGBOX_BOTTOM_HEIGHT;
    if (CNewUIMessageBoxBase::CreateCentered(width, height) == false)
    {
        return false;
    }

    m_dwType = dwType;

    for (int i = 0; i < MAX_KEYPADINPUT; ++i)
    {
        m_iKeyPadMapping[i] = i;
    }

    for (int i = 0; i < 20; ++i)
    {
        int iFirst  = rand() % 10;
        int iSecond = rand() % 10;
        if (iFirst != iSecond)
        {
            swaps(m_iKeyPadMapping[iFirst], m_iKeyPadMapping[iSecond]);
        }
    }

    ZeroMemory(m_strKeyPadInput, sizeof(m_strKeyPadInput));

    SetButtonInfo();

    return true;
}

void SEASON3B::CNewUIKeyPadMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();

    auto vi = m_MsgTextList.begin();
    for (; vi != m_MsgTextList.end(); vi++)
    {
        SafeDelete(*vi);
    }
    m_MsgTextList.clear();
}

CALLBACK_RESULT SEASON3B::CNewUIKeyPadMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                        const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUIKeyPadMsgBox*>(pOwner);
    if (pMsgBox)
    {
        for (int i = 0; i < MAX_KEYPADINPUT; ++i)
        {
            if (pMsgBox->m_BtnKeyPad[i].IsMouseIn() == true)
            {
                leaf::xstreambuf buf;
                int              iKeyPadInputNumber = 0;
                iKeyPadInputNumber                  = pMsgBox->m_iKeyPadMapping[i];
                buf << iKeyPadInputNumber;
                g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_KEYPAD_INPUT, buf);
                return CALLBACK_BREAK;
            }
        }

        if (pMsgBox->m_BtnDeleteKeyPad.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_KEYPAD_DELETE);
            return CALLBACK_BREAK;
        }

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
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CNewUIKeyPadMsgBox::KeyPadBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                            const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUIKeyPadMsgBox*>(pOwner);

    if (pMsgBox)
    {
        if (pMsgBox->GetInputSize() < pMsgBox->GetInputLimit())
        {
            int* pInputNumber = (int*)xParam.data();
            pMsgBox->KeyPadInput(*pInputNumber);
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CNewUIKeyPadMsgBox::DeleteBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                            const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUIKeyPadMsgBox*>(pOwner);

    if (pMsgBox)
    {
        pMsgBox->DeleteKeyPadInput();
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CNewUIKeyPadMsgBox::Close(class CNewUIMessageBoxBase* pOwner, const leaf::xstreambuf& xParam)
{
    return CALLBACK_CONTINUE;
}

void SEASON3B::CNewUIKeyPadMsgBox::AddMsg(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    auto* pMsg       = new MSGBOX_TEXTDATA;
    pMsg->strMsg     = strMsg;
    pMsg->dwColor    = dwColor;
    pMsg->byFontType = byFontType;
    m_MsgTextList.push_back(pMsg);
}

int SEASON3B::CNewUIKeyPadMsgBox::GetInputLimit()
{
    return m_iInputLimit;
}

int SEASON3B::CNewUIKeyPadMsgBox::GetInputSize()
{
    return wcslen(m_strKeyPadInput);
}

void SEASON3B::CNewUIKeyPadMsgBox::ClearInput()
{
    ZeroMemory(m_strKeyPadInput, sizeof(m_strKeyPadInput));
}

const wchar_t* SEASON3B::CNewUIKeyPadMsgBox::GetInputText()
{
    return m_strKeyPadInput;
}

void SEASON3B::CNewUIKeyPadMsgBox::SetCheckInputText(const wchar_t* strInput)
{
    ZeroMemory(m_strCheckKeyPadInput, sizeof(m_strCheckKeyPadInput));
    if (strInput != nullptr && m_iInputLimit > 0)
    {
        const size_t limit =
            (std::min)(static_cast<size_t>(m_iInputLimit), _countof(m_strCheckKeyPadInput) - 1);
        wcsncpy_s(m_strCheckKeyPadInput, _countof(m_strCheckKeyPadInput), strInput, limit);
    }
}

bool SEASON3B::CNewUIKeyPadMsgBox::IsCheckInput()
{
    if (m_iInputLimit <= 0)
    {
        return false;
    }
    const size_t limit =
        (std::min)(static_cast<size_t>(m_iInputLimit), _countof(m_strCheckKeyPadInput) - 1);
    return (GetInputSize() == static_cast<int>(limit)) &&
           (0 == wcsncmp(m_strCheckKeyPadInput, m_strKeyPadInput, limit));
}

void SEASON3B::CNewUIKeyPadMsgBox::SetStoragePassword(WORD wPassword)
{
    m_wStoragePassword = wPassword;
}

WORD SEASON3B::CNewUIKeyPadMsgBox::GetStoragePassword()
{
    return m_wStoragePassword;
}

bool SEASON3B::CNewUIKeyPadMsgBox::IsAllSameNumber()
{
    const int limit = (std::min)(m_iInputLimit, static_cast<int>(_countof(m_strKeyPadInput) - 1));
    for (int i = 0; i < limit - 1; ++i)
    {
        if (m_strKeyPadInput[i] != m_strKeyPadInput[i + 1])
        {
            return false;
        }
    }

    return true;
}

void SEASON3B::CNewUIKeyPadMsgBox::KeyPadInput(int iInput)
{
    wchar_t strInput[16] = {
        0,
    };
    swprintf_s(strInput, _countof(strInput), L"%d", iInput);
    wcsncat_s(m_strKeyPadInput, _countof(m_strKeyPadInput), strInput, _TRUNCATE);
}

void SEASON3B::CNewUIKeyPadMsgBox::DeleteKeyPadInput()
{
    int iSize = wcslen(m_strKeyPadInput);
    if (iSize > 0)
    {
        m_strKeyPadInput[iSize - 1] = '\0';
    }
}

void SEASON3B::CNewUIKeyPadMsgBox::SetButtonInfo()
{
    int x, y, width, height;

    width  = KEYPAD_WIDTH;
    height = KEYPAD_HEIGHT;
    x      = FrameRect().x + (GetSize().cx / 2) - ((width + 5) * 5) / 2;
    y      = FrameRect().y + 80;
    for (int i = 0; i < MAX_KEYPADINPUT; ++i)
    {
        int xPos = i % 5;
        int yPos = i / 5;

#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
        m_BtnKeyPad[i].SetInfo(0, x + ((width + 5) * xPos), y + ((height + 5) * yPos), width, height,
                               CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_OK);
#else   // KJH_ADD_INGAMESHOP_UI_SYSTEM
        m_BtnKeyPad[i].SetInfo(0, x + ((width + 5) * xPos), y + ((height + 5) * yPos), width, height);
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM
    }

    y += (height + 5) * 2;

#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnDeleteKeyPad.SetInfo(0, x, y, width, height, CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_OK);
#else   // KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnDeleteKeyPad.SetInfo(0, x, y, width, height);
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM

    width  = MSGBOX_BTN_WIDTH;
    height = MSGBOX_BTN_HEIGHT;
    x      = FrameRect().x + (((GetSize().cx / 2) - width) / 2);
    y      = FrameRect().y + GetSize().cy - (height + MSGBOX_BTN_BOTTOM_BLANK);
#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnOk.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_OK, x, y, width, height,
                    CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_OK);
#else   // KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnOk.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_OK, x, y, width, height);
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM

    width  = MSGBOX_BTN_WIDTH;
    height = MSGBOX_BTN_HEIGHT;
    x      = FrameRect().x + (GetSize().cx / 2) + (((GetSize().cx / 2) - width) / 2);
    y      = FrameRect().y + GetSize().cy - (height + MSGBOX_BTN_BOTTOM_BLANK);
#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnCancel.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_CANCEL, x, y, width, height,
                        CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_OK);
#else   // KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnCancel.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_CANCEL, x, y, width, height);
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM
}

bool SEASON3B::CNewUIKeyPadMsgBox::Update()
{
    for (int i = 0; i < MAX_KEYPADINPUT; ++i)
    {
        m_BtnKeyPad[i].Update();
    }

    m_BtnDeleteKeyPad.Update();

    m_BtnOk.Update();

    m_BtnCancel.Update();

    return true;
}

bool SEASON3B::CNewUIKeyPadMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    RenderFrame();
    RenderTexts();
    RenderKeyPadInput();
    RenderButtons();

    DisableAlphaBlend();
    return true;
}

void SEASON3B::CNewUIKeyPadMsgBox::RenderFrame()
{
    float x, y, width, height;

    x = FrameRect().x;
    y = FrameRect().y + 2.f, width = GetSize().cx - MSGBOX_BACK_BLANK_WIDTH;
    height = GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = FrameRect().width;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;
    for (int i = 0; i < MSGBOX_MIDDLE_FRAME_NUM; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CNewUIKeyPadMsgBox::RenderKeyPadInput()
{
    float x, y, width, height;
    glColor3f(0.3f, 0.3f, 0.3f);
    width  = 10.f * m_iInputLimit + 12.f;
    height = 18.f;
    x      = FrameRect().x + (MSGBOX_WIDTH / 2) - (width / 2);
    y      = FrameRect().y + 55;

    RenderBitmap(BITMAP_INTERFACE + 23, x, y, width, height, 0.f, 0.f, 40 / 64.f, 18 / 32.f);
    glColor3f(1.0f, 1.0f, 1.0f);

    std::wstring strInput = L"";
    for (int i = 0; i < GetInputSize(); ++i)
    {
        strInput += L"*";
    }
    x += 5;
    y += 0;
    g_pRenderText->SetFont(g_hFontBig);
    g_pRenderText->SetTextColor(128, 128, 196, 255);
    g_pRenderText->SetBgColor(0);
    g_pRenderText->RenderText(x, y, strInput.c_str());
}

void SEASON3B::CNewUIKeyPadMsgBox::RenderTexts()
{

    float x, y;
    x       = FrameRect().x;
    y       = FrameRect().y + 25;
    auto vi = m_MsgTextList.begin();
    for (; vi != m_MsgTextList.end(); vi++)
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

void SEASON3B::CNewUIKeyPadMsgBox::RenderButtons()
{
    for (int i = 0; i < MAX_KEYPADINPUT; ++i)
    {
        m_BtnKeyPad[i].Render();
        SEASON3B::RenderNumber(m_BtnKeyPad[i].GetPosX() + 15, m_BtnKeyPad[i].GetPosY() + 5, m_iKeyPadMapping[i], 1.5f);
    }

    m_BtnDeleteKeyPad.Render();
    m_BtnOk.Render();
    m_BtnCancel.Render();
}

//////////////////////////////////////////////////////////////////////////
