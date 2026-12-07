// Purpose: Control Messages And Buttons behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "UI/Widgets/PanelCanvas.h"
#include <cmath>
#include "Core/Platform/GameTextDC.h"
#include "Core/Input/FocusNavigator.h"
#include "Core/Input/KeyState.h"
#include "Core/Time/FrameTimerScheduler.h"
#include "Core/Text/TextBoxLayout.h"
#include "Core/Text/TextLineWrap.h"
#include "GameLogic/Items/CComGem.h"
#include "UIControls.h"
#include "UIWindows.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/BindState.h"
#include "Render/RHI/RHI.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "Audio/DSPlaySound.h"
#include "I18N/All.h"

#include "Core/Utilities/ReadScript.h"
#include "GameLogic/Events/Cinematic/CMVP1stDirection.h"
#include "UIManager.h"
#include "GameLogic/Items/InventoryUtils.h"
#include "UI/NewUI/NewUISystem.h"
#include <vector>


extern BYTE m_CrywolfState;
extern int g_iWidthEx;
extern int g_iChatInputType;
extern BOOL g_bUseWindowMode;
extern int DeleteGuildIndex;
extern bool ChatWindowEnable;
extern DWORD g_dwLastLetterID;
extern DWORD g_dwBKConv, g_dwBKSent;
extern BOOL g_bForceIMEConv, g_bForceIMESent;
extern BOOL g_bBKOpenState, g_bIMEBlock;
void SetLineColor(int iType, float fAlphaRate = 1.0f);
#define ARRAY_SIZE(pArray) (sizeof(pArray) / sizeof(pArray[0]))
#ifndef KJH_ADD_INGAMESHOP_UI_SYSTEM
const int UIMAX_TEXT_LINE = 150;
#endif

extern BYTE m_CrywolfState;

int g_iWidthEx = 5;

extern int g_iChatInputType;

extern BOOL g_bUseWindowMode;

#define ARRAY_SIZE(pArray) (sizeof(pArray) / sizeof(pArray[0]))

void CutText4(const wchar_t* pszSource, wchar_t* pszResult1, wchar_t* pszResult2, int iCutCount)
{
    if (pszResult1 != nullptr)
        pszResult1[0] = L'\0';
    if (pszResult2 != nullptr)
        pszResult2[0] = L'\0';
    if (pszSource == nullptr || pszSource[0] == L'\0')
        return;
    if (iCutCount < 0)
        iCutCount = 0;

    auto sourceString = std::wstring(pszSource);
    int  iLength      = static_cast<int>(sourceString.length());
    int  iMove        = 2;  // might be 4, too
    int  iTextSize    = 0;
    for (int i = 0; i < iLength;)
    {
        int step = (i + iMove <= iLength) ? iMove : (iLength - i);
        if (i + step > iCutCount)
            break;
        i += step;
        iTextSize = i;
    }
    if (pszResult1 != nullptr)
    {
        wcsncpy(pszResult1, pszSource, iTextSize);
        pszResult1[iTextSize] = L'\0';
    }
    if (pszResult2 != nullptr)
    {
        int rem = iLength - iTextSize;
        wcsncpy(pszResult2, pszSource + iTextSize, rem);
        pszResult2[rem] = L'\0';
    }
}

BOOL g_bUseChatListBox = TRUE;

extern int  DeleteGuildIndex;
extern bool ChatWindowEnable;


DWORD g_dwLastUIID = 0;
DWORD CreateUIID()
{
    return ++g_dwLastUIID;
}
DWORD g_dwActiveUIID   = 0;
DWORD g_dwMouseUseUIID = 0;

DWORD g_dwTopWindow              = 0;
DWORD g_dwKeyFocusUIID           = 0;
DWORD g_dwCurrentPressedButtonID = 0;

void CancelLegacyButtonPress()
{
    g_dwCurrentPressedButtonID = 0;
}

BOOL CheckMouseIn(int iPos_x, int iPos_y, int iWidth, int iHeight, int CoordType)
{
    if (CoordType == COORDINATE_TYPE_LEFT_DOWN)
    {
        if (MouseX >= iPos_x && MouseX < iPos_x + iWidth && MouseY >= iPos_y - iHeight && MouseY < iPos_y)
            return TRUE;
        else
            return FALSE;
    }
    else
    {
        if (MouseX >= iPos_x && MouseX < iPos_x + iWidth && MouseY >= iPos_y && MouseY < iPos_y + iHeight)
            return TRUE;
        else
            return FALSE;
    }
}

void CUIMessage::SendUIMessage(int iMessage, LONG_PTR iParam1, LONG_PTR iParam2)
{
    static UI_MESSAGE tempmsg;
    tempmsg.m_iMessage = iMessage;
    tempmsg.m_iParam1  = iParam1;
    tempmsg.m_iParam2  = iParam2;

    m_MessageList.push_back(tempmsg);
}

void CUIMessage::GetUIMessage()
{
    if (m_MessageList.empty())
        return;

    auto msgiter             = m_MessageList.begin();
    m_WorkMessage.m_iMessage = msgiter->m_iMessage;
    m_WorkMessage.m_iParam1  = msgiter->m_iParam1;
    m_WorkMessage.m_iParam2  = msgiter->m_iParam2;

    m_MessageList.pop_front();
}

CUIControl::CUIControl()
{
    m_dwUIID       = CreateUIID();
    m_dwParentUIID = 0;
    SetState(0);
    m_iOptions = 0;
    SetPosition(0, 0);
    SetSize(100, 100);
    SetArrangeType();
    SetResizeType();
    m_iCoordType = COORDINATE_TYPE_LEFT_TOP;
}

void CUIControl::SetState(int iState)
{
    m_iState = iState;
}

int CUIControl::GetState()
{
    return m_iState;
}

void CUIControl::SetPosition(int iPos_x, int iPos_y)
{
    m_iPos_x = iPos_x;
    m_iPos_y = iPos_y;
}

void CUIControl::SetSize(int iWidth, int iHeight)
{
    m_iWidth  = iWidth;
    m_iHeight = iHeight;
}

void CUIControl::SetArrangeType(int iArrangeType, int iRelativePos_x, int iRelativePos_y)
{
    m_iArrangeType   = iArrangeType;
    m_iRelativePos_x = iRelativePos_x;
    m_iRelativePos_y = iRelativePos_y;
}

void CUIControl::SetResizeType(int iResizeType, int iRelativeWidth, int iRelativeHeight)
{
    m_iResizeType     = iResizeType;
    m_iRelativeWidth  = iRelativeWidth;
    m_iRelativeHeight = iRelativeHeight;
}

void CUIControl::SendUIMessageDirect(int iMessage, int iParam1, int iParam2)
{
    SendUIMessage(iMessage, iParam1, iParam2);
    DoAction(TRUE);
}

void CUIControl::SelectRootWindow()
{
    CUIControl* pRootWindow = nullptr;
    if (GetParentUIID() == 0)
    {
        pRootWindow = this;
    }
    else
    {
        pRootWindow = g_pWindowMgr->GetWindow(GetParentUIID());
    }

    while (pRootWindow != nullptr && pRootWindow->GetParentUIID() != 0)
    {
        pRootWindow = g_pWindowMgr->GetWindow(pRootWindow->GetParentUIID());
    }
    if (pRootWindow != nullptr && g_pWindowMgr != nullptr)
    {
        if (g_pWindowMgr->IsWindow(pRootWindow->GetUIID()) == TRUE)
            g_pWindowMgr->SendUIMessage(UI_MESSAGE_SELECT, pRootWindow->GetUIID(), 0);
    }
}
BOOL CUIControl::DoAction(BOOL bMessageOnly)
{
    while (m_MessageList.empty() == FALSE)
    {
        GetUIMessage();
        if (HandleMessage() == FALSE)
            DefaultHandleMessage();
    }

    DoActionSub(bMessageOnly);

    if (bMessageOnly == TRUE)
        return 0;

    if (::CheckMouseIn(m_iPos_x, m_iPos_y, m_iWidth, m_iHeight, m_iCoordType))
    {
        if (g_dwMouseUseUIID == 0)
        {
            if (g_dwActiveUIID == 0 || g_dwActiveUIID == GetUIID())
            {
                g_dwMouseUseUIID = GetUIID();
            }
            else
            {
                return FALSE;
            }
        }
        if (GetState() == UISTATE_NORMAL)
        {
            if (g_dwMouseUseUIID != GetUIID() && g_dwActiveUIID != GetUIID())
                return FALSE;

            if (MouseLButton == true)
            {
                SelectRootWindow();
            }
        }
    }
    return DoMouseAction();
}

void CUIControl::ApplyParentPosition()
{
    if (!m_dwParentUIID)
        return;
    auto* pWindow = g_pWindowMgr->GetWindow(m_dwParentUIID);
    if (!pWindow)
        return;
    switch (m_iArrangeType)
    {
        case 0:
            SetPosition(pWindow->RPos_x(m_iRelativePos_x), pWindow->RPos_y(m_iRelativePos_y));
            break;
        case 1:
            SetPosition(pWindow->RPos_x(-1 * m_iRelativePos_x) + pWindow->RWidth(),
                        pWindow->RPos_y(m_iRelativePos_y));
            break;
        case 2:
            SetPosition(pWindow->RPos_x(m_iRelativePos_x),
                        pWindow->RPos_y(-1 * m_iRelativePos_y) + pWindow->RHeight());
            break;
        case 3:
            SetPosition(pWindow->RPos_x(-1 * m_iRelativePos_x) + pWindow->RWidth(),
                        pWindow->RPos_y(-1 * m_iRelativePos_y) + pWindow->RHeight());
            break;
        default:
            break;
    }
}

void CUIControl::ApplyParentSize()
{
    if (!m_dwParentUIID)
        return;
    auto* pWindow = g_pWindowMgr->GetWindow(m_dwParentUIID);
    if (!pWindow)
        return;
    switch (m_iResizeType)
    {
        case 0:
            if (m_iRelativeWidth == 0 && m_iRelativeHeight == 0)
                break;
            else
                SetSize(m_iRelativeWidth, m_iRelativeHeight);
            break;
        case 1:
            SetSize(pWindow->RWidth() + m_iRelativeWidth, m_iRelativeHeight);
            break;
        case 2:
            SetSize(m_iRelativeWidth, pWindow->RHeight() + m_iRelativeHeight);
            break;
        case 3:
            SetSize(pWindow->RWidth() + m_iRelativeWidth, pWindow->RHeight() + m_iRelativeHeight);
            break;
        default:
            break;
    }
}
void CUIControl::DefaultHandleMessage()
{
    switch (m_WorkMessage.m_iMessage)
    {
        case UI_MESSAGE_P_MOVE:
            ApplyParentPosition();
            break;
        case UI_MESSAGE_P_RESIZE:
            ApplyParentSize();
            break;
        default:
            break;
    }
}

CUIButton::CUIButton()
{
    m_dwButtonID = 0;
    m_pszCaption = nullptr;
    SetSize(70, 20);
    m_bMouseState = FALSE;
}

CUIButton::~CUIButton()
{
    if (m_pszCaption != nullptr)
    {
        delete[] m_pszCaption;
        m_pszCaption = nullptr;
    }
    if (g_dwCurrentPressedButtonID == GetUIID())
        g_dwCurrentPressedButtonID = 0;
}

void CUIButton::Init(DWORD dwButtonID, const wchar_t* pszCaption)
{
    m_dwButtonID = dwButtonID;
    SetCaption(pszCaption);
}

void CUIButton::SetCaption(const wchar_t* pszCaption)
{
    if (pszCaption == nullptr)
        return;
    if (m_pszCaption != nullptr)
    {
        if (wcscmp(pszCaption, m_pszCaption) == 0)
            return;
        delete[] m_pszCaption;
    }
    m_pszCaption = new wchar_t[wcslen(pszCaption) + 1];
    wcsncpy(m_pszCaption, pszCaption, wcslen(pszCaption) + 1);
    //m_pszCaption[wcslen(pszCaption)] = '\0';
}

BOOL CUIButton::DoMouseAction()
{
    const int state = GetState();
    if (state == UISTATE_DISABLE || state == UISTATE_HIDE)
    {
        if (g_dwCurrentPressedButtonID == GetUIID())
            g_dwCurrentPressedButtonID = 0;
        m_bMouseState = FALSE;
        return FALSE;
    }

    if (m_bMouseState == TRUE && g_dwCurrentPressedButtonID != GetUIID())
        m_bMouseState = FALSE;

    Core::Input::FocusNavigator::Instance().Register(this, m_dwButtonID, static_cast<float>(m_iPos_x),
                                                     static_cast<float>(m_iPos_y), static_cast<float>(m_iWidth),
                                                     static_cast<float>(m_iHeight));

    if (/*MouseOnWindow == false && */ ::CheckMouseIn(m_iPos_x, m_iPos_y, m_iWidth, m_iHeight) == TRUE)
    {
        MouseOnWindow = true;
        if (MouseLButtonPush && g_dwCurrentPressedButtonID == 0)
        {
            m_bMouseState              = TRUE;
            g_dwCurrentPressedButtonID = GetUIID();
            //			MouseLButton = false;
            //			MouseLButtonPush = false;
        }
        if (MouseLButtonPop && g_dwCurrentPressedButtonID == GetUIID())
        {
            g_pWindowMgr->SendUIMessageToWindow(GetParentUIID(), UI_MESSAGE_BTNLCLICK, m_dwButtonID, 0);
            MouseLButtonPop = false;
            PlayBuffer(SOUND_CLICK01);
            m_bMouseState              = FALSE;
            g_dwCurrentPressedButtonID = 0;
            return TRUE;
        }
    }
    else if (m_bMouseState == TRUE)
    {
        MouseLButton               = false;
        MouseLButtonPush           = false;
        MouseLButtonPop            = false;
        g_dwCurrentPressedButtonID = 0;
        m_bMouseState              = FALSE;
    }

    return FALSE;
}

void CUIButton::Render()
{
    EnableAlphaTest();

    if (GetState() == UISTATE_DISABLE)
    {
        glColor4f(1.0f, 0.4f, 0.4f, 1.0f);
        RenderBitmap(BITMAP_INTERFACE_EX + 9, m_iPos_x, m_iPos_y, (float)m_iWidth, (float)m_iHeight, 0.f, 0.f,
                     49.f / 64.f, 16.f / 16.f);

        if (m_pszCaption != nullptr)
        {
            SIZE      TextSize;
            const int TextLen = lstrlen(m_pszCaption);
            MuGameTextExtent(g_pRenderText->GetFontDC(), m_pszCaption, TextLen, &TextSize);
            g_pRenderText->SetTextColor(230, 220, 200, 255);
            g_pRenderText->SetBgColor(0);
            g_pRenderText->RenderText(m_iPos_x + (m_iWidth - (float)TextSize.cx / g_fScreenRate_x + 0.5f) / 2,
                                      m_iPos_y + 1 + (m_iHeight - (float)TextSize.cy / g_fScreenRate_y + 0.5f) / 2,
                                      m_pszCaption);
        }
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        return;
    }

    if (::CheckMouseIn(m_iPos_x, m_iPos_y, m_iWidth, m_iHeight) == TRUE)
    {
        if (m_bMouseState == TRUE)
            glColor4f(0.6f, 0.6f, 0.6f, 1.0f);
        else
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    }
    else
    {
        glColor4f(0.8f, 0.8f, 0.8f, 1.0f);
    }

    if (m_bMouseState == TRUE)
        RenderBitmap(BITMAP_INTERFACE_EX + 9, m_iPos_x + 1, m_iPos_y + 1, (float)m_iWidth - 1, (float)m_iHeight - 1,
                     0.f, 0.f, 48.f / 64.f, 15.f / 16.f);
    else
        RenderBitmap(BITMAP_INTERFACE_EX + 9, m_iPos_x, m_iPos_y, (float)m_iWidth, (float)m_iHeight, 0.f, 0.f,
                     49.f / 64.f, 16.f / 16.f);

    if (m_pszCaption != nullptr)
    {
        SIZE      TextSize;
        const int TextLen = lstrlen(m_pszCaption);

        MuGameTextExtent(g_pRenderText->GetFontDC(), m_pszCaption, TextLen, &TextSize);
        g_pRenderText->SetTextColor(230, 220, 200, 255);
        g_pRenderText->SetBgColor(0, 0, 0, 0);

        if (m_bMouseState == TRUE)
        {
            g_pRenderText->RenderText(m_iPos_x + 1 + (m_iWidth - (float)TextSize.cx / g_fScreenRate_x + 0.5f) / 2,
                                      m_iPos_y + 2 + (m_iHeight - (float)TextSize.cy / g_fScreenRate_y + 0.5f) / 2,
                                      m_pszCaption);
        }
        else
        {
            g_pRenderText->RenderText(m_iPos_x + (m_iWidth - (float)TextSize.cx / g_fScreenRate_x + 0.5f) / 2,
                                      m_iPos_y + 1 + (m_iHeight - (float)TextSize.cy / g_fScreenRate_y + 0.5f) / 2,
                                      m_pszCaption);
        }
    }
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    DisableAlphaBlend();
}
