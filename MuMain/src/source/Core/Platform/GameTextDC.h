#pragma once
#include "Core/Platform/WinGdi.h"

// Only bitmap text produced by the game goes through these routines. Native
// keyboard/candidate windows, editors and the OS remain under their own control.
HFONT MuCreateGameFont(int height, int weight);
BOOL  MuGameTextExtent(HDC dc, LPCWSTR text, int count, LPSIZE size);
BOOL  MuGameTextOut(HDC dc, int x, int y, LPCWSTR text, int count);
