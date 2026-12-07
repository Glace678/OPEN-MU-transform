// Purpose: Capture character-panel derived values separately from text drawing.
// Entry points: ReadEquipmentModifiers, ReadAttackStats and ReadSpellDamage.
// Collaborators: Character attributes, equipped items, buffs and the solo sheet.
// Invariant: Panel formatting never changes the underlying combat formulas.
#pragma once

namespace UI::CharacterInfo
{
struct DamageRange
{
    int minimum{};
    int maximum{};
    void Add(int bonus) { minimum += bonus; maximum += bonus; }

    void AddFraction(float fraction)
    {
        minimum += static_cast<int>(static_cast<float>(minimum) * fraction);
        maximum += static_cast<int>(static_cast<float>(maximum) * fraction);
    }
};

struct EquipmentModifiers
{
    DamageRange weaponHarmony;
    int wizardryHarmony{};
    int armorHarmony{};
    int pvpAttackHarmony{};
    int pvpDefenseHarmony{};
    int pvpAttack380{};
    int pvpDefense380{};
    int minimumWizardry{};
    int masterDefense{};
    int masterPvpDefense{};
    float masterBlockMultiplier{};
};

struct AttackStats
{
    DamageRange damage;
    int rating{};
    int pvpRating{};
    bool enhanced{};
};

struct DefenseStats
{
    int defense{};
    int setDefenseBonus{};
    int block{};
    int blockBonus{};
    bool fullSet{};
};

struct SpellDamage
{
    DamageRange damage;
    int weaponBonus{};
    bool showWeaponBonus{};
};

EquipmentModifiers ReadEquipmentModifiers();
AttackStats ReadAttackStats(const EquipmentModifiers& equipment, int dexterity);
DefenseStats ReadDefenseStats(const EquipmentModifiers& equipment, int baseClass);
SpellDamage ReadWizardry(const EquipmentModifiers& equipment);
SpellDamage ReadCurse();
int StatPointProbability(int current, int capacity);
}
