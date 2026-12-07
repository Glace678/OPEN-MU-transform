// Purpose: Define the shared HUD skill-grid geometry and visibility.
// Entry points: SkillGridCellAt and eligibility helpers.
// Collaborators: Skill input and rendering use the same slots and character declarations.
// Invariant: Slot iteration and tooltip choice agree with the drawn atlas order.
#pragma once

namespace UI::HUD::SkillGrid
{
inline constexpr float kCurrentSkillY = 431.f;
inline constexpr float kFirstHotKeyX = 222.f;
inline constexpr float kHotKeyTooltipOffset = 5.f;
inline constexpr int kVisibleHotKeyCount = 5;
inline constexpr float kSkillGridCenter = 385.f;
inline constexpr float kSkillGridFirstRowY = 390.f;
inline constexpr float kSkillCellWidth = 32.f;
inline constexpr float kSkillCellHeight = 38.f;
inline constexpr float kPetGridStartX = 353.f;
inline constexpr float kPetGridY = 352.f;
inline constexpr int kFirstRowBilateralSlots = 14;
inline constexpr int kFirstRowSkillSlots = 18;

struct SkillGridCell { float x; float y; };

inline SkillGridCell SkillGridCellAt(int slot)
{
    if (slot < kFirstRowBilateralSlots)
    {
        const int column = slot / 2;
        const int offset = slot % 2 == 0 ? column : -(column + 1);
        return {kSkillGridCenter + offset * kSkillCellWidth, kSkillGridFirstRowY};
    }

    if (slot < kFirstRowSkillSlots)
    {
        const int column = slot - kFirstRowBilateralSlots;
        return {kSkillGridCenter - 8 * kSkillCellWidth - column * kSkillCellWidth, kSkillGridFirstRowY};
    }

    const int column = slot - (kFirstRowSkillSlots - 1);
    const float x = kSkillGridCenter - 12 * kSkillCellWidth + column * kSkillCellWidth;
    return {x, kSkillGridFirstRowY - kSkillCellHeight};
}

inline bool IsVisiblePopupSkill(WORD skillType)
{
    if (skillType == 0 || (skillType >= AT_SKILL_STUN && skillType <= AT_SKILL_REMOVAL_BUFF))
        return false;
    return SkillAttribute[skillType].SkillUseType != SKILL_USE_TYPE_MASTERLEVEL;
}

inline bool CanHoverSkillHotKey(int skillIndex)
{
    if (skillIndex >= AT_PET_COMMAND_DEFAULT && skillIndex < AT_PET_COMMAND_END)
        return Hero->m_pPet != nullptr;
    if (skillIndex < 0 || skillIndex >= MAX_MAGIC)
        return false;

    const WORD skillType = CharacterAttribute->Skill[skillIndex];
    return skillType < MAX_SKILLS && IsVisiblePopupSkill(skillType);
}
}
