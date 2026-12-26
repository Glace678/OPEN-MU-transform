//*****************************************************************************
// File: GaugeBar.cpp
//
// Desc: implementation of the CGaugeBar class.
//
// producer: Ahn Sang-Kyu
//*****************************************************************************

#include "stdafx.h"

#include <algorithm>
#include <cstdint>

#include "UI/Widgets/GaugeBar.h"
#include "Core/Input/Input.h"
#include "Core/Utilities/UsefulDef.h"

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CGaugeBar::CGaugeBar() : m_gaugeRect{0, 0, 0, 0} {}

CGaugeBar::~CGaugeBar()
{
    Release();
}

void CGaugeBar::Create(int nGaugeWidth, int nGaugeHeight, int nGaugeTexID, const RECT* prcGauge, int nBackWidth,
                       int nBackHeight, int nBackTexID, bool bShortenLeft, float fScaleX, float fScaleY)
{
    Release();

    const int nSizingDatums = bShortenLeft ? SPR_SIZING_DATUMS_LT : SPR_SIZING_DATUMS_RT;

    m_sprGauge.Create(nGaugeWidth, nGaugeHeight, nGaugeTexID, 0, nullptr, 0, 0, true, nSizingDatums, fScaleX, fScaleY);

    if (prcGauge == nullptr)
    {
        m_gaugeRect = Rect{0, 0, nGaugeWidth, nGaugeHeight};
    }
    else
    {
        m_gaugeRect = ConvertRect(*prcGauge);
        m_sprGauge.SetSizeArt(0, m_gaugeRect.bottom - m_gaugeRect.top, Y);
    }

    if (nBackTexID >= 0)
    {
        m_backgroundSprite = std::make_unique<CSprite>();
        m_backgroundSprite->SetCenteredArt(m_centeredArt);
        m_backgroundSprite->Create(nBackWidth, nBackHeight, nBackTexID, 0, nullptr, 0, 0, false, SPR_SIZING_DATUMS_LT,
                                   fScaleX, fScaleY);
        m_responseSize.reset();
    }
    else if (nBackWidth > 0 && nBackHeight > 0)
    {
        m_responseSize = GaugeSize{nBackWidth, nBackHeight};
        m_backgroundSprite.reset();
    }
    else
    {
        m_responseSize.reset();
        m_backgroundSprite.reset();
    }

    m_artPosX = 0.0f;
    m_artPosY = 0.0f;
}

void CGaugeBar::Release()
{
    m_sprGauge.Release();
    m_backgroundSprite.reset();
    m_responseSize.reset();
    m_artPosX = 0.0f;
    m_artPosY = 0.0f;
}

void CGaugeBar::SetPosition(int nXCoord, int nYCoord)
{
    // Base position is device-space; the gauge rect offsets are art units.
    SetPositionArt(m_sprGauge.GetPanelCanvas().InverseX((float)nXCoord / CSprite::ResolutionScaleX()),
                   (float)nYCoord / CSprite::ResolutionScaleY());
}

void CGaugeBar::SetPositionArt(float fXCoord, float fYCoord)
{
    // Retain art-space origin so getters and hit-testing track live resolution resizes.
    m_artPosX = fXCoord;
    m_artPosY = fYCoord;

    if (m_backgroundSprite)
    {
        m_backgroundSprite->SetPositionArt(fXCoord, fYCoord);
    }

    m_sprGauge.SetPositionArt(fXCoord + m_gaugeRect.left, fYCoord + m_gaugeRect.top);
}

int CGaugeBar::GetXPos() const
{
    if (m_backgroundSprite)
    {
        return m_backgroundSprite->GetXPos();
    }

    return static_cast<int>(m_sprGauge.GetDeviceX(m_artPosX));
}

int CGaugeBar::GetYPos() const
{
    if (m_backgroundSprite)
    {
        return m_backgroundSprite->GetYPos();
    }

    return static_cast<int>(m_artPosY * m_sprGauge.GetScaleY());
}

int CGaugeBar::GetWidth() const
{
    if (m_backgroundSprite)
    {
        return m_backgroundSprite->GetWidth();
    }

    const Rect deviceRect = DeviceRect();
    return deviceRect.right - deviceRect.left;
}

int CGaugeBar::GetHeight() const
{
    if (m_backgroundSprite)
    {
        return m_backgroundSprite->GetHeight();
    }

    const Rect deviceRect = DeviceRect();
    return deviceRect.bottom - deviceRect.top;
}

void CGaugeBar::SetValue(std::uint32_t dwNow, std::uint32_t dwTotal)
{
    const std::uint32_t safeTotal  = std::max<std::uint32_t>(dwTotal, 1u);
    const std::uint32_t clampedNow = std::min<std::uint32_t>(dwNow, safeTotal);
    const int           gaugeWidth = m_gaugeRect.right - m_gaugeRect.left;

    int nNowSize = static_cast<int>((static_cast<std::uint64_t>(clampedNow) * gaugeWidth) / safeTotal);

    if (IS_SIZING_DATUMS_R(m_sprGauge.GetSizingDatums()))
    {
        nNowSize += m_sprGauge.GetTexWidth() - gaugeWidth;
    }

    m_sprGauge.SetSizeArt(static_cast<float>(nNowSize), 0, X);
}

bool CGaugeBar::CursorInObject()
{
    if (!IsShow())
    {
        return false;
    }

    if (m_backgroundSprite)
    {
        return m_backgroundSprite->CursorInObject() != FALSE;
    }

    const Rect deviceRect = DeviceRect();
    const auto cursorPos  = CInput::Instance().GetCursorPos();
    return Contains(deviceRect, cursorPos.x, cursorPos.y);
}

void CGaugeBar::SetAlpha(std::uint8_t byAlpha)
{
    if (m_backgroundSprite)
    {
        m_backgroundSprite->SetAlpha(static_cast<BYTE>(byAlpha));
    }

    m_sprGauge.SetAlpha(static_cast<BYTE>(byAlpha));
}

void CGaugeBar::SetColor(std::uint8_t byRed, std::uint8_t byGreen, std::uint8_t byBlue)
{
    m_sprGauge.SetColor(static_cast<BYTE>(byRed), static_cast<BYTE>(byGreen), static_cast<BYTE>(byBlue));
}

void CGaugeBar::Show(bool bShow)
{
    if (m_backgroundSprite)
    {
        m_backgroundSprite->Show(bShow);
    }
    m_sprGauge.Show(bShow);
}

void CGaugeBar::Render()
{
    if (m_backgroundSprite)
    {
        m_backgroundSprite->Render();
    }
    m_sprGauge.Render();
}

CGaugeBar::Rect CGaugeBar::ActiveArtRect() const
{
    if (m_responseSize)
    {
        return Rect{0, 0, m_responseSize->width, m_responseSize->height};
    }

    return m_gaugeRect;
}

CGaugeBar::Rect CGaugeBar::DeviceRect() const
{
    const Rect  artRect = ActiveArtRect();
    const float scaleY  = m_sprGauge.GetScaleY();

    // Derive half-open device bounds directly from CSprite::GetDeviceX so
    // centered widescreen PanelCanvas offsets and resizes match CSprite::Render.
    return Rect{
        static_cast<int>(m_sprGauge.GetDeviceX(m_artPosX + static_cast<float>(artRect.left))),
        static_cast<int>((m_artPosY + static_cast<float>(artRect.top)) * scaleY),
        static_cast<int>(m_sprGauge.GetDeviceX(m_artPosX + static_cast<float>(artRect.right))),
        static_cast<int>((m_artPosY + static_cast<float>(artRect.bottom)) * scaleY),
    };
}

CGaugeBar::Rect CGaugeBar::ConvertRect(const RECT& source)
{
    return Rect{source.left, source.top, source.right, source.bottom};
}

bool CGaugeBar::Contains(const Rect& rect, long x, long y)
{
    return (x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom);
}