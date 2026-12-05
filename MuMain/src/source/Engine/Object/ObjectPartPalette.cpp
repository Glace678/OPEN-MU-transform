// Purpose: choose the three item-part lighting passes without mixing their color rules.
// Entry: PartObjectColor replaces RGB, PartObjectColor2 tints existing RGB, PartObjectColor3 sets a fixed accent.
// Callers: inventory preview and world-part rendering use the same public signatures in ZzzObject.h.
// Models: named-weapon overrides precede monk glove aliases, then the shared armor section/slot policy.
// Invariant: frame-scaled opacity and per-channel multiplication stay in their original order.

#include "stdafx.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Social/MonkSystem.h"
#include "Render/Textures/ZzzOpenglUtil.h"

#include <array>

namespace
{
struct Rgb
{
    float red;
    float green;
    float blue;
};

struct ModelColor
{
    int model;
    unsigned char color;
};

constexpr ModelColor kWeaponColors[] = {
    {MODEL_CELESTIAL_BOW, 9},
    {MODEL_GREAT_REIGN_CROSSBOW, 9},
    {MODEL_ORB_OF_GREATER_FORTITUDE, 2},
    {MODEL_DIVINE_CB_OF_ARCHANGEL, 10},
    {MODEL_DRAGON_SOUL_STAFF, 5},
    {MODEL_RUNE_BLADE, 10},
    {MODEL_ELEMENTAL_SHIELD, 6},
    {MODEL_DRAGON_SPEAR, 9},
    {MODEL_BATTLE_SCEPTER, 9},
    {MODEL_MASTER_SCEPTER, 10},
    {MODEL_GREAT_SCEPTER, 12},
    {MODEL_KNIGHT_BLADE, 10},
    {MODEL_DARK_REIGN_BLADE, 5},
    {MODEL_ARROW_VIPER_BOW, 16},
    {MODEL_STAFF_OF_KUNDUN, 17},
    {MODEL_GREAT_LORD_SCEPTER, 16},
    {MODEL_BONE_BLADE, 18},
    {MODEL_GRAND_VIPER_STAFF, 19},
    {MODEL_SYLPH_WIND_BOW, 20},
    {MODEL_EXPLOSION_BLADE, 23},
    {MODEL_SOLEIL_SCEPTER, 22},
    {MODEL_DAYBREAK, 24},
    {MODEL_PLATINA_STAFF, 25},
    {MODEL_ALBATROSS_BOW, 26},
    {MODEL_SHINING_SCEPTER, 28},
    {MODEL_SWORD_DANCER, 27},
    {MODEL_MISTERY_STICK, 24},
    {MODEL_VIOLENT_WIND_STICK, 15},
    {MODEL_RED_WING_STICK, 1},
    {MODEL_ANCIENT_STICK, 3},
    {MODEL_DEMONIC_STICK, 30},
    {MODEL_STORM_BLITZ_STICK, 21},
    {MODEL_ETERNAL_WING_STICK, 5},
    {MODEL_BOOK_OF_NEIL, 1},
    {MODEL_IMPERIAL_SWORD, 8},
    {MODEL_DEADLY_STAFF, 1},
    {MODEL_IMPERIAL_STAFF, 19},
    {MODEL_ABSOLUTE_SCEPTER, 40},
    {MODEL_FROST_BARRIER, 29},
    {MODEL_STINGER_BOW, 35},
    {MODEL_GUARDIAN_SHILED, 36},
    {MODEL_CROSS_SHIELD, 30},
    {MODEL_BEUROBA, 20},
    {MODEL_CHROMATIC_STAFF, 43},
    {MODEL_RAVEN_STICK, 5},
    {MODEL_STRYKER_SCEPTER, 5},
    {MODEL_AIR_LYN_BOW, 36},
};

constexpr auto IndexWeaponColors()
{
    std::array<unsigned char, MAX_MODELS> colors{};
    for (const auto [model, color] : kWeaponColors)
    {
        if (colors[model] == 0)
            colors[model] = color;
    }
    return colors;
}

constexpr auto kWeaponByModel = IndexWeaponColors();

constexpr Rgb kBaseColors[] = {
    {1.0f, 0.5f, 0.0f},  // 0
    {1.0f, 0.2f, 0.0f},  // 1
    {0.0f, 0.5f, 1.0f},  // 2
    {0.0f, 0.5f, 1.0f},  // 3
    {0.0f, 0.8f, 0.4f},  // 4
    {1.0f, 1.0f, 1.0f},  // 5
    {0.6f, 0.8f, 0.4f},  // 6
    {0.9f, 0.8f, 1.0f},  // 7
    {0.8f, 0.8f, 1.0f},  // 8
    {0.5f, 0.5f, 0.8f},  // 9
    {0.75f, 0.65f, 0.5f},  // 10
    {0.35f, 0.35f, 0.6f},  // 11
    {0.47f, 0.67f, 0.6f},  // 12
    {0.0f, 0.3f, 0.6f},  // 13
    {0.65f, 0.65f, 0.55f},  // 14
    {0.2f, 0.3f, 0.6f},  // 15
    {0.8f, 0.46f, 0.25f},  // 16
    {0.65f, 0.45f, 0.3f},  // 17
    {0.5f, 0.4f, 0.3f},  // 18
    {0.37f, 0.37f, 1.0f},  // 19
    {0.3f, 0.7f, 0.3f},  // 20
    {0.5f, 0.4f, 1.0f},  // 21
    {0.45f, 0.45f, 0.23f},  // 22
    {0.3f, 0.3f, 0.45f},  // 23
    {0.6f, 0.5f, 0.2f},  // 24
    {0.6f, 0.6f, 0.6f},  // 25
    {0.3f, 0.7f, 0.3f},  // 26
    {0.5f, 0.6f, 0.7f},  // 27
    {0.45f, 0.45f, 0.23f},  // 28
    {0.2f, 0.7f, 0.3f},  // 29
    {0.7f, 0.3f, 0.3f},  // 30
    {0.7f, 0.5f, 0.3f},  // 31
    {0.5f, 0.2f, 0.7f},  // 32
    {0.8f, 0.4f, 0.6f},  // 33
    {0.6f, 0.4f, 0.8f},  // 34
    {0.7f, 0.4f, 0.4f},  // 35
    {0.5f, 0.5f, 0.7f},  // 36
    {0.7f, 0.5f, 0.7f},  // 37
    {0.2f, 0.4f, 0.7f},  // 38
    {0.3f, 0.6f, 0.4f},  // 39
    {0.7f, 0.2f, 0.2f},  // 40
    {0.7f, 0.2f, 0.7f},  // 41
    {0.8f, 0.4f, 0.0f},  // 42
    {0.8f, 0.6f, 0.2f},  // 43
    {0.8f, 0.7f, 0.4f},  // 44
    {0.5f, 0.8f, 0.9f},  // 45
};

// Five armor sections use exactly the same slot colors; unspecified slots use palette entry 0.
constexpr std::array<unsigned char, 74> kArmorColors = {
    0, 1, 0, 3, 5, 0, 6, 0, 0, 2,  // 0..9
    0, 0, 2, 4, 5, 7, 10, 9, 5, 9,  // 10..19
    9, 16, 17, 11, 16, 11, 12, 10, 15, 18,  // 20..29
    19, 20, 21, 22, 24, 25, 26, 27, 28, 29,  // 30..39
    30, 31, 32, 33, 34, 36, 42, 37, 1, 35,  // 40..49
    39, 40, 36, 41, 0, 0, 0, 0, 0, 16,  // 50..59
    42, 18, 0, 0, 0, 0, 0, 0, 0, 0,  // 60..69
    0, 0, 0, 45,  // 70..73
};

int ArmorSlot(int model)
{
    const int item = model - MODEL_ITEM;
    const int section = item / MAX_ITEM_INDEX;
    if (section < 7 || section > 11)
        return -1;
    return item % MAX_ITEM_INDEX;
}

int GloveColor(int model)
{
    const int canonical = g_CMonkSystem.EqualItemModelType(model);
    switch (canonical)
    {
        case MODEL_SACRED_GLOVE: return 16;
        case MODEL_STORM_HARD_GLOVE: return 42;
        case MODEL_PIERCING_BLADE_GLOVE: return 18;
        case MODEL_PHOENIX_SOUL_STAR: return 45;
        default: return 0;
    }
}

int ArmorColor(int model)
{
    switch (model)
    {
        case MODEL_ARMORINVEN_60: return 16;
        case MODEL_ARMORINVEN_61: return 42;
        case MODEL_ARMORINVEN_62: return 18;
        case MODEL_ARMORINVEN_74: return 45;
    }
    const int slot = ArmorSlot(model);
    if (slot < 0 || slot >= static_cast<int>(kArmorColors.size()))
        return 0;
    return kArmorColors[slot];
}

int BaseColor(int model, bool extraMonster)
{
    if (model == MODEL_BALROG || model == MODEL_BILL_OF_BALROG)
        return extraMonster ? 8 : 1;
    if (model == MODEL_VALKYRIE || model == MODEL_SILVER_BOW || model == MODEL_BLUEWING_CROSSBOW)
        return 5;
    if (model == MODEL_LIGHTING_SWORD || model == MODEL_LEGENDARY_STAFF)
        return 2;
    if (model >= MODEL_TEAR_OF_ELF && model < MODEL_POTION + 27)
        return 2;
    if (model >= 0 && model < MAX_MODELS && kWeaponByModel[model] != 0)
        return kWeaponByModel[model];
    const int gloveColor = GloveColor(model);
    if (gloveColor != 0)
        return gloveColor;
    return ArmorColor(model);
}

int TintColor(int model)
{
    switch (model)
    {
        case MODEL_SILVER_BOW:
        case MODEL_BLUEWING_CROSSBOW:
        case MODEL_LIGHTING_SWORD:
        case MODEL_LEGENDARY_STAFF:
            return 2;
        case MODEL_THUNDER_BLADE:
        case MODEL_CELESTIAL_BOW:
        case MODEL_DRAGON_SOUL_STAFF:
        case MODEL_ARMORINVEN_60:
        case MODEL_ARMORINVEN_61:
        case MODEL_ARMORINVEN_62:
            return 0;
    }
    switch (ArmorSlot(model))
    {
        case 4:
        case 14:
        case 15:
        case 17:
        case 39:
        case 40:
        case 41:
        case 42: return 1;
        case 18:
        case 43: return 2;
        case 21:
        case 44: return 3;
        default: return 0;
    }
}
} // namespace

void PartObjectColor(int model, float alpha, float brightness, vec3_t light, bool extraMonster)
{
    const auto color = kBaseColors[BaseColor(model, extraMonster)];
    brightness *= pow(alpha, FPS_ANIMATION_FACTOR);
    Vector(brightness * color.red, brightness * color.green, brightness * color.blue, light);
}

void PartObjectColor2(int model, float alpha, float brightness, vec3_t light, bool)
{
    constexpr Rgb tints[] = {{1.f, 1.f, 1.f}, {1.f, 0.5f, 0.f}, {0.f, 0.5f, 1.f}};
    const int color = TintColor(model);
    brightness *= pow(alpha, FPS_ANIMATION_FACTOR);
    if (color == 3)
    {
        Vector(1.f, 1.f, 1.f, light);
        return;
    }
    const Rgb tint = tints[color];
    light[0] = brightness * tint.red * light[0];
    light[1] = brightness * tint.green * light[1];
    light[2] = brightness * tint.blue * light[2];
}

void PartObjectColor3(int model, float, float, vec3_t light, bool)
{
    const int slot = ArmorSlot(model);
    if (slot == 3 || slot == 9 || slot == 17)
    {
        Vector(1.f, 0.7f, 0.2f, light);
        return;
    }
    Vector(0.1f, 0.6f, 1.0f, light);
}
