#pragma once

#include <set>

#include "Core/Input/Input.h"
#include "UI/Widgets/PanelCanvas.h"
#include "UI/Widgets/UIBaseDef.h"

#define SPR_SIZING_DATUMS_LT  0x00
#define SPR_SIZING_DATUMS_LB  0x01
#define SPR_SIZING_DATUMS_RT  0x02
#define SPR_SIZING_DATUMS_RB  0x03
#define IS_SIZING_DATUMS_R(v) ((v) & 0x02)
#define IS_SIZING_DATUMS_B(v) ((v) & 0x01)

inline float g_fScreenRate_x = 1.0f;
inline float g_fScreenRate_y = 1.0f;

// Headless CSprite geometry/hit-test double matching real CSprite PanelCanvas
// and RefreshAllResolutionScales behavior without OpenGL or texture stores.
class CSprite
{
public:
    CSprite() { Registry().insert(this); }
    virtual ~CSprite() { Registry().erase(this); }

    static float ResolutionScaleX() { return g_fScreenRate_x > 0.0f ? g_fScreenRate_x : 1.0f; }
    static float ResolutionScaleY() { return g_fScreenRate_y > 0.0f ? g_fScreenRate_y : 1.0f; }

    static void RefreshAllResolutionScales()
    {
        for (CSprite* sprite : Registry())
        {
            sprite->m_fScaleX = sprite->m_fArtScaleX * ResolutionScaleX();
            sprite->m_fScaleY = sprite->m_fArtScaleY * ResolutionScaleY();
        }
    }

    void Release() {}

    void Create(int nOrgWidth, int nOrgHeight, int nTexID = -1, int nMaxFrame = 0, SFrameCoord* aFrameCoord = nullptr,
                int nDatumX = 0, int nDatumY = 0, bool bTile = false, int nSizingDatums = SPR_SIZING_DATUMS_LT,
                float fScaleX = 1.0f, float fScaleY = 1.0f)
    {
        (void)nTexID;
        (void)nMaxFrame;
        (void)aFrameCoord;
        (void)nDatumX;
        (void)nDatumY;
        (void)bTile;
        m_fArtScaleX    = (fScaleX != 0.0f) ? fScaleX : 1.0f;
        m_fArtScaleY    = (fScaleY != 0.0f) ? fScaleY : 1.0f;
        m_fScaleX       = m_fArtScaleX * ResolutionScaleX();
        m_fScaleY       = m_fArtScaleY * ResolutionScaleY();
        m_fArtPosX      = 0.0f;
        m_fArtPosY      = 0.0f;
        m_fArtWidth     = static_cast<float>(nOrgWidth);
        m_fArtHeight    = static_cast<float>(nOrgHeight);
        m_nSizingDatums = nSizingDatums;
        m_bShow         = false;
    }

    void SetCenteredArt(bool enabled) { m_centeredArt = enabled; }

    UI::Layout::PanelCanvas GetPanelCanvas() const
    {
        return m_centeredArt ? UI::Layout::PanelCanvas::ForRates(ResolutionScaleX(), ResolutionScaleY())
                             : UI::Layout::PanelCanvas{};
    }

    float GetDeviceX(float artX) const
    {
        const auto canvas = GetPanelCanvas();
        return canvas.X(artX * m_fArtScaleX) * ResolutionScaleX();
    }

    void SetPositionArt(float fXCoord, float fYCoord, CHANGE_PRAM eChangedPram = XY)
    {
        if (eChangedPram & X)
            m_fArtPosX = fXCoord;
        if (eChangedPram & Y)
            m_fArtPosY = fYCoord;
    }

    void SetSizeArt(float fWidth, float fHeight, CHANGE_PRAM eChangedPram = XY)
    {
        if (eChangedPram & X)
            m_fArtWidth = fWidth;
        if (eChangedPram & Y)
            m_fArtHeight = fHeight;
    }

    void SetSize(int nWidth, int nHeight, CHANGE_PRAM eChangedPram = XY)
    {
        SetSizeArt(static_cast<float>(nWidth) / (ResolutionScaleX() * GetPanelCanvas().scaleX),
                   static_cast<float>(nHeight) / ResolutionScaleY(), eChangedPram);
    }

    int GetXPos() const { return static_cast<int>(GetDeviceX(m_fArtPosX)); }
    int GetYPos() const { return static_cast<int>(m_fArtPosY * m_fScaleY); }

    int GetWidth() const
    {
        return m_centeredArt ? static_cast<int>(GetDeviceX(m_fArtPosX + m_fArtWidth)) - GetXPos()
                             : static_cast<int>(m_fArtWidth * m_fScaleX);
    }

    int GetHeight() const
    {
        return m_centeredArt ? static_cast<int>((m_fArtPosY + m_fArtHeight) * m_fScaleY) - GetYPos()
                             : static_cast<int>(m_fArtHeight * m_fScaleY);
    }

    int   GetTexWidth() const { return 0; }
    int   GetSizingDatums() const { return m_nSizingDatums; }
    float GetScaleX() const { return GetPanelCanvas().W(m_fScaleX); }
    float GetScaleY() const { return m_fScaleY; }
    void  SetAlpha(BYTE alpha) { m_alpha = alpha; }
    BYTE  GetAlpha() const { return m_alpha; }
    void  SetColor(BYTE, BYTE, BYTE) {}
    void  Show(bool bShow = true) { m_bShow = bShow; }
    bool  IsShow() const { return m_bShow; }
    void  Render() {}

    BOOL PtInSprite(long lXPos, long lYPos) const
    {
        if (!m_bShow)
            return FALSE;
        const long left   = static_cast<long>(GetDeviceX(m_fArtPosX));
        const long top    = static_cast<long>(m_fArtPosY * m_fScaleY);
        const long right  = static_cast<long>(GetDeviceX(m_fArtPosX + m_fArtWidth));
        const long bottom = static_cast<long>((m_fArtPosY + m_fArtHeight) * m_fScaleY);
        return (lXPos >= left && lXPos < right && lYPos >= top && lYPos < bottom) ? TRUE : FALSE;
    }

    BOOL CursorInObject() const
    {
        const auto& input = CInput::Instance();
        return PtInSprite(input.GetCursorX(), input.GetCursorY());
    }

private:
    static std::set<CSprite*>& Registry()
    {
        static std::set<CSprite*> sprites;
        return sprites;
    }

    float m_fArtScaleX{1.0f};
    float m_fArtScaleY{1.0f};
    float m_fScaleX{1.0f};
    float m_fScaleY{1.0f};
    float m_fArtPosX{0.0f};
    float m_fArtPosY{0.0f};
    float m_fArtWidth{0.0f};
    float m_fArtHeight{0.0f};
    bool  m_centeredArt{false};
    int   m_nSizingDatums{SPR_SIZING_DATUMS_LT};
    bool  m_bShow{false};
    BYTE  m_alpha{255};
};
