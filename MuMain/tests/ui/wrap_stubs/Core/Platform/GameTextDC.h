// Counted device-space text measurement replaces only the host font backend.
#pragma once
#include "stdafx.h"
struct WrapTestFont { int height; bool bold; };
WrapTestFont MuSelectedLabelFont(HDC);
void MuGameTextExtent(HDC, const wchar_t*, int, SIZE*);
