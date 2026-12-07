// Purpose: Handle chat mouse focus, rail dragging and resize gestures.
// Entry points: UpdateMouseEvent and its input steps.
// Collaborators: The chat window, text renderer, and shared layout cache.
// Invariant: Visible rows and whisper hits share the measured layout.
#include "stdafx.h"
#include "UI/NewUI/HUD/NewUIChatLogWindow.h"
#include "UI/NewUI/NewUIManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInterface.h"
#include "Core/Platform/GameTextDC.h"
#include <cmath>
#include <memory>

using namespace SEASON3B;

bool SEASON3B::CNewUIChatLogWindow::UpdateMouseEvent()
{
    RefreshMessageLayout();
    const bool hovering = CheckMouseIn(m_WndPos.x, m_WndPos.y - m_WndSize.cy, m_WndSize.cx, m_WndSize.cy);
    if (m_EventState == EVENT_NONE && !MouseLButtonPush && hovering)
    {
        m_EventState = EVENT_CLIENT_WND_HOVER;
        return false;
    }
    if (m_EventState == EVENT_CLIENT_WND_HOVER && !MouseLButtonPush && !hovering)
    {
        m_EventState = EVENT_NONE;
        m_bPointedMessage = false;
        return true;
    }
    if (m_EventState == EVENT_CLIENT_WND_HOVER && MouseWheel != 0)
    {
        Scrolling(GetCurrentRenderEndLine() + (MouseWheel < 0 ? 1 : -1));
        MouseWheel = 0;
    }
    UpdatePointedMessage();
    if (!m_bShowFrame)
        return true;
    if (m_EventState == EVENT_SCROLL_BTN_DOWN || (m_EventState == EVENT_CLIENT_WND_HOVER && MouseLButtonPush &&
            CheckMouseIn(m_ScrollBtnPos.x, m_ScrollBtnPos.y, SCROLL_BTN_WIDTH, SCROLL_BTN_HEIGHT)))
        return UpdateScrollDrag();
    return UpdateResizeDrag();
}

void SEASON3B::CNewUIChatLogWindow::UpdatePointedMessage()
{
    m_bPointedMessage = false;
    const auto* rows = GetMsgs(GetCurrentMsgType());
    if (!rows || !m_bShowChatLog)
        return;

    const auto viewport = ChatViewport();
    for (int i = viewport.FirstRow(); i <= viewport.lastRow && i < static_cast<int>(rows->size()); ++i)
    {
        const auto& row = (*rows)[i];
        if (row.sender.empty() || row.style == TYPE_ERROR_MESSAGE || row.style == TYPE_SYSTEM_MESSAGE)
            continue;
        const auto rect = viewport.RowRect(i, row.width);
        if (!CheckMouseIn(rect.x, rect.y, rect.width, rect.height))
            continue;

        m_bPointedMessage = true;
        m_iPointedMessageIndex = i;
        if (IsPress(VK_RBUTTON))
            g_pChatInputBox->SetWhsprID(row.sender.c_str());
        return;
    }
}

bool SEASON3B::CNewUIChatLogWindow::UpdateScrollDrag()
{
    if (m_EventState != EVENT_SCROLL_BTN_DOWN)
    {
        m_EventState = EVENT_SCROLL_BTN_DOWN;
        m_iGrapRelativePosY = MouseY - m_ScrollBtnPos.y;
        return false;
    }
    if (IsRepeat(VK_LBUTTON))
    {
        const auto rail = ScrollRail();
        if (rail.rowCount > rail.showing)
        {
            m_ScrollBtnPos.y = std::clamp(static_cast<int>(MouseY - m_iGrapRelativePosY), rail.top, rail.bottom);
            Scrolling(rail.RowAtThumb(m_ScrollBtnPos.y));
        }
        return false;
    }
    if (IsRelease(VK_LBUTTON))
        m_EventState = EVENT_NONE;
    return true;
}

bool SEASON3B::CNewUIChatLogWindow::UpdateResizeDrag()
{
    const int gripY = static_cast<int>(m_WndPos.y - m_WndSize.cy - RESIZING_BTN_HEIGHT);
    const bool hovering = CheckMouseIn(m_WndPos.x, gripY, RESIZING_BTN_WIDTH, RESIZING_BTN_HEIGHT);
    if (m_EventState == EVENT_NONE && !MouseLButtonPush && hovering)
    {
        m_EventState = EVENT_RESIZING_BTN_HOVER;
        return false;
    }
    if (m_EventState == EVENT_RESIZING_BTN_HOVER)
    {
        if (!MouseLButtonPush && !hovering)
            m_EventState = EVENT_NONE;
        if (MouseLButtonPush && hovering)
        {
            m_EventState = EVENT_RESIZING_BTN_DOWN;
            return false;
        }
        return true;
    }
    if (m_EventState != EVENT_RESIZING_BTN_DOWN)
        return true;
    if (MouseLButtonPush)
        return ApplyResizeGesture(gripY);
    m_EventState = EVENT_NONE;
    return true;
}

bool SEASON3B::CNewUIChatLogWindow::ApplyResizeGesture(int gripY)
{
    constexpr int RowStep = 3;
    constexpr int MaxRows = 15;
    constexpr float StepHeight = SCROLL_MIDDLE_PART_HEIGHT * RowStep;
    const int visible = static_cast<int>(GetNumberOfShowingLines());
    for (int i = 1; i <= (MaxRows - visible) / RowStep; ++i)
    {
        const int origin = static_cast<int>(gripY - RESIZING_BTN_HEIGHT - i * StepHeight * 2);
        if (CheckMouseIn(0, origin, REFERENCE_WIDTH, StepHeight + RESIZING_BTN_HEIGHT))
        {
            SetNumberOfShowingLines(visible + i * RowStep);
            return false;
        }
    }
    for (int i = 1; i <= (visible - RowStep) / RowStep; ++i)
    {
        const int origin = static_cast<int>(gripY + RESIZING_BTN_HEIGHT + i * StepHeight);
        if (CheckMouseIn(0, origin, REFERENCE_WIDTH, StepHeight + RESIZING_BTN_HEIGHT))
        {
            SetNumberOfShowingLines(visible - i * RowStep);
            return false;
        }
    }
    const int maxWindow = SCROLL_MIDDLE_PART_HEIGHT * MaxRows + RESIZING_BTN_HEIGHT +
                          SCROLL_TOP_BOTTOM_PART_HEIGHT * 2;
    const int minWindow = StepHeight + SCROLL_TOP_BOTTOM_PART_HEIGHT * 2;
    if (CheckMouseIn(0, 0, REFERENCE_WIDTH, m_WndPos.y - maxWindow))
        SetNumberOfShowingLines(MaxRows);
    if (CheckMouseIn(0, m_WndPos.y - minWindow, REFERENCE_WIDTH, minWindow))
        SetNumberOfShowingLines(RowStep);
    return false;
}
