// Purpose: choose the same sprite sheet and UV cell in the helper and its skill picker.
// The owner passes its image IDs; coordinates are independent of the current class or open tab.
#pragma once
#include <array>
namespace UI::HelperLayout
{
void RenderSkillAtlas(int skill, float x, float y, float width, float height, const std::array<int, 4>& sheets);
}
