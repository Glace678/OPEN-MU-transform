#pragma once
#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX
#endif
#include "Core/Platform/WinGdi.h"
#include "Core/Text/OutlineText.h"
#include "Core/Text/UIFontMetrics.h"

// Only bitmap text produced by the game goes through these routines. Native
// keyboard/candidate windows, editors and the OS remain under their own control.
HFONT MuCreateGameFont(int height, int weight);
BOOL  MuGameTextExtent(HDC dc, LPCWSTR text, int count, LPSIZE size);
BOOL  MuGameTextOut(HDC dc, int x, int y, LPCWSTR text, int count);

Core::Text::LabelFont MuSelectedLabelFont(HDC dc);
BOOL                  MuGameTextOutAt(HDC dc, int x, int y, std::wstring_view text, Core::Text::LabelFont font);

// Legacy buttons, quests and HUD entries retain HFONTs. Keep those four descriptors
// stable across preset/resize changes; the rasterizer reads their current role size.
HFONT                 MuConfigureFontRole(Core::Text::FontRole role, HFONT handle, int height, int weight);
void                  MuReleaseFontRole(HFONT& handle);
Core::Text::LabelFont MuResolveFontRole(HFONT handle, Core::Text::LabelFont fallback);
