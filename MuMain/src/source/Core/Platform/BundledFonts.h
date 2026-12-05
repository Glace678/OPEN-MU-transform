#pragma once
#include "Core/Platform/UIFontSelection.h"

namespace mu::pixel
{
inline constexpr wchar_t kFamily[] = L"MU Label";
bool                     InitializePack();
const Atlas&             GameAtlas();
void                     SetRegion(Region region);
Region                   ActiveRegion();
std::uint32_t            Revision();
}  // namespace mu::pixel
