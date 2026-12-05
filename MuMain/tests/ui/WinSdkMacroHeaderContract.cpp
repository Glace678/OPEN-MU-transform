// Other translation units may legitimately include the Win32 SDK before these
// standalone layout headers, without NOMINMAX or the game's precompiled header.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#undef min
#undef max
#define min(a, b) MU_DO_NOT_EXPAND_WINSDK_MIN_IN_LAYOUT_HEADERS
#define max(a, b) MU_DO_NOT_EXPAND_WINSDK_MAX_IN_LAYOUT_HEADERS
#include "Core/Text/UIFontMetrics.h"
#include "UI/Widgets/PanelCanvas.h"
#include "UI/NewUI/Options/OptionsLayout.h"
#undef max
#undef min

static_assert(UI::Layout::PanelCanvas::ForRates(4.f, 3.f).W(40.f) == 30.f);
