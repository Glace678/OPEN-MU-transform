//*****************************************************************************
// File: Win.cpp
//*****************************************************************************

#include "stdafx.h"
#include "UI/Widgets/Win.h"
#include "Core/Input/Input.h"
#include "UI/Widgets/Button.h"
#include <algorithm>
#include <cmath>

namespace
{
constexpr int MoveStripArtHeight = 26;

int ScaleStripHeightPx(int artHeightPx)
{
    return (std::max)(1, static_cast<int>(std::lround(artHeightPx * CSprite::ResolutionScaleY())));
}
}  // namespace

CWin::CWin() : m_psprBg(NULL) {}

CWin::~CWin()
{
    Release();
}

void CWin::Create(int nWidth, int nHeight, int nTexID, bool bTile)
{
    Release();

    if (-2 < nTexID)
    {
        m_psprBg = new CSprite;
        m_psprBg->Create(nWidth, nHeight, nTexID, 0, NULL, 0, 0, bTile);
        if (-1 == nTexID)
        {
            m_psprBg->SetAlpha(128);
            m_psprBg->SetColor(0, 0, 0);
        }
    }

    if (m_psprBg)
        m_psprBg->SetCenteredArt(m_centeredArt);
    m_artX = 0.f;
    m_artWidth = static_cast<float>(nWidth);
    m_ptPos.x = m_ptPos.y = 0;
    m_ptHeld = m_ptTemp = m_ptPos;
    // Position and hit testing use device pixels, like SetSizeArt and SetSize.
    m_Size.cx  = int(GetPanelCanvas().W(nWidth) * CSprite::ResolutionScaleX());
    m_Size.cy  = int(nHeight * CSprite::ResolutionScaleY());
    m_bDocking = m_bActive = m_bShow = false;
    m_nState                         = WS_NORMAL;
}

void CWin::Release()
{
    PreRelease();

    CButton* pBtn;
    while (m_BtnList.GetCount())
    {
        pBtn = (CButton*)m_BtnList.RemoveHead();
        pBtn->Release();
    }

    SafeDelete(m_psprBg);
}

UI::Layout::PanelCanvas CWin::GetPanelCanvas() const
{
    return m_centeredArt ? UI::Layout::PanelCanvas::ForRates(CSprite::ResolutionScaleX(), CSprite::ResolutionScaleY())
                         : UI::Layout::PanelCanvas{};
}

void CWin::SetSizeArt(float fWidth, float fHeight, CHANGE_PRAM eChangedPram)
{
    if (eChangedPram & X)
    {
        m_artWidth = fWidth;
        const auto canvas = GetPanelCanvas();
        const float rate = CSprite::ResolutionScaleX();
        m_Size.cx = int(canvas.X(m_artX + fWidth) * rate) - int(canvas.X(m_artX) * rate);
    }
    if (eChangedPram & Y)
        m_Size.cy = int(fHeight * CSprite::ResolutionScaleY());

    if (m_psprBg)
        m_psprBg->SetSizeArt(fWidth, fHeight, eChangedPram);
}

void CWin::SetPosition(int nXCoord, int nYCoord)
{
    SetPositionArt(GetPanelCanvas().InverseX((float)nXCoord / CSprite::ResolutionScaleX()),
                   (float)nYCoord / CSprite::ResolutionScaleY());
}

void CWin::SetPositionArt(float fXCoord, float fYCoord)
{
    m_artX = fXCoord;
    m_ptPos.x = int(GetPanelCanvas().X(fXCoord) * CSprite::ResolutionScaleX());
    m_ptPos.y = int(fYCoord * CSprite::ResolutionScaleY());
    if (m_centeredArt)
        SetSizeArt(m_artWidth, 0.f, X);
    if (m_psprBg)
        m_psprBg->SetPositionArt(fXCoord, fYCoord);
}

void CWin::SetSize(int nWidth, int nHeight, CHANGE_PRAM eChangedPram)
{
    SetSizeArt(static_cast<float>(nWidth), static_cast<float>(nHeight), eChangedPram);
}

bool CWin::CursorInWin(int nArea)
{
    if (!m_bShow)
        return false;

    CInput&  rInput = CInput::Instance();
    RECT     rc     = {0, 0, 0, 0};
    NODE*    position;
    CButton* pBtn;

    switch (nArea)
    {
        case WA_ALL:
            ::SetRect(&rc, m_ptPos.x, m_ptPos.y, m_ptPos.x + m_Size.cx, m_ptPos.y + m_Size.cy);
            if (::PtInRect(&rc, rInput.GetCursorPos()))
                return true;
            break;

        case WA_MOVE:
        {
            const int moveStripPx = ScaleStripHeightPx(MoveStripArtHeight);
            ::SetRect(&rc, m_ptPos.x, m_ptPos.y, m_ptPos.x + m_Size.cx, m_ptPos.y + moveStripPx);
            if (::PtInRect(&rc, rInput.GetCursorPos()))
                return true;
            break;
        }
        case WA_BUTTON:
            position = m_BtnList.GetHeadPosition();
            while (position)
            {
                pBtn = (CButton*)m_BtnList.GetNext(position);
                if (pBtn->CursorInObject())
                    return true;
            }
            if (CursorInButtonlike())
                return true;
            break;
    }

    return false;
}

void CWin::ActiveBtns(bool bActive)
{
    CButton* pBtn;
    NODE*    position = m_BtnList.GetHeadPosition();
    while (position)
    {
        pBtn = (CButton*)m_BtnList.GetNext(position);
        pBtn->SetActive(bActive);
    }
}

void CWin::Show(bool bShow)
{
    if (m_psprBg)
        m_psprBg->Show(bShow);
    m_bShow = bShow;
    if (!m_bShow)
        m_bActive = false;
}

void CWin::Update(double dDeltaTick)
{
    if (!m_bShow)
        return;

    CInput& rInput = CInput::Instance();

    if (rInput.IsLBtnUp())
        m_nState = WS_NORMAL;

    if (m_nState == WS_NORMAL)
    {
        CButton* pBtn;
        NODE*    position = m_BtnList.GetHeadPosition();
        while (position)
        {
            pBtn = (CButton*)m_BtnList.GetNext(position);
            pBtn->Update();
        }
    }
    UpdateWhileShow(dDeltaTick);

    if (!m_bActive)
        return;

    if (rInput.IsLBtnDn())
    {
        if (CursorInWin(WA_MOVE))
        {
            m_ptHeld = rInput.GetCursorPos();
            m_ptTemp = m_ptPos;
            m_nState = WS_MOVE;
        }
    }

    if (WS_MOVE == m_nState)
    {
        m_ptTemp.x += rInput.GetCursorX() - m_ptHeld.x;
        m_ptTemp.y += rInput.GetCursorY() - m_ptHeld.y;
        if (!m_bDocking)
            SetPosition(m_ptTemp.x, m_ptTemp.y);
        m_ptHeld = rInput.GetCursorPos();
    }
    CheckAdditionalState();
    UpdateWhileActive(dDeltaTick);
}

void CWin::Render()
{
    if (m_bShow)
    {
        if (m_psprBg)
            m_psprBg->Render();

        RenderControls();
    }
}

void CWin::RegisterButton(CButton* pBtn)
{
    if (m_centeredArt)
        pBtn->SetCenteredArt(true);
    m_BtnList.AddTail(pBtn);
}

void CWin::RenderButtons()
{
    CButton* pBtn;
    NODE*    position = m_BtnList.GetHeadPosition();
    while (position)
    {
        pBtn = (CButton*)m_BtnList.GetNext(position);
        pBtn->Render();
    }
}
