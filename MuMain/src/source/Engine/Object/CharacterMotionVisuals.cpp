// Advance character locomotion and its model-specific set, wing and ground effects.
// Called synchronously by the character pipeline; traversal and random draws retain their original order.
#include "stdafx.h"
#include "Engine/Object/CharacterPipelineInternal.h"
#include "GameLogic/Events/Event.h"
#include "Audio/DSPlaySound.h"
#include "Character/CharacterManager.h"
#include "Core/Time/FrameScaling.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/PlayerActionState.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Scenes/MainScene.h"
#include "Scenes/SceneCore.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/w_MapHeaders.h"
#include <array>


static wchar_t           vec_list[35]    = {5,  6,  33, 53, 35, 49, 50, 45, 46, 41, 42, 37, 38, 11, 31, 13, 27, 28,
                                            23, 24, 19, 20, 15, 16, 54, 55, 62, 69, 70, 77, 2,  79, 81, 84, 86};
static wchar_t           wingLeft[15][2] = {{0, 2},  {2, 3},  {2, 4},   {4, 5}, {5, 6}, {4, 7},  {7, 8},  {4, 9},
                                            {9, 10}, {4, 11}, {11, 12}, {6, 5}, {8, 7}, {10, 9}, {12, 11}};
static wchar_t wingRight[15][2]   = {{0, 13},  {13, 14}, {13, 15}, {15, 16}, {16, 17}, {15, 18}, {18, 19}, {15, 20},
                                     {20, 21}, {15, 22}, {22, 23}, {17, 16}, {19, 18}, {21, 20}, {23, 22}};
static wchar_t arm_leg_Left[4][2] = {
    {29, 28},
    {28, 27},
    {34, 33},
    {33, 30},
};
static wchar_t arm_leg_Right[4][2] = {
    {26, 25},
    {25, 24},
    {32, 31},
    {31, 30},
};

//


namespace
{
constexpr int kMinimumGlowingSetLevel = 9;

struct FullSetPiece
{
    bool equipped;
    int family;
    int level;
};

bool GrantsDarkClassDefense(int rawArmorType)
{
    switch (rawArmorType)
    {
        case ITEM_STORM_CROW_ARMOR:
        case ITEM_THUNDER_HAWK_ARMOR:
        case ITEM_HURRICANE_ARMOR:
        case ITEM_VOLCANO_ARMOR:
        case ITEM_VALIANT_ARMOR:
        case ITEM_DESTORY_ARMOR:
        case ITEM_PHANTOM_ARMOR:
            return true;
    }
    return false;
}

template<typename ReadPiece, typename IgnoreSlot>
bool EvaluateFullSet(int firstSlot, int lastSlot, ReadPiece readPiece, IgnoreSlot ignoreSlot)
{
    for (int slot = firstSlot; slot >= lastSlot; --slot)
    {
        if (!ignoreSlot(slot) && !readPiece(slot).equipped)
            return false;
    }

    const auto boots = readPiece(firstSlot);
    int minimumLevel = boots.level;
    for (int slot = firstSlot; slot >= lastSlot; --slot)
    {
        if (ignoreSlot(slot))
            continue;
        const auto piece = readPiece(slot);
        if (piece.level < kMinimumGlowingSetLevel || piece.family != boots.family)
        {
            EquipmentLevelSet = 0;
            return false;
        }
        if (piece.level <= minimumLevel)
        {
            minimumLevel = piece.level;
            EquipmentLevelSet = piece.level;
        }
    }
    return true;
}

bool EvaluateLocalFullSet(const CHARACTER& character, int lastSlot)
{
    const int baseClass = gCharacterManager.GetBaseClass(character.Class);
    const auto readPiece = [](int slot) -> FullSetPiece {
        const auto& item = CharacterMachine->Equipment[slot];
        return {item.Type != -1, item.Type % MAX_ITEM_INDEX, item.Level};
    };
    const auto ignoreSlot = [baseClass](int slot) {
        return baseClass == CLASS_RAGEFIGHTER && slot == EQUIPMENT_GLOVES;
    };

    const bool complete = EvaluateFullSet(EQUIPMENT_BOOTS, lastSlot, readPiece, ignoreSlot);
    g_bAddDefense = true;
    if (baseClass == CLASS_DARK && complete)
        g_bAddDefense = GrantsDarkClassDefense(CharacterMachine->Equipment[EQUIPMENT_ARMOR].Type);
    return complete;
}

bool EvaluateRemoteFullSet(const CHARACTER& character, int lastSlot)
{
    const auto readPiece = [&character](int slot) -> FullSetPiece {
        const auto& part = character.BodyPart[slot];
        return {part.Type != -1, (part.Type - MODEL_ITEM) % MAX_ITEM_INDEX, part.Level & 0x0f};
    };
    const bool complete = EvaluateFullSet(BODYPART_BOOTS, lastSlot, readPiece, [](int) { return false; });

    g_bAddDefense = true;
    if (gCharacterManager.GetBaseClass(character.Class) == CLASS_DARK && complete)
    {
        // The remote legacy path uses its raw armor field rather than converting it to an item ID.
        g_bAddDefense = GrantsDarkClassDefense(character.BodyPart[BODYPART_ARMOR].Type);
    }
    return complete;
}
}

bool CheckFullSet(CHARACTER* character)
{
    EquipmentLevelSet = 0;
    const bool local = character == Hero;
    const bool isDarkClass = gCharacterManager.GetBaseClass(character->Class) == CLASS_DARK;
    const int standardLastSlot = local ? EQUIPMENT_HELM : BODYPART_HELM;
    const int lastSlot = isDarkClass ? EQUIPMENT_ARMOR : standardLastSlot;
    const bool complete = local ? EvaluateLocalFullSet(*character, lastSlot)
                                : EvaluateRemoteFullSet(*character, lastSlot);

    if (gMapManager.InChaosCastle())
        ChangeChaosCastleUnit(character);
    return complete;
}

void MoveEye(OBJECT* o, BMD* b, int Right, int Left, int Right2, int Left2, int Right3, int Left3)
{
    vec3_t p;
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(o->BoneTransform[Right], p, o->EyeRight, true);
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(o->BoneTransform[Left], p, o->EyeLeft, true);
    if (Right2 != -1)
        b->TransformPosition(o->BoneTransform[Right2], p, o->EyeRight2, true);
    if (Left2 != -1)
        b->TransformPosition(o->BoneTransform[Left2], p, o->EyeLeft2, true);
    if (Right3 != -1)
        b->TransformPosition(o->BoneTransform[Right3], p, o->EyeRight3, true);
    if (Left3 != -1)
        b->TransformPosition(o->BoneTransform[Left3], p, o->EyeLeft3, true);
}

void MonsterDieSandSmoke(OBJECT* o)
{
    if (o->CurrentAction == MONSTER01_DIE && o->AnimationFrame >= 8.f && o->AnimationFrame < 9.f)
    {
        vec3_t Position;
        for (int i = 0; i < 20; i++)
        {
            Vector(1.f, 1.f, 1.f, o->Light);
            Vector(o->Position[0] + (float)(rand() % 64 - 32), o->Position[1] + (float)(rand() % 64 - 32),
                   o->Position[2] + (float)(rand() % 32 - 16), Position);
            if (rand_fps_check(1))
            {
                CreateParticle(BITMAP_SMOKE + 1, Position, o->Angle, o->Light, 1);
            }
        }
    }
}

void MonsterMoveSandSmoke(OBJECT* o)
{
    if (o->CurrentAction == MONSTER01_WALK)
    {
        vec3_t Position;
        Vector(o->Position[0] + rand() % 200 - 100, o->Position[1] + rand() % 200 - 100, o->Position[2], Position);
        if (rand_fps_check(1))
        {
            CreateParticle(BITMAP_SMOKE + 1, Position, o->Angle, o->Light);
        }
    }
}

namespace
{
struct MoveVisualScratch
{
    CHARACTER* character;
    OBJECT* object;
    BMD* model;
    vec3_t& relative;
    vec3_t& position;
    vec3_t& light;
    float& luminosity;
};

void MoveDarkKnightVisual(MoveVisualScratch& scratch);

void IgnoreSpecificMovementVisual(MoveVisualScratch&)
{
}

void RenderHellCastFlare(OBJECT* o, BMD* b, vec3_t p, vec3_t Position, vec3_t Light)
{
    if (!o->BoneTransform)
        return;
    Vector(0.3f, 0.3f, 1.f, Light);

    for (int i = 0; i < 40; i += 2)
    {
        if (i < b->NumBones && !b->Bones[i].Dummy)
        {
            b->TransformPosition(o->BoneTransform[i], p, Position, true);

            for (int j = 0; j < o->m_bySkillCount + 1; ++j)
            {
                CreateParticle(BITMAP_LIGHT, Position, o->Angle, Light, 6,
                               1.3f + (o->m_bySkillCount * 0.08f));
            }
        }
    }
}

void MovePlayerVisual(MoveVisualScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    if (SceneFlag == MAIN_SCENE &&
        (gMapManager.WorldActive == WD_7ATLANSE || gMapManager.WorldActive == WD_67DOPPLEGANGER3) &&
        (int)WorldTime % 10000 < 1000 && rand_fps_check(1))
    {
        Vector(0.f, 20.f, -10.f, p);
        b->TransformPosition(o->BoneTransform[b->BoneHead], p, Position, true);
        CreateParticle(BITMAP_BUBBLE, Position, o->Angle, Light);
    }
    Vector(1.f, 1.f, 1.f, Light);
    Vector(-15.f, 0.f, 0.f, p);
    if (gMapManager.InDevilSquare() == true)
    {
        if (rand_fps_check(4))
        {
            b->TransformPosition(o->BoneTransform[26], p, Position, true);
            CreateParticle(BITMAP_RAIN_CIRCLE + 1, Position, o->Angle, Light);
        }
        if (rand_fps_check(4))
        {
            b->TransformPosition(o->BoneTransform[35], p, Position, true);
            CreateParticle(BITMAP_RAIN_CIRCLE + 1, Position, o->Angle, Light);
        }
    }
    if ((o->CurrentAction == PLAYER_SKILL_HELL_BEGIN || o->CurrentAction == PLAYER_SKILL_HELL_START) &&
        rand_fps_check(1))
    {
        RenderHellCastFlare(o, b, p, Position, Light);
        VectorCopy(o->Position, Position);
        CreateForce(o, Position);
    }

    if (o->CurrentAction == PLAYER_SKILL_HELL && rand_fps_check(1))
    {
        for (int i = 0; i < 10; i++)
        {
            b->TransformPosition(o->BoneTransform[rand() % b->NumBones], p, Position, true);
            CreateParticle(BITMAP_FIRE, Position, o->Angle, Light);
        }
    }

    Vector(0.f, -30.f, 0.f, p);
    b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
}

void MoveQueenRainerVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    // Ambient electric aura: this runs EVERY rendered frame. Gate each bolt
    // segment with CreateJointFpsChecked (rand_fps_check(1)) so the alive-bolt
    // count (~14 cohorts) stays constant over real time; otherwise the aura
    // spawns 14 joints/frame and saturates the whole MAX_JOINTS pool on
    // high-refresh screens (joint starvation + over-bright lightning storm).
    vec3_t pos1, pos2;

    for (int i = 2; i < 5; ++i)
    {
        b->TransformPosition(o->BoneTransform[i], p, pos1, true);
        b->TransformPosition(o->BoneTransform[i + 1], p, pos2, true);
        CreateJointFpsChecked(BITMAP_JOINT_THUNDER, pos1, pos2, o->Angle, 7, NULL, 14.f);
    }

    for (int i = 9; i < 11; ++i)
    {
        if (i == 9)
            b->TransformPosition(o->BoneTransform[2], p, pos1, true);
        else
            b->TransformPosition(o->BoneTransform[i], p, pos1, true);
        b->TransformPosition(o->BoneTransform[i + 1], p, pos2, true);
        CreateJointFpsChecked(BITMAP_JOINT_THUNDER, pos1, pos2, o->Angle, 7, NULL, 14.f);
    }

    b->TransformPosition(o->BoneTransform[2], p, pos1, true);
    b->TransformPosition(o->BoneTransform[18], p, pos2, true);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, pos1, pos2, o->Angle, 7, NULL, 14.f);

    b->TransformPosition(o->BoneTransform[22], p, pos1, true);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, pos2, pos1, o->Angle, 7, NULL, 14.f);

    b->TransformPosition(o->BoneTransform[23], p, pos2, true);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, pos1, pos2, o->Angle, 7, NULL, 14.f);

    b->TransformPosition(o->BoneTransform[24], p, pos1, true);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, pos2, pos1, o->Angle, 7, NULL, 14.f);

    b->TransformPosition(o->BoneTransform[25], p, pos2, true);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, pos1, pos2, o->Angle, 7, NULL, 14.f);

    b->TransformPosition(o->BoneTransform[18], p, pos1, true);
    b->TransformPosition(o->BoneTransform[31], p, pos2, true);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, pos1, pos2, o->Angle, 7, NULL, 14.f);

    b->TransformPosition(o->BoneTransform[32], p, pos1, true);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, pos2, pos1, o->Angle, 7, NULL, 14.f);

    b->TransformPosition(o->BoneTransform[33], p, pos2, true);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, pos1, pos2, o->Angle, 7, NULL, 14.f);

    b->TransformPosition(o->BoneTransform[34], p, pos1, true);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, pos2, pos1, o->Angle, 7, NULL, 14.f);
}

void MoveCrustVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    o->BlendMeshTexCoordU = -(float)((int)(WorldTime) % 10000) * 0.0004f;
}

void MoveDarkPheonixShieldVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    o->BlendMeshTexCoordV = (float)((int)(WorldTime) % 10000) * 0.0001f;
}

void MoveCursedKingVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    // Frame-normalized drip rate: rand_fps_check keeps ~5 drips/sec at any
    // refresh rate (a flat rand()%5 produced ~6x the blood density at 144fps).
    if (rand_fps_check(5))
    {
        Position[0] = o->Position[0] + ((rand() % 21) - 10) * ((float)TERRAIN_SIZE / 70);
        Position[1] = o->Position[1] + ((rand() % 21) - 10) * ((float)TERRAIN_SIZE / 70);
        CreatePointer(BITMAP_BLOOD, Position, o->Angle[0], o->Light, 0.65f);
    }
}

void MoveRedSkeletonKnight1Visual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    MoveEye(o, b, 8, 9);
    MonsterMoveSandSmoke(o);
    //MonsterDieSandSmoke(o);
}

void MoveDeathBeamKnightFlames(OBJECT* o, BMD* b, vec3_t Light)
{
    wchar_t body[2] = {30, 0};
    char    head    = 1;
    vec3_t  vec[35];
    vec3_t  angle;
    vec3_t  dist;
    vec3_t  p;

    Vector(0.f, 0.f, 0.f, angle);
    Vector(0.f, 0.f, 0.f, p);

    for (int i = 0; i < 35; ++i)
    {
        b->TransformPosition(o->BoneTransform[vec_list[i]], p, vec[i], true);
    }

    char  start, end;
    float scale = 1.0f;

    for (int i = 0; i < 15; ++i)
    {
        if (i >= 11)
        {
            scale = 0.5f;
        }

        start = wingLeft[i][0];
        end   = wingLeft[i][1];

        dist[0] = MoveHumming(vec[end], angle, vec[start], 360.0f);
        if (rand_fps_check(1))
        {
            CreateParticle(BITMAP_FLAME, vec[start], angle, dist, 2, scale);
        }

        start = wingRight[i][0];
        end   = wingRight[i][1];

        dist[0] = MoveHumming(vec[end], angle, vec[start], 360.0f);
        if (rand_fps_check(1))
        {
            CreateParticle(BITMAP_FLAME, vec[start], angle, dist, 2, scale);
        }
    }

    for (int i = 0; i < 4; ++i)
    {
        for (const auto* limb : {arm_leg_Left[i], arm_leg_Right[i]})
        {
            start = limb[0];
            end = limb[1];
            dist[0] = MoveHumming(vec[end], angle, vec[start], 360.0f);
            if (rand_fps_check(1))
                CreateParticle(BITMAP_FLAME, vec[start], angle, dist, 2, 0.6f);
        }
    }

    if ((int)WorldTime % 2 == 0)
    {
        start = body[0];
        end   = body[1];

        dist[0] = MoveHumming(vec[end], angle, vec[start], 360.0f);
        if (rand_fps_check(1))
        {
            CreateParticle(BITMAP_FLAME, vec[start], angle, dist, 2, 1.3f);
            CreateParticle(BITMAP_FLAME, vec[head], angle, dist, 3, 0.5f);
        }
    }

    Vector(-1.3f, -1.3f, -1.3f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
}

void MoveBeamKnightVisual(MoveVisualScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    MoveEye(o, b, 8, 9);
    if (c->MonsterIndex == MONSTER_DEATH_BEAM_KNIGHT)
    {
        MoveDeathBeamKnightFlames(o, b, Light);
        return;
    }

    vec3_t pos, angle;
    Vector(0.f, 0.f, 0.f, angle);

    Luminosity = (float)sinf(WorldTime * 0.002f) * 0.3f + 0.7f;

    Vector(Luminosity, Luminosity * 0.5f, Luminosity * 0.5f, Light);

    b->TransformPosition(o->BoneTransform[55], p, pos, true);
    b->TransformPosition(o->BoneTransform[62], p, Position, true);
    MoveHumming(pos, angle, Position, 360.0f);
    if (rand_fps_check(1))
    {
        CreateParticle(BITMAP_FLAME, Position, angle, Light, 1, 0.2f);
    }

    b->TransformPosition(o->BoneTransform[70], p, pos, true);
    b->TransformPosition(o->BoneTransform[77], p, Position, true);
    MoveHumming(pos, angle, Position, 360.0f);
    if (rand_fps_check(1))
    {
        CreateParticle(BITMAP_FLAME, Position, angle, Light, 1, 0.2f);
    }

    MonsterMoveSandSmoke(o);
    MonsterDieSandSmoke(o);
}

void MoveBloodyWolfVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    MoveEye(o, b, 11, 12);
    MonsterMoveSandSmoke(o);
    //MonsterDieSandSmoke(o);
}

void MoveTantallosVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    MoveEye(o, b, 24, 25);
    if (o->SubType == 1)
    {
        if (rand_fps_check(1))
        {
            b->TransformPosition(o->BoneTransform[6], p, Position, true);
            CreateParticle(BITMAP_FIRE, Position, o->Angle, Light);
            b->TransformPosition(o->BoneTransform[13], p, Position, true);
            CreateParticle(BITMAP_FIRE, Position, o->Angle, Light);
        }

        Vector(-1.3f, -1.3f, -1.3f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
    }
    else
    {
        MonsterMoveSandSmoke(o);
        MonsterDieSandSmoke(o);
    }
}

void MoveGoldenWheelVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    MoveEye(o, b, 8, 9);
    MonsterMoveSandSmoke(o);
    MonsterDieSandSmoke(o);
}

void MoveTitanVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    MoveEye(o, b, 28, 27);
}

void MoveHydraVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    if (o->CurrentAction >= MONSTER01_ATTACK1 && o->CurrentAction <= MONSTER01_ATTACK2)
    {
        o->BlendMeshLight += 0.1f * FPS_ANIMATION_FACTOR;
        if (o->BlendMeshLight > 1.f)
            o->BlendMeshLight = 1.f;
    }
    else
    {
        o->BlendMeshLight -= 0.1f * FPS_ANIMATION_FACTOR;
        if (o->BlendMeshLight < 0.f)
            o->BlendMeshLight = 0.f;
    }
}

void MoveDeathKnightVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    o->BlendMesh          = 3;
    o->BlendMeshTexCoordV = -(float)((int)(WorldTime) % 1000) * 0.001f;
    if (rand_fps_check(2))
    {
        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(o->BoneTransform[2], p, Position, true);
        CreateParticle(BITMAP_FIRE, Position, o->Angle, Light);
    }
}

void MoveBalrogVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    o->BlendMeshTexCoordV = -(float)((int)(WorldTime) % 1000) * 0.001f;
}

void MoveDevilVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    o->BlendMeshTexCoordU = -(float)((int)(WorldTime) % 10000) * 0.0001f;
}

void MoveBaliVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    Vector(0.f, 0.f, 0.f, p);
    Vector(0.6f, 1.f, 0.8f, Light);
    if (o->CurrentAction == MONSTER01_ATTACK1 && rand_fps_check(1))
    {
        b->TransformPosition(o->BoneTransform[33], p, Position, true);
        CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);
        Vector(1.f, 0.6f, 1.f, Light);
        CreateParticle(BITMAP_FIRE, Position, o->Angle, Light);
    }
    if (o->CurrentAction == MONSTER01_ATTACK2 && rand_fps_check(1))
    {
        b->TransformPosition(o->BoneTransform[20], p, Position, true);
        CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);
        Vector(1.f, 0.6f, 1.f, Light);
        CreateParticle(BITMAP_FIRE, Position, o->Angle, Light);
    }
    if (o->CurrentAction == MONSTER01_ATTACK3 && rand_fps_check(1))
    {
        b->TransformPosition(o->BoneTransform[41], p, Position, true);
        CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);
        Vector(1.f, 0.6f, 1.f, Light);
        CreateParticle(BITMAP_FIRE, Position, o->Angle, Light);
    }
    if (o->CurrentAction == MONSTER01_ATTACK4 && rand_fps_check(1))
    {
        b->TransformPosition(o->BoneTransform[49], p, Position, true);
        CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);
        Vector(1.f, 0.6f, 1.f, Light);
        CreateParticle(BITMAP_FIRE, Position, o->Angle, Light);
    }
    if (o->CurrentAction == MONSTER01_DIE && o->AnimationFrame < 12.f && rand_fps_check(1))
    {
        Vector(0.1f, 0.8f, 0.6f, Light);

        for (int i = 0; i < 20; i++)
        {
            b->TransformPosition(o->BoneTransform[rand() % b->NumBones], p, Position, true);
            CreateParticle(BITMAP_FIRE, Position, o->Angle, Light);
        }
    }
}

void MoveGorgonVisual(MoveVisualScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    o->BlendMeshLight = (float)(rand() % 10) * 0.1f;
    if (c->Level == 2)
    {
        if (rand_fps_check(1))
        {
            for (int i = 0; i < 10; i++)
            {
                b->TransformPosition(o->BoneTransform[rand() % b->NumBones], p, Position, true);
                CreateParticle(BITMAP_FIRE, Position, o->Angle, Light);
            }
        }

        Vector(Luminosity * 1.f, Luminosity * 0.2f, Luminosity * 0.f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    }
}

void MoveIceMonsterVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    o->BlendMeshTexCoordV = -(float)((int)(WorldTime) % 2000) * 0.0005f;
}

void MoveMixNpcVisual(MoveVisualScratch& scratch)
{

    if (rand_fps_check(64))
        PlayBuffer(SOUND_NPC_MIX);
}

void MoveElfWizardVisual(MoveVisualScratch& scratch)
{

    if (rand_fps_check(256))
        PlayBuffer(SOUND_NPC_HARP);
}

void MoveSmithVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    if (g_isCharacterBuff(o, eBuff_CrywolfNPCHide))
        return;
    if (o->CurrentAction == 0 && o->AnimationFrame >= 5.f && o->AnimationFrame <= 10.f)
        PlayBuffer(SOUND_NPC_BLACK_SMITH);
    o->BlendMesh      = 4;
    o->BlendMeshLight = Luminosity;
    Vector(Luminosity * 1.f, Luminosity * 0.4f, Luminosity * 0.f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
    Vector(1.f, 1.f, 1.f, Light);
    Vector(0.f, 0.f, 0.f, p);
    if (o->CurrentAction == 0 && o->AnimationFrame >= 5.f && o->AnimationFrame <= 6.f && rand_fps_check(1))
    {
        b->TransformPosition(o->BoneTransform[17], p, Position, true);
        vec3_t Angle;
        for (int i = 0; i < 4; i++)
        {
            Vector((float)(rand() % 60 + 60 + 90), 0.f, (float)(rand() % 30), Angle);
            CreateJoint(BITMAP_JOINT_SPARK, Position, Position, Angle);
            CreateParticle(BITMAP_SPARK, Position, Angle, Light);
        }
    }
}

void MoveDeviasTraderVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(1.f, 1.f, 1.f, Light);
    Vector(0.f, 5.f, 10.f, p);
    if (o->CurrentAction == 0)
    {
        Vector(Luminosity * 0.5f, Luminosity * 0.3f, Luminosity * 0.f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
        b->TransformPosition(o->BoneTransform[37], p, Position, true);
        vec3_t Angle;
        for (int i = 0; i < 4; i++)
        {
            if (rand_fps_check(1))
            {
                Vector((float)(rand() % 60 + 60 + 30), 0.f, (float)(rand() % 30), Angle);
                CreateJoint(BITMAP_JOINT_SPARK, Position, Position, Angle);
                if (rand() % 2)
                    CreateParticle(BITMAP_SPARK, Position, Angle, Light);
            }
        }
    }
}

void MoveWeddingNpcVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    if (o->CurrentAction == 1 &&
        (o->AnimationFrame > 4.5f && o->AnimationFrame <= 4.8f && rand_fps_check(1)))
    {
        CreateEffect(BITMAP_FIRECRACKER0001, o->Position, o->Angle, o->Light, 0);
    }
}

void MoveBudgeDragonVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    if (o->CurrentAction == MONSTER01_ATTACK1 && o->AnimationFrame <= 4.f && rand_fps_check(1))
    {
        vec3_t Light;
        Vector(1.f, 1.f, 1.f, Light);
        Vector(0.f, (float)(rand() % 32 + 32), 0.f, p);
        b->TransformPosition(o->BoneTransform[7], p, Position, true);
        CreateParticle(BITMAP_FIRE, Position, o->Angle, Light, 1);
    }
    MoveDarkKnightVisual(scratch);
}

void MoveDarkKnightVisual(MoveVisualScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    if (o->Type == MODEL_CHAIN_SCORPION)
    {
        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(o->BoneTransform[7], p, Position, true);
        Vector(Luminosity * 1.f, Luminosity * 0.4f, Luminosity * 0.2f, Light);
        CreateSprite(BITMAP_LIGHT, Position, 1.f, Light, o);
    }
    if (c->Dead == 0 && rand_fps_check(4))
    {
        Vector(o->Position[0] + (float)(rand() % 64 - 32), o->Position[1] + (float)(rand() % 64 - 32),
               o->Position[2] + (float)(rand() % 32 - 16), Position);
        if (gMapManager.WorldActive == WD_2DEVIAS)
            CreateParticle(BITMAP_SMOKE, Position, o->Angle, Light);
        else
            CreateParticle(BITMAP_SMOKE + 1, Position, o->Angle, Light);
    }
}

void MoveBahamutVisual(MoveVisualScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    if (c->Dead == 0 && c->Level == 1 && rand_fps_check(4))
    {
        Vector(o->Position[0] + (float)(rand() % 64 - 32), o->Position[1] + (float)(rand() % 64 - 32),
               o->Position[2] + (float)(rand() % 32 - 16), Position);
        CreateParticle(BITMAP_SMOKE + 1, Position, o->Angle, Light);
    }
}

void MoveGiantVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    MonsterDieSandSmoke(o);
}

void MoveYetiVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    if (rand_fps_check(4))
    {
        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(o->BoneTransform[22], p, Position, true);
        CreateParticle(BITMAP_SMOKE, Position, o->Angle, o->Light);
    }
}

void MoveBullFighterVisual(MoveVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    bool Smoke = false;
    if (o->CurrentAction == MONSTER01_STOP1 && (o->AnimationFrame >= 15.f && o->AnimationFrame <= 20.f))
        Smoke = true;
    if (o->CurrentAction == MONSTER01_STOP2 && (o->AnimationFrame >= 20.f && o->AnimationFrame <= 25.f))
        Smoke = true;
    if (o->CurrentAction == MONSTER01_WALK && ((o->AnimationFrame >= 2.f && o->AnimationFrame <= 3.f) ||
                                               (o->AnimationFrame >= 5.f && o->AnimationFrame <= 6.f)))
        Smoke = true;
    if (Smoke)
    {
        if (rand_fps_check(2))
        {
            Vector(0.f, -4.f, 0.f, p);
            b->TransformPosition(o->BoneTransform[24], p, Position, true);
            CreateParticle(BITMAP_SMOKE, Position, o->Angle, o->Light);
        }
    }
}

void MoveMapMonsterVisual(MoveVisualScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    if (MoveHellasMonsterVisual(o, b))
        return;
    if (battleCastle::MoveBattleCastleMonsterVisual(o, b))
        return;
    if (M31HuntingGround::MoveHuntingGroundMonsterVisual(o, b))
        return;
    if (M34CryingWolf2nd::MoveCryingWolf2ndMonsterVisual(o, b))
        return;
    if (M34CryWolf1st::MoveCryWolf1stMonsterVisual(c, o, b))
        return;
    if (M33Aida::MoveAidaMonsterVisual(o, b))
        return;
    if (M37Kanturu1st::MoveKanturu1stMonsterVisual(c, o, b))
        return;
    if (M38Kanturu2nd::Move_Kanturu2nd_MonsterVisual(c, o, b))
        return;
    if (M39Kanturu3rd::MoveKanturu3rdMonsterVisual(o, b))
        return;
    if (SEASON3A::CGM3rdChangeUp::Instance().MoveBalgasBarrackMonsterVisual(c, o, b))
        return;
    if (g_NewYearsDayEvent->MoveMonsterVisual(c, o, b) == true)
        return;
    if (g_CursedTemple->MoveMonsterVisual(o, b) == true)
        return;
    if (SEASON3B::GMNewTown::MoveMonsterVisual(o, b) == true)
        return;
    if (SEASON3C::GMSwampOfQuiet::MoveMonsterVisual(o, b) == true)
        return;
    if (g_09SummerEvent->MoveMonsterVisual(c, o, b))
        return;
    if (g_EmpireGuardian1.MoveMonsterVisual(c, o, b) == true)
        return;
    if (g_EmpireGuardian2.MoveMonsterVisual(c, o, b) == true)
        return;
    if (g_EmpireGuardian3.MoveMonsterVisual(c, o, b) == true)
        return;
    if (g_EmpireGuardian4.MoveMonsterVisual(c, o, b) == true)
        return;
    if (TheMapProcess().MoveMonsterVisual(o, b) == true)
        return;
}


using MovementVisualHandler = void (*)(MoveVisualScratch&);
struct MovementVisualRoute
{
    int modelType;
    MovementVisualHandler draw;
};

constexpr MovementVisualRoute kMovementVisualRoutes[] = {
    {MODEL_PLAYER, MovePlayerVisual},
    {MODEL_QUEEN_RAINER, MoveQueenRainerVisual},
    {MODEL_CRUST, MoveCrustVisual},
    {MODEL_DARK_PHEONIX_SHIELD, MoveDarkPheonixShieldVisual},
    {MODEL_CURSED_KING, MoveCursedKingVisual},
    {MODEL_RED_SKELETON_KNIGHT_1, MoveRedSkeletonKnight1Visual},
    {MODEL_MUTANT, MoveRedSkeletonKnight1Visual},
    {MODEL_BEAM_KNIGHT, MoveBeamKnightVisual},
    {MODEL_BLOODY_WOLF, MoveBloodyWolfVisual},
    {MODEL_TANTALLOS, MoveTantallosVisual},
    {MODEL_GOLDEN_WHEEL, MoveGoldenWheelVisual},
    {MODEL_TITAN, MoveTitanVisual},
    {MODEL_HYDRA, MoveHydraVisual},
    {MODEL_DEATH_KNIGHT, MoveDeathKnightVisual},
    {MODEL_BALROG, MoveBalrogVisual},
    {MODEL_DEVIL, MoveDevilVisual},
    {MODEL_BALI, MoveBaliVisual},
    {MODEL_GORGON, MoveGorgonVisual},
    {MODEL_ICE_MONSTER, MoveIceMonsterVisual},
    {MODEL_MIX_NPC, MoveMixNpcVisual},
    {MODEL_ELF_WIZARD, MoveElfWizardVisual},
    {MODEL_SMITH, MoveSmithVisual},
    {MODEL_DEVIAS_TRADER, MoveDeviasTraderVisual},
    {MODEL_WEDDING_NPC, MoveWeddingNpcVisual},
    {MODEL_BUDGE_DRAGON, MoveBudgeDragonVisual},
    {MODEL_DARK_KNIGHT, MoveDarkKnightVisual},
    {MODEL_LARVA, MoveDarkKnightVisual},
    {MODEL_CHAIN_SCORPION, MoveDarkKnightVisual},
    {MODEL_BAHAMUT, MoveBahamutVisual},
    {MODEL_GIANT, MoveGiantVisual},
    {MODEL_YETI, MoveYetiVisual},
    {MODEL_ELITE_YETI, MoveYetiVisual},
    {MODEL_BULL_FIGHTER, MoveBullFighterVisual},
    {MODEL_MOLT, IgnoreSpecificMovementVisual},
    {MODEL_ALQUAMOS, IgnoreSpecificMovementVisual},
    {MODEL_DRAKAN, IgnoreSpecificMovementVisual},
};

constexpr auto BuildMovementVisualIndex()
{
    std::array<MovementVisualHandler, MAX_MODELS> byModel{};
    for (const auto& route : kMovementVisualRoutes)
        byModel[route.modelType] = route.draw;
    return byModel;
}

constexpr auto kMovementVisualIndex = BuildMovementVisualIndex();

void RenderModelMovementVisual(MoveVisualScratch& scratch)
{
    const int type = scratch.object->Type;
    if (type >= 0 && type < MAX_MODELS)
    {
        if (const auto handler = kMovementVisualIndex[type])
        {
            handler(scratch);
            return;
        }
    }
    MoveMapMonsterVisual(scratch);
}

void UpdateVisibleCharacterHead(CHARACTER* c, OBJECT* o)
{
    int Index = TERRAIN_INDEX_REPEAT((c->PositionX), (c->PositionY));
    if ((TerrainWall[Index] & TW_SAFEZONE) == TW_SAFEZONE)
        c->SafeZone = true;
    else
        c->SafeZone = false;

    if (!g_isCharacterBuff(o, eDeBuff_Harden) && !g_isCharacterBuff(o, eDeBuff_Stun) &&
        !g_isCharacterBuff(o, eDeBuff_Sleep) && !g_isCharacterBuff(o, eBuff_Att_up_Ourforces) &&
        !g_isCharacterBuff(o, eBuff_Hp_up_Ourforces) && !g_isCharacterBuff(o, eBuff_Def_up_Ourforces))
    {
        if (o->Type != MODEL_PLAYER)
            MoveHead(c);
        if (c != Hero && c->Dead == 0 && rand_fps_check(32))
        {
            o->HeadTargetAngle[0] = (float)(rand() % 128 - 64);
            o->HeadTargetAngle[1] = (float)(rand() % 32 - 16);
            for (int i = 0; i < 2; i++)
                if (o->HeadTargetAngle[i] < 0)
                    o->HeadTargetAngle[i] += 360.f;
        }

        // Frame-normalized idle head-turn blend so the look-around eases at
        // the same wall-clock rate at any fps (a fixed 0.2/frame snapped heads
        // instantly to each new target on high-refresh screens).
        const float headBlend = Core::Time::ScaleBlendCoefficient(0.2f, FPS_ANIMATION_FACTOR);
        for (int j = 0; j < 2; j++)
            o->HeadAngle[j] = TurnAngle2(o->HeadAngle[j], o->HeadTargetAngle[j],
                                         FarAngle(o->HeadAngle[j], o->HeadTargetAngle[j]) * headBlend);
    }
}

void RenderCharacterAppearanceDust(CHARACTER* c, OBJECT* o, vec3_t Position)
{
    if (c->Appear > 0)
    {
        c->Appear -= FPS_ANIMATION_FACTOR;
        for (int i = 0; i < 20; i++)
        {
            Vector(1.f, 1.f, 1.f, o->Light);
            Vector(o->Position[0] + (float)(rand() % 64 - 32), o->Position[1] + (float)(rand() % 64 - 32),
                   o->Position[2] + (float)(rand() % 32 - 16), Position);
            if (rand_fps_check(10))
                CreateParticle(BITMAP_SMOKE + 1, Position, o->Angle, o->Light, 1);
            if (rand_fps_check(10))
                CreateEffect(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, o->Light);
        }
    }
    else
    {
        c->Appear = 0;
    }
}

void AddEquipmentTerrainLight(CHARACTER* c, OBJECT* o, vec3_t Light, float Luminosity)
{
    if (c->PK < PVP_MURDERER2)
    {
        for (int j = 0; j < 2; j++)
        {
            if (c->Weapon[j].Type == MODEL_HELIACAL_SWORD)
            {
                Vector(Luminosity, Luminosity * 0.8f, Luminosity * 0.5f, Light);
                AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
            }
            else if (c->Weapon[j].Type == MODEL_DIVINE_SWORD_OF_ARCHANGEL ||
                     c->Weapon[j].Type == MODEL_DIVINE_CB_OF_ARCHANGEL ||
                     c->Weapon[j].Type == MODEL_DIVINE_STAFF_OF_ARCHANGEL ||
                     c->Weapon[j].Type == MODEL_DIVINE_SCEPTER_OF_ARCHANGEL)
            {
                Vector(Luminosity * 0.8f, Luminosity * 0.5f, Luminosity * 0.3f, Light);
                AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
            }
        }
    }
}

void RenderFrozenCharacterParticles(CHARACTER* c, OBJECT* o, BMD* b, vec3_t Position, vec3_t p)
{
    if (!(c->Freeze > 0.f))
        return;
    if (c->FreezeType == BITMAP_ICE && rand_fps_check(4))
    {
        Vector(o->Position[0] + (float)(rand() % 100 - 50), o->Position[1] + (float)(rand() % 100 - 50),
               o->Position[2] + (float)(rand() % 180), Position);
        //CreateParticle(BITMAP_SHINY,Position,o->Angle,o->Light);
        //CreateParticle(BITMAP_SHINY,Position,o->Angle,o->Light,1);
    }
    if (c->FreezeType == BITMAP_BURN)
    {
        Vector(0.f, 0.f, -20.f, Position);
        for (int i = 1; i < b->NumBones;)
        {
            if (!b->Bones[i].Dummy)
            {
                b->TransformPosition(o->BoneTransform[i], Position, p);
                //CreateParticle(BITMAP_FIRE+1,p,o->Angle,o->Light,rand()%4);
            }
            int d = (int)(4.f / c->Freeze);
            if (d < 1)
                d = 1;
            i += d;
        }
    }
}

void PlayVisibleHeroFootsteps(CHARACTER* c, OBJECT* o, vec3_t p)
{
    if (o->Type == MODEL_PLAYER && c == Hero)
    {
        if ((o->CurrentAction >= PLAYER_WALK_MALE && o->CurrentAction <= PLAYER_RUN_RIDE_WEAPON) ||
            (o->CurrentAction == PLAYER_WALK_TWO_HAND_SWORD_TWO ||
             o->CurrentAction == PLAYER_RUN_TWO_HAND_SWORD_TWO) ||
            (o->CurrentAction == PLAYER_RUN_RIDE_HORSE) ||
            (o->CurrentAction == PLAYER_RAGE_UNI_RUN || o->CurrentAction == PLAYER_RAGE_UNI_RUN_ONE_RIGHT))
        {
            Vector(0.f, 0.f, 0.f, p);
            if (o->AnimationFrame >= 1.5f && !c->Foot[0])
            {
                c->Foot[0] = true;
                PlayWalkSound();
            }
            if (o->AnimationFrame >= 4.5f && !c->Foot[1])
            {
                c->Foot[1] = true;
                PlayWalkSound();
            }
        }
    }
}

void RenderHellasMovementWake(OBJECT* o, vec3_t p, vec3_t Position)
{
    if ((o->CurrentAction == PLAYER_RUN_RIDE || o->CurrentAction == PLAYER_RAGE_UNI_RUN ||
         o->CurrentAction == PLAYER_RAGE_UNI_RUN_ONE_RIGHT || o->CurrentAction == PLAYER_RUN_RIDE_WEAPON ||
         o->CurrentAction == PLAYER_RUN_SWIM || o->CurrentAction == PLAYER_WALK_SWIM ||
         o->CurrentAction == PLAYER_FLY || o->CurrentAction == PLAYER_FLY_CROSSBOW ||
         o->CurrentAction == PLAYER_RUN_RIDE_HORSE) &&
        o->Type == MODEL_PLAYER && gMapManager.InHellas() && rand_fps_check(1))
    {
        vec3_t Light = {0.3f, 0.3f, 0.3f};
        VectorCopy(o->Position, Position);

        float Matrix[3][4];

        Vector(0.f, -40.f, 0.f, p);

        AngleMatrix(o->Angle, Matrix);
        VectorRotate(p, Matrix, Position);
        VectorAddScaled(o->Position, Position, Position, FPS_ANIMATION_FACTOR);

        Position[0] += rand() % 64 - 32.f;
        Position[1] += rand() % 64 - 32.f;
        Position[2] += 50.f;
        VectorScale(Position, FPS_ANIMATION_FACTOR, Position)

            CreateParticle(BITMAP_WATERFALL_5, Position, o->Angle, Light, 1);
    }
}

}

void MoveCharacterVisual(CHARACTER* c, OBJECT* o)
{
    BMD* b = &Models[o->Type];
    if (b->NumActions == 0)
    {
        VectorCopy(o->BoundingBoxMin, o->OBB.StartPos);
        o->OBB.XAxis[0] = (o->BoundingBoxMax[0] - o->BoundingBoxMin[0]);
        o->OBB.YAxis[1] = (o->BoundingBoxMax[1] - o->BoundingBoxMin[1]);
        o->OBB.ZAxis[2] = (o->BoundingBoxMax[2] - o->BoundingBoxMin[2]);
        VectorAdd(o->OBB.StartPos, o->Position, o->OBB.StartPos);
        o->OBB.XAxis[1] = 0.f;
        o->OBB.XAxis[2] = 0.f;
        o->OBB.YAxis[0] = 0.f;
        o->OBB.YAxis[2] = 0.f;
        o->OBB.ZAxis[0] = 0.f;
        o->OBB.ZAxis[1] = 0.f;
        return;
    }
    VectorCopy(o->Position, b->BodyOrigin);
    b->BodyScale     = o->Scale;
    b->CurrentAction = o->CurrentAction;

    if (!o->Visible)
        return;

    UpdateVisibleCharacterHead(c, o);
    vec3_t p, Position, Light;
    float Luminosity = 0.8f;
    RenderCharacterAppearanceDust(c, o, Position);
    AddEquipmentTerrainLight(c, o, Light, Luminosity);
    RenderFrozenCharacterParticles(c, o, b, Position, p);

    Vector(1.f, 1.f, 1.f, Light);
    Vector(0.f, 0.f, 0.f, p);
    Luminosity = (float)(rand() % 8 + 2) * 0.1f;
    MoveVisualScratch scratch{c, o, b, p, Position, Light, Luminosity};
    RenderModelMovementVisual(scratch);

    PlayVisibleHeroFootsteps(c, o, p);
    RenderHellasMovementWake(o, p, Position);
}

namespace
{
constexpr int kFullCharacterRun = 40;

float GetFenrirRunSpeed(const CHARACTER& character)
{
    if (character.Run < FENRIR_RUN_DELAY / 2)
        return 15.f;
    if (character.Run < FENRIR_RUN_DELAY)
        return 16.f;
    if (character.Helper.ExcellentFlags > 0)
        return 19.f;
    return 17.f;
}

float GetAvatarRunSpeed(CHARACTER& character)
{
    const auto& object = character.Object;
    const int helperType = character.Helper.Type;
    if (!character.SafeZone && helperType == MODEL_HORN_OF_FENRIR)
        return GetFenrirRunSpeed(character);

    if (!character.SafeZone && helperType == MODEL_DARK_HORSE_ITEM)
    {
        character.Run = kFullCharacterRun;
        return 17.f;
    }

    const bool isTempleUniform = object.SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER ||
                                 object.SubType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER;
    const bool isRidingUniriaOrDinorant = helperType >= MODEL_HORN_OF_UNIRIA && helperType <= MODEL_HORN_OF_DINORANT;
    if (!isTempleUniform && (character.Wing.Type != -1 || isRidingUniriaOrDinorant) && !character.SafeZone)
    {
        character.Run = kFullCharacterRun;
        const bool hasFastWings = character.Wing.Type == MODEL_WINGS_OF_DRAGON ||
                                  character.Wing.Type == MODEL_WING_OF_STORM;
        return hasFastWings ? 16.f : 15.f;
    }

    return character.Run < kFullCharacterRun ? 12.f : 15.f;
}

float ApplyMovementBuffSpeed(CHARACTER& character, float speed)
{
    auto* object = &character.Object;
    if (g_isCharacterBuff(object, eDeBuff_Freeze))
        speed *= 0.5f;
    else if (g_isCharacterBuff(object, eDeBuff_BlowOfDestruction))
        speed *= 0.33f;

    if (g_isCharacterBuff(object, eBuff_CursedTempleQuickness))
    {
        character.Run = kFullCharacterRun;
        speed = 20.f;
    }

    return speed;
}
}

float CharacterMoveSpeed(CHARACTER* character)
{
    const auto& object = character->Object;
    float speed = static_cast<float>(character->MoveSpeed);
    if (object.Type == MODEL_PLAYER && object.Kind == KIND_PLAYER)
    {
        if (g_pCursedTempleWindow->CheckInventoryHolyItem(character))
        {
            // The carrier's movement ignores all later map and buff modifiers.
            character->Run = kFullCharacterRun;
            return 8.f;
        }
        speed = GetAvatarRunSpeed(*character);
    }
#ifndef GUILD_WAR_EVENT
    if (gMapManager.InChaosCastle())
    {
        character->Run = kFullCharacterRun;
        speed = 15.f;
    }
#endif
    return ApplyMovementBuffSpeed(*character, speed);
}

void MoveCharacterPosition(CHARACTER* c)
{
    OBJECT* o = &c->Object;
    float   Matrix[3][4];
    AngleMatrix(o->Angle, Matrix);
    vec3_t v, Velocity;
    Vector(0.f, -CharacterMoveSpeed(c), 0.f, v);
    VectorRotate(v, Matrix, Velocity);
    VectorAddScaled(o->Position, Velocity, o->Position, FPS_ANIMATION_FACTOR);

    if (gMapManager.WorldActive == -1 || c->Helper.Type != MODEL_HORN_OF_DINORANT || c->SafeZone)
    {
        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
    }
    else
    {
        if (gMapManager.WorldActive == WD_8TARKAN || gMapManager.WorldActive == WD_10HEAVEN)
            o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 90.f;
        else
            o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 30.f;
    }
    if (o->Type == MODEL_BUDGE_DRAGON)
    {
        o->Position[2] += (-absf(sinf(o->Timer)) * 70.f + 70.f) * FPS_ANIMATION_FACTOR;
    }
    o->Timer += 0.15f * FPS_ANIMATION_FACTOR;
}

namespace
{
void TryStartMonsterMove(CHARACTER* character, const OBJECT& object)
{
    if (character->Appear != 0 || object.Type == MODEL_GHOST)
        return;
    if (character->PositionX == character->TargetX && character->PositionY == character->TargetY)
        return;

    const bool isDoppelganger = gMapManager.WorldActive >= WD_65DOPPLEGANGER1 &&
                               gMapManager.WorldActive <= WD_68DOPPLEGANGER4;
    const int blockingWall = isDoppelganger ? TW_NOMOVE : TW_CHARACTER;
    if (PathFinding2(character->PositionX, character->PositionY, character->TargetX, character->TargetY,
                     &character->Path, 0.f, blockingWall))
        character->Movement = true;
}
}

void MoveMonsterClient(CHARACTER* character, OBJECT* object)
{
    if (character == Hero)
        return;
    if (character->Dead != 0)
    {
        if (object->Type == MODEL_BUDGE_DRAGON)
            object->Position[2] = RequestTerrainHeight(object->Position[0], object->Position[1]);
        return;
    }

    if (character->MonsterIndex == MONSTER_ILLUSION_ITEM_STORAGE ||
        character->MonsterIndex == MONSTER_ALLIANCE_ITEM_STORAGE)
        character->Movement = false;

    if (!character->Movement)
    {
        TryStartMonsterMove(character, *object);
        return;
    }

    const bool isSkullAttack = object->Type == MODEL_DARK_SKULL_SOLDIER_5 &&
        (object->CurrentAction == MONSTER01_ATTACK1 || object->CurrentAction == MONSTER01_ATTACK2 ||
         object->CurrentAction == MONSTER01_ATTACK3 || object->CurrentAction == MONSTER01_ATTACK4 ||
         object->CurrentAction == MONSTER01_ATTACK5);
    if (isSkullAttack)
    {
        character->Movement = true;
        SetAction(object, object->CurrentAction);
    }
    else
    {
        SetPlayerWalk(character);
    }

    if (MovePath(character))
    {
        character->Movement = false;
        SetPlayerStop(character);
    }
    MoveCharacterPosition(character);
}
