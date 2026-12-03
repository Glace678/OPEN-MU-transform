#pragma once

namespace Core::Haptics::Combat
{
// Called after the game has selected an animation/passed its local checks,
// immediately before submission. These arm correlation only; never rumble.
void OnBasicSubmitted(int target);
void OnSkillSubmitted(unsigned skill, int target, bool area);
void OnTeleportSubmitted(unsigned x, unsigned y);
}
