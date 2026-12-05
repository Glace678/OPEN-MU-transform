//*****************************************************************************
// File: NewUINPCDialogue.cpp
//*****************************************************************************

#include "stdafx.h"
#include "Core/Platform/BundledFonts.h"
#include "UI/NewUI/SidePanel.h"
#include "UI/NewUI/NPCs/NewUINPCDialogue.h"
#include "Network/Server/PacketBoundsGuards.h"
#include "I18N/All.h"

#include "Core/Platform/CrtDbg.h"
#include "Audio/DSPlaySound.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Dialogs/NewUIChatCommandWindow.h"
#include "Network/Server/ChronicleReader.h"

using namespace SEASON3B;

#define ND_NPC_MAX_LINE_PER_PAGE      7
#define ND_SEL_TEXT_MAX_LINE_PER_PAGE 11
#define ND_TEXT_GAP                   15

CNewUINPCDialogue::CNewUINPCDialogue()
{
    m_pNewUIMng = NULL;
    m_Pos.x = m_Pos.y   = 0;
    m_nSelNPCPage       = 0;
    m_nMaxNPCPage       = 0;
    m_nSelTextCount     = 0;
    m_nSelSelText       = 0;
    m_nSelSelTextPage   = 0;
    m_nMaxSelTextPage   = 0;
    m_eLowerView        = NON_SEL_TEXTS_MODE;
    m_bQuestListMode    = false;
    m_dwCurDlgIndex     = 0;
    m_bCanClick         = false;
    m_dwContributePoint = 0;
    ::memset(m_aszNPCWords, 0, sizeof(m_aszNPCWords));
    ::memset(m_aszSelTexts, 0, sizeof(m_aszSelTexts));
    ::memset(m_anSelTextLine, 0, sizeof(m_anSelTextLine));
    ::memset(m_anSelTextLinePerPage, 0, sizeof(m_anSelTextLinePerPage));
    ::memset(m_anSelTextCountPerPage, 0, sizeof(m_anSelTextCountPerPage));
    ::memset(m_adwQuestIndex, 0, sizeof(m_adwQuestIndex));
}

CNewUINPCDialogue::~CNewUINPCDialogue()
{
    Release();
}

bool CNewUINPCDialogue::Create(CNewUIManager* pNewUIMng, int x, int y)
{
    if (NULL == pNewUIMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_NPC_DIALOGUE, this);

    SetPos(x, y);
    LoadImages();

    m_btnProgressL.ChangeButtonImgState(true, IMAGE_ND_BTN_L);
    m_btnProgressR.ChangeButtonImgState(true, IMAGE_ND_BTN_R);

    m_btnSelTextL.ChangeButtonImgState(true, IMAGE_ND_BTN_L);
    m_btnSelTextR.ChangeButtonImgState(true, IMAGE_ND_BTN_R);

    m_btnClose.ChangeButtonImgState(true, IMAGE_ND_BTN_CLOSE);
    m_btnClose.ChangeToolTipText(&I18N::Game::Close388, true);

    m_nSelTextCount  = 0;
    m_bQuestListMode = false;

    Show(false);

    return true;
}

void CNewUINPCDialogue::Release()
{
    if (m_pNewUIMng)
    {
        UnloadImages();
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
}

void CNewUINPCDialogue::SetPos(int x, int y)
{
    m_Pos.x = x;
    m_Pos.y = y;

}

UI::Layout::SidePanel CNewUINPCDialogue::Panel() const
{
    return UI::Layout::SidePanel(m_Pos.x + ND_WIDTH);
}

void CNewUINPCDialogue::PlacePanelButtons()
{
    const auto panel = Panel();
    panel.Button(m_btnProgressL, m_Pos.x + 131, m_Pos.y + 165, 17, 18);
    panel.Button(m_btnProgressR, m_Pos.x + 153, m_Pos.y + 165, 17, 18);
    panel.Button(m_btnSelTextL, m_Pos.x + 131, m_Pos.y + 372, 17, 18);
    panel.Button(m_btnSelTextR, m_Pos.x + 153, m_Pos.y + 372, 17, 18);
    panel.Button(m_btnClose, m_Pos.x + 13, m_Pos.y + 392, 36, 29);
}

bool CNewUINPCDialogue::UpdateMouseEvent()
{
    PlacePanelButtons();
    RefreshTextLayout();
    if (ProcessBtns())
        return false;

    if (UpdateSelTextMouseEvent())
        return false;

    if (Panel().Hit(m_Pos.x, m_Pos.y, ND_WIDTH, ND_HEIGHT))
        return false;

    return true;
}

bool CNewUINPCDialogue::ProcessBtns()
{
    if (m_btnClose.UpdateMouseEvent())
    {
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_NPC_DIALOGUE);
        return true;
    }
    // Top-right corner close "X" (shared frame): hides + swallows the click.
    else if (Panel().CloseCorner(*g_pNewUISystem, m_Pos.x, m_Pos.y, SEASON3B::INTERFACE_NPC_DIALOGUE))
        return true;
    else if (Panel().Hit(m_Pos.x + 45, m_Pos.y + 34, 100, 18) && SEASON3B::IsRelease(VK_LBUTTON))
    {
        ::PlayBuffer(SOUND_CLICK01);
        g_pNewUISystem->Show(SEASON3B::INTERFACE_COMMAND_LIST);
        if (g_pChatCommandWindow)
            g_pChatCommandWindow->OpenChronicle(Network::Chronicle::Journal().Panel()[0].empty());
        return true;
    }
    else if (m_btnProgressR.UpdateMouseEvent())
    {
        if (m_nSelNPCPage < m_nMaxNPCPage)
            ++m_nSelNPCPage;
        if (m_nSelNPCPage == m_nMaxNPCPage)
        {
            if (NON_SEL_TEXTS_MODE == m_eLowerView)
                m_eLowerView = SEL_TEXTS_MODE;
        }

        ::PlayBuffer(SOUND_CLICK01);

        if (m_nSelNPCPage == m_nMaxNPCPage && NON_SEL_TEXTS_MODE != m_eLowerView)
            m_btnProgressR.Lock();
        if (0 != m_nMaxNPCPage)
            m_btnProgressL.UnLock();

        return true;
    }
    else if (m_btnProgressL.UpdateMouseEvent())
    {
        if (m_nSelNPCPage > 0)
            --m_nSelNPCPage;
        ::PlayBuffer(SOUND_CLICK01);

        if (0 == m_nSelNPCPage)
            m_btnProgressL.Lock();
        m_btnProgressR.UnLock();

        return true;
    }
    else if (m_btnSelTextR.UpdateMouseEvent())
    {
        if (m_nSelSelTextPage < m_nMaxSelTextPage)
            ++m_nSelSelTextPage;
        ::PlayBuffer(SOUND_CLICK01);

        if (m_nSelSelTextPage == m_nMaxSelTextPage)
            m_btnSelTextR.Lock();
        if (0 != m_nMaxSelTextPage)
            m_btnSelTextL.UnLock();

        return true;
    }
    else if (m_btnSelTextL.UpdateMouseEvent())
    {
        if (m_nSelSelTextPage > 0)
            --m_nSelSelTextPage;
        ::PlayBuffer(SOUND_CLICK01);

        if (0 == m_nSelSelTextPage)
            m_btnSelTextL.Lock();
        m_btnSelTextR.UnLock();

        return true;
    }

    return false;
}

bool CNewUINPCDialogue::UpdateSelTextMouseEvent()
{
    if (SEL_TEXTS_MODE != m_eLowerView || !m_bCanClick)
        return false;

    m_nSelSelText = 0;
    if (MouseX < Panel().X(m_Pos.x + 11) || MouseX >= Panel().X(m_Pos.x + 179))
        return false;

    int i;

    int nStartSelText = 0;
    for (i = 0; i < m_nSelSelTextPage; ++i)
        nStartSelText += m_anSelTextCountPerPage[i];

    int nEndSelText = nStartSelText + m_anSelTextCountPerPage[m_nSelSelTextPage];

    int nTopY;
    int nBottomY = m_Pos.y + 203;
    for (i = nStartSelText; i < nEndSelText; ++i)
    {
        nTopY = nBottomY;
        nBottomY += m_anSelTextLine[i] * ND_TEXT_GAP;

        if (nTopY <= MouseY && MouseY < nBottomY)
        {
            m_nSelSelText = i + 1;
            if (SEASON3B::IsRelease(VK_LBUTTON))
            {
                m_bCanClick = false;
                ProcessSelTextResult();
                ::PlayBuffer(SOUND_CLICK01);
                return true;
            }
            break;
        }
    }

    return false;
}

bool CNewUINPCDialogue::UpdateKeyEvent()
{
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPC_DIALOGUE))
    {
        if (SEASON3B::IsPress(VK_ESCAPE))
        {
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_NPC_DIALOGUE);
            return false;
        }
    }

    return true;
}

bool CNewUINPCDialogue::Update()
{
    return true;
}

bool CNewUINPCDialogue::Render()
{
    PlacePanelButtons();
    RefreshTextLayout();
    ::EnableAlphaTest();

    ::glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    RenderBackImage();
    RenderSelTextBlock();
    RenderText();
    RenderContributePoint();

    if (!m_btnProgressL.IsLock())
        m_btnProgressL.Render();
    if (!m_btnProgressR.IsLock())
        m_btnProgressR.Render();

    if (!m_btnSelTextL.IsLock())
        m_btnSelTextL.Render();
    if (!m_btnSelTextR.IsLock())
        m_btnSelTextR.Render();

    m_btnClose.Render();

    ::DisableAlphaBlend();

    return true;
}

void CNewUINPCDialogue::RenderBackImage()
{
    Panel().Image(IMAGE_ND_BACK, m_Pos.x, m_Pos.y, float(ND_WIDTH), float(ND_HEIGHT));
    Panel().Image(IMAGE_ND_TOP, m_Pos.x, m_Pos.y, float(ND_WIDTH), 64.f);
    Panel().Image(IMAGE_ND_LEFT, m_Pos.x, m_Pos.y + 64, 21.f, 320.f);
    Panel().Image(IMAGE_ND_RIGHT, m_Pos.x + ND_WIDTH - 21, m_Pos.y + 64, 21.f, 320.f);
    Panel().Image(IMAGE_ND_BOTTOM, m_Pos.x, m_Pos.y + ND_HEIGHT - 45, float(ND_WIDTH), 45.f);

    Panel().Image(IMAGE_ND_LINE, m_Pos.x + 1, m_Pos.y + 181, 188.f, 21.f);
}

void CNewUINPCDialogue::RenderSelTextBlock()
{
    if (SEL_TEXTS_MODE != m_eLowerView)
        return;

    if (0 == m_nSelSelText)
        return;

    int i;

    int nStartSelText = 0;
    for (i = 0; i < m_nSelSelTextPage; ++i)
        nStartSelText += m_anSelTextCountPerPage[i];

    int nBlockPosY = m_Pos.y + 203;

    for (i = nStartSelText; i < m_nSelSelText - 1; ++i)
        nBlockPosY += ND_TEXT_GAP * m_anSelTextLine[i];

    ::glColor4f(0.5f, 0.7f, 0.3f, 0.5f);
    Panel().Color(m_Pos.x + 11, nBlockPosY, 168.f, ND_TEXT_GAP * m_anSelTextLine[m_nSelSelText - 1]);
    ::EndRenderColor();
}

void CNewUINPCDialogue::RenderText()
{
    g_pRenderText->SetFont(g_hFontBold);
    g_pRenderText->SetBgColor(0);

    g_pRenderText->SetTextColor(150, 255, 240, 255);
    Panel().Text(m_Pos.x, m_Pos.y + 12, g_QuestMng.GetNPCName(), ND_WIDTH, 0, RT3_SORT_CENTER);

    const int  bx   = m_Pos.x + 45;
    const int  by   = m_Pos.y + 34;
    const bool over = Panel().Hit(bx, by, 100, 18);
    ::glColor4ub(over ? 214 : 125, over ? 180 : 98, over ? 117 : 56, 255);
    Panel().Color(float(bx), float(by), 100.f, 18.f);
    ::glColor4ub(over ? 58 : 34, over ? 48 : 32, over ? 36 : 38, 248);
    Panel().Color(float(bx + 1), float(by + 1), 98.f, 16.f);
    ::EndRenderColor();
    ::glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetTextColor(253, 211, 136, 255);
    Panel().Text(bx + 2, by + 2, I18N::Chronicle::Title, 96, 14, RT3_SORT_CENTER);

    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetTextColor(255, 230, 210, 255);
    int i;
    for (i = 0; i < ND_NPC_MAX_LINE_PER_PAGE; ++i)
        Panel().Text(m_Pos.x + 13, m_Pos.y + 59 + (ND_TEXT_GAP * i),
                                  m_aszNPCWords[i + ND_NPC_MAX_LINE_PER_PAGE * m_nSelNPCPage], 0, 0, RT3_SORT_LEFT);

    if (SEL_TEXTS_MODE == m_eLowerView)
    {
        g_pRenderText->SetTextColor(255, 230, 210, 255);

        int nStartSelTextLine = 0;
        for (i = 0; i < m_nSelSelTextPage; ++i)
            nStartSelTextLine += m_anSelTextLinePerPage[i];

        for (i = 0; i < m_anSelTextLinePerPage[m_nSelSelTextPage]; ++i)
            Panel().Text(m_Pos.x + 13, m_Pos.y + 207 + (ND_TEXT_GAP * i),
                                      m_aszSelTexts[nStartSelTextLine + i], 0, 0, RT3_SORT_LEFT);
    }
}

void CNewUINPCDialogue::RenderContributePoint()
{
    if ((543 == g_QuestMng.GetNPCIndex() && 1 == Hero->m_byGensInfluence) ||
        (544 == g_QuestMng.GetNPCIndex() && 2 == Hero->m_byGensInfluence))
    {
        Panel().Image(IMAGE_ND_CONTRIBUTE_BG, m_Pos.x + 11, m_Pos.y + 27, 168.f, 18.f);

        wchar_t szContribute[128] = {};
        swprintf_s(szContribute, _countof(szContribute), I18N::Game::GainContributionU,
                   static_cast<unsigned int>(m_dwContributePoint));
        g_pRenderText->SetTextColor(255, 230, 210, 255);
        Panel().Text(m_Pos.x, m_Pos.y + 30, szContribute, ND_WIDTH, 0, RT3_SORT_CENTER);
    }
}

bool CNewUINPCDialogue::IsVisible() const
{
    return CNewUIObj::IsVisible();
}

float CNewUINPCDialogue::GetLayerDepth()
{
    return 3.1f;
}

void CNewUINPCDialogue::LoadImages()
{
    LoadBitmap(L"Interface\\newui_msgbox_back.jpg", IMAGE_ND_BACK, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back04.tga", IMAGE_ND_TOP, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back02-L.tga", IMAGE_ND_LEFT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back02-R.tga", IMAGE_ND_RIGHT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back03.tga", IMAGE_ND_BOTTOM, GL_LINEAR);

    LoadBitmap(L"Interface\\newui_myquest_Line.tga", IMAGE_ND_LINE, GL_LINEAR);
    LoadBitmap(L"Interface\\Quest_bt_L.tga", IMAGE_ND_BTN_L, GL_LINEAR);
    LoadBitmap(L"Interface\\Quest_bt_R.tga", IMAGE_ND_BTN_R, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_exit_00.tga", IMAGE_ND_BTN_CLOSE, GL_LINEAR);
    LoadBitmap(L"Interface\\Gens_point.tga", IMAGE_ND_CONTRIBUTE_BG, GL_LINEAR);
}

void CNewUINPCDialogue::UnloadImages()
{
    DeleteBitmap(IMAGE_ND_CONTRIBUTE_BG);
    DeleteBitmap(IMAGE_ND_BTN_CLOSE);
    DeleteBitmap(IMAGE_ND_BTN_R);
    DeleteBitmap(IMAGE_ND_BTN_L);
    DeleteBitmap(IMAGE_ND_LINE);

    DeleteBitmap(IMAGE_ND_BOTTOM);
    DeleteBitmap(IMAGE_ND_RIGHT);
    DeleteBitmap(IMAGE_ND_LEFT);
    DeleteBitmap(IMAGE_ND_TOP);
    DeleteBitmap(IMAGE_ND_BACK);
}

void CNewUINPCDialogue::ProcessOpening()
{
    m_bQuestListMode = false;
    SetContents(0);
    ::PlayBuffer(SOUND_INTERFACE01);
}

bool CNewUINPCDialogue::ProcessClosing()
{
    m_dwCurDlgIndex     = 0;
    m_dwContributePoint = 0;
    m_bQuestListMode    = false;
    SocketClient->ToGameServer()->SendCloseNpcRequest();
    ::PlayBuffer(SOUND_CLICK01);
    return true;
}

void CNewUINPCDialogue::SetContents(DWORD dwDlgIndex)
{
    m_dwCurDlgIndex = dwDlgIndex;
    SetCurNPCWords();
    SetCurSelTexts();
    m_bCanClick = true;
    m_btnProgressL.Lock();
    m_btnSelTextL.Lock();
    m_nSelSelText = 0;
}

void CNewUINPCDialogue::RefreshTextLayout()
{
    const int width = Panel().Width(160);
    if (width == m_textWidth && m_textRevision == mu::pixel::Revision())
        return;
    const int wordPage = m_nSelNPCPage;
    const int answerPage = m_nSelSelTextPage;
    if (m_bQuestListMode)
    {
        const int count = m_receivedQuestCount;
        std::array<DWORD, ND_QUEST_INDEX_MAX_COUNT> questIndexes{};
        std::copy_n(m_adwQuestIndex, count, questIndexes.begin());
        SetCurNPCWords(count);
        SetQuestListText(questIndexes.data(), count);
    }
    else
    {
        SetCurNPCWords();
        SetCurSelTexts();
    }

    m_nSelNPCPage = std::clamp(wordPage, 0, m_nMaxNPCPage);
    m_nSelSelTextPage = std::clamp(answerPage, 0, m_nMaxSelTextPage);
    m_nSelSelText = 0;
    m_eLowerView = m_nSelNPCPage == m_nMaxNPCPage ? SEL_TEXTS_MODE : NON_SEL_TEXTS_MODE;

    m_nSelNPCPage > 0 ? m_btnProgressL.UnLock() : m_btnProgressL.Lock();
    m_nSelNPCPage < m_nMaxNPCPage ? m_btnProgressR.UnLock() : m_btnProgressR.Lock();
    m_nSelSelTextPage > 0 ? m_btnSelTextL.UnLock() : m_btnSelTextL.Lock();
    m_nSelSelTextPage < m_nMaxSelTextPage ? m_btnSelTextR.UnLock() : m_btnSelTextR.Lock();
}

void CNewUINPCDialogue::SetCurNPCWords(int nQuestListCount)
{
    m_textWidth = Panel().Width(160);
    m_textRevision = mu::pixel::Revision();
    memset(m_aszNPCWords[0], 0, sizeof(wchar_t) * ND_NPC_LINE_MAX * ND_WORDS_ROW_MAX);

    g_pRenderText->SetFont(g_hFont);
    const wchar_t* pszSrc;
    if (m_bQuestListMode)
        pszSrc = 0 < nQuestListCount ? g_QuestMng.GetWords(1501) : g_QuestMng.GetWords(1502);
    else
        pszSrc = g_QuestMng.GetNPCDlgNPCWords(m_dwCurDlgIndex);

    int nLine = ::DivideStringByPixel(&m_aszNPCWords[0][0], ND_NPC_LINE_MAX, ND_WORDS_ROW_MAX, pszSrc, m_textWidth);

    m_nMaxNPCPage = std::max(0, nLine - 1) / ND_NPC_MAX_LINE_PER_PAGE;
    if (1 <= m_nMaxNPCPage)
    {
        m_eLowerView = NON_SEL_TEXTS_MODE;
        m_btnProgressR.UnLock();
    }
    else
    {
        m_eLowerView = SEL_TEXTS_MODE;
        m_btnProgressR.Lock();
    }

    m_nSelNPCPage = 0;
}

void CNewUINPCDialogue::SetCurSelTexts()
{
    ::memset(m_aszSelTexts[0], 0, sizeof(wchar_t) * ND_SEL_TEXT_LINE_MAX * ND_WORDS_ROW_MAX);
    ::memset(m_anSelTextLine, 0, sizeof(int) * (ND_QUEST_INDEX_MAX_COUNT + 1));

    g_pRenderText->SetFont(g_hFont);

    wchar_t        szAnswer[2 * ND_WORDS_ROW_MAX];
    const wchar_t* pszAnswer;
    int            nSelTextLineSum = 0;
    int            i;
    for (i = 0; i < QM_MAX_ND_ANSWER && i < (ND_QUEST_INDEX_MAX_COUNT + 1); ++i)
    {
        if (nSelTextLineSum >= ND_SEL_TEXT_LINE_MAX)
            break;
        swprintf_s(szAnswer, _countof(szAnswer), L"%d. ", i + 1);
        pszAnswer = g_QuestMng.GetNPCDlgAnswer(m_dwCurDlgIndex, i);
        if (NULL == pszAnswer)
            break;
        wcsncat_s(szAnswer, _countof(szAnswer), pszAnswer, _TRUNCATE);

        const int nMaxRows = (ND_SEL_TEXT_LINE_MAX - nSelTextLineSum >= 2) ? 2 : 1;
        m_anSelTextLine[i] = ::DivideStringByPixel(&m_aszSelTexts[nSelTextLineSum][0], nMaxRows, ND_WORDS_ROW_MAX,
                                                   szAnswer, Panel().Width(160), false);

        nSelTextLineSum += m_anSelTextLine[i];

        if (ND_SEL_TEXT_LINE_MAX <= nSelTextLineSum)
        {
            ++i;
            break;
        }
    }

    m_nSelTextCount = i;

    CalculateSelTextMaxPage(i);
}

void CNewUINPCDialogue::CalculateSelTextMaxPage(int nSelTextCount)
{
    m_nSelSelTextPage = 0;
    m_nMaxSelTextPage = 0;
    ::memset(m_anSelTextLinePerPage, 0, sizeof(int) * ND_SEL_TEXT_PAGE_LIMIT);
    ::memset(m_anSelTextCountPerPage, 0, sizeof(int) * ND_SEL_TEXT_PAGE_LIMIT);

    int i;
    for (i = 0; i < nSelTextCount; ++i)
    {
        ++m_anSelTextCountPerPage[m_nMaxSelTextPage];
        m_anSelTextLinePerPage[m_nMaxSelTextPage] += m_anSelTextLine[i];

        if (m_anSelTextLinePerPage[m_nMaxSelTextPage] > ND_SEL_TEXT_MAX_LINE_PER_PAGE)
        {
            --m_anSelTextCountPerPage[m_nMaxSelTextPage];
            m_anSelTextLinePerPage[m_nMaxSelTextPage] -= m_anSelTextLine[i];
            if (ND_SEL_TEXT_PAGE_LIMIT == ++m_nMaxSelTextPage)
            {
                --m_nMaxSelTextPage;
                break;
            }
            ++m_anSelTextCountPerPage[m_nMaxSelTextPage];
            m_anSelTextLinePerPage[m_nMaxSelTextPage] += m_anSelTextLine[i];
        }
    }

    if (1 <= m_nMaxSelTextPage)
        m_btnSelTextR.UnLock();
    else
        m_btnSelTextR.Lock();
}

void CNewUINPCDialogue::SetQuestListText(DWORD* adwSrcQuestIndex, int nIndexCount)
{
    static_assert(ND_QUEST_INDEX_MAX_COUNT == MuPacketBounds::QuestIndexMaxCount,
                  "ND_QUEST_INDEX_MAX_COUNT drifted from MuPacketBounds::QuestIndexMaxCount");
    _ASSERT(0 <= nIndexCount && nIndexCount <= ND_QUEST_INDEX_MAX_COUNT);
    nIndexCount = MuPacketBounds::ClampQuestIndexCount(adwSrcQuestIndex, nIndexCount);
    m_receivedQuestCount = nIndexCount;

    ::memset(m_adwQuestIndex, 0, sizeof(DWORD) * ND_QUEST_INDEX_MAX_COUNT);
    if (nIndexCount > 0)
        ::memcpy(m_adwQuestIndex, adwSrcQuestIndex, sizeof(DWORD) * nIndexCount);

    m_nSelTextCount = nIndexCount + 1;

    ::memset(m_aszSelTexts[0], 0, sizeof(wchar_t) * ND_SEL_TEXT_LINE_MAX * ND_WORDS_ROW_MAX);
    ::memset(m_anSelTextLine, 0, sizeof(int) * (ND_QUEST_INDEX_MAX_COUNT + 1));

    wchar_t        szSelText[2 * ND_WORDS_ROW_MAX];
    const wchar_t* pszSelText;
    int            nSelTextRow = 0;
    g_pRenderText->SetFont(g_hFont);
    int i;
    for (i = 0; i < m_nSelTextCount; ++i)
    {
        if (nSelTextRow >= ND_SEL_TEXT_LINE_MAX)
            break;
        if (m_nSelTextCount - 1 == i)
        {
            swprintf_s(szSelText, _countof(szSelText), L"%d. ", i + 1);
            pszSelText = g_QuestMng.GetWords(1007);
        }
        else
        {
            swprintf_s(szSelText, _countof(szSelText), L"%d. [Q]", i + 1);
            pszSelText = g_QuestMng.GetSubject(m_adwQuestIndex[i]);
        }

        if (NULL == pszSelText)
            break;
        wcsncat_s(szSelText, _countof(szSelText), pszSelText, _TRUNCATE);

        const int nMaxRows = (ND_SEL_TEXT_LINE_MAX - nSelTextRow >= 2) ? 2 : 1;
        m_anSelTextLine[i] =
            ::DivideStringByPixel(&m_aszSelTexts[nSelTextRow][0], nMaxRows, ND_WORDS_ROW_MAX, szSelText, Panel().Width(160), false);

        nSelTextRow += m_anSelTextLine[i];

        if (ND_SEL_TEXT_LINE_MAX <= nSelTextRow)
        {
            ++i;
            break;
        }
    }

    m_nSelTextCount = i;
    CalculateSelTextMaxPage(i);
}

void CNewUINPCDialogue::SetContributePoint(DWORD dwContributePoint)
{
    if (543 == g_QuestMng.GetNPCIndex() || 544 == g_QuestMng.GetNPCIndex())
        m_dwContributePoint = dwContributePoint;
}

void CNewUINPCDialogue::ProcessSelTextResult()
{
    if (m_bQuestListMode)
    {
        if (m_nSelSelText == m_nSelTextCount)
        {
            m_bQuestListMode = false;
            SetContents(0);
        }
        else
        {
            const DWORD dwSelectedQuest = m_adwQuestIndex[m_nSelSelText - 1];
            const auto  questNumber     = static_cast<uint16_t>(LOWORD(dwSelectedQuest));
            const auto  questGroup      = static_cast<uint16_t>(HIWORD(dwSelectedQuest));
            SocketClient->ToGameServer()->SendQuestSelectRequest(questNumber, questGroup, (BYTE)m_nSelSelText);
        }
    }
    else
    {
        int nAnswerResult = g_QuestMng.GetNPCDlgAnswerResult(m_dwCurDlgIndex, m_nSelSelText - 1);
        if (900 >= nAnswerResult)
        {
            SetContents(nAnswerResult);
        }
        else
        {
            switch (nAnswerResult)
            {
                case 901:
                    SocketClient->ToGameServer()->SendAvailableQuestsRequest();
                    break;

                case 902:
                    SocketClient->ToGameServer()->SendNpcBuffRequest();
                    g_pNewUISystem->Hide(SEASON3B::INTERFACE_NPC_DIALOGUE);
                    break;
                case 903:
                    SocketClient->ToGameServer()->SendGensJoinRequest(GensType::Duprian);
                    break;
                case 904:
                    SocketClient->ToGameServer()->SendGensJoinRequest(GensType::Vanert);
                    break;
                case 905:
                    SocketClient->ToGameServer()->SendGensLeaveRequest();
                    break;
                case 906:
                    SocketClient->ToGameServer()->SendGensRewardRequest(GensType::Duprian);
                    break;
                case 907:
                    SocketClient->ToGameServer()->SendGensRewardRequest(GensType::Vanert);
                    break;

                default:
                    SetContents(999);
            }
        }
    }
}

void CNewUINPCDialogue::ProcessQuestListReceive(DWORD* adwSrcQuestIndex, int nIndexCount)
{
    m_bQuestListMode = true;
    SetCurNPCWords(nIndexCount);
    SetQuestListText(adwSrcQuestIndex, nIndexCount);
    m_bCanClick = true;
    m_btnProgressL.Lock();
    m_btnSelTextL.Lock();
    m_nSelSelText = 0;
}

enum GENS_JOINING_ERR_CODE
{
    GJEC_NONE_ERR = 0,
    GJEC_REG_GENS_ERR,
    GJEC_GENS_SECEDE_DAY_ERR,
    GJEC_REG_GENS_LV_ERR,
    GJEC_REG_GENS_NOT_EQL_GUILDMA_ERR,
    GJEC_NONE_REG_GENS_GUILDMA_ERR,
    GJEC_PARTY,
    GJEC_GUILD_UNION_MASTER
};

void CNewUINPCDialogue::ProcessGensJoiningReceive(BYTE byResult, BYTE byInfluence)
{
    switch (byResult)
    {
        case GJEC_NONE_ERR:
            Hero->m_byGensInfluence = byInfluence;
            SetContents(5);
            break;
        case GJEC_REG_GENS_ERR:
            SetContents(9);
            break;
        case GJEC_GENS_SECEDE_DAY_ERR:
            SetContents(11);
            break;
        case GJEC_REG_GENS_LV_ERR:
            SetContents(8);
            break;
        case GJEC_REG_GENS_NOT_EQL_GUILDMA_ERR:
            SetContents(10);
            break;
        case GJEC_NONE_REG_GENS_GUILDMA_ERR:
            SetContents(12);
            break;
        case GJEC_PARTY:
            SetContents(18);
            break;
        case GJEC_GUILD_UNION_MASTER:
            SetContents(19);
            break;
    }
}

enum GENS_SECEDE_ERR_CODE
{
    GSEC_NONE_ERR = 0,
    GSEC_IS_NOT_REG_GENS,
    GSEC_GUILD_MASTER_CAN_NOT_SECEDE,
    GSEC_IS_NOT_INFLUENCE_NPC
};

enum GENS_REWARD_ERR_CODE
{
    GENS_REWARD_CALL = 0,
    GENS_REWARD_TERM,
    GENS_REWARD_TARGET,
    GENS_REWARD_SPACE,
    GENS_REWARD_ALREADY,
    GENS_REWARD_DIFFERENT,
    GENS_REWARD_NOT_REG,
};

void CNewUINPCDialogue::ProcessGensSecessionReceive(BYTE byResult)
{
    switch (byResult)
    {
        case GSEC_NONE_ERR:
            Hero->m_byGensInfluence = 0;
            SetContents(16);
            break;
        case GSEC_IS_NOT_REG_GENS:
            SetContents(15);
            break;
        case GSEC_GUILD_MASTER_CAN_NOT_SECEDE:
            SetContents(14);
            break;
        case GSEC_IS_NOT_INFLUENCE_NPC:
            SetContents(17);
            break;
    }
}

void CNewUINPCDialogue::ProcessGensRewardReceive(BYTE byResult)
{
    switch (byResult)
    {
        case GENS_REWARD_CALL:
            SetContents(20);
            break;
        case GENS_REWARD_TERM:
            SetContents(21);
            break;
        case GENS_REWARD_TARGET:
            SetContents(22);
            break;
        case GENS_REWARD_SPACE:
            SetContents(23);
            break;
        case GENS_REWARD_ALREADY:
            SetContents(24);
            break;
        case GENS_REWARD_DIFFERENT:
            SetContents(17);
            break;
        case GENS_REWARD_NOT_REG:
            SetContents(25);
            break;
    }
}