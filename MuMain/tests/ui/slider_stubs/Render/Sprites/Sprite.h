// Responsibility: Headless CSprite double matching art-space storage and device-pixel getters.
#pragma once

#include "UI/Widgets/UIBaseDef.h"

inline float g_fScreenRate_x = 1.0f;
inline float g_fScreenRate_y = 1.0f;

class CSprite
{
public:
    virtual ~CSprite() = default;

    static float ResolutionScaleX() { return g_fScreenRate_x > 0.0f ? g_fScreenRate_x : 1.0f; }
    static float ResolutionScaleY() { return g_fScreenRate_y > 0.0f ? g_fScreenRate_y : 1.0f; }

    void Create(int widthArt, int heightArt, int texId = -1)
    {
        m_artWidth  = static_cast<float>(widthArt);
        m_artHeight = static_cast<float>(heightArt);
        m_texId     = texId;
    }

    void Create(SImgInfo* imgInfo)
    {
        if (imgInfo == nullptr)
            return;
        Create(imgInfo->nWidth, imgInfo->nHeight, imgInfo->nTexID);
    }

    void Release()
    {
        m_artPosX   = 0.0f;
        m_artPosY   = 0.0f;
        m_artWidth  = 0.0f;
        m_artHeight = 0.0f;
        m_show      = false;
    }

    void SetPositionArt(float xArt, float yArt)
    {
        m_artPosX = xArt;
        m_artPosY = yArt;
    }

    int   GetXPos() const { return static_cast<int>(m_artPosX * ResolutionScaleX()); }
    int   GetYPos() const { return static_cast<int>(m_artPosY * ResolutionScaleY()); }
    int   GetWidth() const { return static_cast<int>(m_artWidth * ResolutionScaleX()); }
    int   GetHeight() const { return static_cast<int>(m_artHeight * ResolutionScaleY()); }
    float GetArtPosX() const { return m_artPosX; }
    float GetArtPosY() const { return m_artPosY; }

    void Show(bool show = true) { m_show = show; }
    bool IsShow() const { return m_show; }
    void Render() {}

protected:
    float m_artPosX   = 0.0f;
    float m_artPosY   = 0.0f;
    float m_artWidth  = 0.0f;
    float m_artHeight = 0.0f;
    int   m_texId     = -1;
    bool  m_show      = false;
};
