// Purpose: Evaluate display-only damage and defense snapshots.
// Entry points: ReadEquipmentModifiers, ReadAttackStats, ReadDefenseStats, ReadWizardry and ReadCurse.
// Collaborators: Read-only live attributes, Harmony options and buff flags.
// Invariant: Formula order, integer truncation, and same-slot equipment checks are preserved.
#include "stdafx.h"
#include "UI/NewUI/Character/CharacterStatPresentation.h"
#include "UI/Legacy/UIJewelHarmony.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Items/CSItemOption.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInventory.h"
#include "Character/CharacterManager.h"
#include "Engine/Object/ZzzInterface.h"

#include <algorithm>

namespace UI::CharacterInfo
{
namespace
{
float MasterValue(ActionSkillType first, ActionSkillType second)
{
    const auto a = CharacterAttribute->MasterSkillInfo[first];
    const auto b = CharacterAttribute->MasterSkillInfo[second];
    return b.GetSkillLevel() > a.GetSkillLevel() ? b.GetSkillValue() : a.GetSkillValue();
}

StrengthenCapability Harmony(const ITEM& item, int kind)
{
    StrengthenCapability result;
    if (item.Level >= item.Jewel_Of_Harmony_OptionLevel)
        g_pUIJewelHarmonyinfo->GetStrengthenCapability(&result, &item, kind);
    return result;
}

void Add380Options(EquipmentModifiers& stats, const ITEM& item)
{
    if (!item.option_380 || item.Type < 0 || item.Type >= MAX_ITEM)
        return;
    const auto option = g_pItemAddOptioninfo->GetItemAddOtioninfo(item.Type);
    constexpr int AttackOption = 1;
    constexpr int DefenseOption = 3;
    if (option.m_byOption1 == AttackOption)
        stats.pvpAttack380 += option.m_byValue1;
    if (option.m_byOption2 == AttackOption)
        stats.pvpAttack380 += option.m_byValue2;
    if (option.m_byOption1 == DefenseOption)
        stats.pvpDefense380 += option.m_byValue1;
    if (option.m_byOption2 == DefenseOption)
        stats.pvpDefense380 += option.m_byValue2;
}

int RingDamageBonus(bool allowChristmas)
{
    int bonus = 0;
    for (const int slot : {EQUIPMENT_RING_LEFT, EQUIPMENT_RING_RIGHT})
    {
        const auto& item = CharacterMachine->Equipment[slot];
        if (item.bPeriodItem && item.bExpiredPeriod)
            continue;
        if (allowChristmas && item.Type == ITEM_CHRISTMAS_TRANSFORMATION_RING)
            bonus = std::max(bonus, 20);
        if (item.Type == ITEM_PANDA_TRANSFORMATION_RING)
            bonus = std::max(bonus, 30);
        if (item.Type == ITEM_SKELETON_TRANSFORMATION_RING)
            bonus = std::max(bonus, 40);
    }
    return bonus;
}

enum class DamageKind { Physical, Wizardry, Curse };

void ApplyPetDamage(DamageRange& damage, DamageKind kind)
{
    const auto& item = CharacterMachine->Equipment[EQUIPMENT_HELPER];
    if (item.Type == ITEM_HORN_OF_FENRIR && item.ExcellentFlags == 0x04 && kind != DamageKind::Curse)
        damage.Add(CharacterAttribute->Level / (kind == DamageKind::Physical ? 12 : 25));
    if (item.Type == ITEM_DEMON && !item.bExpiredPeriod)
        damage.AddFraction(.4f);
    if (item.Type == ITEM_PET_SKELETON && !item.bExpiredPeriod)
        damage.AddFraction(.2f);
    if (item.Type == ITEM_IMP && kind != DamageKind::Curse)
        damage.AddFraction(.3f);
}

void ApplySpellBerserker(DamageRange& damage)
{
    if (!g_isCharacterBuff((&Hero->Object), eBuff_Berserker))
        return;
    const int energy = CharacterAttribute->Energy + CharacterAttribute->AddEnergy;
    const float bonus = int(CharacterAttribute->Energy / 30) / 100.f;
    damage.minimum += energy / 9 * bonus;
    damage.maximum += energy / 4 * bonus;
}

bool IsArmorSlotRequired(int slot, int baseClass)
{
    return !(baseClass == CLASS_DARK && slot == EQUIPMENT_HELM)
        && !(baseClass == CLASS_RAGEFIGHTER && slot == EQUIPMENT_GLOVES);
}

bool IsDarkArmorSet(int torso)
{
    const int models[] = {ITEM_STORM_CROW_ARMOR, ITEM_THUNDER_HAWK_ARMOR, ITEM_HURRICANE_ARMOR,
                          ITEM_VOLCANO_ARMOR, ITEM_VALIANT_ARMOR, ITEM_DESTORY_ARMOR, ITEM_PHANTOM_ARMOR};
    return std::find(std::begin(models), std::end(models), torso) != std::end(models);
}

bool HasFullArmorSet(int baseClass)
{
    const auto& armor = CharacterMachine->Equipment;
    for (int slot = EQUIPMENT_HELM; slot <= EQUIPMENT_BOOTS; ++slot)
    {
        const auto& item = armor[slot];
        if (item.Type == -1 && IsArmorSlotRequired(slot, baseClass))
            return false;
        if (item.Type != -1 && item.Durability <= 0)
            return false;
    }
    if (baseClass == CLASS_DARK && !IsDarkArmorSet(armor[EQUIPMENT_ARMOR].Type))
        return false;
    const int first = baseClass == CLASS_DARK ? EQUIPMENT_ARMOR : EQUIPMENT_HELM;
    const int set = armor[first].Type % MAX_ITEM_INDEX;
    for (int slot = EQUIPMENT_ARMOR; slot <= EQUIPMENT_BOOTS; ++slot)
        if (IsArmorSlotRequired(slot, baseClass) && set != armor[slot].Type % MAX_ITEM_INDEX)
            return false;
    return true;
}

int BaseDefense(int masterDefense)
{
    int defense = CharacterAttribute->Defense + masterDefense;
    if (g_isCharacterBuff((&Hero->Object), eBuff_HelpNpc))
        defense += std::min<int>(CharacterAttribute->Level, 180) / 5 + 50;
    if (g_isCharacterBuff((&Hero->Object), eBuff_Berserker))
    {
        const int dexterity = CharacterAttribute->Dexterity + CharacterAttribute->AddDexterity;
        const float multiplier = std::max(.1f, (40 - int(CharacterAttribute->Energy / 60)) / 100.f);
        defense -= dexterity / 3 * multiplier;
    }
    return defense;
}

int RingAndPetDefense(int defense)
{
    const auto& items = CharacterMachine->Equipment;
    int bonus = 0;
    if (items[EQUIPMENT_RING_LEFT].Type == ITEM_ELITE_TRANSFER_SKELETON_RING ||
        items[EQUIPMENT_RING_RIGHT].Type == ITEM_ELITE_TRANSFER_SKELETON_RING)
        bonus = defense / 10;
    if (Hero->Helper.Type == MODEL_PET_PANDA || Hero->Helper.Type == MODEL_PET_UNICORN)
        bonus += 50;
    return bonus;
}

bool IsWizardryWeapon(int type)
{
    return (type >= MODEL_STAFF - MODEL_ITEM && type < MODEL_STAFF + MAX_ITEM_INDEX - MODEL_ITEM)
        || type == static_cast<int>(MODEL_RUNE_BLADE) - MODEL_ITEM
        || type == static_cast<int>(MODEL_EXPLOSION_BLADE) - MODEL_ITEM
        || type == static_cast<int>(MODEL_SWORD_DANCER) - MODEL_ITEM
        || type == static_cast<int>(MODEL_DARK_REIGN_BLADE) - MODEL_ITEM
        || type == static_cast<int>(MODEL_IMPERIAL_SWORD) - MODEL_ITEM;
}

int ScaledSpellBonus(const ITEM& weapon, int damage)
{
    float rate = static_cast<float>(weapon.MagicPower) / 100;
    const auto& attr = ItemAttribute[weapon.Type];
    const float loss = CalcDurabilityPercent(weapon.Durability, attr.MagicDur, weapon.Level, weapon.ExcellentFlags,
                                             weapon.AncientDiscriminator);
    rate -= rate * loss;
    return static_cast<int>(damage * rate);
}
}

EquipmentModifiers ReadEquipmentModifiers()
{
    EquipmentModifiers stats;
    for (int slot = EQUIPMENT_WEAPON_RIGHT; slot < MAX_EQUIPMENT; ++slot)
    {
        const auto& item = CharacterMachine->Equipment[slot];
        const auto weapon = Harmony(item, 1);
        if (weapon.SI_isSP)
        {
            if (slot == EQUIPMENT_WEAPON_RIGHT || slot == EQUIPMENT_WEAPON_LEFT)
            {
                stats.weaponHarmony.minimum += weapon.SI_SP.SI_minattackpower;
                stats.weaponHarmony.maximum += weapon.SI_SP.SI_maxattackpower;
                stats.pvpAttackHarmony += weapon.SI_SP.SI_attackpowerRate;
            }
            stats.wizardryHarmony += weapon.SI_SP.SI_magicalpower;
        }
        const auto armor = Harmony(item, 2);
        if (armor.SI_isSD)
        {
            stats.armorHarmony += armor.SI_SD.SI_defense;
            if (slot >= EQUIPMENT_WEAPON_LEFT)
                stats.pvpDefenseHarmony += armor.SI_SD.SI_defenseRate;
        }
        Add380Options(stats, item);
    }
    stats.masterPvpDefense = MasterValue(AT_SKILL_PvPDefenceRateInc, AT_SKILL_IncreasePvPDefenseRate);
    stats.masterDefense = MasterValue(AT_SKILL_DefenseIncrease, AT_SKILL_IncreasesDefense);
    stats.masterBlockMultiplier = MasterValue(AT_SKILL_DefenseSuccessRateInc, AT_SKILL_IncreaseDefenseSuccessRate);
    stats.minimumWizardry = CharacterAttribute->MasterSkillInfo[AT_SKILL_MinimumWizardryInc].GetSkillValue();
    return stats;
}

AttackStats ReadAttackStats(const EquipmentModifiers& equipment, int dexterity)
{
    AttackStats stats;
    auto& damage = stats.damage;
    stats.enhanced = GetAttackDamage(&damage.minimum, &damage.maximum);
    stats.rating = CharacterAttribute->AttackRating +
                   int(MasterValue(AT_SKILL_AttackSuccRateInc, AT_SKILL_IncreaseAttackSuccessRate));
    stats.pvpRating = CharacterAttribute->AttackRatingPK +
                      int(MasterValue(AT_SKILL_PvPAttackRate, AT_SKILL_IncreasePvPAttackRate));
    if (g_isCharacterBuff((&Hero->Object), eBuff_AddAG))
    {
        const int partyBonus = PartyNumber >= 3 ? int(dexterity * ((PartyNumber - 2) * .01f)) : 0;
        stats.rating += dexterity + partyBonus;
        stats.pvpRating += dexterity + partyBonus;
    }
    if (g_isCharacterBuff((&Hero->Object), eBuff_HelpNpc))
        damage.Add(std::min<int>(CharacterAttribute->Level, 180) / 3 + 45);
    if (g_isCharacterBuff((&Hero->Object), eBuff_Berserker))
    {
        const int attributes = CharacterAttribute->Strength + CharacterAttribute->AddStrength +
                               CharacterAttribute->Dexterity + CharacterAttribute->AddDexterity;
        const float multiplier = int(CharacterAttribute->Energy / 30) / 100.f;
        damage.minimum += attributes / 7 * multiplier;
        damage.maximum += attributes / 4 * multiplier;
    }
    damage.Add(RingDamageBonus(true));
    ApplyPetDamage(damage, DamageKind::Physical);
    damage.maximum += equipment.weaponHarmony.maximum;
    damage.minimum = std::min(damage.minimum + equipment.weaponHarmony.minimum, damage.maximum);
    return stats;
}

DefenseStats ReadDefenseStats(const EquipmentModifiers& equipment, int baseClass)
{
    const int defense = BaseDefense(equipment.masterDefense);
    const int ringAndPet = RingAndPetDefense(defense + equipment.armorHarmony);
    const float multiplier = std::max(1.f, equipment.masterBlockMultiplier);
    const int block = static_cast<int>(CharacterAttribute->SuccessfulBlocking * multiplier);
    int bonus = 0;
    if (g_isCharacterBuff((&Hero->Object), eBuff_Def_up_Ourforces))
    {
        const int stat = static_cast<int>(10 + static_cast<float>(CharacterAttribute->Energy - 80) / 10);
        bonus = block * std::min(100, stat) / 100;
    }
    return {defense + equipment.armorHarmony + ringAndPet, (defense + ringAndPet) / 10, block, bonus,
            HasFullArmorSet(baseClass)};
}

SpellDamage ReadWizardry(const EquipmentModifiers& equipment)
{
    SpellDamage result;
    auto& damage = result.damage;
    const auto skill = CharacterAttribute->Skill[Hero->CurrentSkill];
    gCharacterManager.GetMagicSkillDamage(skill, &damage.minimum, &damage.maximum);
    const int originalMaximum = damage.maximum;
    damage.minimum += equipment.minimumWizardry;
    if (CharacterAttribute->Ability & ABILITY_PLUS_DAMAGE)
        damage.Add(10);
    damage.Add(RingDamageBonus(true));
    ApplyPetDamage(damage, DamageKind::Wizardry);
    ApplySpellBerserker(damage);
    damage.Add(equipment.wizardryHarmony);
    const auto& weapon = CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT];
    result.showWeaponBonus = IsWizardryWeapon(weapon.Type);
    if (result.showWeaponBonus)
        result.weaponBonus = ScaledSpellBonus(weapon, originalMaximum + equipment.wizardryHarmony);
    return result;
}

SpellDamage ReadCurse()
{
    SpellDamage result;
    auto& damage = result.damage;
    gCharacterManager.GetCurseSkillDamage(CharacterAttribute->Skill[Hero->CurrentSkill], &damage.minimum,
                                          &damage.maximum);
    ApplySpellBerserker(damage);
    damage.Add(RingDamageBonus(false));
    ApplyPetDamage(damage, DamageKind::Curse);
    const auto& weapon = CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT];
    result.showWeaponBonus = ITEM_BOOK_OF_SAHAMUTT <= weapon.Type && weapon.Type <= ITEM_STAFF + 29;
    if (result.showWeaponBonus)
        result.weaponBonus = ScaledSpellBonus(weapon, damage.maximum);
    return result;
}

int StatPointProbability(int current, int capacity)
{
    if (current <= 10)
        return 100;
    const int usedPercent = capacity != 0 ? (current * 100) / capacity : 0;
    if (usedPercent <= 10)
        return 70;
    if (usedPercent <= 30)
        return 60;
    if (usedPercent <= 50)
        return 50;
    return 40;
}
}
