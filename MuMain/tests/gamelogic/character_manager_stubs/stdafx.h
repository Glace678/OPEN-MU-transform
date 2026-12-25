// Purpose: Minimal headless stubs so CharacterManager.cpp compiles without Win32/OpenGL client headers.
// Entry points: Included first by CharacterManager.cpp and CharacterManagerSafetyTests.cpp.
// Collaborators: CharacterManager.cpp and character_manager_stubs/GameLogic/Items/CSItemOption.h.
// Invariant: Stub layouts expose only the fields and constants read by CCharacterManager.
#pragma once

#include <cstdint>

using BYTE = std::uint8_t;
using WORD = std::uint16_t;

enum CLASS_TYPE : std::uint8_t
{
    CLASS_WIZARD          = 0,
    CLASS_KNIGHT          = 1,
    CLASS_ELF             = 2,
    CLASS_DARK            = 3,
    CLASS_DARK_LORD       = 4,
    CLASS_SUMMONER        = 5,
    CLASS_RAGEFIGHTER     = 6,
    CLASS_SOULMASTER      = 8,
    CLASS_BLADEKNIGHT     = 9,
    CLASS_MUSEELF         = 10,
    CLASS_BLOODYSUMMONER  = 13,
    CLASS_GRANDMASTER     = 16,
    CLASS_BLADEMASTER     = 17,
    CLASS_HIGHELF         = 18,
    CLASS_DUELMASTER      = 19,
    CLASS_LORDEMPEROR     = 20,
    CLASS_DIMENSIONMASTER = 21,
    CLASS_TEMPLENIGHT     = 22,
};

enum SERVER_CLASS_TYPE : std::uint8_t
{
    DarkWizard      = 0,
    SoulMaster      = 2,
    GrandMaster     = 3,
    DarkKnight      = 4,
    BladeKnight     = 6,
    BladeMaster     = 7,
    FairyElf        = 8,
    MuseElf         = 10,
    HighElf         = 11,
    MagicGladiator  = 12,
    DuelMaster      = 14,
    DarkLord        = 16,
    LordEmperor     = 18,
    Summoner        = 20,
    BloodySummoner  = 22,
    DimensionMaster = 23,
    RageFighter     = 24,
    FistMaster      = 26,
};

enum CLASS_SKIN_INDEX : int
{
    SKIN_CLASS_BLOODYSUMMONER  = 100,
    SKIN_CLASS_GRANDMASTER     = 101,
    SKIN_CLASS_BLADEMASTER     = 102,
    SKIN_CLASS_HIGHELF         = 103,
    SKIN_CLASS_DUELMASTER      = 104,
    SKIN_CLASS_LORDEMPEROR     = 105,
    SKIN_CLASS_DIMENSIONMASTER = 106,
    SKIN_CLASS_TEMPLENIGHT     = 107,
};

constexpr int BOWTYPE_NONE     = 0;
constexpr int BOWTYPE_BOW      = 1;
constexpr int BOWTYPE_CROSSBOW = 2;

constexpr int EQUIPMENT_WEAPON_RIGHT = 0;
constexpr int EQUIPMENT_WEAPON_LEFT  = 1;
constexpr int EQUIPMENT_WING         = 7;
constexpr int MAX_EQUIPMENT          = 12;

constexpr int ITEM_BOW                    = 2048;
constexpr int ITEM_CHAOS_NATURE_BOW       = ITEM_BOW + 6;
constexpr int ITEM_CELESTIAL_BOW          = ITEM_BOW + 17;
constexpr int ITEM_ARROW_VIPER_BOW        = ITEM_BOW + 20;
constexpr int ITEM_STINGER_BOW            = ITEM_BOW + 23;
constexpr int ITEM_AIR_LYN_BOW            = ITEM_BOW + 24;
constexpr int ITEM_CROSSBOW               = ITEM_BOW + 8;
constexpr int ITEM_AQUAGOLD_CROSSBOW      = ITEM_BOW + 14;
constexpr int ITEM_SAINT_CROSSBOW         = ITEM_BOW + 16;
constexpr int ITEM_DIVINE_CB_OF_ARCHANGEL = ITEM_BOW + 18;
constexpr int ITEM_GREAT_REIGN_CROSSBOW   = ITEM_BOW + 19;
constexpr int ITEM_ARROWS                 = ITEM_BOW + 15;
constexpr int ITEM_BOLT                   = ITEM_BOW + 7;

constexpr int MODEL_BOW                    = 3048;
constexpr int MODEL_CHAOS_NATURE_BOW       = MODEL_BOW + 6;
constexpr int MODEL_CELESTIAL_BOW          = MODEL_BOW + 17;
constexpr int MODEL_ARROW_VIPER_BOW        = MODEL_BOW + 20;
constexpr int MODEL_STINGER_BOW            = MODEL_BOW + 23;
constexpr int MODEL_AIR_LYN_BOW            = MODEL_BOW + 24;
constexpr int MODEL_CROSSBOW               = MODEL_BOW + 8;
constexpr int MODEL_AQUAGOLD_CROSSBOW      = MODEL_BOW + 14;
constexpr int MODEL_SAINT_CROSSBOW         = MODEL_BOW + 16;
constexpr int MODEL_DIVINE_CB_OF_ARCHANGEL = MODEL_BOW + 18;
constexpr int MODEL_GREAT_REIGN_CROSSBOW   = MODEL_BOW + 19;

constexpr int ITEM_WING              = 6144;
constexpr int ITEM_WINGS_OF_DARKNESS = ITEM_WING + 6;
constexpr int ITEM_WING_OF_STORM     = ITEM_WING + 36;
constexpr int ITEM_WING_OF_DIMENSION = ITEM_WING + 43;
constexpr int ITEM_CAPE_OF_LORD      = ITEM_WING + 30;
constexpr int ITEM_CAPE_OF_FIGHTER   = ITEM_WING + 49;
constexpr int ITEM_CAPE_OF_OVERRULE  = ITEM_WING + 50;

constexpr int MAX_SKILLS                = 650;
constexpr int AT_SKILL_SUMMON_EXPLOSION = 214;
constexpr int AT_SKILL_SUMMON_REQUIEM   = 215;

constexpr int AT_SET_OPTION_IMPROVE_MAGIC_POWER  = 160;
constexpr int AT_SET_OPTION_IMPROVE_SKILL_ATTACK = 161;

struct ITEM
{
    short Type = -1;
};

struct PART_t
{
    short Type = -1;
};

struct CHARACTER
{
    PART_t Weapon[2]{};
};

struct CHARACTER_ATTRIBUTE
{
    CLASS_TYPE Class          = CLASS_WIZARD;
    int        MagicDamageMin = 0;
    int        MagicDamageMax = 0;
    int        CurseDamageMin = 0;
    int        CurseDamageMax = 0;
};

struct CHARACTER_MACHINE
{
    CHARACTER_ATTRIBUTE Character{};
    ITEM                Equipment[MAX_EQUIPMENT]{};
};

struct SKILL_ATTRIBUTE
{
    std::uint16_t Damage      = 0;
    std::uint8_t  MasteryType = 0;
};

extern CHARACTER_MACHINE* CharacterMachine;
extern SKILL_ATTRIBUTE*   SkillAttribute;
