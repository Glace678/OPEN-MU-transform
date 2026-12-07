// Test declarations for the real legacy buffer API.
#pragma once
#include "stdafx.h"
int CutStr(const wchar_t*, wchar_t*, int, int, int, int);
int CutText3(const wchar_t*, wchar_t*, int, int, int, int, BOOL);
namespace UI::Text { void SelectLegacyWrapFont(HFONT font); }
