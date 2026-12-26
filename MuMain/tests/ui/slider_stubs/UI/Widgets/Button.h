// Responsibility: Headless CButton double with device-pixel hit testing for CSlider tests.
#pragma once

#include "Core/Input/Input.h"
#include "Render/Sprites/Sprite.h"

class CButton : public CSprite
{
public:
    void Create(int widthArt, int heightArt, int texId)
    {
        CSprite::Create(widthArt, heightArt, texId);
        m_enable = true;
        m_show   = true;
    }

    void Release()
    {
        CSprite::Release();
        m_enable = false;
    }

    void Update() {}
    void Render() {}

    void SetEnable(bool enable = true) { m_enable = enable; }
    bool IsEnable() const { return m_enable; }

    BOOL CursorInObject()
    {
        if (!m_show)
            return FALSE;

        const LONG left   = GetXPos();
        const LONG top    = GetYPos();
        const LONG right  = left + GetWidth();
        const LONG bottom = top + GetHeight();
        const RECT bounds = {left, top, right, bottom};
        return ::PtInRect(&bounds, CInput::Instance().GetCursorPos());
    }

private:
    bool m_enable = true;
};
