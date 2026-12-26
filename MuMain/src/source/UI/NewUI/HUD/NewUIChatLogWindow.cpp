#include "stdafx.h"
#include "Core/Platform/BundledFonts.h"
#include "Core/Text/TextLineWrap.h"
#include <cmath>
#include <memory>
#include "Core/Platform/GameTextDC.h"
#include "I18N/All.h"

#include "UI/NewUI/HUD/ChatGlyphPainter.h"
#include "UI/NewUI/HUD/NewUIChatLogWindow.h"
#include "UI/NewUI/NewUIManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Audio/DSPlaySound.h"
#include "UI/Legacy/UIControls.h"
#include "Engine/Object/ZzzInterface.h"

using namespace SEASON3B;
SEASON3B::CNewUIChatLogWindow::CNewUIChatLogWindow()
{
    Init();
}

SEASON3B::CNewUIChatLogWindow::~CNewUIChatLogWindow()
{
    Release();
}

void SEASON3B::CNewUIChatLogWindow::Init()
{
    m_pNewUIMng = nullptr;
    m_WndPos.x = m_WndPos.y = 0;
    m_ScrollBtnPos.x = m_ScrollBtnPos.y = 0;
    m_WndSize.cx                        = WND_WIDTH;
    m_WndSize.cy                        = 0;
    m_nShowingLines                     = 6;
    m_iCurrentRenderEndLine             = -1;
    m_fBackAlpha                        = 0.6f;

    m_EventState = EVENT_NONE;

    m_bShowFrame = false;

    m_CurrentRenderMsgType = TYPE_ALL_MESSAGE;
    m_bShowChatLog         = true;

    m_bPointedMessage      = false;
    m_iPointedMessageIndex = 0;
}

void SEASON3B::CNewUIChatLogWindow::LoadImages()
{
    LoadBitmap(L"Interface\\newui_scrollbar_up.tga", IMAGE_SCROLL_TOP, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_scrollbar_m.tga", IMAGE_SCROLL_MIDDLE, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_scrollbar_down.tga", IMAGE_SCROLL_BOTTOM, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_scroll_on.tga", IMAGE_SCROLLBAR_ON, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_scroll_off.tga", IMAGE_SCROLLBAR_OFF, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_scrollbar_stretch.jpg", IMAGE_DRAG_BTN, GL_LINEAR);
}

void SEASON3B::CNewUIChatLogWindow::UnloadImages()
{
    DeleteBitmap(IMAGE_SCROLL_TOP);
    DeleteBitmap(IMAGE_SCROLL_MIDDLE);
    DeleteBitmap(IMAGE_SCROLL_BOTTOM);
    DeleteBitmap(IMAGE_SCROLLBAR_ON);
    DeleteBitmap(IMAGE_SCROLLBAR_OFF);
    DeleteBitmap(IMAGE_DRAG_BTN);
}

bool SEASON3B::CNewUIChatLogWindow::RenderBackground()
{
    if (m_bShowFrame)
    {
        float fRenderPosX = m_WndPos.x, fRenderPosY = m_WndPos.y - m_WndSize.cy;

        EnableAlphaTest();
        glColor4f(0.0f, 0.0f, 0.0f, GetBackAlpha());
        RenderColor(fRenderPosX, fRenderPosY, (float)m_WndSize.cx, (float)m_WndSize.cy);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        DisableAlphaBlend();
    }
    return true;
}

bool SEASON3B::CNewUIChatLogWindow::RenderMessages()
{
    RefreshMessageLayout();
    const auto* rows = GetMsgs(GetCurrentMsgType());
    if (!rows)
        return false;

    const auto viewport = ChatViewport();
    const auto layoutKey = m_rows.front().LayoutKey();
    const int pixelHeight = static_cast<int>((SCROLL_MIDDLE_PART_HEIGHT - FONT_LEADING) * layoutKey.scaleY);
    EnableAlphaTest();
    for (int i = viewport.FirstRow(); i <= viewport.lastRow && i < static_cast<int>(rows->size()); ++i)
    {
        const auto& row = (*rows)[i];
        const bool pointed = m_bPointedMessage && m_iPointedMessageIndex == i && !row.sender.empty();
        if (row.displayText.empty() || !SetRowStyle(row, pointed))
            continue;
        const auto bounds = viewport.RowRect(i, row.width);
        auto glyphs = row.glyphs;
        if (!glyphs)
        {
            const bool bold = row.style == TYPE_GM_MESSAGE;
            const Core::Text::LabelFont font{bold ? layoutKey.boldHeight : layoutKey.regularHeight, bold};
            const int pixelBoxWidth = static_cast<int>(row.width * layoutKey.scaleX);
            glyphs = m_glyphCache.Acquire(layoutKey, row.displayText, font, row.inkPixels, pixelBoxWidth, pixelHeight);
        }
        UI::Chat::DrawCachedChatRow(bounds, glyphs);
    }
    DisableAlphaBlend();
    return true;
}

bool SEASON3B::CNewUIChatLogWindow::SetRowStyle(const UI::Chat::ChatRow& row, bool pointed) const
{
    struct ChatColor { BYTE r, g, b, a; };
    struct ChatStyle { ChatColor background, foreground; };
    const BYTE alpha = m_bShowFrame ? 100 : 150;
    const ChatStyle defaultChat{{0, 0, 0, alpha}, {205, 220, 239, 255}};
    const std::array<ChatStyle, NUMBER_OF_TYPES> styles{{
        {},
        defaultChat,
        {{255, 200, 50, 150}, {0, 0, 0, 255}},
        {{0, 0, 0, 150}, {100, 150, 255, 255}},
        {{0, 0, 0, 150}, {255, 30, 0, 255}},
        {{0, 200, 255, 150}, {0, 0, 0, 255}},
        {{0, 255, 150, 200}, {0, 0, 0, 255}},
        {{200, 200, 0, 200}, {0, 0, 0, 255}},
        {{150, 200, 100, 200}, {0, 0, 0, 255}},
        {{30, 30, 30, 200}, {250, 200, 50, 255}},
    }};
    if (row.style <= TYPE_ALL_MESSAGE || row.style >= NUMBER_OF_TYPES)
        return false;

    constexpr ChatStyle Highlight{{30, 30, 30, 180}, {255, 128, 255, 255}};
    const auto& [back, fore] = pointed ? Highlight : styles[row.style];
    g_pRenderText->SetFont(row.style == TYPE_GM_MESSAGE ? g_hFontBold : g_hFont);
    g_pRenderText->SetBgColor(back.r, back.g, back.b, back.a);
    g_pRenderText->SetTextColor(fore.r, fore.g, fore.b, fore.a);
    return true;
}

bool SEASON3B::CNewUIChatLogWindow::RenderFrame()
{
    if (m_bShowFrame)
    {
        float const fRenderPosX = m_WndPos.x;
        float const fRenderPosY = m_WndPos.y - m_WndSize.cy;

        EnableAlphaTest();
        if (m_EventState == EVENT_RESIZING_BTN_DOWN)
        {
            glColor4f(0.7f, 0.7f, 0.7f, 1.0f);
        }
        else
        {
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        }
        RenderImage(IMAGE_DRAG_BTN, fRenderPosX, fRenderPosY - (float)RESIZING_BTN_HEIGHT, RESIZING_BTN_WIDTH,
                    RESIZING_BTN_HEIGHT);
        DisableAlphaBlend();

        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

        RenderImage(IMAGE_SCROLL_TOP, fRenderPosX + m_WndSize.cx - SCROLL_BAR_WIDTH - WND_LEFT_RIGHT_EDGE,
                    fRenderPosY + WND_TOP_BOTTOM_EDGE, SCROLL_BAR_WIDTH, WND_TOP_BOTTOM_EDGE);

        for (int i = 0; i < (int)GetNumberOfShowingLines(); i++)
        {
            RenderImage(IMAGE_SCROLL_MIDDLE, fRenderPosX + m_WndSize.cx - SCROLL_BAR_WIDTH - WND_LEFT_RIGHT_EDGE,
                        fRenderPosY + WND_TOP_BOTTOM_EDGE +
                            (float)(i * SCROLL_MIDDLE_PART_HEIGHT + SCROLL_TOP_BOTTOM_PART_HEIGHT),
                        SCROLL_BAR_WIDTH, SCROLL_MIDDLE_PART_HEIGHT);
        }

        RenderImage(IMAGE_SCROLL_BOTTOM, fRenderPosX + m_WndSize.cx - SCROLL_BAR_WIDTH - WND_LEFT_RIGHT_EDGE,
                    m_WndPos.y - WND_TOP_BOTTOM_EDGE - SCROLL_TOP_BOTTOM_PART_HEIGHT, SCROLL_BAR_WIDTH,
                    SCROLL_TOP_BOTTOM_PART_HEIGHT);

        EnableAlphaTest();
        if (m_EventState == EVENT_SCROLL_BTN_DOWN)
        {
            glColor4f(0.7f, 0.7f, 0.7f, 1.0f);
        }
        else
        {
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        }
        RenderImage(IMAGE_SCROLLBAR_ON, m_ScrollBtnPos.x, m_ScrollBtnPos.y, SCROLL_BTN_WIDTH, SCROLL_BTN_HEIGHT);
        DisableAlphaBlend();
    }

    return true;
}

bool SEASON3B::CNewUIChatLogWindow::Create(CNewUIManager* pNewUIMng, int x, int y, int nShowingLines /* = 6 */)
{
    Release();

    if (nullptr == pNewUIMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_CHATLOGWINDOW, this);
    m_WndPos.x = x;
    m_WndPos.y = y;
    SetNumberOfShowingLines(nShowingLines);
    LoadImages();
    return true;
}

void SEASON3B::CNewUIChatLogWindow::Release()
{
    UnloadImages();
    ResetFilter();
    ClearAll();

    if (m_pNewUIMng)
    {
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = nullptr;
    }

    Init();
}

void SEASON3B::CNewUIChatLogWindow::SetPosition(int x, int y)
{
    m_WndPos.x = x;
    m_WndPos.y = y;
}

void SEASON3B::CNewUIChatLogWindow::AddText(const type_string& strID, const type_string& strText, MESSAGE_TYPE MsgType,
                                            MESSAGE_TYPE ErrMsgType /*= TYPE_ALL_MESSAGE*/)
{
    if (strID.empty() && strText.empty())
    {
        return;
    }

    if (m_vecFilters.empty())
    {
        ProcessAddText(strID, strText, MsgType, ErrMsgType);
    }
    else
    {
        if (MsgType != TYPE_CHAT_MESSAGE)
        {
            ProcessAddText(strID, strText, MsgType, ErrMsgType);
        }
        else if (CheckFilterText(strID) || CheckFilterText(strText))
        {
            ProcessAddText(strID, strText, MsgType, ErrMsgType);

            if (g_pOption->IsWhisperSound())
            {
                PlayBuffer(SOUND_WHISPER);
            }
        }
    }
}

void SEASON3B::CNewUIChatLogWindow::ProcessAddText(const type_string& strID, const type_string& strText,
                                                   MESSAGE_TYPE MsgType, MESSAGE_TYPE ErrMsgType)
{
    if (MsgType >= NUMBER_OF_TYPES)
        return;
    RefreshMessageLayout();
    const bool atEnd = !m_bShowFrame ||
        static_cast<int>(GetNumberOfLines(GetCurrentMsgType())) - 1 - m_iCurrentRenderEndLine < 3;
    const UI::Chat::ChatSource source{strID, strText, static_cast<int>(MsgType)};
    const auto rows = LayoutMessage(source, m_rows.front().LayoutKey());
    const auto append = [&](MESSAGE_TYPE channel) {
        const int removed = m_rows[channel].Append(source, rows);
        if (channel == GetCurrentMsgType() && !atEnd)
            Scrolling(m_iCurrentRenderEndLine - removed);
    };
    append(MsgType);
    if (MsgType != TYPE_ALL_MESSAGE)
        append(TYPE_ALL_MESSAGE);
    if (MsgType == TYPE_ERROR_MESSAGE && ErrMsgType < NUMBER_OF_TYPES &&
        ErrMsgType != TYPE_ERROR_MESSAGE && ErrMsgType != TYPE_ALL_MESSAGE)
        append(ErrMsgType);
    if (atEnd)
        m_iCurrentRenderEndLine = static_cast<int>(GetNumberOfLines(GetCurrentMsgType())) - 1;
}

std::vector<UI::Chat::ChatRow> SEASON3B::CNewUIChatLogWindow::LayoutMessage(const UI::Chat::ChatSource& source,
                                                                          UI::Chat::ChatRowLayoutKey key) const
{
    const bool bold = source.style == TYPE_GM_MESSAGE;
    const Core::Text::LabelFont font{bold ? key.boldHeight : key.regularHeight, bold};
    const auto measure = [font](const wchar_t* text, std::size_t size) {
        return Core::Text::MeasureLabel({text, size}, font);
    };
    return UI::Chat::ChatRowLayoutCache::Prepare(source.sender, source.text, source.style, key, measure);
}

void SEASON3B::CNewUIChatLogWindow::RefreshMessageLayout()
{
    const int width = std::max(1, static_cast<int>(m_WndSize.cx - 2 * (SCROLL_BAR_WIDTH + WND_LEFT_RIGHT_EDGE)));
    const auto regular = MuResolveFontRole(g_hFont, {16, false});
    const auto bold = MuResolveFontRole(g_hFontBold, {16, true});
    const UI::Chat::ChatRowLayoutKey key{mu::pixel::Revision(), g_fScreenRate_x, width, g_fScreenRate_y,
                                        regular.height, bold.height};
    if (m_rows.front().LayoutKey() == key)
        return;

    const int fromEnd = std::max(0, static_cast<int>(GetNumberOfLines(GetCurrentMsgType())) - 1
                                     - m_iCurrentRenderEndLine);
    const auto layout = [this](const UI::Chat::ChatSource& source, UI::Chat::ChatRowLayoutKey epoch) {
        return LayoutMessage(source, epoch);
    };
    for (auto& channel : m_rows)
        channel.RefreshLayout(key, layout);
    m_glyphCache.InvalidateIfLayoutChanged(key);
    Scrolling(static_cast<int>(GetNumberOfLines(GetCurrentMsgType())) - 1 - fromEnd);
}

void SEASON3B::CNewUIChatLogWindow::Clear(MESSAGE_TYPE MsgType)
{
    if (MsgType >= NUMBER_OF_TYPES)
        return;
    m_rows[MsgType].Clear();
    if (MsgType == GetCurrentMsgType())
        m_iCurrentRenderEndLine = -1;
}

size_t SEASON3B::CNewUIChatLogWindow::GetNumberOfLines(MESSAGE_TYPE MsgType)
{
    auto* pvecMsgs = GetMsgs(MsgType);
    if (pvecMsgs == nullptr)
    {
        return 0;
    }

    return pvecMsgs->size();
}

int SEASON3B::CNewUIChatLogWindow::GetCurrentRenderEndLine() const
{
    return m_iCurrentRenderEndLine;
}

void SEASON3B::CNewUIChatLogWindow::Scrolling(int nRenderEndLine)
{
    auto* pvecMsgs = GetMsgs(m_CurrentRenderMsgType);
    if (pvecMsgs == nullptr)
    {
        assert(!"Empty message Scrolling");
        return;
    }

    if ((int)pvecMsgs->size() <= m_nShowingLines)
    {
        m_iCurrentRenderEndLine = static_cast<int>(pvecMsgs->size()) - 1;
    }
    else
    {
        if (nRenderEndLine < m_nShowingLines)
            m_iCurrentRenderEndLine = m_nShowingLines - 1;

        else if (nRenderEndLine >= (int)pvecMsgs->size())
            m_iCurrentRenderEndLine = static_cast<int>(pvecMsgs->size()) - 1;
        else
            m_iCurrentRenderEndLine = nRenderEndLine;
    }
}

void SEASON3B::CNewUIChatLogWindow::SetFilterText(const type_string& strFilterText)
{
    bool bPrevFilter = false;

    if (!m_vecFilters.empty())
    {
        bPrevFilter = true;
        ResetFilter();
    }

    wchar_t szTemp[MAX_CHAT_BUFFER_SIZE + 1] = {
        0,
    };
    strFilterText.copy(szTemp, MAX_CHAT_BUFFER_SIZE);
    szTemp[MAX_CHAT_BUFFER_SIZE] = '\0';

    wchar_t* context = nullptr;
    wchar_t* token   = wcstok_s(szTemp, L" ", &context);
    token            = wcstok_s(nullptr, L" ", &context);

    if (token == nullptr)
    {
        ResetFilter();
        AddText(L"", I18N::Game::FilteringHasBeenCanceled, TYPE_SYSTEM_MESSAGE);
    }
    else
    {
        for (int i = 0; i < 5; i++)
        {
            if (nullptr == token)
            {
                break;
            }
            AddFilterWord(token);
            token = wcstok_s(nullptr, L" ", &context);
        }

        AddText(L"", I18N::Game::FilteringHasBeenActivated, TYPE_SYSTEM_MESSAGE);
    }
}

void SEASON3B::CNewUIChatLogWindow::ResetFilter()
{
    m_vecFilters.clear();
}

void SEASON3B::CNewUIChatLogWindow::SetSizeAuto()
{
    SetNumberOfShowingLines(GetNumberOfShowingLines() + 3);
}

void SEASON3B::CNewUIChatLogWindow::SetNumberOfShowingLines(int nShowingLines, OUT LPSIZE lpBoxSize /* = nullptr*/)
{
    m_nShowingLines = (int)(nShowingLines / 3) * 3;
    if (m_nShowingLines < 3)
        m_nShowingLines = 3;
    if (m_nShowingLines > 15)
        m_nShowingLines = 3;

    if (m_nShowingLines > GetCurrentRenderEndLine())
        Scrolling(m_nShowingLines - 1);

    UpdateWndSize();
    UpdateScrollPos();

    if (lpBoxSize)
    {
        lpBoxSize->cx = WND_WIDTH;
        lpBoxSize->cy = (SCROLL_MIDDLE_PART_HEIGHT * GetNumberOfShowingLines()) + (SCROLL_TOP_BOTTOM_PART_HEIGHT * 2) +
                        (WND_TOP_BOTTOM_EDGE * 2);
    }
}
size_t SEASON3B::CNewUIChatLogWindow::GetNumberOfShowingLines() const
{
    return m_nShowingLines;
}

void SEASON3B::CNewUIChatLogWindow::SetBackAlphaAuto()
{
    m_fBackAlpha += 0.2f;

    if (m_fBackAlpha > 0.9f)
    {
        m_fBackAlpha = 0.2f;
    }
}

void SEASON3B::CNewUIChatLogWindow::SetBackAlpha(float fAlpha)
{
    if (fAlpha < 0.f)
        m_fBackAlpha = 0.f;
    else if (fAlpha > 1.f)
        m_fBackAlpha = 1.f;
    else
        m_fBackAlpha = fAlpha;
}

float SEASON3B::CNewUIChatLogWindow::GetBackAlpha() const
{
    return m_fBackAlpha;
}

void SEASON3B::CNewUIChatLogWindow::ShowFrame()
{
    m_bShowFrame = true;
}

void SEASON3B::CNewUIChatLogWindow::HideFrame()
{
    m_bShowFrame = false;
}

bool SEASON3B::CNewUIChatLogWindow::IsShowFrame()
{
    return m_bShowFrame;
}

bool SEASON3B::CNewUIChatLogWindow::UpdateKeyEvent()
{
    return true;
}

bool SEASON3B::CNewUIChatLogWindow::Update()
{
    RefreshMessageLayout();
    UpdateScrollPos();

    return true;
}
bool SEASON3B::CNewUIChatLogWindow::Render()
{
    if (RenderBackground() == false)
    {
        return false;
    }

    if (m_bShowChatLog == true)
    {
        if (RenderMessages() == false)
        {
            return false;
        }
    }

    if (RenderFrame() == false)
    {
        return false;
    }

    return true;
}

float SEASON3B::CNewUIChatLogWindow::GetLayerDepth()
{
    return 6.1f;
}

float SEASON3B::CNewUIChatLogWindow::GetKeyEventOrder()
{
    return 8.0f;
}

bool SEASON3B::CNewUIChatLogWindow::CheckFilterText(const type_string& strTestText)
{
    auto vi_filters = m_vecFilters.begin();
    for (; vi_filters != m_vecFilters.end(); vi_filters++)
    {
        if (!vi_filters->empty() && strTestText.find(*vi_filters) != type_string::npos)
        {
            return true;
        }
    }

    return false;
}

void SEASON3B::CNewUIChatLogWindow::UpdateWndSize()
{
    m_WndSize.cx = WND_WIDTH;
    m_WndSize.cy = (SCROLL_MIDDLE_PART_HEIGHT * GetNumberOfShowingLines()) + (SCROLL_TOP_BOTTOM_PART_HEIGHT * 2) +
                   (WND_TOP_BOTTOM_EDGE * 2);
}

void SEASON3B::CNewUIChatLogWindow::UpdateScrollPos()
{
    if (m_EventState == EVENT_SCROLL_BTN_DOWN)
        return;
    m_ScrollBtnPos.x = m_WndPos.x + m_WndSize.cx - SCROLL_BAR_WIDTH - 2 * WND_LEFT_RIGHT_EDGE;
    m_ScrollBtnPos.y = ScrollRail().ThumbTop(GetCurrentRenderEndLine());
}

UI::Chat::ChatViewport SEASON3B::CNewUIChatLogWindow::ChatViewport() const
{
    return {static_cast<int>(m_WndPos.x), static_cast<int>(m_WndPos.y), static_cast<int>(m_WndSize.cy),
            static_cast<int>(WND_LEFT_RIGHT_EDGE), static_cast<int>(FONT_LEADING),
            static_cast<int>(SCROLL_MIDDLE_PART_HEIGHT), static_cast<int>(SCROLL_TOP_BOTTOM_PART_HEIGHT),
            m_nShowingLines, GetCurrentRenderEndLine()};
}

UI::Chat::ChatScrollRail SEASON3B::CNewUIChatLogWindow::ScrollRail() const
{
    const int top = m_WndPos.y - m_WndSize.cy + WND_TOP_BOTTOM_EDGE;
    const int bottom = m_WndPos.y - SCROLL_BTN_HEIGHT - WND_TOP_BOTTOM_EDGE;
    const auto channel = GetCurrentMsgType();
    const int count = channel < NUMBER_OF_TYPES ? static_cast<int>(m_rows[channel].Rows().size()) : 0;
    return {top, bottom, m_nShowingLines, count};
}

void SEASON3B::CNewUIChatLogWindow::AddFilterWord(const type_string& strWord)
{
    if (m_vecFilters.size() > 5)
        return;

    auto vi_filters = m_vecFilters.begin();
    for (; vi_filters != m_vecFilters.end(); vi_filters++)
    {
        if (0 == (*vi_filters).compare(strWord))
        {
            return;
        }
    }

    m_vecFilters.push_back(strWord);
}

void SEASON3B::CNewUIChatLogWindow::ClearAll()
{
    for (int i = TYPE_ALL_MESSAGE; i < NUMBER_OF_TYPES; i++)
    {
        Clear((MESSAGE_TYPE)i);
    }

    m_glyphCache.Clear();
    m_iCurrentRenderEndLine = -1;
}

const SEASON3B::CNewUIChatLogWindow::ChatRows* SEASON3B::CNewUIChatLogWindow::GetMsgs(MESSAGE_TYPE MsgType) const
{
    return MsgType < NUMBER_OF_TYPES ? &m_rows[MsgType].Rows() : nullptr;
}

void SEASON3B::CNewUIChatLogWindow::ChangeMessage(MESSAGE_TYPE MsgType)
{
    m_CurrentRenderMsgType = MsgType;

    auto* pvecMsgs = GetMsgs(GetCurrentMsgType());
    if (pvecMsgs == nullptr)
    {
        return;
    }

    m_iCurrentRenderEndLine = static_cast<int>(pvecMsgs->size()) - 1;
}

SEASON3B::MESSAGE_TYPE SEASON3B::CNewUIChatLogWindow::GetCurrentMsgType() const
{
    return m_CurrentRenderMsgType;
}

void SEASON3B::CNewUIChatLogWindow::ShowChatLog()
{
    m_bShowChatLog = true;

    auto* pvecMsgs = GetMsgs(GetCurrentMsgType());
    if (pvecMsgs == nullptr)
    {
        return;
    }

    m_iCurrentRenderEndLine = static_cast<int>(pvecMsgs->size()) - 1;
}

void SEASON3B::CNewUIChatLogWindow::HideChatLog()
{
    m_bShowChatLog = false;
}
