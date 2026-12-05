// NewUIHeroPositionInfo.cpp: implementation of the CNewUIHeroPositionInfo class.
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "Core/Platform/GameTextDC.h"
#include "UI/NewUI/HUD/NewUIHeroPositionInfo.h"
#include "UI/Widgets/PanelCanvas.h"
#include "I18N/All.h"

#include "Audio/DSPlaySound.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/MapManager.h"
#include "MUHelper/MuHelper.h"
#include <cmath>

using namespace SEASON3B;

CNewUIHeroPositionInfo::CNewUIHeroPositionInfo()
{
    m_pNewUIMng = NULL;
    m_Pos.x = m_Pos.y   = 0;
    m_CurHeroPosition.x = m_CurHeroPosition.y = 0;
}

CNewUIHeroPositionInfo::~CNewUIHeroPositionInfo()
{
    Release();
}

//---------------------------------------------------------------------------------------------
// Create
bool CNewUIHeroPositionInfo::Create(CNewUIManager* pNewUIMng, int x, int y)
{
    if (NULL == pNewUIMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_HERO_POSITION_INFO, this);

    SetPos(x, y);
    LoadImages();

    SetButtonInfo(&m_BtnConfig, IMAGE_HERO_POSITION_INFO_BASE_WINDOW + 3, x + MapPlateWidth + 41, y, 18, 13, 1, 0, 1, 1u,
                  nullptr, &I18N::Game::OfficialMUHelperSetting, 0);

    SetButtonInfo(&m_BtnStart, IMAGE_HERO_POSITION_INFO_BASE_WINDOW + 4, x + MapPlateWidth + 59, y, 18, 13, 1, 0, 1, 1u,
                  nullptr, &I18N::Game::StartOfficialMUHelper, 0);

    SetButtonInfo(&m_BtnStop, IMAGE_HERO_POSITION_INFO_BASE_WINDOW + 5, x + MapPlateWidth + 59, y, 18, 13, 1, 0, 1, 1u,
                  nullptr, &I18N::Game::StopOfficialMUHelper, 0);

    MoveTextTipPos(&m_BtnConfig, -20, 9);
    MoveTextTipPos(&m_BtnStart, -20, 9);
    MoveTextTipPos(&m_BtnStop, -20, 9);

    Show(true);

    return true;
}

void CNewUIHeroPositionInfo::Release()
{
    UnloadImages();

    if (m_pNewUIMng)
    {
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
}

void CNewUIHeroPositionInfo::SetPos(int x, int y)
{
    m_Pos.x = x;
    m_Pos.y = y;
}

int CNewUIHeroPositionInfo::PlateX(float localX) const
{
    const auto canvas = UI::Layout::PanelCanvas::ForRates(g_fScreenRate_x, g_fScreenRate_y);
    return m_Pos.x + static_cast<int>(std::lround(canvas.W(localX)));
}

void CNewUIHeroPositionInfo::PlaceButtons()
{
    constexpr int buttonWidth = 18, buttonHeight = 13;
    const auto place = [this](CNewUIButton& button, int x)
    {
        const int left = PlateX(x);
        button.SetSourceSize(buttonWidth, buttonHeight);
        button.ChangeButtonInfo(left, m_Pos.y, PlateX(x + buttonWidth) - left, buttonHeight);
    };
    place(m_BtnConfig, MapPlateWidth + 41);
    place(m_BtnStart, MapPlateWidth + 59);
    place(m_BtnStop, MapPlateWidth + 59);
}

bool CNewUIHeroPositionInfo::BtnProcess()
{
    if (m_BtnConfig.UpdateMouseEvent())
    {
        g_pNewUISystem->Toggle(SEASON3B::INTERFACE_MUHELPER);
        PlayBuffer(SOUND_CLICK01);
        return true;
    }

    if (m_BtnStart.UpdateMouseEvent())
    {
        MUHelper::g_MuHelper.Toggle();

        PlayBuffer(SOUND_CLICK01);
        return true;
    }

    return false;
}

bool CNewUIHeroPositionInfo::UpdateMouseEvent()
{
    PlaceButtons();
    if (true == BtnProcess())
    {
        return false;
    }

    const int width = PlateX(HERO_POSITION_INFO_BASEA_WINDOW_WIDTH + MapPlateWidth + 73) - m_Pos.x;

    if (CheckMouseIn(m_Pos.x, m_Pos.y, width, HERO_POSITION_INFO_BASE_WINDOW_HEIGHT))
    {
        return false;
    }

    return true;
}

bool CNewUIHeroPositionInfo::UpdateKeyEvent()
{
    return true;
}

bool CNewUIHeroPositionInfo::Update()
{
    if ((IsVisible() == true) && (Hero != NULL))
    {
        m_CurHeroPosition.x = (Hero->PositionX);
        m_CurHeroPosition.y = (Hero->PositionY);
    }

    return true;
}

bool CNewUIHeroPositionInfo::Render()
{
    PlaceButtons();
    EnableAlphaTest();
    glColor4f(1.f, 1.f, 1.f, 1.f);

    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetBgColor(0, 0, 0, 0);

    constexpr float leftWidth = HERO_POSITION_INFO_BASEA_WINDOW_WIDTH;
    constexpr float rightWidth = 73.f;
    constexpr float height = HERO_POSITION_INFO_BASE_WINDOW_HEIGHT;
    const float middle = PlateX(leftWidth);
    const float end = PlateX(leftWidth + MapPlateWidth);
    RenderImageStretch(IMAGE_HERO_POSITION_INFO_BASE_WINDOW, m_Pos.x, m_Pos.y, middle - m_Pos.x, height,
                       0.f, 0.f, leftWidth, height);
    RenderImage(IMAGE_HERO_POSITION_INFO_BASE_WINDOW + 1, middle, m_Pos.y, end - middle, height,
                0.1f, 0.f, 22.4f / 32.f, 25.f / 32.f);
    RenderImageStretch(IMAGE_HERO_POSITION_INFO_BASE_WINDOW + 2, end, m_Pos.y, PlateX(leftWidth + MapPlateWidth + rightWidth) - end,
                       20.f, 0.f, 0.f, rightWidth, 20.f);
    //--
    m_BtnConfig.Render();

    MUHelper::g_MuHelper.IsActive() ? m_BtnStop.Render() : m_BtnStart.Render();
    //--
    RenderPositionText();

    DisableAlphaBlend();
    return true;
}

void CNewUIHeroPositionInfo::RenderPositionText()
{
    // The middle texture's borders are at rows 1 and 14; the rest of its
    // 25-pixel height is shadow/transparent padding, not the text panel.
    constexpr float textPanelTop       = 2.f;
    constexpr float textPanelHeight    = 12.f;
    constexpr int   textInset          = 10;
    constexpr int   textWidthExtension = 20;
    wchar_t         text[255]{};
    mu_swprintf_s(text, L"%ls (%d, %d)", gMapManager.GetMapName(gMapManager.WorldActive), m_CurHeroPosition.x,
                  m_CurHeroPosition.y);

    const int left = PlateX(textInset);
    g_pRenderText->RenderText(left, m_Pos.y + textPanelTop, text, PlateX(textInset + MapPlateWidth + textWidthExtension) - left,
                              textPanelHeight, RT3_SORT_CENTER_FIT);
}

float CNewUIHeroPositionInfo::GetLayerDepth()
{
    return 4.3f;
}

void CNewUIHeroPositionInfo::OpenningProcess() {}

void CNewUIHeroPositionInfo::ClosingProcess() {}

void CNewUIHeroPositionInfo::SetCurHeroPosition(int x, int y)
{
    m_CurHeroPosition.x = x;
    m_CurHeroPosition.y = y;
}

void CNewUIHeroPositionInfo::LoadImages()
{
    LoadBitmap(L"Interface\\Minimap_positionA.tga", IMAGE_HERO_POSITION_INFO_BASE_WINDOW, GL_LINEAR);
    LoadBitmap(L"Interface\\Minimap_positionB.tga", IMAGE_HERO_POSITION_INFO_BASE_WINDOW + 1, GL_LINEAR);
    LoadBitmap(L"Interface\\MacroUI\\Minimap_positionC.tga", IMAGE_HERO_POSITION_INFO_BASE_WINDOW + 2, GL_LINEAR);
    LoadBitmap(L"Interface\\MacroUI\\MacroUI_Setup.tga", IMAGE_HERO_POSITION_INFO_BASE_WINDOW + 3, GL_LINEAR);
    LoadBitmap(L"Interface\\MacroUI\\MacroUI_Start.tga", IMAGE_HERO_POSITION_INFO_BASE_WINDOW + 4, GL_LINEAR);
    LoadBitmap(L"Interface\\MacroUI\\MacroUI_Stop.tga", IMAGE_HERO_POSITION_INFO_BASE_WINDOW + 5, GL_LINEAR);
}

void CNewUIHeroPositionInfo::UnloadImages()
{
    DeleteBitmap(IMAGE_HERO_POSITION_INFO_BASE_WINDOW);
    DeleteBitmap(IMAGE_HERO_POSITION_INFO_BASE_WINDOW + 1);
    DeleteBitmap(IMAGE_HERO_POSITION_INFO_BASE_WINDOW + 2);
}

void CNewUIHeroPositionInfo::SetButtonInfo(CNewUIButton* m_Btn, int imgindex, int x, int y, int sx, int sy,
                                           bool overflg, bool isimgwidth, bool bClickEffect, bool MoveTxt,
                                           const wchar_t* const* btnameSlot, const wchar_t* const* tooltipSlot,
                                           bool istoppos)
{
    m_Btn->ChangeButtonImgState(1, imgindex, overflg, isimgwidth, bClickEffect);
    m_Btn->ChangeButtonInfo(x, y, sx, sy);

    if (btnameSlot != nullptr)
        m_Btn->ChangeText(btnameSlot);
    if (tooltipSlot != nullptr)
        m_Btn->ChangeToolTipText(tooltipSlot, istoppos);

    if (MoveTxt)
    {
        m_Btn->MoveTextPos(0, -1);
    }
}

void CNewUIHeroPositionInfo::MoveTextTipPos(CNewUIButton* m_Btn, int iX, int iY)
{
    m_Btn->MoveTextTipPos(iX, iY);
}
