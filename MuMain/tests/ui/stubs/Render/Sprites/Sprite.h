#pragma once

#include "UI/Widgets/PanelCanvas.h"
#include "UI/Widgets/UIBaseDef.h"

inline float g_fScreenRate_x = 1.0f;
inline float g_fScreenRate_y = 1.0f;

// Rendering is not part of the headless CWin/CWinEx geometry test.
class CSprite
{
public:
    virtual ~CSprite() = default;
    static float ResolutionScaleX() { return g_fScreenRate_x > 0 ? g_fScreenRate_x : 1.0f; }
    static float ResolutionScaleY() { return g_fScreenRate_y > 0 ? g_fScreenRate_y : 1.0f; }

    void Create(int nOrgWidth, int nOrgHeight, int nTexID = -1, int = 0, SFrameCoord* = nullptr, int = 0, int = 0,
                bool = false)
    {
        m_texID     = nTexID;
        m_texHeight = nTexID > -1 ? nOrgHeight : 0;
        m_artPosX   = 0.0f;
        m_artPosY   = 0.0f;
        m_artWidth  = static_cast<float>(nOrgWidth);
        m_artHeight = static_cast<float>(nOrgHeight);
        m_scaleX    = ResolutionScaleX();
        m_scaleY    = ResolutionScaleY();
    }
    void Create(SImgInfo* pImgInfo, int = 0, int = 0, bool = false)
    {
        if (pImgInfo != nullptr)
            Create(pImgInfo->nWidth, pImgInfo->nHeight, pImgInfo->nTexID);
    }
    void SetCenteredArt(bool enabled) { m_centeredArt = enabled; }
    void SetSizeArt(float fWidth, float fHeight, CHANGE_PRAM eChangedPram = XY)
    {
        if (eChangedPram & X)
            m_artWidth = fWidth;
        if (eChangedPram & Y)
            m_artHeight = fHeight;
    }
    void SetSize(int nWidth, int nHeight, CHANGE_PRAM eChangedPram = XY)
    {
        SetSizeArt(static_cast<float>(nWidth) / (ResolutionScaleX() * GetPanelCanvas().scaleX),
                   static_cast<float>(nHeight) / ResolutionScaleY(), eChangedPram);
    }
    void SetPositionArt(float fXCoord, float fYCoord, CHANGE_PRAM eChangedPram = XY)
    {
        if (eChangedPram & X)
            m_artPosX = fXCoord;
        if (eChangedPram & Y)
            m_artPosY = fYCoord;
    }
    int GetXPos() const { return static_cast<int>(GetPanelCanvas().X(m_artPosX) * ResolutionScaleX()); }
    int GetYPos() const { return static_cast<int>(m_artPosY * m_scaleY); }
    int GetWidth() const
    {
        if (m_centeredArt)
            return static_cast<int>(GetPanelCanvas().X(m_artPosX + m_artWidth) * ResolutionScaleX()) - GetXPos();
        return static_cast<int>(m_artWidth * m_scaleX);
    }
    int GetHeight() const
    {
        if (m_centeredArt)
            return static_cast<int>((m_artPosY + m_artHeight) * m_scaleY) - GetYPos();
        return static_cast<int>(m_artHeight * m_scaleY);
    }
    float GetArtWidth() const { return m_artWidth; }
    int   GetTexHeight() const { return m_texHeight; }
    void  SetAlpha(BYTE) {}
    BYTE  GetAlpha() const { return 0; }
    void  SetColor(BYTE, BYTE, BYTE) {}
    void  Show(bool) {}
    void  Render() {}
    float GetScaleX() const { return GetPanelCanvas().W(m_scaleX); }
    float GetScaleY() const { return m_scaleY; }

private:
    UI::Layout::PanelCanvas GetPanelCanvas() const
    {
        return m_centeredArt ? UI::Layout::PanelCanvas::ForRates(ResolutionScaleX(), ResolutionScaleY())
                             : UI::Layout::PanelCanvas{};
    }

    int   m_texID       = -1;
    int   m_texHeight   = 0;
    float m_artPosX     = 0.0f;
    float m_artPosY     = 0.0f;
    float m_artWidth    = 0.0f;
    float m_artHeight   = 0.0f;
    float m_scaleX      = 1.0f;
    float m_scaleY      = 1.0f;
    bool  m_centeredArt = false;
};
