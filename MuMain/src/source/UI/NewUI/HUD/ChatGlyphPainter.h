// Purpose: Draw a chat line without asking the legacy label renderer to remeasure.
// Entry points: BuildChatGlyphRun and DrawCachedChatRow.
// Collaborators: Shared label font and the existing font texture transport.
// Invariant: Fitting and shape coverage are ready before the draw path reads them.
#pragma once

#include "Core/Text/OutlineText.h"
#include "UI/NewUI/HUD/ChatRowLayoutCache.h"

namespace UI::Chat
{
std::shared_ptr<const ChatGlyphRun> BuildChatGlyphRun(std::wstring_view text, Core::Text::LabelFont font,
                                                     int inkWidth, int pixelBoxWidth, int pixelBoxHeight);
void DrawCachedChatRow(const ChatRow& row, ChatRect bounds);
}
