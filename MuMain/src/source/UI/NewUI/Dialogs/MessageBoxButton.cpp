// Purpose: render and activate a modal button from the same stored rectangle.
// Entry points: SetInfo, IsMouseIn, Update, Render.
// Collaborators: bitmap renderer, font DC and modal focus registration.
#include "stdafx.h"
#include "UI/NewUI/Dialogs/MessageBoxButton.h"
#include "UI/Legacy/UIControls.h"
#include "Core/Platform/GameTextDC.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "UI/NewUI/NewUICommon.h"
SEASON3B::CNewUIMessageBoxButton::CNewUIMessageBoxButton()
{
    m_bEnable = true;

    m_dwTexType = 0;
    m_bounds.x = m_bounds.y = m_bounds.width = m_bounds.height = 0.f;

    m_EventState = EVENT_NONE;
    m_dwSizeType = MSGBOX_BTN_SIZE_OK;

#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_iMoveTextPosX = 0;
    m_iMoveTextPosY = 0;
    m_bClickEffect  = false;
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM
}

SEASON3B::CNewUIMessageBoxButton::~CNewUIMessageBoxButton() {}

bool SEASON3B::CNewUIMessageBoxButton::IsMouseIn()
{
    if (m_bEnable == false)
        return false;

    return SEASON3B::CheckMouseIn(m_bounds.x, m_bounds.y, m_bounds.width, m_bounds.height);
}

#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
void SEASON3B::CNewUIMessageBoxButton::MoveTextPos(int iX, int iY)
{
    m_iMoveTextPosX = iX;
    m_iMoveTextPosY = iY;
}

void SEASON3B::CNewUIMessageBoxButton::SetInfo(DWORD dwTexType, float x, float y, float width, float height,
                                               DWORD dwSizeType, bool bClickEffect)
#else   // KJH_ADD_INGAMESHOP_UI_SYSTEM
void SEASON3B::CNewUIMessageBoxButton::SetInfo(DWORD dwTexType, float x, float y, float width, float height,
                                               DWORD dwSizeType)
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM
{
    m_cancel = dwTexType == CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_CANCEL ||
               dwTexType == CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_CLOSE;
    m_dwTexType  = dwTexType;
    m_dwSizeType = dwSizeType;
    SetPos(x, y);
    m_bounds.width      = std::max(0.f, std::floor(width));
    m_bounds.height     = std::max(0.f, std::floor(height));
#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_bClickEffect = bClickEffect;

    if (m_dwSizeType == MSGBOX_BTN_SIZE_OK)
    {
        m_fButtonWidth  = MSGBOX_BTN_WIDTH;
        m_fButtonHeight = MSGBOX_BTN_HEIGHT;
    }
    else if (m_dwSizeType == MSGBOX_BTN_SIZE_EMPTY)
    {
        m_fButtonWidth  = MSGBOX_BTN_EMPTY_WIDTH;
        m_fButtonHeight = MSGBOX_BTN_EMPTY_HEIGHT;
    }
    else if (m_dwSizeType == MSGBOX_BTN_SIZE_EMPTY_SMALL)
    {
        m_fButtonWidth  = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
        m_fButtonHeight = MSGBOX_BTN_EMPTY_HEIGHT;
    }
    else if (m_dwSizeType == MSGBOX_BTN_SIZE_EMPTY_BIG)
    {
        m_fButtonWidth  = MSGBOX_BTN_EMPTY_BIG_WIDTH;
        m_fButtonHeight = MSGBOX_BTN_EMPTY_HEIGHT;
    }
    else
    {
        m_fButtonWidth  = width;
        m_fButtonHeight = height;
    }
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM
}

void SEASON3B::CNewUIMessageBoxButton::SetText(const wchar_t* strText)
{
    if (strText != nullptr && wcslen(strText) > 0)  // #MG-20: treat nullptr as empty, not crash
    {
        m_strText = strText;
    }
}

void SEASON3B::CNewUIMessageBoxButton::AddBlank(int iAddBlank)
{
    m_bounds.y += iAddBlank;
}

void SEASON3B::CNewUIMessageBoxButton::Update()
{
    if (m_bEnable == false)
        return;

    if (m_EventState == EVENT_NONE && MouseLButtonPush == false && IsMouseIn() == true)
    {
        m_EventState = EVENT_BTN_HOVER;
        return;
    }
    if (m_EventState == EVENT_BTN_HOVER && MouseLButtonPush == false && IsMouseIn() == false)
    {
        m_EventState = EVENT_NONE;
        return;
    }
    if (m_EventState == EVENT_BTN_HOVER)
    {
        if (MouseLButtonPush == true)
        {
            if (IsMouseIn() == true)
            {
                m_EventState = EVENT_BTN_DOWN;
                return;
            }
        }
    }
    if (m_EventState == EVENT_BTN_DOWN && MouseLButtonPush == false)
    {
        m_EventState = EVENT_NONE;
        return;
    }
}

void SEASON3B::CNewUIMessageBoxButton::Render()
{
    PublishDrawnBounds();
    if (m_bEnable == false)
    {
        glColor4f(0.8f, 0.8f, 0.8f, 0.9f);
    }
    else
    {
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    }

    RenderImageQuad();
    if (!m_strText.empty())
        RenderLabel();
}

void SEASON3B::CNewUIMessageBoxButton::RenderImageQuad()
{
#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
    BITMAP_t* pImage = &Bitmaps[m_dwTexType];
    RenderBitmap(m_dwTexType, m_bounds.x, m_bounds.y, m_bounds.width, m_bounds.height, (0.5f / (float)pImage->Width),
                 ((static_cast<float>(m_EventState) * m_fButtonHeight + 0.5f) / (float)pImage->Height),
                 (m_fButtonWidth - 0.5f) / (float)pImage->Width - (0.5f / (float)pImage->Width),
                 (m_fButtonHeight - 0.5f) / (float)pImage->Height - (0.5f / (float)pImage->Height));
#else   //KJH_ADD_INGAMESHOP_UI_SYSTEM
    float fv             = 0.f;
    float fBtnOrigWidth  = 0.f;
    float fBtnOrigHeight = 0.f;

    if (m_dwSizeType == MSGBOX_BTN_SIZE_OK)
    {
        fBtnOrigWidth  = MSGBOX_BTN_WIDTH;
        fBtnOrigHeight = MSGBOX_BTN_HEIGHT;
    }
    else if (m_dwSizeType == MSGBOX_BTN_SIZE_EMPTY)
    {
        fBtnOrigWidth  = MSGBOX_BTN_EMPTY_WIDTH;
        fBtnOrigHeight = MSGBOX_BTN_EMPTY_HEIGHT;
    }
    else if (m_dwSizeType == MSGBOX_BTN_SIZE_EMPTY_SMALL)
    {
        fBtnOrigWidth  = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
        fBtnOrigHeight = MSGBOX_BTN_EMPTY_HEIGHT;
    }
    else if (m_dwSizeType == MSGBOX_BTN_SIZE_EMPTY_BIG)
    {
        fBtnOrigWidth  = MSGBOX_BTN_EMPTY_BIG_WIDTH;
        fBtnOrigHeight = MSGBOX_BTN_EMPTY_HEIGHT;
    }
    if (m_EventState == EVENT_BTN_HOVER)
    {
        fv = m_bounds.height * 1.f / 128.f;
    }
    else if (m_EventState == EVENT_BTN_DOWN)
    {
        fv = m_bounds.height * 2.f / 128.f;
    }
    else
    {
        fv = 0.f;
    }

    if (m_bEnable == false)
    {
        glColor4f(0.6f, 0.6f, 0.6f, 0.6f);
    }

    if (m_dwSizeType == MSGBOX_BTN_SIZE_OK || m_dwSizeType == MSGBOX_BTN_SIZE_EMPTY_SMALL)
    {
        RenderBitmap(m_dwTexType, m_bounds.x, m_bounds.y, m_bounds.width, m_bounds.height,
                     0.f, fv, fBtnOrigWidth / 64.f, fBtnOrigHeight / 128.f);
    }
    else if (m_dwSizeType == MSGBOX_BTN_SIZE_EMPTY)
    {
        RenderBitmap(m_dwTexType, m_bounds.x, m_bounds.y, m_bounds.width, m_bounds.height,
                     0.f, fv, fBtnOrigWidth / 128.f, fBtnOrigHeight / 128.f);
    }
    else if (m_dwSizeType == MSGBOX_BTN_SIZE_EMPTY_BIG)
    {
        RenderBitmap(m_dwTexType, m_bounds.x, m_bounds.y, m_bounds.width, m_bounds.height,
                     0.f, fv, fBtnOrigWidth / 256.f, fBtnOrigHeight / 128.f);
    }
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM

}

void SEASON3B::CNewUIMessageBoxButton::RenderLabel()
{
#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
        SIZE Fontsize;

        g_pRenderText->SetFont(g_hFont);

        if (m_bEnable == false)
        {
            g_pRenderText->SetTextColor(128, 128, 128, 255);
        }
        else
        {
            g_pRenderText->SetTextColor(255, 255, 255, 255);
        }

        g_pRenderText->SetBgColor(0);

        MuGameTextExtent(g_pRenderText->GetFontDC(), m_strText.c_str(), m_strText.size(), &Fontsize);

        Fontsize.cx = Fontsize.cx / ((float)WindowWidth / REFERENCE_WIDTH);
        Fontsize.cy = Fontsize.cy / ((float)WindowHeight / REFERENCE_HEIGHT);

        int x = m_bounds.x + ((m_bounds.width / 2) - (Fontsize.cx / 2));
        int y = m_bounds.y + ((m_bounds.height / 2) - (Fontsize.cy / 2));

        if ((m_bClickEffect == true) && (m_EventState == EVENT_BTN_DOWN))
        {
            g_pRenderText->RenderText(x + m_iMoveTextPosX + 1, y + m_iMoveTextPosY + 1, m_strText.c_str());
        }
        else
        {
            g_pRenderText->RenderText(x + m_iMoveTextPosX, y + m_iMoveTextPosY, m_strText.c_str());
        }
#else   // KJH_ADD_INGAMESHOP_UI_SYSTEM
        int    x;
        SIZE   TextSize;
        size_t TextExtentWidth;

        MuGameTextExtent(g_pRenderText->GetFontDC(), m_strText.c_str(), m_strText.size(), &TextSize);
        TextExtentWidth = (size_t)(TextSize.cx / g_fScreenRate_x);

        g_pRenderText->SetFont(g_hFont);
        g_pRenderText->SetTextColor(255, 255, 255, 255);
        g_pRenderText->SetBgColor(0);

        x = m_bounds.x + (m_bounds.width / 2) - (TextExtentWidth / 2);

        g_pRenderText->RenderText(x, m_bounds.y + 10, m_strText.c_str());
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM
}
