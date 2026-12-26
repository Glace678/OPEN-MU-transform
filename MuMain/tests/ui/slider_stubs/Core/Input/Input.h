// Responsibility: Headless CInput double exposing device cursor and mouse button state for CSlider tests.
#pragma once

#include "Core/Platform/WinCompat.h"

class CInput
{
public:
    static CInput& Instance()
    {
        static CInput input;
        return input;
    }

    POINT GetCursorPos() const { return m_cursor; }
    LONG  GetCursorX() const { return m_cursor.x; }
    LONG  GetCursorY() const { return m_cursor.y; }
    bool  IsLBtnDn() const { return m_leftDown; }
    bool  IsLBtnHeldDn() const { return m_leftHeldDown; }
    bool  IsLBtnUp() const { return m_leftUp; }

    void SetCursorDevice(LONG xPx, LONG yPx) { m_cursor = {xPx, yPx}; }
    void SetLBtnDn(bool down) { m_leftDown = down; }
    void SetLBtnHeldDn(bool held) { m_leftHeldDown = held; }
    void SetLBtnUp(bool up) { m_leftUp = up; }
    void Reset()
    {
        m_cursor       = {};
        m_leftDown     = false;
        m_leftHeldDown = false;
        m_leftUp       = false;
    }

private:
    POINT m_cursor       = {};
    bool  m_leftDown     = false;
    bool  m_leftHeldDown = false;
    bool  m_leftUp       = false;
};
