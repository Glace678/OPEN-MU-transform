// Host types used by the production CutStr adapter in the counted-measurement test.
#pragma once
#include <cstdint>
using BOOL = int;
using HFONT = void*;
using HDC = void*;
struct SIZE { long cx{}, cy{}; };
extern float g_fScreenRate_x;
struct WrapTestRenderText { HDC GetFontDC() const { return nullptr; } };
extern WrapTestRenderText* g_pRenderText;
