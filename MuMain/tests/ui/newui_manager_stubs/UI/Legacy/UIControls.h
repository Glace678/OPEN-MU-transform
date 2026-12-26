#pragma once

// Minimal portable focus double for compiling NewUIManager.cpp in unit tests.
class CUITextInputBox
{
public:
    static inline CUITextInputBox* s_focusedPortable = nullptr;

    static CUITextInputBox* GetFocusedPortable() { return s_focusedPortable; }
};
