// Host-owned window and debug overlay; the conversion state itself belongs to Core.
#pragma once

#include "Core/Platform/WinCompat.h"

namespace Input::IME
{
inline constexpr int RememberConversion = 1;
inline constexpr int RememberSentence = 2;

struct WindowState
{
    HWND handle{};
    unsigned width{}, height{};
    int referenceWidth{}, referenceHeight{};
    bool bypassConversion{};
};

struct Host
{
    WindowState (*window)(){};
    void (*drawStatus)(DWORD sentence, DWORD savedSentence){};
};

void RegisterHost(Host host);
}
