// Purpose: O(1) generation-indexed character roster lifecycle, slot binding, and deterministic teardown.
// Entry points: CreateCharacter, FindCharacterIndex, FindCharacterByKey, DeleteCharacter, ReleaseCharacters.
// Collaborators: CharacterRosterIndex.h, ZzzCharacter.cpp, BoneManager, GIPetManager, PetProcess, GOBoid.
// Invariant: Every live slot in CharactersClient[0..MAX_CHARACTERS_CLIENT-1] stays synchronized with O(1) index.
#include "stdafx.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>

#include "Audio/DSPlaySound.h"
#include "Character/CSParts.h"
#include "Character/CharacterManager.h"
#include "Core/Time/FrameScaling.h"
#include "Engine/AI/GOBoid.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/CharacterRenderPipeline.h"
#include "Engine/Object/PlayerActionState.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzOpenData.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "GameLogic/Pets/w_PetProcess.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/BoneManager.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "UI/Legacy/UIManager.h"
#include "World/MapInfra/MapManager.h"
#include "World/MapInfra/w_MapHeaders.h"

extern int HeroIndex;

namespace Engine::Characters
{
CharacterRosterIndex<MAX_CHARACTERS_CLIENT> g_characterRosterIndex;
}

namespace
{
using Engine::Characters::g_characterRosterIndex;
using Engine::Characters::InvalidateCharacterFrameRoster;
using Engine::Characters::InvalidatePreparedCharacterPose;

CHARACTER* s_indexedRosterBase = nullptr;

void EnsureRosterBaseSynchronized() noexcept
{
    if (s_indexedRosterBase == CharactersClient)
        return;

    g_characterRosterIndex.Reset();
    s_indexedRosterBase = CharactersClient;
    if (!CharactersClient)
        return;

    for (int i = 0; i < MAX_CHARACTERS_CLIENT; ++i)
    {
        if (CharactersClient[i].Object.Live)
            g_characterRosterIndex.BindSlot(i, CharactersClient[i].Key);
    }
}

int TryResolveRosterSlot(const CHARACTER* c) noexcept
{
    if (!CharactersClient || !c)
        return -1;

    const std::less<const CHARACTER*> before{};
    if (before(c, CharactersClient) || !before(c, CharactersClient + MAX_CHARACTERS_CLIENT))
        return -1;

    return static_cast<int>(c - CharactersClient);
}

int TryResolveRosterSlotFromObject(const OBJECT* o) noexcept
{
    if (!CharactersClient || !o)
        return -1;

    const auto baseAddr = reinterpret_cast<std::uintptr_t>(&CharactersClient[0].Object);
    const auto lastAddr = reinterpret_cast<std::uintptr_t>(&CharactersClient[MAX_CHARACTERS_CLIENT - 1].Object);
    const auto objAddr  = reinterpret_cast<std::uintptr_t>(o);
    if (objAddr < baseAddr || objAddr > lastAddr)
        return -1;

    const std::size_t stride = sizeof(CHARACTER);
    const std::size_t delta  = static_cast<std::size_t>(objAddr - baseAddr);
    if ((delta % stride) != 0)
        return -1;

    const int slot = static_cast<int>(delta / stride);
    return (&CharactersClient[slot].Object == o) ? slot : -1;
}

void StampCharacterGeneration(CHARACTER* c) noexcept
{
    c->RosterIncarnation = g_characterRosterIndex.NextIncarnation();
    c->RosterGeneration  = g_characterRosterIndex.NextGeneration();
}

void DetachCharacterCompanions(CHARACTER* c, OBJECT* o)
{
    BoneManager::UnregisterBone(c);
    DeleteMount(o);
    giPetManager::DeletePet(c);
    if (g_petProcess)
        g_petProcess->DeletePet(c, -1, true);
    DeleteCloth(c, o);
    DeleteParts(c);
}

void ReleaseSingleCharacterResources(CHARACTER* c, bool freeBones)
{
    OBJECT* o = &c->Object;
    o->Live   = false;
    c->RosterGeneration = g_characterRosterIndex.NextGeneration();
    DetachCharacterCompanions(c, o);
    if (freeBones && o->BoneTransform != nullptr)
    {
        delete[] o->BoneTransform;
        o->BoneTransform = nullptr;
    }
}

void ResetSpawnCharacter(CHARACTER* c, int Type, unsigned char PositionX, unsigned char PositionY)
{
    OBJECT* o    = &c->Object;
    c->PositionX = PositionX;
    c->PositionY = PositionY;
    c->TargetX   = PositionX;
    c->TargetY   = PositionY;
    if (c != Hero)
        c->byExtensionSkill = 0;

    c->m_pParts = nullptr;
    giPetManager::DeletePet(c);

    const int terrainIdx = TERRAIN_INDEX_REPEAT(c->PositionX, c->PositionY);
    c->SafeZone = ((TerrainWall[terrainIdx] & TW_SAFEZONE) == TW_SAFEZONE);

    c->Path.PathNum                 = 0;
    c->Path.CurrentPath             = 0;
    c->Movement                     = false;
    o->Live                         = true;
    o->Visible                      = false;
    o->AlphaEnable                  = true;
    o->LightEnable                  = true;
    o->ContrastEnable               = false;
    o->EnableBoneMatrix             = true;
    o->EnableShadow                 = false;
    c->Dead                         = 0;
    c->Blood                        = false;
    c->GuildTeam                    = 0;
    c->Run                          = 0;
    c->GuildMarkIndex               = -1;
    c->PK                           = PVP_NEUTRAL;
    o->Type                         = Type;
    o->Scale                        = 0.9f;
    o->Timer                        = 0.f;
    o->Alpha                        = 1.f;
    o->AlphaTarget                  = 1.f;
    o->Velocity                     = 0.f;
    o->ShadowScale                  = 0.f;
    o->m_byHurtByDeathstab          = 0;
    o->AI                           = 0;
    o->m_byBuildTime                = 10;
    c->m_iDeleteTime                = -128;
    o->m_bRenderShadow              = true;
    o->m_fEdgeScale                 = 1.2f;
    c->m_bIsSelected                = true;
    c->ExtendState                  = 0;
    c->ExtendStateTime              = 0;
    c->m_byGensInfluence            = 0;
    c->GuildStatus                  = -1;
    c->GuildType                    = 0;
    c->ProtectGuildMarkWorldTime    = 0.0f;
    c->GuildRelationShip            = 0;
    c->GuildSkill                   = AT_SKILL_STUN;
    c->BackupCurrentSkill           = 255;
    c->GuildMasterKillCount         = 0;
    c->m_byDieType                  = 0;
    o->m_bActionStart               = false;
    o->m_bySkillCount               = 0;
    c->NotRotateOnMagicHit          = false;
    c->CtlCode                      = 0;
    c->m_CursedTempleCurSkill       = AT_SKILL_CURSED_TEMPLE_PRODECTION;
    c->m_CursedTempleCurSkillPacket = false;
    c->HealthStatus                 = -1;
    c->ShieldStatus                 = -1;
}

void ResetSpawnAnimation(CHARACTER* c, OBJECT* o, int Type)
{
    if (Type < MODEL_FACE || Type > MODEL_FACE + 6)
        c->Class = CLASS_WIZARD;

    const int initialAction = (Type == MODEL_PLAYER) ? 1 : 0;
    o->PriorAction          = initialAction;
    o->CurrentAction        = initialAction;
    o->AnimationFrame       = 0.002f;
    o->PriorAnimationFrame  = 0;
    c->JumpTime             = 0;
    o->HiddenMesh           = -1;
    c->MoveSpeed            = 10;

    g_CharacterClearBuff(o);

    o->Teleport             = TELEPORT_NONE;
    o->Kind                 = KIND_PLAYER;
    c->Change               = false;
    o->SubType              = 0;
    c->MonsterIndex         = MONSTER_UNDEFINED;
    o->BlendMeshTexCoordU   = 0.f;
    o->BlendMeshTexCoordV   = 0.f;
    c->Skill                = 0;
    c->AttackTime           = 0;
    c->LastAttackEffectTime = -1;
    c->TargetCharacter      = -1;
    c->AttackFlag           = ATTACK_FAIL;
    c->Weapon[0].Type       = -1;
    c->Weapon[0].Level      = 0;
    c->Weapon[1].Type       = -1;
    c->Weapon[1].Level      = 0;
    c->Wing.Type            = -1;
    c->Helper.Type          = -1;
}

void InitializeCharacterSpawnTransform(CHARACTER* c, OBJECT* o, float Rotation)
{
    o->Position[0]      = static_cast<float>(c->PositionX * TERRAIN_SCALE) + 0.5f * TERRAIN_SCALE;
    o->Position[1]      = static_cast<float>(c->PositionY * TERRAIN_SCALE) + 0.5f * TERRAIN_SCALE;
    o->InitialSceneTime = WorldTime;

    const float baseHeight = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (gMapManager.WorldActive == -1 || c->Helper.Type != MODEL_HORN_OF_DINORANT || c->SafeZone)
    {
        o->Position[2] = baseHeight;
    }
    else
    {
        const bool highHover = (gMapManager.WorldActive == WD_8TARKAN || gMapManager.WorldActive == WD_10HEAVEN);
        o->Position[2] = baseHeight + (highHover ? 90.f : 30.f);
    }

    Vector(0.f, 0.f, Rotation, o->Angle);
    Vector(0.f, 0.f, 0.f, c->Light);
    Vector(0.f, 0.f, 0.f, o->Light);
}

void ResetSpawnAttachments(CHARACTER* c, OBJECT* o)
{
    if (o->BoneTransform != nullptr)
    {
        delete[] o->BoneTransform;
        o->BoneTransform = nullptr;
    }
    o->BoneTransform = new vec34_t[MAX_BONES];

    for (int i = 0; i < 2; i++)
    {
        c->Weapon[i].Type           = -1;
        c->Weapon[i].Level          = 0;
        c->Weapon[i].ExcellentFlags = 0;
    }

    for (int i = 0; i < MAX_BODYPART; i++)
    {
        c->BodyPart[i].Type                 = -1;
        c->BodyPart[i].Level                = 0;
        c->BodyPart[i].ExcellentFlags       = 0;
        c->BodyPart[i].AncientDiscriminator = 0;
    }
    c->Wing.Type       = -1;
    c->Helper.Type     = -1;
    c->Flag.Type       = -1;
    c->LongRangeAttack = -1;
    c->CollisionTime   = 0;
    o->CollisionRange  = 200.f;
    c->Rot             = 0.f;
    c->Level           = 0;
    c->Item            = -1;

    std::fill_n(c->OwnerID, std::size(c->OwnerID), L'\0');
}

struct CharacterBounds
{
    int modelType;
    std::array<float, 3> minimumWorld;
    std::array<float, 3> maximumWorld;
};

constexpr CharacterBounds kDefaultCharacterBounds = {-1, {-60.f, -60.f, 0.f}, {50.f, 50.f, 150.f}};
constexpr CharacterBounds kCharacterBounds[] = {
    {MODEL_PLAYER, {-60.f, -60.f, 0.f}, {40.f, 40.f, 120.f}},
    {MODEL_CHAOS_CASTLE_KNIGHT, {-60.f, -60.f, 0.f}, {40.f, 40.f, 120.f}},
    {MODEL_CHAOS_CASTLE_ELF, {-60.f, -60.f, 0.f}, {40.f, 40.f, 120.f}},
    {MODEL_CHAOS_CASTLE_WIZARD, {-60.f, -60.f, 0.f}, {40.f, 40.f, 120.f}},
    {MODEL_BUDGE_DRAGON, {-60.f, -60.f, 0.f}, {50.f, 50.f, 80.f}},
    {MODEL_LARVA, {-60.f, -60.f, 0.f}, {50.f, 50.f, 80.f}},
    {MODEL_SPIDER, {-60.f, -60.f, 0.f}, {50.f, 50.f, 80.f}},
    {MODEL_CHAIN_SCORPION, {-60.f, -60.f, 0.f}, {50.f, 50.f, 80.f}},
    {MODEL_GOBLIN, {-60.f, -60.f, 0.f}, {50.f, 50.f, 80.f}},
    {MODEL_WORM, {-60.f, -60.f, 0.f}, {50.f, 50.f, 80.f}},
    {MODEL_GORGON, {-60.f, -60.f, 0.f}, {70.f, 70.f, 250.f}},
    {MODEL_DRAGON_, {-60.f, -60.f, 0.f}, {70.f, 70.f, 250.f}},
    {MODEL_TITAN, {-60.f, -60.f, 0.f}, {70.f, 70.f, 250.f}},
    {MODEL_TANTALLOS, {-60.f, -60.f, 0.f}, {70.f, 70.f, 250.f}},
    {MODEL_BEAM_KNIGHT, {-60.f, -60.f, 0.f}, {70.f, 70.f, 250.f}},
    {MODEL_HYDRA, {-60.f, -60.f, 0.f}, {100.f, 100.f, 150.f}},
    {MODEL_CASTLE_GATE, {-120.f, -120.f, 0.f}, {100.f, 100.f, 300.f}},
    {MODEL_STATUE_OF_SAINT, {-90.f, -50.f, 0.f}, {90.f, 50.f, 200.f}},
    {MODEL_SELUPAN, {-150.f, -150.f, 0.f}, {150.f, 150.f, 400.f}},
    {MODEL_SPIDER_EGGS_1, {-100.f, -100.f, 0.f}, {100.f, 100.f, 200.f}},
    {MODEL_SPIDER_EGGS_2, {-100.f, -100.f, 0.f}, {100.f, 100.f, 200.f}},
    {MODEL_SPIDER_EGGS_3, {-100.f, -100.f, 0.f}, {100.f, 100.f, 200.f}},
    {MODEL_LITTLESANTA, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_LITTLESANTA + 1, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_LITTLESANTA + 2, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_LITTLESANTA + 3, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_LITTLESANTA + 4, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_LITTLESANTA + 5, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_LITTLESANTA + 6, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_LITTLESANTA + 7, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_ZOMBIE_FIGHTER, {-100.f, -70.f, 0.f}, {100.f, 70.f, 150.f}},
    {MODEL_GLADIATOR, {-100.f, -100.f, 50.f}, {100.f, 100.f, 150.f}},
    {MODEL_SLAUGHTERER, {-100.f, -100.f, 0.f}, {100.f, 100.f, 180.f}},
    {MODEL_BLOOD_ASSASSIN, {-80.f, -80.f, 0.f}, {80.f, 80.f, 130.f}},
    {MODEL_CRUEL_BLOOD_ASSASSIN, {-80.f, -80.f, 0.f}, {80.f, 80.f, 130.f}},
    {MODEL_LAVA_GIANT, {-100.f, -80.f, 50.f}, {100.f, 70.f, 280.f}},
    {MODEL_BURNING_LAVA_GIANT, {-100.f, -80.f, 50.f}, {100.f, 70.f, 280.f}},
};

struct WeaponAttachmentBones
{
    int modelType;
    int rightBone;
    int leftBone;
};

constexpr WeaponAttachmentBones kWeaponAttachmentBones[] = {
    {MODEL_CHAOS_CASTLE_KNIGHT, 33, 42},
    {MODEL_CHAOS_CASTLE_ELF, 33, 42},
    {MODEL_CHAOS_CASTLE_WIZARD, 33, 42},
    {MODEL_RED_SKELETON_KNIGHT, 30, 39},
    {MODEL_DARK_SKULL_SOLDIER, 33, 20},
    {MODEL_STATUE_OF_SAINT, 1, 1},
    {MODEL_DARK_PHEONIX_SHIELD, 27, 18},
    {MODEL_CRUST, 36, 45},
    {MODEL_PHANTOM_KNIGHT, 30, 39},
    {MODEL_ORC_ARCHER, 39, 39},
    {MODEL_ORC, 27, 38},
    {MODEL_CURSED_KING, 32, 43},
    {MODEL_BEAM_KNIGHT, 55, 70},
    {MODEL_TANTALLOS, 43, -1},
    {MODEL_GOLDEN_WHEEL, 23, -1},
    {MODEL_LIZARD, 52, 65},
    {MODEL_VALKYRIE, 30, 39},
    {MODEL_VEPAR, 30, 39},
    {MODEL_DEVIL, 16, 25},
    {MODEL_DEATH_KNIGHT, 30, 39},
    {MODEL_BALROG, 17, 28},
    {MODEL_AGON, 39, 30},
    {MODEL_HUNTER, 25, 16},
    {MODEL_BEETLE_MONSTER, 24, 19},
    {MODEL_GOBLIN, 31, 22},
    {MODEL_ICE_QUEEN, 26, 35},
    {MODEL_HOMMERD, 30, 39},
    {MODEL_GORGON, 30, 39},
    {MODEL_DARK_KNIGHT, 26, 36},
    {MODEL_BULL_FIGHTER, 42, 33},
    {MODEL_DEATH_COW, 42, 33},
    {MODEL_CYCLOPS, 41, 32},
    {MODEL_LICH, 41, 32},
    {MODEL_GIANT, 41, 32},
    {MODEL_HOUND, 19, 14},
    {MODEL_HELL_SPIDER, 29, 38},
    {MODEL_SOLDIER, 20, 33},
};

template <typename Preset, std::size_t Count>
constexpr auto BuildCharacterModelPresetIndex(const Preset (&presets)[Count])
{
    std::array<std::uint8_t, MAX_MODELS> index{};
    static_assert(Count < 255);
    for (std::uint8_t i = 0; i < Count; ++i)
        index[presets[i].modelType] = i + 1;
    return index;
}

constexpr auto kBoundsPresetIndex     = BuildCharacterModelPresetIndex(kCharacterBounds);
constexpr auto kWeaponBonePresetIndex = BuildCharacterModelPresetIndex(kWeaponAttachmentBones);

void ApplyCharacterBounds(OBJECT* object, int modelType)
{
    const int index     = (modelType >= 0 && modelType < MAX_MODELS) ? kBoundsPresetIndex[modelType] : 0;
    const auto& bounds  = (index != 0) ? kCharacterBounds[index - 1] : kDefaultCharacterBounds;
    for (int axis = 0; axis < 3; ++axis)
    {
        object->BoundingBoxMin[axis] = bounds.minimumWorld[axis];
        object->BoundingBoxMax[axis] = bounds.maximumWorld[axis];
    }
}

void ApplyCharacterWeaponBones(CHARACTER* character, int modelType)
{
    character->Object.BlendMesh      = -1;
    character->Object.BlendMeshLight = 1.f;

    const int index = (modelType >= 0 && modelType < MAX_MODELS) ? kWeaponBonePresetIndex[modelType] : 0;
    if (index != 0)
    {
        const auto& bones = kWeaponAttachmentBones[index - 1];
        if (bones.rightBone != -1)
            character->Weapon[0].LinkBone = static_cast<BYTE>(bones.rightBone);
        if (bones.leftBone != -1)
            character->Weapon[1].LinkBone = static_cast<BYTE>(bones.leftBone);
        return;
    }

    if (SettingHellasMonsterLinkBone(character, modelType))
        return;
    if (battleCastle::SettingBattleCastleMonsterLinkBone(character, modelType))
        return;

    constexpr BYTE kDefaultRightWeaponBone = 33;
    constexpr BYTE kDefaultLeftWeaponBone  = 42;
    character->Weapon[0].LinkBone = kDefaultRightWeaponBone;
    character->Weapon[1].LinkBone = kDefaultLeftWeaponBone;
}

bool ExposesCharacterHead(int helmType)
{
    if (helmType >= MODEL_VINE_HELM && helmType <= MODEL_SPIRIT_HELM)
        return true;

    switch (helmType)
    {
        case MODEL_HELM:
        case MODEL_PAD_HELM:
        case MODEL_HELM + 63:
        case MODEL_HELM + 68:
        case MODEL_HELM + 65:
        case MODEL_HELM + 70:
            return true;
        default:
            return false;
    }
}

struct ClassBodyScale
{
    int characterClass;
    float defaultSkinScale;
    float alternateSkinScale;
};

constexpr ClassBodyScale kClassBodyScales[] = {
    {CLASS_WIZARD,      0.90f, 0.93f},
    {CLASS_KNIGHT,      0.90f, 0.93f},
    {CLASS_ELF,         0.88f, 0.86f},
    {CLASS_DARK,        0.95f, 0.95f},
    {CLASS_DARK_LORD,   0.92f, 0.92f},
    {CLASS_SUMMONER,    0.90f, 0.90f},
    {CLASS_RAGEFIGHTER, 1.03f, 1.03f},
};

void ResetBodyPartToClassSkin(PART_t& part, int modelBase, int skinIndex)
{
    if (part.Type < modelBase)
        return;

    part.Type                 = static_cast<short>(modelBase + skinIndex);
    part.Level                = 0;
    part.ExcellentFlags       = 0;
    part.AncientDiscriminator = 0;
}

void ApplyHeroLoginSceneEquipment(CHARACTER* c)
{
    c->BodyPart[BODYPART_HELM].Type    = MODEL_DARK_MASTER_MASK;
    c->BodyPart[BODYPART_HELM].Level   = 7;
    c->BodyPart[BODYPART_ARMOR].Type   = MODEL_DARK_MASTER_ARMOR;
    c->BodyPart[BODYPART_ARMOR].Level  = 7;
    c->BodyPart[BODYPART_PANTS].Type   = MODEL_DARK_MASTER_PANTS;
    c->BodyPart[BODYPART_PANTS].Level  = 7;
    c->BodyPart[BODYPART_GLOVES].Type  = MODEL_DARK_MASTER_GLOVES;
    c->BodyPart[BODYPART_GLOVES].Level = 7;
    c->BodyPart[BODYPART_BOOTS].Type   = MODEL_DARK_MASTER_BOOTS;
    c->BodyPart[BODYPART_BOOTS].Level  = 7;
    c->Weapon[0].Type                  = MODEL_SOLEIL_SCEPTER;
    c->Weapon[1].Type                  = MODEL_DARK_RAVEN_ITEM;
    c->Weapon[0].Level                 = 13;
    c->Wing.Type                       = MODEL_CAPE_OF_LORD;
    c->Helper.Type                     = MODEL_DARK_HORSE_ITEM;
}

void ApplyHeroDefaultBodyParts(CHARACTER* c)
{
    c->BodyPart[BODYPART_HELM].Type   = static_cast<short>(static_cast<int>(MODEL_BODY_HELM) + c->SkinIndex);
    c->BodyPart[BODYPART_ARMOR].Type  = static_cast<short>(static_cast<int>(MODEL_BODY_ARMOR) + c->SkinIndex);
    c->BodyPart[BODYPART_PANTS].Type  = static_cast<short>(static_cast<int>(MODEL_BODY_PANTS) + c->SkinIndex);
    c->BodyPart[BODYPART_GLOVES].Type = static_cast<short>(static_cast<int>(MODEL_BODY_GLOVES) + c->SkinIndex);
    c->BodyPart[BODYPART_BOOTS].Type  = static_cast<short>(static_cast<int>(MODEL_BODY_BOOTS) + c->SkinIndex);
    c->Weapon[0].Type                 = -1;
    c->Weapon[1].Type                 = -1;
    c->Wing.Type                      = -1;
    c->Helper.Type                    = -1;
}

void PlayCursedSantaSound(int action)
{
    constexpr int kSantaAlternateReferenceFrames = 2;
    switch (action)
    {
        case MONSTER01_STOP1:
            PlayBuffer(rand_fps_check(kSantaAlternateReferenceFrames) ? SOUND_XMAS_SANTA_IDLE_1
                                                                      : SOUND_XMAS_SANTA_IDLE_2);
            return;
        case MONSTER01_WALK:
            PlayBuffer(rand_fps_check(kSantaAlternateReferenceFrames) ? SOUND_XMAS_SANTA_WALK_1
                                                                      : SOUND_XMAS_SANTA_WALK_2);
            return;
        case MONSTER01_ATTACK1:
        case MONSTER01_ATTACK2:
            PlayBuffer(SOUND_XMAS_SANTA_ATTACK_1);
            return;
        case MONSTER01_SHOCK:
            PlayBuffer(rand_fps_check(kSantaAlternateReferenceFrames) ? SOUND_XMAS_SANTA_DAMAGE_1
                                                                      : SOUND_XMAS_SANTA_DAMAGE_2);
            return;
        case MONSTER01_DIE:
            PlayBuffer(SOUND_XMAS_SANTA_DEATH_1);
            return;
        default:
            return;
    }
}

void PlayEventSnowmanSound(const OBJECT& object)
{
    switch (object.CurrentAction)
    {
        case MONSTER01_WALK:
            PlayBuffer(SOUND_XMAS_SNOWMAN_WALK_1);
            return;
        case MONSTER01_ATTACK1:
            PlayBuffer(SOUND_XMAS_SNOWMAN_ATTACK_1);
            return;
        case MONSTER01_ATTACK2:
            PlayBuffer(SOUND_XMAS_SNOWMAN_ATTACK_2);
            return;
        case MONSTER01_SHOCK:
            PlayBuffer(SOUND_XMAS_SNOWMAN_DAMAGE_1);
            return;
        case MONSTER01_DIE:
            if (object.LifeTime == 100)
                PlayBuffer(SOUND_XMAS_SNOWMAN_DEATH_1);
            return;
        default:
            return;
    }
}
}  // namespace

void BindCharacterSlotKey(CHARACTER* c, int key)
{
    if (!c)
        return;

    EnsureRosterBaseSynchronized();
    c->Key = key;
    StampCharacterGeneration(c);

    const int slot = TryResolveRosterSlot(c);
    if (slot < 0)
        return;

    if (c->Object.Live)
        g_characterRosterIndex.BindSlot(slot, key);
    else
        g_characterRosterIndex.UnbindSlot(slot);
}

void DeactivateCharacterSlot(CHARACTER* c)
{
    if (!c)
        return;

    EnsureRosterBaseSynchronized();
    c->Object.Live      = false;
    c->RosterGeneration = g_characterRosterIndex.NextGeneration();

    const int slot = TryResolveRosterSlot(c);
    if (slot >= 0)
    {
        g_characterRosterIndex.UnbindSlot(slot);
        InvalidatePreparedCharacterPose(slot);
        InvalidateCharacterFrameRoster();
    }
}

void RetireCharacterObject(OBJECT* o)
{
    if (!o)
        return;

    EnsureRosterBaseSynchronized();
    o->Live = false;
    const int slot = TryResolveRosterSlotFromObject(o);
    if (slot >= 0)
    {
        CharactersClient[slot].RosterGeneration = g_characterRosterIndex.NextGeneration();
        g_characterRosterIndex.UnbindSlot(slot);
        InvalidatePreparedCharacterPose(slot);
        InvalidateCharacterFrameRoster();
    }
}

void ClearCharacters(int Key)
{
    if (!CharactersClient)
        return;

    EnsureRosterBaseSynchronized();
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;
        if (o->Live && c->Key != Key)
        {
            DeactivateCharacterSlot(c);
            BoneManager::UnregisterBone(c);
            DeleteMount(o);
            if (g_petProcess)
                g_petProcess->DeletePet(c, -1, true);
        }

        giPetManager::DeletePet(c);
        DeleteCloth(c, o);
        DeleteParts(c);
    }
}

void DeleteCharacter(int Key)
{
    const int slot = FindCharacterIndex(Key);
    if (slot < 0 || slot >= MAX_CHARACTERS_CLIENT)
        return;

    CHARACTER* c = &CharactersClient[slot];
    DeleteCharacter(c, &c->Object);
}

void DeleteCharacter(CHARACTER* c, OBJECT* o)
{
    if (!c || !o)
        return;

    DeactivateCharacterSlot(c);
    DetachCharacterCompanions(c, o);
}

int FindCharacterIndex(int Key)
{
    if (!CharactersClient)
        return MAX_CHARACTERS_CLIENT;

    EnsureRosterBaseSynchronized();
    return g_characterRosterIndex.FindSlot(CharactersClient, Key);
}

CHARACTER* FindCharacterByKey(int Key)
{
    const int slot = FindCharacterIndex(Key);
    return (slot >= 0 && slot < MAX_CHARACTERS_CLIENT) ? &CharactersClient[slot] : nullptr;
}

int FindCharacterIndexByMonsterIndex(int Type)
{
    if (!CharactersClient)
        return MAX_CHARACTERS_CLIENT;

    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        if (c->Object.Live && c->MonsterIndex == Type)
            return i;
    }
    return MAX_CHARACTERS_CLIENT;
}

CHARACTER* FindCharacterByID(wchar_t* szName)
{
    if (!CharactersClient || !szName)
        return nullptr;

    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        if (c->Object.Live && !wcscmp(szName, c->ID))
            return c;
    }
    return nullptr;
}

int HangerBloodCastleQuestItem(int Key)
{
    if (!CharactersClient)
        return MAX_CHARACTERS_CLIENT;

    const int matched = FindCharacterIndex(Key);
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
        CharactersClient[i].EtcPart = 0;
    return matched;
}

void SetAllAction(int Action)
{
    if (!CharactersClient)
        return;

    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        if (c->Object.Live && c->Object.Type == MODEL_PLAYER)
        {
            Vector(0.f, 0.f, 180.f, c->Object.Angle);
            SetAction(&c->Object, Action);
        }
    }
}

void ReleaseCharacters(void)
{
    InvalidateCharacterFrameRoster();
    ++Render::Effects::Step::mapGeneration;

    if (CharactersClient)
    {
        for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
        {
            InvalidatePreparedCharacterPose(i);
            ReleaseSingleCharacterResources(&CharactersClient[i], true);
        }
        if (g_characterRosterIndex.ConsumeSentinelTouched())
            ReleaseSingleCharacterResources(&CharactersClient[MAX_CHARACTERS_CLIENT], true);
    }

    ReleaseSingleCharacterResources(&CharacterView, true);
    BoneManager::UnregisterAll();
    g_characterRosterIndex.Reset();
    s_indexedRosterBase = CharactersClient;
}

void CreateCharacterPointer(CHARACTER* character, int modelType, unsigned char tileX, unsigned char tileY, float yawDeg)
{
    EnsureRosterBaseSynchronized();
    const int slot = TryResolveRosterSlot(character);
    if (slot >= 0)
    {
        InvalidateCharacterFrameRoster();
        InvalidatePreparedCharacterPose(slot);
    }

    auto* object = &character->Object;
    ResetSpawnCharacter(character, modelType, tileX, tileY);
    ResetSpawnAnimation(character, object, modelType);
    InitializeCharacterSpawnTransform(character, object, yawDeg);
    ApplyCharacterBounds(object, modelType);
    ResetSpawnAttachments(character, object);
    ApplyCharacterWeaponBones(character, modelType);
    StampCharacterGeneration(character);

    if (slot >= 0)
        g_characterRosterIndex.BindSlot(slot, character->Key);
}

CHARACTER* CreateCharacter(int Key, int Type, unsigned char PositionX, unsigned char PositionY, float Rotation)
{
    EnsureRosterBaseSynchronized();

    const int existingSlot = g_characterRosterIndex.FindSlot(CharactersClient, Key);
    if (existingSlot < MAX_CHARACTERS_CLIENT)
    {
        CHARACTER* c = &CharactersClient[existingSlot];
        DetachCharacterCompanions(c, &c->Object);
        CreateCharacterPointer(c, Type, PositionX, PositionY, Rotation);
        g_CharacterClearBuff(&c->Object);
        BindCharacterSlotKey(c, Key);
        return c;
    }

    const int freeSlot = g_characterRosterIndex.AllocateLowestFreeSlot(CharactersClient);
    if (freeSlot < MAX_CHARACTERS_CLIENT)
    {
        CHARACTER* c = &CharactersClient[freeSlot];
        DetachCharacterCompanions(c, &c->Object);
        CreateCharacterPointer(c, Type, PositionX, PositionY, Rotation);
        g_CharacterClearBuff(&c->Object);
        BindCharacterSlotKey(c, Key);
        return c;
    }

    // Overflow sentinel at CharactersClient[MAX_CHARACTERS_CLIENT] keeps legacy callers non-null
    // without corrupting active slots 0..MAX_CHARACTERS_CLIENT-1 or leaking companion allocations.
    g_characterRosterIndex.MarkSentinelTouched();
    CHARACTER* sentinel = &CharactersClient[MAX_CHARACTERS_CLIENT];
    DetachCharacterCompanions(sentinel, &sentinel->Object);
    CreateCharacterPointer(sentinel, Type, PositionX, PositionY, Rotation);
    g_CharacterClearBuff(&sentinel->Object);
    sentinel->Object.Live = false;
    sentinel->Key         = Key;
    return sentinel;
}

void SetCharacterScale(CHARACTER* character)
{
    if (character->Change)
        return;

    const auto& helm = character->BodyPart[BODYPART_HELM];
    auto& head       = character->BodyPart[BODYPART_HEAD];
    head.Type = ExposesCharacterHead(helm.Type)
                    ? static_cast<short>(static_cast<int>(MODEL_BODY_HELM) + character->SkinIndex)
                    : static_cast<short>(-1);

    const auto baseClass = gCharacterManager.GetBaseClass(character->Class);
    if (SceneFlag == CHARACTER_SCENE)
    {
        constexpr float kRageFighterSelectionScale = 1.35f;
        constexpr float kStandardSelectionScale    = 1.2f;
        character->Object.Scale =
            (baseClass == CLASS_RAGEFIGHTER) ? kRageFighterSelectionScale : kStandardSelectionScale;
        return;
    }

    for (const auto& preset : kClassBodyScales)
    {
        if (preset.characterClass != baseClass)
            continue;
        character->Object.Scale = (character->Skin == 0) ? preset.defaultSkinScale : preset.alternateSkinScale;
        return;
    }
}

void SetChangeClass(CHARACTER* c)
{
    if (c->Object.Type != MODEL_PLAYER)
        return;

    const bool keepAction = Engine::Object::IsSitOrPoseAction(c->Object.CurrentAction) ||
                            Engine::Object::IsAttackAction(c->Object.CurrentAction);
    if (!keepAction)
        SetPlayerStop(c);

    ResetBodyPartToClassSkin(c->BodyPart[BODYPART_HELM], MODEL_BODY_HELM, c->SkinIndex);
    ResetBodyPartToClassSkin(c->BodyPart[BODYPART_ARMOR], MODEL_BODY_ARMOR, c->SkinIndex);
    ResetBodyPartToClassSkin(c->BodyPart[BODYPART_PANTS], MODEL_BODY_PANTS, c->SkinIndex);
    ResetBodyPartToClassSkin(c->BodyPart[BODYPART_GLOVES], MODEL_BODY_GLOVES, c->SkinIndex);
    ResetBodyPartToClassSkin(c->BodyPart[BODYPART_BOOTS], MODEL_BODY_BOOTS, c->SkinIndex);
    SetCharacterScale(c);
}

DWORD GetGuildRelationShipTextColor(BYTE GuildRelationShip)
{
    if (GuildRelationShip == GR_NONE)
        return (255u << 24) + (255u << 16) + (230u << 8) + 230u;
    if (GuildRelationShip == GR_RIVAL || GuildRelationShip == GR_RIVALUNION)
        return (255u << 24) + (0u << 16) + (30u << 8) + 255u;
    return (255u << 24) + (0u << 16) + (255u << 8) + 200u;
}

DWORD GetGuildRelationShipBGColor(BYTE GuildRelationShip)
{
    if (GuildRelationShip == GR_NONE)
        return (150u << 24) + (50u << 16) + (30u << 8) + 10u;
    if (GuildRelationShip == GR_RIVAL || GuildRelationShip == GR_RIVALUNION)
        return (150u << 24) + (0u << 16) + (0u << 8) + 0u;
    return (150u << 24) + (80u << 16) + (50u << 8) + 20u;
}

CHARACTER* CreateHero(int Index, CLASS_TYPE Class, int Skin, float x, float y, float Rotate)
{
    CHARACTER* c = &CharactersClient[Index];
    OBJECT*    o = &c->Object;
    DetachCharacterCompanions(c, o);
    CreateCharacterPointer(c, MODEL_PLAYER, 0, 0, Rotate);
    Vector(0.3f, 0.3f, 0.3f, o->Light);
    BindCharacterSlotKey(c, Index);
    o->Position[0] = x;
    o->Position[1] = y;
    c->Class       = Class;
    c->SkinIndex   = gCharacterManager.GetSkinModelIndex(c->Class);
    c->Skin        = static_cast<BYTE>(Skin);

    g_CharacterClearBuff(o);
    if (SceneFlag == LOG_IN_SCENE)
        ApplyHeroLoginSceneEquipment(c);
    else
        ApplyHeroDefaultBodyParts(c);

    UnRegisterBuff(eBuff_GMEffect, o);
    c->CtlCode = 0;
    SetCharacterScale(c);
    SetPlayerStop(c);
    return c;
}

CHARACTER* CreateHellGate(char* ID, int Key, EMonsterType Index, int x, int y, int CreateFlag)
{
    CHARACTER* portal = CreateMonster(Index, x, y, Key);
    if (portal == nullptr)
        return nullptr;

    portal->Level = static_cast<WORD>(Index - 152 + 1);
    constexpr std::size_t nameLength = MAX_USERNAME_SIZE + 1;
    wchar_t name[nameLength]{};
    if (ID != nullptr)
        CMultiLanguage::ConvertFromUtf8(name, ID, MAX_USERNAME_SIZE);

    wchar_t templateText[nameLength]{};
    wcsncpy_s(templateText, portal->ID, _TRUNCATE);

    const wchar_t* placeholder    = wcsstr(templateText, L"%ls");
    std::size_t    placeholderLen = 3;
    if (placeholder == nullptr)
    {
        placeholder    = wcsstr(templateText, L"%s");
        placeholderLen = 2;
    }

    if (placeholder != nullptr)
    {
        mu_swprintf_s(portal->ID, nameLength, L"%.*ls%ls%ls", static_cast<int>(placeholder - templateText),
                      templateText, name, placeholder + placeholderLen);
    }
    else if (portal->ID[0] == L'\0' && name[0] != L'\0')
    {
        wcsncpy_s(portal->ID, name, _TRUNCATE);
    }

    if (portal->Level == 7)
        portal->Object.SubType = 1;

    if (CreateFlag)
    {
        CreateJoint(BITMAP_JOINT_THUNDER + 1, portal->Object.Position, portal->Object.Position, portal->Object.Angle,
                    1, nullptr, 60.f + static_cast<float>(rand() % 10));
        CreateJoint(BITMAP_JOINT_THUNDER + 1, portal->Object.Position, portal->Object.Position, portal->Object.Angle,
                    1, nullptr, 50.f + static_cast<float>(rand() % 10));
        CreateJoint(BITMAP_JOINT_THUNDER + 1, portal->Object.Position, portal->Object.Position, portal->Object.Angle,
                    1, nullptr, 50.f + static_cast<float>(rand() % 10));
        CreateJoint(BITMAP_JOINT_THUNDER + 1, portal->Object.Position, portal->Object.Position, portal->Object.Angle,
                    1, nullptr, 60.f + static_cast<float>(rand() % 10));
    }
    return portal;
}

BOOL PlayMonsterSoundGlobal(OBJECT* object)
{
    constexpr float kMaximumGlobalSoundDistanceWorld = 500.0f;
    const float deltaX        = object->Position[0] - Hero->Object.Position[0];
    const float deltaY        = object->Position[1] - Hero->Object.Position[1];
    const float distanceWorld = sqrtf(deltaX * deltaX + deltaY * deltaY);
    if (distanceWorld > kMaximumGlobalSoundDistanceWorld)
        return TRUE;

    switch (object->Type)
    {
        case MODEL_CURSED_SANTA:
            PlayCursedSantaSound(object->CurrentAction);
            return TRUE;
        case MODEL_XMAS2008_SNOWMAN:
            PlayEventSnowmanSound(*object);
            return TRUE;
        case MODEL_DUEL_NPC_TITUS:
            if (object->CurrentAction == MONSTER01_STOP1)
                PlayBuffer(SOUND_DUEL_NPC_IDLE_1);
            return TRUE;
        case MODEL_DOPPELGANGER_NPC_LUGARD:
            if (object->CurrentAction == MONSTER01_STOP1 && rand_fps_check(2))
                PlayBuffer(SOUND_DOPPELGANGER_LUGARD_BREATH);
            return TRUE;
        case MODEL_DOPPELGANGER_NPC_BOX:
        case MODEL_DOPPELGANGER_NPC_GOLDENBOX:
            if (object->CurrentAction == MONSTER01_DIE)
                PlayBuffer(SOUND_DOPPELGANGER_JEWELBOX_OPEN);
            return TRUE;
        default:
            return FALSE;
    }
}

bool IsPlayer(CHARACTER* c)
{
    return c && c->Object.Kind == KIND_PLAYER;
}

bool IsMonster(CHARACTER* c)
{
    return c && c->Object.Kind == KIND_MONSTER;
}
