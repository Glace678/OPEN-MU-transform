// Purpose: Regression tests for CCharacterManager strict-aliasing safety, null guards, and curse outputs.
// Entry points: Doctest cases registered in gamelogic_character_manager_safety_tests.
// Collaborators: Production CharacterManager.cpp compiled against character_manager_stubs/.
// Invariant: Skill damage bonuses never truncate at 16 bits, null queries return safe defaults,
//            and GetCurseSkillDamage always zeroes outputs on early return.
#include "doctest.h"
#include "stdafx.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Items/CSItemOption.h"
#include "Network/Server/SoloBudgetSheet.h"

#include <array>

CHARACTER_MACHINE* CharacterMachine = nullptr;
SKILL_ATTRIBUTE*   SkillAttribute   = nullptr;
CSItemOption       g_csItemOption{};

namespace
{
struct CharacterManagerTestFixture
{
    CHARACTER_MACHINE                    machine{};
    std::array<SKILL_ATTRIBUTE, MAX_SKILLS> skills{};

    CharacterManagerTestFixture()
    {
        CharacterMachine = &machine;
        SkillAttribute   = skills.data();
        g_csItemOption.Reset();
        Network::SoloSheet::Skills().Reset();
    }

    ~CharacterManagerTestFixture()
    {
        CharacterMachine = nullptr;
        SkillAttribute   = nullptr;
        g_csItemOption.Reset();
        Network::SoloSheet::Skills().Reset();
    }
};
}

TEST_CASE("GetMagicSkillDamage accumulates mastery and skill attack bonuses without 16-bit wrap")
{
    CharacterManagerTestFixture fixture;
    fixture.machine.Character.MagicDamageMin = 100;
    fixture.machine.Character.MagicDamageMax = 200;
    fixture.skills[10].Damage                = 20;
    fixture.skills[10].MasteryType           = 3;

    g_csItemOption.expectedMastery  = 3;
    g_csItemOption.masteryBonus     = 65530;
    g_csItemOption.skillAttackBonus = 10;

    int minDamage = -1;
    int maxDamage = -1;
    gCharacterManager.GetMagicSkillDamage(10, &minDamage, &maxDamage);

    // Base: min = 100 + 20 = 120, max = 200 + 20 + 10 = 230; bonus = 65530 + 10 = 65540.
    CHECK(minDamage == 120 + 65540);
    CHECK(maxDamage == 230 + 65540);
}

TEST_CASE("GetMagicSkillDamage applies AT_SET_OPTION_IMPROVE_MAGIC_POWER ratio scaling before bonuses")
{
    CharacterManagerTestFixture fixture;
    fixture.machine.Character.MagicDamageMin = 100;
    fixture.machine.Character.MagicDamageMax = 201;
    fixture.skills[12].Damage                = 25;
    fixture.skills[12].MasteryType           = 2;

    g_csItemOption.magicPowerBonus  = 15;
    g_csItemOption.expectedMastery  = 2;
    g_csItemOption.masteryBonus     = 50;
    g_csItemOption.skillAttackBonus = 7;

    int minDamage = -1;
    int maxDamage = -1;
    gCharacterManager.GetMagicSkillDamage(12, &minDamage, &maxDamage);

    // Base: min = 125, max = 201 + 25 + 12 = 238.
    // Scaled by 1.15f: min = int(125.f * 1.15f) = 143, max = int(238.f * 1.15f) = 273.
    const float expectedRatio = 1.f + 15.f / 100.f;
    const int   expectedMin   = static_cast<int>(125.f * expectedRatio) + 57;
    const int   expectedMax   = static_cast<int>(238.f * expectedRatio) + 57;
    CHECK(minDamage == expectedMin);
    CHECK(maxDamage == expectedMax);
}

TEST_CASE("GetSkillDamage accumulates mastery and skill attack bonuses without 16-bit wrap")
{
    CharacterManagerTestFixture fixture;
    fixture.skills[40].Damage      = 30;
    fixture.skills[40].MasteryType = 5;

    g_csItemOption.expectedMastery  = 5;
    g_csItemOption.masteryBonus     = 65530;
    g_csItemOption.skillAttackBonus = 10;

    int minDamage = -1;
    int maxDamage = -1;
    gCharacterManager.GetSkillDamage(40, &minDamage, &maxDamage);

    // Base: min = 30, max = 30 + 15 = 45; bonus = 65530 + 10 = 65540.
    CHECK(minDamage == 30 + 65540);
    CHECK(maxDamage == 45 + 65540);
}

TEST_CASE("Equipment query helpers guard against null pointers and preserve non-null behavior")
{
    CharacterManagerTestFixture fixture;

    CHECK(gCharacterManager.GetEquipedBowType(static_cast<CHARACTER*>(nullptr)) == BOWTYPE_NONE);
    CHECK(gCharacterManager.GetEquipedBowType(static_cast<ITEM*>(nullptr)) == BOWTYPE_NONE);

    CharacterMachine = nullptr;
    CHECK(gCharacterManager.GetEquipedBowType() == BOWTYPE_NONE);
    CHECK(gCharacterManager.GetEquipedBowType_Skill() == BOWTYPE_NONE);
    CHECK(gCharacterManager.IsEquipedWing() == false);

    CharacterMachine = &fixture.machine;
    CHARACTER bowChar{};
    bowChar.Weapon[1].Type = MODEL_BOW;
    CHECK(gCharacterManager.GetEquipedBowType(&bowChar) == BOWTYPE_BOW);

    ITEM crossbowItem{ITEM_CROSSBOW};
    CHECK(gCharacterManager.GetEquipedBowType(&crossbowItem) == BOWTYPE_CROSSBOW);

    fixture.machine.Equipment[EQUIPMENT_WEAPON_LEFT].Type  = ITEM_BOW;
    fixture.machine.Equipment[EQUIPMENT_WEAPON_RIGHT].Type = ITEM_ARROWS;
    fixture.machine.Equipment[EQUIPMENT_WING].Type         = ITEM_WING;
    CHECK(gCharacterManager.GetEquipedBowType() == BOWTYPE_BOW);
    CHECK(gCharacterManager.GetEquipedBowType_Skill() == BOWTYPE_BOW);
    CHECK(gCharacterManager.IsEquipedWing() == true);
}

TEST_CASE("GetCurseSkillDamage zeroes outputs on null CharacterMachine or non-Summoner class")
{
    CharacterManagerTestFixture fixture;

    int minDamage = 123;
    int maxDamage = 456;
    CharacterMachine = nullptr;
    gCharacterManager.GetCurseSkillDamage(AT_SKILL_SUMMON_EXPLOSION, &minDamage, &maxDamage);
    CHECK(minDamage == 0);
    CHECK(maxDamage == 0);

    CharacterMachine = &fixture.machine;
    fixture.machine.Character.Class          = CLASS_WIZARD;
    fixture.machine.Character.CurseDamageMin = 80;
    fixture.machine.Character.CurseDamageMax = 120;
    minDamage = 777;
    maxDamage = 888;
    gCharacterManager.GetCurseSkillDamage(AT_SKILL_SUMMON_EXPLOSION, &minDamage, &maxDamage);
    CHECK(minDamage == 0);
    CHECK(maxDamage == 0);

    fixture.machine.Character.Class = CLASS_DIMENSIONMASTER;
    fixture.skills[AT_SKILL_SUMMON_EXPLOSION].Damage = 40;
    gCharacterManager.GetCurseSkillDamage(AT_SKILL_SUMMON_EXPLOSION, &minDamage, &maxDamage);
    CHECK(minDamage == 80 + 40);
    CHECK(maxDamage == 120 + 40 + 20);

    // Null output pointers must not crash.
    gCharacterManager.GetCurseSkillDamage(AT_SKILL_SUMMON_EXPLOSION, nullptr, &maxDamage);
    gCharacterManager.GetCurseSkillDamage(AT_SKILL_SUMMON_EXPLOSION, &minDamage, nullptr);
}
