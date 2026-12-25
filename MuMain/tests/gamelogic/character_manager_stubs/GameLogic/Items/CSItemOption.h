// Purpose: Headless CSItemOption stub matching production PlusSpecial/PlusMastery signatures.
// Entry points: Used by CharacterManager.cpp under gamelogic_character_manager_safety_tests.
// Collaborators: CharacterManagerSafetyTests.cpp configures test bonus values on g_csItemOption.
// Invariant: PlusSpecial takes std::uint16_t* and PlusMastery takes int*, identical to production.
#pragma once

#include <cstdint>

class CSItemOption
{
public:
    std::uint16_t magicPowerBonus  = 0;
    std::uint16_t skillAttackBonus = 0;
    int           masteryBonus     = 0;
    std::uint8_t  expectedMastery  = 0;

    void Reset()
    {
        magicPowerBonus  = 0;
        skillAttackBonus = 0;
        masteryBonus     = 0;
        expectedMastery  = 0;
    }

    void PlusSpecial(std::uint16_t* value, int special) const
    {
        if (value == nullptr)
        {
            return;
        }
        if (special == AT_SET_OPTION_IMPROVE_MAGIC_POWER)
        {
            *value = static_cast<std::uint16_t>(*value + magicPowerBonus);
        }
        else if (special == AT_SET_OPTION_IMPROVE_SKILL_ATTACK)
        {
            *value = static_cast<std::uint16_t>(*value + skillAttackBonus);
        }
    }

    void PlusMastery(int* value, std::uint8_t masteryType) const
    {
        if (value == nullptr)
        {
            return;
        }
        if (masteryType == expectedMastery)
        {
            *value += masteryBonus;
        }
    }
};

extern CSItemOption g_csItemOption;
