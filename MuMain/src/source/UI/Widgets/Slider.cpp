//*****************************************************************************
// File: Slider.cpp
//*****************************************************************************

#include "stdafx.h"
#include "UI/Widgets/Slider.h"
#include "UI/Widgets/GaugeBar.h"
#include "Core/Input/Input.h"

#define SLD_FIRST_SLIDE_DELAY_TIME 500
#define SLD_SLIDE_DELAY_TIME       50

CSlider::CSlider() : m_pGaugeBar(NULL), m_psprBack(NULL) {}

CSlider::~CSlider()
{
    SafeDelete(m_pGaugeBar);
    SafeDelete(m_psprBack);
}

void CSlider::Create(SImgInfo* piiThumb, SImgInfo* piiBack, SImgInfo* piiGauge, RECT* prcGauge, bool bVertical)
{
    if (piiThumb == nullptr || piiBack == nullptr)
        return;

    m_btnThumb.Create(piiThumb->nWidth, piiThumb->nHeight, piiThumb->nTexID);

    CreateBackground(piiBack, piiGauge, prcGauge);

    m_bVertical      = bVertical;
    m_byState        = SLD_STATE_IDLE;
    m_nSlidePos      = 0;
    m_nSlideRange    = 1;
    m_ptPos.x        = 0;
    m_ptPos.y        = 0;
    m_dThumbMoveTime = 0.0;

    int nThumbRange;
    if (m_bVertical)
    {
        nThumbRange = piiBack->nHeight - piiThumb->nHeight;

        m_Size.cx = piiThumb->nWidth;
        m_Size.cy = piiBack->nHeight;
    }
    else
    {
        nThumbRange = piiBack->nWidth - piiThumb->nWidth;

        m_Size.cx = piiBack->nWidth;
        m_Size.cy = piiThumb->nHeight;
    }
    m_nThumbRange = nThumbRange < 0 ? 0 : nThumbRange;
}

void CSlider::CreateBackground(SImgInfo* piiBack, SImgInfo* piiGauge, RECT* prcGauge)
{
    SafeDelete(m_pGaugeBar);
    SafeDelete(m_psprBack);

    if (piiBack == nullptr)
        return;

    if (piiGauge)
    {
        m_pGaugeBar = new CGaugeBar;
        m_pGaugeBar->Create(piiGauge->nWidth, piiGauge->nHeight, piiGauge->nTexID, prcGauge, piiBack->nWidth,
                            piiBack->nHeight, piiBack->nTexID);
    }
    else if (-1 < piiBack->nTexID)
    {
        m_psprBack = new CSprite;
        m_psprBack->Create(piiBack);
    }
}

void CSlider::Release()
{
    m_btnThumb.Release();
    SafeDelete(m_pGaugeBar);
    SafeDelete(m_psprBack);
}

void CSlider::UpdateGaugeValue()
{
    if (m_pGaugeBar)
        m_pGaugeBar->SetValue(m_nSlidePos, m_nSlideRange);
}

void CSlider::SetThumbPosition()
{
    float fThumbPos;
    if (m_bVertical)
    {
        fThumbPos = float(m_ptPos.y) + (float)m_nThumbRange / m_nSlideRange * m_nSlidePos;
        m_btnThumb.SetPositionArt((float)m_ptPos.x, fThumbPos);
    }
    else
    {
        fThumbPos = float(m_ptPos.x) + (float)m_nThumbRange / m_nSlideRange * m_nSlidePos;
        m_btnThumb.SetPositionArt(fThumbPos, (float)m_ptPos.y);
        UpdateGaugeValue();
    }
}

void CSlider::SetPosition(int nXCoord, int nYCoord)
{
    SetPositionArt((float)nXCoord / CSprite::ResolutionScaleX(), (float)nYCoord / CSprite::ResolutionScaleY());
}

void CSlider::SetPositionArt(float fXCoord, float fYCoord)
{
    m_ptPos.x = int(fXCoord);
    m_ptPos.y = int(fYCoord);

    SetThumbPosition();

    if (m_pGaugeBar)
        m_pGaugeBar->SetPositionArt(fXCoord, fYCoord);
    else if (m_psprBack)
        m_psprBack->SetPositionArt(fXCoord, fYCoord);
}

void CSlider::SetSlideRange(int nSlideRange)
{
    m_nSlideRange = MAX(nSlideRange, 1);

    SetThumbPosition();
}

void CSlider::LineUp()
{
    if (m_nSlidePos > 0)
        --m_nSlidePos;

    if (m_bVertical)
    {
        float fThumbYPos = float(m_ptPos.y) + (float)m_nThumbRange / m_nSlideRange * m_nSlidePos;
        m_btnThumb.SetPositionArt((float)m_ptPos.x, fThumbYPos);
    }
    else
    {
        float fThumbXPos = float(m_ptPos.x) + (float)m_nThumbRange / m_nSlideRange * m_nSlidePos;
        m_btnThumb.SetPositionArt(fThumbXPos, (float)m_ptPos.y);
        UpdateGaugeValue();
    }
}

void CSlider::LineDown()
{
    float fThumbPos;
    if (m_nSlidePos < m_nSlideRange)
        ++m_nSlidePos;

    if (m_bVertical)
    {
        if (m_nSlidePos == m_nSlideRange)
            fThumbPos = float(m_ptPos.y + m_nThumbRange);
        else
            fThumbPos = float(m_ptPos.y) + (float)m_nThumbRange / m_nSlideRange * m_nSlidePos;

        m_btnThumb.SetPositionArt((float)m_ptPos.x, fThumbPos);
    }
    else
    {
        if (m_nSlidePos == m_nSlideRange)
            fThumbPos = float(m_ptPos.x + m_nThumbRange);
        else
            fThumbPos = float(m_ptPos.x) + (float)m_nThumbRange / m_nSlideRange * m_nSlidePos;

        m_btnThumb.SetPositionArt(fThumbPos, (float)m_ptPos.y);
        UpdateGaugeValue();
    }
}

void CSlider::Update(double dDeltaTick)
{
    if (!m_btnThumb.IsShow())
        return;

    m_btnThumb.Update();

    if (!m_btnThumb.IsEnable())
        return;

    CInput& rInput = CInput::Instance();
    if (rInput.IsLBtnUp())
    {
        SetThumbPosition();
        m_byState = SLD_STATE_IDLE;
    }

    // All hit-test geometry is art space; convert the device cursor once.
    const int nCursorArtX = int(rInput.GetCursorX() / CSprite::ResolutionScaleX());
    const int nCursorArtY = int(rInput.GetCursorY() / CSprite::ResolutionScaleY());
    const int nThumbArtX  = m_btnThumb.GetXPos() / CSprite::ResolutionScaleX();
    const int nThumbArtY  = m_btnThumb.GetYPos() / CSprite::ResolutionScaleY();
    const int nThumbArtW  = m_btnThumb.GetWidth() / CSprite::ResolutionScaleX();
    const int nThumbArtH  = m_btnThumb.GetHeight() / CSprite::ResolutionScaleY();
    POINT     ptCursor    = {nCursorArtX, nCursorArtY};

    RECT rcUpperThumb, rcUnderThumb;
    if (m_bVertical)
    {
        ::SetRect(&rcUpperThumb, m_ptPos.x, m_ptPos.y, m_ptPos.x + m_Size.cx, nThumbArtY);
        ::SetRect(&rcUnderThumb, m_ptPos.x, nThumbArtY + nThumbArtH, m_ptPos.x + m_Size.cx, m_ptPos.y + m_Size.cy);
    }
    else
    {
        ::SetRect(&rcUpperThumb, m_ptPos.x, m_ptPos.y, nThumbArtX, m_ptPos.y + m_Size.cy);
        ::SetRect(&rcUnderThumb, nThumbArtX + nThumbArtW, m_ptPos.y, m_ptPos.x + m_Size.cx, m_ptPos.y + m_Size.cy);
    }

    if (::PtInRect(&rcUpperThumb, ptCursor))
    {
        m_dThumbMoveStartTime += dDeltaTick;
        if (rInput.IsLBtnHeldDn())
        {
            LineUp();
            m_byState |= SLD_STATE_UP;
            m_dThumbMoveStartTime = 0.0;
        }

        if (m_dThumbMoveStartTime >= SLD_FIRST_SLIDE_DELAY_TIME && m_byState & SLD_STATE_UP)
        {
            m_dThumbMoveTime += dDeltaTick;

            if (m_dThumbMoveTime >= SLD_SLIDE_DELAY_TIME)
            {
                LineUp();
                m_dThumbMoveTime = 0.0;
            }
        }
    }
    else if (::PtInRect(&rcUnderThumb, ptCursor))
    {
        m_dThumbMoveStartTime += dDeltaTick;
        if (rInput.IsLBtnHeldDn())
        {
            LineDown();
            m_byState |= SLD_STATE_DN;
            m_dThumbMoveStartTime = 0.0;
        }

        if (m_dThumbMoveStartTime >= SLD_FIRST_SLIDE_DELAY_TIME && m_byState & SLD_STATE_DN)
        {
            m_dThumbMoveTime += dDeltaTick;

            if (m_dThumbMoveTime >= SLD_SLIDE_DELAY_TIME)
            {
                LineDown();
                m_dThumbMoveTime = 0.0;
            }
        }
    }

    if (m_btnThumb.CursorInObject() && rInput.IsLBtnHeldDn())
    {
        if (m_bVertical)
        {
            m_nCapturePos = ptCursor.y;
            m_nLimitPos   = m_ptPos.y + m_nCapturePos - nThumbArtY;
        }
        else
        {
            m_nCapturePos = ptCursor.x;
            m_nLimitPos   = m_ptPos.x + m_nCapturePos - nThumbArtX;
        }
        m_byState |= SLD_STATE_THUMB_DRG;
    }

    if (m_byState & SLD_STATE_THUMB_DRG)
    {
        int nThumbPos;
        if (m_bVertical)
        {
            if (m_nLimitPos < ptCursor.y && m_nLimitPos + m_nThumbRange > ptCursor.y)
            {
                nThumbPos     = nThumbArtY + ptCursor.y - m_nCapturePos;
                m_nCapturePos = ptCursor.y;
            }
            else if (m_nLimitPos >= ptCursor.y)
            {
                nThumbPos     = m_ptPos.y;
                m_nCapturePos = m_nLimitPos;
            }
            else
            {
                nThumbPos     = m_ptPos.y + m_nThumbRange;
                m_nCapturePos = m_nLimitPos + m_nThumbRange;
            }
            m_btnThumb.SetPositionArt((float)nThumbArtX, (float)nThumbPos);
            //			m_btnThumb.SetAction(BTN_HIGHLIGHT_DOWN, BTN_HIGHLIGHT_DOWN);

            // m_nSlidePos���ϱ�.
            if (m_nThumbRange > 0 && m_nSlideRange > 0)
            {
                float fPixelPerPos = (float)m_nThumbRange / m_nSlideRange;
                m_nSlidePos =
                    int((float(m_btnThumb.GetYPos() / CSprite::ResolutionScaleY() - m_ptPos.y) + (fPixelPerPos / 2)) /
                        fPixelPerPos);
            }
        }
        else
        {
            if (m_nLimitPos < ptCursor.x && m_nLimitPos + m_nThumbRange > ptCursor.x)
            {
                nThumbPos     = nThumbArtX + ptCursor.x - m_nCapturePos;
                m_nCapturePos = ptCursor.x;
            }
            else if (m_nLimitPos >= ptCursor.x)
            {
                nThumbPos     = m_ptPos.x;
                m_nCapturePos = m_nLimitPos;
            }
            else
            {
                nThumbPos     = m_ptPos.x + m_nThumbRange;
                m_nCapturePos = m_nLimitPos + m_nThumbRange;
            }
            m_btnThumb.SetPositionArt((float)nThumbPos, (float)nThumbArtY);
            //			m_btnThumb.SetAction(BTN_HIGHLIGHT_DOWN, BTN_HIGHLIGHT_DOWN);

            if (m_nThumbRange > 0 && m_nSlideRange > 0)
            {
                float fPixelPerPos = (float)m_nThumbRange / m_nSlideRange;
                m_nSlidePos =
                    int((float(m_btnThumb.GetXPos() / CSprite::ResolutionScaleX() - m_ptPos.x) + (fPixelPerPos / 2)) /
                        fPixelPerPos);
                UpdateGaugeValue();
            }
        }  // if (m_bVertical) else�� ��.
    }
}

void CSlider::Render()
{
    if (!m_btnThumb.IsShow())
        return;

    if (m_pGaugeBar)
        m_pGaugeBar->Render();
    else if (m_psprBack)
        m_psprBack->Render();
    m_btnThumb.Render();
}

void CSlider::SetEnable(bool bEnable)
{
    m_btnThumb.SetEnable(bEnable);

    if (!bEnable)
        m_byState = SLD_STATE_IDLE;
}

void CSlider::Show(bool bShow)
{
    m_btnThumb.Show(bShow);
    if (m_pGaugeBar)
        m_pGaugeBar->Show(bShow);
    else if (m_psprBack)
        m_psprBack->Show(bShow);
}

BOOL CSlider::CursorInObject()
{
    if (m_btnThumb.IsShow())
    {
        RECT    rcSlider    = {m_ptPos.x, m_ptPos.y, m_ptPos.x + m_Size.cx, m_ptPos.y + m_Size.cy};
        CInput& rInput      = CInput::Instance();
        POINT   ptCursorArt = {int(rInput.GetCursorX() / CSprite::ResolutionScaleX()),
                               int(rInput.GetCursorY() / CSprite::ResolutionScaleY())};
        return ::PtInRect(&rcSlider, ptCursorArt);
    }

    return FALSE;
}

void CSlider::SetSlidePos(int nSlidePos)
{
    m_nSlidePos = LIMIT(nSlidePos, 0, m_nSlideRange);
    SetThumbPosition();
}