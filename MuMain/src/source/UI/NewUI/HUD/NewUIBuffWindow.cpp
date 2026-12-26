// NewUIBuffWindow.cpp: implementation of the CNewUIBuffWindow class.
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "I18N/All.h"

#include <cstring>

#include "UI/NewUI/HUD/NewUIBuffWindow.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/Object/ZzzInventory.h"
#include "UI/Legacy/UIControls.h"
#include "UI/NewUI/Dialogs/NewUICommonMessageBox.h"

using namespace SEASON3B;

namespace
{
const float BUFF_IMG_WIDTH      = 20.0f;
const float BUFF_IMG_HEIGHT     = 28.0f;
const int   BUFF_MAX_LINE_COUNT = 8;
const int   BUFF_IMG_SPACE      = 5;
};

SEASON3B::CNewUIBuffWindow::CNewUIBuffWindow()
{
    m_pNewUIMng = NULL;
    m_Pos.x = m_Pos.y = 0;
}

SEASON3B::CNewUIBuffWindow::~CNewUIBuffWindow()
{
    Release();
}

bool SEASON3B::CNewUIBuffWindow::Create(CNewUIManager* pNewUIMng, int x, int y)
{
    if (NULL == pNewUIMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_BUFF_WINDOW, this);

    SetPos(x, y);

    LoadImages();

    Show(true);

    return true;
}

void SEASON3B::CNewUIBuffWindow::Release()
{
    m_buffOrderCache.Clear();
    m_tooltipCache.Invalidate();

    if (m_pNewUIMng)
    {
        UnloadImages();
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
}

void SEASON3B::CNewUIBuffWindow::SetPos(int x, int y)
{
    m_Pos.x = x;
    m_Pos.y = y;
}

void SEASON3B::CNewUIBuffWindow::SetPos(int iScreenWidth)
{
    if (iScreenWidth == REFERENCE_WIDTH)
    {
        SetPos(220, 15);
    }
    else if (iScreenWidth == 450)
    {
        SetPos(125, 15);
    }
    else if (iScreenWidth == 373)
    {
        SetPos(86, 15);
    }
    else if (iScreenWidth == 260)
    {
        SetPos(30, 15);
    }
    else
    {
        SetPos(220, 15);
    }
}

void SEASON3B::CNewUIBuffWindow::EnsureSortedBuffs()
{
    if (Hero == nullptr)
    {
        m_buffOrderCache.Clear();
        m_tooltipCache.Invalidate();
        return;
    }

    if (m_buffOrderCache.CachedHero() != Hero)
    {
        m_tooltipCache.Invalidate();
    }

    const Buff& heroBuffs = Hero->Object.m_BuffMap;
    m_buffOrderCache.Refresh(Hero, heroBuffs.GetVersion(), heroBuffs.GetBuffMap(),
                             [](eBuffState state) { return g_IsBuffClass(state); });
}

bool SEASON3B::CNewUIBuffWindow::SetDisableRenderBuff(const eBuffState& _BuffState)
{
    return UI::HUD::IsDisabledRenderBuff(_BuffState);
}

bool SEASON3B::CNewUIBuffWindow::UpdateMouseEvent()
{
    float x = 0.0f, y = 0.0f;
    int   buffwidthcount = 0, buffheightcount = 0;

    EnsureSortedBuffs();

    for (eBuffState buff : m_buffOrderCache.SortedBuffs())
    {
        x = m_Pos.x + (buffwidthcount * (BUFF_IMG_WIDTH + BUFF_IMG_SPACE));
        y = m_Pos.y + (buffheightcount * (BUFF_IMG_HEIGHT + BUFF_IMG_SPACE));

        if (SEASON3B::CheckMouseIn(x, y, BUFF_IMG_WIDTH, BUFF_IMG_HEIGHT))
        {
            if (buff == eBuff_InfinityArrow)
            {
                if (SEASON3B::IsRelease(VK_RBUTTON))
                {
                    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CInfinityArrowCancelMsgBoxLayout));
                }
            }
            else if (buff == eBuff_SwellOfMagicPower)
            {
                if (SEASON3B::IsRelease(VK_RBUTTON))
                {
                    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CBuffSwellOfMPCancelMsgBoxLayOut));
                }
            }

            return false;
        }

        if (++buffwidthcount >= BUFF_MAX_LINE_COUNT)
        {
            buffwidthcount = 0;
            ++buffheightcount;
        }
    }
    return true;
}

bool SEASON3B::CNewUIBuffWindow::UpdateKeyEvent()
{
    return true;
}

bool SEASON3B::CNewUIBuffWindow::Update()
{
    return true;
}

bool SEASON3B::CNewUIBuffWindow::Render()
{
    EnableAlphaTest();
    glColor4f(1.f, 1.f, 1.f, 1.f);

    RenderBuffStatus(BUFF_RENDER_ICON);

    RenderBuffStatus(BUFF_RENDER_TOOLTIP);

    DisableAlphaBlend();

    return true;
}

void SEASON3B::CNewUIBuffWindow::RenderBuffStatus(BUFF_RENDER renderstate)
{
    EnsureSortedBuffs();
    if (Hero == nullptr)
    {
        return;
    }

#ifdef _DEBUG
    OBJECT* pHeroObject = &Hero->Object;
#endif  // _DEBUG

    float x = 0.0f, y = 0.0f;
    int   buffwidthcount = 0, buffheightcount = 0;

    for (eBuffState buff : m_buffOrderCache.SortedBuffs())
    {
        x = m_Pos.x + (buffwidthcount * (BUFF_IMG_WIDTH + BUFF_IMG_SPACE));
        y = m_Pos.y + (buffheightcount * (BUFF_IMG_HEIGHT + BUFF_IMG_SPACE));

        if (renderstate == BUFF_RENDER_ICON)
        {
            RenderBuffIcon(buff, x, y, BUFF_IMG_WIDTH, BUFF_IMG_HEIGHT);
#ifdef _DEBUG
            int iBuffReferenceCount = g_CharacterBuffCount(pHeroObject, buff);
            RenderNumber(x + 5, y + 5, iBuffReferenceCount, 1.f);
#endif  //_DEBUG
        }
        else if (renderstate == BUFF_RENDER_TOOLTIP)
        {
            if (SEASON3B::CheckMouseIn(x, y, BUFF_IMG_WIDTH, BUFF_IMG_HEIGHT))
            {
                float      fTooltip_x = x + (BUFF_IMG_WIDTH / 2);
                float      fTooltip_y = y + BUFF_IMG_WIDTH;
                eBuffClass buffclass  = g_IsBuffClass(buff);
                RenderBuffTooltip(buffclass, buff, fTooltip_x, fTooltip_y);
            }
        }

        if (++buffwidthcount >= BUFF_MAX_LINE_COUNT)
        {
            buffwidthcount = 0;
            ++buffheightcount;
        }
    }
}

void SEASON3B::CNewUIBuffWindow::RenderBuffIcon(eBuffState& eBuffType, float x, float y, float width, float height)
{
    int   iWidthIndex, iHeightIndex;
    float u, v;

    if (eBuffType < 81)  // eBuff_Berserker
    {
        iWidthIndex  = (eBuffType - 1) % 10;
        iHeightIndex = (eBuffType - 1) / 10;

        u = iWidthIndex * width / 256.f;
        v = iHeightIndex * height / 256.f;

        RenderBitmap(IMAGE_BUFF_STATUS, x, y, width, height, u, v, width / 256.f, height / 256.f);
    }
    else
    {
        // eBuff_Santa
        iWidthIndex  = (eBuffType - 81) % 10;  // eBuff_Berserker
        iHeightIndex = (eBuffType - 81) / 10;  // eBuff_Berserker

        u = iWidthIndex * width / 256.f;
        v = iHeightIndex * height / 256.f;

        RenderBitmap(IMAGE_BUFF_STATUS2, x, y, width, height, u, v, width / 256.f, height / 256.f);
    }
}

void SEASON3B::CNewUIBuffWindow::RenderBuffTooltip(eBuffClass& eBuffClassType, eBuffState& eBuffType, float x, float y)
{
    (void)eBuffClassType;
    const int64_t     remainingSeconds = TheBuffTimeControl().GetBuffRemainingSeconds(eBuffType);
    const char* const currentLocale    = I18N::GetCurrentLocale();

    m_tooltipCache.Ensure(eBuffType, remainingSeconds, currentLocale, [&](UI::HUD::BuffTooltipCache& cache) {
        std::list<std::wstring> tooltipinfo;
        g_BuffToolTipString(tooltipinfo, eBuffType);

        std::wstring bufftime;
        if (remainingSeconds >= 0)
        {
            g_StringTime(static_cast<DWORD>(remainingSeconds), bufftime, true);
        }

        const int maxDescriptionLines = bufftime.empty() ? UI::HUD::BuffTooltipCache::MaxLines
                                                         : UI::HUD::BuffTooltipCache::MaxLines - 1;
        int lineIndex = 0;
        for (const std::wstring& lineText : tooltipinfo)
        {
            if (lineIndex >= maxDescriptionLines)
            {
                break;
            }
            const int color = (lineIndex == 0) ? TEXT_COLOR_BLUE : TEXT_COLOR_WHITE;
            const int bold  = (lineIndex == 0) ? 1 : 0;
            cache.AppendLine(lineText.c_str(), color, bold);
            ++lineIndex;
        }

        if (!bufftime.empty() && cache.LineCount() < UI::HUD::BuffTooltipCache::MaxLines)
        {
            wchar_t durationLine[UI::HUD::BuffTooltipCache::MaxLineChars] = {};
            swprintf_s(durationLine, UI::HUD::BuffTooltipCache::MaxLineChars,
                       I18N::Game::DurationPeriodS, bufftime.c_str());
            cache.AppendLine(durationLine, TEXT_COLOR_PURPLE, 0);
        }
    });

    const int   lineCount = m_tooltipCache.LineCount();
    const auto& lines     = m_tooltipCache.Lines();
    for (int i = 0; i < lineCount; ++i)
    {
        std::memcpy(TextList[i], lines[i].text, sizeof(lines[i].text));
        TextListColor[i] = lines[i].color;
        TextBold[i]      = lines[i].bold;
    }

    RenderTipTextList(x, y, lineCount, 0);
}

float SEASON3B::CNewUIBuffWindow::GetLayerDepth()  //. 5.3f
{
    return 0.95f;
}

void SEASON3B::CNewUIBuffWindow::OpenningProcess() {}

void SEASON3B::CNewUIBuffWindow::ClosingProcess() {}

void SEASON3B::CNewUIBuffWindow::LoadImages()
{
    LoadBitmap(L"Interface\\newui_statusicon.jpg", IMAGE_BUFF_STATUS, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_statusicon2.jpg", IMAGE_BUFF_STATUS2, GL_LINEAR);
}

void SEASON3B::CNewUIBuffWindow::UnloadImages()
{
    DeleteBitmap(IMAGE_BUFF_STATUS2);
    DeleteBitmap(IMAGE_BUFF_STATUS);
}