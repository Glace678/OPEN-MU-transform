#pragma once

#include <map> // The legacy skill declarations provide SKILL_REPLACEMENTS.
#include "Core/Enums/GlobalEnums_1.h"
#include "Core/Enums/GlobalEnums_Late2.h"
#include "Core/Haptics/Haptics.h"

namespace Network::Server
{
using Core::Haptics::HapticEvent;
constexpr bool IsBossCueMonster(int monster)
{
    // Six solo campaign bosses + named encounters supported by this client.
    // Do not infer boss status from HP, level, or a normal monster's model.
    switch (monster)
    {
        case MONSTER_BALROG: case MONSTER_HYDRA: case MONSTER_DARK_PHOENIX:
        case MONSTER_ILLUSION_OF_KUNDUN_7: case MONSTER_DARK_ELF_TRAINEE_SOLDIER: case MONSTER_SELUPAN:
        case MONSTER_EROHIM: case MONSTER_HELL_MAINE: case MONSTER_BALGASS: case MONSTER_NIGHTMARE:
        case MONSTER_MEDUSA: return true;
        default: return false;
    }
}

constexpr HapticEvent TargetedCastCue(unsigned skill)
{
    switch (skill)
    {
        case AT_SKILL_COMBO: return HapticEvent::SkillCombo;
        case AT_SKILL_HEALING: case AT_SKILL_HEALING_STR: case AT_SKILL_RECOVER:
        case AT_SKILL_SOUL_BARRIER: case AT_SKILL_SOUL_BARRIER_STR: case AT_SKILL_SOUL_BARRIER_PROFICIENCY:
        case AT_SKILL_ATTACK: case AT_SKILL_DEFENSE: case AT_SKILL_ATTACK_STR: case AT_SKILL_DEFENSE_STR:
        case AT_SKILL_ATTACK_MASTERY: case AT_SKILL_DEFENSE_MASTERY: return HapticEvent::SkillSupport;
        default: return HapticEvent::SkillCast;
    }
}

}
