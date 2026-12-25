// Purpose: create, animate and render item and Zen drops in the world.
// Entry points: CreateItemDrop, CreateMoneyDrop, MoveItems and RenderItems.
// Dependencies: Items, terrain height, model rendering, editor options and label projection.
// Invariant: preserve draw order, physics steps, random draws and cache refresh ordering.
// Invariant: active-slot bitset is always a superset of live slots; only CreateItemDrop and
//            CreateMoneyDrop set Items[i].Object.Live = true, while external callers may clear
//            Items[i].Object.Live = false directly and rely on lazy bit pruning.
// Distances are world units; the item screen anchor is stored in pixels.

#include "stdafx.h"
#include "Engine/Object/WorldInstanceStamps.h"
#include <array>
#include <bit>
#include <cstdint>
#include <optional>
#include "Audio/DSPlaySound.h"
#include "Camera/OrbitalCamera.h"
#include "Engine/Object/ZzzInterface.h"
#include "Camera/CameraManager.h"
#include "Camera/CameraProjection.h"
#include "Camera/ICamera.h"
#include "Character/CharacterManager.h"
#include "Core/Time/FrameScaling.h"
#include "Engine/Object/CullingConstants.h"
#include "Engine/Object/GroundItemWorld.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "World/MapInfra/MapManager.h"
#include "World/MapInfra/w_MapHeaders.h"

extern float BoneScale;

#ifdef _EDITOR
extern "C" bool  DevEditor_ShouldShowItemCullSphere();
extern "C" bool  DevEditor_ShouldShowItemPickBoxes();
extern "C" float DevEditor_GetCullRadiusItem();

// Per-frame cached DevEditor state
static bool  s_bShowItemCullSphere = false;
static bool  s_bShowItemPickBoxes  = false;
static float s_fCullRadiusItem     = 0.0f;
void RefreshGroundItemEditorSettings()
{
    s_bShowItemCullSphere = DevEditor_ShouldShowItemCullSphere();
    s_bShowItemPickBoxes  = DevEditor_ShouldShowItemPickBoxes();
    s_fCullRadiusItem     = DevEditor_GetCullRadiusItem();
}
#endif

namespace
{
constexpr int kActiveItemWordBits  = 64;
constexpr int kActiveItemWordCount = (MAX_ITEMS + kActiveItemWordBits - 1) / kActiveItemWordBits;
std::array<std::uint64_t, kActiveItemWordCount> g_activeItemSlotBits{};

inline int SlotIndexFromPointer(const ITEM_t* itemPtr)
{
    if (itemPtr == nullptr)
        return -1;
    const auto base = reinterpret_cast<std::uintptr_t>(Items);
    const auto addr = reinterpret_cast<std::uintptr_t>(itemPtr);
    if (addr < base)
        return -1;
    const auto delta = addr - base;
    if (delta % sizeof(ITEM_t) != 0)
        return -1;
    const auto index = delta / sizeof(ITEM_t);
    if (index >= static_cast<std::uintptr_t>(MAX_ITEMS))
        return -1;
    return static_cast<int>(index);
}

inline void SetActiveItemSlot(int slotIndex)
{
    if (slotIndex < 0 || slotIndex >= MAX_ITEMS)
        return;
    g_activeItemSlotBits[slotIndex / kActiveItemWordBits] |=
        (std::uint64_t{1} << (slotIndex % kActiveItemWordBits));
}

inline void ClearActiveItemSlot(int slotIndex)
{
    if (slotIndex < 0 || slotIndex >= MAX_ITEMS)
        return;
    g_activeItemSlotBits[slotIndex / kActiveItemWordBits] &=
        ~(std::uint64_t{1} << (slotIndex % kActiveItemWordBits));
}

inline void ClearAllActiveItemSlots()
{
    g_activeItemSlotBits.fill(0);
}
}  // namespace

void ClearItems()
{
    for (int i = 0; i < MAX_ITEMS; i++)
    {
        OBJECT* o  = &Items[i].Object;
        o->Live    = false;
        o->Visible = false;
    }
    SelectedItem = -1;
    ClearAllActiveItemSlots();
}

namespace
{
void ApplyGroundItemMeshPreset(OBJECT* o)
{
    switch (o->Type)
    {
        case MODEL_ELEMENTAL_SHIELD:
        case MODEL_ELEMENTAL_MACE:
        case MODEL_RUNE_BLADE:
            o->HiddenMesh = 2;
            break;
        case MODEL_DRAGON_SPEAR:
            o->HiddenMesh = 1;
            break;
        case MODEL_ETC:
            o->Scale = 0.7f;
            break;
        case MODEL_SMALL_HEALING_POTION:
            o->Scale = 1.f;
            break;
        case MODEL_POTION + 21:
            o->Scale = 0.5f;
            break;
        case MODEL_WINGS_OF_SPIRITS:
            o->Scale     = 0.5f;
            o->BlendMesh = 0;
            break;
        case MODEL_WING:
        case MODEL_ORB_OF_HEALING:
        case MODEL_ORB_OF_GREATER_DEFENSE:
        case MODEL_ORB_OF_GREATER_DAMAGE:
        case MODEL_ORB_OF_SUMMONING:
        case MODEL_WING + 20:
        case MODEL_WING + 132:
            o->BlendMesh = 0;
            break;
    }
}

void ApplyGroundItemBlendPreset(OBJECT* o)
{
    constexpr float kDefaultWavePerWorldTimeUnit = 0.004f;
    constexpr float kRedSpiritWavePerWorldTimeUnit = 0.001f;
    switch (o->Type)
    {
        case MODEL_SAINT_CROSSBOW:
        case MODEL_STAFF_OF_DESTRUCTION:
            o->BlendMesh      = -2;
            o->BlendMeshLight = sinf(WorldTime * kDefaultWavePerWorldTimeUnit) * 0.2f + 0.9f;
            break;
        case MODEL_CHAOS_LIGHTNING_STAFF:
            o->BlendMesh      = 1;
            o->BlendMeshLight = (float)(rand() % 11) * 0.1f;
            break;
        case MODEL_STAFF_OF_RESURRECTION:
        case MODEL_CHAOS_NATURE_BOW:
        case MODEL_BLUEWING_CROSSBOW:
        case MODEL_AQUAGOLD_CROSSBOW:
            o->BlendMesh      = -2;
            o->BlendMeshLight = sinf(WorldTime * kDefaultWavePerWorldTimeUnit) * 0.3f + 0.7f;
            break;
        case MODEL_RED_SPIRIT_PANTS:
        case MODEL_RED_SPIRIT_HELM:
            o->BlendMeshLight = sinf(WorldTime * kRedSpiritWavePerWorldTimeUnit) * 0.4f + 0.6f;
            break;
        case MODEL_STAFF_OF_KUNDUN:
            o->BlendMesh      = 2;
            o->BlendMeshLight = sinf(WorldTime * kDefaultWavePerWorldTimeUnit) * 0.3f + 0.7f;
            break;
        case MODEL_CRYSTAL_MORNING_STAR:
            o->BlendMesh      = 1;
            o->BlendMeshLight = sinf(WorldTime * kDefaultWavePerWorldTimeUnit) * 0.2f + 0.8f;
            break;
        case MODEL_CRYSTAL_SWORD:
            o->BlendMesh = 0;
            break;
        case MODEL_SERPENT_SHIELD:
        case MODEL_BRONZE_SHIELD:
        case MODEL_DRAGON_SHIELD:
        case MODEL_LIGHT_SABER:
        case MODEL_SPEAR:
        case MODEL_CHAOS_DRAGON_AXE:
            o->BlendMesh      = 1;
            o->BlendMeshLight = sinf(WorldTime * kDefaultWavePerWorldTimeUnit) * 0.3f + 0.7f;
            break;
        case MODEL_BILL_OF_BALROG:
            o->BlendMeshTexCoordV = -(float)((int)(WorldTime) % 2000) * 0.0005f;
            break;
        case MODEL_LEGENDARY_SHIELD:
            o->BlendMesh          = 1;
            o->BlendMeshTexCoordU = (float)(rand() % 10) * 0.1f;
            o->BlendMeshTexCoordV = (float)(rand() % 10) * 0.1f;
            break;
        case MODEL_LEGENDARY_STAFF:
            o->BlendMesh          = 2;
            o->BlendMeshTexCoordU = (float)(rand() % 10) * 0.1f;
            o->BlendMeshTexCoordV = (float)(rand() % 10) * 0.1f;
            break;
        case MODEL_LIGHTING_SWORD:
            o->BlendMesh          = 1;
            o->BlendMeshTexCoordU = (float)(rand() % 10) * 0.1f;
            o->BlendMeshLight     = sinf(WorldTime * kDefaultWavePerWorldTimeUnit) * 0.3f + 0.7f;
            break;
        case MODEL_DRAGON_SOUL_STAFF:
        case MODEL_HELPER:
        case MODEL_BLADE:
        case MODEL_DOUBLE_BLADE:
            o->BlendMesh = 1;
            break;
        case MODEL_STAFF:
            o->BlendMesh = 2;
            break;
    }
}
}
void ItemObjectAttribute(OBJECT* o)
{
    Vector(0.3f, 0.3f, 0.3f, o->Light);
    o->LightEnable         = true;
    o->AlphaEnable         = false;
    o->EnableShadow        = false;
    o->Velocity            = 0.f;
    o->CollisionRange      = 50.f;
    o->PriorAnimationFrame = 0.f;
    o->AnimationFrame      = 0.f;
    o->PriorAction         = 0;
    o->CurrentAction       = 0;
    o->HiddenMesh          = -1;
    o->Gravity             = 0.f;
    o->Alpha               = 1.f;
    o->BlendMesh           = -1;
    o->BlendMeshLight      = 1.f;
    o->BlendMeshTexCoordU  = 0.f;
    o->BlendMeshTexCoordV  = 0.f;
    o->HiddenMesh          = -1;
    o->Scale               = 0.8f;
    g_CharacterClearBuff(o);
    if (o->Type >= MODEL_SPEAR && o->Type <= MODEL_PLATINA_STAFF)
        o->Scale = 0.7f;
    // The two preset switches cover disjoint model IDs.
    ApplyGroundItemMeshPreset(o);
    ApplyGroundItemBlendPreset(o);
}

bool ItemAngleRF(OBJECT* o)
{
    if (o->Type == MODEL_CAPE_OF_FIGHTER)
    {
        o->Angle[0] = 270.0f;
        o->Angle[1] = 180.0f;
        o->Angle[2] = 45.0f;
        o->Scale    = 0.7f;
        return true;
    }

    if (o->Type == MODEL_CAPE_OF_OVERRULE)
    {
        o->Angle[0] = 250.0f;
        o->Angle[1] = 180.0f;
        o->Angle[2] = 45.0f;
        return true;
    }

    if (o->Type >= MODEL_SACRED_HELM && o->Type <= MODEL_SACRED_HELM + 2)
    {
        o->Scale    = 1.0f;
        o->Angle[2] = 45.0f;
        return true;
    }

    if (o->Type >= MODEL_CHAIN_DRIVE_PARCHMENT && o->Type <= MODEL_INCREASE_BLOCK_PARCHMENT)
    {
        o->Angle[0] = 270.f;
        o->Scale    = 0.8f;
        return true;
    }

    return false;
}

namespace
{
constexpr float kDefaultPitchDeg = 0.f;
constexpr float kDefaultYawDeg = 0.f;
constexpr float kDefaultRollDeg = -45.f;

struct GroundPose
{
    float pitchDeg = kDefaultPitchDeg;
    float yawDeg = kDefaultYawDeg;
    float rollDeg = kDefaultRollDeg;
    std::optional<float> scale;
};

struct GroundPoseRule
{
    int firstModel;
    int lastModel;
    GroundPose pose;
};

constexpr GroundPoseRule SingleModelPose(int modelType, GroundPose pose)
{
    return {modelType, modelType, pose};
}

constexpr GroundPoseRule ModelRangePose(int firstModel, int lastModel, GroundPose pose)
{
    return {firstModel, lastModel, pose};
}

// Earlier entries win where an exceptional model overlaps a category range.
// Angles are degrees; an absent scale keeps the caller's current model scale.
constexpr GroundPoseRule kGroundPoseRules[] = {
    SingleModelPose(MODEL_DIVINE_SWORD_OF_ARCHANGEL, {.pitchDeg = 60.f, .scale = 0.7f}),
    ModelRangePose(MODEL_SWORD, MODEL_AXE + MAX_ITEM_INDEX - 1, {.pitchDeg = 60.f}),
    SingleModelPose(MODEL_ARROW_VIPER_BOW, {.pitchDeg = 0.f, .yawDeg = 0.f}),
    SingleModelPose(MODEL_SYLPH_WIND_BOW, {.pitchDeg = 0.f, .yawDeg = 0.f}),
    SingleModelPose(MODEL_ALBATROSS_BOW, {.pitchDeg = 0.f, .yawDeg = 0.f}),
    ModelRangePose(MODEL_CROSSBOW, MODEL_CELESTIAL_BOW - 1, {.pitchDeg = 90.f, .yawDeg = 0.f}),
    ModelRangePose(MODEL_DIVINE_CB_OF_ARCHANGEL, MODEL_ARROW_VIPER_BOW - 1, {.pitchDeg = 90.f, .yawDeg = 0.f}),
    ModelRangePose(MODEL_MACE, MODEL_STAFF + MAX_ITEM_INDEX - 1, {.pitchDeg = 0.f, .yawDeg = 270.f}),
    ModelRangePose(MODEL_SHIELD, MODEL_SHIELD + MAX_ITEM_INDEX - 1, {.yawDeg = 270.f, .rollDeg = 270.f - 45.f}),
    ModelRangePose(MODEL_MISTERY_HELM, MODEL_LILIUM_HELM, {.rollDeg = 45.f, .scale = 1.5f}),
    ModelRangePose(MODEL_ARMOR, MODEL_GLOVES + MAX_ITEM_INDEX - 1, {.pitchDeg = 270.f}),
    ModelRangePose(MODEL_RED_RIBBON_BOX, MODEL_BLUE_RIBBON_BOX, {.pitchDeg = 0.f, .rollDeg = 90.f, .scale = 0.3f}),
    ModelRangePose(MODEL_SEED_FIRE, MODEL_SEED_EARTH, {.pitchDeg = 0.f, .scale = 0.6f}),
    ModelRangePose(MODEL_SPHERE_MONO, MODEL_SPHERE_5, {.pitchDeg = 0.f, .scale = 0.6f}),
    ModelRangePose(MODEL_SEED_SPHERE_FIRE_1, MODEL_SEED_SPHERE_EARTH_5, {.pitchDeg = 0.f, .scale = 0.6f}),
    SingleModelPose(MODEL_PUMPKIN_OF_LUCK, {.pitchDeg = 0.f, .rollDeg = 90.f, .scale = 0.9f}),
    ModelRangePose(MODEL_JACK_OLANTERN_BLESSINGS, MODEL_JACK_OLANTERN_CRY, {.pitchDeg = 90.f, .scale = 0.7f}),
    SingleModelPose(MODEL_JACK_OLANTERN_FOOD, {.pitchDeg = 0.f, .rollDeg = 90.f, .scale = 0.9f}),
    SingleModelPose(MODEL_JACK_OLANTERN_DRINK, {.pitchDeg = 0.f, .rollDeg = 90.f, .scale = 0.26f}),
    ModelRangePose(MODEL_PINK_CHOCOLATE_BOX, MODEL_BLUE_CHOCOLATE_BOX,
        {.pitchDeg = 0.f, .rollDeg = 90.f, .scale = 0.7f}),
    ModelRangePose(MODEL_EVENT + 21, MODEL_EVENT + 23, {.pitchDeg = 0.f, .rollDeg = 90.f, .scale = 0.7f}),
    ModelRangePose(MODEL_HELPER + 46, MODEL_HELPER + 48, {.pitchDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_POTION + 54, {.pitchDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_POTION + 58, {.rollDeg = 90.f, .scale = 0.3f}),
    SingleModelPose(MODEL_POTION + 59, {.pitchDeg = 90.f, .yawDeg = 90.f, .scale = 0.3f}),
    SingleModelPose(MODEL_POTION + 60, {.pitchDeg = 90.f, .yawDeg = 90.f, .scale = 0.3f}),
    SingleModelPose(MODEL_POTION + 61, {.pitchDeg = 90.f, .scale = 0.3f}),
    SingleModelPose(MODEL_POTION + 62, {.pitchDeg = 90.f, .scale = 0.3f}),
    SingleModelPose(MODEL_POTION + 53, {.rollDeg = 90.f, .scale = 0.2f}),
    SingleModelPose(MODEL_HELPER + 43, {.pitchDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_HELPER + 44, {.pitchDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_HELPER + 45, {.pitchDeg = 90.f, .scale = 0.5f}),
    ModelRangePose(MODEL_POTION + 70, MODEL_POTION + 71, {.rollDeg = 90.f, .scale = 0.6f}),
    ModelRangePose(MODEL_POTION + 72, MODEL_POTION + 77, {.rollDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_HELPER + 59, {.rollDeg = 90.f, .scale = 0.2f}),
    ModelRangePose(MODEL_HELPER + 54, MODEL_HELPER + 58, {.rollDeg = 90.f, .scale = 0.7f}),
    ModelRangePose(MODEL_POTION + 78, MODEL_POTION + 82, {.rollDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_HELPER + 60, {.rollDeg = 90.f, .scale = 1.5f}),
    SingleModelPose(MODEL_HELPER + 61, {.pitchDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_POTION + 83, {.pitchDeg = 90.f, .scale = 0.3f}),
    ModelRangePose(MODEL_POTION + 145, MODEL_POTION + 150, {.pitchDeg = 90.f, .scale = 0.3f}),
    ModelRangePose(MODEL_HELPER + 125, MODEL_HELPER + 127, {.pitchDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_POTION + 91, {.pitchDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_POTION + 92, {.pitchDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_POTION + 93, {.pitchDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_POTION + 95, {.pitchDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_POTION + 94, {.rollDeg = 90.f, .scale = 0.6f}),
    SingleModelPose(MODEL_CHERRY_BLOSSOM_PLAYBOX, {.rollDeg = 90.f, .scale = 0.8f}),
    SingleModelPose(MODEL_CHERRY_BLOSSOM_WINE, {.rollDeg = 90.f, .scale = 0.9f}),
    SingleModelPose(MODEL_CHERRY_BLOSSOM_RICE_CAKE, {.rollDeg = 90.f, .scale = 0.7f}),
    SingleModelPose(MODEL_CHERRY_BLOSSOM_FLOWER_PETAL, {.rollDeg = 90.f, .scale = 1.3f}),
    SingleModelPose(MODEL_POTION + 88, {.pitchDeg = 180.f, .yawDeg = 180.f, .scale = 0.7f}),
    SingleModelPose(MODEL_POTION + 89, {.pitchDeg = 30.f, .rollDeg = 90.f, .scale = 0.7f}),
    SingleModelPose(MODEL_GOLDEN_CHERRY_BLOSSOM_BRANCH, {.pitchDeg = 30.f, .rollDeg = 90.f, .scale = 0.7f}),
    ModelRangePose(MODEL_HELPER + 62, MODEL_HELPER + 63, {.pitchDeg = 90.f, .scale = 0.5f}),
    ModelRangePose(MODEL_POTION + 97, MODEL_POTION + 98, {.rollDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_POTION + 140, {.rollDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_POTION + 96, {.rollDeg = 90.f, .scale = 0.2f}),
    SingleModelPose(MODEL_DEMON, {.rollDeg = 70.f, .scale = 0.21f}),
    SingleModelPose(MODEL_SPIRIT_OF_GUARDIAN, {.rollDeg = 70.f, .scale = 0.5f}),
    ModelRangePose(MODEL_DEMON, MODEL_SPIRIT_OF_GUARDIAN, {.rollDeg = 70.f}),
    SingleModelPose(MODEL_OLD_SCROLL, {.pitchDeg = 90.f, .yawDeg = 0.f, .scale = 0.3f}),
    SingleModelPose(MODEL_ILLUSION_SORCERER_COVENANT, {.pitchDeg = 0.f, .scale = 0.6f}),
    SingleModelPose(MODEL_SCROLL_OF_BLOOD, {.pitchDeg = 90.f, .scale = 0.45f}),
    SingleModelPose(MODEL_POTION + 64, {.pitchDeg = 0.f, .scale = 0.8f}),
    SingleModelPose(MODEL_FLAME_OF_CONDOR, {.pitchDeg = 0.f, .scale = 1.2f}),
    SingleModelPose(MODEL_FEATHER_OF_CONDOR, {.pitchDeg = 0.f, .scale = 1.2f}),
    SingleModelPose(MODEL_FLAME_OF_DEATH_BEAM_KNIGHT, {.pitchDeg = 90.f, .scale = 0.6f}),
    SingleModelPose(MODEL_HORN_OF_HELL_MAINE, {.pitchDeg = 90.f, .scale = 0.8f}),
    SingleModelPose(MODEL_FEATHER_OF_DARK_PHOENIX, {.pitchDeg = 270.f, .scale = 0.8f}),
    SingleModelPose(MODEL_EYE_OF_ABYSSAL, {.rollDeg = -135.f, .scale = 0.6f}),
    SingleModelPose(MODEL_EVENT + 4, {.pitchDeg = 90.f}),
    SingleModelPose(MODEL_EVENT + 8, {.pitchDeg = 270.f, .rollDeg = 45.f}),
    SingleModelPose(MODEL_EVENT + 9, {.pitchDeg = 270.f, .rollDeg = 45.f}),
    SingleModelPose(MODEL_EVENT + 10, {.scale = .2f}),
    SingleModelPose(MODEL_EVENT + 5, {.pitchDeg = 90.f}),
    SingleModelPose(MODEL_SCROLL_OF_EMPEROR_RING_OF_HONOR, {.yawDeg = 45.f, .rollDeg = 45.f}),
    SingleModelPose(MODEL_BROKEN_SWORD_DARK_STONE, {.rollDeg = 45.f}),
    ModelRangePose(MODEL_TEAR_OF_ELF, MODEL_POTION + 27 - 1, {.rollDeg = 45.f}),
    SingleModelPose(MODEL_LOCHS_FEATHER, {.rollDeg = 45.f}),
    SingleModelPose(MODEL_DEVILS_EYE, {.pitchDeg = 90.f}),
    SingleModelPose(MODEL_FIRECRACKER, {.pitchDeg = 70.f, .scale = 1.5f}),
    SingleModelPose(MODEL_CHRISTMAS_FIRECRACKER, {.pitchDeg = 70.f, .rollDeg = 0.f, .scale = 1.0f}),
    SingleModelPose(MODEL_GM_GIFT, {.rollDeg = -10.f, .scale = 0.4f}),
    SingleModelPose(MODEL_DEVILS_KEY, {.pitchDeg = 270.f, .rollDeg = 270.f}),
    SingleModelPose(MODEL_DEVILS_INVITATION, {.pitchDeg = 270.f, .rollDeg = 90.f}),
    SingleModelPose(MODEL_SYMBOL_OF_KUNDUN, {.pitchDeg = 90.f, .rollDeg = 70.f}),
    SingleModelPose(MODEL_EVENT + 11, {.pitchDeg = 115.f, .yawDeg = 75.f, .rollDeg = 8.f, .scale = 0.4f}),
    SingleModelPose(MODEL_SCROLL_OF_ARCHANGEL, {.pitchDeg = -45.f, .yawDeg = -5.f, .rollDeg = 18.f, .scale = 0.48f}),
    SingleModelPose(MODEL_BLOOD_BONE, {.pitchDeg = -45.f, .yawDeg = -5.f, .rollDeg = 18.f, .scale = 0.48f}),
    SingleModelPose(MODEL_INVISIBILITY_CLOAK, {.pitchDeg = 165.f, .yawDeg = -168.f, .rollDeg = 198.f, .scale = 0.48f}),
    SingleModelPose(MODEL_CAPE_OF_LORD, {.pitchDeg = -45.f, .yawDeg = 0.f, .rollDeg = 45.f, .scale = 0.5f}),
    SingleModelPose(MODEL_EVENT + 16, {.rollDeg = 45.f, .scale = 0.5f}),
    SingleModelPose(MODEL_EVENT + 12, {.pitchDeg = 160.f, .yawDeg = -183.f, .rollDeg = 198.f, .scale = 0.38f}),
    SingleModelPose(MODEL_EVENT + 13, {.pitchDeg = 160.f, .yawDeg = -183.f, .rollDeg = 198.f, .scale = 0.54f}),
    SingleModelPose(MODEL_POTION + 21, {.pitchDeg = 270.f, .rollDeg = 90.f}),
    SingleModelPose(MODEL_EVENT + 7, {.rollDeg = 45.f}),
    SingleModelPose(MODEL_POTION + 20, {.rollDeg = 45.f}),
    ModelRangePose(MODEL_RING_OF_FIRE, MODEL_RING_OF_MAGIC, {.rollDeg = 20.f}),
    SingleModelPose(MODEL_BLESS_OF_GUARDIAN, {.rollDeg = 45.f, .scale = 1.2f}),
    SingleModelPose(MODEL_CLAW_OF_BEAST, {.pitchDeg = 90.f}),
    SingleModelPose(MODEL_FRAGMENT_OF_HORN, {.rollDeg = 90.f}),
    SingleModelPose(MODEL_BROKEN_HORN, {.rollDeg = 90.f, .scale = 1.3f}),
    SingleModelPose(MODEL_HORN_OF_FENRIR, {.rollDeg = 180.f}),
    SingleModelPose(MODEL_JEWEL_OF_LIFE, {.pitchDeg = 270.f, .rollDeg = 90.f - 45.f}),
    SingleModelPose(MODEL_JEWEL_OF_HARMONY, {.pitchDeg = 270.f, .rollDeg = -15.f, .scale = 1.3f}),
    SingleModelPose(MODEL_LOWER_REFINE_STONE, {.pitchDeg = 270.f, .rollDeg = -15.f, .scale = 1.0f}),
    SingleModelPose(MODEL_HIGHER_REFINE_STONE, {.pitchDeg = 270.f, .rollDeg = -15.f, .scale = 1.0f}),
    ModelRangePose(MODEL_CHAIN_LIGHTNING_PARCHMENT, MODEL_INNOVATION_PARCHMENT, {.pitchDeg = 270.f, .scale = 0.8f}),
    SingleModelPose(MODEL_HELPER + 66, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_POTION + 100, {.pitchDeg = 180.0f, .scale = 1.0f}),
    ModelRangePose(static_cast<int>(MODEL_TYPE_CHARM_MIXWING) + EWS_BEGIN,
        static_cast<int>(MODEL_TYPE_CHARM_MIXWING) + EWS_END,
        {.rollDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_HELPER + 97, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_HELPER + 98, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_POTION + 91, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_HELPER + 99, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_POTION + 110, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_POTION + 111, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_HELPER + 107, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_HELPER + 104, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_HELPER + 105, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_HELPER + 103, {.pitchDeg = 0.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_POTION + 133, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_HELPER + 109, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_HELPER + 110, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_HELPER + 111, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_HELPER + 112, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_HELPER + 113, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_HELPER + 114, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_HELPER + 115, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_POTION + 112, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_POTION + 113, {.pitchDeg = 270.0f, .scale = 1.0f}),
    SingleModelPose(MODEL_HELPER + 116, {.pitchDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_HELPER + 121, {.pitchDeg = 90.f, .scale = 0.5f}),
    SingleModelPose(MODEL_PET_SKELETON, {.pitchDeg = 30.f, .scale = 0.4f}),
    ModelRangePose(MODEL_WING, MODEL_WING + MAX_ITEM_INDEX - 1, {.pitchDeg = 270.f, .rollDeg = 90.f - 45.f}),
    ModelRangePose(MODEL_HELPER + 135, MODEL_HELPER + 145, {.pitchDeg = 90.f, .scale = 0.2f}),
    SingleModelPose(MODEL_POTION + 160, {.pitchDeg = 90.f, .scale = 0.2f}),
    SingleModelPose(MODEL_POTION + 161, {.pitchDeg = 90.f, .scale = 0.2f}),
};

constexpr auto BuildGroundPoseIndex()
{
    std::array<std::uint16_t, MAX_MODELS> poseByModel{};
    for (std::uint16_t index = 0; index < std::size(kGroundPoseRules); ++index)
    {
        const auto& rule = kGroundPoseRules[index];
        for (int model = rule.firstModel; model <= rule.lastModel; ++model)
        {
            if (poseByModel[model] == 0)
                poseByModel[model] = index + 1;
        }
    }
    return poseByModel;
}

constexpr auto kGroundPoseIndex = BuildGroundPoseIndex();

const GroundPose* FindGroundPose(int modelType)
{
    if (modelType < 0 || modelType >= MAX_MODELS)
        return nullptr;

    const auto index = kGroundPoseIndex[modelType];
    return index == 0 ? nullptr : &kGroundPoseRules[index - 1].pose;
}
}

void ItemAngle(OBJECT* object)
{
    if (const auto* pose = FindGroundPose(object->Type))
    {
        Vector(pose->pitchDeg, pose->yawDeg, pose->rollDeg, object->Angle);
        if (pose->scale)
            object->Scale = *pose->scale;
        return;
    }

    if (Check_LuckyItem(object->Type - MODEL_ITEM))
    {
        Vector(250.f, 180.f, 45.f, object->Angle);
        return;
    }
    Vector(kDefaultPitchDeg, kDefaultYawDeg, kDefaultRollDeg, object->Angle);
}

namespace
{
void ApplyLuckyBoxModel(int Type, const ITEM* n, OBJECT* o)
{
    if (Type == ITEM_BOX_OF_LUCK)
    {
        switch (n->Level)
        {
            case 1:
                o->Type = MODEL_EVENT + 4;
                break;
            case 2:
                o->Type = MODEL_EVENT + 5;
                break;
            case 3:
                o->Type = MODEL_EVENT + 6;
                break;
            case 5:
                o->Type = MODEL_EVENT + 8;
                break;
            case 6:
                o->Type = MODEL_EVENT + 9;
                break;
            case 8:
            case 9:
            case 10:
            case 11:
            case 12:
                o->Type = MODEL_EVENT + 10;
                break;
            case 13:
                o->Type = MODEL_EVENT + 6;
                break;
            case 14:
            case 15:
                o->Type = MODEL_EVENT + 5;
        }
    }
}

void ApplySpecialDropModel(int Type, ITEM* n, OBJECT* o)
{
    if (Type >= ITEM_PINK_CHOCOLATE_BOX && Type <= ITEM_BLUE_CHOCOLATE_BOX)
    {
        if (n->Level == 1)
        {
            int Num = Type - (ITEM_PINK_CHOCOLATE_BOX);
            o->Type = MODEL_EVENT + 21 + Num;
        }
    }
    else if (Type == (int)(ITEM_POTION + 21))
    {
        switch (n->Level)
        {
            case 1:
            case 2:
                o->Type = MODEL_EVENT + 11;
                break;
        }
    }
    else if (Type == (int)(ITEM_WEAPON_OF_ARCHANGEL))
    {
        switch (n->Level)
        {
            case 0:
                o->Type  = MODEL_DIVINE_STAFF_OF_ARCHANGEL;
                n->Level = 0;
                break;
            case 1:
                o->Type  = MODEL_DIVINE_SWORD_OF_ARCHANGEL;
                n->Level = 0;
                break;
            case 2:
                o->Type  = MODEL_DIVINE_CB_OF_ARCHANGEL;
                n->Level = 0;
                break;
        }
    }
}

void ApplyEventAndJewelDropModel(int Type, const ITEM* n, OBJECT* o)
{
    if (Type == ITEM_SCROLL_OF_EMPEROR_RING_OF_HONOR)
    {
        switch (n->Level)
        {
            case 1:
                o->Type = MODEL_EVENT + 12;
                break;
        }
    }
    else if (Type == ITEM_BROKEN_SWORD_DARK_STONE)
    {
        switch (n->Level)
        {
            case 1:
                o->Type = MODEL_EVENT + 13;
                break;
        }
    }
    else if (Type == ITEM_WIZARDS_RING)
    {
        switch (n->Level)
        {
            case 0:
                o->Type = MODEL_EVENT + 15;
                break;
            case 1:
            case 2:
            case 3:
                o->Type = MODEL_EVENT + 14;
                break;
        }
    }
    else if (Type == (int)(ITEM_ALE))
    {
        switch (n->Level)
        {
            case 1:
                o->Type = MODEL_EVENT + 7;
                break;
        }
    }
    else if (Type == ITEM_LOCHS_FEATHER && n->Level == 1)
    {
        o->Type = MODEL_EVENT + 16;
    }
    else if (Type == ITEM_LIFE_STONE_ITEM && n->Level == 1)
    {
        o->Type = MODEL_EVENT + 18;
    }
    else if (Type == ITEM_GEMSTONE)
    {
        o->Type = MODEL_GEMSTONE;
    }
    else if (Type == ITEM_JEWEL_OF_HARMONY)
    {
        o->Type = MODEL_JEWEL_OF_HARMONY;
    }
    else if (Type == ITEM_LOWER_REFINE_STONE)
    {
        o->Type = MODEL_LOWER_REFINE_STONE;
    }
    else if (Type == ITEM_HIGHER_REFINE_STONE)
    {
        o->Type = MODEL_HIGHER_REFINE_STONE;
    }
}

void InitializeGroundDropPhysics(OBJECT* o, vec3_t position, bool isFreshDrop)
{
    ItemObjectAttribute(o);
    Vector(-30.f, -30.f, -30.f, o->BoundingBoxMin);
    Vector(30.f, 30.f, 30.f, o->BoundingBoxMax);
    VectorCopy(position, o->Position);
    if (isFreshDrop)
    {
        if (o->Type == MODEL_EVENT + 8 || o->Type == MODEL_EVENT + 9)
        {
            short  scale = 55;
            vec3_t Angle;
            vec3_t light;
            Vector(1.f, 1.f, 1.f, light);
            Vector(0.f, 0.f, 0.f, Angle);
            vec3_t NewPosition;
            VectorCopy(position, NewPosition);
            NewPosition[2] = RequestTerrainHeight(position[0], position[1]) + 3;
            CreateEffect(MODEL_SKILL_FURY_STRIKE + 6, NewPosition, Angle, light, 0, o, scale);
            CreateEffect(MODEL_SKILL_FURY_STRIKE + 4, NewPosition, Angle, light, 0, o, scale);
            //CreateEffect(MODEL_SKILL_FURY_STRIKE+5,NewPosition,Angle,light,0,o,scale);

            o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 3.f;
            o->Gravity     = 50.f;
        }
        else
        {
            o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 180.f;
            o->Gravity     = 20.f;
        }
    }
    else
    {
        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
    }
}

}

void CreateItemDrop(ITEM_t* ip, ItemCreationParams params, vec3_t position, bool isFreshDrop)
{
    if (params.Group >= MAX_ITEM_TYPE || params.Number >= MAX_ITEM_INDEX)
    {
        ip->Object.Live = false;
        ClearActiveItemSlot(SlotIndexFromPointer(ip));
        return;
    }

    Engine::WorldInstances::Slots<Engine::WorldInstances::Family::Ground, MAX_ITEMS>::Birth(Items, ip);
    const int Type          = params.Group * MAX_ITEM_INDEX + params.Number;
    ITEM* n                 = &ip->Item;
    n->Type                 = Type;
    n->Level                = params.Level;
    n->HasSkill             = params.WithSkill;
    n->HasLuck              = params.WithLuck;
    n->OptionLevel          = params.OptionLevel;
    n->OptionType           = params.OptionType;
    n->Durability           = params.Durability;
    n->ExcellentFlags       = params.ExcellentFlags;
    n->AncientDiscriminator = params.AncientDiscriminator;
    n->AncientBonusOption   = params.AncientBonusOption;
    n->option_380           = params.HasGuardianOption;

    if (isFreshDrop)
    {
        if (Type == ITEM_JEWEL_OF_BLESS || Type == ITEM_JEWEL_OF_SOUL || Type == ITEM_JEWEL_OF_LIFE ||
            Type == ITEM_JEWEL_OF_CHAOS || Type == ITEM_JEWEL_OF_CREATION || Type == ITEM_JEWEL_OF_GUARDIAN)
            PlayBuffer(SOUND_JEWEL01, &ip->Object);
        else if (Type == ITEM_GEMSTONE)
            PlayBuffer(SOUND_JEWEL02, &ip->Object);
        else
            PlayBuffer(SOUND_DROP_ITEM01, &ip->Object);
    }

    OBJECT* o  = &ip->Object;
    o->Live    = true;
    SetActiveItemSlot(SlotIndexFromPointer(ip));
    o->Type    = MODEL_ITEM + Type;
    o->SubType = 1;
    ApplyLuckyBoxModel(Type, n, o);
    if ((Type >= ITEM_PINK_CHOCOLATE_BOX && Type <= ITEM_BLUE_CHOCOLATE_BOX) ||
        Type == ITEM_POTION + 21 || Type == ITEM_WEAPON_OF_ARCHANGEL)
        ApplySpecialDropModel(Type, n, o);
    else
        ApplyEventAndJewelDropModel(Type, n, o);
    InitializeGroundDropPhysics(o, position, isFreshDrop);
    ItemAngle(o);
}

void CreateMoneyDrop(ITEM_t* ip, int amount, vec3_t position, bool isFreshDrop)
{
    Engine::WorldInstances::Slots<Engine::WorldInstances::Family::Ground, MAX_ITEMS>::Birth(Items, ip);
    int   Type              = ITEM_ZEN;
    ITEM* n                 = &ip->Item;
    n->Type                 = Type;
    n->Level                = amount;
    n->Durability           = 0;
    n->ExcellentFlags       = 0;
    n->AncientDiscriminator = 0;
    if (isFreshDrop)
    {
        PlayBuffer(SOUND_DROP_GOLD01);
    }

    OBJECT* o  = &ip->Object;
    o->Live    = true;
    SetActiveItemSlot(SlotIndexFromPointer(ip));
    o->Type    = MODEL_ITEM + Type;
    o->SubType = 1;

    ItemObjectAttribute(o);
    Vector(-30.f, -30.f, -30.f, o->BoundingBoxMin);
    Vector(30.f, 30.f, 30.f, o->BoundingBoxMax);
    VectorCopy(position, o->Position);
    if (isFreshDrop)
    {
        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 180.f;
        o->Gravity     = 20.f;
    }
    else
    {
        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
    }

    ItemAngle(o);
}

void CreateShiny(OBJECT* o)
{
    vec3_t p, Position;
    if (o->SubType++ % 48 == 0)
    {
        float Matrix[3][4];
        AngleMatrix(o->Angle, Matrix);
        Vector((float)(rand() % 32 + 16), 0.f, (float)(rand() % 32 + 16), p);
        VectorRotate(p, Matrix, Position);
        VectorAdd(o->Position, Position, Position);
        vec3_t Light;
        Vector(1.f, 1.f, 1.f, Light);

        CreateParticle(BITMAP_SHINY, Position, o->Angle, Light);
        CreateParticle(BITMAP_SHINY, Position, o->Angle, Light, 1);
    }
}

// Helper: Handle item falling animation
static void HandleItemFalling(OBJECT* o)
{
    if (o->Type >= MODEL_SHIELD && o->Type < MODEL_SHIELD + MAX_ITEM_INDEX)
        o->Angle[1] = -o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
    else
        o->Angle[0] = -o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
}

// Helper: Handle item on ground (set angle and camera rotation)
static void HandleItemOnGround(OBJECT* o, float groundHeight)
{
    o->Position[2] = groundHeight;
    if (o->Gravity < 0.f)
        o->Gravity = 0.f;

    // Set default item angle
    ItemAngle(o);

    // Rotate items with camera when in orbital mode (after default angle is set)
    if (CameraManager::Instance().GetCurrentMode() == CameraMode::Orbital)
    {
        OrbitalCamera* orbitalCam = static_cast<OrbitalCamera*>(CameraManager::Instance().GetActiveCamera());
        if (orbitalCam)
        {
            float cameraYaw = orbitalCam->GetTotalYaw();
            o->Angle[2] += cameraYaw;  // Add camera yaw to default angle
        }
    }
}

static void StepGroundItem(OBJECT* o)
{
    // Apply gravity physics
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Gravity -= 6.f * FPS_ANIMATION_FACTOR;

    // Calculate ground height
    float groundHeight = RequestTerrainHeight(o->Position[0], o->Position[1]) + 30.f;
    if (o->Type >= MODEL_SWORD && o->Type < MODEL_STAFF + MAX_ITEM_INDEX)
        groundHeight += 40.f;

    // Check if item is on ground or still falling
    if (o->Position[2] <= groundHeight)
        HandleItemOnGround(o, groundHeight);
    else
        HandleItemFalling(o);

    // Create shiny particle effect
    if (rand_fps_check(1))
        CreateShiny(o);
}

void MoveItems()
{
    for (int wordIndex = 0; wordIndex < kActiveItemWordCount; ++wordIndex)
    {
        std::uint64_t activeWord = g_activeItemSlotBits[wordIndex];
        while (activeWord != 0)
        {
            const int bitIndex  = std::countr_zero(activeWord);
            activeWord         &= activeWord - 1;
            const int itemIndex = wordIndex * kActiveItemWordBits + bitIndex;
            if (itemIndex >= MAX_ITEMS)
                break;

            OBJECT* o = &Items[itemIndex].Object;
            if (!o->Live)
            {
                ClearActiveItemSlot(itemIndex);
                continue;
            }
            StepGroundItem(o);
        }
    }
}

void ItemHeight(int Type, BMD* b)
{
    if (Type >= MODEL_HELM && Type < MODEL_HELM + MAX_ITEM_INDEX)
        b->BodyHeight = -160.f;
    else if (Type >= MODEL_ARMOR && Type < MODEL_ARMOR + MAX_ITEM_INDEX)
        b->BodyHeight = -100.f;
    else if (Type >= MODEL_GLOVES && Type < MODEL_GLOVES + MAX_ITEM_INDEX)
        b->BodyHeight = -70.f;
    else if (Type >= MODEL_PANTS && Type < MODEL_PANTS + MAX_ITEM_INDEX)
        b->BodyHeight = -50.f;
    else if (Type >= MODEL_BOOTS && Type < MODEL_BOOTS + MAX_ITEM_INDEX)
        b->BodyHeight = 0.f;
    else
        b->BodyHeight = 0.f;
}

void RenderZen(int itemIndex, ITEM_t* item, vec3_t light)
{
    auto   o = &item->Object;
    auto   k = itemIndex;
    vec3_t tempPosition;
    VectorCopy(o->Position, tempPosition);

    int coinCount = static_cast<int>(sqrtf(static_cast<float>(Items[k].Item.Level))) / 2;

    coinCount = std::max<int>(std::min<int>(coinCount, 80), 3);

    vec3_t randomRadius;
    vec3_t randomAngle;
    vec3_t randomPosition;
    float  angleMatrix[3][4];

    BMD* b       = &Models[MODEL_ZEN];
    b->BodyScale = o->Scale;

    BoneScale = 1.f;
    BodyLight(o, b);

    constexpr auto alpha = 1.0f;
    b->BeginRender(alpha);
    b->BeginRenderCoinHeap();
    int target_vertex_index = -1;
    for (int i = 0; i < coinCount; ++i)
    {
        // Get a random angle
        Vector(0.f, 0.f, static_cast<float>(RandomTable[(k * 20 + i) % 100] % 360), randomAngle);

        // And a random radius
        const auto maxRadius = coinCount + 20;
        Vector(static_cast<float>(RandomTable[(k + i) % 100] % maxRadius), 0.f, 0.f, randomRadius);

        // Calculate the position based on the random angle and radius
        AngleMatrix(randomAngle, angleMatrix);
        VectorRotate(randomRadius, angleMatrix, randomPosition);

        VectorAdd(tempPosition, randomPosition, o->Position);
        VectorCopy(o->Position, b->BodyOrigin);
        // DXP-20 increment 2: this used to call the full Transform() (all meshes, normals,
        // lighting) once per coin, purely to feed AddToCoinHeap()'s read of mesh 0's positions --
        // a genuine standalone win to convert, since nothing else here needs the other meshes/
        // normals/OBB precision. Map editor keeps the full path for OBB accuracy consistency with
        // Calc_RenderObject()'s own guard, though coin heaps aren't expected there.
        if (EditFlag == 2)
        {
            b->Transform(BoneTransform, o->BoundingBoxMin, o->BoundingBoxMax, &o->OBB, true);
        }
        else
        {
            b->TransformCheap(BoneTransform, o->BoundingBoxMin, o->BoundingBoxMax, &o->OBB, true);
            b->SkinVertices(0, BoneTransform, true, 0.f);
        }

        target_vertex_index = b->AddToCoinHeap(i, target_vertex_index);
    }

    b->EndRenderCoinHeap(coinCount);
    b->EndRender();

    VectorCopy(tempPosition, o->Position);
}

namespace
{
bool IsArmorModel(int modelType)
{
    return modelType >= MODEL_HELM && modelType < MODEL_BOOTS + MAX_ITEM_INDEX;
}

int ModelForGroundItemAnimation(const ITEM_t& drop)
{
    const int objectType = drop.Object.Type;
    if (IsArmorModel(objectType))
        return MODEL_PLAYER;

    constexpr int kEventPotionModel = MODEL_POTION + 12;
    if (objectType != kEventPotionModel)
        return objectType;

    if (drop.Item.Level == 0)
        return MODEL_EVENT;
    if (drop.Item.Level == 2)
        return MODEL_EVENT + 1;
    return objectType;
}

void AnimateGroundItem(ITEM_t& drop)
{
    auto& object = drop.Object;
    const int animationModelType = ModelForGroundItemAnimation(drop);
    auto& model = Models[animationModelType];

    model.CurrentAction = 0;
    model.Skin = gCharacterManager.GetBaseClass(Hero->Class);
    model.CurrentAction = object.CurrentAction;
    VectorCopy(object.Position, model.BodyOrigin);
    ItemHeight(object.Type, &model);
    model.Animation(BoneTransform, object.AnimationFrame, object.PriorAnimationFrame, object.PriorAction,
                    object.Angle, object.HeadAngle, false, false);
}

void ApplyGroundItemRenderHeight(OBJECT& object, int itemIndex)
{
    constexpr float kFloatHeightWorld = 10.0f;
    constexpr float kFloatTimeRate = 0.002f;
    constexpr int kFloatPhaseStride = 1237;
    constexpr int kHellasWaterOffsetWorld = 180;
    const bool floatsInHeaven = gMapManager.WorldActive == WD_10HEAVEN;
    const bool floatsInMaya = gMapManager.WorldActive == WD_39KANTURU_3RD && g_Direction.m_CKanturu.IsMayaScene();

    if (floatsInHeaven || floatsInMaya)
    {
        const float phase = static_cast<float>(itemIndex * kFloatPhaseStride + WorldTime) * kFloatTimeRate;
        object.Position[2] += kFloatHeightWorld * static_cast<float>(sinf(phase));
    }
    else if (gMapManager.InHellas())
    {
        object.Position[2] = GetWaterTerrain(object.Position[0], object.Position[1]) + kHellasWaterOffsetWorld;
    }
}

void ProjectGroundItemLabel(OBJECT& object)
{
    constexpr float kLabelHeightWorld = 30.f;
    vec3_t labelPosition;
    VectorCopy(object.Position, labelPosition);
    labelPosition[2] += kLabelHeightWorld;

    int screenX;
    int screenY;
    CameraProjection::WorldToScreen(g_Camera, labelPosition, &screenX, &screenY);
    object.ScreenX = screenX;
    object.ScreenY = screenY;
}

void RenderGroundItem(ITEM_t& drop, int itemIndex)
{
    auto& object = drop.Object;
    AnimateGroundItem(drop);

    vec3_t light;
    RequestTerrainLight(object.Position[0], object.Position[1], light);
    VectorAdd(light, object.Light, light);
    if (object.Type == MODEL_ZEN)
        RenderZen(itemIndex, &drop, light);
    else if (object.Type == MODEL_CAPE_OF_OVERRULE)
        Vector(1.0f, 1.0f, 1.0f, light);

    vec3_t originalPosition;
    VectorCopy(object.Position, originalPosition);
    ApplyGroundItemRenderHeight(object, itemIndex);

    constexpr bool kGlobalTransform = true;
    constexpr bool kHideSkin = true;
    constexpr bool kTranslate = true;
    RenderPartObject(&object, object.Type, nullptr, light, object.Alpha, drop.Item.Level, drop.Item.ExcellentFlags,
                     drop.Item.AncientDiscriminator, kGlobalTransform, kHideSkin, kTranslate);
    VectorCopy(originalPosition, object.Position);

#ifdef _EDITOR
    // RenderPartObject refreshes the pick volume used by SelectItem.
    if (s_bShowItemPickBoxes)
    {
        RenderDebugBox(object.OBB.StartPos, object.OBB.XAxis[0], object.OBB.YAxis[1], object.OBB.ZAxis[2],
                       1.0f, 0.0f, 1.0f);
    }
#endif

    ProjectGroundItemLabel(object);
}
}

void RenderItems()
{
#ifdef _EDITOR
    const float cullRadius = s_fCullRadiusItem;
#else
    const float cullRadius = DEFAULT_CULL_RADIUS_ITEM;
#endif
    for (int wordIndex = 0; wordIndex < kActiveItemWordCount; ++wordIndex)
    {
        std::uint64_t activeWord = g_activeItemSlotBits[wordIndex];
        while (activeWord != 0)
        {
            const int bitIndex  = std::countr_zero(activeWord);
            activeWord         &= activeWord - 1;
            const int itemIndex = wordIndex * kActiveItemWordBits + bitIndex;
            if (itemIndex >= MAX_ITEMS)
                break;

            ITEM_t& drop   = Items[itemIndex];
            auto&   object = drop.Object;
            if (!object.Live)
            {
                ClearActiveItemSlot(itemIndex);
                continue;
            }

            object.Visible = TestFrustrum(object.Position, cullRadius);
#ifdef _EDITOR
            if (s_bShowItemCullSphere)
                RenderDebugSphere(object.Position, cullRadius, 1.0f, 1.0f, 0.0f);
#endif
            if (object.Visible)
                RenderGroundItem(drop, itemIndex);
        }
    }
}
