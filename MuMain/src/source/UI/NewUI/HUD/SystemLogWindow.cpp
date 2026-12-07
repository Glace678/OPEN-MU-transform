// Purpose: Present short-lived system notifications.
// Entry points: CNewUISystemLogWindow lifecycle and draw functions.
// Collaborators: The chat window, text renderer, and shared layout cache.
// Invariant: The system rail retains six entries.
#include "stdafx.h"
#include "UI/NewUI/HUD/NewUIChatLogWindow.h"
#include "UI/NewUI/NewUIManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInterface.h"
#include "Core/Platform/GameTextDC.h"
#include <cmath>
#include <memory>

using namespace SEASON3B;

namespace
{
// Keep the backing tint tight to short messages, and fit an overlong name or screenshot URL inside the chat rail.
void DrawChatRow(int x, int y, const wchar_t* message, int available, int height)
{
    SIZE ink{};
    MuGameTextExtent(g_pRenderText->GetFontDC(), message, lstrlen(message), &ink);
    const int width = std::min(available, std::max(1, static_cast<int>(std::ceil(ink.cx / g_fScreenRate_x))));
    g_pRenderText->RenderText(x, y, message, width, height, RT3_SORT_LEFT_FIT);
}
}

SEASON3B::CNewUISystemLogWindow::CNewUISystemLogWindow()
{
    Init();
}

SEASON3B::CNewUISystemLogWindow::~CNewUISystemLogWindow()
{
    Release();
}

void SEASON3B::CNewUISystemLogWindow::Init()
{
    m_pNewUIMng = nullptr;
    m_WndPos.x = m_WndPos.y = 0;
    m_WndSize.cx            = WND_WIDTH;
    m_WndSize.cy            = 0;
    m_nShowingLines         = 6;
    m_iCurrentRenderEndLine = -1;
    m_fBackAlpha            = 0.6f;
    m_bShowMessages         = true;
}

bool SEASON3B::CNewUISystemLogWindow::RenderMessages()
{
    if (!m_bShowMessages)
    {
        return true;
    }

    int fRenderPosX = m_WndPos.x + FONT_LEADING;
    int fRenderPosY = m_WndPos.y - m_WndSize.cy;

    if (m_vecAllMsgs.empty())
    {
        return true;
    }

    int iRenderStartLine = 0;
    if (GetCurrentRenderEndLine() >= m_nShowingLines)
    {
        iRenderStartLine = GetCurrentRenderEndLine() - m_nShowingLines + 1;
    }
    else
    {
        fRenderPosY += FONT_LEADING;
    }

    const auto rowHeight = static_cast<int>(FontHeight * 1.2 / g_fScreenRate_y);

    EnableAlphaTest();
    for (int i = iRenderStartLine; i <= GetCurrentRenderEndLine(); i++)
    {
        if (i < 0)
            continue;
        if (i >= static_cast<int>(m_vecAllMsgs.size()))
            break;

        g_pRenderText->SetFont(g_hFont);

        auto const message = m_vecAllMsgs[i];
        if (message == nullptr)
            continue;
        if (message->GetType() == TYPE_SYSTEM_MESSAGE)
        {
            g_pRenderText->SetBgColor(0, 0, 0, 100);
            g_pRenderText->SetTextColor(100, 150, 255, 255);
        }
        else
        {
            g_pRenderText->SetBgColor(0, 0, 0, 100);
            g_pRenderText->SetTextColor(255, 30, 0, 255);
        }

        DrawChatRow(fRenderPosX, fRenderPosY + rowHeight * (i - iRenderStartLine), message->GetText().c_str(),
                    CLIENT_WIDTH, rowHeight);
    }

    DisableAlphaBlend();

    return true;
}

bool SEASON3B::CNewUISystemLogWindow::Create(CNewUIManager* pNewUIMng, int x, int y)
{
    Release();

    if (nullptr == pNewUIMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_SYSTEMLOGWINDOW, this);
    m_WndPos.x = x;
    m_WndPos.y = y;
    return true;
}

void SEASON3B::CNewUISystemLogWindow::Release()
{
    ClearAll();

    if (m_pNewUIMng)
    {
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = nullptr;
    }

    Init();
}

void SEASON3B::CNewUISystemLogWindow::SetPosition(int x, int y)
{
    m_WndPos.x = x;
    m_WndPos.y = y;
}

void SEASON3B::CNewUISystemLogWindow::AddText(const type_string& strText, MESSAGE_TYPE MsgType)
{
    if (strText.empty())
    {
        return;
    }

    type_vector_msgs* pvecMsgs = &m_vecAllMsgs;
    if (pvecMsgs == nullptr)
    {
        assert(!"Empty Message");
        return;
    }

    auto pMsgText = new CMessageText;
    if (!pMsgText->Create(L"", strText, MsgType))
    {
        delete pMsgText;
        return;
    }

    if (pvecMsgs->size() >= MAX_NUMBER_OF_LINES)
    {
        RemoveFrontLine();
    }

    pvecMsgs->push_back(pMsgText);

    m_iCurrentRenderEndLine = pvecMsgs->size() - 1;
}

void SEASON3B::CNewUISystemLogWindow::RemoveFrontLine()
{
    auto vi = m_vecAllMsgs.begin();
    if (vi != m_vecAllMsgs.end())
    {
        delete (*vi);
        vi = m_vecAllMsgs.erase(vi);
    }
}

int SEASON3B::CNewUISystemLogWindow::GetCurrentRenderEndLine() const
{
    return m_iCurrentRenderEndLine;
}

bool SEASON3B::CNewUISystemLogWindow::UpdateMouseEvent()
{
    return true;
}

bool SEASON3B::CNewUISystemLogWindow::UpdateKeyEvent()
{
    return true;
}

bool SEASON3B::CNewUISystemLogWindow::Update()
{
    return true;
}
bool SEASON3B::CNewUISystemLogWindow::Render()
{
    return RenderMessages();
}

float SEASON3B::CNewUISystemLogWindow::GetLayerDepth()
{
    return 6.05f;
}

float SEASON3B::CNewUISystemLogWindow::GetKeyEventOrder()
{
    return 8.0f;
}

void SEASON3B::CNewUISystemLogWindow::ClearAll()
{
    auto vi_msg = m_vecAllMsgs.begin();
    for (; vi_msg != m_vecAllMsgs.end(); vi_msg++)
        delete (*vi_msg);
    m_vecAllMsgs.clear();

    m_iCurrentRenderEndLine = -1;
}

bool SEASON3B::CNewUISystemLogWindow::CheckChatRedundancy(const type_string& strText, int iSearchLine /* = 1*/)
{
    if (m_vecAllMsgs.empty())
        return false;
    auto vri_msgs = m_vecAllMsgs.rbegin();
    for (int i = 0; (i < iSearchLine) && (vri_msgs != m_vecAllMsgs.rend()); vri_msgs++, i++)
        if (0 == (*vri_msgs)->GetText().compare(strText))
            return true;
    return false;
}
