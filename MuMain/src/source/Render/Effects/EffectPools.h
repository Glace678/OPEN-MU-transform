#pragma once
#include "ActiveSlots.h"
#include "EffectLimits.h"
#include "Character/CharacterConstants.h"

namespace Render::Effects::Pools
{
inline ActiveSlots<MAX_PARTICLES> particles;
inline ActiveSlots<MAX_JOINTS> joints;
inline ActiveSlots<MAX_EFFECTS> effects;
inline ActiveSlots<MAX_SPRITES> sprites;
}
