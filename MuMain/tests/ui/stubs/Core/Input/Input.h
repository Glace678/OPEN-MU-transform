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
    bool  IsLBtnDn() const { return m_lBtnDn; }
    bool  IsLBtnUp() const { return m_lBtnUp; }
    void  SetCursorDevice(LONG x, LONG y) { m_cursor = {x, y}; }
    void  SetLBtnState(bool down, bool up)
    {
        m_lBtnDn = down;
        m_lBtnUp = up;
    }

private:
    POINT m_cursor = {};
    bool  m_lBtnDn = false;
    bool  m_lBtnUp = false;
};
