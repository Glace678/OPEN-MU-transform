// Render the legacy 3D inventory preview without changing the item catalog.
// RenderItem3D resolves the screen anchor and displayed model; RenderObjectScreen places it.
// Legacy model aliases, optional feature macros, and rule priority remain unchanged.
// Screen coordinates are pixels; the model rules offset the world-space mouse ray.
// This file borrows ObjectSelect and model state from the original engine owners.

#include "stdafx.h"

#include "Camera/CameraProjection.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Items/CComGem.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "UI/NewUI/Inventory/NewUIInventoryCtrl.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/Legacy/UIManager.h"
#include "World/MapInfra/MapManager.h"

#include <limits>
#include <optional>
#include <span>

extern OBJECT ObjectSelect;

namespace
{
constexpr int kNoPreviewModel = std::numeric_limits<int>::min();

struct PreviewModel
{
    int model;
    int level;
    int selection;
};

struct PreviewRange
{
    int first;
    int last;

    constexpr bool Matches(int model) const { return model >= first && model <= last; }
};

constexpr PreviewRange ExactPreview(int model) { return {model, model}; }

struct PosePreviewRule
{
    PreviewRange models;
    float offset[3];
    float angles[3];
};

bool MatchPosePreview(std::span<const PosePreviewRule> rules, int model, vec3_t position, vec3_t angle)
{
    for (const auto& rule : rules)
    {
        if (!rule.models.Matches(model))
            continue;

        for (int axis = 0; axis < 3; ++axis)
        {
            if (rule.offset[axis] != 0.f)
                position[axis] += rule.offset[axis];
        }
        Vector(rule.angles[0], rule.angles[1], rule.angles[2], angle);
        return true;
    }
    return false;
}

struct ScalePreviewRule
{
    PreviewRange models;
    float scale;
};

bool MatchScalePreview(std::span<const ScalePreviewRule> rules, int model, float& scale)
{
    for (const auto& rule : rules)
    {
        if (!rule.models.Matches(model))
            continue;
        scale = rule.scale;
        return true;
    }
    return false;
}

struct AnchorPreviewRule
{
    PreviewRange items;
    float widthFraction;
    float heightFraction;
};

bool MatchAnchorPreview(
    std::span<const AnchorPreviewRule> rules, int item, float& x, float& y, float width, float height)
{
    for (const auto& rule : rules)
    {
        if (!rule.items.Matches(item))
            continue;
        if (rule.widthFraction != 0.f)
            x += width * rule.widthFraction;
        if (rule.heightFraction != 0.f)
            y += height * rule.heightFraction;
        return true;
    }
    return false;
}

bool TryBasePoseFromKris(int Type, vec3_t Position, vec3_t angle)
{
    static constexpr PosePreviewRule rules10[] = {
        {ExactPreview(MODEL_KRIS), {-0.02f, 0.03f, 0.f}, {180.f, 270.f, 15.f}},
        {ExactPreview(MODEL_BOLT), {0.f, 0.f, 0.f}, {0.f, 270.f, 15.f}},
        {ExactPreview(MODEL_ARROWS), {0.f, 0.f, 0.f}, {0.f, 270.f, 15.f}},
        {ExactPreview(MODEL_LIGHT_SPEAR), {0.f, 0.05f, 0.f}, {0.f, 90.f, 20.f}},
        {ExactPreview(MODEL_CELESTIAL_BOW), {0.f, 0.f, 0.f}, {0.f, 90.f, 15.f}},
        {ExactPreview(MODEL_SYLPHID_RAY_HELM), {0.03f, -0.06f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_VENOM_MIST_HELM), {-0.03f, 0.07f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_VENOM_MIST_ARMOR), {0.f, 0.1f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_DRAGON_KNIGHT_ARMOR), {0.f, 0.07f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_SYLPH_WIND_BOW), {0.f, 0.12f, 0.f}, {180.f, -90.f, 15.f}},
        {ExactPreview(MODEL_GRAND_VIPER_STAFF), {0.025f, -0.1f, 0.f}, {180.f, 0.f, 8.f}},
    };
    if (MatchPosePreview(rules10, Type, Position, angle))
        return true;
    return false;
}

bool TryBasePoseFromBookOfSahamutt(int Type, vec3_t Position, vec3_t angle)
{
    if (Type >= MODEL_BOOK_OF_SAHAMUTT && Type <= MODEL_STAFF + 29)
    {
        Vector(0.f, 0.f, 0.f, angle);
        return true;
    }
    if (Type == MODEL_SOLEIL_SCEPTER)
    {
        Position[1] += 0.1f;
        Position[0] -= 0.01;
        Vector(180.f, 90.f, 13.f, angle);
        return true;
    }
    static constexpr PosePreviewRule rules5[] = {
        {ExactPreview(MODEL_ASHCROW_ARMOR), {0.f, 0.03f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_ECLIPSE_HELM), {-0.02f, 0.05f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_ECLIPSE_ARMOR), {0.f, 0.05f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_IRIS_ARMOR), {0.f, -0.05f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_VALIANT_ARMOR), {0.f, -0.05f, 0.f}, {-90.f, 0.f, 0.f}},
    };
    if (MatchPosePreview(rules5, Type, Position, angle))
        return true;
    if (MODEL_MISTERY_HELM <= Type && MODEL_LILIUM_HELM >= Type)
    {
        Position[1] -= 0.05f;
        Vector(-90.f, 25.f, 0.f, angle);
        return true;
    }
    if (MODEL_GLORIOUS_ARMOR <= Type && MODEL_LILIUM_ARMOR >= Type)
    {
        Position[1] -= 0.08f;
        Vector(-90.f, 0.f, 0.f, angle);
        return true;
    }
    if (Type == MODEL_DAYBREAK)
    {
        Position[0] -= 0.02f;
        Position[1] += 0.03f;
        Vector(180.f, 90.f, 15.f, angle);
        return true;
    }
    return false;
}

bool TryBasePoseFromShiningScepter(int Type, vec3_t Position, vec3_t angle)
{
    static constexpr PosePreviewRule rules4[] = {
        {ExactPreview(MODEL_SHINING_SCEPTER), {0.f, 0.05f, 0.f}, {180.f, 90.f, 13.f}},
        {ExactPreview(MODEL_ALBATROSS_BOW), {-0.10f, 0.08f, 0.f}, {180.f, -90.f, 15.f}},
        {ExactPreview(MODEL_STINGER_BOW), {-0.10f, 0.08f, 0.f}, {180.f, -90.f, 15.f}},
        {ExactPreview(MODEL_PLATINA_STAFF), {0.02f, 0.02f, 0.f}, {180.f, 90.f, 8.f}},
        {ExactPreview(MODEL_ARROW_VIPER_BOW), {0.f, 0.f, 0.f}, {180.f, -90.f, 15.f}},
    };
    if (MatchPosePreview(rules4, Type, Position, angle))
        return true;
    if (Type >= MODEL_CROSSBOW && Type < MODEL_BOW + MAX_ITEM_INDEX)
    {
        Vector(90.f, 180.f, 20.f, angle);
        return true;
    }
    if (Type == MODEL_DRAGON_SPEAR)
    {
        Vector(180.f, 270.f, 20.f, angle);
        return true;
    }
    return false;
}

bool TryBasePoseFromSword(int Type, vec3_t Position, vec3_t angle)
{
    if (Type >= MODEL_SWORD && Type < MODEL_STAFF + MAX_ITEM_INDEX)
    {
        switch (Type)
        {
            case MODEL_MISTERY_STICK:
                Position[1] += 0.04f;
                break;
            case MODEL_ANCIENT_STICK:
                Position[0] += 0.02f;
                Position[1] += 0.03f;
                break;
            case MODEL_DEMONIC_STICK:
                Position[0] += 0.02f;
                break;
            case MODEL_STORM_BLITZ_STICK:
                Position[0] -= 0.02f;
                Position[1] -= 0.02f;
                break;
            case MODEL_ETERNAL_WING_STICK:
                Position[0] += 0.01f;
                Position[1] -= 0.01f;
                break;
        }

        if (!ItemAttribute[Type - MODEL_ITEM].TwoHand)
        {
            Vector(180.f, 270.f, 15.f, angle);
        }
        else
        {
            Vector(180.f, 270.f, 25.f, angle);
        }
        return true;
    }
    if (Type >= MODEL_SHIELD && Type < MODEL_SHIELD + MAX_ITEM_INDEX)
    {
        Vector(270.f, 270.f, 0.f, angle);
        return true;
    }
    static constexpr PosePreviewRule rules4[] = {
        {ExactPreview(MODEL_HORN_OF_DINORANT), {0.f, 0.f, 0.f}, {-90.f, -90.f, 0.f}},
        {ExactPreview(MODEL_DARK_HORSE_ITEM), {0.f, 0.f, 0.f}, {-90.f, -90.f, 0.f}},
        {ExactPreview(MODEL_DARK_RAVEN_ITEM), {0.f, 0.f, 0.f}, {-90.f, -35.f, 0.f}},
        {ExactPreview(MODEL_SPIRIT), {0.f, 0.f, 0.f}, {-90.f, -90.f, 0.f}},
    };
    if (MatchPosePreview(rules4, Type, Position, angle))
        return true;
    return false;
}

bool TryBasePoseFromCapeOfLord(int Type, vec3_t Position, vec3_t angle)
{
    static constexpr PosePreviewRule rules11[] = {
        {ExactPreview(MODEL_CAPE_OF_LORD), {0.f, 0.f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_EVENT + 16), {0.f, 0.f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_SCROLL_OF_ARCHANGEL), {0.f, 0.f, 0.f}, {270.f, -10.f, 0.f}},
        {ExactPreview(MODEL_BLOOD_BONE), {0.f, 0.f, 0.f}, {270.f, -10.f, 0.f}},
        {ExactPreview(MODEL_INVISIBILITY_CLOAK), {0.f, 0.f, 0.f}, {290.f, 0.f, 0.f}},
        {ExactPreview(MODEL_EVENT + 11), {0.f, 0.f, 0.f}, {-90.f, -20.f, -20.f}},
        {ExactPreview(MODEL_EVENT + 12), {0.f, 0.f, 0.f}, {250.f, 140.f, 0.f}},
        {ExactPreview(MODEL_EVENT + 14), {0.f, 0.f, 0.f}, {255.f, 160.f, 0.f}},
        {ExactPreview(MODEL_EVENT + 15), {0.f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
        {{MODEL_RING_OF_FIRE, MODEL_RING_OF_MAGIC}, {0.f, 0.f, 0.f}, {270.f, 160.f, 20.f}},
        {ExactPreview(MODEL_ARMOR_OF_GUARDSMAN), {0.f, 0.f, 0.f}, {290.f, 0.f, 0.f}},
        {ExactPreview(MODEL_SPLINTER_OF_ARMOR), {0.01f, -0.03f, 0.f}, {270.f, 0.f, 0.f}},
    };
    if (MatchPosePreview(rules11, Type, Position, angle))
        return true;
    return false;
}

bool TryBasePoseFromBlessOfGuardian(int Type, vec3_t Position, vec3_t angle)
{
    static constexpr PosePreviewRule rules9[] = {
        {ExactPreview(MODEL_BLESS_OF_GUARDIAN), {0.f, 0.02f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_CLAW_OF_BEAST), {0.01f, 0.02f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_FRAGMENT_OF_HORN), {0.01f, 0.02f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_BROKEN_HORN), {0.01f, 0.05f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HORN_OF_FENRIR), {0.01f, 0.04f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_OLD_SCROLL), {0.f, -0.04f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_ILLUSION_SORCERER_COVENANT), {0.f, -0.03f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_SCROLL_OF_BLOOD), {0.f, -0.02f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 64), {0.f, 0.02f, 0.f}, {270.f, 0.f, 0.f}},
    };
    if (MatchPosePreview(rules9, Type, Position, angle))
        return true;
    return false;
}

bool TryBasePoseFromFlameOfCondor(int Type, vec3_t Position, vec3_t angle)
{
    static constexpr PosePreviewRule rules10[] = {
        {ExactPreview(MODEL_FLAME_OF_CONDOR), {0.f, 0.045f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_FEATHER_OF_CONDOR), {0.f, 0.04f, 0.f}, {270.f, 120.f, 0.f}},
        {ExactPreview(MODEL_WING_OF_ETERNAL), {0.f, 0.05f, 0.f}, {270.f, -10.f, 0.f}},
        {ExactPreview(MODEL_WING_OF_ILLUSION), {0.f, 0.05f, 0.f}, {270.f, -10.f, 0.f}},
        {ExactPreview(MODEL_WING_OF_RUIN), {0.f, 0.08f, 0.f}, {270.f, -10.f, 0.f}},
        {ExactPreview(MODEL_CAPE_OF_EMPEROR), {0.f, 0.05f, 0.f}, {270.f, -10.f, 0.f}},
        {ExactPreview(MODEL_WINGS_OF_DESPAIR), {0.f, 0.05f, 0.f}, {270.f, 0.f, 2.f}},
        {ExactPreview(MODEL_HELPER + 46), {0.f, -0.04f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 47), {0.f, -0.04f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 48), {0.f, -0.04f, 0.f}, {270.f, 0.f, 0.f}},
    };
    if (MatchPosePreview(rules10, Type, Position, angle))
        return true;
    return false;
}

bool TryBasePoseFromPotion54(int Type, vec3_t Position, vec3_t angle)
{
    static constexpr PosePreviewRule rules10[] = {
        {ExactPreview(MODEL_POTION + 54), {0.f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 58), {0.f, 0.07f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 59), {0.f, 0.06f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 60), {0.f, 0.06f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 61), {0.f, 0.06f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 62), {0.f, 0.06f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 53), {0.f, 0.042f, 0.f}, {180.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 43), {0.005f, -0.027f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 44), {0.005f, -0.03f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 45), {0.005f, -0.02f, 0.f}, {270.f, 0.f, 0.f}},
        {{MODEL_POTION + 70, MODEL_POTION + 71}, {0.01f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
        {{MODEL_POTION + 72, MODEL_POTION + 77}, {0.f, 0.08f, 0.f}, {0.f, 0.f, 0.f}},
    };
    if (MatchPosePreview(rules10, Type, Position, angle))
        return true;
    return false;
}

bool TryBasePoseFromHelper59(int Type, vec3_t Position, vec3_t angle)
{
    static constexpr PosePreviewRule rules11[] = {
        {ExactPreview(MODEL_HELPER + 59), {0.01f, 0.02f, 0.f}, {90.f, 0.f, 0.f}},
        {{MODEL_HELPER + 54, MODEL_HELPER + 58}, {0.f, -0.02f, 0.f}, {270.f, 0.f, 0.f}},
        {{MODEL_POTION + 78, MODEL_POTION + 82}, {0.f, 0.01f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 60), {0.f, -0.06f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 61), {0.f, -0.04f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 83), {0.f, 0.06f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 91), {0.f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 92), {0.f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 93), {0.f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 95), {0.f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 94), {0.01f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
    };
    if (MatchPosePreview(rules11, Type, Position, angle))
        return true;
    return false;
}

bool TryBasePoseFromCherryBlossomPlaybox(int Type, vec3_t Position, vec3_t angle)
{
    if (Type >= MODEL_CHERRY_BLOSSOM_PLAYBOX && Type <= MODEL_GOLDEN_CHERRY_BLOSSOM_BRANCH)
    {
        if (Type == MODEL_CHERRY_BLOSSOM_PLAYBOX)
        {
            Position[1] += 0.01f;
            Vector(270.f, 0.f, 0.f, angle);
        }
        else if (Type == MODEL_CHERRY_BLOSSOM_WINE)
        {
            Position[1] -= 0.01f;
            Vector(270.f, 0.f, 0.f, angle);
        }
        else if (Type == MODEL_CHERRY_BLOSSOM_RICE_CAKE)
        {
            Position[1] += 0.01f;
            Vector(270.f, 0.f, 0.f, angle);
        }
        else if (Type == MODEL_CHERRY_BLOSSOM_FLOWER_PETAL)
        {
            Position[1] += 0.01f;
            Vector(270.f, 0.f, 0.f, angle);
        }
        else if (Type == MODEL_POTION + 88)
        {
            Position[1] += 0.015f;
            Vector(270.f, 0.f, 0.f, angle);
        }
        else if (Type == MODEL_POTION + 89)
        {
            Position[1] += 0.015f;
            Vector(270.f, 0.f, 0.f, angle);
        }
        else if (Type == MODEL_GOLDEN_CHERRY_BLOSSOM_BRANCH)
        {
            Position[1] += 0.015f;
            Vector(270.f, 0.f, 0.f, angle);
        }
        return true;
    }
    static constexpr PosePreviewRule rules3[] = {
        {ExactPreview(MODEL_HELPER + 62), {0.01f, -0.03f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 63), {0.01f, 0.082f, 0.f}, {90.f, 0.f, 0.f}},
        {{MODEL_POTION + 97, MODEL_POTION + 98}, {0.f, 0.09f, 0.f}, {0.f, 0.f, 0.f}},
    };
    if (MatchPosePreview(rules3, Type, Position, angle))
        return true;
    return false;
}

bool TryBasePoseFromPotion96(int Type, vec3_t Position, vec3_t angle)
{
    if (Type == MODEL_POTION + 96)
    {
        Position[1] -= 0.013f;
        Position[0] += 0.003f;
        Vector(270.f, 0.f, 0.f, angle);
        return true;
    }
    if (MODEL_DEMON <= Type && Type <= MODEL_SPIRIT_OF_GUARDIAN)
    {
        switch (Type)
        {
            case MODEL_DEMON:
                Position[1] -= 0.05f;
                break;
            case MODEL_SPIRIT_OF_GUARDIAN:
                Position[1] -= 0.02f;
                break;
        }
        Vector(270.f, -10.f, 0.f, angle);
        return true;
    }
    static constexpr PosePreviewRule rules4[] = {
        {ExactPreview(MODEL_FLAME_OF_DEATH_BEAM_KNIGHT), {0.f, 0.05f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HORN_OF_HELL_MAINE), {0.f, 0.11f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_FEATHER_OF_DARK_PHOENIX), {0.f, 0.11f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_ELITE_TRANSFER_SKELETON_RING), {0.f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
    };
    if (MatchPosePreview(rules4, Type, Position, angle))
        return true;
    if (Type == MODEL_HELPER + 43)
    {

        Position[1] -= 0.03f;
        Vector(90.f, 0.f, 180.f, angle);
        return true;
    }
    if (Type == MODEL_HELPER + 44)
    {
        Position[1] += 0.08f;
        Vector(90.f, 0.f, 0.f, angle);
        return true;
    }
    if (Type == MODEL_HELPER + 45)
    {
        Position[1] += 0.07f;
        Vector(90.f, 0.f, 0.f, angle);
        return true;
    }
    return false;
}

bool TryBasePoseFromJackOlanternTransformationRing(int Type, vec3_t Position, vec3_t angle)
{
    static constexpr PosePreviewRule rules7[] = {
        {ExactPreview(MODEL_JACK_OLANTERN_TRANSFORMATION_RING), {0.f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_CHRISTMAS_TRANSFORMATION_RING), {0.f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_SCROLL_OF_BLOOD), {0.f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_GAME_MASTER_TRANSFORMATION_RING), {0.f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
    };
    if (MatchPosePreview(rules7, Type, Position, angle))
        return true;
    if (Type == MODEL_MOONSTONE_PENDANT)
    {
        Position[0] += 0.00f;
        Position[1] += 0.02f;
        Vector(-48 - 150.f, 0.f, 0.f, angle);
        return true;
    }
    static constexpr PosePreviewRule rules3[] = {
        {ExactPreview(MODEL_GEMSTONE), {0.f, 0.02f, 0.f}, {270.f, 90.f, 0.f}},
        {ExactPreview(MODEL_JEWEL_OF_HARMONY), {0.f, 0.02f, 0.f}, {270.f, -10.f, 0.f}},
        {ExactPreview(MODEL_LOWER_REFINE_STONE), {-0.04f, 0.02f, 0.02f}, {270.f, -10.f, -45.f}},
        {ExactPreview(MODEL_HIGHER_REFINE_STONE), {-0.04f, 0.02f, 0.02f}, {270.f, -10.f, -45.f}},
    };
    if (MatchPosePreview(rules3, Type, Position, angle))
        return true;
    if (Type >= MODEL_PENDANT_OF_LIGHTING && Type < MODEL_HELPER + MAX_ITEM_INDEX && Type != MODEL_LOCHS_FEATHER &&
             Type != MODEL_FRUITS)
    {
        Vector(270.f + 90.f, 0.f, 0.f, angle);
        return true;
    }
    return false;
}

bool TryBasePoseFromPotion12(int Type, vec3_t Position, vec3_t angle, int Level)
{
    if (Type == MODEL_POTION + 12)
    {
        switch (Level)
        {
            case 0:
                Vector(180.f, 0.f, 0.f, angle);
                break;
            case 1:
                Vector(270.f, 90.f, 0.f, angle);
                break;
            case 2:
                Vector(90.f, 0.f, 0.f, angle);
                break;
        }
        return true;
    }
    static constexpr PosePreviewRule rules6[] = {
        {ExactPreview(MODEL_EVENT + 5), {0.f, 0.f, 0.f}, {270.f, 180.f, 0.f}},
        {ExactPreview(MODEL_EVENT + 6), {0.f, 0.f, 0.f}, {270.f, 90.f, 0.f}},
        {ExactPreview(MODEL_EVENT + 7), {0.f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 20), {0.f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_POTION + 27), {0.f, 0.f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_FIRECRACKER), {0.f, 0.08f, 0.f}, {-50.f, -60.f, 0.f}},
    };
    if (MatchPosePreview(rules6, Type, Position, angle))
        return true;
    if (Type == MODEL_GM_GIFT)
    {

        Vector(270.f, -25.f, 0.f, angle);
        return true;
    }
    if (Type >= MODEL_CHAIN_LIGHTNING_PARCHMENT && Type <= MODEL_INNOVATION_PARCHMENT)
    {
        Position[0] += 0.03f;
        Position[1] += 0.03f;
        Vector(270.f, 0.f, 0.f, angle);
        return true;
    }
    return false;
}

bool TryBasePoseFromOrbOfTwistingSlash(int Type, vec3_t Position, vec3_t angle)
{
    static constexpr PosePreviewRule rules7[] = {
        {ExactPreview(MODEL_ORB_OF_TWISTING_SLASH), {0.005f, -0.015f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_VINE_ARMOR), {0.f, -0.1f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_VINE_PANTS), {0.f, -0.08f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_SILK_ARMOR), {0.f, -0.1f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_SILK_PANTS), {0.f, -0.08f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_CRYSTAL_OF_DESTRUCTION), {0.005f, -0.015f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_CRYSTAL_OF_RECOVERY), {0.005f, -0.015f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_CRYSTAL_OF_MULTI_SHOT), {0.005f, -0.015f, 0.f}, {270.f, 0.f, 0.f}},
    };
    if (MatchPosePreview(rules7, Type, Position, angle))
        return true;
    return false;
}

bool TryAccessoryPoseFromSeedFire(int Type, vec3_t Position, vec3_t angle)
{
    static constexpr PosePreviewRule rules10[] = {
        {{MODEL_SEED_FIRE, MODEL_SEED_EARTH}, {0.f, 0.f, 0.f}, {10.f, -10.f, 10.f}},
        {{MODEL_SPHERE_MONO, MODEL_SPHERE_5}, {0.f, 0.f, 0.f}, {0.f, 0.f, 0.f}},
        {{MODEL_SEED_SPHERE_FIRE_1, MODEL_SEED_SPHERE_EARTH_5}, {0.f, 0.f, 0.f}, {0.f, 0.f, 0.f}},
        {ExactPreview(MODEL_PET_RUDOLF), {0.f, -0.05f, 0.f}, {270.f, 40.f, 0.f}},
        {ExactPreview(MODEL_PET_SKELETON), {0.f, -0.05f, 0.f}, {270.f, 40.f, 0.f}},
        {ExactPreview(MODEL_POTION + 140), {0.f, 0.09f, 0.f}, {0.f, 0.f, 0.f}},
        {{MODEL_POTION + 145, MODEL_POTION + 150}, {0.010f, 0.040f, 0.f}, {270.f, 0.f, 0.f}},
        {{MODEL_HELPER + 125, MODEL_HELPER + 127}, {0.007f, -0.035f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 124), {0.f, -0.04f, 0.f}, {270.f, 0.f, 0.f}},
        {ExactPreview(MODEL_PET_PANDA), {0.f, -0.05f, 0.f}, {270.f, 40.f, 0.f}},
    };
    if (MatchPosePreview(rules10, Type, Position, angle))
        return true;
    return false;
}

bool TryAccessoryPoseFromPetUnicorn(int Type, vec3_t Position, vec3_t angle)
{
    if (Type == MODEL_PET_UNICORN)
    {
        Position[0] += 0.01f;
        Position[1] -= 0.05f;
        Vector(255.f, 45.f, 0.f, angle);
        return true;
    }
    if (Type == MODEL_SNOWMAN_TRANSFORMATION_RING)
    {
        Position[0] += 0.02f;
        Position[1] -= 0.02f;
        Vector(300.f, 10.f, 20.f, angle);
        return true;
    }
    if (Type == MODEL_PANDA_TRANSFORMATION_RING)
    {

        Position[1] -= 0.02f;
        Vector(270.f, 0.f, 0.f, angle);
        return true;
    }
    static constexpr PosePreviewRule rules6[] = {
        {ExactPreview(MODEL_SKELETON_TRANSFORMATION_RING), {0.01f, -0.035f, 0.f}, {290.f, -20.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 128), {0.017f, -0.053f, 0.f}, {270.f, -20.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 129), {0.012f, -0.045f, 0.f}, {270.f, -20.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 134), {0.005f, -0.033f, 0.f}, {270.f, -20.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 130), {0.007f, 0.005f, 0.f}, {270.f, -20.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 131), {0.017f, -0.053f, 0.f}, {270.f, -20.f, 0.f}},
    };
    if (MatchPosePreview(rules6, Type, Position, angle))
        return true;
    return false;
}

bool TryAccessoryPoseFromHelper132(int Type, vec3_t Position, vec3_t angle)
{
    static constexpr PosePreviewRule rules8[] = {
        {ExactPreview(MODEL_HELPER + 132), {0.007f, 0.045f, 0.f}, {270.f, -20.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 133), {0.017f, -0.053f, 0.f}, {270.f, -20.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 69), {0.005f, -0.05f, 0.f}, {270.f, -30.f, 0.f}},
    };
    if (MatchPosePreview(rules8, Type, Position, angle))
        return true;
    if (Type == MODEL_HELPER + 70)
    {
        Position[0] += 0.040f;
        Position[1] -= 0.000f;
        Vector(270.f, -0.f, 70.f, angle);
        return true;
    }
    static constexpr PosePreviewRule rules5[] = {
        {ExactPreview(MODEL_HELPER + 81), {0.005f, 0.035f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 82), {0.005f, 0.035f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 93), {0.005f, 0.f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 94), {0.005f, 0.f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_HELPER + 66), {0.01f, -0.05f, 0.f}, {270.0f, 0.0f, 0.0f}},
    };
    if (MatchPosePreview(rules5, Type, Position, angle))
        return true;
    return false;
}

bool TryAccessoryPoseFromPotion100(int Type, vec3_t Position, vec3_t angle)
{
    if (Type == MODEL_POTION + 100)
    {
        Position[0] += 0.01f;
        Position[1] -= 0.05f;
        Vector(0.0f, 0.0f, 0.0f, angle);
        return true;
    }
    if (Type == MODEL_CHRISTMAS_FIRECRACKER)
    {
        Position[0] += 0.02f;
        Position[1] -= 0.03f;

        Vector(290.f, -40.f, 0.f, angle);
        return true;
    }
    static constexpr PosePreviewRule rules6[] = {
        {ExactPreview(MODEL_CHROMATIC_STAFF), {0.02f, -0.06f, 0.f}, {180.f, 90.f, 10.f}},
        {ExactPreview(MODEL_RAVEN_STICK), {0.f, -0.05f, 0.f}, {180.f, 90.f, 10.f}},
        {ExactPreview(MODEL_BEUROBA), {0.f, 0.02f, 0.f}, {180.f, 90.f, 15.f}},
        {ExactPreview(MODEL_STRYKER_SCEPTER), {-0.03f, 0.06f, 0.f}, {180.f, 90.f, 2.f}},
        {ExactPreview(MODEL_AIR_LYN_BOW), {-0.07f, 0.07f, 0.f}, {180.f, -90.f, 15.f}},
        {ExactPreview(MODEL_CRYSTAL_OF_FLAME_STRIKE), {0.005f, -0.015f, 0.f}, {270.f, 0.f, 0.f}},
    };
    if (MatchPosePreview(rules6, Type, Position, angle))
        return true;
    return false;
}

bool TryAccessoryPoseFromHelper71(int Type, vec3_t Position, vec3_t angle, int Select)
{
    if (Type == MODEL_HELPER + 71 || Type == MODEL_HELPER + 72 || Type == MODEL_HELPER + 73 ||
             Type == MODEL_HELPER + 74 || Type == MODEL_HELPER + 75)
    {
        Position[1] += 0.07f;
        Vector(270.f, 180.f, 0.f, angle);
        if (Select != 1)
        {
            angle[1] = WorldTime * 0.2f;
        }
        return true;
    }
    if (Type >= static_cast<int>(MODEL_TYPE_CHARM_MIXWING) + EWS_BEGIN &&
             Type <= static_cast<int>(MODEL_TYPE_CHARM_MIXWING) + EWS_END)
    {
        Position[1] -= 0.03f;
        Vector(-90.f, 0.f, 0.f, angle);
        return true;
    }
    if (Type == MODEL_HELPER + 97 || Type == MODEL_HELPER + 98 || Type == MODEL_POTION + 91)
    {
        Position[1] -= 0.04f;
        Position[0] += 0.002f;
        Vector(270.0f, 0.0f, 0.0f, angle);
        return true;
    }
    if (Type == MODEL_HELPER + 99)
    {
        Position[0] += 0.002f;
        Position[1] += 0.025f;
        Vector(270.0f, 180.0f, 45.0f, angle);
        return true;
    }
    if (Type == MODEL_POTION + 110)
    {
        Position[0] += 0.005f;
        Position[1] -= 0.02f;
        return true;
    }
    if (Type == MODEL_POTION + 111)
    {
        Position[0] += 0.01f;
        Position[1] -= 0.02f;
        return true;
    }
    if (Type == MODEL_HELPER + 107)
    {
        Position[0] -= 0.0f;
        Position[1] += 0.0f;
        Vector(90.0f, 225.0f, 45.0f, angle);
        return true;
    }
    if (Type == MODEL_HELPER + 104)
    {
        Position[0] += 0.01f;
        Position[1] -= 0.03f;
        Vector(270.0f, 0.0f, 0.0f, angle);
        return true;
    }
    return false;
}

bool TryAccessoryPoseFromHelper105(int Type, vec3_t Position, vec3_t angle)
{
    if (Type == MODEL_HELPER + 105)
    {
        Position[0] += 0.01f;
        Position[1] -= 0.03f;
        Vector(270.0f, 0.0f, 0.0f, angle);
        return true;
    }
    if (Type == MODEL_HELPER + 103)
    {
        Position[0] += 0.01f;
        Position[1] += 0.01f;
        Vector(0.0f, 0.0f, 0.0f, angle);
        return true;
    }
    if (Type == MODEL_POTION + 133)
    {
        Position[0] += 0.01f;
        Position[1] -= 0.0f;
        Vector(270.0f, 0.0f, 0.0f, angle);
        return true;
    }
    if (MODEL_SUSPICIOUS_SCRAP_OF_PAPER <= Type && Type <= MODEL_COMPLETE_SECROMICON)
    {
        switch (Type)
        {
            case MODEL_SUSPICIOUS_SCRAP_OF_PAPER: {
                Position[0] += 0.005f;

            }
            break;
            case MODEL_GAIONS_ORDER: {
                Position[0] += 0.005f;
                Position[1] += 0.05f;
                Vector(0.0f, 0.0f, 30.0f, angle);
            }
            break;
            case MODEL_FIRST_SECROMICON_FRAGMENT:
            case MODEL_SECOND_SECROMICON_FRAGMENT:
            case MODEL_THIRD_SECROMICON_FRAGMENT:
            case MODEL_FOURTH_SECROMICON_FRAGMENT:
            case MODEL_FIFTH_SECROMICON_FRAGMENT:
            case MODEL_SIXTH_SECROMICON_FRAGMENT: {
                Position[0] += 0.005f;
                Position[1] += 0.05f;
                Vector(0.0f, 0.0f, 30.0f, angle);
            }
            break;
            case MODEL_COMPLETE_SECROMICON: {
                Position[0] += 0.005f;
                Position[1] += 0.05f;
                Vector(0.0f, 0.0f, 0.0f, angle);
            }
            break;
        }
        return true;
    }
    if (Type >= MODEL_HELPER + 109 && Type <= MODEL_HELPER + 112)
    {
        Position[0] += 0.025f;
        Position[1] -= 0.035f;
        Vector(270.0f, 25.0f, 25.0f, angle);
        return true;
    }
    return false;
}

bool TryAccessoryPoseFromHelper113(int Type, vec3_t Position, vec3_t angle)
{
    if (Type >= MODEL_HELPER + 113 && Type <= MODEL_HELPER + 115)
    {
        Position[0] += 0.005f;
        Position[1] -= 0.00f;
        Vector(270.0f, 0.0f, 0.0f, angle);
        return true;
    }
    if (Type >= MODEL_POTION + 112 && Type <= MODEL_POTION + 113)
    {
        Position[0] += 0.05f;
        Position[1] += 0.009f;
        Vector(270.0f, 180.0f, 45.0f, angle);
        return true;
    }
    if (Type == MODEL_POTION + 120)
    {
        Position[0] += 0.01f;
        Position[1] += 0.05f;
        Vector(270.0f, 0.0f, 0.0f, angle);
        return true;
    }
    if (MODEL_POTION + 134 <= Type && Type <= MODEL_POTION + 139)
    {
        Position[0] += 0.00f;
        Position[1] += 0.05f;
        Vector(270.0f, 0.0f, 0.0f, angle);
        return true;
    }
    if (Type == MODEL_HELPER + 116)
    {
        Position[1] -= 0.03f;
        Position[0] += 0.005f;
        Vector(270.f, 0.f, 0.f, angle);
        return true;
    }
    if (Type >= MODEL_POTION + 114 && Type <= MODEL_POTION + 119)
    {
        Position[0] += 0.00f;
        Position[1] += 0.06f;
        Vector(270.0f, 0.0f, 0.0f, angle);
        return true;
    }
    if (Type >= MODEL_POTION + 126 && Type <= MODEL_POTION + 129)
    {
        Position[0] += 0.00f;
        Position[1] += 0.06f;
        Vector(270.0f, 0.0f, 0.0f, angle);
        return true;
    }
    if (Type >= MODEL_POTION + 130 && Type <= MODEL_POTION + 132)
    {
        Position[0] += 0.00f;
        Position[1] += 0.06f;
        Vector(270.0f, 0.0f, 0.0f, angle);
        return true;
    }
    if (Type == MODEL_HELPER + 121)
    {
        Position[1] -= 0.04f;
        Vector(270.f, 0.f, 0.f, angle);
        return true;
    }
    return false;
}

bool TryAccessoryPoseFromSacredHelm(int Type, vec3_t Position, vec3_t angle)
{
    static constexpr PosePreviewRule rules9[] = {
        {ExactPreview(MODEL_SACRED_HELM), {0.f, 0.04f, 0.f}, {-90.f, 25.f, 0.f}},
        {ExactPreview(MODEL_ARMORINVEN_60), {0.01f, 0.08f, 0.f}, {0.f, 0.f, 0.f}},
        {ExactPreview(MODEL_ARMORINVEN_61), {0.01f, 0.08f, 0.f}, {0.f, 0.f, 0.f}},
        {ExactPreview(MODEL_ARMORINVEN_62), {0.01f, 0.08f, 0.f}, {0.f, 0.f, 0.f}},
        {ExactPreview(MODEL_ARMORINVEN_74), {0.01f, 0.05f, 0.f}, {90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_SACRED_GLOVE), {0.005f, 0.015f, 0.f}, {-90.f, 0.f, 0.f}},
        {{MODEL_STORM_HARD_GLOVE, MODEL_PIERCING_BLADE_GLOVE}, {0.002f, 0.02f, 0.f}, {0.f, 0.f, 0.f}},
        {ExactPreview(MODEL_PHOENIX_SOUL_STAR), {-0.005f, 0.015f, 0.f}, {0.f, 0.f, 0.f}},
        {ExactPreview(MODEL_CAPE_OF_FIGHTER), {0.015f, 0.01f, 0.f}, {-90.f, 0.f, 0.f}},
        {ExactPreview(MODEL_CAPE_OF_OVERRULE), {0.f, 0.15f, 0.f}, {270.f, -10.f, 0.f}},
        {{MODEL_CHAIN_DRIVE_PARCHMENT, MODEL_INCREASE_BLOCK_PARCHMENT}, {0.03f, 0.03f, 0.f}, {270.f, 0.f, 0.f}},
    };
    if (MatchPosePreview(rules9, Type, Position, angle))
        return true;
    return false;
}

bool TryAccessoryPoseFromWing135(int Type, vec3_t Position, vec3_t angle)
{
    if (Type == MODEL_WING + 135)
    {
        Position[1] += 0.05f;
        Position[0] += 0.005f;
        return true;
    }
    if (Type >= MODEL_HELPER + 135 && Type <= MODEL_HELPER + 145)
    {
        Position[1] += 0.02f;
        Vector(270.f, 0.f, 0.f, angle);
        return true;
    }
    if (Type == MODEL_POTION + 160 || Type == MODEL_POTION + 161)
    {
        Position[1] += 0.05f;
        Vector(270.f, 0.f, 0.f, angle);
        return true;
    }
    if (COMGEM::Check_Jewel_Com(Type - MODEL_ITEM) != COMGEM::NOGEM)
    {
        Vector(270.f, -10.f, 0.f, angle);
        switch (COMGEM::Check_Jewel_Com(Type - MODEL_ITEM))
        {
            case COMGEM::eLOW_C:
            case COMGEM::eUPPER_C:
                Vector(270.f, -10.f, -45.f, angle);
                break;
            case COMGEM::eLIFE_C:
            case COMGEM::eCREATE_C:
                Position[1] -= 0.05f;
                break;
            case COMGEM::eGEMSTONE_C:
                Position[1] -= 0.05f;
                Vector(270.f, 90.f, 0.f, angle);
                break;
        }
        return true;
    }
    return false;
}

void ApplyBaseModelPose(int Type, vec3_t Position, vec3_t angle, int Level)
{
    if (TryBasePoseFromKris(Type, Position, angle))
        return;
    if (TryBasePoseFromBookOfSahamutt(Type, Position, angle))
        return;
    if (TryBasePoseFromShiningScepter(Type, Position, angle))
        return;
    if (TryBasePoseFromSword(Type, Position, angle))
        return;
    if (TryBasePoseFromCapeOfLord(Type, Position, angle))
        return;
    if (TryBasePoseFromBlessOfGuardian(Type, Position, angle))
        return;
    if (TryBasePoseFromFlameOfCondor(Type, Position, angle))
        return;
    if (TryBasePoseFromPotion54(Type, Position, angle))
        return;
    if (TryBasePoseFromHelper59(Type, Position, angle))
        return;
    if (TryBasePoseFromCherryBlossomPlaybox(Type, Position, angle))
        return;
    if (TryBasePoseFromPotion96(Type, Position, angle))
        return;
    if (TryBasePoseFromJackOlanternTransformationRing(Type, Position, angle))
        return;
    if (TryBasePoseFromPotion12(Type, Position, angle, Level))
        return;
    if (TryBasePoseFromOrbOfTwistingSlash(Type, Position, angle))
        return;
    Vector(270.f, -10.f, 0.f, angle);
}

void ApplyAccessoryPose(int Type, vec3_t Position, vec3_t angle, int Select)
{
    if (TryAccessoryPoseFromSeedFire(Type, Position, angle))
        return;
    if (TryAccessoryPoseFromPetUnicorn(Type, Position, angle))
        return;
    if (TryAccessoryPoseFromHelper132(Type, Position, angle))
        return;
    if (TryAccessoryPoseFromPotion100(Type, Position, angle))
        return;
    if (TryAccessoryPoseFromHelper71(Type, Position, angle, Select))
        return;
    if (TryAccessoryPoseFromHelper105(Type, Position, angle))
        return;
    if (TryAccessoryPoseFromHelper113(Type, Position, angle))
        return;
    if (TryAccessoryPoseFromSacredHelm(Type, Position, angle))
        return;
    if (TryAccessoryPoseFromWing135(Type, Position, angle))
        return;
}

void ApplyFinalModelPose(int Type, vec3_t Position, vec3_t angle)
{
    switch (Type)
    {
        case MODEL_FLAMBERGE: {
            Position[0] -= 0.02f;
            Position[1] += 0.04f;
            Vector(180.f, 270.f, 10.f, angle);
        }
        break;
        case MODEL_SWORD_BREAKER: {
            Vector(180.f, 270.f, 15.f, angle);
        }
        break;
        case MODEL_IMPERIAL_SWORD: {
            Position[1] += 0.02f;
            Vector(180.f, 270.f, 10.f, angle);
        }
        break;
        case MODEL_FROST_MACE: {
            Position[0] -= 0.02f;
            Vector(180.f, 270.f, 15.f, angle);
        }
        break;
        case MODEL_ABSOLUTE_SCEPTER: {
            Position[0] -= 0.02f;
            Position[1] += 0.04f;
            Vector(180.f, 270.f, 15.f, angle);
        }
        break;
        case MODEL_DEADLY_STAFF: {
            Vector(180.f, 90.f, 10.f, angle);
        }
        break;
        case MODEL_IMPERIAL_STAFF: {
            Vector(180.f, 90.f, 10.f, angle);
        }
        break;
        case MODEL_STAFF + 32: {
            Vector(180.f, 90.f, 10.f, angle);
        }
        break;
    }

    switch (Type)
    {
        case MODEL_CHAOS_LIGHTNING_STAFF: {
            Vector(0.f, 0.f, 205.f, angle);
        }
        break;
    }

    switch (Type)
    {
        case MODEL_ORB_OF_HEALING:
        case MODEL_ORB_OF_GREATER_DEFENSE:
        case MODEL_ORB_OF_GREATER_DAMAGE:
        case MODEL_ORB_OF_SUMMONING: {
            Position[0] += 0.005f;
            Position[1] -= 0.02f;
        }
        break;
        case MODEL_POTION + 21: {
            Position[0] += 0.005f;
            Position[1] -= 0.005f;
        }
        break;
        case MODEL_JEWEL_OF_BLESS:
        case MODEL_JEWEL_OF_SOUL:
        case MODEL_JEWEL_OF_CREATION: {
            Position[0] += 0.005f;
            Position[1] += 0.015f;
        }
        break;
    }
}

int ResolvePreviewAnimationModel(int& Type, int Level)
{
    ObjectSelect.Type = Type;
    if (ObjectSelect.Type >= MODEL_HELM && ObjectSelect.Type < MODEL_BOOTS + MAX_ITEM_INDEX ||
        ObjectSelect.Type == MODEL_ARMORINVEN_60 || ObjectSelect.Type == MODEL_ARMORINVEN_61 ||
        ObjectSelect.Type == MODEL_ARMORINVEN_62 || ObjectSelect.Type == MODEL_ARMORINVEN_74)
        ObjectSelect.Type = MODEL_PLAYER;
    else if (ObjectSelect.Type == MODEL_POTION + 12)
    {
        if (Level == 0)
        {
            ObjectSelect.Type = MODEL_EVENT;
            Type              = MODEL_EVENT;
        }
        else if (Level == 2)
        {
            ObjectSelect.Type = MODEL_EVENT + 1;
            Type              = MODEL_EVENT + 1;
        }
    }

    return ObjectSelect.Type;
}

void SetPreviewModelHeight(BMD* b, int Type, vec3_t Position)
{
    if (Type >= MODEL_HELM && Type < MODEL_HELM + MAX_ITEM_INDEX)
    {
        b->BodyHeight = -160.f;

        if (Check_LuckyItem(Type - MODEL_ITEM))
            b->BodyHeight -= 10.0f;
        if (Type == MODEL_HELM + 65 || Type == MODEL_HELM + 70)
            Position[0] += 0.04f;
    }
    else if (Type >= MODEL_ARMOR && Type < MODEL_ARMOR + MAX_ITEM_INDEX)
    {
        b->BodyHeight = -100.f;

        if (Check_LuckyItem(Type - MODEL_ITEM))
            b->BodyHeight -= 13.0f;
    }
    else if (Type >= MODEL_GLOVES && Type < MODEL_GLOVES + MAX_ITEM_INDEX)
        b->BodyHeight = -70.f;
    else if (Type >= MODEL_PANTS && Type < MODEL_PANTS + MAX_ITEM_INDEX)
        b->BodyHeight = -50.f;
    else
        b->BodyHeight = 0.f;
}

float ArmorPreviewScale(int Type)
{
    float Scale = 0.f;
    if (Type >= MODEL_HELM && Type < MODEL_HELM + MAX_ITEM_INDEX)
    {
        Scale = MODEL_MISTERY_HELM <= Type && MODEL_LILIUM_HELM >= Type ? 0.007f : 0.0039f;
        if (Type == MODEL_SYLPHID_RAY_HELM)
            Scale = 0.007f;

        if (Type == MODEL_HELM + 65 || Type == MODEL_HELM + 70)
            Scale = 0.007f;
    }
    else if (Type >= MODEL_ARMOR && Type < MODEL_ARMOR + MAX_ITEM_INDEX)
        Scale = 0.0039f;
    else if (Type >= MODEL_GLOVES && Type < MODEL_GLOVES + MAX_ITEM_INDEX)
        Scale = 0.0038f;
    else if (Type >= MODEL_PANTS && Type < MODEL_PANTS + MAX_ITEM_INDEX)
        Scale = 0.0033f;
    else if (Type >= MODEL_BOOTS && Type < MODEL_BOOTS + MAX_ITEM_INDEX)
        Scale = 0.0032f;
    else if (Type == MODEL_VENOM_MIST_ARMOR)
        Scale = 0.0035f;
    else if (Type == MODEL_VOLCANO_ARMOR)
        Scale = 0.0035f;
    else if (Type == MODEL_DRAGON_KNIGHT_ARMOR)
        Scale = 0.0033f;
    if (Type == MODEL_ASHCROW_ARMOR)
        Scale = 0.0032f;
    else if (Type == MODEL_ECLIPSE_ARMOR)
        Scale = 0.0032f;
    else if (Type == MODEL_GLORIOUS_GLOVES)
        Scale = 0.0032f;
    return Scale;
}

struct PreviewScaleState
{
    float* position;
    float* angle;
    int& renderLevel;
    float& scale;
    float& bodyHeight;
};

bool TryModelScaleFromWingsOfDarkness(int Type, PreviewScaleState& state)
{
    if (Type == MODEL_WINGS_OF_DARKNESS)
    {
        state.scale = 0.0015f;
        return true;
    }
    if (COMGEM::Check_Jewel_Com(Type - MODEL_ITEM) != COMGEM::NOGEM)
    {
        state.scale = 0.004f;
        switch (COMGEM::Check_Jewel_Com(Type - MODEL_ITEM))
        {
            case COMGEM::eLOW_C:
                state.position[0] -= 0.05f;
                state.scale = 0.003f;
                break;
            case COMGEM::eUPPER_C:
                state.position[0] -= 0.05f;
                state.scale = 0.004f;
                break;
            case COMGEM::eCREATE_C:
                state.position[1] += 0.05f;
                state.scale = 0.0025f;
                break;
            case COMGEM::eCHAOS_C:
                state.position[1] += 0.025f;
                state.scale = 0.002f;
                break;
            case COMGEM::ePROTECT_C:
                state.position[1] += 0.05f;
                state.scale = 0.0036f;
                break;
            case COMGEM::eLIFE_C:
                state.position[1] += 0.025f;
                state.scale = 0.0035f;
                break;
            case COMGEM::eGEMSTONE_C:
                state.position[1] += 0.05f;
                state.scale = 0.0035f;
                break;
            case COMGEM::eHARMONY_C:
                state.scale = 0.005f;
                break;
        }
        return true;
    }
    if (Type >= MODEL_RED_RIBBON_BOX && Type <= MODEL_BLUE_RIBBON_BOX)
    {
        state.scale = 0.001f;
        state.position[1] -= 0.05f;
        return true;
    }
    static constexpr ScalePreviewRule rules3[] = {
        {{MODEL_SEED_FIRE, MODEL_SEED_EARTH}, 0.0022f},
        {{MODEL_SPHERE_MONO, MODEL_SPHERE_5}, 0.0017f},
        {{MODEL_SEED_SPHERE_FIRE_1, MODEL_SEED_SPHERE_EARTH_5}, 0.0017f},
    };
    if (MatchScalePreview(rules3, Type, state.scale))
        return true;
    return false;
}

bool TryModelScaleFromWing(int Type, PreviewScaleState& state)
{
    if (Type >= MODEL_WING && Type < MODEL_WING + MAX_ITEM_INDEX)
    {
        state.scale = 0.002f;
        return true;
    }
    static constexpr ScalePreviewRule rules10[] = {
        {ExactPreview(MODEL_PUMPKIN_OF_LUCK), 0.003f},
        {ExactPreview(MODEL_JACK_OLANTERN_FOOD), 0.003f},
        {{MODEL_JACK_OLANTERN_BLESSINGS, MODEL_JACK_OLANTERN_CRY}, 0.0025f},
        {ExactPreview(MODEL_JACK_OLANTERN_DRINK), 0.001f},
    };
    if (MatchScalePreview(rules10, Type, state.scale))
        return true;
    if (Type >= MODEL_PINK_CHOCOLATE_BOX && Type <= MODEL_BLUE_CHOCOLATE_BOX)
    {
        state.scale = 0.002f;
        state.position[1] += 0.05f;
        Vector(0.f, state.angle[1], 0.f, state.angle);
        return true;
    }
    if (Type >= MODEL_EVENT + 21 && Type <= MODEL_EVENT + 23)
    {
        state.scale = 0.002f;
        if (Type == MODEL_EVENT + 21)
            state.position[1] += 0.08f;
        else
            state.position[1] += 0.06f;
        Vector(0.f, state.angle[1], 0.f, state.angle);
        return true;
    }
    static constexpr ScalePreviewRule rules7[] = {
        {ExactPreview(MODEL_POTION + 21), 0.002f},
        {ExactPreview(MODEL_GREAT_REIGN_CROSSBOW), 0.002f},
        {ExactPreview(MODEL_EVENT + 11), 0.0015f},
        {ExactPreview(MODEL_DARK_HORSE_ITEM), 0.0015f},
        {ExactPreview(MODEL_DARK_RAVEN_ITEM), 0.005f},
        {ExactPreview(MODEL_CAPE_OF_LORD), 0.002f},
        {ExactPreview(MODEL_EVENT + 16), 0.002f},
    };
    if (MatchScalePreview(rules7, Type, state.scale))
        return true;
    return false;
}

bool TryModelScaleFromScrollOfArchangel(int Type, PreviewScaleState& state)
{
    static constexpr ScalePreviewRule rules13[] = {
        {ExactPreview(MODEL_SCROLL_OF_ARCHANGEL), 0.002f},
        {ExactPreview(MODEL_BLOOD_BONE), 0.0018f},
        {ExactPreview(MODEL_INVISIBILITY_CLOAK), 0.0018f},
        {ExactPreview(MODEL_HELPER + 46), 0.0018f},
        {ExactPreview(MODEL_HELPER + 47), 0.0018f},
        {ExactPreview(MODEL_HELPER + 48), 0.0018f},
        {ExactPreview(MODEL_POTION + 54), 0.0024f},
        {ExactPreview(MODEL_POTION + 58), 0.0012f},
        {ExactPreview(MODEL_POTION + 59), 0.0010f},
        {ExactPreview(MODEL_POTION + 60), 0.0010f},
        {ExactPreview(MODEL_POTION + 61), 0.0009f},
        {ExactPreview(MODEL_POTION + 62), 0.0009f},
        {ExactPreview(MODEL_POTION + 53), 0.00078f},
        {ExactPreview(MODEL_HELPER + 43), 0.0021f},
        {ExactPreview(MODEL_HELPER + 44), 0.0021f},
        {ExactPreview(MODEL_HELPER + 45), 0.0021f},
        {{MODEL_POTION + 70, MODEL_POTION + 71}, 0.0028f},
    };
    if (MatchScalePreview(rules13, Type, state.scale))
        return true;
    return false;
}

bool TryModelScaleFromPotion72(int Type, PreviewScaleState& state)
{
    static constexpr ScalePreviewRule rules12[] = {
        {{MODEL_POTION + 72, MODEL_POTION + 77}, 0.0025f},
        {ExactPreview(MODEL_HELPER + 59), 0.0008f},
        {{MODEL_HELPER + 54, MODEL_HELPER + 58}, 0.004f},
        {{MODEL_POTION + 78, MODEL_POTION + 82}, 0.0025f},
        {ExactPreview(MODEL_HELPER + 60), 0.005f},
        {ExactPreview(MODEL_HELPER + 61), 0.0018f},
        {ExactPreview(MODEL_POTION + 83), 0.0009f},
        {ExactPreview(MODEL_HELPER + 43), 0.0021f},
        {ExactPreview(MODEL_HELPER + 44), 0.0021f},
        {ExactPreview(MODEL_HELPER + 45), 0.0021f},
        {ExactPreview(MODEL_POTION + 91), 0.0034f},
        {ExactPreview(MODEL_POTION + 92), 0.0024f},
        {ExactPreview(MODEL_POTION + 93), 0.0024f},
        {ExactPreview(MODEL_POTION + 95), 0.0024f},
    };
    if (MatchScalePreview(rules12, Type, state.scale))
        return true;
    return false;
}

bool TryModelScaleFromPotion94(int Type, PreviewScaleState& state)
{
    static constexpr ScalePreviewRule rules11[] = {
        {ExactPreview(MODEL_POTION + 94), 0.0022f},
        {ExactPreview(MODEL_CHERRY_BLOSSOM_PLAYBOX), 0.0031f},
        {ExactPreview(MODEL_CHERRY_BLOSSOM_WINE), 0.0044f},
        {ExactPreview(MODEL_CHERRY_BLOSSOM_RICE_CAKE), 0.0031f},
        {ExactPreview(MODEL_CHERRY_BLOSSOM_FLOWER_PETAL), 0.0061f},
        {ExactPreview(MODEL_POTION + 88), 0.0035f},
        {ExactPreview(MODEL_POTION + 89), 0.0035f},
        {ExactPreview(MODEL_GOLDEN_CHERRY_BLOSSOM_BRANCH), 0.0035f},
        {{MODEL_HELPER + 62, MODEL_HELPER + 63}, 0.002f},
        {{MODEL_POTION + 97, MODEL_POTION + 98}, 0.003f},
        {ExactPreview(MODEL_POTION + 96), 0.0028f},
    };
    if (MatchScalePreview(rules11, Type, state.scale))
        return true;
    return false;
}

bool TryModelScaleFromDemon(int Type, PreviewScaleState& state)
{
    if (MODEL_DEMON == Type || Type == MODEL_SPIRIT_OF_GUARDIAN)
    {
        switch (Type)
        {
            case MODEL_DEMON:
                state.scale = 0.0005f;
                break;
            case MODEL_SPIRIT_OF_GUARDIAN:
                state.scale = 0.0016f;
                break;
        }
        return true;
    }
    static constexpr ScalePreviewRule rules10[] = {
        {ExactPreview(MODEL_PET_RUDOLF), 0.0015f},
        {ExactPreview(MODEL_PET_PANDA), 0.0020f},
        {ExactPreview(MODEL_SNOWMAN_TRANSFORMATION_RING), 0.0026f},
        {ExactPreview(MODEL_PANDA_TRANSFORMATION_RING), 0.0026f},
        {ExactPreview(MODEL_HELPER + 69), 0.0023f},
        {ExactPreview(MODEL_HELPER + 70), 0.0018f},
        {ExactPreview(MODEL_HELPER + 81), 0.0012f},
        {ExactPreview(MODEL_HELPER + 82), 0.0012f},
        {ExactPreview(MODEL_HELPER + 93), 0.0021f},
        {ExactPreview(MODEL_HELPER + 94), 0.0021f},
    };
    if (MatchScalePreview(rules10, Type, state.scale))
        return true;
    return false;
}

bool TryModelScaleFromDivineSwordOfArchangel(int Type, PreviewScaleState& state)
{
    if (Type == MODEL_DIVINE_SWORD_OF_ARCHANGEL)
    {
        if (state.renderLevel >= 0)
        {
            state.scale = 0.0025f;
        }
        else
        {
            state.scale     = 0.001f;
            state.renderLevel = 0;
        }
        return true;
    }
    if (Type == MODEL_DIVINE_STAFF_OF_ARCHANGEL)
    {
        if (state.renderLevel >= 0)
        {
            state.scale = 0.0019f;
        }
        else
        {
            state.scale     = 0.001f;
            state.renderLevel = 0;
        }
        return true;
    }
    if (Type == MODEL_DIVINE_CB_OF_ARCHANGEL)
    {
        if (state.renderLevel >= 0)
        {
            state.scale = 0.0025f;
        }
        else
        {
            state.scale     = 0.0015f;
            state.renderLevel = 0;
        }
        return true;
    }
    static constexpr ScalePreviewRule rules4[] = {
        {{MODEL_BATTLE_SCEPTER, MODEL_LORD_SCEPTER}, 0.003f},
        {ExactPreview(MODEL_GREAT_LORD_SCEPTER), 0.0025f},
        {ExactPreview(MODEL_STRYKER_SCEPTER), 0.0024f},
        {ExactPreview(MODEL_EVENT + 12), 0.0012f},
    };
    if (MatchScalePreview(rules4, Type, state.scale))
        return true;
    return false;
}

bool TryModelScaleFromEvent13(int Type, PreviewScaleState& state)
{
    static constexpr ScalePreviewRule rules11[] = {
        {ExactPreview(MODEL_EVENT + 13), 0.0025f},
        {ExactPreview(MODEL_EVENT + 14), 0.0028f},
        {ExactPreview(MODEL_EVENT + 15), 0.0023f},
        {{MODEL_JEWEL_OF_CREATION, (MODEL_TEAR_OF_ELF) - 1}, 0.0025f},
        {{MODEL_TEAR_OF_ELF, (MODEL_POTION + 27) - 1}, 0.0028f},
        {ExactPreview(MODEL_FIRECRACKER), 0.007f},
        {ExactPreview(MODEL_CHRISTMAS_FIRECRACKER), 0.0025f},
        {ExactPreview(MODEL_GM_GIFT), 0.0014f},
        {ExactPreview(MODEL_MOONSTONE_PENDANT), 0.0025f},
        {ExactPreview(MODEL_GEMSTONE), 0.0035f},
        {ExactPreview(MODEL_JEWEL_OF_HARMONY), 0.005f},
    };
    if (MatchScalePreview(rules11, Type, state.scale))
        return true;
    return false;
}

bool TryModelScaleFromLowerRefineStone(int Type, PreviewScaleState& state)
{
    if (Type == MODEL_LOWER_REFINE_STONE)
    {
        state.position[1] += -0.005f;
        state.scale = 0.0035f;
        return true;
    }
    if (Type == MODEL_HIGHER_REFINE_STONE)
    {
        state.position[1] += -0.005f;
        state.scale = 0.004f;
        return true;
    }
    static constexpr ScalePreviewRule rules9[] = {
        {ExactPreview(MODEL_SIEGE_POTION), 0.0025f},
        {ExactPreview(MODEL_HELPER + 43), 0.0021f},
        {ExactPreview(MODEL_HELPER + 44), 0.0021f},
        {ExactPreview(MODEL_HELPER + 45), 0.0021f},
        {ExactPreview(MODEL_HELPER + 7), 0.0025f},
        {ExactPreview(MODEL_LIFE_STONE_ITEM), 0.0025f},
        {ExactPreview(MODEL_SPLINTER_OF_ARMOR), 0.0019f},
        {ExactPreview(MODEL_BLESS_OF_GUARDIAN), 0.004f},
        {ExactPreview(MODEL_CLAW_OF_BEAST), 0.004f},
        {ExactPreview(MODEL_FRAGMENT_OF_HORN), 0.004f},
        {ExactPreview(MODEL_BROKEN_HORN), 0.007f},
    };
    if (MatchScalePreview(rules9, Type, state.scale))
        return true;
    return false;
}

bool TryModelScaleFromHornOfFenrir(int Type, PreviewScaleState& state)
{
    static constexpr ScalePreviewRule rules14[] = {
        {ExactPreview(MODEL_HORN_OF_FENRIR), 0.005f},
        {ExactPreview(MODEL_SYLPH_WIND_BOW), 0.0022f},
        {ExactPreview(MODEL_OLD_SCROLL), 0.0013f},
        {ExactPreview(MODEL_ILLUSION_SORCERER_COVENANT), 0.003f},
        {ExactPreview(MODEL_SCROLL_OF_BLOOD), 0.003f},
        {ExactPreview(MODEL_POTION + 64), 0.003f},
        {ExactPreview(MODEL_FLAME_OF_DEATH_BEAM_KNIGHT), 0.003f},
        {ExactPreview(MODEL_HORN_OF_HELL_MAINE), 0.0035f},
        {ExactPreview(MODEL_FEATHER_OF_DARK_PHOENIX), 0.0035f},
        {ExactPreview(MODEL_EYE_OF_ABYSSAL), 0.003f},
        {ExactPreview(MODEL_FLAME_OF_CONDOR), 0.005f},
        {ExactPreview(MODEL_FEATHER_OF_CONDOR), 0.005f},
        {ExactPreview(MODEL_DAYBREAK), 0.0028f},
        {ExactPreview(MODEL_ALBATROSS_BOW), 0.0020f},
    };
    if (MatchScalePreview(rules14, Type, state.scale))
        return true;
    return false;
}

bool TryModelScaleFromStingerBow(int Type, PreviewScaleState& state)
{
    static constexpr ScalePreviewRule rules8[] = {
        {ExactPreview(MODEL_STINGER_BOW), 0.0032f},
        {ExactPreview(MODEL_LOCHS_FEATHER), 0.003f},
        {ExactPreview(MODEL_FRUITS), 0.003f},
        {ExactPreview(MODEL_POTION + 100), 0.0040f},
    };
    if (MatchScalePreview(rules8, Type, state.scale))
        return true;
    if (Type >= MODEL_POTION && Type < MODEL_POTION + MAX_ITEM_INDEX)
    {
        state.scale = 0.0035f;
        return true;
    }
    if (Type >= MODEL_SPEAR && Type < MODEL_SPEAR + MAX_ITEM_INDEX)
    {
        if (Type == MODEL_DRAGON_SPEAR)
            state.scale = 0.0018f;
        else if (Type == MODEL_BEUROBA)
            state.scale = 0.0025f;
        else
            state.scale = 0.0021f;
        return true;
    }
    if (Type >= MODEL_STAFF && Type < MODEL_STAFF + MAX_ITEM_INDEX)
    {
        if (Type >= MODEL_MISTERY_STICK && Type <= MODEL_ETERNAL_WING_STICK)
            state.scale = 0.0028f;
        else if (Type >= MODEL_BOOK_OF_SAHAMUTT && Type <= MODEL_STAFF + 29)
            state.scale = 0.004f;
        else if (Type == MODEL_CHROMATIC_STAFF)
            state.scale = 0.0028f;
        else if (Type == MODEL_RAVEN_STICK)
            state.scale = 0.0028f;
        else
            state.scale = 0.0022f;
        return true;
    }
    static constexpr ScalePreviewRule rules5[] = {
        {ExactPreview(MODEL_ARROWS), 0.0011f},
        {ExactPreview(MODEL_BOLT), 0.0012f},
        {ExactPreview(MODEL_EVENT + 6), 0.0039f},
        {ExactPreview(MODEL_EVENT + 8), 0.0015f},
        {ExactPreview(MODEL_EVENT + 9), 0.0019f},
    };
    if (MatchScalePreview(rules5, Type, state.scale))
        return true;
    return false;
}

bool TryScaleOverrideFromEvent10(int Type, PreviewScaleState& state)
{
    static constexpr ScalePreviewRule rules8[] = {
        {ExactPreview(MODEL_EVENT + 10), 0.001f},
        {{MODEL_CHAIN_LIGHTNING_PARCHMENT, MODEL_INNOVATION_PARCHMENT}, 0.0023f},
        {ExactPreview(MODEL_HELPER + 66), 0.0020f},
        {ExactPreview(MODEL_POTION + 140), 0.0026f},
        {ExactPreview(MODEL_SKELETON_TRANSFORMATION_RING), 0.0033f},
        {ExactPreview(MODEL_PET_SKELETON), 0.0009f},
        {{MODEL_POTION + 145, MODEL_POTION + 150}, 0.0018f},
        {{MODEL_HELPER + 125, MODEL_HELPER + 127}, 0.0013f},
    };
    if (MatchScalePreview(rules8, Type, state.scale))
        return true;
#ifdef LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM
    if (Type == MODEL_HELPER + 128)  // 매조각상
    {
        state.scale = 0.0035f;
        return true;
    }
    if (Type == MODEL_HELPER + 129)  // 양조각상
    {
        state.scale = 0.0035f;
        return true;
    }
    if (Type == MODEL_HELPER + 134)  // 편자
    {
        state.scale = 0.0033f;
        return true;
    }
#endif  //LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM
    return false;
}

bool TryScaleOverrideFromHelper130(int Type, PreviewScaleState& state)
{
#ifdef LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM_PART_2
    if (Type == MODEL_HELPER + 130)  // 오크참
    {
        state.scale = 0.0032f;
        return true;
    }
    if (Type == MODEL_HELPER + 131)  // 메이플참
    {
        state.scale = 0.0033f;
        return true;
    }
    if (Type == MODEL_HELPER + 132)  // 골든오크참
    {
        state.scale = 0.0025f;
        return true;
    }
    if (Type == MODEL_HELPER + 133)  // 골든메이플참
    {
        state.scale = 0.0033f;
        return true;
    }
#endif  //LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM_PART_2
    if (Type == MODEL_HELPER + 71 || Type == MODEL_HELPER + 72 || Type == MODEL_HELPER + 73 ||
             Type == MODEL_HELPER + 74 || Type == MODEL_HELPER + 75)
    {
        state.scale = 0.0019f;
        return true;
    }
    static constexpr ScalePreviewRule rules6[] = {
        {ExactPreview(MODEL_AIR_LYN_BOW), 0.0023f},
        {ExactPreview(MODEL_HELPER + 97), 0.0028f},
        {ExactPreview(MODEL_HELPER + 98), 0.0028f},
        {ExactPreview(MODEL_POTION + 91), 0.0028f},
        {ExactPreview(MODEL_HELPER + 99), 0.0025f},
        {ExactPreview(MODEL_POTION + 110), 0.004f},
        {ExactPreview(MODEL_HELPER + 107), 0.0034f},
        {ExactPreview(MODEL_POTION + 133), 0.0030f},
    };
    if (MatchScalePreview(rules6, Type, state.scale))
        return true;
    return false;
}

bool TryScaleOverrideFromHelper105(int Type, PreviewScaleState& state)
{
    if (Type == MODEL_HELPER + 105)
    {
        state.scale = 0.002f;
        return true;
    }
    if (MODEL_SUSPICIOUS_SCRAP_OF_PAPER <= Type && Type <= MODEL_COMPLETE_SECROMICON)
    {
        switch (Type)
        {
            case MODEL_SUSPICIOUS_SCRAP_OF_PAPER: {
                state.scale = 0.004f;
            }
            break;
            case MODEL_GAIONS_ORDER: {
                state.scale = 0.005f;
            }
            break;
            case MODEL_FIRST_SECROMICON_FRAGMENT:
            case MODEL_SECOND_SECROMICON_FRAGMENT:
            case MODEL_THIRD_SECROMICON_FRAGMENT:
            case MODEL_FOURTH_SECROMICON_FRAGMENT:
            case MODEL_FIFTH_SECROMICON_FRAGMENT:
            case MODEL_SIXTH_SECROMICON_FRAGMENT: {
                state.scale = 0.004f;
            }
            break;
            case MODEL_COMPLETE_SECROMICON: {
                state.scale = 0.003f;
            }
            break;
        }
        return true;
    }
    static constexpr ScalePreviewRule rules5[] = {
        {ExactPreview(MODEL_PET_UNICORN), 0.0015f},
        {ExactPreview(MODEL_WING + 130), 0.0012f},
        {{MODEL_POTION + 134, MODEL_POTION + 139}, 0.0050f},
        {{MODEL_HELPER + 109, MODEL_HELPER + 112}, 0.0045f},
        {{MODEL_HELPER + 113, MODEL_HELPER + 115}, 0.0018f},
    };
    if (MatchScalePreview(rules5, Type, state.scale))
        return true;
    return false;
}

bool TryScaleOverrideFromPotion112(int Type, PreviewScaleState& state)
{
    static constexpr ScalePreviewRule rules11[] = {
        {{MODEL_POTION + 112, MODEL_POTION + 113}, 0.0032f},
        {ExactPreview(MODEL_HELPER + 116), 0.0021f},
        {{MODEL_POTION + 114, MODEL_POTION + 119}, 0.0038f},
        {{MODEL_POTION + 126, MODEL_POTION + 129}, 0.0038f},
        {{MODEL_POTION + 130, MODEL_POTION + 132}, 0.0038f},
    };
    if (MatchScalePreview(rules11, Type, state.scale))
        return true;
    if (Type == MODEL_HELPER + 121)
    {
        state.scale = 0.0018f;

        return true;
    }
    static constexpr ScalePreviewRule rules6[] = {
        {ExactPreview(MODEL_HELPER + 124), 0.0018f},
        {{MODEL_CAPE_OF_FIGHTER, MODEL_CAPE_OF_OVERRULE}, 0.002f},
        {ExactPreview(MODEL_WING + 135), 0.0012f},
        {{MODEL_SACRED_GLOVE, MODEL_PIERCING_BLADE_GLOVE}, 0.0035f},
        {ExactPreview(MODEL_PHOENIX_SOUL_STAR), 0.003f},
        {{MODEL_CHAIN_DRIVE_PARCHMENT, MODEL_INCREASE_BLOCK_PARCHMENT}, 0.0023f},
    };
    if (MatchScalePreview(rules6, Type, state.scale))
        return true;
    return false;
}

bool TryScaleOverrideFromArmorinven60(int Type, PreviewScaleState& state)
{
    if (Type == MODEL_ARMORINVEN_60 || Type == MODEL_ARMORINVEN_62 || Type == MODEL_ARMORINVEN_61 ||
             Type == MODEL_ARMORINVEN_74)
    {
        state.bodyHeight = -100.f;
        state.scale         = 0.0039f;
        return true;
    }
    // LEM_TSET  상승의 보석, 연장의 보석 스케일[lem_2010.9.7]
    if (Type >= MODEL_HELPER + 135 && Type <= MODEL_HELPER + 145)
    {
        state.scale = 0.001f;
        return true;
    }
    if (Type == MODEL_POTION + 160 || Type == MODEL_POTION + 161)
    {
        state.scale = 0.001f;
        return true;
    }
    if (Type == MODEL_HELM + 62 || Type == MODEL_HELM + 63 || Type == MODEL_HELM + 65 ||
             Type == MODEL_HELM + 70)
    {
        state.scale = 0.001f;
        return true;
    }
    return false;
}

void ApplyInitialModelScale(int Type, PreviewScaleState& state)
{
    if (TryModelScaleFromWingsOfDarkness(Type, state))
        return;
    if (TryModelScaleFromWing(Type, state))
        return;
    if (TryModelScaleFromScrollOfArchangel(Type, state))
        return;
    if (TryModelScaleFromPotion72(Type, state))
        return;
    if (TryModelScaleFromPotion94(Type, state))
        return;
    if (TryModelScaleFromDemon(Type, state))
        return;
    if (TryModelScaleFromDivineSwordOfArchangel(Type, state))
        return;
    if (TryModelScaleFromEvent13(Type, state))
        return;
    if (TryModelScaleFromLowerRefineStone(Type, state))
        return;
    if (TryModelScaleFromHornOfFenrir(Type, state))
        return;
    if (TryModelScaleFromStingerBow(Type, state))
        return;
    state.scale = 0.0025f;
}

void ApplyLateModelScale(int Type, PreviewScaleState& state)
{
    if (TryScaleOverrideFromEvent10(Type, state))
        return;
    if (TryScaleOverrideFromHelper130(Type, state))
        return;
    if (TryScaleOverrideFromHelper105(Type, state))
        return;
    if (TryScaleOverrideFromPotion112(Type, state))
        return;
    if (TryScaleOverrideFromArmorinven60(Type, state))
        return;
}

void ResolveOtherModelScale(int Type, PreviewScaleState& state)
{
    ApplyInitialModelScale(Type, state);

    if (Type >= static_cast<int>(MODEL_TYPE_CHARM_MIXWING) + EWS_BEGIN &&
        Type <= static_cast<int>(MODEL_TYPE_CHARM_MIXWING) + EWS_END)
    {
        state.scale = 0.0020f;
    }

    ApplyLateModelScale(Type, state);
}

bool TryScreenAnchorFromSword(int Type, int Level, float& sx, float& sy, float Width, float Height)
{
    if (Type >= ITEM_SWORD && Type < ITEM_SWORD + MAX_ITEM_INDEX)
    {
        sx += Width * 0.8f;
        sy += Height * 0.85f;
        return true;
    }
    if (Type >= ITEM_AXE && Type < ITEM_MACE + MAX_ITEM_INDEX)
    {
        if (Type == ITEM_DIVINE_SCEPTER_OF_ARCHANGEL)
        {
            sx += Width * 0.6f;
            sy += Height * 0.5f;
        }
        else
        {
            sx += Width * 0.8f;
            sy += Height * 0.7f;
        }
        return true;
    }
    if (Type >= ITEM_SPEAR && Type < ITEM_SPEAR + MAX_ITEM_INDEX)
    {
        sx += Width * 0.6f;
        sy += Height * 0.65f;
        return true;
    }
    static constexpr AnchorPreviewRule rules3[] = {
        {ExactPreview(ITEM_CELESTIAL_BOW), 0.5f, 0.5f},
        {ExactPreview(ITEM_GREAT_REIGN_CROSSBOW), 0.7f, 0.75f},
        {ExactPreview(ITEM_ARROW_VIPER_BOW), 0.5f, 0.55f},
    };
    if (MatchAnchorPreview(rules3, Type, sx, sy, Width, Height))
        return true;
    if (Type >= ITEM_CROSSBOW && Type < ITEM_BOW + MAX_ITEM_INDEX)
    {
        sx += Width * 0.7f;
        sy += Height * 0.7f;
        return true;
    }
    if (Type >= ITEM_STAFF && Type < ITEM_STAFF + MAX_ITEM_INDEX)
    {
        sx += Width * 0.6f;
        sy += Height * 0.55f;
        return true;
    }
    return false;
}

bool TryScreenAnchorFromShield(int Type, int Level, float& sx, float& sy, float Width, float Height)
{
    if (Type >= ITEM_SHIELD && Type < ITEM_SHIELD + MAX_ITEM_INDEX)
    {
        sx += Width * 0.5f;
        if (Type == ITEM_GRAND_SOUL_SHIELD)
            sy += Height * 0.7f;
        else if (Type == ITEM_ELEMENTAL_SHIELD)
            sy += Height * 0.9f;
        else if (Type == ITEM_CROSS_SHIELD)
        {
            sx += Width * 0.05f;
            sy += Height * 0.5f;
        }
        else
            sy += Height * 0.6f;
        return true;
    }
    if (Type >= ITEM_HELM && Type < ITEM_HELM + MAX_ITEM_INDEX)
    {
        sx += Width * 0.5f;
        sy += Height * 0.8f;
        return true;
    }
    if (Type >= ITEM_ARMOR && Type < ITEM_ARMOR + MAX_ITEM_INDEX)
    {
        sx += Width * 0.5f;
        if (Type == ITEM_PAD_ARMOR || Type == ITEM_BONE_ARMOR || Type == ITEM_SCALE_ARMOR)
        {
            sy += Height * 1.05f;
        }
        else if (Type == ITEM_LEGENDARY_ARMOR || Type == ITEM_BRASS_ARMOR)
        {
            sy += Height * 1.1f;
        }
        else if (Type == ITEM_DARK_PHOENIX_ARMOR || Type == ITEM_GRAND_SOUL_ARMOR || Type == ITEM_THUNDER_HAWK_ARMOR)
        {
            sy += Height * 0.8f;
        }
        else if (Type == ITEM_STORM_CROW_ARMOR)
        {
            sy += Height * 1.0f;
        }
        else
        {
            sy += Height * 0.8f;
        }
        return true;
    }
    if (Type >= ITEM_PANTS && Type < ITEM_BOOTS + MAX_ITEM_INDEX)
    {
        sx += Width * 0.5f;
        sy += Height * 0.9f;
        return true;
    }
    if (Type == ITEM_LOCHS_FEATHER && Level == 1)
    {
        sx += Width * 0.55f;
        sy += Height * 0.85f;
        return true;
    }
    return false;
}

bool TryScreenAnchorFromLochsFeather(int Type, int Level, float& sx, float& sy, float Width, float Height)
{
    static constexpr AnchorPreviewRule rules3[] = {
        {ExactPreview(ITEM_LOCHS_FEATHER), 0.6f, 1.f},
        {ExactPreview(ITEM_FRUITS), 0.6f, 1.f},
        {ExactPreview(ITEM_SCROLL_OF_ARCHANGEL), 0.5f, 0.9f},
        {ExactPreview(ITEM_BLOOD_BONE), 0.5f, 0.9f},
        {ExactPreview(ITEM_INVISIBILITY_CLOAK), 0.5f, 0.75f},
    };
    if (MatchAnchorPreview(rules3, Type, sx, sy, Width, Height))
        return true;
    if (Type == ITEM_WEAPON_OF_ARCHANGEL)
    {
        switch (Level)
        {
            case 0:
                sx += Width * 0.5f;
                sy += Height * 0.5f;
                break;
            case 1:
                sx += Width * 0.7f;
                sy += Height * 0.8f;
                break;
            case 2:
                sx += Width * 0.7f;
                sy += Height * 0.7f;
                break;
        }
        return true;
    }
    if (Type == ITEM_WIZARDS_RING)
    {
        switch (Level)
        {
            case 0:
                sx += Width * 0.5f;
                sy += Height * 0.65f;
                break;
            case 1:
            case 2:
            case 3:
                sx += Width * 0.5f;
                sy += Height * 0.8f;
                break;
        }
        return true;
    }
    if (Type == ITEM_ARMOR_OF_GUARDSMAN)
    {
        sx += Width * 0.5f;
        sy += Height * 0.5f;
        return true;
    }
    return false;
}

bool TryScreenAnchorFromDarkHorseItem(int Type, int Level, float& sx, float& sy, float Width, float Height)
{
    static constexpr AnchorPreviewRule rules5[] = {
        {ExactPreview(ITEM_DARK_HORSE_ITEM), 0.5f, 0.6f},
        {ExactPreview(ITEM_CAPE_OF_LORD), 0.5f, 0.5f},
        {ExactPreview(ITEM_SPIRIT), 0.5f, 0.9f},
        {ExactPreview(ITEM_SIEGE_POTION), 0.5f, 0.5f},
        {ExactPreview(ITEM_HELPER + 7), 0.5f, 0.9f},
    };
    if (MatchAnchorPreview(rules5, Type, sx, sy, Width, Height))
        return true;
    if (Type == ITEM_LIFE_STONE_ITEM)
    {
        switch (Level)
        {
            case 0:
                sx += Width * 0.5f;
                sy += Height * 0.8f;
                break;
            case 1:
                sx += Width * 0.5f;
                sy += Height * 0.5f;
                break;
        }
        return true;
    }
    if (Type == ITEM_SPLINTER_OF_ARMOR)
    {
        sx += Width * 0.5f;
        sy += Height * 0.5f;
        return true;
    }
    if (Type == MODEL_BLESS_OF_GUARDIAN)
    {
        sx += Width * 0.5f;
        sy += Height * 0.5f;
        return true;
    }
    return false;
}

bool TryScreenAnchorFromClawOfBeast(int Type, int Level, float& sx, float& sy, float Width, float Height)
{
    static constexpr AnchorPreviewRule rules4[] = {
        {ExactPreview(MODEL_CLAW_OF_BEAST), 0.5f, 0.5f},
        {ExactPreview(MODEL_FRAGMENT_OF_HORN), 0.5f, 0.5f},
        {ExactPreview(MODEL_BROKEN_HORN), 0.5f, 0.5f},
        {ExactPreview(MODEL_HORN_OF_FENRIR), 0.5f, 0.5f},
    };
    if (MatchAnchorPreview(rules4, Type, sx, sy, Width, Height))
        return true;
    if (Type >= ITEM_HELPER && Type < ITEM_HELPER + MAX_ITEM_INDEX)
    {
        sx += Width * 0.5f;
        sy += Height * 0.7f;
        return true;
    }
    if (Type == ITEM_POTION + 12)
    {
        sx += Width * 0.5f;
        sy += Height * 0.5f;
        return true;
    }
    if (Type == ITEM_BOX_OF_LUCK && (Level == 3 || Level == 13))
    {
        sx += Width * 0.5f;
        sy += Height * 0.5f;
        return true;
    }
    if (Type == ITEM_BOX_OF_LUCK && (Level == 14 || Level == 15))
    {
        sx += Width * 0.5f;
        sy += Height * 0.8f;
        return true;
    }
    if (Type == ITEM_ALE && Level == 1)
    {
        sx += Width * 0.5f;
        sy += Height * 0.8f;
        return true;
    }
    if (Type == ITEM_DEVILS_EYE || Type == ITEM_DEVILS_KEY || Type == ITEM_DEVILS_INVITATION)
    {
        sx += Width * 0.5f;
        sy += Height * 0.5f;
        return true;
    }
    return false;
}

bool TryScreenAnchorFromPotion21(int Type, int Level, float& sx, float& sy, float Width, float Height)
{
    if (Type == ITEM_POTION + 21)
    {
        switch (Level)
        {
            case 0:
                sx += Width * 0.5f;
                sy += Height * 0.5f;
                break;
            case 1:
                sx += Width * 0.4f;
                sy += Height * 0.8f;
                break;
            case 2:
                sx += Width * 0.4f;
                sy += Height * 0.8f;
                break;
            case 3:
                sx += Width * 0.5f;
                sy += Height * 0.5f;
                break;
        }
        return true;
    }
    if (Type >= ITEM_JEWEL_OF_CREATION && Type < ITEM_TEAR_OF_ELF)
    {
        if (Type == ITEM_BROKEN_SWORD_DARK_STONE && Level == 1)
        {
            sx += Width * 0.5f;
            sy += Height * 0.8f;
        }
        else
        {
            sx += Width * 0.5f;
            sy += Height * 0.95f;
        }
        return true;
    }
    static constexpr AnchorPreviewRule rules4[] = {
        {{ITEM_JACK_OLANTERN_BLESSINGS, ITEM_JACK_OLANTERN_CRY}, 0.5f, 0.5f},
        {{ITEM_TEAR_OF_ELF, (ITEM_POTION + 27) - 1}, 0.5f, 0.9f},
        {ExactPreview(ITEM_JEWEL_OF_GUARDIAN), 0.5f, 0.5f},
        {ExactPreview(INDEX_COMPILED_CELE), 0.55f, 0.8f},
        {ExactPreview(INDEX_COMPILED_SOUL), 0.55f, 0.8f},
    };
    if (MatchAnchorPreview(rules4, Type, sx, sy, Width, Height))
        return true;
    return false;
}

bool TryScreenAnchorFromWingsOfSpirits(int Type, int Level, float& sx, float& sy, float Width, float Height)
{
    static constexpr AnchorPreviewRule rules4[] = {
        {ExactPreview(ITEM_WINGS_OF_SPIRITS), 0.5f, 0.45f},
        {ExactPreview(ITEM_WINGS_OF_SOUL), 0.5f, 0.4f},
        {ExactPreview(ITEM_WINGS_OF_DRAGON), 0.5f, 0.75f},
        {ExactPreview(ITEM_WINGS_OF_DARKNESS), 0.5f, 0.55f},
    };
    if (MatchAnchorPreview(rules4, Type, sx, sy, Width, Height))
        return true;
    if (Type == ITEM_POTION + 100)
    {
        sx += Width * 0.49f;
        //sy += Height*0.28f;
        sy += Height * 0.28f;
        return true;
    }
    if (COMGEM::Check_Jewel_Com(Type) != COMGEM::NOGEM)
    {
        sx += Width * 0.55f;
        sy += Height * 0.82f;
        return true;
    }
    if (Type >= ITEM_POTION && Type < ITEM_POTION + MAX_ITEM_INDEX)
    {
        sx += Width * 0.5f;
        sy += Height * 0.95f;
        return true;
    }
    if ((Type >= ITEM_ORB_OF_RAGEFUL_BLOW && Type <= ITEM_ORB_OF_GREATER_FORTITUDE) ||
             (Type >= ITEM_ORB_OF_FIRE_SLASH && Type <= ITEM_ORB_OF_DEATH_STAB))
    {
        sx += Width * 0.5f;
        sy += Height * 0.75f;
        return true;
    }
    if (Type == ITEM_HELPER + 66)
    {
        sx += Width * 1.5f;
        sy += Height * 1.5f;
        return true;
    }
    if (Type == ITEM_CAPE_OF_FIGHTER)
    {
        sx += Width * 0.5f;
        sy += Height * 0.5f;
        return true;
    }
    return false;
}

bool TryScreenAnchorFromCapeOfOverrule(int Type, int Level, float& sx, float& sy, float Width, float Height)
{
    if (Type == ITEM_CAPE_OF_OVERRULE)
    {
        sx += Width * 0.5f;
        sy += Height * 0.5f;
        return true;
    }
    return false;
}

void ApplyScreenAnchor(int Type, int Level, float& sx, float& sy, float Width, float Height)
{
    if (TryScreenAnchorFromSword(Type, Level, sx, sy, Width, Height))
        return;
    if (TryScreenAnchorFromShield(Type, Level, sx, sy, Width, Height))
        return;
    if (TryScreenAnchorFromLochsFeather(Type, Level, sx, sy, Width, Height))
        return;
    if (TryScreenAnchorFromDarkHorseItem(Type, Level, sx, sy, Width, Height))
        return;
    if (TryScreenAnchorFromClawOfBeast(Type, Level, sx, sy, Width, Height))
        return;
    if (TryScreenAnchorFromPotion21(Type, Level, sx, sy, Width, Height))
        return;
    if (TryScreenAnchorFromWingsOfSpirits(Type, Level, sx, sy, Width, Height))
        return;
    if (TryScreenAnchorFromCapeOfOverrule(Type, Level, sx, sy, Width, Height))
        return;
    sx += Width * 0.5f;
    sy += Height * 0.6f;
}

bool IsPreviewHovered(float sx, float sy, float Width, float Height, bool PickUp)
{
    if ((g_pPickedItem != nullptr && !PickUp) || !SEASON3B::CheckMouseIn(sx, sy, Width, Height))
        return false;

#ifdef PBG_ADD_INGAMESHOPMSGBOX
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_INGAMESHOP))
        return true;
#endif

    return !g_pNewUISystem->CheckMouseUse();
}

std::optional<PreviewModel> TryPreviewModelFromBoxOfLuck(int Type, int Level, bool Success)
{
    if (Type == ITEM_BOX_OF_LUCK && Level == 1)  // 성탄의별
    {
        return PreviewModel{MODEL_EVENT + 4, Level, Success};
    }
    if (Type == ITEM_BOX_OF_LUCK && Level == 2)
    {
        return PreviewModel{MODEL_EVENT + 5, Level, Success};
    }
    if (Type == ITEM_BOX_OF_LUCK && Level == 3)
    {
        return PreviewModel{MODEL_EVENT + 6, Level, Success};
    }
    if (Type == ITEM_BOX_OF_LUCK && Level == 5)
    {
        return PreviewModel{MODEL_EVENT + 8, Level, Success};
    }
    if (Type == ITEM_BOX_OF_LUCK && Level == 6)
    {
        return PreviewModel{MODEL_EVENT + 9, Level, Success};
    }
    if (Type == ITEM_BOX_OF_LUCK && 8 <= Level && Level <= 12)
    {
        return PreviewModel{MODEL_EVENT + 10, Level, Success};
    }
    if (Type == ITEM_BOX_OF_LUCK && Level == 13)
    {
        return PreviewModel{MODEL_EVENT + 6, Level, Success};
    }
    if (Type == ITEM_BOX_OF_LUCK && (Level == 14 || Level == 15))
    {
        return PreviewModel{MODEL_EVENT + 5, Level, Success};
    }
    if (Type == ITEM_LOCHS_FEATHER && Level == 1)
    {
        return PreviewModel{MODEL_EVENT + 16, Level, Success};
    }
    if (Type == ITEM_ALE && Level == 1)
    {
        return PreviewModel{MODEL_EVENT + 7, Level, Success};
    }
    return std::nullopt;
}

std::optional<PreviewModel> TryPreviewModelFromPotion21(int Type, int Level, bool Success)
{
    if (Type == ITEM_POTION + 21)
    {
        switch (Level)
        {
            case 1:
                return PreviewModel{MODEL_EVENT + 11, Level, Success};
            case 2:
                return PreviewModel{MODEL_EVENT + 11, Level, Success};
            case 3:
                return PreviewModel{Type + MODEL_ITEM, Level, Success};
            default:
                return PreviewModel{Type + MODEL_ITEM, Level, Success};
        }
        return PreviewModel{kNoPreviewModel, Level, Success};
    }
    if (Type == ITEM_PUMPKIN_OF_LUCK)
    {
        return PreviewModel{MODEL_PUMPKIN_OF_LUCK, Level, Success};
    }
    if (Type >= ITEM_JACK_OLANTERN_BLESSINGS && Type <= ITEM_JACK_OLANTERN_CRY)
    {
        return PreviewModel{MODEL_JACK_OLANTERN_BLESSINGS, Level, Success};
    }
    if (Type == ITEM_JACK_OLANTERN_FOOD)
    {
        return PreviewModel{MODEL_JACK_OLANTERN_FOOD, Level, Success};
    }
    if (Type == ITEM_JACK_OLANTERN_DRINK)
    {
        return PreviewModel{MODEL_JACK_OLANTERN_DRINK, Level, Success};
    }
    if (Type == ITEM_PINK_CHOCOLATE_BOX)
    {
        switch (Level)
        {
            case 0:
                return PreviewModel{MODEL_PINK_CHOCOLATE_BOX, Level, Success};
            case 1:
                return PreviewModel{MODEL_EVENT + 21, Level, Success};
        }
        return PreviewModel{kNoPreviewModel, Level, Success};
    }
    if (Type == ITEM_RED_CHOCOLATE_BOX)
    {
        switch (Level)
        {
            case 0:
                return PreviewModel{MODEL_RED_CHOCOLATE_BOX, Level, Success};
            case 1:
                return PreviewModel{MODEL_EVENT + 22, Level, Success};
        }
        return PreviewModel{kNoPreviewModel, Level, Success};
    }
    return std::nullopt;
}

std::optional<PreviewModel> TryPreviewModelFromBlueChocolateBox(int Type, int Level, bool Success)
{
    if (Type == ITEM_BLUE_CHOCOLATE_BOX)
    {
        switch (Level)
        {
            case 0:
                return PreviewModel{MODEL_BLUE_CHOCOLATE_BOX, Level, Success};
            case 1:
                return PreviewModel{MODEL_EVENT + 23, Level, Success};
        }
        return PreviewModel{kNoPreviewModel, Level, Success};
    }
    if (Type == ITEM_WEAPON_OF_ARCHANGEL)
    {
        switch (Level)
        {
            case 0:
                return PreviewModel{MODEL_DIVINE_STAFF_OF_ARCHANGEL, -1, Success};
            case 1:
                return PreviewModel{MODEL_DIVINE_SWORD_OF_ARCHANGEL, -1, Success};
            case 2:
                return PreviewModel{MODEL_DIVINE_CB_OF_ARCHANGEL, -1, Success};
        }
        return PreviewModel{kNoPreviewModel, Level, Success};
    }
    if (Type == ITEM_SCROLL_OF_EMPEROR_RING_OF_HONOR)
    {
        switch (Level)
        {
            case 0:
                return PreviewModel{Type + MODEL_ITEM, Level, Success};
            case 1:
                return PreviewModel{MODEL_EVENT + 12, -1, Success};
        }
        return PreviewModel{kNoPreviewModel, Level, Success};
    }
    if (Type == ITEM_BROKEN_SWORD_DARK_STONE)
    {
        switch (Level)
        {
            case 0:
                return PreviewModel{Type + MODEL_ITEM, Level, Success};
            case 1:
                return PreviewModel{MODEL_EVENT + 13, -1, Success};
        }
        return PreviewModel{kNoPreviewModel, Level, Success};
    }
    if (Type == ITEM_WIZARDS_RING)
    {
        switch (Level)
        {
            case 0:
                return PreviewModel{MODEL_EVENT + 15, Level, Success};
            case 1:
            case 2:
            case 3:
                return PreviewModel{MODEL_EVENT + 14, Level, Success};
        }
        return PreviewModel{kNoPreviewModel, Level, Success};
    }
    return std::nullopt;
}

std::optional<PreviewModel> TryPreviewModelFromLifeStoneItem(int Type, int Level, bool Success)
{
    if (Type == ITEM_LIFE_STONE_ITEM && Level == 1)
    {
        return PreviewModel{MODEL_EVENT + 18, Level, Success};
    }
    if (Type == ITEM_POTION + 100)
    {
        bool _Angle;
        if (g_pLuckyCoinRegistration->GetItemRotation())
        {
            _Angle = true;
        }
        else
        {
            _Angle = Success;
        }

        return PreviewModel{MODEL_POTION + 100, Level, _Angle};
    }
    if (Type == ITEM_SACRED_ARMOR)
    {
        return PreviewModel{MODEL_ARMORINVEN_60, Level, Success};
    }
    if (Type == ITEM_STORM_HARD_ARMOR)
    {
        return PreviewModel{MODEL_ARMORINVEN_61, Level, Success};
    }
    if (Type == ITEM_PIERCING_ARMOR)
    {
        return PreviewModel{MODEL_ARMORINVEN_62, Level, Success};
    }
    if (Type == ITEM_PHOENIX_SOUL_ARMOR)
    {
        return PreviewModel{MODEL_ARMORINVEN_74, Level, Success};
    }
    return std::nullopt;
}

PreviewModel ResolveItemPreviewModel(int Type, int Level, bool Success)
{
    if (const auto model = TryPreviewModelFromBoxOfLuck(Type, Level, Success))
        return *model;
    if (const auto model = TryPreviewModelFromPotion21(Type, Level, Success))
        return *model;
    if (const auto model = TryPreviewModelFromBlueChocolateBox(Type, Level, Success))
        return *model;
    if (const auto model = TryPreviewModelFromLifeStoneItem(Type, Level, Success))
        return *model;
    return {Type + MODEL_ITEM, Level, Success};
}
}

void RenderObjectScreen(int Type, int ItemLevel, int excellentFlags, int ancientDiscriminator, vec3_t Target,
                        int Select, bool PickUp)
{
    const int Level = ItemLevel;
    vec3_t Direction, Position;
    VectorSubtract(Target, MousePosition, Direction);
    constexpr float pickupRayFraction = 0.07f;
    constexpr float normalRayFraction = 0.1f;
    VectorMA(MousePosition, PickUp ? pickupRayFraction : normalRayFraction, Direction, Position);

    ApplyBaseModelPose(Type, Position, ObjectSelect.Angle, Level);
    ApplyAccessoryPose(Type, Position, ObjectSelect.Angle, Select);
    ApplyFinalModelPose(Type, Position, ObjectSelect.Angle);

    if (1 == Select)
    {
        ObjectSelect.Angle[1] = WorldTime * 0.45f;
    }

    BMD* b = &Models[ResolvePreviewAnimationModel(Type, Level)];
    b->CurrentAction                 = 0;
    ObjectSelect.AnimationFrame      = 0;
    ObjectSelect.PriorAnimationFrame = 0;
    ObjectSelect.PriorAction         = 0;

    SetPreviewModelHeight(b, Type, Position);

    float Scale = 0.f;
    if (Type >= MODEL_HELM && Type < MODEL_BOOTS + MAX_ITEM_INDEX)
        Scale = ArmorPreviewScale(Type);
    else
    {
        PreviewScaleState state{Position, ObjectSelect.Angle, ItemLevel, Scale, b->BodyHeight};
        ResolveOtherModelScale(Type, state);
    }

    b->Animation(BoneTransform, ObjectSelect.AnimationFrame, ObjectSelect.PriorAnimationFrame, ObjectSelect.PriorAction,
                 ObjectSelect.Angle, ObjectSelect.HeadAngle, false, false);

    CHARACTER Armor;
    OBJECT*   o = &Armor.Object;
    o->Type     = Type;
    ItemObjectAttribute(o);
    o->LightEnable = false;
    Armor.Class    = CLASS_ELF;

#ifdef PBG_ADD_ITEMRESIZE
    int ScreenPos_X = 0, ScreenPos_Y = 0;
    CameraProjection::WorldToScreen(g_Camera, Position, &ScreenPos_X, &ScreenPos_Y);
#endif  //PBG_ADD_ITEMRESIZE

    o->Scale = Scale;

    VectorCopy(Position, o->Position);

    vec3_t Light;
    float  alpha = o->Alpha;

    Vector(1.f, 1.f, 1.f, Light);

    RenderPartObject(o, Type, NULL, Light, alpha, ItemLevel, excellentFlags, ancientDiscriminator, true, true, true);
}

void RenderItem3D(float sx, float sy, float Width, float Height, int Type, int Level, int excellentFlags,
                  int ancientDiscriminator, bool PickUp)
{

    const bool Success = IsPreviewHovered(sx, sy, Width, Height, PickUp);
    ApplyScreenAnchor(Type, Level, sx, sy, Width, Height);
    if (Type >= ITEM_SACRED_GLOVE && Type <= ITEM_PHOENIX_SOUL_STAR)
    {
        sx -= Width * 0.25f;
        sy -= Height * 0.25f;
    }

    vec3_t Position;
    CameraProjection::ScreenToWorldRay(g_Camera, (int)(sx), (int)(sy), Position, false);

    const auto preview = ResolveItemPreviewModel(Type, Level, Success);
    if (preview.model == kNoPreviewModel)
        return;

    RenderObjectScreen(preview.model, preview.level, excellentFlags, ancientDiscriminator, Position,
                       preview.selection, PickUp);
}
