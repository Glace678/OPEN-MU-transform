// Purpose: update client characters and coordinate animation, motion and rendering.
// Start here: MoveCharacter, UpdateCharactersAnimationParallel and RenderCharacter.
// CharacterEquipment.cpp decodes equipment and configures visible attachments.
// MonsterAppearance.cpp maps incoming monster types to models and spawn appearance.
// Invariant: action timing, model IDs, object ownership and the render/update order are unchanged.

#include "stdafx.h"
#include "Core/Time/FrameScaling.h"
#include <execution>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <span>
#include <utility>
#include "UI/Chat/Chat.h"
#include "Core/Globals/_enum.h"
#ifdef _WIN32
#include <eh.h>
#endif
#include "UI/Legacy/UIManager.h"
#include "Guild/GuildCache.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Models/BMDPoseDispatch.h"
#include "Render/Models/BMDPoseMath.h"
#include "Render/Models/BMDPreparedPose.h"
#include "Render/Models/ScopedLinkedPose.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/PlayerActionState.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Scenes/SceneCore.h"
#include "Scenes/MainScene.h"
#include "Audio/DSPlaySound.h"
#include "I18N/All.h"

#include "Engine/Physics/PhysicsManager.h"
#include "Engine/AI/GOBoid.h"
#include "GameLogic/Items/CSItemOption.h"

// Phase 5: Camera system includes for 3D frustum culling
#include "Camera/CameraManager.h"
#include "Camera/ICamera.h"
#include "Engine/Object/CullingConstants.h"

// DevEditor function declarations
#ifdef _EDITOR
extern "C" bool DevEditor_ShouldShowCharacterPickBoxes();

static bool s_bShowCharacterPickBoxes = false;
#endif

namespace
{
// Character selection screen: generous axis-aligned pick box dimensions.
constexpr float CHARSCENE_PICK_MIN_HEIGHT = 300.0f;
constexpr float CHARSCENE_PICK_HALF_WIDTH = 72.0f;
}

void BuildCharacterScenePickOBB(const OBJECT* o, OBB_t& outOBB)
{
    float charHeight = Models[o->Type].fTransformedSize * 2.0f;
    if (charHeight < CHARSCENE_PICK_MIN_HEIGHT)
        charHeight = CHARSCENE_PICK_MIN_HEIGHT;

    outOBB.StartPos[0] = o->Position[0] - CHARSCENE_PICK_HALF_WIDTH;
    outOBB.StartPos[1] = o->Position[1] - CHARSCENE_PICK_HALF_WIDTH;
    outOBB.StartPos[2] = o->Position[2];
    outOBB.XAxis[0]    = CHARSCENE_PICK_HALF_WIDTH * 2.0f;
    outOBB.XAxis[1]    = 0.0f;
    outOBB.XAxis[2]    = 0.0f;
    outOBB.YAxis[0]    = 0.0f;
    outOBB.YAxis[1]    = CHARSCENE_PICK_HALF_WIDTH * 2.0f;
    outOBB.YAxis[2]    = 0.0f;
    outOBB.ZAxis[0]    = 0.0f;
    outOBB.ZAxis[1]    = 0.0f;
    outOBB.ZAxis[2]    = charHeight;
}

#ifdef _EDITOR
// Declared at file scope -- an `extern` inside an anonymous namespace would give
// the symbol internal linkage and fail to resolve against the real global.
extern EGameScene SceneFlag;

namespace
{
// Draws the pick volume used by SelectCharacter as a wireframe box.
// Main scene: model OBB. Character scene: our synthesized box.
void RenderCharacterPickBoxDebug(const OBJECT* o)
{
    if (SceneFlag == CHARACTER_SCENE)
    {
        OBB_t pickBox;
        BuildCharacterScenePickOBB(o, pickBox);
        RenderDebugBox(pickBox.StartPos, pickBox.XAxis[0], pickBox.YAxis[1], pickBox.ZAxis[2], 0.0f, 1.0f, 1.0f);
    }
    else
    {
        RenderDebugBox(o->OBB.StartPos, o->OBB.XAxis[0], o->OBB.YAxis[1], o->OBB.ZAxis[2], 0.0f, 1.0f, 1.0f);
    }
}
}
#endif

#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "GameLogic/Pets/w_PetProcess.h"
#include "Character/CSParts.h"
#include "Render/Models/BoneManager.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Core/Input/Input.h"
#include "GameLogic/Items/ChangeRingManager.h"
#include "GameLogic/Events/Event.h"
#include "GameLogic/Social/PartyManager.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "GameLogic/Skills/SummonSystem.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Character/CharacterManager.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "GameLogic/Combat/DuelMgr.h"
#include "GameLogic/Social/MonkSystem.h"
#include "UI/NewUI/NewUISystem.h"

CHARACTER*               CharactersClient;
CHARACTER                CharacterView;
CHARACTER*               Hero;
Script_Skill             MonsterSkill[MODEL_MONSTER_END];
extern CKanturuDirection KanturuDirection;
float                    g_fBoneSave[10][3][4];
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
static wchar_t g_chStar[10] = {10, 18, 37, 38, 51, 52, 58, 59, 66, 24};

int          EquipmentLevelSet  = 0;
bool         g_bAddDefense      = false;
int          g_iLimitAttackTime = 15;
static int   g_iOldPositionX    = 0;
static int   g_iOldPositionY    = 0;
static float g_fStopTime        = 0.f;

void RegisterBuff(eBuffState buff, OBJECT* o, const int bufftime = 0);
void UnRegisterBuff(eBuffState buff, OBJECT* o);

int GetFenrirType(CHARACTER* c)
{
    if (c->Helper.ExcellentFlags == 0x01)
        return FENRIR_TYPE_BLACK;
    else if (c->Helper.ExcellentFlags == 0x02)
        return FENRIR_TYPE_BLUE;
    else if (c->Helper.ExcellentFlags == 0x04)
        return FENRIR_TYPE_GOLD;

    return FENRIR_TYPE_RED;
}

void FallingMonster(CHARACTER* c, OBJECT* o)
{
    const float frameScale = FPS_ANIMATION_FACTOR;
    o->Gravity += Core::Time::ScaleLinearStep(2.5f, frameScale);
    o->Angle[0] -= Core::Time::ScaleLinearStep(4.0f, frameScale);
    o->m_bActionStart = true;
    o->Direction[1] += Core::Time::ScaleLinearStep(o->Direction[0], frameScale);

    if (o->Angle[0] <= -90.0f)
        o->Angle[0] = -90.0f;

    if (o->Gravity >= 150.0f)
        o->Gravity = 150.0f;

    o->Position[2] -= Core::Time::ScaleLinearStep(o->Gravity, frameScale);
}

BOOL PlayMonsterSoundGlobal(OBJECT* pObject);

BOOL PlayMonsterSound(OBJECT* pObject)
{
    if (PlayMonsterSoundGlobal(pObject))
    {
        return TRUE;
    }
    if (SEASON3B::GMNewTown::IsCurrentMap())
    {
        SEASON3B::GMNewTown::PlayMonsterSound(pObject);
        return TRUE;
    }
    if (SEASON3C::GMSwampOfQuiet::IsCurrentMap())
    {
        SEASON3C::GMSwampOfQuiet::PlayMonsterSound(pObject);
        return TRUE;
    }
    if (TheMapProcess().PlayMonsterSound(pObject) == true)
    {
        return TRUE;
    }
    return FALSE;
}

namespace
{
bool ShouldHoverWhileIdle(const CHARACTER& character)
{
    const auto& object = character.Object;
    const bool isTempleUniform = object.SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER ||
                                 object.SubType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER;
    const bool isWingedOutsideSafeZone = !isTempleUniform && !character.SafeZone && character.Wing.Type != -1;
    const int tileX = static_cast<int>(object.Position[0] / TERRAIN_SCALE);
    const int tileY = static_cast<int>(object.Position[1] / TERRAIN_SCALE);
    const int terrainIndex = TERRAIN_INDEX_REPEAT(tileX, tileY);
    const bool isFloatingWorld = SceneFlag == MAIN_SCENE &&
        (gMapManager.WorldActive == WD_7ATLANSE || gMapManager.InHellas() ||
         gMapManager.WorldActive == WD_67DOPPLEGANGER3) &&
        (TerrainWall[terrainIndex] & TW_SAFEZONE) != TW_SAFEZONE;
    return isWingedOutsideSafeZone || isFloatingWorld || character.MonsterIndex == MONSTER_ELF_SOLDIER;
}

void SetFenrirIdlePose(CHARACTER* character)
{
    const bool isRageFighter = gCharacterManager.GetBaseClass(character->Class) == CLASS_RAGEFIGHTER;
    const bool hasRightWeapon = character->Weapon[0].Type != -1;
    const bool hasLeftWeapon = character->Weapon[1].Type != -1;

    if (isRageFighter)
    {
        if (hasRightWeapon && hasLeftWeapon)
            SetAction(&character->Object, PLAYER_RAGE_FENRIR_STAND_TWO_SWORD);
        else if (hasRightWeapon)
            SetAction(&character->Object, PLAYER_RAGE_FENRIR_STAND_ONE_RIGHT);
        else if (hasLeftWeapon)
            SetAction(&character->Object, PLAYER_RAGE_FENRIR_STAND_ONE_LEFT);
        else
            SetAction(&character->Object, PLAYER_RAGE_FENRIR_STAND);
        return;
    }

    if (hasRightWeapon && hasLeftWeapon)
        SetAction(&character->Object, PLAYER_FENRIR_STAND_TWO_SWORD);
    else if (hasRightWeapon)
        SetAction(&character->Object, PLAYER_FENRIR_STAND_ONE_RIGHT);
    else if (hasLeftWeapon)
        SetAction(&character->Object, PLAYER_FENRIR_STAND_ONE_LEFT);
    else
        SetAction(&character->Object, PLAYER_FENRIR_STAND);
}

void SetGroundedClassIdlePose(CHARACTER* character, bool allowSummonerPose)
{
    const auto characterClass = gCharacterManager.GetBaseClass(character->Class);
    if (characterClass == CLASS_ELF)
        SetAction(&character->Object, PLAYER_STOP_FEMALE);
    else if (characterClass == CLASS_SUMMONER && allowSummonerPose)
        SetAction(&character->Object, PLAYER_STOP_SUMMONER);
    else if (characterClass == CLASS_RAGEFIGHTER)
        SetAction(&character->Object, PLAYER_STOP_RAGEFIGHTER);
    else
        SetAction(&character->Object, PLAYER_STOP_MALE);
}

void SetGroundedWeaponIdlePose(CHARACTER* character)
{
    auto* object = &character->Object;
    const int weaponType = character->Weapon[0].Type;
    if (weaponType >= MODEL_SWORD && weaponType < MODEL_MACE + MAX_ITEM_INDEX)
    {
        if (!ItemAttribute[weaponType - MODEL_ITEM].TwoHand)
            SetAction(object, PLAYER_STOP_SWORD);
        else if (weaponType == MODEL_DARK_REIGN_BLADE || weaponType == MODEL_RUNE_BLADE ||
                 weaponType == MODEL_EXPLOSION_BLADE || weaponType == MODEL_SWORD_DANCER)
            SetAction(object, PLAYER_STOP_TWO_HAND_SWORD_TWO);
        else
            SetAction(object, PLAYER_STOP_TWO_HAND_SWORD);
    }
    else if (weaponType == MODEL__SPEAR || weaponType == MODEL_DRAGON_LANCE)
    {
        SetAction(object, PLAYER_STOP_SPEAR);
    }
    else if (weaponType >= MODEL_SPEAR && weaponType < MODEL_SPEAR + MAX_ITEM_INDEX)
    {
        const bool twoHanded = ItemAttribute[weaponType - MODEL_ITEM].TwoHand;
        SetAction(object, twoHanded ? PLAYER_STOP_SCYTHE : PLAYER_STOP_SWORD);
    }
    else if (weaponType >= MODEL_MISTERY_STICK && weaponType <= MODEL_ETERNAL_WING_STICK)
    {
        SetAction(object, PLAYER_STOP_WAND);
    }
    else if (weaponType >= MODEL_STAFF && weaponType < MODEL_STAFF + MAX_ITEM_INDEX)
    {
        const bool twoHanded = ItemAttribute[weaponType - MODEL_ITEM].TwoHand;
        SetAction(object, twoHanded ? PLAYER_STOP_SCYTHE : PLAYER_STOP_SWORD);
    }
    else if (gCharacterManager.GetEquipedBowType(character) == BOWTYPE_BOW)
    {
        SetAction(object, PLAYER_STOP_BOW);
    }
    else if (gCharacterManager.GetEquipedBowType(character) == BOWTYPE_CROSSBOW)
    {
        SetAction(object, PLAYER_STOP_CROSSBOW);
    }
    else
    {
        constexpr bool kAllowSummonerWithVisibleWeapon = true;
        SetGroundedClassIdlePose(character, kAllowSummonerWithVisibleWeapon);
    }
}

void SetUnmountedIdlePose(CHARACTER* character)
{
    const bool isFlying = ShouldHoverWhileIdle(*character);
    auto& object = character->Object;

    if (g_isCharacterBuff(&object, eBuff_CrywolfHeroContracted))
    {
        if (object.CurrentAction != PLAYER_HEALING_FEMALE1)
        {
            SetAction(&object, PLAYER_HEALING_FEMALE1);
            SendRequestAction(object, AT_HEALING1);
        }
        return;
    }

    if (isFlying)
    {
        const bool hasCrossbow = gCharacterManager.GetEquipedBowType(character) == BOWTYPE_CROSSBOW;
        SetAction(&object, hasCrossbow ? PLAYER_STOP_FLY_CROSSBOW : PLAYER_STOP_FLY);
        return;
    }

    const bool hasNoWeapon = character->Weapon[0].Type == -1 && character->Weapon[1].Type == -1;
    if (hasNoWeapon || (character->SafeZone && !gMapManager.InBloodCastle()))
    {
        // The Chaos Castle transformation suppresses the usual idle summoner pose.
        const bool allowSummonerPose = gCharacterManager.GetBaseClass(character->Class) != CLASS_SUMMONER ||
                                       !gMapManager.InChaosCastle();
        SetGroundedClassIdlePose(character, allowSummonerPose);
    }
    else
    {
        SetGroundedWeaponIdlePose(character);
    }
}

void SetHumanIdlePose(CHARACTER* character)
{
    auto* object = &character->Object;
    const auto helperType = character->Helper.Type;
    if (helperType == MODEL_HORN_OF_FENRIR && !character->SafeZone)
        SetFenrirIdlePose(character);
    else if (helperType == MODEL_DARK_HORSE_ITEM && !character->SafeZone)
        SetAction(object, PLAYER_STOP_RIDE_HORSE);
    else if (character->SafeZone && character->m_PetInfo->m_dwPetType == PET_TYPE_DARK_SPIRIT &&
             !gMapManager.InChaosCastle())
        SetAction(object, PLAYER_DARKLORD_STAND);
    else if ((helperType == MODEL_HORN_OF_UNIRIA || helperType == MODEL_HORN_OF_DINORANT) && !character->SafeZone)
    {
        if (character->Weapon[0].Type == -1 && character->Weapon[1].Type == -1)
            SetAction(object, PLAYER_STOP_RIDE);
        else if (gCharacterManager.GetBaseClass(character->Class) == CLASS_RAGEFIGHTER)
            SetAction(object, PLAYER_RAGE_UNI_STOP_ONE_RIGHT);
        else
            SetAction(object, PLAYER_STOP_RIDE_WEAPON);
    }
    else
        SetUnmountedIdlePose(character);
}

void PlayIdleSound(CHARACTER& character)
{
    constexpr int kIdleSoundReferenceFrames = 16;
    if (!rand_fps_check(kIdleSoundReferenceFrames))
        return;

    auto& object = character.Object;
    const bool isSkeleton = object.SubType >= MODEL_SKELETON1 && object.SubType <= MODEL_SKELETON3;
    if (object.Type != MODEL_PLAYER || isSkeleton)
    {
        if (Models[object.Type].Sounds[0] == -1)
            return;

        constexpr int kAlternateMonsterSoundSubtype = 9;
        constexpr int kAlternateSoundOffset = 5;
        const int groupOffset = (object.SubType == kAlternateMonsterSoundSubtype) ? kAlternateSoundOffset : 0;
        const int sampleIndex = rand() % 2;
        const auto sample = static_cast<ESound>(SOUND_MONSTER + groupOffset + Models[object.Type].Sounds[sampleIndex]);
        PlayBuffer(sample, &object);
        return;
    }

    constexpr int kFenrirSoundReferenceFrames = 3;
    if (character.Helper.Type == MODEL_HORN_OF_FENRIR && rand_fps_check(kFenrirSoundReferenceFrames))
    {
        const auto sample = static_cast<ESound>(SOUND_FENRIR_IDLE_1 + rand() % 2);
        PlayBuffer(sample, &object);
    }
}
}

void SetPlayerStop(CHARACTER* character)
{
    character->Run = 0;

    auto& object = character->Object;
    if (object.Type == MODEL_PLAYER)
    {
        SetHumanIdlePose(character);
    }
    else
    {
        const int terrainIndex = TERRAIN_INDEX_REPEAT(character->PositionX, character->PositionY);
        if (object.Type == MODEL_BALI && (TerrainWall[terrainIndex] & TW_SAFEZONE) == TW_SAFEZONE)
            SetAction(&object, MONSTER01_APEAR);
        else
            SetAction(&object, MONSTER01_STOP1);
    }

    PlayIdleSound(*character);
}

namespace
{
void AdvanceCharacterRunRamp(CHARACTER* c)
{
    if (c->SafeZone)
    {
        c->Run = 0;
    }

    ITEM* pItemBoots  = &CharacterMachine->Equipment[EQUIPMENT_BOOTS];
    ITEM* pItemGloves = &CharacterMachine->Equipment[EQUIPMENT_GLOVES];

    if (c->MonsterIndex >= MONSTER_DOPPELGANGER_ELF && c->MonsterIndex <= MONSTER_DOPPELGANGER_SUM)
    {
        c->Run = 0;
    }
    else if (!c->SafeZone && c->Run < 40)
    {
        if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK ||
            gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD ||
            gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER ||
            ((gMapManager.WorldActive != WD_7ATLANSE && !gMapManager.InHellas() &&
              gMapManager.WorldActive != WD_67DOPPLEGANGER3) &&
             c->BodyPart[BODYPART_BOOTS].Type != -1 && c->BodyPart[BODYPART_BOOTS].Level >= 5) ||
            ((gMapManager.WorldActive == WD_7ATLANSE || gMapManager.InHellas() ||
              gMapManager.WorldActive == WD_67DOPPLEGANGER3) &&
             c->BodyPart[BODYPART_GLOVES].Type != -1 && c->BodyPart[BODYPART_GLOVES].Level >= 5) ||
            ((gMapManager.WorldActive != WD_7ATLANSE && !gMapManager.InHellas() &&
              gMapManager.WorldActive != WD_67DOPPLEGANGER3) &&
             c == Hero && pItemBoots->Type != -1 && pItemBoots->Level >= 5) ||
            ((gMapManager.WorldActive == WD_7ATLANSE || gMapManager.InHellas() ||
              gMapManager.WorldActive == WD_67DOPPLEGANGER3) &&
             c == Hero && pItemGloves->Type != -1 && pItemGloves->Level >= 5) ||
            c->Helper.Type == MODEL_HORN_OF_FENRIR || c->Object.SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER ||
            c->Object.SubType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER)
        {
            // RUN are the number of frames which are required until running gets active
            c->Run += FPS_ANIMATION_FACTOR;
        }
    }
}

void RefreshMovementClipSpeeds(CHARACTER* c, OBJECT* o)
{
    for (int i = PLAYER_WALK_MALE; i <= PLAYER_WALK_CROSSBOW; i++)
    {
        if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
            Models[MODEL_PLAYER].Actions[i].PlaySpeed = 0.32f;
        else
            Models[MODEL_PLAYER].Actions[i].PlaySpeed = 0.33f;

        if (g_isCharacterBuff(o, eDeBuff_Freeze))
        {
            Models[MODEL_PLAYER].Actions[i].PlaySpeed *= 0.5f;
        }
        else if (g_isCharacterBuff(o, eDeBuff_BlowOfDestruction))
        {
            Models[MODEL_PLAYER].Actions[i].PlaySpeed *= 0.33f;
        }
    }

    for (int i = PLAYER_RUN; i <= PLAYER_RUN_RIDE_WEAPON; i++)
    {
        if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
            Models[MODEL_PLAYER].Actions[i].PlaySpeed = 0.28f;
        else
            Models[MODEL_PLAYER].Actions[i].PlaySpeed = 0.34f;

        Models[MODEL_PLAYER].Actions[PLAYER_RAGE_UNI_RUN].PlaySpeed           = 0.34f;
        Models[MODEL_PLAYER].Actions[PLAYER_RAGE_UNI_RUN_ONE_RIGHT].PlaySpeed = 0.34f;

        if (g_isCharacterBuff(o, eDeBuff_Freeze))
        {
            Models[MODEL_PLAYER].Actions[i].PlaySpeed *= 0.5f;
        }
        else if (g_isCharacterBuff(o, eDeBuff_BlowOfDestruction))
        {
            Models[MODEL_PLAYER].Actions[i].PlaySpeed *= 0.33f;
        }
    }

    Models[MODEL_PLAYER].Actions[PLAYER_CHANGE_UP].PlaySpeed      = 0.049f;
    Models[MODEL_PLAYER].Actions[PLAYER_RUN_RIDE_HORSE].PlaySpeed = 0.33f;
    Models[MODEL_PLAYER].Actions[PLAYER_DARKLORD_WALK].PlaySpeed  = 0.33f;
    Models[MODEL_PLAYER].Actions[PLAYER_WALK_WAND].PlaySpeed      = 0.44f;
    Models[MODEL_PLAYER].Actions[PLAYER_RUN_WAND].PlaySpeed       = 0.76f;

    if (g_isCharacterBuff(o, eDeBuff_Freeze))
    {
        Models[MODEL_PLAYER].Actions[PLAYER_RUN_RIDE_HORSE].PlaySpeed *= 0.5f;
        Models[MODEL_PLAYER].Actions[PLAYER_DARKLORD_WALK].PlaySpeed *= 0.5f;
    }
    else if (g_isCharacterBuff(o, eDeBuff_BlowOfDestruction))
    {
        Models[MODEL_PLAYER].Actions[PLAYER_RUN_RIDE_HORSE].PlaySpeed *= 0.33f;
        Models[MODEL_PLAYER].Actions[PLAYER_DARKLORD_WALK].PlaySpeed *= 0.33f;
    }
}

void SetArmedWalkingPose(CHARACTER* c)
{
    if (c->Weapon[0].Type >= MODEL_SWORD && c->Weapon[0].Type < MODEL_MACE + MAX_ITEM_INDEX)
    {
        if (!ItemAttribute[c->Weapon[0].Type - MODEL_ITEM].TwoHand)
        {
            SetAction(&c->Object, PLAYER_WALK_SWORD);
        }
        else if (c->Weapon[0].Type == MODEL_DARK_REIGN_BLADE ||
                 c->Weapon[0].Type == MODEL_RUNE_BLADE ||
                 c->Weapon[0].Type == MODEL_EXPLOSION_BLADE ||
                 c->Weapon[0].Type == MODEL_SWORD_DANCER)
        {
            SetAction(&c->Object, PLAYER_WALK_TWO_HAND_SWORD_TWO);
        }
        else
        {
            SetAction(&c->Object, PLAYER_WALK_TWO_HAND_SWORD);
        }
    }
    else if (c->Weapon[0].Type >= MODEL_MISTERY_STICK &&
             c->Weapon[0].Type <= MODEL_ETERNAL_WING_STICK)
    {
        ::SetAction(&c->Object, PLAYER_WALK_WAND);
    }
    else if (c->Weapon[0].Type >= MODEL_STAFF && c->Weapon[0].Type < MODEL_STAFF + MAX_ITEM_INDEX)
    {
        if (!ItemAttribute[c->Weapon[0].Type - MODEL_ITEM].TwoHand)
            SetAction(&c->Object, PLAYER_WALK_SWORD);
        else
            SetAction(&c->Object, PLAYER_WALK_SCYTHE);
    }
    else if (c->Weapon[0].Type == MODEL__SPEAR || c->Weapon[0].Type == MODEL_DRAGON_LANCE)
        SetAction(&c->Object, PLAYER_WALK_SPEAR);
    else if (c->Weapon[0].Type >= MODEL_SPEAR && c->Weapon[0].Type < MODEL_SPEAR + MAX_ITEM_INDEX)
        SetAction(&c->Object, PLAYER_WALK_SCYTHE);

    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_BOW)
    {
        SetAction(&c->Object, PLAYER_WALK_BOW);
    }
    // 석궁
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_CROSSBOW)
    {
        SetAction(&c->Object, PLAYER_WALK_CROSSBOW);
    }
    else
    {
        if (!gCharacterManager.IsFemale(c->Class))
            SetAction(&c->Object, PLAYER_WALK_MALE);
        else
            SetAction(&c->Object, PLAYER_WALK_FEMALE);
    }
}

void SetArmedRunningPose(CHARACTER* c)
{
    if (c->Weapon[0].Type >= MODEL_SWORD && c->Weapon[0].Type < MODEL_MACE + MAX_ITEM_INDEX)
    {
        if (c->Weapon[1].Type >= MODEL_SWORD && c->Weapon[1].Type < MODEL_MACE + MAX_ITEM_INDEX)
        {
            if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
            {
                SetAction(&c->Object, PLAYER_RUN);
            }
            else
                SetAction(&c->Object, PLAYER_RUN_TWO_SWORD);
        }
        else if (!ItemAttribute[c->Weapon[0].Type - MODEL_ITEM].TwoHand)
        {
            SetAction(&c->Object, PLAYER_RUN_SWORD);
        }
        else if (c->Weapon[0].Type == MODEL_DARK_REIGN_BLADE ||
                 c->Weapon[0].Type == MODEL_RUNE_BLADE ||
                 c->Weapon[0].Type == MODEL_EXPLOSION_BLADE ||
                 c->Weapon[0].Type == MODEL_SWORD_DANCER)
        {
            SetAction(&c->Object, PLAYER_RUN_TWO_HAND_SWORD_TWO);
        }
        else
        {
            SetAction(&c->Object, PLAYER_RUN_TWO_HAND_SWORD);
        }
    }
    else if (c->Weapon[0].Type >= MODEL_MISTERY_STICK &&
             c->Weapon[0].Type <= MODEL_ETERNAL_WING_STICK)
    {
        ::SetAction(&c->Object, PLAYER_RUN_WAND);
    }
    else if (c->Weapon[0].Type >= MODEL_STAFF && c->Weapon[0].Type < MODEL_STAFF + MAX_ITEM_INDEX)
    {
        if (!ItemAttribute[c->Weapon[0].Type - MODEL_ITEM].TwoHand)
            SetAction(&c->Object, PLAYER_RUN_SWORD);
        else
            SetAction(&c->Object, PLAYER_RUN_SPEAR);
    }
    else if (c->Weapon[0].Type >= MODEL_SPEAR && c->Weapon[0].Type < MODEL_SPEAR + MAX_ITEM_INDEX)
    {
        SetAction(&c->Object, PLAYER_RUN_SPEAR);
    }
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_BOW)
    {
        SetAction(&c->Object, PLAYER_RUN_BOW);
    }
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_CROSSBOW)
    {
        SetAction(&c->Object, PLAYER_RUN_CROSSBOW);
    }
    else
    {
        SetAction(&c->Object, PLAYER_RUN);
    }
}

void SetUnarmedGroundMovement(CHARACTER* character)
{
    auto* object = &character->Object;
    if (character->Run >= 40)
    {
        SetAction(object, PLAYER_RUN);
        return;
    }
    if (!gCharacterManager.IsFemale(character->Class) ||
        (gCharacterManager.GetBaseClass(character->Class) == CLASS_SUMMONER && gMapManager.InChaosCastle()))
    {
        SetAction(object, PLAYER_WALK_MALE);
        return;
    }
    SetAction(object, PLAYER_WALK_FEMALE);
}

void SetUnmountedMovementPose(CHARACTER* character)
{
    auto* object = &character->Object;
    const bool cursedTempleUniform = object->SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER ||
                                    object->SubType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER;
    if (!cursedTempleUniform && !character->SafeZone && character->Wing.Type != -1)
    {
        const bool crossbow = gCharacterManager.GetEquipedBowType(character) == BOWTYPE_CROSSBOW;
        SetAction(object, crossbow ? PLAYER_FLY_CROSSBOW : PLAYER_FLY);
        return;
    }

    if (!character->SafeZone && (gMapManager.WorldActive == WD_7ATLANSE || gMapManager.InHellas() ||
                                 gMapManager.WorldActive == WD_67DOPPLEGANGER3))
    {
        SetAction(object, character->Run >= 40 ? PLAYER_RUN_SWIM : PLAYER_WALK_SWIM);
        return;
    }

    const bool unarmed = character->Weapon[0].Type == -1 && character->Weapon[1].Type == -1;
    if (unarmed || (character->SafeZone && !gMapManager.InBloodCastle()))
        SetUnarmedGroundMovement(character);
    else if (character->Run < 40)
        SetArmedWalkingPose(character);
    else
        SetArmedRunningPose(character);
}

void SetSmallMountMovementPose(CHARACTER* character)
{
    const bool noWeapons = character->Weapon[0].Type == -1 && character->Weapon[1].Type == -1;
    const bool rageFighter = gCharacterManager.GetBaseClass(character->Class) == CLASS_RAGEFIGHTER;
    if (rageFighter)
        SetAction(&character->Object, noWeapons ? PLAYER_RAGE_UNI_RUN : PLAYER_RAGE_UNI_RUN_ONE_RIGHT);
    else
        SetAction(&character->Object, noWeapons ? PLAYER_RUN_RIDE : PLAYER_RUN_RIDE_WEAPON);
}

void SetAvatarMovementPose(CHARACTER* character)
{
    auto* object = &character->Object;
    const int mount = character->Helper.Type;
    if (mount == MODEL_HORN_OF_FENRIR && !character->SafeZone)
    {
        if (character->Run < FENRIR_RUN_DELAY)
            SetAction_Fenrir_Walk(character, object);
        else
            SetAction_Fenrir_Run(character, object);
    }
    else if (mount == MODEL_DARK_HORSE_ITEM && !character->SafeZone)
        SetAction(object, PLAYER_RUN_RIDE_HORSE);
    else if (character->SafeZone && character->m_PetInfo->m_dwPetType == PET_TYPE_DARK_SPIRIT)
        SetAction(object, PLAYER_DARKLORD_WALK);
    else if (mount == MODEL_HORN_OF_UNIRIA && !character->SafeZone)
        SetSmallMountMovementPose(character);
    else if (mount == MODEL_HORN_OF_DINORANT && !character->SafeZone)
    {
        // Those maps suppress Dinorant flight animations to avoid pose flicker.
        if (gMapManager.WorldActive != WD_8TARKAN && gMapManager.WorldActive != WD_10HEAVEN &&
            !g_Direction.m_CKanturu.IsMayaScene())
            SetSmallMountMovementPose(character);
    }
    else
        SetUnmountedMovementPose(character);
}

void PlayCharacterMovementSound(CHARACTER* c, OBJECT* o)
{
    PlayMonsterSound(o);
    if (o->Type == MODEL_BALROG)
        PlayBuffer(SOUND_BONE2, o);
    else if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD && c->Helper.Type == MODEL_DARK_HORSE_ITEM &&
             !c->SafeZone)
    {
        PlayBuffer(static_cast<ESound>(SOUND_RUN_DARK_HORSE_1 + rand() % 3), o);
    }
    else if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone &&
             (c->Object.CurrentAction >= PLAYER_FENRIR_RUN &&
              c->Object.CurrentAction <= PLAYER_FENRIR_RUN_ONE_LEFT_ELF))
    {
        PlayBuffer(static_cast<ESound>(SOUND_FENRIR_RUN_1 + rand() % 3), o);
    }
    else if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone &&
             (c->Object.CurrentAction >= PLAYER_FENRIR_WALK && c->Object.CurrentAction <= PLAYER_FENRIR_WALK_ONE_LEFT))
    {
        PlayBuffer(static_cast<ESound>(SOUND_FENRIR_RUN_1 + rand() % 2), o);
    }
    else if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone &&
             (c->Object.CurrentAction >= PLAYER_RAGE_FENRIR_RUN &&
              c->Object.CurrentAction <= PLAYER_RAGE_FENRIR_RUN_ONE_LEFT))
    {
        PlayBuffer(static_cast<ESound>(SOUND_FENRIR_RUN_1 + rand() % 3), o);
    }
    else if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone &&
             (c->Object.CurrentAction >= PLAYER_RAGE_FENRIR_WALK &&
              c->Object.CurrentAction <= PLAYER_RAGE_FENRIR_WALK_TWO_SWORD))
    {
        PlayBuffer(static_cast<ESound>(SOUND_FENRIR_RUN_1 + rand() % 2), o);
    }
    else if ((c == Hero && rand_fps_check(64)) || (c != Hero && rand_fps_check(16)))
    {
        if (o->Type != MODEL_PLAYER || (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3))
        {
            if (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3)
                PlayBuffer(SOUND_BONE1, o);
            if (Models[o->Type].Sounds[0] != -1)
            {
                int offset = 0;
                if (o->SubType == 9)
                {
                    offset = 5;
                }
                PlayBuffer(static_cast<ESound>(SOUND_MONSTER + offset + Models[o->Type].Sounds[rand() % 2]), o);
            }
        }
    }
}

}

void SetPlayerWalk(CHARACTER* character)
{
    AdvanceCharacterRunRamp(character);
    auto* object = &character->Object;
    if (object->Type == MODEL_PLAYER)
    {
        RefreshMovementClipSpeeds(character, object);
        SetAvatarMovementPose(character);
    }
    else
        SetAction(object, MONSTER01_WALK);

    PlayCharacterMovementSound(character, object);
}

extern int CurrentSkill;
int AttackHand = 0;

#define RGZ_FIX_ATTACK_SPEED

namespace
{
enum class ActionSpeedFactor
{
    Fixed,
    Attack,
    PrimaryMagic,
    SecondaryMagic,
    RageAttack
};

struct ActionSpeedRule
{
    int firstAction;
    int lastAction;
    float baseFramesPerTick;
    ActionSpeedFactor factor;
};

constexpr ActionSpeedRule ActionSpeed(int action, float baseFramesPerTick, ActionSpeedFactor factor)
{
    return {action, action, baseFramesPerTick, factor};
}

constexpr ActionSpeedRule ActionSpeedRange(int first, int last, float baseFramesPerTick, ActionSpeedFactor factor)
{
    return {first, last, baseFramesPerTick, factor};
}

// Preserve write precedence: later entries specialize the default weapon ranges.
constexpr ActionSpeedRule kPlayerActionSpeedRules[] = {
    ActionSpeed(PLAYER_ATTACK_FIST, 0.6f, ActionSpeedFactor::Attack),
    ActionSpeedRange(PLAYER_ATTACK_SWORD_RIGHT1, PLAYER_ATTACK_RIDE_CROSSBOW, 0.25f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_SKILL_SWORD1, 0.30f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_SKILL_SWORD2, 0.30f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_SKILL_SWORD3, 0.27f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_SKILL_SWORD4, 0.30f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_SKILL_SWORD5, 0.24f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_SKILL_WHEEL, 0.24f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_DEATHSTAB, 0.25f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_SKILL_SPEAR, 0.30f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_SKILL_RIDER, 0.3f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_SKILL_RIDER_FLY, 0.3f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_TWO_HAND_SWORD_TWO, 0.25f, ActionSpeedFactor::Attack),
    ActionSpeedRange(PLAYER_ATTACK_BOW, PLAYER_ATTACK_FLY_CROSSBOW, 0.30f, ActionSpeedFactor::Attack),
    ActionSpeedRange(PLAYER_ATTACK_RIDE_BOW, PLAYER_ATTACK_RIDE_CROSSBOW, 0.30f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_SKILL_ELF1, 0.25f, ActionSpeedFactor::PrimaryMagic),
    ActionSpeedRange(PLAYER_SKILL_HAND1, PLAYER_SKILL_WEAPON2, 0.29f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_TELEPORT, 0.30f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_FLASH, 0.40f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_INFERNO, 0.60f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_HELL, 0.50f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_RIDE_SKILL, 0.30f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_HELL_BEGIN, 0.50f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_ATTACK_STRIKE, 0.25f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_RIDE_STRIKE, 0.2f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_RIDE_HORSE_SWORD, 0.25f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_RIDE_ATTACK_FLASH, 0.40f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_ATTACK_RIDE_ATTACK_MAGIC, 0.3f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_FENRIR_ATTACK, 0.25f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE, 0.2f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_FENRIR_ATTACK_DARKLORD_SWORD, 0.25f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_FENRIR_ATTACK_DARKLORD_FLASH, 0.40f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_FENRIR_ATTACK_TWO_SWORD, 0.25f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_FENRIR_ATTACK_MAGIC, 0.37f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_FENRIR_ATTACK_CROSSBOW, 0.30f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_FENRIR_ATTACK_SPEAR, 0.25f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_FENRIR_ATTACK_ONE_SWORD, 0.25f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_FENRIR_ATTACK_BOW, 0.30f, ActionSpeedFactor::Attack),
    ActionSpeedRange(PLAYER_ATTACK_BOW_UP, PLAYER_ATTACK_RIDE_CROSSBOW_UP, 0.30f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_ONE_FLASH, 0.4f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_RUSH, 0.3f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_ATTACK_DEATH_CANNON, 0.2f, ActionSpeedFactor::Attack),
    ActionSpeed(PLAYER_SKILL_SLEEP, 0.3f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_SLEEP_UNI, 0.3f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_SLEEP_DINO, 0.3f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_SLEEP_FENRIR, 0.3f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_LIGHTNING_ORB, 0.4f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_LIGHTNING_ORB_UNI, 0.25f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_LIGHTNING_ORB_DINO, 0.25f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_LIGHTNING_ORB_FENRIR, 0.25f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_CHAIN_LIGHTNING, 0.25f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_CHAIN_LIGHTNING_UNI, 0.15f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_CHAIN_LIGHTNING_DINO, 0.15f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_CHAIN_LIGHTNING_FENRIR, 0.15f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_DRAIN_LIFE, 0.25f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_DRAIN_LIFE_UNI, 0.25f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_DRAIN_LIFE_DINO, 0.25f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_DRAIN_LIFE_FENRIR, 0.25f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_GIGANTICSTORM, 0.55f, ActionSpeedFactor::PrimaryMagic),
    ActionSpeed(PLAYER_SKILL_FLAMESTRIKE, 0.69f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_LIGHTNING_SHOCK, 0.35f, ActionSpeedFactor::SecondaryMagic),
    ActionSpeed(PLAYER_SKILL_SUMMON, 0.25f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_SKILL_SUMMON_UNI, 0.25f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_SKILL_SUMMON_DINO, 0.25f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_SKILL_SUMMON_FENRIR, 0.25f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_SKILL_BLOW_OF_DESTRUCTION, 0.3f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_RECOVER_SKILL, 0.33f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_SKILL_SWELL_OF_MP, 0.2f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_ATTACK_SKILL_FURY_STRIKE, 0.38f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_SKILL_VITALITY, 0.34f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_SKILL_HELL_START, 0.30f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_ATTACK_TELEPORT, 0.28f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_ATTACK_RIDE_TELEPORT, 0.3f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_ATTACK_DARKHORSE, 0.3f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_FENRIR_ATTACK_DARKLORD_TELEPORT, 0.3f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_ATTACK_REMOVAL, 0.28f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_SKILL_THRUST, 0.4f, ActionSpeedFactor::RageAttack),
    ActionSpeed(PLAYER_SKILL_STAMP, 0.4f, ActionSpeedFactor::RageAttack),
    ActionSpeed(PLAYER_SKILL_GIANTSWING, 0.4f, ActionSpeedFactor::RageAttack),
    ActionSpeed(PLAYER_SKILL_DARKSIDE_READY, 0.3f, ActionSpeedFactor::RageAttack),
    ActionSpeed(PLAYER_SKILL_DARKSIDE_ATTACK, 0.3f, ActionSpeedFactor::RageAttack),
    ActionSpeed(PLAYER_SKILL_DRAGONKICK, 0.4f, ActionSpeedFactor::RageAttack),
    ActionSpeed(PLAYER_SKILL_DRAGONLORE, 0.3f, ActionSpeedFactor::RageAttack),
    ActionSpeed(PLAYER_SKILL_ATT_UP_OURFORCES, 0.35f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_SKILL_HP_UP_OURFORCES, 0.35f, ActionSpeedFactor::Fixed),
    ActionSpeed(PLAYER_RAGE_FENRIR_ATTACK_RIGHT, 0.25f, ActionSpeedFactor::RageAttack),
};

struct AnimationSpeedBand
{
    int firstAttribute;
    int lastAttribute;
    float factorPerAttribute;
};

#ifdef RGZ_FIX_ATTACK_SPEED
constexpr AnimationSpeedBand kPrimarySpeedBands[] = {
    {509, 549, 0.0026000f},
    {550, 750, 0.0017000f},
};

constexpr AnimationSpeedBand kSecondaryMagicSpeedBands[] = {
    {455, 479, 0.0024700f},
    {605, 636, 0.0019000f},
    {637, 668, 0.0018000f},
    {669, 688, 0.0017000f},
    {855, 1040, 0.0016300f},
    {1041, 1104, 0.0015500f},
    {1301, 1500, 0.0017500f},
    {1501, 1524, 0.0015000f},
    {1525, 1800, 0.0014500f},
    {1801, 1999, 0.0013000f},
    {2000, 2167, 0.0012500f},
    {2168, 2354, 0.0011500f},
    {2855, 3011, 0.0009000f},
    {3011, std::numeric_limits<int>::max(), 0.0008100f},
};

float GetAnimationSpeedBonus(int attribute, std::span<const AnimationSpeedBand> bands, float fallback)
{
    for (const auto& band : bands)
    {
        if (attribute >= band.firstAttribute && attribute <= band.lastAttribute)
            return static_cast<float>(attribute) * band.factorPerAttribute;
    }
    return static_cast<float>(attribute) * fallback;
}
#endif

struct PlayerAnimationBonuses
{
    float attack;
    float primaryMagic;
    float secondaryMagic;
    float rageAttack;
};

float ResolveAnimationSpeed(const ActionSpeedRule& rule, const PlayerAnimationBonuses& bonuses)
{
    switch (rule.factor)
    {
        case ActionSpeedFactor::Fixed:
            return rule.baseFramesPerTick;
        case ActionSpeedFactor::Attack:
            return rule.baseFramesPerTick + bonuses.attack;
        case ActionSpeedFactor::PrimaryMagic:
            return rule.baseFramesPerTick + bonuses.primaryMagic;
        case ActionSpeedFactor::SecondaryMagic:
            return rule.baseFramesPerTick + bonuses.secondaryMagic;
        case ActionSpeedFactor::RageAttack:
            return rule.baseFramesPerTick + bonuses.rageAttack;
    }
    return rule.baseFramesPerTick;
}

template<std::size_t Index>
void ApplyActionSpeedRule(BMD& playerModel, const PlayerAnimationBonuses& bonuses)
{
    constexpr auto rule = kPlayerActionSpeedRules[Index];
    const float playSpeed = ResolveAnimationSpeed(rule, bonuses);
    for (int action = rule.firstAction; action <= rule.lastAction; ++action)
        playerModel.Actions[action].PlaySpeed = playSpeed;
}

template<std::size_t... Indices>
void ApplyActionSpeedRules(BMD& playerModel, const PlayerAnimationBonuses& bonuses, std::index_sequence<Indices...>)
{
    // Specialize static rules so the attack hot path does not interpret the table.
    (ApplyActionSpeedRule<Indices>(playerModel, bonuses), ...);
}
}

void SetAttackSpeed()
{
    constexpr float kDefaultPrimarySpeed = 0.004f;
    constexpr float kDefaultSecondaryOrRageSpeed = 0.002f;
    const int attack = CharacterAttribute->AttackSpeed;
    const int magic = CharacterAttribute->MagicSpeed;
    PlayerAnimationBonuses bonuses{};
#ifndef RGZ_FIX_ATTACK_SPEED
    bonuses.attack = attack * kDefaultPrimarySpeed;
    bonuses.primaryMagic = magic * kDefaultPrimarySpeed;
    bonuses.secondaryMagic = magic * kDefaultSecondaryOrRageSpeed;
#else
    bonuses.attack = GetAnimationSpeedBonus(attack, kPrimarySpeedBands, kDefaultPrimarySpeed);
    bonuses.primaryMagic = GetAnimationSpeedBonus(magic, kPrimarySpeedBands, kDefaultPrimarySpeed);
    bonuses.secondaryMagic = GetAnimationSpeedBonus(magic, kSecondaryMagicSpeedBands, kDefaultSecondaryOrRageSpeed);
#endif
    bonuses.rageAttack = attack * kDefaultSecondaryOrRageSpeed;

    using PlayerActionRules = std::make_index_sequence<std::size(kPlayerActionSpeedRules)>;
    ApplyActionSpeedRules(Models[MODEL_PLAYER], bonuses, PlayerActionRules{});
}

void SetPlayerHighBowAttack(CHARACTER* c)
{
    OBJECT* o = &c->Object;
    if (o->Type == MODEL_PLAYER)
    {
        SetAttackSpeed();
        if ((c->Helper.Type == MODEL_HORN_OF_UNIRIA || c->Helper.Type == MODEL_HORN_OF_DINORANT) && !c->SafeZone)
        {
            if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_BOW)
            {
                SetAction(&c->Object, PLAYER_ATTACK_RIDE_BOW_UP);
            }
            // 석궁
            else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_CROSSBOW)
            {
                SetAction(&c->Object, PLAYER_ATTACK_RIDE_CROSSBOW_UP);
            }
        }
        else
        {
            if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_BOW)
            {
                if (c->Wing.Type != -1)
                    SetAction(&c->Object, PLAYER_ATTACK_FLY_BOW_UP);
                else
                    SetAction(&c->Object, PLAYER_ATTACK_BOW_UP);
            }
            else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_CROSSBOW)
            {
                if (c->Wing.Type != -1)
                    SetAction(&c->Object, PLAYER_ATTACK_FLY_CROSSBOW_UP);
                else
                    SetAction(&c->Object, PLAYER_ATTACK_CROSSBOW_UP);
            }
        }
    }
    c->SwordCount++;
}

namespace
{
void SetMapMonsterAttackPose(CHARACTER* c, OBJECT* o)
{
    bool Success = true;

    if (SetCurrentAction_HellasMonster(c, o) == true)
        Success = false;
    if (battleCastle::SetCurrentAction_BattleCastleMonster(c, o) == true)
        Success = false;
    if (M31HuntingGround::SetCurrentActionHuntingGroundMonster(c, o) == true)
        Success = false;
    if (M33Aida::SetCurrentActionAidaMonster(c, o) == true)
        Success = false;
    if (M34CryWolf1st::SetCurrentActionCrywolfMonster(c, o) == true)
        Success = false;
    if (M37Kanturu1st::SetCurrentActionKanturu1stMonster(c, o) == true)
        Success = false;
    if (M38Kanturu2nd::Set_CurrentAction_Kanturu2nd_Monster(c, o) == true)
        Success = false;
    if (M39Kanturu3rd::SetCurrentActionKanturu3rdMonster(c, o) == true)
        Success = false;
    if (SEASON3A::CGM3rdChangeUp::Instance().SetCurrentActionBalgasBarrackMonster(c, o))
        Success = false;
    if (g_CursedTemple->SetCurrentActionMonster(c, o) == true)
        Success = false;
    if (SEASON3B::GMNewTown::SetCurrentActionMonster(c, o) == true)
        Success = false;
    if (SEASON3C::GMSwampOfQuiet::SetCurrentActionMonster(c, o) == true)
        Success = false;

    if (TheMapProcess().SetCurrentActionMonster(c, o) == true)
        Success = false;

    if (Success)
    {
        if (c->SwordCount % 3 == 0)
            SetAction(&c->Object, MONSTER01_ATTACK1);
        else
            SetAction(&c->Object, MONSTER01_ATTACK2);
        c->SwordCount++;
    }
}

void SetNonPlayerBasicAttack(CHARACTER* c, OBJECT* o)
{
    constexpr int kSawTrapModel = 39;
    constexpr int kIronStickTrapModel = 40;
    constexpr int kFlameTrapModel = 51;
    if (o->Type == kSawTrapModel)
    {
        CreateEffect(MODEL_SAW, o->Position, o->Angle, o->Light);
        PlayBuffer(SOUND_TRAP01, o);
    }
    else if (o->Type == kIronStickTrapModel)
    {
        SetAction(&c->Object, 1);
        PlayBuffer(SOUND_TRAP01, o);
    }
    else if (o->Type == kFlameTrapModel)
    {
        CreateEffect(BITMAP_FIRE + 1, o->Position, o->Angle, o->Light);
        PlayBuffer(SOUND_FLAME);
    }
    else
    {
        if (o->Type == MODEL_BALI)
        {
            int Action = rand() % 8;
            if (Action > 2)
                SetAction(&c->Object, MONSTER01_ATTACK1 + rand() % 2);
            else if (Action > 0)
                SetAction(&c->Object, MONSTER01_ATTACK3);
            else
                SetAction(&c->Object, MONSTER01_ATTACK4);
        }
        else
        {
            SetMapMonsterAttackPose(c, o);
        }
    }
}

void PlayBasicAttackSound(CHARACTER* c, OBJECT* o)
{
    if (gMapManager.WorldActive == WD_73NEW_LOGIN_SCENE || c->Object.AnimationFrame != 0.f)
        return;
    PlayMonsterSound(o);

    if (o->Type != MODEL_PLAYER || (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3))
    {
        if (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3)
            PlayBuffer(static_cast<ESound>(SOUND_BRANDISH_SWORD01 + rand() % 2), o);
        if (Models[o->Type].Sounds[2] != -1)
        {
            int offset = 0;
            if (o->SubType == 9)
            {
                offset = 5;
            }
            PlayBuffer(static_cast<ESound>(SOUND_MONSTER + offset + Models[o->Type].Sounds[2 + rand() % 2]), o);
        }
    }
    else
    {
        if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_BOW)
        {
            PlayBuffer(SOUND_BOW01, o);
        }
        else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_CROSSBOW)
        {
            PlayBuffer(SOUND_CROSSBOW01, o);
        }
        else if (c->Weapon[0].Type >= MODEL_BLUEWING_CROSSBOW && c->Weapon[0].Type < MODEL_ARROWS)
            PlayBuffer(SOUND_MAGIC, o);
        else if (c->Weapon[0].Type == MODEL_LIGHT_SABER || c->Weapon[0].Type == MODEL_SPEAR)
            PlayBuffer(SOUND_BRANDISH_SWORD03, o);
        else if (c->Weapon[0].Type != -1 || c->Weapon[1].Type != -1)
            PlayBuffer(static_cast<ESound>(SOUND_BRANDISH_SWORD01 + rand() % 2), o);
    }
}

// BEGIN BASIC ATTACK POSES
void SetFenrirBasicAttackPose(CHARACTER* c)
{
    if (c->Weapon[0].Type >= MODEL_SPEAR && c->Weapon[0].Type < MODEL_DOUBLE_POLEAXE)
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_SPEAR);
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_BOW)
    {
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_BOW);
    }
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_CROSSBOW)
    {
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_CROSSBOW);  //석궁공격
    }
    else
    {
        if (c->Weapon[0].Type != -1 && c->Weapon[1].Type != -1)
            SetAction(&c->Object, PLAYER_FENRIR_ATTACK_TWO_SWORD);
        else if (c->Weapon[0].Type != -1 && c->Weapon[1].Type == -1)
            SetAction(&c->Object, PLAYER_FENRIR_ATTACK_ONE_SWORD);
        else if (c->Weapon[0].Type == -1 && c->Weapon[1].Type != -1 &&
                 (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER))
            SetAction(&c->Object, PLAYER_RAGE_FENRIR_ATTACK_RIGHT);
        else if (c->Weapon[0].Type == -1 && c->Weapon[1].Type != -1)
            SetAction(&c->Object, PLAYER_FENRIR_ATTACK_ONE_SWORD);
        else
            SetAction(&c->Object, PLAYER_FENRIR_ATTACK);
    }

    if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD)
    {
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_DARKLORD_SWORD);
    }
}

void SetSmallMountBasicAttackPose(CHARACTER* c)
{
    if (c->Weapon[0].Type >= MODEL_SPEAR && c->Weapon[0].Type < MODEL_DOUBLE_POLEAXE)
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_SPEAR);
    else if (c->Weapon[0].Type >= MODEL_DOUBLE_POLEAXE && c->Weapon[0].Type < MODEL_SPEAR + MAX_ITEM_INDEX)
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_SCYTHE);
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_BOW)
    {
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_BOW);
    }
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_CROSSBOW)
    {
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_CROSSBOW);
    }
    else
    {
        if (c->Weapon[0].Type == -1)
        {
            if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
                SetAction(&c->Object, PLAYER_RAGE_UNI_ATTACK);
            else
                SetAction(&c->Object, PLAYER_ATTACK_RIDE_SWORD);
        }
        else
        {
            if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
            {
                if (!ItemAttribute[c->Weapon[0].Type - MODEL_ITEM].TwoHand)
                    SetAction(&c->Object, PLAYER_RAGE_UNI_ATTACK);
                else
                    SetAction(&c->Object, PLAYER_RAGE_UNI_ATTACK_ONE_RIGHT);
            }
            else
            {
                if (!ItemAttribute[c->Weapon[0].Type - MODEL_ITEM].TwoHand)
                    SetAction(&c->Object, PLAYER_ATTACK_RIDE_SWORD);
                else
                    SetAction(&c->Object, PLAYER_ATTACK_RIDE_TWO_HAND_SWORD);
            }
        }
    }
}

void SetGroundSwordAttackPose(CHARACTER* c)
{
    if (!ItemAttribute[c->Weapon[0].Type - MODEL_ITEM].TwoHand)
    {
        if (c->Weapon[1].Type >= MODEL_SWORD && c->Weapon[1].Type < MODEL_MACE + MAX_ITEM_INDEX)
        {
            switch (c->SwordCount % 4)
            {
                case 0:
                    SetAction(&c->Object, PLAYER_ATTACK_SWORD_RIGHT1);
                    break;
                case 1:
                    SetAction(&c->Object, PLAYER_ATTACK_SWORD_LEFT1);
                    break;
                case 2:
                    SetAction(&c->Object, PLAYER_ATTACK_SWORD_RIGHT1 + 1);
                    break;
                case 3:
                    SetAction(&c->Object, PLAYER_ATTACK_SWORD_LEFT1 + 1);
                    break;
            }
        }
        else
            SetAction(&c->Object, PLAYER_ATTACK_SWORD_RIGHT1 + c->SwordCount % 2);
    }
    else if (c->Weapon[0].Type == MODEL_DARK_REIGN_BLADE || c->Weapon[0].Type == MODEL_RUNE_BLADE ||
             c->Weapon[0].Type == MODEL_EXPLOSION_BLADE || c->Weapon[0].Type == MODEL_SWORD_DANCER)
    {
        SetAction(&c->Object, PLAYER_ATTACK_TWO_HAND_SWORD_TWO);
    }
    else
    {
        SetAction(&c->Object, PLAYER_ATTACK_TWO_HAND_SWORD1 + c->SwordCount % 3);
    }
}

void SetGroundBasicAttackPose(CHARACTER* c)
{
    if (c->Weapon[0].Type == -1 && c->Weapon[1].Type == -1)
    {
        SetAction(&c->Object, PLAYER_ATTACK_FIST);
    }
    else
    {
        if (c->Weapon[0].Type >= MODEL_SWORD && c->Weapon[0].Type < MODEL_MACE + MAX_ITEM_INDEX)
        {
            SetGroundSwordAttackPose(c);
        }
        else if (c->Weapon[1].Type >= MODEL_SWORD && c->Weapon[1].Type < MODEL_MACE + MAX_ITEM_INDEX)
        {
            SetAction(&c->Object, PLAYER_ATTACK_SWORD_LEFT1 + rand() % 2);
        }
        else if (c->Weapon[0].Type >= MODEL_STAFF && c->Weapon[0].Type < MODEL_STAFF + MAX_ITEM_INDEX)
        {
            if (!ItemAttribute[c->Weapon[0].Type - MODEL_ITEM].TwoHand)
                SetAction(&c->Object, PLAYER_ATTACK_SWORD_RIGHT1 + rand() % 2);
            else
                SetAction(&c->Object, PLAYER_SKILL_WEAPON1 + rand() % 2);
        }
        else if (c->Weapon[0].Type == MODEL__SPEAR || c->Weapon[0].Type == MODEL_DRAGON_LANCE)
            SetAction(&c->Object, PLAYER_ATTACK_SPEAR1);
        else if (c->Weapon[0].Type >= MODEL_SPEAR && c->Weapon[0].Type < MODEL_SPEAR + MAX_ITEM_INDEX)
            SetAction(&c->Object, PLAYER_ATTACK_SCYTHE1 + c->SwordCount % 3);
        else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_BOW)
        {
            if (c->Wing.Type != -1)
                SetAction(&c->Object, PLAYER_ATTACK_FLY_BOW);
            else
                SetAction(&c->Object, PLAYER_ATTACK_BOW);
        }
        else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_CROSSBOW)
        {
            if (c->Wing.Type != -1)
                SetAction(&c->Object, PLAYER_ATTACK_FLY_CROSSBOW);
            else
                SetAction(&c->Object, PLAYER_ATTACK_CROSSBOW);
        }
        else
            SetAction(&c->Object, PLAYER_ATTACK_FIST);
    }
}

void SetAvatarBasicAttackPose(CHARACTER* c)
{
    SetAttackSpeed();
    const int mountType = c->Helper.Type;

    if (mountType == MODEL_HORN_OF_FENRIR && !c->SafeZone)
        SetFenrirBasicAttackPose(c);
    else if (mountType == MODEL_DARK_HORSE_ITEM && !c->SafeZone)
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_HORSE_SWORD);
    else if ((mountType == MODEL_HORN_OF_UNIRIA || mountType == MODEL_HORN_OF_DINORANT) && !c->SafeZone)
        SetSmallMountBasicAttackPose(c);
    else
        SetGroundBasicAttackPose(c);
}
// END BASIC ATTACK POSES
}

void SetPlayerAttack(CHARACTER* c)
{
    auto* object = &c->Object;
    if (object->Type == MODEL_PLAYER)
        SetAvatarBasicAttackPose(c);
    else
        SetNonPlayerBasicAttack(c, object);

    PlayBasicAttackSound(c, object);
    ++c->SwordCount;
}

void SetPlayerMagic(CHARACTER* c)
{
    OBJECT* o = &c->Object;
    if (o->Type == MODEL_PLAYER)
    {
        SetAttackSpeed();
        if ((c->Helper.Type == MODEL_HORN_OF_UNIRIA || c->Helper.Type == MODEL_HORN_OF_DINORANT) && !c->SafeZone)
        {
            SetAction(o, PLAYER_RIDE_SKILL);
        }
        else if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone)
        {
            SetAction(o, PLAYER_FENRIR_ATTACK_MAGIC);
        }
        else
        {
            if (gCharacterManager.IsFemale(c->Class))
                SetAction(o, PLAYER_SKILL_ELF1);
            else
                SetAction(o, PLAYER_SKILL_HAND1 + rand() % 2);
        }
    }
    else
    {
        if (c->SwordCount % 3 == 0)
            SetAction(&c->Object, MONSTER01_ATTACK1);
        else
            SetAction(&c->Object, MONSTER01_ATTACK2);
        c->SwordCount++;
    }
}

void SetPlayerTeleport(CHARACTER* c)
{
    OBJECT* o = &c->Object;
    if (o->Type == MODEL_PLAYER)
    {
        SetAction(o, PLAYER_SKILL_TELEPORT);
    }
    else
    {
        SetAction(o, MONSTER01_SHOCK);
    }
}

namespace
{
bool IsSkeletonVariant(const OBJECT& object)
{
    return object.SubType >= MODEL_SKELETON1 && object.SubType <= MODEL_SKELETON3;
}

int AlternateMonsterSoundOffset(const OBJECT& object)
{
    constexpr int kAlternateMonsterSoundSubtype = 9;
    constexpr int kAlternateMonsterSoundOffset = 5;
    return object.SubType == kAlternateMonsterSoundSubtype ? kAlternateMonsterSoundOffset : 0;
}

void PlayCharacterShockSound(CHARACTER* character, OBJECT* object)
{
    if (object->AnimationFrame != 0.f)
        return;

    PlayMonsterSound(object);

    if (IsSkeletonVariant(*object))
    {
        PlayBuffer(SOUND_BONE1, object);
        return;
    }

    if (object->Type != MODEL_PLAYER)
    {
        if (object->Type == MODEL_ASSASSIN || Models[object->Type].Sounds[2] == -1)
            return;

        const int soundOffset = AlternateMonsterSoundOffset(*object);
        const int painSample = 2 + rand() % 2;
        PlayBuffer(static_cast<ESound>(SOUND_MONSTER + soundOffset + Models[object->Type].Sounds[painSample]), object);
        return;
    }

    if (gCharacterManager.IsFemale(character->Class))
    {
        PlayBuffer(static_cast<ESound>(SOUND_FEMALE_SCREAM01 + rand() % 2), object);
        return;
    }

    if (gCharacterManager.GetBaseClass(character->Class) == CLASS_DARK_LORD && rand() % 5)
        PlayBuffer(SOUND_DARKLORD_PAIN, object);
    else
        PlayBuffer(static_cast<ESound>(SOUND_HUMAN_SCREAM01 + rand() % 3), object);
}

void RenderCastleGateHit(OBJECT* object)
{
    constexpr int kSmokeTrials = 5;
    constexpr int kSmokeReferenceFrames = 2;
    for (int trial = 0; trial < kSmokeTrials; ++trial)
    {
        if (!rand_fps_check(kSmokeReferenceFrames))
            continue;

        vec3_t position;
        position[0] = object->Position[0] + (rand() % 128 - 64);
        position[1] = object->Position[1];
        position[2] = object->Position[2] + 200 + (rand() % 50);
        CreateParticle(BITMAP_SMOKE + 1, position, object->Angle, object->Light);
    }
    PlayBuffer(SOUND_HIT_GATE);
}

bool HasUninterruptibleShockAction(int action)
{
    switch (action)
    {
        case PLAYER_ATTACK_SKILL_FURY_STRIKE:
        case PLAYER_SKILL_VITALITY:
        case PLAYER_SKILL_HELL_BEGIN:
        case PLAYER_SKILL_ATT_UP_OURFORCES:
        case PLAYER_SKILL_HP_UP_OURFORCES:
        case PLAYER_SKILL_GIANTSWING:
        case PLAYER_SKILL_DRAGONLORE:
            return true;
    }
    return false;
}

void ApplyCharacterShockPose(CHARACTER* character, OBJECT* object)
{
    if (object->Type != MODEL_PLAYER)
    {
        if (object->CurrentAction < MONSTER01_ATTACK1 || object->CurrentAction > MONSTER01_ATTACK2)
            SetAction(object, MONSTER01_SHOCK);
        return;
    }

    if (character->Helper.Type == MODEL_HORN_OF_FENRIR)
    {
        SetAction_Fenrir_Damage(character, object);
        if (rand_fps_check(3))
            PlayBuffer(static_cast<ESound>(SOUND_FENRIR_DAMAGE_1 + rand() % 2), object);
    }
    else
    {
        SetAction(object, PLAYER_SHOCK);
    }
    character->Movement = false;
}

void BreakSkeletonOnDeath(OBJECT* object)
{
    constexpr int kBoneFragments = 10;
    object->Live = false;
    CreateEffect(MODEL_BONE1, object->Position, object->Angle, object->Light);
    for (int i = 0; i < kBoneFragments; ++i)
        CreateEffect(MODEL_BONE2, object->Position, object->Angle, object->Light);
    PlayBuffer(SOUND_BONE2, object);
}

void BreakGolemOnDeath(OBJECT* object)
{
    constexpr int kStoneFragmentPairs = 8;
    object->Live = false;
    for (int i = 0; i < kStoneFragmentPairs; ++i)
    {
        CreateEffect(MODEL_BIG_STONE1, object->Position, object->Angle, object->Light);
        CreateEffect(MODEL_BIG_STONE2, object->Position, object->Angle, object->Light);
    }
    PlayBuffer(SOUND_BONE2, object);
}

void ApplyMonsterDeathPose(CHARACTER* character, OBJECT* object)
{
    switch (object->Type)
    {
        case MODEL_DEATH_COW:
            BreakSkeletonOnDeath(object);
            return;
        case MODEL_STONE_GOLEM:
            BreakGolemOnDeath(object);
            return;
        case MODEL_BLADE_HUNTER:
        case MODEL_TWIN_TAIL:
            if (gMapManager.WorldActive == WD_39KANTURU_3RD &&
                g_Direction.m_CKanturu.m_iKanturuState == KANTURU_STATE_MAYA_BATTLE)
            {
                FallingMonster(character, object);
                SetAction(object, MONSTER01_STOP2);
            }
            else
                SetAction(object, MONSTER01_DIE);
            return;
        case MODEL_MAYA_HAND_LEFT:
        case MODEL_MAYA_HAND_RIGHT:
            if (gMapManager.WorldActive == WD_39KANTURU_3RD &&
                g_Direction.m_CKanturu.m_iMayaState >= KANTURU_MAYA_DIRECTION_MAYA3)
                SetAction(object, MONSTER01_STOP2);
            else
                SetAction(object, MONSTER01_DIE);
            return;
        case MODEL_DOPPELGANGER:
            if (object->CurrentAction != MONSTER01_APEAR)
                SetAction(object, MONSTER01_DIE);
            return;
        default:
            SetAction(object, MONSTER01_DIE);
            return;
    }
}

void PlayCharacterDeathSound(CHARACTER* character, OBJECT* object)
{
    PlayMonsterSound(object);
    if (gMapManager.InChaosCastle())
    {
        PlayBuffer(static_cast<ESound>(SOUND_CHAOS_MOB_BOOM01 + rand() % 2), object);
        return;
    }

    if (object->Type != MODEL_PLAYER || IsSkeletonVariant(*object))
    {
        if (Models[object->Type].Sounds[4] != -1)
        {
            const int soundOffset = AlternateMonsterSoundOffset(*object);
            PlayBuffer(static_cast<ESound>(SOUND_MONSTER + soundOffset + Models[object->Type].Sounds[4]), object);
        }
        return;
    }

    if (gCharacterManager.IsFemale(character->Class))
        PlayBuffer(SOUND_FEMALE_SCREAM02, object);
    else if (gCharacterManager.GetBaseClass(character->Class) == CLASS_DARK_LORD)
        PlayBuffer(SOUND_DARKLORD_DEAD, object);
    else
        PlayBuffer(SOUND_HUMAN_SCREAM04, object);

    if (character->Helper.Type == MODEL_HORN_OF_FENRIR)
        PlayBuffer(SOUND_FENRIR_DEATH, object);
}
}

void SetPlayerShock(CHARACTER* character, int hit)
{
    if (character->Dead > 0 || character->Helper.Type == MODEL_HORN_OF_UNIRIA ||
        character->Helper.Type == MODEL_HORN_OF_DINORANT || character->Helper.Type == MODEL_DARK_HORSE_ITEM)
        return;

    auto* object = &character->Object;
    if (HasUninterruptibleShockAction(object->CurrentAction) || hit <= 0)
        return;

    ApplyCharacterShockPose(character, object);
    PlayCharacterShockSound(character, object);
    if (object->Type == MODEL_CASTLE_GATE)
        RenderCastleGateHit(object);
}

void SetPlayerDie(CHARACTER* character)
{
    auto* object = &character->Object;
    if (character == Hero)
        CharacterAttribute->Life = 0;

    if (object->Type != MODEL_PLAYER)
        ApplyMonsterDeathPose(character, object);
    else if (IsSkeletonVariant(*object))
        BreakSkeletonOnDeath(object);
    else
        SetAction(object, PLAYER_DIE1);

    if (object->AnimationFrame == 0.f)
    {
        PlayCharacterDeathSound(character, object);
        constexpr float kDeathSoundPlayedFrame = 0.001f;
        object->AnimationFrame = kDeathSoundPlayedFrame;
    }
}

void CalcAddPosition(OBJECT* o, float x, float y, float z, vec3_t Position)
{
    float Matrix[3][4];
    AngleMatrix(o->Angle, Matrix);
    vec3_t p;
    Vector(x, y, z, p);
    VectorRotate(p, Matrix, Position);
    VectorAdd(Position, o->Position, Position);
}

vec3_t BossHeadPosition;

namespace
{
struct AttackVisualScratch
{
    CHARACTER* attacker;
    OBJECT* object;
    BMD* model;
    int& boneIndex;
    vec3_t& angle;
    vec3_t& light;
    vec3_t& relative;
    vec3_t& position;
    float& luminosity;
};

bool TryMapAttackVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (gMapManager.InHellas())
    {
        CHARACTER* tc = NULL;
        OBJECT*    to = NULL;

        if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
        {
            tc = &CharactersClient[c->TargetCharacter];
            to = &tc->Object;
        }

        if (AttackEffect_HellasMonster(c, tc, o, to, b) == true)
            return true;
    }
    if (M31HuntingGround::AttackEffectHuntingGroundMonster(c, o, b) == true)
        return true;
    if (battleCastle::AttackEffect_BattleCastleMonster(c, o, b) == true)
        return true;
    if (M33Aida::AttackEffectAidaMonster(c, o, b) == true)
        return true;
    if (M34CryingWolf2nd::AttackEffectCryingWolf2ndMonster(c, o, b) == true)
        return true;
    if (M37Kanturu1st::AttackEffectKanturu1stMonster(c, o, b) == true)
        return true;
    if (M38Kanturu2nd::AttackEffect_Kanturu2nd_Monster(c, o, b) == true)
        return true;
    if (M39Kanturu3rd::AttackEffectKanturu3rdMonster(c, o, b) == true)
        return true;
    if (M34CryWolf1st::AttackEffectCryWolf1stMonster(c, o, b) == true)
        return true;
    if (SEASON3A::CGM3rdChangeUp::Instance().AttackEffectBalgasBarrackMonster(c, o, b))
        return true;
    if (g_CursedTemple->AttackEffectMonster(c, o, b) == true)
        return true;
    if (SEASON3B::GMNewTown::AttackEffectMonster(c, o, b) == true)
        return true;
    if (SEASON3C::GMSwampOfQuiet::AttackEffectMonster(c, o, b) == true)
        return true;

    if (TheMapProcess().AttackEffectMonster(c, o, b) == true)
        return true;
    return false;
}

void RenderMagicSkeleton1MonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (rand_fps_check(2))
        {
            if (c->CheckAttackTime(1))
            {
                CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light, 1);
                c->SetLastAttackEffectTime();
            }
        }
        else
        {
            Vector(o->Position[0] + rand() % 1024 - 512, o->Position[1] + rand() % 1024 - 512, o->Position[2],
                   Position);
            CreateEffect(MODEL_FIRE, Position, o->Angle, o->Light);
            PlayBuffer(SOUND_METEORITE01);
        }
    }
}

void RenderQueenRainerMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(5))
    {
        if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
        {
            CHARACTER* tc = &CharactersClient[c->TargetCharacter];
            OBJECT*    to = &tc->Object;
            for (int i = 0; i < 20; ++i)
            {
                CreateEffect(BITMAP_BLIZZARD, to->Position, to->Angle, Light);
            }
        }

        c->SetLastAttackEffectTime();
    }
}

void RenderOmegaWingMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if (c->Object.CurrentAction == MONSTER01_ATTACK1 || c->Object.CurrentAction == MONSTER01_ATTACK2)
    {
        if (c->CheckAttackTime(5))
        {
            CreateInferno(o->Position);
            CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light);
            c->SetLastAttackEffectTime();
        }
    }
}

void RenderPhantomKnightMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (c->CheckAttackTime(14))
        {
            vec3_t Angle  = {0.0f, 0.0f, 0.0f};
            int    iCount = 36;

            for (int i = 0; i < iCount; ++i)
            {
                //Angle[2] = ( float)i * 10.0f;
                Angle[0] = (float)(rand() % 360);
                Angle[1] = (float)(rand() % 360);
                Angle[2] = (float)(rand() % 360);
                vec3_t Position;
                VectorCopy(o->Position, Position);
                Position[2] += 100.f;
                CreateJoint(BITMAP_JOINT_SPIRIT, Position, Position, Angle, 1, NULL, 60.f, 0, 0);
            }

            c->SetLastAttackEffectTime();
        }
    }
}

void RenderDrakanMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->Object.CurrentAction == MONSTER01_ATTACK1)
    {
        if (c->CheckAttackTime(11))
        {
            CreateInferno(o->Position);
            CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light);

            for (int k = 0; k < 5; ++k)
            {
                Vector(1.f, 0.5f, 0.f, Light);
                VectorCopy(o->Angle, Angle);
                Angle[0] += 45.f;
                VectorCopy(o->Position, Position);
                Position[0] += (float)(rand() % 1001 - 500);
                Position[1] += (float)(rand() % 1001 - 500);
                Position[2] += 500.f;
                VectorCopy(Position, o->StartPosition);
                CreateEffect(MODEL_PIERCING + 1, Position, Angle, Light, 1, o);
            }

            c->SetLastAttackEffectTime();
        }
    }
    else
    {
        if (c->CheckAttackTime(13))
        {
            Vector(1.f, 0.5f, 0.f, Light);
            Vector(-50.f, 100.f, 0.f, p);
            VectorCopy(o->Angle, Angle);
            Angle[0] += 45.f;
            b->TransformPosition(o->BoneTransform[11], p, Position, true);
            VectorCopy(Position, o->StartPosition);
            CreateEffect(MODEL_PIERCING + 1, Position, Angle, Light, 1, o);
            PlayBuffer(SOUND_METEORITE01);
            c->SetLastAttackEffectTime();
        }
        else if (c->CheckAttackTime(9))
        {
            Vector(1.f, 0.5f, 0.f, Light);
            Vector(0.f, 0.f, 0.f, p);
            VectorCopy(o->Angle, Angle);
            Angle[0] += 45.f;
            b->TransformPosition(o->BoneTransform[11], p, Position, true);
            c->SetLastAttackEffectTime();
        }
    }
}

void RenderDarkPhoenixMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (c->CheckAttackTime(2) || c->CheckAttackTime(6))
        {
            vec3_t Angle  = {0.0f, 0.0f, 0.0f};
            int    iCount = 40;
            for (i = 0; i < iCount; ++i)
            {
                //Angle[2] = ( float)i * 10.0f;
                Angle[0] = (float)(rand() % 360);
                Angle[1] = (float)(rand() % 360);
                Angle[2] = (float)(rand() % 360);
                vec3_t Position;
                VectorCopy(o->Position, Position);
                Position[2] += 100.f;
                CreateJoint(BITMAP_JOINT_SPIRIT, Position, Position, Angle, 3, NULL, 50.f, 0, 0);
            }

            c->SetLastAttackEffectTime();
        }
    }
}

void RenderDeathBeamKnightMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if (c->MonsterIndex == MONSTER_DEATH_BEAM_KNIGHT)
    {
        if (c->CheckAttackTime(1))
        {
            CreateInferno(o->Position);
            CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light);
            c->SetLastAttackEffectTime();
        }
        if ((c->Skill) == AT_SKILL_BOSS)
        {
            if (c->MonsterIndex == MONSTER_DEATH_BEAM_KNIGHT && rand_fps_check(1))
            {
                Vector(o->Position[0] + rand() % 800 - 400, o->Position[1] + rand() % 800 - 400, o->Position[2],
                       Position);
                CreateEffect(MODEL_SKILL_BLAST, Position, o->Angle, o->Light);
            }

            if (c->CheckAttackTime(14))
            {
                for (int i = 0; i < 18; i++)
                {
                    VectorCopy(o->Angle, Angle);
                    Angle[2] += i * 20.f;
                    CreateEffect(MODEL_STAFF_OF_DESTRUCTION, o->Position, Angle, o->Light);
                }
                c->SetLastAttackEffectTime();
            }
        }
    }
    else
    {
        if (c->CheckAttackTime(1))
        {
            //CreateInferno(o->Position);
            CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light);
            c->SetLastAttackEffectTime();
        }
    }
}

void RenderCursedKingMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (c->CheckAttackTime(1))
        {
            CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light, 1);
            c->SetLastAttackEffectTime();
        }
    }
}

void RenderGoldenSoldierMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        Vector(60.f, -110.f, 0.f, p);
        b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
        CreateEffect(MODEL_ARROW_BOMB, o->Position, o->Angle, o->Light, 0, o);
        if (c->MonsterIndex == MONSTER_IRON_WHEEL)
        {
            vec3_t Angle;
            VectorCopy(o->Angle, Angle);
            Angle[2] += 20.f;
            CreateEffect(MODEL_ARROW_BOMB, o->Position, Angle, o->Light, 0, o);
            Angle[2] -= 40.f;
            CreateEffect(MODEL_ARROW_BOMB, o->Position, Angle, o->Light, 0, o);
        }

        c->SetLastAttackEffectTime();
    }
}

void RenderGoldenTitanMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        CreateInferno(o->Position);
        c->SetLastAttackEffectTime();
    }
    if (c->CheckAttackTime(14))
    {
        if (c->MonsterIndex == MONSTER_ZAIKAN)
        {
            if ((c->Skill) == AT_SKILL_BOSS)
            {
                for (i = 0; i < 18; i++)
                {
                    VectorCopy(o->Angle, Angle);
                    Angle[2] += i * 20.f;
                    CreateEffect(MODEL_STAFF_OF_DESTRUCTION, o->Position, Angle, o->Light);
                }
            }
        }

        c->SetLastAttackEffectTime();
    }
}

void RenderHydraMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Luminosity = scratch.luminosity;
    const int attackTime = (int)c->AttackTime;
    if (attackTime % 5 == 1 && c->CheckAttackTime(attackTime))
    {
        Vector(0.f, 0.f, 0.f, p);
        if (63 < b->NumBones)
            b->TransformPosition(o->BoneTransform[63], p, Position, true);
        else
            VectorCopy(o->Position, Position);
        CreateEffect(BITMAP_BOSS_LASER + 1, Position, o->Angle, o->Light);
        c->SetLastAttackEffectTime();
    }

    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (c->CheckAttackTime(1))
        {
            VectorCopy(o->Angle, Angle);
            Angle[2] += 20.f;
            VectorCopy(o->Position, p);
            p[2] += 50.f;
            Luminosity = (15 - c->AttackTime) * 0.1f;
            Vector(Luminosity * 0.3f, Luminosity * 0.6f, Luminosity * 1.f, Light);

            for (int i = 0; i < 9; i++)
            {
                Angle[2] += 40.f;
                CreateEffect(BITMAP_BOSS_LASER, p, Angle, Light);
            }

            c->SetLastAttackEffectTime();
        }
    }
}

void RenderRedDragonMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (c->CheckAttackTime(1))
        {
            Vector(0.f, 0.f, 0.f, p);
            b->TransformPosition(o->BoneTransform[11], p, Position, true);
            Vector(o->Angle[0] - 20.f, o->Angle[1], o->Angle[2] - 30.f, Angle);
            CreateEffect(MODEL_FIRE, Position, Angle, o->Light, 2);
            Vector(o->Angle[0] - 30.f, o->Angle[1], o->Angle[2], Angle);
            CreateEffect(MODEL_FIRE, Position, Angle, o->Light, 2);
            Vector(o->Angle[0] - 20.f, o->Angle[1], o->Angle[2] + 30.f, Angle);
            CreateEffect(MODEL_FIRE, Position, Angle, o->Light, 2);
            PlayBuffer(SOUND_METEORITE01);
            c->SetLastAttackEffectTime();
        }
        if (rand_fps_check(1))
        {
            Vector(o->Position[0] + rand() % 1024 - 512, o->Position[1] + rand() % 1024 - 512, o->Position[2],
                   Position);
            CreateEffect(MODEL_FIRE, Position, o->Angle, o->Light);
            PlayBuffer(SOUND_METEORITE01);
        }
    }
}

void RenderDeathGorgonMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (c->CheckAttackTime(1))
        {
            for (int i = 0; i < 18; i++)
            {
                Vector(0.f, 0.f, i * 20.f, Angle);
                CreateEffect(MODEL_FIRE, o->Position, Angle, o->Light, 1, o);
            }
            PlayBuffer(SOUND_METEORITE01);
            c->SetLastAttackEffectTime();
        }
    }
}

void RenderBalrogMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (c->CheckAttackTime(1))
        {
            CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, o->Light);
            CreateEffect(MODEL_CIRCLE_LIGHT, o->Position, o->Angle, o->Light);
            PlayBuffer(SOUND_HELLFIRE);
            c->SetLastAttackEffectTime();
        }

        if (rand_fps_check(1))
        {
            Vector(o->Position[0] + rand() % 1024 - 512, o->Position[1] + rand() % 1024 - 512, o->Position[2],
                   Position);
            CreateEffect(MODEL_FIRE, Position, o->Angle, o->Light);
            PlayBuffer(SOUND_METEORITE01);
        }
    }
}

void RenderMeteoriteTrapMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS && rand_fps_check(1))
    {
        Vector(o->Position[0] + rand() % 1024 - 512, o->Position[1] + rand() % 1024 - 512, o->Position[2],
               Position);
        CreateEffect(MODEL_FIRE, Position, o->Angle, o->Light);
        PlayBuffer(SOUND_METEORITE01);
    }
}

void RenderBahamutMonsterAttack(AttackVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (rand_fps_check(1))
    {
        for (int i = 0; i < 4; i++)
        {
            Vector((float)(rand() % 32 - 16), (float)(rand() % 32 - 16), (float)(rand() % 32 - 16), p);
            b->TransformPosition(o->BoneTransform[2], p, Position, true);
            CreateParticle(BITMAP_BUBBLE, Position, o->Angle, Light);
            CreateParticle(BITMAP_BLOOD + 1, Position, o->Angle, Light);
        }
    }
}

void RenderChaosCastle2EnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if (c->Weapon[0].Type == MODEL_GREAT_REIGN_CROSSBOW)
    {
        if (c->CheckAttackTime(8))
        {
            CreateArrows(c, o, o, 0, 0, 0);
            c->SetLastAttackEffectTime();
        }
    }
    else if (c->Object.CurrentAction == MONSTER01_ATTACK1)
    {
        if (c->CheckAttackTime(15))
        {
            CalcAddPosition(o, -20.f, -90.f, 100.f, Position);
            CreateEffect(BITMAP_BOSS_LASER, Position, o->Angle, Light, 0, o);
            c->SetLastAttackEffectTime();
        }
    }
    else if (c->Object.CurrentAction == MONSTER01_ATTACK2)
    {
        if (c->CheckAttackTime(8))
        {
            if (rand_fps_check(2))
            {
                CreateEffect(MODEL_SKILL_BLAST, to->Position, o->Angle, o->Light, 0, o);
                CreateEffect(MODEL_SKILL_BLAST, to->Position, o->Angle, o->Light, 0, o);
            }
            else
            {
                Vector(0.8f, 0.5f, 0.1f, Light);
                CreateEffect(MODEL_FIRE, to->Position, o->Angle, Light, 6);
                CreateEffect(MODEL_FIRE, to->Position, o->Angle, Light, 6);
            }
            c->SetLastAttackEffectTime();
        }
    }
}

void RenderMagicSkeleton1EnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(14))
    {
        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(o->BoneTransform[33], p, Position, true);
        VectorCopy(o->Angle, Angle);
        CreateEffect(MODEL_PIERCING + 1, Position, Angle, Light, 1);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, Position, Angle, 2, to, 50.f);
        c->SetLastAttackEffectTime();
    }
}

void RenderGiantOgre1EnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(13))
    {
        Vector(1.0f, 1.0f, 1.0f, Light);
        Vector(60.f, 30.f, 0.f, p);
        b->TransformPosition(o->BoneTransform[6], p, Position, true);

        Vector(o->Angle[0], o->Angle[1], o->Angle[2], Angle);
        CreateEffect(MODEL_FIRE, Position, Angle, o->Light, 5);
        c->SetLastAttackEffectTime();
    }
}

void RenderDarkPhoenixEnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(14))
    {
        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(g_fBoneSave[2], p, Position, true);
        /*for ( int i = 0; i < 10; ++i)
    {
        CreateEffect(MODEL_FIRE,Position,o->Angle,o->Light,3,to);
    }*/
        VectorCopy(o->Angle, Angle);
        CreateEffect(MODEL_PIERCING + 1, Position, Angle, Light, 1);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, Position, Angle, 2, to, 50.f);
        c->SetLastAttackEffectTime();
    }
}

void RenderDrakanEnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->Object.CurrentAction == MONSTER01_ATTACK2)
    {
        if (c->CheckAttackTime(13))
        {
            Vector(1.f, 0.5f, 0.f, Light);
            Vector(-50.f, 100.f, 0.f, p);
            VectorCopy(o->Angle, Angle);
            Angle[0] += 45.f;
            b->TransformPosition(o->BoneTransform[11], p, Position, true);
            CreateEffect(MODEL_PIERCING + 1, Position, Angle, Light, 1);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 2, to, 50.f);
            c->SetLastAttackEffectTime();
        }
    }
}

void RenderAlquamosEnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        for (int i = 0; i < 4; ++i)
        {
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, Angle, 7, to, 50.f);
            // CreateJoint(BITMAP_FLARE, Position, Position, Angle, 7, to, 50.f);
        }

        c->SetLastAttackEffectTime();
    }
}

void RenderBeamKnightEnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        for (int i = 0; i < 6; i++)
        {
            int Hand = 0;
            if (i >= 3)
                Hand = 1;
            if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 2, to, 50.f);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 2, to, 10.f);
        }

        for (int i = 0; i < 4; i++)
        {
            int Hand = 0;
            if (i >= 2)
                Hand = 1;
            if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            CreateJoint(BITMAP_JOINT_LASER + 1, Position, to->Position, Angle, 0, to, 50.f);
            CreateParticle(BITMAP_FIRE, Position, o->Angle, o->Light);
        }
    }

    if (c->CheckAttackTime(1))
    {
        PlayBuffer(SOUND_EVIL);
        c->SetLastAttackEffectTime();
    }
}

void RenderVeparEnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        PlayBuffer(SOUND_EVIL);
        c->SetLastAttackEffectTime();
    }

    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        for (int i = 0; i < 4; i++)
        {
            int Hand = 0;
            if (i >= 2)
                Hand = 1;
            Vector(0.f, 0.f, 0.f, Angle);
            if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            CreateJoint(BITMAP_BLUR + 1, Position, to->Position, Angle, 1, to, 50.f);
            CreateJoint(BITMAP_BLUR + 1, Position, to->Position, Angle, 1, to, 10.f);
        }
    }
}

void RenderDevilEnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        PlayBuffer(SOUND_EVIL);
        c->SetLastAttackEffectTime();
    }

    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        for (int i = 0; i < 4; i++)
        {
            int Hand = 0;
            if (i >= 2)
                Hand = 1;
            if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            CreateJoint(BITMAP_JOINT_LASER + 1, Position, to->Position, Angle, 0, to, 50.f);
            CreateParticle(BITMAP_FIRE, Position, o->Angle, o->Light);
        }
    }
}

void RenderCursedKingEnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        PlayBuffer(SOUND_THUNDER01);
        c->SetLastAttackEffectTime();
    }

    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        float fAngle = (float)((int)(45.f - (c->AttackTime * 3 + (int)WorldTime / 10)) % 90) + 180.f;

        for (int i = 0; i < 4; i++)
        {
            const int boneIdx = c->Weapon[i % 2].LinkBone;
            if (boneIdx >= 0 && boneIdx < b->NumBones)
                b->TransformPosition(o->BoneTransform[boneIdx], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, fAngle, Angle);
            CreateJoint(BITMAP_JOINT_LASER + 1, Position, to->Position, Angle, 1, to, 50.f);
            CreateParticle(BITMAP_FIRE, Position, o->Angle, o->Light);
            fAngle += 270.f;
        }
    }
}

void RenderMagicSkeleton1Lightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        PlayBuffer(SOUND_THUNDER01);
        c->SetLastAttackEffectTime();
    }
    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        float fAngle = (float)(45.f - (int)(c->AttackTime * 3 + (int)WorldTime / 10) % 90) + 180.f;
        for (int i = 0; i < 4; i++)
        {
            const int boneIdx = c->Weapon[i % 2].LinkBone;
            if (boneIdx >= 0 && boneIdx < b->NumBones)
                b->TransformPosition(o->BoneTransform[boneIdx], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, fAngle, Angle);
            CreateJoint(BITMAP_JOINT_LASER + 1, Position, to->Position, Angle, 1, to, 50.f);
            CreateParticle(BITMAP_FIRE, Position, o->Angle, o->Light);
            fAngle += 270.f;
        }
    }
}

void RenderDarkPhoenixLightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (8 <= c->AttackTime && rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(g_fBoneSave[0], p, Position, true);
        for (int i = 0; i < 4; ++i)
        {
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 0, to, 80.f);
        }
    }
}

void RenderDevilLightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        PlayBuffer(SOUND_EVIL);
        c->SetLastAttackEffectTime();
    }

    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        for (int i = 0; i < 4; i++)
        {
            int Hand = 0;
            if (i >= 2)
                Hand = 1;
            if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            CreateJoint(BITMAP_JOINT_LASER + 1, Position, to->Position, Angle, 0, to, 50.f);
            CreateParticle(BITMAP_FIRE, Position, o->Angle, o->Light);
        }
    }
}

void RenderCursedWizardLightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        for (int i = 0; i < 4; i++)
        {
            int Hand = 0;
            if (i >= 2)
                Hand = 1;
            if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 0, to, 50.f);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 0, to, 10.f);
            CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);
        }
    }
}

void RenderLizardKingLightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        for (int i = 0; i < 6; i++)
        {
            int Hand = 0;
            if (i >= 3)
                Hand = 1;
            if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 2, to, 50.f);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 2, to, 10.f);
        }
    }
}

void RenderPoisonShadowLightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (rand_fps_check(1))
    {
        if (o->Type == MODEL_PLAYER)
        {
            Vector(0.f, 0.f, 0.f, p);
        }
        else
        {
            Vector(0.f, -130.f, 0.f, p);
        }
        if (c->Weapon[0].LinkBone >= 0 && c->Weapon[0].LinkBone < b->NumBones)
            b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
        else
            VectorCopy(o->Position, Position);
        Vector(-60.f, 0.f, o->Angle[2], Angle);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 0, to, 50.f);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 0, to, 10.f);
        CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);
    }
}

void RenderIllusionSorcererSpirit1LightningLightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        Vector(8.f, 0.f, 0.f, Light);
        if (17 < b->NumBones)
            b->TransformPosition(o->BoneTransform[17], p, Position, true);
        else
            VectorCopy(o->Position, Position);
        Vector(-60.f, 0.f, o->Angle[2], Angle);
        //CreateJoint(BITMAP_JOINT_THUNDER,Position,to->Position,Angle,0,to,50.f);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 21, to, 50.f);
        CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);

        if (41 < b->NumBones)
            b->TransformPosition(o->BoneTransform[41], p, Position, true);
        else
            VectorCopy(o->Position, Position);
        Vector(-60.f, 0.f, o->Angle[2], Angle);
        //CreateJoint(BITMAP_JOINT_THUNDER,Position,to->Position,Angle,0,to,50.f);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 21, to, 50.f);
        CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);
    }
}

void RenderDefaultLightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (rand_fps_check(1))
    {
        if (c->Weapon[0].LinkBone < 0 || c->Weapon[0].LinkBone >= b->NumBones)
            return;

        if (o->Type == MODEL_PLAYER)
        {
            Vector(0.f, 0.f, 0.f, p);
        }
        else
        {
            Vector(0.f, -130.f, 0.f, p);
        }
        b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
        Vector(-60.f, 0.f, o->Angle[2], Angle);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 0, to, 50.f);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 0, to, 10.f);
        CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);
    }
}


template<typename Handler>
struct AttackVisualRoute
{
    int monsterType;
    Handler draw;
};

template<typename Handler, std::size_t Count>
constexpr auto BuildAttackVisualIndex(const AttackVisualRoute<Handler> (&routes)[Count])
{
    std::array<Handler, MAX_MONSTER> index{};
    for (const auto& route : routes)
        index.at(route.monsterType) = route.draw;
    return index;
}

template<typename Handler>
Handler FindAttackVisual(const std::array<Handler, MAX_MONSTER>& index, int monsterType)
{
    if (monsterType < 0 || monsterType >= MAX_MONSTER)
        return nullptr;
    return index[monsterType];
}

using SourceVisualHandler = void (*)(AttackVisualScratch&);
using TargetVisualHandler = void (*)(AttackVisualScratch&, OBJECT*);
constexpr AttackVisualRoute<SourceVisualHandler> kMonsterAttackVisualRoutes[] = {
    {MONSTER_MAGIC_SKELETON_1, RenderMagicSkeleton1MonsterAttack},
    {MONSTER_MAGIC_SKELETON_2, RenderMagicSkeleton1MonsterAttack},
    {MONSTER_MAGIC_SKELETON_3, RenderMagicSkeleton1MonsterAttack},
    {MONSTER_MAGIC_SKELETON_4, RenderMagicSkeleton1MonsterAttack},
    {MONSTER_MAGIC_SKELETON_5, RenderMagicSkeleton1MonsterAttack},
    {MONSTER_MAGIC_SKELETON_6, RenderMagicSkeleton1MonsterAttack},
    {MONSTER_MAGIC_SKELETON_7, RenderMagicSkeleton1MonsterAttack},
    {MONSTER_QUEEN_RAINER, RenderQueenRainerMonsterAttack},
    {MONSTER_OMEGA_WING, RenderOmegaWingMonsterAttack},
    {MONSTER_MEGA_CRUST, RenderOmegaWingMonsterAttack},
    {MONSTER_ALPHA_CRUST, RenderOmegaWingMonsterAttack},
    {MONSTER_PHANTOM_KNIGHT, RenderPhantomKnightMonsterAttack},
    {MONSTER_DRAKAN, RenderDrakanMonsterAttack},
    {MONSTER_GREAT_DRAKAN, RenderDrakanMonsterAttack},
    {MONSTER_DARK_PHOENIX, RenderDarkPhoenixMonsterAttack},
    {MONSTER_DEATH_BEAM_KNIGHT, RenderDeathBeamKnightMonsterAttack},
    {MONSTER_BEAM_KNIGHT, RenderDeathBeamKnightMonsterAttack},
    {MONSTER_CURSED_KING, RenderCursedKingMonsterAttack},
    {MONSTER_GOLDEN_SOLDIER, RenderGoldenSoldierMonsterAttack},
    {MONSTER_IRON_WHEEL, RenderGoldenSoldierMonsterAttack},
    {MONSTER_SOLDIER, RenderGoldenSoldierMonsterAttack},
    {MONSTER_GOLDEN_TITAN, RenderGoldenTitanMonsterAttack},
    {MONSTER_TANTALLOS, RenderGoldenTitanMonsterAttack},
    {MONSTER_ZAIKAN, RenderGoldenTitanMonsterAttack},
    {MONSTER_HYDRA, RenderHydraMonsterAttack},
    {MONSTER_RED_DRAGON, RenderRedDragonMonsterAttack},
    {MONSTER_DEATH_GORGON, RenderDeathGorgonMonsterAttack},
    {MONSTER_BALROG, RenderBalrogMonsterAttack},
    {MONSTER_METAL_BALROG, RenderBalrogMonsterAttack},
    {MONSTER_METEORITE_TRAP, RenderMeteoriteTrapMonsterAttack},
    {MONSTER_BAHAMUT, RenderBahamutMonsterAttack},
};
constexpr auto kMonsterAttackVisualIndex = BuildAttackVisualIndex(kMonsterAttackVisualRoutes);

constexpr AttackVisualRoute<TargetVisualHandler> kEnergyBallVisualRoutes[] = {
    {MONSTER_CHAOS_CASTLE_2, RenderChaosCastle2EnergyBall},
    {MONSTER_CHAOS_CASTLE_4, RenderChaosCastle2EnergyBall},
    {MONSTER_CHAOS_CASTLE_6, RenderChaosCastle2EnergyBall},
    {MONSTER_CHAOS_CASTLE_8, RenderChaosCastle2EnergyBall},
    {MONSTER_CHAOS_CASTLE_10, RenderChaosCastle2EnergyBall},
    {MONSTER_CHAOS_CASTLE_12, RenderChaosCastle2EnergyBall},
    {MONSTER_CHAOS_CASTLE_14, RenderChaosCastle2EnergyBall},
    {MONSTER_MAGIC_SKELETON_1, RenderMagicSkeleton1EnergyBall},
    {MONSTER_MAGIC_SKELETON_2, RenderMagicSkeleton1EnergyBall},
    {MONSTER_MAGIC_SKELETON_3, RenderMagicSkeleton1EnergyBall},
    {MONSTER_MAGIC_SKELETON_4, RenderMagicSkeleton1EnergyBall},
    {MONSTER_MAGIC_SKELETON_5, RenderMagicSkeleton1EnergyBall},
    {MONSTER_MAGIC_SKELETON_6, RenderMagicSkeleton1EnergyBall},
    {MONSTER_MAGIC_SKELETON_7, RenderMagicSkeleton1EnergyBall},
    {MONSTER_GIANT_OGRE_1, RenderGiantOgre1EnergyBall},
    {MONSTER_GIANT_OGRE_2, RenderGiantOgre1EnergyBall},
    {MONSTER_GIANT_OGRE_3, RenderGiantOgre1EnergyBall},
    {MONSTER_GIANT_OGRE_4, RenderGiantOgre1EnergyBall},
    {MONSTER_GIANT_OGRE_5, RenderGiantOgre1EnergyBall},
    {MONSTER_GIANT_OGRE_6, RenderGiantOgre1EnergyBall},
    {MONSTER_GIANT_OGRE_7, RenderGiantOgre1EnergyBall},
    {MONSTER_DARK_PHOENIX, RenderDarkPhoenixEnergyBall},
    {MONSTER_DRAKAN, RenderDrakanEnergyBall},
    {MONSTER_GREAT_DRAKAN, RenderDrakanEnergyBall},
    {MONSTER_ALQUAMOS, RenderAlquamosEnergyBall},
    {MONSTER_BEAM_KNIGHT, RenderBeamKnightEnergyBall},
    {MONSTER_VEPAR, RenderVeparEnergyBall},
    {MONSTER_DEVIL, RenderDevilEnergyBall},
    {MONSTER_CURSED_KING, RenderCursedKingEnergyBall},
};
constexpr auto kEnergyBallVisualIndex = BuildAttackVisualIndex(kEnergyBallVisualRoutes);

constexpr AttackVisualRoute<TargetVisualHandler> kLightningVisualRoutes[] = {
    {MONSTER_MAGIC_SKELETON_1, RenderMagicSkeleton1Lightning},
    {MONSTER_MAGIC_SKELETON_2, RenderMagicSkeleton1Lightning},
    {MONSTER_MAGIC_SKELETON_3, RenderMagicSkeleton1Lightning},
    {MONSTER_MAGIC_SKELETON_4, RenderMagicSkeleton1Lightning},
    {MONSTER_MAGIC_SKELETON_5, RenderMagicSkeleton1Lightning},
    {MONSTER_MAGIC_SKELETON_6, RenderMagicSkeleton1Lightning},
    {MONSTER_MAGIC_SKELETON_7, RenderMagicSkeleton1Lightning},
    {MONSTER_DARK_PHOENIX, RenderDarkPhoenixLightning},
    {MONSTER_DEVIL, RenderDevilLightning},
    {MONSTER_CURSED_WIZARD, RenderCursedWizardLightning},
    {MONSTER_LIZARD_KING, RenderLizardKingLightning},
    {MONSTER_POISON_SHADOW, RenderPoisonShadowLightning},
    {MONSTER_ILLUSION_SORCERER_SPIRIT1_LIGHTNING, RenderIllusionSorcererSpirit1LightningLightning},
    {MONSTER_ILLUSION_SORCERER_SPIRIT2_LIGHTNING, RenderIllusionSorcererSpirit1LightningLightning},
    {MONSTER_ILLUSION_SORCERER_SPIRIT3_LIGHTNING, RenderIllusionSorcererSpirit1LightningLightning},
    {MONSTER_ILLUSION_SORCERER_SPIRIT4_LIGHTNING, RenderIllusionSorcererSpirit1LightningLightning},
    {MONSTER_ILLUSION_SORCERER_SPIRIT5_LIGHTNING, RenderIllusionSorcererSpirit1LightningLightning},
    {MONSTER_ILLUSION_SORCERER_SPIRIT6_LIGHTNING, RenderIllusionSorcererSpirit1LightningLightning},
};
constexpr auto kLightningVisualIndex = BuildAttackVisualIndex(kLightningVisualRoutes);

void RenderTargetedAttackVisual(AttackVisualScratch& scratch, OBJECT* target)
{
    auto* c = scratch.attacker;
    if (c->Skill == AT_SKILL_ENERGYBALL)
    {
        if (const auto handler = FindAttackVisual(kEnergyBallVisualIndex, c->MonsterIndex))
            handler(scratch, target);
    }
    else if ((c->Skill) == AT_SKILL_LIGHTNING || c->Skill == AT_SKILL_LIGHTNING_STR ||
             c->Skill == AT_SKILL_LIGHTNING_STR_MG)
    {
        if (const auto handler = FindAttackVisual(kLightningVisualIndex, c->MonsterIndex))
            handler(scratch, target);
        else
            RenderDefaultLightning(scratch, target);
    }
}
}

void AttackEffect(CHARACTER* c)
{
    if (c == nullptr)
        return;
    OBJECT* o = &c->Object;
    if (o->Type < 0 || o->Type >= MAX_MODELS)
        return;
    BMD*    b = &Models[o->Type];
    int     i;
    vec3_t  Angle, Light;
    vec3_t  p, Position;
    float   Luminosity = (float)(rand() % 6 + 2) * 0.1f;
    Vector(0.f, 0.f, 0.f, p);
    Vector(1.f, 1.f, 1.f, Light);

    if (TryMapAttackVisual(c, o, b))
        return;

    AttackVisualScratch scratch{c, o, b, i, Angle, Light, p, Position, Luminosity};
    if (const auto handler = FindAttackVisual(kMonsterAttackVisualIndex, c->MonsterIndex))
        handler(scratch);

    if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
        RenderTargetedAttackVisual(scratch, &CharactersClient[c->TargetCharacter].Object);
}

bool CheckMonsterSkill(CHARACTER* pCharacter, OBJECT* pObject)
{
    if (pCharacter == nullptr || pCharacter->MonsterIndex < 0 ||
        pCharacter->MonsterIndex >= static_cast<EMonsterType>(MODEL_MONSTER_END))
    {
        return false;
    }

    if (pCharacter->MonsterIndex == MONSTER_MAYA)
    {
        M39Kanturu3rd::MayaSceneMayaAction(pCharacter->MonsterSkill);
        return true;
    }

    int iCheckAttackAni = -1;

    for (int i = 0; i < MAX_MONSTERSKILL_NUM; i++)
    {
        if (MonsterSkill[pCharacter->MonsterIndex].Skill_Num[i] == pCharacter->MonsterSkill)
        {
            iCheckAttackAni = i;
            break;
        }
        else
        {
            iCheckAttackAni = -1;
        }
    }

    switch (iCheckAttackAni)
    {
        case 0:
            SetAction(pObject, MONSTER01_ATTACK1);
            break;
        case 1:
            SetAction(pObject, MONSTER01_ATTACK2);
            break;
        case 2:
            SetAction(pObject, MONSTER01_ATTACK3);
            break;
        case 3:
            SetAction(pObject, MONSTER01_ATTACK4);
            break;
        case 4:
            SetAction(pObject, MONSTER01_ATTACK5);
            break;
        case 5:
            SetAction(pObject, MONSTER01_ATTACK5);
            break;
        case 6:
            SetAction(pObject, MONSTER01_ATTACK5);
            break;
        case 7:
            SetAction(pObject, MONSTER01_ATTACK5);
            break;
        case 8:
            SetAction(pObject, MONSTER01_ATTACK5);
            break;
        case 9:
            SetAction(pObject, MONSTER01_ATTACK5);
            break;
    }

    pCharacter->MonsterSkill = -1;

    if (iCheckAttackAni < 0)
    {
        SetAction(pObject, MONSTER01_ATTACK1);
    }

    if (iCheckAttackAni > 4)
        return false;

    return true;
}

namespace
{
float GetModelActionSpeed(const BMD& model, const OBJECT& object)
{
    if (model.CurrentAction >= 0 && model.CurrentAction < model.NumActions)
        return model.Actions[model.CurrentAction].PlaySpeed;
    if (object.CurrentAction >= 0 && object.CurrentAction < model.NumActions)
        return model.Actions[object.CurrentAction].PlaySpeed;
    return model.Actions[0].PlaySpeed;
}

// All multipliers apply to the reference-rate speed, not the scaled frame delta.
float ApplyCharacterSkillSpeed(CHARACTER* character, const OBJECT& object, float speed)
{
    if (character->Change && object.CurrentAction >= MONSTER01_ATTACK1 && object.CurrentAction <= MONSTER01_ATTACK2)
        speed *= 1.5f;

    const bool isTeleport = object.CurrentAction == PLAYER_ATTACK_TELEPORT ||
                            object.CurrentAction == PLAYER_ATTACK_RIDE_TELEPORT ||
                            object.CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_TELEPORT;
    if (object.CurrentAction == PLAYER_SKILL_VITALITY && object.AnimationFrame > 6.f)
    {
        speed *= 0.5f;
    }
    else if (isTeleport && object.AnimationFrame > 5.5f)
    {
        speed *= 0.1f;
    }
    else if (gCharacterManager.GetBaseClass(character->Class) == CLASS_DARK_LORD)
    {
        const bool isFlash = object.CurrentAction == PLAYER_SKILL_FLASH ||
                             object.CurrentAction == PLAYER_ATTACK_RIDE_ATTACK_FLASH ||
                             object.CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_FLASH;
        if (isFlash && object.AnimationFrame > 1.f && object.AnimationFrame < 3.f)
        {
            const bool isPartyMember = g_pPartyManager->IsPartyMemberChar(character);
            speed *= isPartyMember ? 0.125f : 0.5f;
        }
    }

    if (object.CurrentAction == PLAYER_SKILL_HELL_BEGIN)
        speed *= 0.5f;
    return speed;
}

float ApplyNonPlayerAnimationSpeed(const OBJECT& object, float speed)
{
    if (object.Type == MODEL_ILLUSION_OF_KUNDUN && object.CurrentAction == MONSTER01_DIE &&
        object.AnimationFrame > 6.f)
        return speed * 4.0f;
    if (object.Type >= MODEL_FACE && object.Type <= MODEL_FACE + 6)
        return speed * 2.0f;
    if (object.Type == MODEL_EROHIM && object.CurrentAction == MONSTER01_DIE)
        return speed * 0.5f;
    return speed;
}
}

bool CharacterAnimation(CHARACTER* character, OBJECT* object)
{
    if (character == nullptr || object == nullptr || object->Type < 0 || object->Type >= MAX_MODELS)
        return false;

    auto& model = Models[object->Type];
    float playSpeed = 0.f;
    if (model.NumActions > 0)
    {
        playSpeed = GetModelActionSpeed(model, *object);
        if (playSpeed < 0.f)
            playSpeed = 0.f;
        playSpeed = ApplyCharacterSkillSpeed(character, *object, playSpeed);
        playSpeed = ApplyNonPlayerAnimationSpeed(*object, playSpeed);
    }

    if (g_isCharacterBuff(object, eDeBuff_Stun) || g_isCharacterBuff(object, eDeBuff_Sleep))
        return false;

    const bool playing = model.PlayAnimation(&object->AnimationFrame, &object->PriorAnimationFrame,
                                             &object->PriorAction, playSpeed, object->Position, object->Angle);
    if (object->CurrentAction == PLAYER_CHANGE_UP && !playing)
        SetPlayerStop(character);
    if (object->CurrentAction == PLAYER_RECOVER_SKILL && !playing)
        SetPlayerStop(character);
    return playing;
}

int GetHandOfWeapon(OBJECT* o)
{
    int Hand = 0;
    if (o->Type == MODEL_PLAYER)
    {
        if (o->CurrentAction == PLAYER_ATTACK_SWORD_LEFT1 || o->CurrentAction == PLAYER_ATTACK_SWORD_LEFT2)
            Hand = 1;
    }

    return (Hand);
}

namespace
{
// The frame at which an attack animation lands its hit; before this the swing
// is still winding up.
constexpr float ATTACK_IMPACT_FRAME = 5.f;

bool IsMonsterAttackAction(const OBJECT* o)
{
    return o->Type >= MODEL_MONSTER01 && o->Type < MODEL_MONSTER_END && o->CurrentAction >= MONSTER01_ATTACK1 &&
           o->CurrentAction <= MONSTER01_ATTACK2;
}

// True once a player or monster swing has reached its impact frame, i.e. the
// moment the hit, damage numbers and sound should fire.
bool IsAttackImpactFrame(const OBJECT* o)
{
    if (o->AnimationFrame < ATTACK_IMPACT_FRAME)
        return false;

    const bool bPlayerAttack = o->Type == MODEL_PLAYER && Engine::Object::IsAttackAction(o->CurrentAction);
    return bPlayerAttack || IsMonsterAttackAction(o);
}
}

namespace
{
void ApplyDeathStabStage(CHARACTER* c, OBJECT* o, int Hand, int)
{
    if (o->Type < 0 || o->Type >= MAX_MODELS)
        return;
    BMD* b = &Models[o->Type];

    if (c->Weapon[Hand].LinkBone < 0 || c->Weapon[Hand].LinkBone >= b->NumBones ||
        b->Bones[c->Weapon[Hand].LinkBone].Dummy)
    {
        return;
    }

    if (c->CheckAttackTime(8))
    {
        if (SceneFlag != LOG_IN_SCENE)
            PlayBuffer(SOUND_SKILL_SWORD2);

        c->SetLastAttackEffectTime();
    }

    if (2 <= c->AttackTime && c->AttackTime <= 8 && rand_fps_check(1))
    {
        for (int j = 0; j < 3; ++j)
        {
            vec3_t CurPos;
            VectorCopy(o->Position, CurPos);
            CurPos[2] += 120.0f;
            vec3_t TempPos;
            GetNearRandomPos(CurPos, 300, TempPos);
            float fDistance = 1400.0f;
            TempPos[0] += -fDistance * sinf(o->Angle[2] * Q_PI / 180.0f);
            TempPos[1] += fDistance * cosf(o->Angle[2] * Q_PI / 180.0f);
            CreateJoint(MODEL_SPEARSKILL, TempPos, TempPos, o->Angle, 2, o, 40.0f);
        }
    }

    if (c->AttackTime <= 8 && rand_fps_check(1))
    {  // 기 모일 곳 위치
        vec3_t Position2 = {0.0f, 0.0f, 0.0f};
        b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], Position2, o->m_vPosSword, true);

        float fDistance = 300.0f;
        o->m_vPosSword[0] += fDistance * sinf(o->Angle[2] * Q_PI / 180.0f);
        o->m_vPosSword[1] += -fDistance * cosf(o->Angle[2] * Q_PI / 180.0f);
    }

    if (6 <= c->AttackTime && c->AttackTime <= 12)
    {  // 꼬깔 만들기
        if (rand_fps_check(2))
        {
            vec3_t Position;

            //memcpy( Position, o->Position, sizeof ( vec3_t));
            vec3_t Position2 = {0.0f, 0.0f, 0.0f};

            b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], Position2, Position, true);

            float fDistance = 100.0f + (float)(c->AttackTime - 8) * 10.0f;
            Position[0] += fDistance * sinf(o->Angle[2] * Q_PI / 180.0f);
            Position[1] += -fDistance * cosf(o->Angle[2] * Q_PI / 180.0f);
            //Position[2] += 110.0f;
            vec3_t Light = {1.0f, 1.0f, 1.0f};
            CreateEffect(MODEL_SPEAR, Position, o->Angle, Light, 1, o);
            CreateEffect(MODEL_SPEAR, Position, o->Angle, Light, 1, o);
        }

        if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
        {
            CHARACTER* tc = &CharactersClient[c->TargetCharacter];
            OBJECT*    to = &tc->Object;
            if (10 <= c->AttackTime && to->Live)
            {
                //PlayBuffer( SOUND_THUNDER01);
                to->m_byHurtByDeathstab = 35;
            }
        }
    }
    if (c->AttackTime >= 12)
    {
        c->AttackTime = g_iLimitAttackTime;
    }
}

void ApplyImpaleStage(CHARACTER* c, OBJECT* o, int Hand, int)
{
    if (o->Type < 0 || o->Type >= MAX_MODELS)
        return;
    BMD* b = &Models[o->Type];

    vec3_t p;
    if (c->CheckAttackTime(10))
    {
        PlayBuffer(SOUND_RIDINGSPEAR);
        c->SetLastAttackEffectTime();
    }
    else if (c->CheckAttackTime(4))
    {  // 준비동작
        vec3_t Light     = {1.0f, 1.0f, .5f};
        vec3_t Position2 = {0.0f, 0.0f, 0.0f};
        if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
            b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], Position2, p, true);
        else
            VectorCopy(o->Position, p);
        CreateEffect(MODEL__SPEAR, p, o->Angle, Light, c->Weapon[Hand].Type, o);
        //CreateEffect(BITMAP_MAGIC+1,o->Position,o->Angle,Light,4,o);
        c->SetLastAttackEffectTime();
    }
    else if (c->CheckAttackTime(8))
    {  // 꼬깔 만들기
        vec3_t Position;
        memcpy(Position, o->Position, sizeof(vec3_t));
        Position[0] += 50.0f * sinf(o->Angle[2] * Q_PI / 180.0f);
        Position[1] += -50.0f * cosf(o->Angle[2] * Q_PI / 180.0f);
        Position[2] += 110.0f;
        vec3_t Light = {1.0f, 1.0f, 1.0f};
        CreateEffect(MODEL_SPEAR, Position, o->Angle, Light, 0, o);
        CreateEffect(MODEL_SPEAR, Position, o->Angle, Light, 0, o);
        c->SetLastAttackEffectTime();
    }
    if (13 <= c->AttackTime && c->AttackTime <= 14 && rand_fps_check(1))
    {  // 현란한 창술
        for (int i = 0; i < 3; ++i)
        {
            vec3_t Position;
            memcpy(Position, o->Position, sizeof(vec3_t));
            Position[0] += 145.0f * sinf(o->Angle[2] * Q_PI / 180.0f);
            Position[1] += -145.0f * cosf(o->Angle[2] * Q_PI / 180.0f);
            Position[2] += 110.0f;
            //vec3_t Light = { .6f, .6f, .2f};
            vec3_t Light = {.3f, .3f, .3f};
            if (c->CheckAttackTime(11))
            {
                /*Light[0] = 1.0f;
            Light[1] = 0.5f;
            Light[2] = 0.5f;*/
            }
            else
            {
                Position[0] += (rand() % 60 - 30);
                Position[1] += (rand() % 60 - 30);
                Position[2] += (rand() % 60 - 30);
            }
            CreateEffect(MODEL_SPEARSKILL, Position, o->Angle, Light, c->Weapon[Hand].Type, o);
        }
    }
}

void ApplyArrowPenetrationStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_PENETRATION:
        case AT_SKILL_PENETRATION_STR:
            if (o->Type == MODEL_PLAYER && Engine::Object::IsAttackAction(o->CurrentAction))
            {
                if (o->AnimationFrame >= 5.f)
                {
                    o->PriorAnimationFrame = 4.f;
                    o->AnimationFrame      = 5.f;
                }
            }

            if (c->CheckAttackTime(3))  //  氣 모으기.
            {
                CreateEffect(BITMAP_GATHERING, o->Position, o->Angle, o->Light, 0, o);
                PlayBuffer(SOUND_PIERCING, o);
                c->SetLastAttackEffectTime();
            }
            g_iLimitAttackTime = 5;
            break;
    }
}

void ApplyElementalSlashStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_FIRE_SLASH:
        case AT_SKILL_FIRE_SLASH_STR:
            if (o->Type == MODEL_PLAYER)
            {
                SetAction(o, PLAYER_ATTACK_SKILL_WHEEL);

                if (c->CheckAttackTime(1) || c->CheckAttackTime(2))
                {
                    vec3_t Angle;
                    Vector(1.f, 0.f, 0.f, Angle);
                    CreateEffect(BITMAP_GATHERING, o->Position, o->Angle, o->Light, 1, o);
                    c->SetLastAttackEffectTime();
                }

                if (o->AnimationFrame >= 3.f && rand_fps_check(1))
                {
                    o->PKKey = getTargetCharacterKey(c, SelectedCharacter);

                    PlayBuffer(SOUND_SKILL_SWORD3);

                    if (iSkill == AT_SKILL_FIRE_SLASH_STR)
                    {
                        CreateEffect(BITMAP_SWORD_FORCE, o->Position, o->Angle, o->Light, 1, o, o->PKKey,
                                     FindHotKey(iSkill));
                    }
                    else
                    {
                        CreateEffect(BITMAP_SWORD_FORCE, o->Position, o->Angle, o->Light, 0, o, o->PKKey,
                                     FindHotKey(iSkill));
                    }

                    float AttackSpeed1 = CharacterAttribute->AttackSpeed * 0.004f;  //
                    Models[MODEL_PLAYER].Actions[PLAYER_ATTACK_SKILL_WHEEL].PlaySpeed = 0.54f + AttackSpeed1;
                    c->AttackTime                                                     = 15;
                }
            }
            g_iLimitAttackTime = 15;
            break;

        case AT_SKILL_POWER_SLASH:
        case AT_SKILL_POWER_SLASH_STR:
            if (o->Type == MODEL_PLAYER && o->CurrentAction == PLAYER_ATTACK_TWO_HAND_SWORD_TWO && rand_fps_check(1))
            {
                vec3_t Angle;

                VectorCopy(o->Angle, Angle);

                Angle[2] -= 40.f;
                CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light, 2, o);
                Angle[2] += 20.f;
                CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light, 2, o);
                Angle[2] += 20.f;
                CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light, 2, o);
                Angle[2] += 20.f;
                CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light, 2, o);
                Angle[2] += 20.f;
                CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light, 2, o);

                PlayBuffer(SOUND_SKILL_SWORD3);

                c->AttackTime = 15;
            }
            g_iLimitAttackTime = 15;
            break;
    }
}

void ApplyNovaAndSupportStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_NOVA:
            if (o->AnimationFrame >= 14.f && o->Type == MODEL_PLAYER && o->CurrentAction == PLAYER_SKILL_HELL_START)
            {
                c->AttackTime = 15;
            }
            break;
        case AT_SKILL_SWELL_LIFE:
        case AT_SKILL_SWELL_LIFE_STR:
        case AT_SKILL_SWELL_LIFE_PROFICIENCY:
            if ((int)c->AttackTime > 9 && o->Type == MODEL_PLAYER && o->CurrentAction == PLAYER_SKILL_VITALITY)
            {
                c->AttackTime = 15;
            }
            break;
        case AT_SKILL_IMPROVE_AG:
            if (IsAttackImpactFrame(o))
            {
                c->AttackTime = 15;
            }
            break;
    }
}

void ApplyDarkLordForceStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_FORCE:
        case AT_SKILL_FORCE_WAVE:
        case AT_SKILL_FORCE_WAVE_STR:
            if (o->AnimationFrame >= 3.f && o->Type == MODEL_PLAYER &&
                (o->CurrentAction == PLAYER_ATTACK_STRIKE || o->CurrentAction == PLAYER_ATTACK_RIDE_STRIKE ||
                 o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE))
            {
                c->AttackTime = 15;
            }
            break;
        case AT_SKILL_FIREBURST:
        case AT_SKILL_FIREBURST_STR:
        case AT_SKILL_FIREBURST_MASTERY:
            if (o->AnimationFrame >= 3.f && o->Type == MODEL_PLAYER &&
                (o->CurrentAction == PLAYER_ATTACK_STRIKE || o->CurrentAction == PLAYER_ATTACK_RIDE_STRIKE ||
                 o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE))
            {
                c->AttackTime = 15;
            }
            break;
        case AT_SKILL_THUNDER_STRIKE:
            if (o->AnimationFrame >= 5.5f && o->Type == MODEL_PLAYER &&
                (o->CurrentAction == PLAYER_SKILL_FLASH || o->CurrentAction == PLAYER_ATTACK_RIDE_ATTACK_FLASH ||
                 o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_FLASH))
            {
                c->AttackTime = 15;
            }
            else
            {
                c->AttackTime = 10;
            }
            break;
        case AT_SKILL_EARTHSHAKE:
        case AT_SKILL_EARTHSHAKE_STR:
        case AT_SKILL_EARTHSHAKE_MASTERY:
            if (o->AnimationFrame >= 5.f && o->Type == MODEL_PLAYER && o->CurrentAction == PLAYER_ATTACK_DARKHORSE)
            {
                c->AttackTime = 15;
            }
            break;
    }
}

void ApplyTeleportAndRiderStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_PARTY_TELEPORT:
            if ((int)c->AttackTime > 5 && o->Type == MODEL_PLAYER &&
                (o->CurrentAction == PLAYER_ATTACK_TELEPORT || o->CurrentAction == PLAYER_ATTACK_RIDE_TELEPORT ||
                 o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_TELEPORT))
            {
                c->AttackTime = 15;
            }
            break;
        case AT_SKILL_RIDER:
            if (o->AnimationFrame >= 5.f && o->Type == MODEL_PLAYER &&
                (o->CurrentAction == PLAYER_SKILL_RIDER || o->CurrentAction == PLAYER_SKILL_RIDER_FLY))
            {
                c->AttackTime = 15;
            }
            break;
    }
}

void ApplySiegeSkillStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_STUN:
        case AT_SKILL_MANA:
            break;
        case AT_SKILL_INVISIBLE:
            c->AttackTime = 15;
            break;
        case AT_SKILL_REMOVAL_STUN:
        case AT_SKILL_REMOVAL_INVISIBLE:
            c->AttackTime = 15;
            break;
        case AT_SKILL_REMOVAL_BUFF:
            if (o->AnimationFrame >= 3.5f)
            {
                c->AttackTime = 15;
            }
            break;
    }
}

void ApplyRushStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_RUSH:
        case AT_SKILL_OCCUPY:
            if (o->AnimationFrame > 5.f)
            {
                c->AttackTime = 15;
            }
            if (rand_fps_check(1))
            {
                vec3_t Position;
                vec3_t Angle;

                VectorCopy(o->Position, Position);
                Position[0] += rand() % 30 - 15.f;
                Position[1] += rand() % 30 - 15.f;
                Position[2] += 20.f;
                for (int i = 0; i < 4; i++)
                {
                    Vector((float)(rand() % 60 + 60 + 90), 0.f, o->Angle[2], Angle);
                    CreateJoint(BITMAP_JOINT_SPARK, Position, Position, Angle);
                    if (iSkill == AT_SKILL_OCCUPY)
                        CreateParticle(BITMAP_FIRE, Position, Angle, o->Light, 18, 1.5f);
                    else
                        CreateParticle(BITMAP_FIRE, Position, Angle, o->Light, 2, 1.5f);
                }
            }
            break;
    }
}

void ApplySpiralSlashStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_SPIRAL_SLASH:
            if (o->AnimationFrame > 5.f && rand_fps_check(1))
            {
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 23, NULL, 40.f, 0);
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 23, NULL, 40.f, 1);
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 23, NULL, 40.f, 4);
                c->AttackTime = 15;

                PlayBuffer(SOUND_BCS_ONE_FLASH);
            }
            else if (o->AnimationFrame > 2.3f && o->AnimationFrame < 2.6f && rand_fps_check(1))
            {
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 23, NULL, 40.f, 2);
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 23, NULL, 40.f, 3);

                PlayBuffer(SOUND_BCS_ONE_FLASH);
            }
            g_iLimitAttackTime = 15;
            break;
    }
}

void ApplyLargeSpellStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_SPACE_SPLIT:
            if (o->AnimationFrame >= 3.f && o->Type == MODEL_PLAYER &&
                (o->CurrentAction == PLAYER_ATTACK_STRIKE || o->CurrentAction == PLAYER_ATTACK_RIDE_STRIKE ||
                 o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE))
            {
                c->AttackTime = 15;
            }
            break;

        case AT_SKILL_DEATH_CANNON:
            if (o->AnimationFrame >= 3.f && o->Type == MODEL_PLAYER && o->CurrentAction == PLAYER_ATTACK_DEATH_CANNON)
            {
                c->AttackTime = 15;
            }
            break;
        case AT_SKILL_FLAME_STRIKE: {
            c->AttackTime = 15;
        }
        break;
        case AT_SKILL_GIGANTIC_STORM:
            if (o->AnimationFrame > 7.f)
            {
                c->AttackTime = 15;
            }
            break;
    }
}

void ApplyInstantSkillStage(CHARACTER* c, OBJECT*, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_LIGHTNING_SHOCK_STR:
        case AT_SKILL_LIGHTNING_SHOCK: {
            c->AttackTime = 15;
        }
        break;
        case AT_SKILL_STRIKE_OF_DESTRUCTION:
        case AT_SKILL_STRIKE_OF_DESTRUCTION_STR: {
            c->AttackTime = 15;
        }
        break;
        case AT_SKILL_ATT_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES_STR:
        case AT_SKILL_DEF_UP_OURFORCES:
        case AT_SKILL_DEF_UP_OURFORCES_STR:
        case AT_SKILL_DEF_UP_OURFORCES_MASTERY: {
            c->AttackTime = 15;
        }
        break;
    }
}

void ApplyRageFighterStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_DRAGON_KICK: {
            c->AttackTime = 1;
        }
        break;
        case AT_SKILL_CHAIN_DRIVE:
        case AT_SKILL_CHAIN_DRIVE_STR:
        case AT_SKILL_BEAST_UPPERCUT:
        case AT_SKILL_BEAST_UPPERCUT_STR:
        case AT_SKILL_BEAST_UPPERCUT_MASTERY: {
            o->m_sTargetIndex = c->TargetCharacter;
        }
        break;
    }
}

void ApplyBasicAttackStage(CHARACTER* c, OBJECT* o, int, int)
{
    if (o->AnimationFrame >= 1.f && o->Type == MODEL_PLAYER &&
        o->CurrentAction == PLAYER_ATTACK_SKILL_FURY_STRIKE)
    {
        c->AttackTime = 15;
    }
    else if (IsAttackImpactFrame(o))
    {
            int LeftType  = CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT].Type;

        if (c->AttackTime >= 1 && LeftType == ITEM_SYLPH_WIND_BOW && o->Type == MODEL_PLAYER &&
            rand_fps_check(1))
        {
            for (int i = 0; i < 20; i++)
            {
                CreateParticle(BITMAP_SPARK + 1, o->Position, o->Angle, o->Light, 12, 2.0f);
            }
        }

        c->AttackTime = 15;
    }

}


using AttackStageHandler = void (*)(CHARACTER*, OBJECT*, int, int);
struct AttackStageRule
{
    int skill;
    AttackStageHandler apply;
};

constexpr AttackStageRule kAttackStageRules[] = {
    {AT_SKILL_DEATHSTAB, ApplyDeathStabStage},
    {AT_SKILL_DEATHSTAB_STR, ApplyDeathStabStage},
    {AT_SKILL_IMPALE, ApplyImpaleStage},
    {AT_SKILL_PENETRATION, ApplyArrowPenetrationStage},
    {AT_SKILL_PENETRATION_STR, ApplyArrowPenetrationStage},
    {AT_SKILL_FIRE_SLASH, ApplyElementalSlashStage},
    {AT_SKILL_FIRE_SLASH_STR, ApplyElementalSlashStage},
    {AT_SKILL_POWER_SLASH, ApplyElementalSlashStage},
    {AT_SKILL_POWER_SLASH_STR, ApplyElementalSlashStage},
    {AT_SKILL_NOVA, ApplyNovaAndSupportStage},
    {AT_SKILL_SWELL_LIFE, ApplyNovaAndSupportStage},
    {AT_SKILL_SWELL_LIFE_STR, ApplyNovaAndSupportStage},
    {AT_SKILL_SWELL_LIFE_PROFICIENCY, ApplyNovaAndSupportStage},
    {AT_SKILL_IMPROVE_AG, ApplyNovaAndSupportStage},
    {AT_SKILL_FORCE, ApplyDarkLordForceStage},
    {AT_SKILL_FORCE_WAVE, ApplyDarkLordForceStage},
    {AT_SKILL_FORCE_WAVE_STR, ApplyDarkLordForceStage},
    {AT_SKILL_FIREBURST, ApplyDarkLordForceStage},
    {AT_SKILL_FIREBURST_STR, ApplyDarkLordForceStage},
    {AT_SKILL_FIREBURST_MASTERY, ApplyDarkLordForceStage},
    {AT_SKILL_THUNDER_STRIKE, ApplyDarkLordForceStage},
    {AT_SKILL_EARTHSHAKE, ApplyDarkLordForceStage},
    {AT_SKILL_EARTHSHAKE_STR, ApplyDarkLordForceStage},
    {AT_SKILL_EARTHSHAKE_MASTERY, ApplyDarkLordForceStage},
    {AT_SKILL_PARTY_TELEPORT, ApplyTeleportAndRiderStage},
    {AT_SKILL_RIDER, ApplyTeleportAndRiderStage},
    {AT_SKILL_STUN, ApplySiegeSkillStage},
    {AT_SKILL_MANA, ApplySiegeSkillStage},
    {AT_SKILL_INVISIBLE, ApplySiegeSkillStage},
    {AT_SKILL_REMOVAL_STUN, ApplySiegeSkillStage},
    {AT_SKILL_REMOVAL_INVISIBLE, ApplySiegeSkillStage},
    {AT_SKILL_REMOVAL_BUFF, ApplySiegeSkillStage},
    {AT_SKILL_RUSH, ApplyRushStage},
    {AT_SKILL_OCCUPY, ApplyRushStage},
    {AT_SKILL_SPIRAL_SLASH, ApplySpiralSlashStage},
    {AT_SKILL_SPACE_SPLIT, ApplyLargeSpellStage},
    {AT_SKILL_DEATH_CANNON, ApplyLargeSpellStage},
    {AT_SKILL_FLAME_STRIKE, ApplyLargeSpellStage},
    {AT_SKILL_GIGANTIC_STORM, ApplyLargeSpellStage},
    {AT_SKILL_LIGHTNING_SHOCK_STR, ApplyInstantSkillStage},
    {AT_SKILL_LIGHTNING_SHOCK, ApplyInstantSkillStage},
    {AT_SKILL_STRIKE_OF_DESTRUCTION, ApplyInstantSkillStage},
    {AT_SKILL_STRIKE_OF_DESTRUCTION_STR, ApplyInstantSkillStage},
    {AT_SKILL_ATT_UP_OURFORCES, ApplyInstantSkillStage},
    {AT_SKILL_HP_UP_OURFORCES, ApplyInstantSkillStage},
    {AT_SKILL_HP_UP_OURFORCES_STR, ApplyInstantSkillStage},
    {AT_SKILL_DEF_UP_OURFORCES, ApplyInstantSkillStage},
    {AT_SKILL_DEF_UP_OURFORCES_STR, ApplyInstantSkillStage},
    {AT_SKILL_DEF_UP_OURFORCES_MASTERY, ApplyInstantSkillStage},
    {AT_SKILL_DRAGON_KICK, ApplyRageFighterStage},
    {AT_SKILL_CHAIN_DRIVE, ApplyRageFighterStage},
    {AT_SKILL_CHAIN_DRIVE_STR, ApplyRageFighterStage},
    {AT_SKILL_BEAST_UPPERCUT, ApplyRageFighterStage},
    {AT_SKILL_BEAST_UPPERCUT_STR, ApplyRageFighterStage},
    {AT_SKILL_BEAST_UPPERCUT_MASTERY, ApplyRageFighterStage},
};

constexpr auto BuildAttackStageIndex()
{
    std::array<AttackStageHandler, MAX_SKILLS> index{};
    for (const auto& rule : kAttackStageRules)
        index.at(rule.skill) = rule.apply;
    return index;
}

constexpr auto kAttackStageIndex = BuildAttackStageIndex();
}

bool AttackStage(CHARACTER* character, OBJECT* object)
{
    const int hand = GetHandOfWeapon(object);
    const int skill = character->Skill;
    g_iLimitAttackTime = 15;

    if (skill >= 0 && skill < MAX_SKILLS)
    {
        const auto apply = kAttackStageIndex[skill];
        if (apply != nullptr)
        {
            apply(character, object, hand, skill);
            return true;
        }
    }

    ApplyBasicAttackStage(character, object, hand, skill);
    return true;
}

namespace
{
template<typename Cloth>
void DestroyObjectClothArray(Cloth* cloth, int count)
{
    for (int index = 0; index < count; ++index)
        cloth[index].Destroy();
    delete[] cloth;
}

void DestroyObjectCloth(OBJECT* object)
{
    if (object == nullptr || object->m_pCloth == nullptr)
        return;

    auto* cloth = static_cast<CPhysicsCloth*>(object->m_pCloth);
    if (auto* meshCloth = dynamic_cast<CPhysicsClothMesh*>(cloth))
        DestroyObjectClothArray(meshCloth, object->m_byNumCloth);
    else
        DestroyObjectClothArray(cloth, object->m_byNumCloth);

    object->m_pCloth = nullptr;
    object->m_byNumCloth = 0;
}

void DestroyPartCloth(PART_t& part)
{
    const int capacity = static_cast<int>(std::size(part.m_pCloth));
    const int clothCount = std::min<int>(part.m_byNumCloth, capacity);
    for (int index = 0; index < clothCount; ++index)
    {
        auto* cloth = static_cast<CPhysicsCloth*>(part.m_pCloth[index]);
        if (cloth == nullptr)
            continue;
        cloth->Destroy();
        delete cloth;
        part.m_pCloth[index] = nullptr;
    }
    part.m_byNumCloth = 0;
}
}

void DeleteCloth(CHARACTER* character, OBJECT* object, PART_t* extraPart)
{
    DestroyObjectCloth(object);

    if (character != nullptr)
    {
        for (int partIndex = 0; partIndex < MAX_BODYPART; ++partIndex)
            DestroyPartCloth(character->BodyPart[partIndex]);
    }
    if (extraPart != nullptr)
        DestroyPartCloth(*extraPart);
}

void FallingCharacter(CHARACTER* c, OBJECT* o)
{
    float  Matrix[3][4];
    vec3_t Position, p;

    Vector(0.f, 0.f, 0.f, Position);
    Vector(0.f, o->Direction[1], 0.f, p);
    AngleMatrix(o->m_vDownAngle, Matrix);
    VectorRotate(p, Matrix, Position);

    // Frame-normalized integration so Blood/Chaos Castle death knockback, fall
    // and spin take the same wall-clock time at any refresh rate -- mirrors
    // FallingMonster() above (raw per-frame constants made corpses spin ~6x
    // faster and plummet through the floor at 144fps).
    const float frameScale = FPS_ANIMATION_FACTOR;
    o->Direction[1] += Core::Time::ScaleLinearStep(o->Direction[0], frameScale);
    o->Gravity += Core::Time::ScaleLinearStep(o->Velocity, frameScale);
    o->Velocity -= Core::Time::ScaleLinearStep(o->Direction[2], frameScale);
    o->Angle[0] -= Core::Time::ScaleLinearStep(5.0f, frameScale);

    o->Position[0] = o->m_vDeadPosition[0] + Position[0];
    o->Position[1] = o->m_vDeadPosition[1] + Position[1];
    o->Position[2] = o->m_vDeadPosition[2] + o->Gravity;
}

void PushingCharacter(CHARACTER* c, OBJECT* o)
{
    if (c->StormTime > 0)
    {
        o->Angle[2] += c->StormTime * 10 * FPS_ANIMATION_FACTOR;
        c->StormTime -= FPS_ANIMATION_FACTOR;
    }
    if (c->JumpTime > 0)
    {
        float Speed = 0.2f;
        if (o->Type == MODEL_CRUST)
        {
            Speed = 0.07f;
        }
        if (gMapManager.InChaosCastle() == true)
        {
            o->Position[0] += (((float)c->TargetX) * TERRAIN_SCALE - o->Position[0]) * Speed * FPS_ANIMATION_FACTOR;
            o->Position[1] += (((float)c->TargetY) * TERRAIN_SCALE - o->Position[1]) * Speed * FPS_ANIMATION_FACTOR;
            c->JumpTime += FPS_ANIMATION_FACTOR;
            if (c->JumpTime > 15)
            {
                SetPlayerStop(c);

                o->Position[0] = c->TargetX * TERRAIN_SCALE;
                o->Position[1] = c->TargetY * TERRAIN_SCALE;

                c->PositionX = c->TargetX;
                c->PositionY = c->TargetY;

                c->JumpTime = 0;
            }
        }
        else
        {
            o->Position[0] +=
                (((float)c->TargetX + 0.5f) * TERRAIN_SCALE - o->Position[0]) * Speed * FPS_ANIMATION_FACTOR;
            o->Position[1] +=
                (((float)c->TargetY + 0.5f) * TERRAIN_SCALE - o->Position[1]) * Speed * FPS_ANIMATION_FACTOR;
            if (o->Type != MODEL_BALL)
                o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
            c->JumpTime += FPS_ANIMATION_FACTOR;
            if (c->JumpTime > 15)
            {
                c->PositionX   = c->TargetX;
                c->PositionY   = c->TargetY;
                o->Position[0] = ((float)c->TargetX + 0.5f) * TERRAIN_SCALE;
                o->Position[1] = ((float)c->TargetY + 0.5f) * TERRAIN_SCALE;
                if (o->Type != MODEL_BALL)
                    o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);

                if (o->Type == MODEL_CRUST)
                    SetPlayerStop(c);

                c->JumpTime = 0;
            }
        }
    }
    if (o->Type == MODEL_BALL)
    {
        const float frameScale = FPS_ANIMATION_FACTOR;
        o->Position[2] += Core::Time::ScaleLinearStep(o->Gravity, frameScale);
        o->Gravity -= Core::Time::ScaleLinearStep(6.0f, frameScale);
        float Height = RequestTerrainHeight(o->Position[0], o->Position[1]) + 30.f;
        if (o->Position[2] < Height)
        {
            o->Position[2] = Height;
            o->Gravity     = -o->Gravity * 0.4f;
        }
        VectorAddScaled(o->Angle, o->Direction, o->Angle, frameScale);
        VectorScale(o->Direction, Core::Time::ScaleRetention(0.8f, frameScale), o->Direction);
    }
}

void DeadCharacterBuff(OBJECT* o)
{
    g_CharacterUnRegisterBuff(o, eDeBuff_Stun);
    g_CharacterUnRegisterBuff(o, eBuff_Cloaking);
    g_CharacterUnRegisterBuff(o, eDeBuff_Harden);
    g_CharacterUnRegisterBuff(o, eDeBuff_Sleep);
}

namespace
{
void FadeCharacterCorpse(CHARACTER* c, OBJECT* o)
{
    if (o->Type == MODEL_BALI && gMapManager.WorldActive == WD_7ATLANSE)
    {
        c->Rot += 0.05f * FPS_ANIMATION_FACTOR;
    }
    else if (o->Type == MODEL_ILLUSION_OF_KUNDUN)
    {
        if (o->LifeTime >= 100)
            c->Rot += 0.01f * FPS_ANIMATION_FACTOR;
        else
            c->Rot += 0.02f * FPS_ANIMATION_FACTOR;
    }
    else
        c->Rot += 0.02f * FPS_ANIMATION_FACTOR;
    float RotTime = 1.f;
    if (c->Rot >= RotTime)
    {
        if (o->Type != MODEL_DREADFEAR)
        {
            o->Alpha = 1.f - (c->Rot - RotTime);
        }

        if (o->Alpha >= 0.01f)
            // Corpse sink during the death fade; scale by the frame factor so it
            // sinks the designed ~20 units over the 2s fade at any refresh rate
            // (unscaled it sank ~5x deeper at 144fps, through the floor).
            o->Position[2] -= 0.4f * FPS_ANIMATION_FACTOR;
        else if (c != Hero)
        {
            o->Live           = false;
            c->m_byDieType    = 0;
            o->m_bActionStart = false;
            o->m_bySkillCount = 0;

            BoneManager::UnregisterBone(c);
        }
        DeleteCloth(c, o);
    }
}

void AnimateChaosCastleCorpse(CHARACTER* c, OBJECT* o)
{
    int startDeadTime = 25;
    if (o->m_bActionStart)
    {
        FallingCharacter(c, o);
        startDeadTime = 15;
    }
    if (c->Dead <= startDeadTime && c->Dead >= startDeadTime - 10 && (((int)c->Dead) % 2))
    {
        vec3_t Position;

        VectorCopy(o->Position, Position);

        Position[0] += rand() % 160 - 80.f;
        Position[1] += rand() % 160 - 80.f;
        Position[2] += rand() % 160 - 80.f + 50.f;
        CreateBomb(Position, true);
    }
}

void AnimateCorpseSkillKnockback(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (c->m_byDieType)
    {
        case AT_SKILL_NOVA:
        case AT_SKILL_COMBO:
            if (c->Dead < 15)
            {
                o->Direction[1] -= o->Velocity;
                o->Velocity += 1.f * FPS_ANIMATION_FACTOR;

                if (o->Direction[1] < 0)
                {
                    o->Direction[1] = 0.f;
                }

                MoveParticle(o, o->HeadAngle);
            }

            if (c->Dead <= 30 && c->m_byDieType == AT_SKILL_NOVA && rand_fps_check(1))
            {
                vec3_t Light, p, Position;
                Vector(0.3f, 0.3f, 1.f, Light);
                Vector(0.f, 0.f, 0.f, p);
                for (int i = 0; i < 10; i++)
                {
                    b->TransformPosition(o->BoneTransform[rand() % 32], p, Position, true);
                    CreateParticle(BITMAP_LIGHT, Position, o->Angle, Light, 5, 0.5f + (rand() % 100) / 50.f);
                }
            }
            break;
    }
}

void RenderUnderwaterDeathBubbles(OBJECT* o)
{
    if (SceneFlag == MAIN_SCENE &&
        (gMapManager.WorldActive == WD_7ATLANSE || gMapManager.WorldActive == WD_67DOPPLEGANGER3) && rand_fps_check(1))
    {
        for (int i = 0; i < 4; i++)
        {
            vec3_t Position;
            Vector((float)(rand() % 128 - 64), (float)(rand() % 128 - 64), (float)(rand() % 256), Position);
            VectorAdd(Position, o->Position, Position);
            CreateParticle(BITMAP_BUBBLE, Position, o->Angle, o->Light);
        }
    }
}

}

void DeadCharacter(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (c->Dead <= 0)
        return;

    DeadCharacterBuff(o);
    FadeCharacterCorpse(c, o);

    if (gMapManager.InBloodCastle() && o->m_bActionStart)
        FallingCharacter(c, o);
    else if (gMapManager.InChaosCastle())
        AnimateChaosCastleCorpse(c, o);
    else
        AnimateCorpseSkillKnockback(c, o, b);

    RenderUnderwaterDeathBubbles(o);
}

void CalcStopTime(void)
{
    if (gMapManager.InChaosCastle() == false)
        return;

    if ((Hero->PositionX) != g_iOldPositionX || (Hero->PositionY) != g_iOldPositionY)
    {
        g_iOldPositionX = (Hero->PositionX);
        g_iOldPositionY = (Hero->PositionY);

        g_fStopTime = WorldTime;
        return;
    }

    float fStopTime = ((WorldTime - g_fStopTime) / CLOCKS_PER_SEC);
    if (fStopTime >= 10)
    {
        int index = TERRAIN_INDEX_REPEAT(g_iOldPositionX, g_iOldPositionY);

        if ((TerrainWall[index] & TW_NOGROUND) == TW_NOGROUND)
        {
            SocketClient->ToGameServer()->SendChaosCastlePositionSet(g_iOldPositionX, g_iOldPositionY);
        }
        g_fStopTime = WorldTime;
    }
}

void HeroAttributeCalc(CHARACTER* c)
{
    if (c != Hero)
        return;

    if (CharacterAttribute->AbilityTime[0] > 0)
    {
        CharacterAttribute->AbilityTime[0] -= FPS_ANIMATION_FACTOR;
    }
    if (CharacterAttribute->AbilityTime[0] <= 0)
    {
        CharacterAttribute->Ability &= (~ABILITY_FAST_ATTACK_SPEED);
    }
    if (CharacterAttribute->AbilityTime[1] > 0)
    {
        CharacterAttribute->AbilityTime[1] -= FPS_ANIMATION_FACTOR;
    }
    if (CharacterAttribute->AbilityTime[1] <= 0)
    {
        CharacterAttribute->Ability &= (~ABILITY_PLUS_DAMAGE);
        CharacterMachine->CalculateDamage();
        CharacterMachine->CalculateMagicDamage();
        CharacterMachine->CalculateCurseDamage();
    }
    if (CharacterAttribute->AbilityTime[2] > 0)
    {
        CharacterAttribute->AbilityTime[2] -= FPS_ANIMATION_FACTOR;
    }
    if (CharacterAttribute->AbilityTime[2] <= 0)
    {
        CharacterAttribute->Ability &= (~ABILITY_FAST_ATTACK_SPEED2);
    }
}

void OnlyNpcChatProcess(CHARACTER* c, OBJECT* o)
{
    if (o->Kind == KIND_NPC && rand_fps_check(2))
    {
        switch (o->Type)
        {
            case MODEL_MERCHANT_GIRL:
                if (gMapManager.InBattleCastle() == false)
                {
                    UI::Chat::CreateChat(c->ID, I18N::Game::FeelTheUnusualForcesAroundTheFortressOfCrywolf, c);
                }
                break;
            case MODEL_ELF_WIZARD:
                UI::Chat::CreateChat(c->ID, I18N::Game::ThePowerOfTheWolfStatue, c);
                break;
            case MODEL_MASTER:
                UI::Chat::CreateChat(c->ID, I18N::Game::CrywolfIsAskingForYourHelpOnlyYouCanSaveThisContinent, c);
                break;
            case MODEL_PLAYER:
                if (c->MonsterIndex == MONSTER_ELF_SOLDIER)
                    UI::Chat::CreateChat(c->ID, I18N::Game::ILlBeYourStrengthForTheJourneyToBecomeAWarrior, c);
                break;
        }
    }
}

void PlayerNpcStopAnimationSetting(CHARACTER* c, OBJECT* o)
{
    int action = rand() % 100;

    if (o->CurrentAction != PLAYER_STOP_MALE)
    {
        SetAction(&c->Object, PLAYER_STOP_MALE);
    }
    else
    {
        if (action < 80)
        {
            SetAction(&c->Object, PLAYER_STOP_MALE);
        }
        else if (action < 85)
        {
            SetAction(&c->Object, PLAYER_CLAP1);
        }
        else if (action < 90)
        {
            SetAction(&c->Object, PLAYER_CHEER1);
        }
        else if (action < 95)
        {
            SetAction(&c->Object, PLAYER_SEE1);
        }
        else if (action < 100)
        {
            SetAction(&c->Object, PLAYER_UNKNOWN1);
        }

        int TextIndex = 0;
        if (gMapManager.WorldActive == WD_2DEVIAS)
        {
            int iTextIndices[]  = {904, 905};
            int iNumTextIndices = 2;

            static int s_iTextIndex = iTextIndices[0];
            if (o->CurrentAction != o->PriorAction)
                s_iTextIndex = iTextIndices[rand() % iNumTextIndices];
            TextIndex = s_iTextIndex;
        }
        else if (gMapManager.WorldActive == WD_0LORENCIA)
        {
            int        iTextIndices[]  = {823};
            int        iNumTextIndices = 1;
            static int s_iTextIndex    = iTextIndices[0];
            if (o->CurrentAction != o->PriorAction)
                s_iTextIndex = iTextIndices[rand() % iNumTextIndices];
            TextIndex = s_iTextIndex;
        }

        wchar_t szText[512];
        mu_swprintf_s(szText, std::size(szText), L"%ls", I18N::Game::Lookup(TextIndex));
        UI::Chat::CreateChat(c->ID, szText, c);
    }
}

void PlayerStopAnimationSetting(CHARACTER* c, OBJECT* o)
{
    if (o->CurrentAction == PLAYER_DIE1 || o->CurrentAction == PLAYER_DIE2)
    {
        if (!c->Blood)
        {
            c->Blood = true;
            CreateBlood(o);
        }
        return;
    }

    if (o->CurrentAction < PLAYER_WALK_MALE ||
        (o->CurrentAction >= PLAYER_PROVOCATION && o->CurrentAction <= PLAYER_CHEERS) ||
        (o->CurrentAction >= PLAYER_IDLE1_DARKHORSE && o->CurrentAction <= PLAYER_IDLE2_DARKHORSE) ||
        ((o->CurrentAction >= PLAYER_SKILL_THRUST && o->CurrentAction <= PLAYER_RAGE_FENRIR_ATTACK_RIGHT) &&
         !(o->CurrentAction >= PLAYER_RAGE_FENRIR_RUN && o->CurrentAction <= PLAYER_RAGE_FENRIR_RUN_ONE_LEFT) &&
         !(o->CurrentAction >= PLAYER_RAGE_UNI_RUN && o->CurrentAction <= PLAYER_RAGE_UNI_STOP_ONE_RIGHT)) ||
        o->CurrentAction == PLAYER_STOP_RAGEFIGHTER ||
        (o->CurrentAction >= PLAYER_ATTACK_FIST && o->CurrentAction <= PLAYER_SHOCK &&
         o->CurrentAction != PLAYER_WALK_TWO_HAND_SWORD_TWO && o->CurrentAction != PLAYER_RUN_TWO_HAND_SWORD_TWO &&
         o->CurrentAction != PLAYER_FLY_RIDE && o->CurrentAction != PLAYER_FLY_RIDE_WEAPON &&
         o->CurrentAction != PLAYER_SKILL_HELL_BEGIN && o->CurrentAction != PLAYER_DARKLORD_WALK &&
         o->CurrentAction != PLAYER_RUN_RIDE_HORSE &&
         (o->CurrentAction < PLAYER_FENRIR_RUN || o->CurrentAction > PLAYER_FENRIR_RUN_ONE_LEFT_ELF) &&
         o->CurrentAction != PLAYER_RECOVER_SKILL))

        SetPlayerStop(c);

    if (o->CurrentAction == PLAYER_SKILL_HELL_BEGIN)
    {
        o->AnimationFrame = 0;
    }
}

namespace
{
void SelectIdleMonsterAction(CHARACTER* character, OBJECT* object)
{
    if (object->CurrentAction == MONSTER01_DIE)
    {
        if (!character->Blood)
        {
            character->Blood = true;
            CreateBlood(object);
        }
        return;
    }

    switch (object->CurrentAction)
    {
        case MONSTER01_STOP2:
        case MONSTER01_SHOCK:
        case MONSTER01_ATTACK1:
        case MONSTER01_ATTACK2:
        case MONSTER01_ATTACK3:
        case MONSTER01_ATTACK4:
        case MONSTER01_ATTACK5:
            SetAction(object, MONSTER01_STOP1);
            break;
    }

    if (object->CurrentAction != MONSTER01_APEAR)
        return;
    if (object->Type != MODEL_MAYA_HAND_LEFT && object->Type != MODEL_MAYA_HAND_RIGHT &&
        object->Type != MODEL_SELUPAN)
        return;

    // Selupan's appearance clip explicitly changes CurrentAction before SetAction.
    if (object->Type == MODEL_SELUPAN)
        object->CurrentAction = MONSTER01_STOP1;
    SetAction(object, MONSTER01_STOP1);
}

enum class IdleAlternateBlock
{
    Never,
    DuringFirstAlternate,
    DuringFirstOrSecondAlternate,
    DuringAnyAlternate
};

struct NpcIdleRule
{
    int modelType;
    int rollRange;
    int idleThreshold;
    int idleAction;
    int firstAlternate;
    int numberOfAlternates;
    IdleAlternateBlock blockAlternate = IdleAlternateBlock::Never;
};

// A blocked alternate still consumes the primary roll, matching the source animation cadence.
constexpr NpcIdleRule kNpcIdleRules[] = {
    {MODEL_SMITH,                       16, 12, 0, 1, 2},
    {MODEL_SCIENTIST,                   16, 12, 0, 1, 2},
    {MODEL_ELBELAND_SILVIA,              5,  4, 0, 1, 1, IdleAlternateBlock::DuringFirstAlternate},
    {MODEL_ELBELAND_RHEA,                5,  4, 0, 1, 1, IdleAlternateBlock::DuringFirstAlternate},
    {MODEL_NPC_DEVIN,                    5,  4, 0, 1, 1},
    {MODEL_SEED_MASTER,                  3,  2, 0, 1, 3, IdleAlternateBlock::DuringAnyAlternate},
    {MODEL_SEED_INVESTIGATOR,            3,  2, 0, 1, 1, IdleAlternateBlock::DuringFirstAlternate},
    {MODEL_LITTLESANTA,                  5,  2, 0, 2, 3},
    {MODEL_LITTLESANTA + 1,              5,  2, 0, 2, 3},
    {MODEL_LITTLESANTA + 2,              5,  2, 0, 2, 3},
    {MODEL_LITTLESANTA + 3,              5,  2, 0, 2, 3},
    {MODEL_LITTLESANTA + 4,              5,  2, 1, 2, 3},
    {MODEL_LITTLESANTA + 5,              5,  2, 1, 2, 3},
    {MODEL_LITTLESANTA + 6,              5,  2, 1, 2, 3},
    {MODEL_LITTLESANTA + 7,              5,  2, 1, 2, 3},
    {MODEL_XMAS2008_SANTA_NPC,            3,  2, 0, 1, 2, IdleAlternateBlock::DuringFirstOrSecondAlternate},
    {MODEL_GAMBLE_NPC_MOSS,              5,  4, 0, 1, 1, IdleAlternateBlock::DuringFirstAlternate},
    {MODAL_GENS_NPC_DUPRIAN,             5,  4, 0, 1, 2},
    {MODAL_GENS_NPC_BARNERT,             5,  4, 0, 1, 2},
    {MODEL_UNITEDMARKETPLACE_RAUL,       5,  4, 0, 1, 2},
    {MODEL_UNITEDMARKETPLACE_JULIA,      5,  4, 0, 1, 2},
    {MODEL_UNITEDMARKETPLACE_CHRISTIN,   5,  3, 0, 1, 2},
    {MODEL_KARUTAN_NPC_REINA,            5,  3, 0, 1, 2},
    {MODEL_KARUTAN_NPC_VOLVO,            5,  4, 0, 1, 1},
    {MODEL_LUCKYITEM_NPC,                5,  4, 0, 1, 1, IdleAlternateBlock::DuringFirstAlternate},
};

constexpr auto BuildNpcIdleIndex()
{
    std::array<std::uint8_t, MAX_MODELS> index{};
    for (std::uint8_t slot = 0; slot < std::size(kNpcIdleRules); ++slot)
        index[kNpcIdleRules[slot].modelType] = slot + 1;
    return index;
}
constexpr auto kNpcIdleIndex = BuildNpcIdleIndex();

bool IsNpcAlternateBlocked(int currentAction, IdleAlternateBlock block)
{
    switch (block)
    {
        case IdleAlternateBlock::Never:
            return false;
        case IdleAlternateBlock::DuringFirstAlternate:
            return currentAction == 1;
        case IdleAlternateBlock::DuringFirstOrSecondAlternate:
            return currentAction == 1 || currentAction == 2;
        case IdleAlternateBlock::DuringAnyAlternate:
            return currentAction != 0;
    }
    return false;
}

void SelectIdleNpcAction(OBJECT* object)
{
    const int type = object->Type;
    if (type >= MODEL_FACE && type <= MODEL_FACE + 6)
        return;

    if (type == MODEL_WEDDING_NPC)
    {
        const bool showAlternate = (rand() % 16 < 4) && object->SubType == 0;
        const int action = showAlternate ? 1 : 0;
        SetAction(object, action);
        object->SubType = action;
        return;
    }

    if (type == MODEL_XMAS2008_SNOWMAN_NPC)
    {
        SetAction(object, 0);
        return;
    }

    const int index = type >= 0 && type < MAX_MODELS ? kNpcIdleIndex[type] : 0;
    if (index == 0)
    {
        SetAction(object, rand() % 2);
        return;
    }

    const auto& rule = kNpcIdleRules[index - 1];
    if (rand() % rule.rollRange < rule.idleThreshold ||
        IsNpcAlternateBlocked(object->CurrentAction, rule.blockAlternate))
    {
        SetAction(object, rule.idleAction);
        return;
    }

    int action = rule.firstAlternate;
    if (rule.numberOfAlternates > 1)
        action += rand() % rule.numberOfAlternates;
    SetAction(object, action);
}
}

void EtcStopAnimationSetting(CHARACTER* character, OBJECT* object)
{
    constexpr int kDungeonIronStickTrapModel = 40;

    if (object->Type == MODEL_WARCRAFT)
        object->CurrentAction = 1;
    else if (battleCastle::StopBattleCastleMonster(character, object))
        CharacterAnimation(character, object);
    else if (gMapManager.WorldActive == WD_1DUNGEON && object->Type == kDungeonIronStickTrapModel)
        SetAction(&character->Object, 0);
    else if (object->Type >= MODEL_MONSTER01 && object->Type < MODEL_MONSTER_END)
        SelectIdleMonsterAction(character, object);
    else
        SelectIdleNpcAction(object);
}

void AnimationCharacter(CHARACTER* c, OBJECT* o, BMD* b)
{
    bool bEventNpc = false;
    if (o->Kind == KIND_NPC && (gMapManager.WorldActive == WD_0LORENCIA || gMapManager.WorldActive == WD_2DEVIAS) &&
        o->Type == MODEL_PLAYER && (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3))
    {
        if (gMapManager.WorldActive == WD_0LORENCIA)
        {
            Vector(0.f, 0.f, 90.f, o->Angle);
        }
        else
        {
            Vector(0.f, 0.f, 0.f, o->Angle);
        }

        bEventNpc = true;
    }

    OnlyNpcChatProcess(c, o);

    bool Play = CharacterAnimation(c, o);

    if (!Play)
    {
        c->LongRangeAttack = -1;
        c->Foot[0]         = false;
        c->Foot[1]         = false;
        if (o->Type == MODEL_PLAYER)
        {
            if (bEventNpc)
            {
                PlayerNpcStopAnimationSetting(c, o);
            }
            else
            {
                PlayerStopAnimationSetting(c, o);
            }
        }
        else
        {
            EtcStopAnimationSetting(c, o);
        }
        if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
            PlayMonsterSound(o);

        if (o->Type == MODEL_WARCRAFT)
        {
            o->AnimationFrame = 8.f;
        }
    }

    switch (o->Type)
    {
        case MODEL_DEVIAS_TRADER:
            if (b->CurrentAnimationFrame == b->Actions[o->CurrentAction].NumAnimationKeys - 1)
            {
                if (rand_fps_check(32))
                    SetAction(o, 1);
                else
                    SetAction(o, 0);
            }
            break;
        case MODEL_RABBIT:
            if (o->CurrentAction <= 1 && b->CurrentAnimationFrame == b->Actions[o->CurrentAction].NumAnimationKeys - 1)
            {
                if (rand_fps_check(10))
                    SetAction(o, 1);
                else
                    SetAction(o, 0);
            }
            break;
    }
}

namespace
{
struct WeaponBlurStyle
{
    int firstHand;
    int secondHand;
    int modelType;
    int itemLevel;
    int shape = 0;
    int mapping = 0;
};

bool ApplySkillWeaponBlur(const OBJECT* o, WeaponBlurStyle& style)
{
    auto& Type = style.modelType;
    auto& BlurType = style.shape;
    auto& BlurMapping = style.mapping;
    if (o->CurrentAction == PLAYER_ATTACK_ONE_FLASH || o->CurrentAction == PLAYER_ATTACK_RUSH)
    {
        BlurType    = 1;
        BlurMapping = 2;
    }
    else if (o->CurrentAction == PLAYER_ATTACK_SKILL_SWORD1 || o->CurrentAction == PLAYER_ATTACK_SKILL_SWORD2 ||
             o->CurrentAction == PLAYER_ATTACK_SKILL_SWORD3 || o->CurrentAction == PLAYER_ATTACK_SKILL_SWORD4)
    {
        // SWORD1 is Falling Slash: it was missing here, so a sword-wielder's Falling Slash
        // got no trail while Lunge/Uppercut/Cyclone (SWORD2/3/4) and Slash (SWORD5, below) did.
        BlurType = 1;
        if (Type == MODEL_LIGHTING_SWORD || Type == MODEL_DARK_REIGN_BLADE || Type == MODEL_RUNE_BLADE)
            BlurMapping = 1;
        else
            BlurMapping = 2;
    }
    else if (o->CurrentAction == PLAYER_ATTACK_STRIKE)
    {
        BlurType    = 1;
        BlurMapping = 2;
    }
    else if (o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB ||
             o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_UNI ||
             o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_DINO ||
             o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_FENRIR)
    {
        BlurType    = 1;
        BlurMapping = 1;
    }
    else if (o->CurrentAction == PLAYER_SKILL_BLOW_OF_DESTRUCTION && o->AnimationFrame >= 2.f &&
             o->AnimationFrame <= 8.f)
    {
        BlurType    = 1;
        BlurMapping = 2;
    }
    else if (o->CurrentAction == PLAYER_ATTACK_SKILL_SWORD5)
    {
        BlurType = 1;
        if (Type == MODEL_CRYSTAL_SWORD)
            BlurMapping = 1;
        else
            BlurMapping = 2;
    }
    else
        return false;
    return true;
}

void ApplyOrdinaryWeaponBlur(const OBJECT* o, WeaponBlurStyle& style)
{
    auto& Type = style.modelType;
    auto& BlurType = style.shape;
    auto& BlurMapping = style.mapping;
    if (Type >= MODEL_SWORD && Type < MODEL_SWORD + MAX_ITEM_INDEX)
    {
        if ((o->CurrentAction >= PLAYER_ATTACK_SWORD_RIGHT1 &&
             o->CurrentAction <= PLAYER_ATTACK_TWO_HAND_SWORD3) ||
            o->CurrentAction == PLAYER_ATTACK_TWO_HAND_SWORD_TWO)
        {
            BlurType = 1;
            if (Type == MODEL_DARK_BREAKER)
            {
                BlurMapping = 6;
            }
            else if (o->CurrentAction == PLAYER_ATTACK_TWO_HAND_SWORD3 ||
                     o->CurrentAction == PLAYER_ATTACK_TWO_HAND_SWORD_TWO)
            {
                if (Type == MODEL_SWORD_DANCER)
                    BlurMapping = 2;
                else
                    BlurMapping = 1;
            }
        }
    }
    else if (Type == MODEL_TOMAHAWK || Type >= MODEL_BATTLE_AXE && Type < MODEL_MACE + MAX_ITEM_INDEX)
    {
        if (o->CurrentAction >= PLAYER_ATTACK_SKILL_SWORD1 && o->CurrentAction <= PLAYER_ATTACK_SKILL_SWORD5)
        {
            BlurType    = 1;
            BlurMapping = 2;
        }
    }
    else if (Type >= MODEL_SPEAR && Type < MODEL_SPEAR + MAX_ITEM_INDEX)
    {
        if (o->CurrentAction >= PLAYER_ATTACK_SPEAR1 && o->CurrentAction <= PLAYER_ATTACK_SCYTHE3)
        {
            BlurType = 3;
            if (Type == MODEL_DRAGON_SPEAR)
            {
                BlurType    = 1;
                BlurMapping = 0;
            }
            else if (o->CurrentAction == PLAYER_ATTACK_SCYTHE3)
                BlurMapping = 1;
        }
    }
}

void ApplyMonsterWeaponBlur(const CHARACTER* c, const OBJECT* o, WeaponBlurStyle& style)
{
    auto& Hand = style.firstHand;
    auto& Hand2 = style.secondHand;
    auto& Type = style.modelType;
    auto& Level = style.itemLevel;
    auto& BlurType = style.shape;
    auto& BlurMapping = style.mapping;
    if (c->MonsterIndex == MONSTER_MEGA_CRUST || c->MonsterIndex == MONSTER_ALPHA_CRUST ||
        c->MonsterIndex == MONSTER_OMEGA_WING)
    {
        if (o->CurrentAction >= MONSTER01_ATTACK1 && o->CurrentAction <= MONSTER01_ATTACK2)
        {
            BlurType    = 1;
            BlurMapping = 6;
        }
    }
    else if (o->Type == MODEL_AEGIS)
    {
        if (o->CurrentAction == MONSTER01_ATTACK1)
        {
            BlurType    = 5;
            BlurMapping = 2;
            Hand        = 0;
            Hand2       = 1;
        }
    }
    else if (o->Type == MODEL_DEATH_CENTURION)
    {
        if (o->CurrentAction >= MONSTER01_ATTACK1 && o->CurrentAction <= MONSTER01_ATTACK2)
        {
            BlurType    = 4;
            BlurMapping = 0;
            Level       = 99;
        }
    }
    else if (o->Type == MODEL_SHRIKER)
    {
        if (o->CurrentAction >= MONSTER01_ATTACK1 && o->CurrentAction <= MONSTER01_ATTACK2)
        {
            if (o->SubType == 9)
            {
                BlurType    = 1;
                BlurMapping = 2;
            }
            else
            {
                BlurType    = 1;
                BlurMapping = 0;
                Level       = 99;
                Type        = 0;
            }
        }
    }
    else if (Type >= MODEL_SWORD && Type < MODEL_SWORD + MAX_ITEM_INDEX)
    {
        if (o->CurrentAction >= MONSTER01_ATTACK1 && o->CurrentAction <= MONSTER01_ATTACK2)
            BlurType = 1;
    }
}

void GetWeaponBlurEndpoints(int BlurType, vec3_t Pos1, vec3_t Pos2)
{
    switch (BlurType)
    {
        case 1:
            Vector(0.f, -20.f, 0.f, Pos1);
            break;
        case 2:
            Vector(0.f, -80.f, 0.f, Pos1);
            break;
        case 3:
            Vector(0.f, -100.f, 0.f, Pos1);
            break;
    }
    Vector(0.f, -120.f, 0.f, Pos2);

    if (BlurType == 4)
    {
        Vector(0.f, 0.f, 0.f, Pos1);
        Vector(0.f, -200.f, 0.f, Pos2);
    }
    else if (BlurType == 5)
    {
        Vector(0.f, 0.f, 0.f, Pos1);
        Vector(0.f, -20.f, 0.f, Pos2);
    }
}

void GetWeaponBlurColor(const WeaponBlurStyle& style, vec3_t Light)
{
    auto& Type = style.modelType;
    auto& Level = style.itemLevel;
    auto& BlurMapping = style.mapping;
    if (Type == MODEL_DOUBLE_BLADE || Type == MODEL_CHAOS_DRAGON_AXE || Type == MODEL_BILL_OF_BALROG)
    {
        Vector(1.f, 0.2f, 0.2f, Light);
    }
    else if (Level == 99)
    {
        Vector(0.3f, 0.2f, 1.f, Light);
    }
    else if (BlurMapping == 0)
    {
        if (Level >= 7)
        {
            Vector(1.f, 0.6f, 0.2f, Light);
        }
        else if (Level >= 5)
        {
            Vector(0.2f, 0.4f, 1.f, Light);
        }
        else if (Level >= 3)
        {
            Vector(1.f, 0.2f, 0.2f, Light);
        }
        else
        {
            Vector(0.8f, 0.8f, 0.8f, Light);
        }
    }
    else
    {
        Vector(1.f, 1.f, 1.f, Light);
    }
}

void RenderInterpolatedWeaponBlur(CHARACTER* c, OBJECT* o, BMD* b, const WeaponBlurStyle& style,
                                  vec3_t Pos1, vec3_t Pos2, vec3_t Light)
{
    auto& Hand = style.firstHand;
    auto& Hand2 = style.secondHand;
    auto& BlurMapping = style.mapping;
    vec3_t p, p2;
    constexpr float inter = 10.f;
    // The trail spans backward over one animation slice and lays its points along it.
    // Scaling that slice by FPS_ANIMATION_FACTOR (REFERENCE_FPS / FPS) collapses it at
    // high frame rates - the points pile onto a single weapon position and the streak
    // disappears. Span a fixed PlaySpeed slice so the trail renders the same at any FPS.
    const float playSpeed           = b->Actions[b->CurrentAction].PlaySpeed;
    float       animationFrame      = o->AnimationFrame - playSpeed;
    const float priorAnimationFrame = o->PriorAnimationFrame;
    const float animationSpeed      = playSpeed / inter;
    for (int i = 0; i < (int)(inter); ++i)
    {
        b->Animation(BoneTransform, animationFrame, priorAnimationFrame, o->PriorAction, o->Angle,
                     o->HeadAngle);

        b->TransformPosition(BoneTransform[c->Weapon[Hand].LinkBone], Pos1, p, false);
        b->TransformPosition(BoneTransform[c->Weapon[Hand2].LinkBone], Pos2, p2, false);

        if (o->Type == MODEL_AEGIS && i % 2)
        {
            // Ambient per-frame flame emitter during a swing: fps-gate it so
            // the fire-trail density stays constant over real time (raw
            // CreateParticle here piled up ~2.4x/6x more flames at 60/144fps).
            CreateParticleFpsChecked(BITMAP_FIRE + 3, p2, o->Angle, Light, 12);
        }

        if (c->Weapon[0].Type != -1 || c->Weapon[1].Type != -1)
            CreateBlur(c, p, p2, Light, BlurMapping, true);

        animationFrame += animationSpeed;
    }
}

void RenderWeaponBlur(CHARACTER* c, OBJECT* o, BMD* b, const WeaponBlurStyle& style)
{
    auto& Hand = style.firstHand;
    auto& Hand2 = style.secondHand;
    auto& Type = style.modelType;
    auto& BlurMapping = style.mapping;
    vec3_t Pos1, Pos2, Light;
    vec3_t p, p2;
    GetWeaponBlurEndpoints(style.shape, Pos1, Pos2);
    GetWeaponBlurColor(style, Light);

    if ((o->Type != MODEL_PLAYER || Type == MODEL_KATACHE || Type == MODEL_GLADIUS ||
         Type == MODEL_SWORD_OF_SALAMANDER || Type == MODEL_LEGENDARY_SWORD || Type == MODEL_SERPENT_SPEAR) &&
        o->Type != MODEL_AEGIS && o->Type != MODEL_DEATH_CENTURION && o->Type != MODEL_SHRIKER)
    {
        b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], Pos1, p, true);
        b->TransformPosition(o->BoneTransform[c->Weapon[Hand2].LinkBone], Pos2, p2, true);
        CreateBlur(c, p, p2, Light, BlurMapping);
    }
    else if (g_CMonkSystem.IsSwordformGloves(Type))
    {
        g_CMonkSystem.MoveBlurEffect(c, o, b);
    }
    else
    {
        RenderInterpolatedWeaponBlur(c, o, b, style, Pos1, Pos2, Light);
    }
}

void RenderMapSpecificWeaponBlur(CHARACTER* c, OBJECT* o, BMD* b)
{
    M31HuntingGround::MoveHuntingGroundBlurEffect(c, o, b);
    M34CryingWolf2nd::MoveCryingWolf2ndBlurEffect(c, o, b);
    M34CryWolf1st::MoveCryWolf1stBlurEffect(c, o, b);
    M33Aida::MoveAidaBlurEffect(c, o, b);
    M37Kanturu1st::MoveKanturu1stBlurEffect(c, o, b);
    M38Kanturu2nd::Move_Kanturu2nd_BlurEffect(c, o, b);
    M39Kanturu3rd::MoveKanturu3rdBlurEffect(c, o, b);
    SEASON3A::CGM3rdChangeUp::Instance().MoveBalgasBarrackBlurEffect(c, o, b);
    g_CursedTemple->MoveBlurEffect(c, o, b);
    SEASON3B::GMNewTown::MoveBlurEffect(c, o, b);
    SEASON3C::GMSwampOfQuiet::MoveBlurEffect(c, o, b);

    TheMapProcess().MoveBlurEffect(c, o, b);
}

}

void CreateWeaponBlur(CHARACTER* character, OBJECT* object, BMD* model)
{
    if (!(object->AnimationFrame >= 3.f || object->CurrentAction == PLAYER_ATTACK_TWO_HAND_SWORD_TWO))
    {
        VectorCopy(object->Position, object->StartPosition);
        return;
    }

    const bool isPlayer = object->Type == MODEL_PLAYER;
    const bool usesLeftHand = isPlayer && (object->CurrentAction == PLAYER_ATTACK_SWORD_LEFT1 ||
                                           object->CurrentAction == PLAYER_ATTACK_SWORD_LEFT2);
    const int hand = usesLeftHand ? 1 : 0;
    const auto& weapon = character->Weapon[hand];
    WeaponBlurStyle style{hand, hand, weapon.Type, weapon.Level};
    if (isPlayer)
    {
        if (!ApplySkillWeaponBlur(object, style))
            ApplyOrdinaryWeaponBlur(object, style);
    }
    else
    {
        ApplyMonsterWeaponBlur(character, object, style);
    }

    if (style.shape > 0)
        RenderWeaponBlur(character, object, model, style);
    RenderMapSpecificWeaponBlur(character, object, model);
}

namespace
{
struct FinishedAttackScratch
{
    CHARACTER* character;
    OBJECT* object;
    BMD* model;
    vec3_t& relative;
    vec3_t& position;
    vec3_t& light;
    float& luminosity;
};

void FinishSummonLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, o->Light, 3, o);
}

void FinishRagefulBlowLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    {
        o->Weapon      = c->Weapon[0].Type - MODEL_SWORD;
        o->WeaponLevel = (BYTE)c->Weapon[0].Level;
        CreateEffect(MODEL_SKILL_FURY_STRIKE, o->Position, o->Angle, o->Light, 0, o, o->PKKey,
                     FindHotKey((c->Skill)));
        PlayBuffer(SOUND_FURY_STRIKE1);
    }
}

void FinishStrikeOfDestructionLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    o->Weapon      = c->Weapon[0].Type - MODEL_SWORD;
    o->WeaponLevel = (BYTE)c->Weapon[0].Level;
    Vector(0.f, 0.f, 0.f, o->Light);
    o->Light[0] = (float)(c->SkillX + 0.5f) * TERRAIN_SCALE;
    o->Light[1] = (float)(c->SkillY + 0.5f) * TERRAIN_SCALE;
    o->Light[2] = o->Position[2];
    CreateEffect(MODEL_BLOW_OF_DESTRUCTION, o->Position, o->Angle, o->Light, 0, o);
    PlayBuffer(SOUND_SKILL_BLOWOFDESTRUCTION);
}

void FinishFireSlashLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    o->Weapon      = c->Weapon[0].Type - MODEL_SWORD;
    o->WeaponLevel = (BYTE)c->Weapon[0].Level;
}

void FinishPowerSlashLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    o->Weapon      = c->Weapon[0].Type - MODEL_SWORD;
    o->WeaponLevel = (BYTE)c->Weapon[0].Level;
}

void FinishSwellLifeLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    {
        vec3_t Angle  = {0.0f, 0.0f, 0.0f};
        int    iCount = 36;
        for (int i = 0; i < iCount; ++i)
        {
            Angle[0] = -10.f;
            Angle[1] = 0.f;
            Angle[2] = i * 10.f;
            vec3_t Position;
            VectorCopy(o->Position, Position);
            Position[2] += 100.f;
            CreateJoint(BITMAP_JOINT_SPIRIT, Position, Position, Angle, 2, o, 60.f, 0, 0);

            if ((i % 20) == 0)
            {
                CreateEffect(BITMAP_MAGIC + 1, o->Position, Angle, o->Light, 4, o);
            }
        }
    }
        PlayBuffer(SOUND_SWELLLIFE);
}

void FinishStunLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    //            CreateEffect ( MODEL_STUN_STONE, o->Position, o->Angle, o->Light, 1 );
    CreateJoint(BITMAP_FLASH, o->Position, o->Position, o->Angle, 7, NULL);

    PlayBuffer(SOUND_BMS_STUN);
}

void FinishRemovalStunLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Position = scratch.position;
    {
        if (c->TargetCharacter != -1)
        {
            CHARACTER* tc = &CharactersClient[c->TargetCharacter];
            OBJECT*    to = &tc->Object;
            if (to != o)
            {
                VectorCopy(to->Position, Position);
                Position[2] += 1200.f;
                CreateJoint(BITMAP_FLASH, Position, Position, to->Angle, 0, to, 120.f);

                PlayBuffer(SOUND_BMS_STUN_REMOVAL);
            }
        }
    }
}

void FinishManaLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    {
        vec3_t Angle  = {0.0f, 0.0f, 0.0f};
        int    iCount = 36;

        for (int i = 0; i < iCount; ++i)
        {
            Angle[0] = -10.f;
            Angle[1] = 0.f;
            Angle[2] = i * 10.f;
            vec3_t Position;
            VectorCopy(o->Position, Position);
            Position[2] += 100.f;
            CreateJoint(BITMAP_JOINT_SPIRIT, Position, Position, Angle, 21, o, 60.f, 0, 0);
            if ((i % 20) == 0)
                CreateEffect(BITMAP_MAGIC + 1, o->Position, Angle, Light, 10, o);
        }
    }
        PlayBuffer(SOUND_BMS_MANA);
}

void FinishInvisibleLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    {
        if (c->TargetCharacter != -1)
        {
            CHARACTER* tc = &CharactersClient[c->TargetCharacter];
            OBJECT*    to = &tc->Object;

            DeleteJoint(MODEL_SPEARSKILL, to, 4);
            DeleteJoint(MODEL_SPEARSKILL, to, 9);
            //				if(to != o)
            //				{
            CreateEffect(BITMAP_MAGIC + 1, to->Position, to->Angle, to->Light, 6, to);
            PlayBuffer(SOUND_BMS_INVISIBLE);
            //				}
        }
    }
}

void FinishRemovalInvisibleLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Position = scratch.position;
    {
        if (c->TargetCharacter != -1)
        {
            CHARACTER* tc = &CharactersClient[c->TargetCharacter];
            OBJECT*    to = &tc->Object;

            if (to != o)
            {
                VectorCopy(to->Position, Position);
                Position[2] += 1200.f;
                CreateJoint(BITMAP_FLASH, Position, Position, to->Angle, 1, to, 120.f);

                PlayBuffer(SOUND_BMS_STUN_REMOVAL);
            }
        }
    }
}

void FinishRemovalBuffLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    {
        vec3_t Angle;
        vec3_t Position;
        VectorCopy(o->Position, Position);
        Position[2] += 100.f;

        std::list<eBuffState> bufflist;

        //debuff
        bufflist.push_back(eDeBuff_Poison);
        bufflist.push_back(eDeBuff_Freeze);
        bufflist.push_back(eDeBuff_Harden);
        bufflist.push_back(eDeBuff_Defense);
        bufflist.push_back(eDeBuff_Stun);
        bufflist.push_back(eDeBuff_Sleep);
        bufflist.push_back(eDeBuff_BlowOfDestruction);

        //buff
        bufflist.push_back(eBuff_Life);
        bufflist.push_back(eBuff_Attack);
        bufflist.push_back(eBuff_Defense);
        bufflist.push_back(eBuff_AddAG);
        bufflist.push_back(eBuff_Cloaking);
        bufflist.push_back(eBuff_AddSkill);
        bufflist.push_back(eBuff_WizDefense);
        bufflist.push_back(eBuff_AddCriticalDamage);
        bufflist.push_back(eBuff_CrywolfAltarOccufied);

        g_CharacterUnRegisterBuffList(o, bufflist);

        Vector(0.f, 0.f, 45.f, Angle);
        CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 5, o, 170.0f);
        Position[2] -= 10.f;
        Vector(0.f, 0.f, 135.f, Angle);
        CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 6, o, 170.0f);
        Position[2] -= 10.f;
        Vector(0.f, 0.f, 225.f, Angle);
        CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 7, o, 170.0f);

        Vector(0.f, 0.f, 90.f, Angle);
        CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 5, o, 170.0f);
        Position[2] -= 10.f;
        Vector(0.f, 0.f, 180.f, Angle);
        CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 6, o, 170.0f);
        Position[2] -= 10.f;
        Vector(0.f, 0.f, 270.f, Angle);
        CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 7, o, 170.0f);
    }

        PlayBuffer(SOUND_BMS_MAGIC_REMOVAL);
}

void FinishImproveAgLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    {
        vec3_t Angle = {-45.f, 0.f, 45.f};
        vec3_t Light = {1.f, 1.f, 1.f};
        vec3_t Position;

        Position[0] = o->Position[0] + sinf(45 * 0.1f) * 80.f;
        Position[1] = o->Position[1] + cosf(45 * 0.1f) * 80.f;
        Position[2] = o->Position[2] + 300;
        CreateJoint(BITMAP_JOINT_HEALING, Position, Position, Angle, 10, o, 15.f);
        Angle[2] = 405.f;
        CreateJoint(BITMAP_JOINT_HEALING, Position, Position, Angle, 10, o, 15.f);

        Angle[2]    = 225.f;
        Position[0] = o->Position[0] + cosf(225 * 0.1f) * 80.f;
        Position[1] = o->Position[1] + sinf(225 * 0.1f) * 80.f;
        Position[2] = o->Position[2] + 300;
        CreateJoint(BITMAP_JOINT_HEALING, Position, Position, Angle, 10, o, 15.f);
        Angle[2] = 450.f;
        CreateJoint(BITMAP_JOINT_HEALING, Position, Position, Angle, 10, o, 15.f);
    }
        PlayBuffer(SOUND_SWELLLIFE);
}

void FinishAddCriticalLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    Vector(0.f, 0.f, 0.f, p);
    Vector(1.f, 0.6f, 0.3f, Light);
    if (c->Weapon[0].Type != MODEL_ARROWS)
    {
        b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
        CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 0);
    }
    if (c->Weapon[1].Type != MODEL_BOLT &&
        (c->Weapon[1].Type < MODEL_SHIELD || c->Weapon[1].Type >= MODEL_SHIELD + MAX_ITEM_INDEX))
    {
        b->TransformPosition(o->BoneTransform[c->Weapon[1].LinkBone], p, Position, true);
        CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 1);
    }
    PlayBuffer(SOUND_CRITICAL, o);
}

void FinishPartyTeleportLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, o->Light, 2, o);
    CreateEffect(MODEL_CIRCLE_LIGHT, o->Position, o->Angle, o->Light, 3);

    PlayBuffer(SOUND_PART_TELEPORT, o);
}

void FinishThunderStrikeLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    CalcAddPosition(o, 0.f, -90.f, -50.f, Position);
    if (o->CurrentAction == PLAYER_ATTACK_RIDE_ATTACK_FLASH)
    {
        Position[2] += 80.f;
    }
    else if (o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_FLASH)
    {
        Position[2] += 40.f;
    }

    CreateEffect(BITMAP_FLARE_FORCE, Position, o->Angle, o->Light, 0, o);

    PlayBuffer(SOUND_ELEC_STRIKE, o);
}

void FinishRiderLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    CreateEffect(BITMAP_SHOTGUN, o->Position, o->Angle, o->Light, 0, o, o->PKKey, CurrentSkill);

    PlayBuffer(SOUND_SKILL_SWORD3);
}

void FinishTwistingSlashLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    o->Weapon      = c->Weapon[0].Type - MODEL_SWORD;
    o->WeaponLevel = (BYTE)c->Weapon[0].Level;
    CreateEffect(MODEL_SKILL_WHEEL1, o->Position, o->Angle, o->Light, 0, o, o->PKKey,
                 FindHotKey((c->Skill)));

    if (SceneFlag != LOG_IN_SCENE)
        PlayBuffer(SOUND_SKILL_SWORD4);

    c->PostMoveProcess_Active(g_iLimitAttackTime);
}

void FinishHellFireLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, o->Light, 0, o, o->PKKey, FindHotKey((c->Skill)));
    CreateEffect(MODEL_CIRCLE_LIGHT, o->Position, o->Angle, o->Light);

    if (gMapManager.InHellas() == true)
    {
        AddWaterWave((c->PositionX), (c->PositionY), 2, -1500);
    }

    PlayBuffer(SOUND_HELLFIRE);
}

void FinishNovaLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, o->Light, 1, o);
    StopBuffer(SOUND_NUKE1, true);
    PlayBuffer(SOUND_NUKE2);
}

void FinishDecayLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    Position[0] = (float)(c->SkillX + 0.5f) * TERRAIN_SCALE;
    Position[1] = (float)(c->SkillY + 0.5f) * TERRAIN_SCALE;
    Position[2] = RequestTerrainHeight(Position[0], Position[1]);

    Vector(0.8f, 0.5f, 0.1f, Light);
    CreateEffect(MODEL_FIRE, Position, o->Angle, Light, 6, NULL, 0);
    CreateEffect(MODEL_FIRE, Position, o->Angle, Light, 6, NULL, 0);
    PlayBuffer(SOUND_DEATH_POISON1);

    if (c == Hero)
    {
        ++CharacterMachine->PacketSerial;
    }
}

void FinishIceStormLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Light = scratch.light;
    {
        vec3_t TargetPosition, Pos;
        TargetPosition[0] = (float)(c->SkillX + 0.5f) * TERRAIN_SCALE;
        TargetPosition[1] = (float)(c->SkillY + 0.5f) * TERRAIN_SCALE;
        TargetPosition[2] = RequestTerrainHeight(TargetPosition[0], TargetPosition[1]);

        for (int i = 0; i < 10; ++i)
        {
            Pos[0] = TargetPosition[0];
            Pos[1] = TargetPosition[1];
            Pos[2] = TargetPosition[2] + (rand() % 50) * i;
            CreateEffect(MODEL_BLIZZARD, Pos, o->Angle, Light, 0, NULL, i + 1);
        }
        if (c == Hero)
        {
            ++CharacterMachine->PacketSerial;
        }

        PlayBuffer(SOUND_SUDDEN_ICE1);
    }
}

void FinishFlameLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Position = scratch.position;
    Position[0] = (float)(c->SkillX + 0.5f) * TERRAIN_SCALE;
    Position[1] = (float)(c->SkillY + 0.5f) * TERRAIN_SCALE;
    Position[2] = RequestTerrainHeight(Position[0], Position[1]);
    CreateEffect(BITMAP_FLAME, Position, o->Angle, o->Light, 0, o, o->PKKey, FindHotKey(AT_SKILL_FLAME));

    if (c == Hero)
    {
        ++CharacterMachine->PacketSerial;
    }
    if (SceneFlag != LOG_IN_SCENE)
        PlayBuffer(SOUND_FLAME);
}

void FinishStormLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Light = scratch.light;
    CreateEffect(MODEL_STORM, o->Position, o->Angle, Light, 0, o, o->PKKey, FindHotKey(AT_SKILL_STORM));
    PlayBuffer(SOUND_STORM);
}

void FinishFireScreamLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    {
        int     SkillIndex = FindHotKey((c->Skill));
        OBJECT* pObj       = o;
        vec3_t  ap, P, dp;
        float   BkO = pObj->Angle[2];

        VectorCopy(pObj->Position, ap);
        CreateEffect(MODEL_DARK_SCREAM, pObj->Position, pObj->Angle, pObj->Light, 0, pObj, pObj->PKKey,
                     SkillIndex);
        CreateEffect(MODEL_DARK_SCREAM_FIRE, pObj->Position, pObj->Angle, pObj->Light, 0, pObj, pObj->PKKey,
                     SkillIndex);

        Vector(80.f, 0.f, 0.f, P);

        pObj->Angle[2] += 10.f;

        AngleMatrix(pObj->Angle, pObj->Matrix);
        VectorRotate(P, pObj->Matrix, dp);
        VectorAdd(dp, pObj->Position, pObj->Position);
        CreateEffect(MODEL_DARK_SCREAM, pObj->Position, pObj->Angle, pObj->Light, 0, pObj, pObj->PKKey,
                     SkillIndex);
        CreateEffect(MODEL_DARK_SCREAM_FIRE, pObj->Position, pObj->Angle, pObj->Light, 0, pObj, pObj->PKKey,
                     SkillIndex);

        VectorCopy(ap, pObj->Position);
        VectorCopy(pObj->Position, ap);
        Vector(-80.f, 0.f, 0.f, P);
        pObj->Angle[2] -= 20.f;

        AngleMatrix(pObj->Angle, pObj->Matrix);
        VectorRotate(P, pObj->Matrix, dp);
        VectorAdd(dp, pObj->Position, pObj->Position);
        CreateEffect(MODEL_DARK_SCREAM, pObj->Position, pObj->Angle, pObj->Light, 0, pObj, pObj->PKKey,
                     SkillIndex);
        CreateEffect(MODEL_DARK_SCREAM_FIRE, pObj->Position, pObj->Angle, pObj->Light, 0, pObj, pObj->PKKey,
                     SkillIndex);
        VectorCopy(ap, pObj->Position);
        pObj->Angle[2] = BkO;

        if ((c->Helper.Type >= MODEL_HORN_OF_UNIRIA && c->Helper.Type <= MODEL_DARK_HORSE_ITEM) && !c->SafeZone)
        {
            SetAction(o, PLAYER_ATTACK_RIDE_STRIKE);
        }
        else if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone)
        {
            SetAction(o, PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE);
        }
        else
        {
            SetAction(o, PLAYER_ATTACK_STRIKE);
        }

        PlayBuffer(SOUND_FIRE_SCREAM);
    }
}

void FinishFlashLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    CalcAddPosition(o, -20.f, -90.f, 100.f, Position);
    CreateEffect(BITMAP_BOSS_LASER, Position, o->Angle, Light, 0, o, o->PKKey, FindHotKey(AT_SKILL_FLASH));
    PlayBuffer(SOUND_FLASH);
}

void FinishBlastLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Position = scratch.position;
    Position[0] = (float)(c->SkillX + 0.5f) * TERRAIN_SCALE;
    Position[1] = (float)(c->SkillY + 0.5f) * TERRAIN_SCALE;
    Position[2] = RequestTerrainHeight(Position[0], Position[1]);
    {
        int SkillIndex = FindHotKey((c->Skill));
        CreateEffect(MODEL_SKILL_BLAST, Position, o->Angle, o->Light, 0, o, o->PKKey, SkillIndex);
        CreateEffect(MODEL_SKILL_BLAST, Position, o->Angle, o->Light, 0, o, o->PKKey, SkillIndex);
    }

    if (c == Hero)
    {
        ++CharacterMachine->PacketSerial;
    }
}

void FinishInfernoLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    CreateInferno(o->Position);
    CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light, 0, o, o->PKKey,
                 FindHotKey(c->Skill));

    if (c == Hero)
    {
        ++CharacterMachine->PacketSerial;
    }
}

void FinishEvilSpiritLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    vec3_t Position;
    VectorCopy(o->Position, Position);
    Position[2] += 100.f;

    for (int i = 0; i < 4; i++)
    {
        vec3_t Angle;
        Vector(0.f, 0.f, i * 90.f, Angle);

        int SkillIndex = FindHotKey((c->Skill));
        CreateJoint(BITMAP_JOINT_SPIRIT, Position, o->Position, Angle, 0, o, 80.f, o->PKKey, SkillIndex,
                    o->m_bySkillSerialNum);
        CreateJoint(BITMAP_JOINT_SPIRIT, Position, o->Position, Angle, 0, o, 20.f);
    }
    if (c == Hero)
    {
        ++CharacterMachine->PacketSerial;
    }
    PlayBuffer(SOUND_EVIL);
}

void FinishPlasmaStormFenrirLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Position = scratch.position;
    {
        PlayBuffer(SOUND_FENRIR_SKILL);
        CHARACTER* p_temp_c;
        OBJECT*    p_o[MAX_FENRIR_SKILL_MONSTER_NUM];
        int        iMonsterNum = 0;

        for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
        {
            p_temp_c = &CharactersClient[i];

            if (p_temp_c->Object.Live == TRUE && p_temp_c->Object.Kind == KIND_MONSTER &&
                p_temp_c->Object.CurrentAction != MONSTER01_DIE)
            {
                float dx        = c->Object.Position[0] - p_temp_c->Object.Position[0];
                float dy        = c->Object.Position[1] - p_temp_c->Object.Position[1];
                float fDistance = sqrtf(dx * dx + dy * dy) / TERRAIN_SCALE;
                if (fDistance <= gSkillManager.GetSkillDistance(AT_SKILL_PLASMA_STORM_FENRIR))
                {
                    p_o[iMonsterNum] = &p_temp_c->Object;
                    iMonsterNum++;
                }
            }
            else if (p_temp_c->Object.Live == TRUE && p_temp_c->Object.Kind == KIND_PLAYER &&
                     p_temp_c->Object.CurrentAction != PLAYER_DIE1)
            {
                if (CheckAttack_Fenrir(p_temp_c) == true && CInput::Instance().IsKeyDown(VK_LCONTROL))
                {
                    float dx        = c->Object.Position[0] - p_temp_c->Object.Position[0];
                    float dy        = c->Object.Position[1] - p_temp_c->Object.Position[1];
                    float fDistance = sqrtf(dx * dx + dy * dy) / TERRAIN_SCALE;
                    if (fDistance <= gSkillManager.GetSkillDistance(AT_SKILL_PLASMA_STORM_FENRIR))
                    {
                        p_o[iMonsterNum] = &p_temp_c->Object;
                        iMonsterNum++;
                    }
                }
            }

            if (iMonsterNum >= 10)
                break;
        }

        vec3_t vAngle;
        int    iAngle = rand() % 360;

        if (c->m_iFenrirSkillTarget != -1 && c->m_iFenrirSkillTarget < MAX_CHARACTERS_CLIENT)
        {
            CHARACTER* p_tc       = &CharactersClient[c->m_iFenrirSkillTarget];
            OBJECT*    p_to       = &p_tc->Object;
            auto       fenrirType = GetFenrirType(c);

            for (int j = 0; j < 2; j++)
            {
                CalcAddPosition(o, 0.f, -140.f, 130.f, Position);
                Vector((float)(rand() % 360), 0.0f, (float)(rand() % 360), vAngle);

                CreateJoint(MODEL_FENRIR_SKILL_THUNDER, Position, p_to->Position, vAngle, 0 + fenrirType, p_to,
                            100.f);
                CreateJoint(MODEL_FENRIR_SKILL_THUNDER, Position, p_to->Position, vAngle, 3 + fenrirType, p_to,
                            80.f);
            }

            for (int i = 0; i < iMonsterNum; i++)
            {
                for (int j = 0; j < 2; j++)
                {
                    CalcAddPosition(o, 0.f, -140.f, 130.f, Position);
                    Vector((float)(rand() % 360), 0.0f, (float)(rand() % 360), vAngle);

                    CreateJoint(MODEL_FENRIR_SKILL_THUNDER, Position, p_o[i]->Position, vAngle, 0 + fenrirType,
                                p_o[i], 100.f);
                    CreateJoint(MODEL_FENRIR_SKILL_THUNDER, Position, p_o[i]->Position, vAngle, 4 + fenrirType,
                                p_o[i], 80.f);
                }
            }

            for (int k = 0; k < 6; k++)
            {
                CalcAddPosition(o, 0.f, 10.f + (rand() % 40 - 20), 130.f, Position);
                Vector((float)(rand() % 360), 0.0f, (float)(rand() % 360), vAngle);
                CreateJoint(BITMAP_FLARE_FORCE, Position, Position, vAngle, 11 + fenrirType, NULL, 60.f);
            }
        }
    }
}

void FinishRushLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Light = scratch.light;
    CreateEffect(MODEL_SWORD_FORCE, o->Position, o->Angle, Light, 0, o);
    PlayBuffer(SOUND_BCS_RUSH);
}

void FinishOccupyLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Light = scratch.light;
    {
        CreateEffect(MODEL_SWORD_FORCE, o->Position, o->Angle, Light, 2, o);
        PlayBuffer(SOUND_BCS_RUSH);
    }
}

void FinishBrandOfSkillLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    Vector(0.f, 0.f, 0.f, p);
    Vector(1.f, 1.f, 1.f, Light);
    if (c->Weapon[0].Type != MODEL_ARROWS)
    {
        b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
        CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 0);
    }
    if (c->Weapon[1].Type != MODEL_BOLT &&
        (c->Weapon[1].Type < MODEL_SHIELD || c->Weapon[1].Type >= MODEL_SHIELD + MAX_ITEM_INDEX))
    {
        b->TransformPosition(o->BoneTransform[c->Weapon[1].LinkBone], p, Position, true);
        CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 1);
    }
    CreateEffect(MODEL_MANA_RUNE, o->Position, o->Angle, o->Light);

    PlayBuffer(SOUND_BCS_BRAND_OF_SKILL);
}

void FinishAliceBerserkerLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Light = scratch.light;
    Vector(1.0f, 0.1f, 0.2f, Light);
    CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, Light, 11, o);
    CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o->Position, o->Angle, Light, 0, o);
    CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT2, o->Position, o->Angle, Light, 0, o);
    PlayBuffer(SOUND_SKILL_BERSERKER);
}

void FinishAliceWeaknessLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Light = scratch.light;
    Vector(2.0f, 0.1f, 0.1f, Light);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 7.0f);
    Vector(2.0f, 0.4f, 0.3f, Light);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 2.0f);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 2, NULL, -1, 0, 0, 0, 1.0f);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 2, NULL, -1, 0, 0, 0, 0.2f);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 2, NULL, -1, 0, 0, 0, 0.1f);
    CreateEffect(MODEL_SUMMONER_CASTING_EFFECT2, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 0.6f);
    CreateEffect(MODEL_SUMMONER_CASTING_EFFECT22, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 0.6f);
    CreateEffect(MODEL_SUMMONER_CASTING_EFFECT222, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0,
                 0.6f);
    Vector(1.4f, 0.2f, 0.2f, Light);
    CreateEffect(BITMAP_SHINY + 6, o->Position, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 0.5f);
    CreateEffect(BITMAP_PIN_LIGHT, o->Position, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 1.f);
    PlayBuffer(SOUND_SKILL_WEAKNESS);
}

void FinishAliceEnervationLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    auto& Light = scratch.light;
    Vector(0.25f, 1.0f, 0.7f, Light);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 7.0f);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 2.0f);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 2, NULL, -1, 0, 0, 0, 1.0f);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 2, NULL, -1, 0, 0, 0, 0.2f);
    CreateEffect(BITMAP_MAGIC_ZIN, o->Position, o->Angle, Light, 2, NULL, -1, 0, 0, 0, 0.1f);
    CreateEffect(MODEL_SUMMONER_CASTING_EFFECT2, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 0.6f);
    CreateEffect(MODEL_SUMMONER_CASTING_EFFECT22, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 0.6f);
    CreateEffect(MODEL_SUMMONER_CASTING_EFFECT222, o->Position, o->Angle, Light, 1, NULL, -1, 0, 0, 0,
                 0.6f);
    CreateEffect(BITMAP_SHINY + 6, o->Position, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 0.5f);
    CreateEffect(BITMAP_PIN_LIGHT, o->Position, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 1.f);
    PlayBuffer(SOUND_SKILL_ENERVATION);
}

void FinishFlameStrikeLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    {
        //DeleteEffect(MODEL_EFFECT_FLAME_STRIKE, o, 0);
        CreateEffect(MODEL_EFFECT_FLAME_STRIKE, o->Position, o->Angle, o->Light, 0, o);
        PlayBuffer(SOUND_SKILL_FLAME_STRIKE);
    }
}

void FinishGiganticStormLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    {
        vec34_t Matrix;
        vec3_t  vAngle, vDirection, vPosition;
        float   fAngle;
        for (int i = 0; i < 5; ++i)
        {
            Vector(0.f, 200.f, 0.f, vDirection);
            fAngle = o->Angle[2] + i * 72.f;
            Vector(0.f, 0.f, fAngle, vAngle);
            AngleMatrix(vAngle, Matrix);
            VectorRotate(vDirection, Matrix, vPosition);
            VectorAdd(vPosition, o->Position, vPosition);

            CreateEffect(BITMAP_JOINT_THUNDER, vPosition, o->Angle, o->Light);
        }
        PlayBuffer(SOUND_SKILL_GIGANTIC_STORM);
    }
}

void FinishLightningShockLocalSkill(FinishedAttackScratch& scratch)
{
    auto* o = scratch.object;
    {
        // 				CHARACTER *tc = &CharactersClient[c->TargetCharacter];
        // 				OBJECT *to = &tc->Object;
        //
        // 				CreateEffect(MODEL_LIGHTNING_SHOCK, to->Position, to->Angle, to->Light, 2, to);
        vec3_t vLight;
        Vector(1.0f, 1.0f, 1.0f, vLight);

        CreateEffect(MODEL_LIGHTNING_SHOCK, o->Position, o->Angle, vLight, 0, o);
        PlayBuffer(SOUND_SKILL_LIGHTNING_SHOCK);
    }
}

void FinishKillingBlowLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    {
        o->Angle[2]       = CreateAngle2D(o->Position, c->TargetPosition);
        o->m_sTargetIndex = c->TargetCharacter;
    }
}

void FinishBeastUppercutLocalSkill(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    {
        o->m_sTargetIndex = c->TargetCharacter;
    }
}

void FinishTripleShotTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    CreateArrows(c, o, NULL, FindHotKey((c->Skill)), 1);
}

void FinishPenetrationTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    CreateArrows(c, o, NULL, FindHotKey((c->Skill)), 0, (c->Skill));
}

void FinishIceArrowTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    CreateArrows(c, o, NULL, FindHotKey((c->Skill)), 0, (c->Skill));
}

void FinishDeepimpactTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* to = &target->Object;
    CreateArrows(c, o, to, FindHotKey((c->Skill)), 0, (c->Skill));
    PlayBuffer(SOUND_BCS_DEEP_IMPACT);
}

void FinishHealingTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* to = &target->Object;
    CreateEffect(BITMAP_MAGIC + 1, to->Position, to->Angle, to->Light, 1, to);
}

void FinishDefenseTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* to = &target->Object;
    if (c->SkillSuccess)
    {
        if (g_isCharacterBuff(o, eBuff_Cloaking))
        {
            return;
        }

        CreateEffect(BITMAP_MAGIC + 1, to->Position, to->Angle, to->Light, 2, to);

        if (!g_isCharacterBuff(to, eBuff_Defense))
        {
            g_CharacterRegisterBuff(to, eBuff_Defense);

            for (int j = 0; j < 5; ++j)
            {
                CreateJoint(MODEL_SPEARSKILL, to->Position, to->Position, to->Angle, 4, to, 20.0f, -1,
                            0, 0, c->TargetCharacter);
            }
        }
        else if (!SearchJoint(MODEL_SPEARSKILL, to, 4) && !SearchJoint(MODEL_SPEARSKILL, to, 9))
        {
            for (int j = 0; j < 5; ++j)
            {
                CreateJoint(MODEL_SPEARSKILL, to->Position, to->Position, to->Angle, 4, to, 20.0f, -1,
                            0, 0, c->TargetCharacter);
            }
        }
    }
}

void FinishAttackTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* to = &target->Object;
    if (g_isCharacterBuff(o, eBuff_Cloaking))
        return;
    CreateEffect(BITMAP_MAGIC + 1, to->Position, to->Angle, to->Light, 3, to);
    if (c->SkillSuccess)
    {
        g_CharacterRegisterBuff(to, eBuff_Attack);
    }
}

void FinishIceTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Light = scratch.light;
    auto* to = &target->Object;
    CreateEffect(MODEL_ICE, to->Position, o->Angle, Light);

    for (int i = 0; i < 5; i++)
        CreateEffect(MODEL_ICE_SMALL, to->Position, o->Angle, o->Light);

    if (c->SkillSuccess)
    {
        if (!g_isCharacterBuff(to, eDeBuff_Freeze))
        {
            g_CharacterRegisterBuff(to, eDeBuff_Freeze);
        }
    }
    PlayBuffer(SOUND_ICE);
}

void FinishSoulBarrierTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* to = &target->Object;
    if (o->Type == MODEL_DARK_PHEONIX_SHIELD)
    {
        g_CharacterRegisterBuff(o, eBuff_WizDefense);
    }
    else
    {
        if (g_isCharacterBuff(to, eBuff_Cloaking))
            return;
        g_CharacterRegisterBuff(to, eBuff_WizDefense);

        PlayBuffer(SOUND_SOULBARRIER);
        DeleteJoint(MODEL_SPEARSKILL, to, 0);
        for (int j = 0; j < 5; ++j)
        {
            CreateJoint(MODEL_SPEARSKILL, to->Position, to->Position, to->Angle, 0, to, 20.0f);
        }
    }
}

void FinishPoisonTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Light = scratch.light;
    auto* to = &target->Object;
    if (o->Type == MODEL_PLAYER)
        CreateEffect(MODEL_POISON, to->Position, o->Angle, o->Light);
    Vector(0.4f, 0.6f, 1.f, Light);

    for (int i = 0; i < 10; i++)
        CreateParticle(BITMAP_SMOKE, to->Position, o->Angle, Light, 1);

    if (c->SkillSuccess)
    {
        g_CharacterRegisterBuff(to, eDeBuff_Poison);
    }
    PlayBuffer(SOUND_HEART);
}

void FinishMeteoTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* to = &target->Object;
    CreateEffect(MODEL_FIRE, to->Position, to->Angle, o->Light);
    PlayBuffer(SOUND_METEORITE01);
}

void FinishJavelinTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* to = &target->Object;
    CreateEffect(MODEL_SKILL_JAVELIN, o->Position, o->Angle, o->Light, 0, to);
    CreateEffect(MODEL_SKILL_JAVELIN, o->Position, o->Angle, o->Light, 1, to);
    CreateEffect(MODEL_SKILL_JAVELIN, o->Position, o->Angle, o->Light, 2, to);

    PlayBuffer(SOUND_BCS_JAVELIN);
}

void FinishDeathCannonTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    Vector(0.f, 0.f, o->Angle[2], Angle);
    VectorCopy(o->Position, Position);

    Position[2] += 130.f;
    CreateJoint(BITMAP_JOINT_FORCE, Position, Position, Angle, 4, NULL, 40.f);

    PlayBuffer(SOUND_BCS_DEATH_CANON);
}

void FinishSpaceSplitTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* to = &target->Object;
    CreateEffect(MODEL_PIER_PART, o->Position, o->Angle, o->Light, 2, to);
    PlayBuffer(SOUND_BCS_SPACE_SPLIT);
}

void FinishFireballTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* to = &target->Object;
    CreateEffect(MODEL_FIRE, o->Position, Angle, o->Light, 1, to);
    PlayBuffer(SOUND_METEORITE01);
}

void FinishFlameTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    auto* to = &target->Object;
    Position[0] = to->Position[0];
    Position[1] = to->Position[1];
    Position[2] = RequestTerrainHeight(Position[0], Position[1]);
    CreateEffect(BITMAP_FLAME, Position, o->Angle, o->Light, 5, o, o->PKKey,
                 FindHotKey(AT_SKILL_FLAME));
    PlayBuffer(SOUND_FLAME);
}

void FinishPowerwaveTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    if (o->Type == MODEL_ICE_QUEEN)
    {
        Angle[2] += 10.f;
        CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light);
        Angle[2] -= 20.f;
        CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light);
        Angle[2] += 10.f;
    }
    CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light);
    PlayBuffer(SOUND_MAGIC);
}

void FinishForceTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    CreateEffect(MODEL_WAVES, o->Position, o->Angle, o->Light, 1);
    CreateEffect(MODEL_WAVES, o->Position, o->Angle, o->Light, 1);
    CreateEffect(MODEL_PIERCING2, o->Position, o->Angle, o->Light);
    PlayBuffer(SOUND_ATTACK_SPEAR);
}

void FinishFireburstTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto* to = &target->Object;
    {
        vec3_t Angle = {0.f, 0.f, o->Angle[2]};
        vec3_t Pos   = {0.f, 0.f, (to->BoundingBoxMax[2] / 1.f)};

        Vector(40.f, 0.f, 10.f, p);
        b->TransformPosition(o->BoneTransform[0], p, Position, true);
        Angle[2] = o->Angle[2] + 90;
        CreateEffect(MODEL_PIER_PART, Position, Angle, Pos, 0, to);
        Pos[2] -= to->BoundingBoxMax[2] / 2;
        Angle[2] = o->Angle[2];
        CreateEffect(MODEL_PIER_PART, Position, Angle, Pos, 0, to);
        Angle[2] = o->Angle[2] - 90;
        CreateEffect(MODEL_PIER_PART, Position, Angle, Pos, 0, to);

        Vector(1.f, 0.6f, 0.3f, Light);
        CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 0);
        CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 1);
    }
}

void FinishEnergyballTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* to = &target->Object;
    switch (c->MonsterIndex)
    {
        case MONSTER_DEVIL:
        case MONSTER_VEPAR:
        case MONSTER_BEAM_KNIGHT:
        case MONSTER_CURSED_KING:
        case MONSTER_ALQUAMOS:
        case MONSTER_QUEEN_RAINER:
        case MONSTER_DRAKAN:
        case MONSTER_GREAT_DRAKAN:
        case MONSTER_DARK_PHOENIX:
        case MONSTER_MAGIC_SKELETON_1:
        case MONSTER_MAGIC_SKELETON_2:
        case MONSTER_MAGIC_SKELETON_3:
        case MONSTER_MAGIC_SKELETON_4:
        case MONSTER_MAGIC_SKELETON_5:
        case MONSTER_MAGIC_SKELETON_6:
        case MONSTER_MAGIC_SKELETON_7:
        case MONSTER_GIANT_OGRE_1:
        case MONSTER_GIANT_OGRE_2:
        case MONSTER_GIANT_OGRE_3:
        case MONSTER_GIANT_OGRE_4:
        case MONSTER_GIANT_OGRE_5:
        case MONSTER_GIANT_OGRE_6:
        case MONSTER_GIANT_OGRE_7:
        case MONSTER_CHAOS_CASTLE_2:
        case MONSTER_CHAOS_CASTLE_4:
        case MONSTER_CHAOS_CASTLE_6:
        case MONSTER_CHAOS_CASTLE_8:
        case MONSTER_CHAOS_CASTLE_10:
        case MONSTER_CHAOS_CASTLE_12:
        case MONSTER_CHAOS_CASTLE_14:
        case MONSTER_GIGAS_GOLEM:
        case MONSTER_POISON_GOLEM:
            break;
        default:
            if (o->Type == MODEL_YETI)
            {
                CreateEffect(MODEL_SNOW1, o->Position, Angle, o->Light, 0, to);
            }
            else if (o->Type == MODEL_GRIZZLY)
            {
                CreateEffect(MODEL_WOOSISTONE, o->Position, Angle, o->Light, 0, to);
            }
            else if (o->Type == MODEL_SAPITRES)
            {
                vec3_t vLight;
                Vector(1.0f, 1.0f, 1.0f, vLight);
                CreateEffect(MODEL_EFFECT_SAPITRES_ATTACK, o->Position, o->Angle, vLight, 0, to);
            }
            else
            {
                CreateEffect(BITMAP_ENERGY, o->Position, Angle, o->Light, 0, to);
                PlayBuffer(SOUND_MAGIC);
            }
            break;
    }
}

void FinishAliceLightningorbTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* to = &target->Object;
    {
        vec3_t vLight;
        Vector(1.0f, 1.0f, 1.0f, vLight);

        CreateEffect(MODEL_LIGHTNING_ORB, o->Position, o->Angle, vLight, 0, to);

        PlayBuffer(SOUND_SUMMON_SKILL_LIGHTORB);
    }
}

void FinishAliceBlindTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* to = &target->Object;
    {
        int    iSkillIndex = (c->Skill);
        vec3_t vLight;

        if (iSkillIndex == AT_SKILL_ALICE_SLEEP || iSkillIndex == AT_SKILL_ALICE_SLEEP_STR)
        {
            Vector(0.7f, 0.3f, 0.8f, vLight);
        }
        else if (iSkillIndex == AT_SKILL_ALICE_BLIND)
        {
            Vector(1.0f, 1.0f, 1.0f, vLight);
        }
        else if (iSkillIndex == AT_SKILL_ALICE_THORNS)
        {
            Vector(0.8f, 0.5f, 0.2f, vLight);
        }
        if (iSkillIndex == AT_SKILL_ALICE_SLEEP || iSkillIndex == AT_SKILL_ALICE_THORNS ||
            iSkillIndex == AT_SKILL_ALICE_SLEEP_STR)
        {
            CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, vLight, 11, o);
        }
        else if (iSkillIndex == AT_SKILL_ALICE_BLIND)
        {
            CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, vLight, 12, o);
        }

        if (iSkillIndex == AT_SKILL_ALICE_SLEEP || iSkillIndex == AT_SKILL_ALICE_SLEEP_STR)
        {
            Vector(0.8f, 0.3f, 0.9f, vLight);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, to->Position, to->Angle, vLight, 0, to);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT2, to->Position, to->Angle, vLight, 0, to);
        }
        else if (iSkillIndex == AT_SKILL_ALICE_BLIND)
        {
            Vector(1.0f, 1.0f, 1.0f, vLight);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, to->Position, to->Angle, vLight, 1, to);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT2, to->Position, to->Angle, vLight, 1, to);
        }
        else if (iSkillIndex == AT_SKILL_ALICE_THORNS)
        {
            Vector(0.8f, 0.5f, 0.2f, vLight);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, to->Position, to->Angle, vLight, 2, to);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT2, to->Position, to->Angle, vLight, 2, to);
        }
    }
}

void FinishAliceChainlightningTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{

    {
        PlayBuffer(SOUND_SKILL_CHAIN_LIGHTNING);
    }
}

void FinishAliceDrainlifeTargetSkill(FinishedAttackScratch& scratch, CHARACTER* target, vec3_t Angle)
{
    auto* o = scratch.object;
    auto* tc = target;
    {
        CHARACTER* pTargetChar = tc;
        OBJECT*    pSourceObj  = o;
        pSourceObj->Owner      = &(pTargetChar->Object);

        CreateEffect(MODEL_ALICE_DRAIN_LIFE, pSourceObj->Position, pSourceObj->Angle, pSourceObj->Light, 0,
                     pSourceObj);
        PlayBuffer(SOUND_SKILL_DRAIN_LIFE);
    }
}


template<typename Handler>
struct FinishedSkillRoute
{
    int skill;
    Handler draw;
};

template<typename Handler, std::size_t Count>
constexpr auto BuildFinishedSkillIndex(const FinishedSkillRoute<Handler> (&routes)[Count])
{
    std::array<Handler, MAX_SKILLS> bySkill{};
    for (const auto& entry : routes)
        bySkill.at(entry.skill) = entry.draw;
    return bySkill;
}

template<typename Handler>
Handler FindFinishedSkill(const std::array<Handler, MAX_SKILLS>& bySkill, int skill)
{
    if (skill < 0 || skill >= MAX_SKILLS)
        return nullptr;
    return bySkill[skill];
}

using FinishedLocalSkillHandler = void (*)(FinishedAttackScratch&);
using FinishedTargetSkillHandler = void (*)(FinishedAttackScratch&, CHARACTER*, vec3_t);

constexpr FinishedSkillRoute<FinishedLocalSkillHandler> kFinishedLocalSkillRoutes[] = {
#ifdef ADD_ELF_SUMMON
    {AT_SKILL_SUMMON + 7, FinishSummonLocalSkill},
#endif
    {AT_SKILL_SUMMON, FinishSummonLocalSkill},
    {AT_SKILL_SUMMON + 1, FinishSummonLocalSkill},
    {AT_SKILL_SUMMON + 2, FinishSummonLocalSkill},
    {AT_SKILL_SUMMON + 3, FinishSummonLocalSkill},
    {AT_SKILL_SUMMON + 4, FinishSummonLocalSkill},
    {AT_SKILL_SUMMON + 5, FinishSummonLocalSkill},
    {AT_SKILL_SUMMON + 6, FinishSummonLocalSkill},
    {AT_SKILL_RAGEFUL_BLOW, FinishRagefulBlowLocalSkill},
    {AT_SKILL_RAGEFUL_BLOW_STR, FinishRagefulBlowLocalSkill},
    {AT_SKILL_RAGEFUL_BLOW_MASTERY, FinishRagefulBlowLocalSkill},
    {AT_SKILL_STRIKE_OF_DESTRUCTION, FinishStrikeOfDestructionLocalSkill},
    {AT_SKILL_STRIKE_OF_DESTRUCTION_STR, FinishStrikeOfDestructionLocalSkill},
    {AT_SKILL_FIRE_SLASH, FinishFireSlashLocalSkill},
    {AT_SKILL_FIRE_SLASH_STR, FinishFireSlashLocalSkill},
    {AT_SKILL_POWER_SLASH, FinishPowerSlashLocalSkill},
    {AT_SKILL_POWER_SLASH_STR, FinishPowerSlashLocalSkill},
    {AT_SKILL_SWELL_LIFE, FinishSwellLifeLocalSkill},
    {AT_SKILL_SWELL_LIFE_STR, FinishSwellLifeLocalSkill},
    {AT_SKILL_SWELL_LIFE_PROFICIENCY, FinishSwellLifeLocalSkill},
    {AT_SKILL_STUN, FinishStunLocalSkill},
    {AT_SKILL_REMOVAL_STUN, FinishRemovalStunLocalSkill},
    {AT_SKILL_MANA, FinishManaLocalSkill},
    {AT_SKILL_INVISIBLE, FinishInvisibleLocalSkill},
    {AT_SKILL_REMOVAL_INVISIBLE, FinishRemovalInvisibleLocalSkill},
    {AT_SKILL_REMOVAL_BUFF, FinishRemovalBuffLocalSkill},
    {AT_SKILL_IMPROVE_AG, FinishImproveAgLocalSkill},
    {AT_SKILL_ADD_CRITICAL, FinishAddCriticalLocalSkill},
    {AT_SKILL_ADD_CRITICAL_STR1, FinishAddCriticalLocalSkill},
    {AT_SKILL_ADD_CRITICAL_STR2, FinishAddCriticalLocalSkill},
    {AT_SKILL_ADD_CRITICAL_STR3, FinishAddCriticalLocalSkill},
    {AT_SKILL_PARTY_TELEPORT, FinishPartyTeleportLocalSkill},
    {AT_SKILL_THUNDER_STRIKE, FinishThunderStrikeLocalSkill},
    {AT_SKILL_RIDER, FinishRiderLocalSkill},
    {AT_SKILL_TWISTING_SLASH, FinishTwistingSlashLocalSkill},
    {AT_SKILL_TWISTING_SLASH_STR, FinishTwistingSlashLocalSkill},
    {AT_SKILL_TWISTING_SLASH_STR_MG, FinishTwistingSlashLocalSkill},
    {AT_SKILL_TWISTING_SLASH_MASTERY, FinishTwistingSlashLocalSkill},
    {AT_SKILL_HELL_FIRE, FinishHellFireLocalSkill},
    {AT_SKILL_HELL_FIRE_STR, FinishHellFireLocalSkill},
    {AT_SKILL_NOVA, FinishNovaLocalSkill},
    {AT_SKILL_DECAY, FinishDecayLocalSkill},
    {AT_SKILL_DECAY_STR, FinishDecayLocalSkill},
    {AT_SKILL_ICE_STORM, FinishIceStormLocalSkill},
    {AT_SKILL_FLAME, FinishFlameLocalSkill},
    {AT_SKILL_FLAME_STR, FinishFlameLocalSkill},
    {AT_SKILL_FLAME_STR_MG, FinishFlameLocalSkill},
    {AT_SKILL_STORM, FinishStormLocalSkill},
    {AT_SKILL_FIRE_SCREAM, FinishFireScreamLocalSkill},
    {AT_SKILL_FIRE_SCREAM_STR, FinishFireScreamLocalSkill},
    {AT_SKILL_FLASH, FinishFlashLocalSkill},
    {AT_SKILL_BLAST, FinishBlastLocalSkill},
    {AT_SKILL_BLAST_STR, FinishBlastLocalSkill},
    {AT_SKILL_BLAST_STR_MG, FinishBlastLocalSkill},
    {AT_SKILL_INFERNO, FinishInfernoLocalSkill},
    {AT_SKILL_INFERNO_STR, FinishInfernoLocalSkill},
    {AT_SKILL_INFERNO_STR_MG, FinishInfernoLocalSkill},
    {AT_SKILL_EVIL_SPIRIT, FinishEvilSpiritLocalSkill},
    {AT_SKILL_EVIL_SPIRIT_STR, FinishEvilSpiritLocalSkill},
    {AT_SKILL_EVIL_SPIRIT_STR_MG, FinishEvilSpiritLocalSkill},
    {AT_SKILL_PLASMA_STORM_FENRIR, FinishPlasmaStormFenrirLocalSkill},
    {AT_SKILL_RUSH, FinishRushLocalSkill},
    {AT_SKILL_OCCUPY, FinishOccupyLocalSkill},
    {AT_SKILL_BRAND_OF_SKILL, FinishBrandOfSkillLocalSkill},
    {AT_SKILL_ALICE_BERSERKER, FinishAliceBerserkerLocalSkill},
    {AT_SKILL_ALICE_BERSERKER_STR, FinishAliceBerserkerLocalSkill},
    {AT_SKILL_ALICE_WEAKNESS, FinishAliceWeaknessLocalSkill},
    {AT_SKILL_ALICE_ENERVATION, FinishAliceEnervationLocalSkill},
    {AT_SKILL_FLAME_STRIKE, FinishFlameStrikeLocalSkill},
    {AT_SKILL_GIGANTIC_STORM, FinishGiganticStormLocalSkill},
    {AT_SKILL_LIGHTNING_SHOCK, FinishLightningShockLocalSkill},
    {AT_SKILL_LIGHTNING_SHOCK_STR, FinishLightningShockLocalSkill},
    {AT_SKILL_KILLING_BLOW, FinishKillingBlowLocalSkill},
    {AT_SKILL_KILLING_BLOW_STR, FinishKillingBlowLocalSkill},
    {AT_SKILL_KILLING_BLOW_MASTERY, FinishKillingBlowLocalSkill},
    {AT_SKILL_BEAST_UPPERCUT, FinishBeastUppercutLocalSkill},
    {AT_SKILL_BEAST_UPPERCUT_STR, FinishBeastUppercutLocalSkill},
    {AT_SKILL_BEAST_UPPERCUT_MASTERY, FinishBeastUppercutLocalSkill},
};
constexpr auto kFinishedLocalSkillIndex = BuildFinishedSkillIndex(kFinishedLocalSkillRoutes);

constexpr FinishedSkillRoute<FinishedTargetSkillHandler> kFinishedTargetSkillRoutes[] = {
    {AT_SKILL_TRIPLE_SHOT, FinishTripleShotTargetSkill},
    {AT_SKILL_TRIPLE_SHOT_STR, FinishTripleShotTargetSkill},
    {AT_SKILL_TRIPLE_SHOT_MASTERY, FinishTripleShotTargetSkill},
    {AT_SKILL_PENETRATION, FinishPenetrationTargetSkill},
    {AT_SKILL_PENETRATION_STR, FinishPenetrationTargetSkill},
    {AT_SKILL_ICE_ARROW, FinishIceArrowTargetSkill},
    {AT_SKILL_ICE_ARROW_STR, FinishIceArrowTargetSkill},
    {AT_SKILL_DEEPIMPACT, FinishDeepimpactTargetSkill},
    {AT_SKILL_HEALING, FinishHealingTargetSkill},
    {AT_SKILL_HEALING_STR, FinishHealingTargetSkill},
    {AT_SKILL_DEFENSE, FinishDefenseTargetSkill},
    {AT_SKILL_DEFENSE_STR, FinishDefenseTargetSkill},
    {AT_SKILL_DEFENSE_MASTERY, FinishDefenseTargetSkill},
    {AT_SKILL_ATTACK, FinishAttackTargetSkill},
    {AT_SKILL_ATTACK_STR, FinishAttackTargetSkill},
    {AT_SKILL_ATTACK_MASTERY, FinishAttackTargetSkill},
    {AT_SKILL_ICE, FinishIceTargetSkill},
    {AT_SKILL_ICE_STR, FinishIceTargetSkill},
    {AT_SKILL_ICE_STR_MG, FinishIceTargetSkill},
    {AT_SKILL_SOUL_BARRIER, FinishSoulBarrierTargetSkill},
    {AT_SKILL_SOUL_BARRIER_STR, FinishSoulBarrierTargetSkill},
    {AT_SKILL_SOUL_BARRIER_PROFICIENCY, FinishSoulBarrierTargetSkill},
    {AT_SKILL_POISON, FinishPoisonTargetSkill},
    {AT_SKILL_POISON_STR, FinishPoisonTargetSkill},
    {AT_SKILL_METEO, FinishMeteoTargetSkill},
    {AT_SKILL_JAVELIN, FinishJavelinTargetSkill},
    {AT_SKILL_DEATH_CANNON, FinishDeathCannonTargetSkill},
    {AT_SKILL_SPACE_SPLIT, FinishSpaceSplitTargetSkill},
    {AT_SKILL_FIREBALL, FinishFireballTargetSkill},
    {AT_SKILL_FLAME, FinishFlameTargetSkill},
    {AT_SKILL_FLAME_STR, FinishFlameTargetSkill},
    {AT_SKILL_FLAME_STR_MG, FinishFlameTargetSkill},
    {AT_SKILL_POWERWAVE, FinishPowerwaveTargetSkill},
    {AT_SKILL_FORCE, FinishForceTargetSkill},
    {AT_SKILL_FORCE_WAVE, FinishForceTargetSkill},
    {AT_SKILL_FORCE_WAVE_STR, FinishForceTargetSkill},
    {AT_SKILL_FIREBURST, FinishFireburstTargetSkill},
    {AT_SKILL_FIREBURST_STR, FinishFireburstTargetSkill},
    {AT_SKILL_FIREBURST_MASTERY, FinishFireburstTargetSkill},
    {AT_SKILL_ENERGYBALL, FinishEnergyballTargetSkill},
    {AT_SKILL_ALICE_LIGHTNINGORB, FinishAliceLightningorbTargetSkill},
    {AT_SKILL_ALICE_BLIND, FinishAliceBlindTargetSkill},
    {AT_SKILL_ALICE_SLEEP, FinishAliceBlindTargetSkill},
    {AT_SKILL_ALICE_SLEEP_STR, FinishAliceBlindTargetSkill},
    {AT_SKILL_ALICE_THORNS, FinishAliceBlindTargetSkill},
    {AT_SKILL_ALICE_CHAINLIGHTNING, FinishAliceChainlightningTargetSkill},
    {AT_SKILL_ALICE_CHAINLIGHTNING_STR, FinishAliceChainlightningTargetSkill},
    {AT_SKILL_ALICE_DRAINLIFE, FinishAliceDrainlifeTargetSkill},
    {AT_SKILL_ALICE_DRAINLIFE_STR, FinishAliceDrainlifeTargetSkill},
};
constexpr auto kFinishedTargetSkillIndex = BuildFinishedSkillIndex(kFinishedTargetSkillRoutes);

void DescribeKalimaPortal(CHARACTER* c, OBJECT* o)
{
    if (o->Type == MODEL_WARCRAFT)
    {
        wchar_t Text[100];
        wchar_t ID[100];
        mu_swprintf(ID, L"%ls .", c->ID);
        mu_swprintf(Text, I18N::Game::DToKalima, c->Level);
        wcscat(ID, Text);
        AddObjectDescription(ID, o->Position);
    }
}

void AdvanceCharacterAnimation(CHARACTER* c, OBJECT* o, BMD* b)
{
    VectorCopy(o->Position, b->BodyOrigin);
    b->BodyScale     = o->Scale;
    b->CurrentAction = o->CurrentAction;

    CalcStopTime();
    HeroAttributeCalc(c);
    PushingCharacter(c, o);
    DeadCharacter(c, o, b);
    Alpha(o);

    if (c->Freeze > 0.f)
    {
        c->Freeze -= 0.03f;
    }

    AnimationCharacter(c, o, b);

    if (c->Dead > 0)
    {
        c->Dead += FPS_ANIMATION_FACTOR;
        if (c->Dead >= 15)
        {
            SetPlayerDie(c);
        }
        if (gMapManager.InBloodCastle() && o->m_bActionStart)
        {
            SetPlayerDie(c);
        }
    }
}

void RenderDeathstabBones(OBJECT* o, BMD* b, vec3_t p)
{
    if (gMapManager.InBattleCastle() || o->m_byHurtByDeathstab <= 0)
        return;

    if (rand_fps_check(2))
    {
        vec3_t pos1, pos2;

        Vector(0.f, 0.f, 0.f, p);
        for (int i = 0; i < b->NumBones; ++i)
        {
            if (!b->Bones[i].Dummy)
            {
                int iParent = b->Bones[i].Parent;
                if (iParent > -1 && iParent < b->NumBones)
                {
                    b->TransformPosition(o->BoneTransform[i], p, pos1, true);
                    b->TransformPosition(o->BoneTransform[iParent], p, pos2, true);

                    GetNearRandomPos(pos1, 20, pos1);
                    GetNearRandomPos(pos2, 20, pos2);
                    CreateJoint(BITMAP_JOINT_THUNDER, pos1, pos2, o->Angle, 7, NULL, 20.f);
                }
            }
        }
    }
    o->m_byHurtByDeathstab -= FPS_ANIMATION_FACTOR;
}

void RenderTeleportCast(OBJECT* o, BMD* b, vec3_t p, vec3_t Position, vec3_t Light)
{
    if ((o->CurrentAction == PLAYER_ATTACK_TELEPORT || o->CurrentAction == PLAYER_ATTACK_RIDE_TELEPORT ||
         o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_TELEPORT) &&
        o->AnimationFrame > 5.5f && rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        Vector(0.3f, 0.5f, 1.f, Light);
        b->TransformPosition(o->BoneTransform[42], p, Position, true);
        CreateParticle(BITMAP_LIGHT, Position, o->Angle, Light);
    }
}

void ReleaseUntargetedArrows(CHARACTER* c, OBJECT* o)
{
    BYTE Skill = 0;
    if (c->Skill == AT_SKILL_TRIPLE_SHOT || c->Skill == AT_SKILL_TRIPLE_SHOT_STR ||
        c->Skill == AT_SKILL_TRIPLE_SHOT_MASTERY)
        Skill = 1;
    if ((o->Type == MODEL_PLAYER &&
         (o->CurrentAction == PLAYER_ATTACK_BOW || o->CurrentAction == PLAYER_ATTACK_CROSSBOW ||
          o->CurrentAction == PLAYER_ATTACK_FLY_BOW || o->CurrentAction == PLAYER_ATTACK_FLY_CROSSBOW ||
          o->CurrentAction == PLAYER_FENRIR_ATTACK_BOW || o->CurrentAction == PLAYER_FENRIR_ATTACK_CROSSBOW ||
          o->CurrentAction == PLAYER_ATTACK_RIDE_BOW || o->CurrentAction == PLAYER_ATTACK_RIDE_CROSSBOW)) ||
        o->Type != MODEL_PLAYER && o->Kind == KIND_PLAYER)
    {
        if (AT_SKILL_MULTI_SHOT != (c->Skill))
            CreateArrows(c, o, NULL, FindHotKey((c->Skill)), Skill, (c->Skill));
    }

    if (o->Type == MODEL_HUNTER || o->Type == MODEL_VALKYRIE || o->Type == MODEL_SOLDIER ||
        o->Type == MODEL_ORC_ARCHER)
    {
        CreateArrows(c, o, NULL, 0, 0);
    }
}

void PlayTargetAttackContact(CHARACTER* c, OBJECT* o, CHARACTER* tc, OBJECT* to,
                             vec3_t Position, vec3_t Light, vec3_t Angle)
{
    if (o->Type == MODEL_PLAYER &&
        (o->CurrentAction == PLAYER_ATTACK_BOW || o->CurrentAction == PLAYER_ATTACK_CROSSBOW ||
         o->CurrentAction == PLAYER_ATTACK_FLY_BOW || o->CurrentAction == PLAYER_ATTACK_FLY_CROSSBOW ||
         o->CurrentAction == PLAYER_ATTACK_RIDE_BOW || o->CurrentAction == PLAYER_ATTACK_RIDE_CROSSBOW ||
         o->CurrentAction == PLAYER_FENRIR_ATTACK_BOW ||
         o->CurrentAction == PLAYER_FENRIR_ATTACK_CROSSBOW  // Elf ranged attack while riding Fenrir
         ))
    {
        if (AT_SKILL_MULTI_SHOT != (c->Skill))
            CreateArrows(c, o, to, FindHotKey((c->Skill)), 0, (c->Skill));
    }

    if (o->Type == MODEL_HUNTER || o->Type == MODEL_VALKYRIE || o->Type == MODEL_SOLDIER)
    {
        CreateArrows(c, o, to, 0, 0);
    }

    if (tc->Hit >= 1)
    {
        if (to->Type != MODEL_GHOST)
        {
            for (int i = 0; i < 10; i++)
            {
                Vector(to->Position[0] + (float)(rand() % 64 - 32), to->Position[1] + (float)(rand() % 64 - 32),
                       to->Position[2] + (float)(rand() % 64 + 90), Position);
                CreateParticle(BITMAP_BLOOD + 1, Position, o->Angle, Light);
            }
        }

        if (to->Type == MODEL_STATUE_OF_SAINT)
        {
            for (int i = 0; i < 5; i++)
            {
                if (rand_fps_check(2))
                {
                    Position[0] = to->Position[0];
                    Position[1] = to->Position[1];
                    Position[2] = to->Position[2] + 50 + rand() % 30;

                    CreateEffect(MODEL_STONE_COFFIN + 1, Position, o->Angle, o->Light);
                }
            }
            PlayBuffer(SOUND_HIT_CRISTAL);
        }
        battleCastle::RenderMonsterHitEffect(to);
    }
    if (o->CurrentAction >= PLAYER_ATTACK_SKILL_SWORD1 && o->CurrentAction <= PLAYER_ATTACK_SKILL_SWORD5)
    {
        CreateSpark(0, tc, to->Position, o->Angle);
    }
    VectorCopy(o->Angle, Angle);
    Angle[2] = CreateAngle2D(o->Position, to->Position);
}

void PlayTargetAttackHitFlags(CHARACTER* c, OBJECT* o, CHARACTER* tc, OBJECT* to,
                             vec3_t Position, vec3_t Light)
{
    VectorCopy(to->Position, Position);
    Position[2] += 120.f;

    int Hand = 0;
    if (o->CurrentAction == PLAYER_ATTACK_SWORD_LEFT1 || o->CurrentAction == PLAYER_ATTACK_SWORD_LEFT2)
        Hand = 1;

    if (tc == Hero)
    {
        Vector(1.f, 0.f, 0.f, Light);
    }
    else
    {
        Vector(1.f, 0.6f, 0.f, Light);
    }

    switch (c->AttackFlag)
    {
        case ATTACK_DIE:
            CreateJoint(BITMAP_JOINT_ENERGY, to->Position, to->Position, o->Angle, 0, o, 20.f);
            CreateJoint(BITMAP_JOINT_ENERGY, to->Position, to->Position, o->Angle, 1, o, 20.f);
            break;
    }
}

void PlayFinishedAttackSound(CHARACTER* c, OBJECT* o)
{
    switch ((c->Skill))
    {
        case AT_SKILL_HEALING:
        case AT_SKILL_HEALING_STR:
        case AT_SKILL_ATTACK:
        case AT_SKILL_ATTACK_STR:
        case AT_SKILL_ATTACK_MASTERY:
        case AT_SKILL_DEFENSE:
        case AT_SKILL_DEFENSE_STR:
        case AT_SKILL_DEFENSE_MASTERY:
        case AT_SKILL_SUMMON:
        case AT_SKILL_SUMMON + 1:
        case AT_SKILL_SUMMON + 2:
        case AT_SKILL_SUMMON + 3:
        case AT_SKILL_SUMMON + 4:
        case AT_SKILL_SUMMON + 5:
        case AT_SKILL_SUMMON + 6:
        case AT_SKILL_SUMMON + 7:
        case AT_SKILL_SOUL_BARRIER:
        case AT_SKILL_SOUL_BARRIER_STR:
        case AT_SKILL_SOUL_BARRIER_PROFICIENCY:
        case AT_SKILL_DEATHSTAB:
        case AT_SKILL_DEATHSTAB_STR:
        case AT_SKILL_IMPALE:
        case AT_SKILL_SWELL_LIFE:
        case AT_SKILL_SWELL_LIFE_STR:
        case AT_SKILL_SWELL_LIFE_PROFICIENCY:
        case AT_SKILL_NOVA:
        case AT_SKILL_IMPROVE_AG:
        case AT_SKILL_ADD_CRITICAL:
        case AT_SKILL_ADD_CRITICAL_STR1:
        case AT_SKILL_ADD_CRITICAL_STR2:
        case AT_SKILL_ADD_CRITICAL_STR3:
        case AT_SKILL_PARTY_TELEPORT:
        case AT_SKILL_STUN:
        case AT_SKILL_REMOVAL_STUN:
        case AT_SKILL_MANA:
        case AT_SKILL_INVISIBLE:
        case AT_SKILL_REMOVAL_BUFF:
        case AT_SKILL_BRAND_OF_SKILL:
            break;
        default:
            if (MONSTER_MOLT <= c->MonsterIndex && c->MonsterIndex <= MONSTER_GREAT_DRAKAN)
            {
            }
            else
            {
                ITEM* r = &CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT];
                ITEM* l = &CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT];

                if ((r->Type >= ITEM_BOW && r->Type < ITEM_BOW + MAX_ITEM_INDEX) &&
                    (l->Type >= ITEM_BOW && l->Type < ITEM_BOW + MAX_ITEM_INDEX))
                {
                    PlayBuffer(static_cast<ESound>(SOUND_ATTACK_MELEE_HIT1 + 5 + rand() % 4), o);
                }
                else
                {
                    PlayBuffer(static_cast<ESound>(SOUND_ATTACK_MELEE_HIT1 + rand() % 4), o);
                }
            }
            break;
    }
}

void ResolveCompletedCharacterAttack(FinishedAttackScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;

    c->AttackTime = 0;
    c->LastAttackEffectTime = -1;
    o->PKKey = getTargetCharacterKey(c, SelectedCharacter);
    if (const auto handler = FindFinishedSkill(kFinishedLocalSkillIndex, c->Skill))
        handler(scratch);

    if (c->TargetCharacter < 0 || c->TargetCharacter >= MAX_CHARACTERS_CLIENT)
    {
        ReleaseUntargetedArrows(c, o);
    }
    else
    {
        auto* target = &CharactersClient[c->TargetCharacter];
        auto* targetObject = &target->Object;
        vec3_t facing;
        PlayTargetAttackContact(c, o, target, targetObject, scratch.position, scratch.light, facing);

        if (const auto handler = FindFinishedSkill(kFinishedTargetSkillIndex, c->Skill))
            handler(scratch, target, facing);
        PlayTargetAttackHitFlags(c, o, target, targetObject, scratch.position, scratch.light);
        PlayFinishedAttackSound(c, o);
    }

    c->Skill = 0;
    c->Damage = 0;
    c->AttackFlag = ATTACK_FAIL;
}
void AdvanceCharacterExpiryAndPet(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (c->m_iDeleteTime > 0)
    {
        c->m_iDeleteTime -= FPS_ANIMATION_FACTOR;
    }
    if (static_cast<int>(c->m_iDeleteTime) != -128 && c->m_iDeleteTime <= 0)
    {
        c->m_iDeleteTime = -128;
        DeleteCharacter(c, o);
    }
    battleCastle::SetBuildTimeLocation(o);

    CreateWeaponBlur(c, o, b);

    switch (o->Type)
    {
        case MODEL_BALL:
            CreateFire(0, o, 0.f, 0.f, 0.f);
            break;
    }

    giPetManager::MovePet(c);

    if (c->Dead > 0)
    {
        if (g_isCharacterBuff(o, eBuff_BlessPotion))
            g_CharacterUnRegisterBuff(o, eBuff_BlessPotion);
        if (g_isCharacterBuff(o, eBuff_SoulPotion))
            g_CharacterUnRegisterBuff(o, eBuff_SoulPotion);
    }
}

}

void MoveCharacter(CHARACTER* c, OBJECT* o)
{
    DescribeKalimaPortal(c, o);
    auto* model = &Models[o->Type];
    AdvanceCharacterAnimation(c, o, model);

    vec3_t p, Position;
    vec3_t Light;
    float  Luminosity = (float)(rand() % 6 + 2) * 0.1f;

    Vector(0.f, 0.f, 0.f, p);
    Vector(1.f, 1.f, 1.f, Light);

    RenderDeathstabBones(o, model, p);
    RenderTeleportCast(o, model, p, Position, Light);

    if ((int)c->AttackTime > 0)
    {
        AttackStage(c, o);
        AttackEffect(c);
        c->AttackTime += FPS_ANIMATION_FACTOR;
    }

    if ((int)c->AttackTime >= g_iLimitAttackTime)
    {
        FinishedAttackScratch attack{c, o, model, p, Position, Light, Luminosity};
        ResolveCompletedCharacterAttack(attack);
    }

    AdvanceCharacterExpiryAndPet(c, o, model);
}

void PlayWalkSound()
{
    OBJECT* o = &Hero->Object;
    if (o->CurrentAction == PLAYER_FLY || o->CurrentAction == PLAYER_FLY_CROSSBOW)
    {
    }
    else
    {
        if (gMapManager.WorldActive == WD_2DEVIAS && (HeroTile != 3 && HeroTile < 10))
        {
            PlayBuffer(SOUND_HUMAN_WALK_SNOW);
        }
        else if (gMapManager.WorldActive == WD_0LORENCIA && HeroTile == 0)
        {
            PlayBuffer(SOUND_HUMAN_WALK_GRASS);
        }
        else if (gMapManager.WorldActive == WD_3NORIA && HeroTile == 0)
        {
            PlayBuffer(SOUND_HUMAN_WALK_GRASS);
        }
        else if ((gMapManager.WorldActive == WD_7ATLANSE || gMapManager.InHellas() ||
                  gMapManager.WorldActive == WD_67DOPPLEGANGER3) &&
                 !Hero->SafeZone)
        {
            PlayBuffer(SOUND_HUMAN_WALK_SWIM);
        }
        else if (IsIceCity())
        {
            PlayBuffer(SOUND_HUMAN_WALK_SNOW);
        }
        else if (IsSantaTown())
        {
            PlayBuffer(SOUND_HUMAN_WALK_SNOW);
        }
        else
        {
            PlayBuffer(SOUND_HUMAN_WALK_GROUND);
        }
    }
}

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
        if (o->BoneTransform != NULL)
        {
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
            start = arm_leg_Left[i][0];
            end   = arm_leg_Left[i][1];

            dist[0] = MoveHumming(vec[end], angle, vec[start], 360.0f);
            if (rand_fps_check(1))
            {
                CreateParticle(BITMAP_FLAME, vec[start], angle, dist, 2, 0.6f);
            }

            start = arm_leg_Right[i][0];
            end   = arm_leg_Right[i][1];

            dist[0] = MoveHumming(vec[end], angle, vec[start], 360.0f);
            if (rand_fps_check(1))
            {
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
    else
    {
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
    if (c->Freeze > 0.f)
    {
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

void MoveCharacterClient(CHARACTER* cc)
{
    OBJECT* co = &cc->Object;
    if (co->Live)
    {
        co->Visible = TestFrustrum2D(co->Position[0] * 0.01f, co->Position[1] * 0.01f, -20.f);

        MoveMonsterClient(cc, co);
        MoveCharacter(cc, co);
        MoveCharacterVisual(cc, co);

        battleCastle::MoveBattleCastleMonster(cc, co);
    }
}

void MoveCharactersClient()
{
    for (int i = 0; i < TERRAIN_SIZE * TERRAIN_SIZE; i++)
    {
        if ((TerrainWall[i] & TW_CHARACTER) == TW_CHARACTER)
            TerrainWall[i] -= TW_CHARACTER;
    }

    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* tc = &CharactersClient[i];
        OBJECT*    to = &tc->Object;
        if (to->Live && tc->Dead == 0 && to->Kind != KIND_TRAP)
        {
            int Index = TERRAIN_INDEX_REPEAT((tc->PositionX), (tc->PositionY));
            TerrainWall[Index] |= TW_CHARACTER;
        }

        to->Visible = TestFrustrum2D(to->Position[0] * 0.01f, to->Position[1] * 0.01f, -20.f);
    }

    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        MoveCharacterClient(&CharactersClient[i]);
    }
    UpdateCharactersAnimationParallel(std::span<CHARACTER>(CharactersClient, MAX_CHARACTERS_CLIENT));
    MoveBlurs();
}

// TEMP diagnostic (2026-07-31, Devil Square FPS investigation) — active-character count and
// which animation path was taken this tick, read by the debug HUD (SceneManager.cpp).
size_t g_LastActiveCharacterCount = 0;
bool   g_LastAnimationWasParallel = false;

namespace
{
using Render::Skeletal::Pose::PreparedPose;
struct CharacterPoseJob
{
    OBJECT* object;
    PreparedPose* prepared;
};
std::array<PreparedPose, MAX_CHARACTERS_CLIENT> characterPreparedPoses{};

bool CharacterPoseWorthPrecomputing(const OBJECT& object, const ICamera* camera)
{
    if (!object.Live || !object.Visible || !object.BoneTransform || object.Type < 0 || object.Type >= MAX_MODELS)
        return false;
    if (!camera)
        return true;

    // Circumscribe all eight local bounds corners around the object's origin.
    // This only influences eager scheduling; the object's render/effects
    // still run their normal on-demand pose path when visibility requires it.
    float squaredRadius = 0.f;
    for (int axis = 0; axis < 3; ++axis)
    {
        const float extent = std::max(std::abs(object.BoundingBoxMin[axis]), std::abs(object.BoundingBoxMax[axis]));
        squaredRadius += extent * extent;
    }
    const float radius = std::sqrt(squaredRadius) * std::max(1.f, std::abs(object.Scale));
    return !std::isfinite(radius) || radius <= 0.f || !camera->ShouldCullObject(object.Position, radius);
}

void EvaluateCharacterPose(void* context, std::size_t index)
{
    auto& job = static_cast<CharacterPoseJob*>(context)[index];
    auto& object = *job.object;
    BMD& model = Models[object.Type];
    if (model.NumBones <= 0)
        return;

    model.Animation(object.BoneTransform, object.AnimationFrame, object.PriorAnimationFrame, object.PriorAction,
                    object.Angle, object.HeadAngle, false, false, nullptr, object.CurrentAction);
    object.EnableBoneMatrix = true;
    if (job.prepared)
    {
        *job.prepared = {&model, object.BoneTransform, model.Bones, model.Actions, object.CurrentAction,
                         object.PriorAction, object.AnimationFrame, object.PriorAnimationFrame, model.BodyHeight,
                         model.BoneHead, model.NumBones, model.NumActions,
                         {object.Angle[0], object.Angle[1], object.Angle[2]},
                         {object.HeadAngle[0], object.HeadAngle[1], object.HeadAngle[2]}, {}};
        std::memcpy(job.prepared->placement, ParentMatrix, sizeof(ParentMatrix));
    }
}
}

void UpdateCharactersAnimationParallel(std::span<CHARACTER> characters)
{
    std::array<CharacterPoseJob, MAX_CHARACTERS_CLIENT> active;
    Render::Skeletal::Pose::Matrix callerPlacement;
    std::memcpy(callerPlacement, ParentMatrix, sizeof(ParentMatrix));
    std::size_t count = 0;
    const auto* camera = CameraManager::Instance().GetActiveCamera();
    const bool gameplayRoster = characters.data() == CharactersClient;
    if (gameplayRoster)
        for (auto& prepared : characterPreparedPoses)
            prepared.model = nullptr;

    for (std::size_t i = 0; i < characters.size(); ++i)
    {
        auto& object = characters[i].Object;
        object.EnableBoneMatrix = false;
        if (!CharacterPoseWorthPrecomputing(object, camera))
            continue;

        CharacterPoseJob job{&object, gameplayRoster && i < characterPreparedPoses.size() ? &characterPreparedPoses[i]
                                                                                         : nullptr};
        if (count < active.size())
            active[count++] = job;
        else
            EvaluateCharacterPose(&job, 0);
    }

    g_LastActiveCharacterCount = count;
    g_LastAnimationWasParallel = false;
    extern bool g_bDisableAnimationTaskPool;
    constexpr std::size_t kParallelAnimationThreshold = 20;
    if (!g_bDisableAnimationTaskPool && count >= kParallelAnimationThreshold)
    {
        static Render::Skeletal::Pose::Dispatch dispatch;
        g_LastAnimationWasParallel = dispatch.Run(active.data(), count, EvaluateCharacterPose);
    }
    if (!g_LastAnimationWasParallel)
        for (std::size_t i = 0; i < count; ++i)
            EvaluateCharacterPose(active.data(), i);
    // The submitting render thread also prepares jobs; a job's root
    // placement must not become the next legacy caller's implicit parent.
    std::memcpy(ParentMatrix, callerPlacement, sizeof(ParentMatrix));
}

void WaitCharactersAnimation()
{
    // Compatibility entry point: character jobs now join before movement,
    // effects or render code may mutate the same model and object state.
}

void RenderGuild(OBJECT* o, int Type, vec3_t vPos)
{
    EnableAlphaTest();
    EnableCullFace();
    glColor3f(1.f, 1.f, 1.f);
    BindTexture(BITMAP_GUILD);
    GlobalUBO::Instance().PushModel();
    GlobalUBO::Instance().SetModel(o->Position, 1.0f);

    float  Matrix[3][4];
    vec3_t Angle;
    VectorCopy(o->Angle, Angle);
    Angle[2] += 90.f + 45.f;
    Angle[1] += 45.f;
    Angle[0] += 80.f;
    AngleMatrix(Angle, Matrix);
    Matrix[0][3] = 20.f;
    Matrix[1][3] = -5.f;
    if (Type == MODEL_THUNDER_HAWK_ARMOR && Type != -1)
    {
        Matrix[2][3] = -18.f;  //-5
    }
    else
    {
        Matrix[2][3] = -10.f;  //-5
    }

    if (vPos != NULL)
    {
        Matrix[0][3] = vPos[0];
        Matrix[1][3] = vPos[1];
        Matrix[2][3] = vPos[2];
    }

    R_ConcatTransforms(o->BoneTransform[26], Matrix, ParentMatrix);
    RenderPlane3D(5.f, 7.f, ParentMatrix);

    GlobalUBO::Instance().PopModel();
    DisableCullFace();
}

void RenderBrightEffect(BMD* b, int Bitmap, int Link, float Scale, vec3_t Light, OBJECT* o)
{
    vec3_t p, Position;
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[Link], p, Position, true);
    CreateSprite(Bitmap, Position, Scale, Light, o);
}

OBJECT g_ItemObject[ITEM_ETC + MAX_ITEM_INDEX];

namespace
{
void SetStatueWeaponTransform(int type, vec3_t angle, float matrix[3][4])
{
    vec3_t offset;
    if (type == MODEL_DIVINE_STAFF_OF_ARCHANGEL || type == MODEL_DIVINE_SWORD_OF_ARCHANGEL)
    {
        Vector(90.f, 0.f, 90.f, angle);
        Vector(0.f, 80.f, 120.f, offset);
    }
    else if (type == MODEL_DIVINE_CB_OF_ARCHANGEL)
    {
        Vector(10.f, 0.f, 0.f, angle);
        Vector(0.f, 110.f, 80.f, offset);
    }
    else
    {
        return;
    }
    AngleMatrix(angle, matrix);
    for (int axis = 0; axis < 3; ++axis)
        matrix[axis][3] = offset[axis];
}
}

namespace
{
struct LinkedWeaponEffectScratch
{
    CHARACTER* character;
    OBJECT* owner;
    OBJECT* item;
    BMD* model;
    int modelType;
    vec3_t& relative;
    vec3_t& worldPosition;
    vec3_t& light;
    float luminosity;
};

void RenderTigerBowAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& Light = scratch.light;
    const int Type = scratch.modelType;
    auto& Luminosity = scratch.luminosity;
    if (Type == MODEL_CHAOS_NATURE_BOW)
    {
        Vector(Luminosity * 0.6f, Luminosity * 1.f, Luminosity * 0.8f, Light);

        for (int i = 13; i <= 18; i++)
            RenderBrightEffect(b, BITMAP_SHINY + 1, i, 1.f, Light, o);
    }
    else if (Type == MODEL_CELESTIAL_BOW)
    {
        Vector(Luminosity * 0.5f, Luminosity * 0.5f, Luminosity * 0.8f, Light);

        for (int i = 13; i <= 18; i++)
            RenderBrightEffect(b, BITMAP_SHINY + 1, i, 1.f, Light, o);

        for (int i = 5; i <= 8; i++)
            RenderBrightEffect(b, BITMAP_SHINY + 1, i, 1.f, Light, o);
    }
    else
    {
        Vector(Luminosity * 1.f, Luminosity * 0.6f, Luminosity * 0.2f, Light);
        RenderBrightEffect(b, BITMAP_SHINY + 1, 2, 1.f, Light, o);
        RenderBrightEffect(b, BITMAP_SHINY + 1, 6, 1.f, Light, o);
    }
}

void RenderDivineStaffOfArchangelAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 1.f, Luminosity * 0.3f, Luminosity * 0.1f, Light);

    for (int i = 0; i < 10; ++i)
    {
        vec3_t Light2;
        Vector(0.4f, 0.4f, 0.4f, Light2);
        Vector(i * 30.f - 180.f, -40.f, 0.f, p);
        b->TransformPosition(BoneTransform[0], p, Position, true);

        if (rand_fps_check(3))
        {
            CreateSprite(BITMAP_SHINY + 1, Position, 0.6f, Light2, o, (float)(rand() % 360));
        }
        CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);
    }
}

void RenderSylphWindBowAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.8f, 0.8f, 0.2f, Light);
    Vector(0.f, 0.f, 0.f, p);
    if (rand_fps_check(2))
    {
        b->TransformPosition(BoneTransform[4], p, Position, true);
        CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 11, 0.8f);

        b->TransformPosition(BoneTransform[12], p, Position, true);
        CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 11, 0.8f);
    }
    Vector(0.5f, 0.5f, 0.1f, Light);
    b->TransformPosition(BoneTransform[7], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);

    b->TransformPosition(BoneTransform[15], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);

    Vector(20.f, 0.f, 0.f, p);
    Vector(1.0f, 1.0f, 0.4f, Light);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 0.8f, Light, o);
    CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);
}

void RenderSoleilScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(1.0f, 0.3f, 0.0f, Light);

    float fRendomPos   = (float)(rand() % 60) / 20.0f - 1.5f;
    float fRendomScale = (float)(rand() % 10) / 20.0f + 1.4f;
    Vector(0.f, -100.f + fRendomPos, fRendomPos, p);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale, Light, o);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale - 0.3f, Light, o, 20.0f);

    fRendomPos   = (float)(rand() % 60) / 20.0f - 1.5f;
    fRendomScale = (float)(rand() % 10) / 20.0f + 1.0f;
    Vector(0.f, -100.f + fRendomPos, fRendomPos, p);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, fRendomScale + 0.3f, Light, o);

    fRendomPos   = (float)(rand() % 40) / 20.0f - 1.0f;
    fRendomScale = (float)(rand() % 8) / 20.0f + 0.4f;
    Vector(0.f, 100.f + fRendomPos, fRendomPos, p);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale, Light, o);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale - 0.2f, Light, o, 90.0f);
}

void RenderBoneBladeAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    float fLight = (float)sinf((WorldTime) * 0.4f) * 0.25f + 0.7f;
    Vector(fLight, fLight - 0.5f, fLight - 0.5f, Light);

    Vector(5.f, -22.f, -10.f, p);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    CreateSprite(BITMAP_LIGHT + 1, Position, 0.75f, Light, o);

    Vector(-5.f, -22.f, -10.f, p);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    CreateSprite(BITMAP_LIGHT + 1, Position, 0.75f, Light, o);
}

void RenderExplosionBladeAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    float fRendomPos   = (float)(rand() % 60) / 20.0f - 1.5f;
    float fRendomScale = (float)(rand() % 30) / 20.0f + 1.5f;
    float fLight       = (float)sinf((WorldTime) * 0.7f) * 0.2f + 0.5f;

    float fRotation  = (WorldTime * 0.0006f) * 360.0f;
    float fRotation2 = (WorldTime * 0.0006f) * 360.0f;

    Vector(0.2f, 0.2f, fLight, Light);

    Vector(0.f, fRendomPos, fRendomPos, p);
    b->TransformPosition(BoneTransform[4], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale, Light, o, fRotation);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale - 0.4f, Light, o, 90.f + fRotation2);
    Vector(0.0f, 0.0f, 0.0f, p);
    CreateSprite(BITMAP_LIGHT, Position, 2.3f, Light, o);

    Vector(30.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[4], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);

    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[6], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);

    b->TransformPosition(BoneTransform[7], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);

    b->TransformPosition(BoneTransform[8], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.0f, Light, o);
}

void RenderGrandViperStaffAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.4f, 0.4f, 0.4f, Light);
    float fRendomPos   = (float)(rand() % 60) / 20.0f - 1.5f;
    float fRendomScale = (float)(rand() % 15) / 20.0f + 1.8f;
    Vector(0.f, -170.f + fRendomPos, 0.f + fRendomPos, p);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    CreateSprite(BITMAP_SPARK + 1, Position, fRendomScale, Light, o);

    VectorCopy(Position, o->EyeLeft);

    if (rand_fps_check(1))
    {
        CreateJoint(BITMAP_JOINT_ENERGY, Position, Position, o->Angle, 17, o, 30.f);
    }

    fRendomPos   = (float)(rand() % 60) / 20.0f - 1.5f;
    fRendomScale = (float)(rand() % 15) / 20.0f + 1.0f;
    Vector(0.f, -170.f + fRendomPos, 0.f + fRendomPos, p);
    Vector(1.0f, 0.4f, 1.0f, Light);
    CreateSprite(BITMAP_LIGHT, Position, fRendomScale, Light, o);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale, Light, o);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale - 0.3f, Light, o, 90.0f);
    if (rand_fps_check(1))
    {
        CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 11, 2.0f);
    }

    float fLight    = (float)sinf((WorldTime) * 0.7f) * 0.2f + 0.5f;
    float fRotation = (WorldTime * 0.0006f) * 360.0f;

    Vector(fLight - 0.1f, 0.1f, fLight - 0.1f, Light);
    Vector(0.f, 10.0f, 0.0f, p);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.5f, Light, o, fRotation);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.2f, Light, o, 90.0f + fRotation);

    Vector(-40.f, -10.0f, 0.0f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.0f, Light, o, fRotation);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.7f, Light, o, 90.0f + fRotation);

    Vector(-160.f, -5.0f, 0.0f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.2f, Light, o, fRotation);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.0f, Light, o, 90.0f + fRotation);
}

void RenderDaybreakAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    // Light
    Vector(0.6f, 0.6f, 0.6f, Light);

    Vector(0.f, 0.f, 3.f, p);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT + 1, Position, 0.45f, Light, o);

    Vector(0.f, 0.f, -3.f, p);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT + 1, Position, 0.45f, Light, o);

    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.7f, Light, o);

    float fScale    = 0.5f + (float)(rand() % 100) / 180;
    float fRotation = (WorldTime * 0.0006f) * 360.0f;
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, fScale, Light, o, fRotation);

    // Flare01.jpg
    float fLight = (float)sinf((WorldTime) * 0.4f) * 0.25f + 0.6f;
    Vector(fLight, fLight, fLight, Light);
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 3.f, Light, o, 0.f);
}

void RenderSwordDancerAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    float        fLight, fScale, fRotation;
    static float fPosition = 0.0f;
    static int   iRandom   = 2;

    Vector(1.0f, 0.1f, 0.0f, Light);
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.0f, Light, o);  // flare01.jpg

    fScale    = (float)(rand() % 30) / 60.0f + 0.2f;
    fLight    = (float)sinf((WorldTime) * 0.7f) * 0.2f + 0.3f;
    fRotation = (WorldTime * 0.0006f) * 360.0f;
    Vector(0.1f + fLight, 0.2f, 0.0f, Light);
    CreateSprite(BITMAP_LIGHT + 3, Position, fScale, Light, o, fRotation);  // impact01.jpg

    Vector(1.0f - fLight, 0.0f, 0.0f, Light);
    if (fPosition >= 20.0f)
    {
        iRandom   = rand() % 5 + 2;  // 2 ~ 6
        fPosition = 0.0f;
        //Vector(1.0f, 0.0f, 0.0f, Light);
    }
    else
        fPosition += 1.5f;
    Vector(0.f, fPosition, 0.f, p);
    b->TransformPosition(BoneTransform[iRandom], p, Position, true);
    CreateSprite(BITMAP_WATERFALL_4, Position, 0.7f, Light, o);
    Vector(0.1f, 0.1f, 0.1f, Light);
    CreateSprite(BITMAP_WATERFALL_2, Position, 0.3f, Light, o);

    // Flare01
    fLight = (float)sinf((WorldTime) * 0.4f) * 0.25f + 0.2f;
    Vector(0.8f + fLight, 0.1f, 0.f, Light);
    Vector(0.f, 0.f, 0.f, p);
    for (int i = 0; i < 5; ++i)
    {
        b->TransformPosition(BoneTransform[2 + i], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, 1.1f, Light, o);
    }

    if (o->CurrentAction == PLAYER_RUN_TWO_HAND_SWORD_TWO && gMapManager.WorldActive != WD_10HEAVEN &&
        rand_fps_check(2))
    {
        if (!g_Direction.m_CKanturu.IsMayaScene())
        {
            Vector(1.f, 1.f, 1.f, Light);
            Vector(0.f, 0.f, 0.f, p);
            b->TransformPosition(BoneTransform[6], p, Position, true);
            Position[0] += rand() % 30 - 15.f;
            Position[1] += rand() % 30 - 15.f;
            Position[2] += 20.f;

            vec3_t Angle;
            for (int i = 0; i < 4; i++)
            {
                Vector((float)(rand() % 60 + 60 + 90), 0.f, o->Angle[2], Angle);  //(float)(rand()%30),Angle);
                CreateJoint(BITMAP_JOINT_SPARK, Position, Position, Angle);
                CreateParticle(BITMAP_SPARK, Position, Angle, Light);
            }
        }
    }
}

void RenderShiningScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    float fScale;
    Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.3f + 0.1f;
    fScale     = (float)(rand() % 10) / 30.0f + 1.7f;

    Vector(0.f, 0.f, 0.f, p);

    Vector(0.8f + Luminosity, 0.5f + Luminosity, 0.1f + Luminosity, Light);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, fScale, Light, o);

    Vector(0.7f, 0.5f, 0.3f, Light);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 3.f, Light, o);

    Vector(0.8f, 0.6f, 0.4f, Light);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);

    Vector(0.8f, 0.6f, 0.4f, Light);
    b->TransformPosition(BoneTransform[3], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.2f, Light, o);
}

void RenderAlbatrossBowAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    float fLight;
    fLight = (float)sinf((WorldTime) * 0.4f) * 0.25f;
    Vector(0.0f, 0.7f, 0.0f, Light);
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[10], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.2f, Light, o);

    b->TransformPosition(BoneTransform[28], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.2f, Light, o);

    b->TransformPosition(BoneTransform[34], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.2f, Light, o);

    b->TransformPosition(BoneTransform[16], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.2f, Light, o);

    Vector(0.f, 0.f, 0.f, p);
    Vector(0.3f, 0.9f, 0.2f, Light);
    if (rand_fps_check(2))
    {
        b->TransformPosition(BoneTransform[10], p, Position, true);
        CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 14, 0.05f);
        b->TransformPosition(BoneTransform[28], p, Position, true);
        CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 14, 0.05f);
        b->TransformPosition(BoneTransform[34], p, Position, true);
        CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 14, 0.05f);
        b->TransformPosition(BoneTransform[16], p, Position, true);
        CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 14, 0.05f);
    }
}

void RenderPlatinaStaffAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    float fLight, fScale, fRotation;
    fLight = (float)sinf((WorldTime) * 0.7f) * 0.2f + 0.3f;
    Vector(0.f, 0.f, 0.f, p);

    // flare01
    Vector(0.7f, 0.7f, 0.7f, Light);
    fScale = (float)(rand() % 10) / 500.0f;
    b->TransformPosition(BoneTransform[9], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 0.3f + fScale, Light, o);
    //			Vector(0.1f, 0.5f, 0.1f, Light);
    //			CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);

    Vector(0.2f, 0.6f + fLight, 0.2f, Light);
    fScale = (float)(rand() % 10) / 500.0f;
    b->TransformPosition(BoneTransform[9], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 4.0f + fScale, Light, o);

    // shiny02
    Vector(0.4f, 0.5f + fLight, 0.4f, Light);
    fScale    = (float)(rand() % 30) / 60.0f;
    fRotation = (WorldTime * 0.0004f) * 360.0f;
    b->TransformPosition(BoneTransform[9], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.2f + fScale, Light, o, -fRotation);

    // magic_ground1
    Vector(0.6f, 1.f, 0.6f, Light);
    fScale    = (float)(rand() % 10) / 500.0f;
    fRotation = (WorldTime * 0.0006f) * 360.0f;
    b->TransformPosition(BoneTransform[9], p, Position, true);
    CreateSprite(BITMAP_MAGIC, Position, 0.25f + fScale, Light, o, fRotation);

    // 5, 6, 7, 8 flare01 , 10, 11, 12, 13
    Vector(0.f, 0.f, 0.f, p);

    for (int i = 0; i < 4; ++i)
    {
        Vector(0.1f, 0.8f, 0.1f, Light);
        b->TransformPosition(BoneTransform[5 + i], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, 0.2f, Light, o);
        Vector(0.5f, 0.5f, 0.5f, Light);
        b->TransformPosition(BoneTransform[10 + i], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
    }

    Vector(0.1f, 0.8f, 0.1f, Light);
    b->TransformPosition(BoneTransform[4], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.6f + fScale, Light, o, fRotation);

    Vector(0.6f, 1.f, 0.6f, Light);
    fScale    = (float)(rand() % 10) / 500.0f;
    fRotation = (WorldTime * 0.0006f) * 360.0f;
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_MAGIC, Position, 0.15f + fScale, Light, o, fRotation);
    Vector(0.8f, 0.8f, 0.8f, Light);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 0.7f + fScale, Light, o, -fRotation);
    Vector(0.1f, 1.0f, 0.1f, Light);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.5f + fScale, Light, o, fRotation);

    Vector(0.2f, 0.6f + fLight, 0.2f, Light);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f + fScale, Light, o);
}

void RenderStaffOfKundunAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.3f + 0.7f;

    Vector(0.f, 0.f, 0.f, p);
    Vector(Luminosity * 0.f, Luminosity * 0.5f, Luminosity * 1.f, Light);

    auto Rotation = (float)(rand() % 360);
    b->TransformPosition(BoneTransform[5], p, Position, true);
    Vector(Luminosity * 0.f, Luminosity * 0.5f, Luminosity * 1.f, Light);
    CreateSprite(BITMAP_LIGHT, Position, 1.f, Light, o);
    Vector(0.5f, 0.5f, 0.5f, Light);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.5f, Light, o, Rotation);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.5f, Light, o, 360.f - Rotation);

    b->TransformPosition(BoneTransform[6], p, Position, true);
    Vector(Luminosity * 0.f, Luminosity * 0.5f, Luminosity * 1.f, Light);
    CreateSprite(BITMAP_LIGHT, Position, 1.f, Light, o);
    Vector(0.5f, 0.5f, 0.5f, Light);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.5f, Light, o, Rotation);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.5f, Light, o, 360.f - Rotation);

    b->TransformPosition(BoneTransform[8], p, Position, true);
    Vector(Luminosity * 0.f, Luminosity * 0.5f, Luminosity * 1.f, Light);
    CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);
    Vector(0.5f, 0.5f, 0.5f, Light);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, Rotation);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, 360.f - Rotation);
}

void RenderGreatLordScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    auto Rotation = (float)(rand() % 360);
    Luminosity    = (float)sinf((WorldTime) * 0.002f) * 0.3f + 0.7f;

    Vector(0.f, 0.f, 0.f, p);

    b->TransformPosition(BoneTransform[1], p, Position, true);
    Vector(Luminosity * 0.f, Luminosity * 0.5f, Luminosity * 1.f, Light);
    CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);
    Vector(0.5f, 0.5f, 0.5f, Light);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, Rotation);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, 360.f - Rotation);
}

void RenderDivineSwordOfArchangelAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 1.f, Luminosity * 0.3f, Luminosity * 0.1f, Light);

    Vector(0.f, 0.f, 0.f, p);

    for (int i = 0; i < 7; ++i)
    {
        vec3_t Light2;
        Vector(0.4f, 0.4f, 0.4f, Light2);
        b->TransformPosition(BoneTransform[i + 2], p, Position, true);

        if (rand_fps_check(3))
        {
            CreateSprite(BITMAP_SHINY + 1, Position, 0.6f, Light2, o, (float)(rand() % 360));
        }
        CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);
    }

    if (((o->CurrentAction < PLAYER_WALK_MALE || o->CurrentAction > PLAYER_RUN_RIDE_WEAPON) &&
         (o->CurrentAction < PLAYER_ATTACK_SKILL_SWORD1 || o->CurrentAction > PLAYER_ATTACK_SKILL_SWORD5)))
    {
        vec3_t pos, delta, angle;

        Vector(0.f, 0.f, 0.f, p);
        Vector(-90.f, (float)(rand() % 360), o->Angle[2] - 45, angle);
        b->TransformPosition(BoneTransform[3], p, pos, true);
        b->TransformPosition(BoneTransform[2], p, Position, true);

        VectorSubtract(pos, Position, delta);
    }
}

void RenderDivineCbOfArchangelAura(LinkedWeaponEffectScratch& scratch)
{
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
        Vector(Luminosity * 1.f, Luminosity * 0.3f, Luminosity * 0.1f, Light);
        /*
            for ( i=0; i<4; ++i )
            {
                vec3_t Light2;
                Vector ( 0.4f, 0.4f, 0.4f, Light2 );
                Vector(0.f,i*30.f-10.f,0.f,p);
                b->TransformPosition(BoneTransform[0],p,Position,true);

                if ( rand_fps_check(3) )
                {
                    CreateSprite(BITMAP_SHINY+1,Position,0.6f,Light2, o, ( float)( rand()%360));
                }
                CreateSprite(BITMAP_LIGHT,Position,1.f,Light,o);
            }
    */
}

void RenderGreatReignCrossbowAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(0.f, 0.f, 10.f, p);

    for (int i = 1; i < 6; ++i)
    {
        Vector(Luminosity * 0.5f, Luminosity * 0.5f, Luminosity * 0.8f, Light);
        b->TransformPosition(BoneTransform[i], p, Position, true);

        CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o);

        if (i == 5)
        {
            Vector(1.f, 1.f, 1.f, Light);
            CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);
        }
        else
            CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);
    }
}

void RenderGrandSoulShieldAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 0.6f, Luminosity * 0.6f, Luminosity * 2.f, Light);

    Vector(15.f, -15.f, 0.f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.5f, Light, o);
    CreateSprite(BITMAP_LIGHT, Position, Luminosity + 1.5f, Light, o);
}

void RenderElementalMaceAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 1.f, Luminosity * 0.9f, Luminosity * 0.f, Light);

    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);

    Vector(0.5f, 0.5f, 0.5f, Light);
    CreateSprite(BITMAP_LIGHT, Position, sinf(WorldTime * 0.002f) + 0.5f, Light, o);
}

void RenderBattleScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    float Scale = sinf(WorldTime * 0.001f) + 1.f;
    Vector(Luminosity * 0.2f, Luminosity * 0.1f, Luminosity * 3.f, Light);
    Vector(-15.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, Scale, Light, o);
    Vector(10.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, Scale, Light, o);

    Scale      = sinf(WorldTime * 0.01f) * 360;
    Luminosity = sinf(WorldTime * 0.001f) * 0.5f + 0.5f;
    Vector(Luminosity, Luminosity, Luminosity, Light);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.6f, Light, o, 360 - Scale);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.6f, Light, o, Scale);
}

void RenderMasterScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    for (int i = 1; i < 5; i++)
    {
        Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.35f + 0.65f;
        Vector(Luminosity * 0.6f, Luminosity * 0.8f, Luminosity * 1.f, Light);
        Vector(-10.f, 0.f, 0.f, p);
        b->TransformPosition(BoneTransform[i + 1], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, /*Luminosity**/ 1.f, Light, o);

        if (i == 3)
        {
            Vector(0.5f, 0.5f, 0.5f, Light);
            CreateSprite(BITMAP_SHINY + 1, Position, 0.6f, Light, o, rand() % 360);
        }
    }
}

void RenderGreatScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Luminosity = sinf(WorldTime * 0.001f) * 0.5f + 0.7f;
    Vector(Luminosity * 1.f, Luminosity * 0.8f, Luminosity * 0.6f, Light);
    Vector(0.f, 0.f, 0.f, p);

    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
    CreateSprite(BITMAP_SHINY + 1, Position, Luminosity * 0.5f, Light, o);

    Vector(Luminosity * -10.f, 0.f, 0.f, p);
    Vector(0.6f, 0.8f, 1.f, Light);
    Luminosity = rand() % 360;
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 0.7f, Light, o);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.5f, Light, o, Luminosity);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.4f, Light, o, 360 - Luminosity);
}

void RenderLordScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(1.f, 0.6f, 0.3f, Light);
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);

    for (int i = 0; i < 3; ++i)
    {
        Vector(i * 15.f - 10.f, 0.f, 0.f, p);
        b->TransformPosition(BoneTransform[2], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);
        CreateSprite(BITMAP_SHINY + 1, Position, 0.4f, Light, o, rand() % 360);
    }
}

void RenderDivineScepterOfArchangelAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 1.f, Luminosity * 0.3f, Luminosity * 0.1f, Light);
    Vector(0.f, 0.f, 0.f, p);
    vec3_t Light2;
    Vector(0.4f, 0.4f, 0.4f, Light2);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    if (rand_fps_check(3))
    {
        CreateSprite(BITMAP_SHINY + 1, Position, 0.6f, Light2, o, (float)(rand() % 360));
    }
    CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);
}

void RenderKnightBladeAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    for (int i = 0; i < 2; i++)
    {
        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(BoneTransform[i + 1], p, Position, true);
        Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.35f + 0.65f;
        Vector(Luminosity * 0.43f, Luminosity * 0.14f, Luminosity * 0.6f, Light);
        CreateSprite(BITMAP_LIGHT, Position, Luminosity * 0.9f, Light, o);
        Vector(0.3f, 0.3f, 0.3f, Light);
        CreateSprite(BITMAP_LIGHT, Position, float(sinf(WorldTime * 0.002f) * 0.5f) + 0.4f, Light, o);
    }
}

void RenderArrowViperBowAura(LinkedWeaponEffectScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    float Scale = sinf(WorldTime * 0.001f) + 1.f;
    Vector(Luminosity * 3.f, Luminosity, Luminosity, Light);
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[6], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, Scale * 0.8f, Light, o);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, Scale * 0.8f, Light, o);

    float Rotation = sinf(WorldTime * 0.01f) * 360;
    Luminosity     = sinf(WorldTime * 0.001f) * 0.3 + 0.3f;
    Vector(Luminosity, Luminosity, Luminosity, Light);
    if (!c->SafeZone)
    {
        Vector(10.f, 0.f, 0.f, p);
        b->TransformPosition(BoneTransform[9], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, Scale * 0.8f, Light, o);
        Vector(Luminosity * 3.0f, Luminosity, Luminosity, Light);
        CreateSprite(BITMAP_SHINY + 1, Position, 0.8f, Light, o, 360 - Rotation);
        CreateSprite(BITMAP_SHINY + 1, Position, 0.8f, Light, o, Rotation);
    }
}

void RenderDarkReignBladeAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    if (o->CurrentAction == PLAYER_RUN_TWO_HAND_SWORD_TWO && gMapManager.WorldActive != WD_10HEAVEN &&
        rand_fps_check(2))
    {
        if (!g_Direction.m_CKanturu.IsMayaScene())
        {
            Vector(1.f, 1.f, 1.f, Light);
            Vector(0.f, 0.f, 0.f, p);
            b->TransformPosition(BoneTransform[1], p, Position, true);
            Position[0] += rand() % 30 - 15.f;
            Position[1] += rand() % 30 - 15.f;
            Position[2] += 20.f;

            vec3_t Angle;
            for (int i = 0; i < 4; i++)
            {
                Vector((float)(rand() % 60 + 60 + 90), 0.f, o->Angle[2], Angle);  //(float)(rand()%30),Angle);
                CreateJoint(BITMAP_JOINT_SPARK, Position, Position, Angle);
                CreateParticle(BITMAP_SPARK, Position, Angle, Light);
            }
        }
    }
}

void RenderDragonSpearAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 0.2f, Luminosity * 0.1f, Luminosity * 0.8f, Light);
    Vector(0.f, 0.f, 0.f, p);

    for (int i = 1; i < 9; i++)
    {
        b->TransformPosition(BoneTransform[i], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);
    }
}

void RenderFlambergeAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.8f, 0.6f, 0.2f, Light);
    b->TransformByObjectBone(Position, Object, 11);  // Gold01
    CreateSprite(BITMAP_LIGHT, Position, 0.6f, Light, o);
    CreateSprite(BITMAP_LIGHT, Position, 0.6f, Light, o);

    Vector(0.3f, 0.8f, 0.7f, Light);
    b->TransformByObjectBone(Position, Object, 12);  // b01
    CreateSprite(BITMAP_LIGHT, Position, 0.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 13);  // n02
    CreateSprite(BITMAP_LIGHT, Position, 0.5f, Light, o);

    b->TransformByObjectBone(Position, Object, 12);  // n04
    CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
    b->TransformByObjectBone(Position, Object, 13);  // b03
    CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);

    Vector(0.9f, 0.1f, 0.1f, Light);
    b->TransformByObjectBone(Position, Object, 1);  // Zx01
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.8f, Light, o);
    b->TransformByObjectBone(Position, Object, 2);  // Zx02
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.7f, Light, o);
    b->TransformByObjectBone(Position, Object, 3);  // Zx03
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.7f, Light, o);
    b->TransformByObjectBone(Position, Object, 4);  // Zx04
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.7f, Light, o);
    b->TransformByObjectBone(Position, Object, 5);  // Zx05
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.6f, Light, o);
    b->TransformByObjectBone(Position, Object, 6);  // Zx06
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 7);  // Zx07
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.5f, Light, o);
}

void RenderSwordBreakerAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.1f, 0.9f, 0.1f, Light);

    b->TransformByObjectBone(Position, Object, 1);  // Zx01
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.6f, Light, o);
    b->TransformByObjectBone(Position, Object, 2);  // Zx02
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 3);  // Zx03
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 4);  // Zx04
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 5);  // Zx05
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.4f, Light, o);
    b->TransformByObjectBone(Position, Object, 6);  // Zx06
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.3f, Light, o);
    b->TransformByObjectBone(Position, Object, 7);  // Zx07
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.3f, Light, o);

    for (int i = 1; i <= 7; i++)
    {
        if (!rand_fps_check(4))
        {
            continue;
        }

        Vector(0.f, 0.f, 0.f, Position);
        b->TransformByObjectBone(Position, Object, i);
        CreateParticle(BITMAP_WATERFALL_4, Position, Object->Angle, Light, 12, 0.5f, Object);
    }
}

void RenderImperialSwordAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    float fRendomScale = (float)((rand() % 15) / 30.0f) + 0.5f;
    Vector(0.f, 0.f, 0.f, Position);
    Vector(0.1f, 0.4f, 0.9f, Light);
    b->TransformPosition(BoneTransform[8], Position, p, true);  // Zx01
    CreateSprite(BITMAP_FLARE_BLUE, p, 0.4f, o->Light, o);
    CreateSprite(BITMAP_SHINY + 6, p, fRendomScale, Light, o);

    // 잔상 Zx01
    vec3_t vColor;
    VectorCopy(p, o->EyeLeft);
    Vector(0.f, 0.f, 0.9f, vColor);
    if (rand_fps_check(1))
    {
        CreateJoint(BITMAP_JOINT_ENERGY, p, p, o->Angle, 17, o, 25.f);
        //CreateEffect(MODEL_EFFECT_TRACE, p, o->Angle, vColor, 0, NULL, -1, 0, 0, 0, 25.f);
    }

    b->TransformPosition(BoneTransform[9], Position, p, true);  // Zx02
    CreateSprite(BITMAP_FLARE_BLUE, p, 0.4f, o->Light, o);
    CreateSprite(BITMAP_SHINY + 6, p, fRendomScale, Light, o);
    b->TransformPosition(BoneTransform[10], Position, p, true);  // Zx03
    CreateSprite(BITMAP_FLARE_BLUE, p, 0.4f, o->Light, o);
    CreateSprite(BITMAP_SHINY + 6, p, 0.4f, Light, o);
    b->TransformPosition(BoneTransform[11], Position, p, true);  // Zx04
    CreateSprite(BITMAP_FLARE_BLUE, p, 0.4f, o->Light, o);
    CreateSprite(BITMAP_SHINY + 6, p, 0.4f, Light, o);

    // 칼주변
    Vector(0.0f, 0.3f, 0.7f, Light);
    b->TransformPosition(BoneTransform[2], Position, p, true);  // rx01
    CreateSprite(BITMAP_LIGHTMARKS, p, 1.0f, Light, o);
    b->TransformPosition(BoneTransform[3], Position, p, true);  // rx02
    CreateSprite(BITMAP_LIGHTMARKS, p, 0.8f, Light, o);
    b->TransformPosition(BoneTransform[4], Position, p, true);  // rx03
    CreateSprite(BITMAP_LIGHTMARKS, p, 0.6f, Light, o);
    b->TransformPosition(BoneTransform[5], Position, p, true);  // rx04
    CreateSprite(BITMAP_LIGHTMARKS, p, 0.4f, Light, o);
    b->TransformPosition(BoneTransform[6], Position, p, true);  // Zx05
    CreateSprite(BITMAP_LIGHTMARKS, p, 0.2f, Light, o);
    b->TransformPosition(BoneTransform[7], Position, p, true);  // Zx06
    CreateSprite(BITMAP_LIGHTMARKS, p, 0.1f, Light, o);
}

void RenderFrostMaceAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    vec3_t vDPos;
    Vector(0.5f, 0.8f, 0.5f, Light);
    // Zx04
    b->TransformByObjectBone(Position, Object, 11);
    CreateSprite(BITMAP_SHINY + 6, Position, 0.2f, Light, o);
    // Zx05
    b->TransformByObjectBone(Position, Object, 10);
    CreateSprite(BITMAP_SHINY + 6, Position, 0.2f, Light, o);

    Vector(0.9f, 0.1f, 0.3f, Light);
    // Zx02
    b->TransformByObjectBone(Position, Object, 9);
    CreateSprite(BITMAP_SHINY + 6, Position, 0.2f, Light, o);
    // Zx03
    b->TransformByObjectBone(Position, Object, 8);
    CreateSprite(BITMAP_SHINY + 6, Position, 0.2f, Light, o);
    // Zx01
    b->TransformByObjectBone(Position, Object, 1);
    CreateSprite(BITMAP_SHINY + 6, Position, 0.2f, Light, o);
    CreateSprite(BITMAP_LIGHT, Position, 0.8f, Light, o);

    Vector(0.5f, 0.8f, 0.6f, Light);
    // Zx001
    b->TransformByObjectBone(Position, Object, 24);
    CreateSprite(BITMAP_SHINY + 6, Position, 0.3f, Light, o);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);
    CreateSprite(BITMAP_PIN_LIGHT, Position, 0.5f, Light, o, ((int)(WorldTime * 0.04f) % 360));
    CreateSprite(BITMAP_PIN_LIGHT, Position, 0.7f, Light, o, -((int)(WorldTime * 0.03f) % 360));
    CreateSprite(BITMAP_PIN_LIGHT, Position, 0.9f, Light, o, ((int)(WorldTime * 0.02f) % 360));

    if (rand_fps_check(3))
    {
        float fTemp = Position[2];
        Position[2] -= 15.f;
        Vector(0.5f, 0.8f, 0.8f, Light);
        CreateParticle(BITMAP_CLUD64, Position, o->Angle, Light, 9, 0.4f);
        Position[2] = fTemp;
    }

    Vector(0.5f, 0.8f, 0.6f, Light);
    vDPos[0] = Position[0] + ((float)(rand() % 20 - 10) * 3.f);
    vDPos[1] = Position[1] + ((float)(rand() % 20 - 10) * 3.f);
    vDPos[2] = Position[2] + ((float)(rand() % 20 - 10) * 3.f);

    if (rand_fps_check(10))
    {
        CreateEffect(MODEL_STAR_SHINE, vDPos, o->Angle, Light, 0, Object, -1, 0, 0, 0, 0.22f);
    }

    // Zx06
    b->TransformByObjectBone(Position, Object, 12);
    CreateSprite(BITMAP_LIGHT, Position, 0.2f, Light, o);
    // Zx07
    b->TransformByObjectBone(Position, Object, 13);
    CreateSprite(BITMAP_LIGHT, Position, 0.2f, Light, o);
    // Zx08
    b->TransformByObjectBone(Position, Object, 14);
    CreateSprite(BITMAP_LIGHT, Position, 0.2f, Light, o);
    // Zx09
    b->TransformByObjectBone(Position, Object, 15);
    CreateSprite(BITMAP_LIGHT, Position, 0.2f, Light, o);
    // Zx10
    b->TransformByObjectBone(Position, Object, 16);
    CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
    // Zx11
    b->TransformByObjectBone(Position, Object, 17);
    CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
    // Zx12
    b->TransformByObjectBone(Position, Object, 18);
    CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
    // Zx13
    b->TransformByObjectBone(Position, Object, 19);
    CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
    // Zx14
    b->TransformByObjectBone(Position, Object, 20);
    CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
    // Zx15
    b->TransformByObjectBone(Position, Object, 21);
    CreateSprite(BITMAP_LIGHT, Position, 0.4f, Light, o);
    // Zx16
    b->TransformByObjectBone(Position, Object, 22);
    CreateSprite(BITMAP_LIGHT, Position, 0.4f, Light, o);
    // Zx17
    b->TransformByObjectBone(Position, Object, 23);
    CreateSprite(BITMAP_LIGHT, Position, 0.4f, Light, o);
}

void RenderAbsoluteScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    float  fRandomScale;
    vec3_t vPosZx01, vPosZx02, vLight1, vLight2, vDLight;

    float fLumi = absf((sinf(WorldTime * 0.0008f))) * 0.8 + 0.2f;
    Vector(fLumi * 0.6f, fLumi * 0.5f, fLumi * 0.8f, vDLight);

    Vector(0.6f, 0.5f, 0.8f, vLight1);
    Vector(0.8f, 0.8f, 0.8f, vLight2);
    b->TransformByObjectBone(vPosZx01, Object, 3);  // Zx01
    b->TransformByObjectBone(vPosZx02, Object, 4);  // Zx02

    if (((int)WorldTime / 100) % 10 == 0)
    {
        Object->m_iAnimation = rand() % 100;
        Object->EyeRight[0]  = (rand() % 10 - 5);
        Object->EyeRight[1]  = (rand() % 10 - 5);
        Object->EyeRight[2]  = (rand() % 10 - 5);
        Object->EyeRight2[0] = (rand() % 10 - 5) * 1.2f;
        Object->EyeRight2[1] = (rand() % 10 - 5) * 1.2f;
        Object->EyeRight2[2] = (rand() % 10 - 5) * 1.2f;
    }
    // Object->m_iAnimation Random Texture
    int iRandomTexure1, iRandomTexure2;
    iRandomTexure1 = (Object->m_iAnimation / 10) % 3;  // 3개
    iRandomTexure2 = (Object->m_iAnimation) % 3;       // 3개

    // Zx01
    fRandomScale = (float)(rand() % 10) / 10.0f + 1.0f;  //(1.0~2.0)
    CreateSprite(BITMAP_LIGHT, vPosZx01, fRandomScale, vLight1, o);
    CreateSprite(BITMAP_SHINY + 1, vPosZx01, 0.5f, vDLight, o);
    VectorAdd(vPosZx01, Object->EyeRight, vPosZx01);
    CreateSprite(BITMAP_LIGHTNING_MEGA1 + iRandomTexure1, vPosZx01, (((rand() % 11) - 20) / 100.f) + 0.5f,
                 vLight2, o, rand() % 380);

    // Zx02
    fRandomScale = (float)((rand() % 10) / 5.0f) + 1.5f;  //(2.0~3.25)
    CreateSprite(BITMAP_LIGHT, vPosZx02, fRandomScale, vLight1, o);
    CreateSprite(BITMAP_SHINY + 1, vPosZx02, 1.0f, vDLight, o);
    VectorAdd(vPosZx02, Object->EyeRight2, vPosZx02);
    CreateSprite(BITMAP_LIGHTNING_MEGA1 + iRandomTexure1, vPosZx02, (((rand() % 11) - 20) / 50.f) + 0.8f,
                 vLight2, o, rand() % 380);
}

void RenderStingerBowAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    vec3_t vZX03, vZx04;
    VectorCopy(o->Position, vZX03);
    VectorCopy(o->Position, vZx04);
    int iNumCreateFeather = rand() % 3;

    Vector(0.2f, 0.25f, 0.3f, Light);

    for (int i = 0; i <= 43; i++)
    {
        if (i == 1)
        {
            continue;
        }
        b->TransformByObjectBone(Position, Object, i);  //
        CreateSprite(BITMAP_LIGHT, Position, 0.8f, Light, Object);
    }

    if (o->AnimationFrame >= 4.5f && o->AnimationFrame <= 5.0f && rand_fps_check(1))
    {
        for (int i = 0; i < iNumCreateFeather; i++)
        {
            CreateEffect(MODEL_FEATHER, vZX03, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 0.6f);
            CreateEffect(MODEL_FEATHER, vZX03, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 0.6f);
            CreateEffect(MODEL_FEATHER, vZx04, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 0.6f);
            CreateEffect(MODEL_FEATHER, vZx04, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 0.6f);
        }
    }
}

void RenderDeadlyStaffAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.f, 0.f, 0.f, Position);
    Vector(0.8f, 0.3f, 0.1f, Light);
    b->TransformPosition(BoneTransform[4], Position, p, true);  // Rx01
    CreateSprite(BITMAP_LIGHT, p, 0.8f, Light, o);
    b->TransformPosition(BoneTransform[5], Position, p, true);  // Rx02
    CreateSprite(BITMAP_LIGHT, p, 0.4f, Light, o);
    b->TransformPosition(BoneTransform[6], Position, p, true);  // Zx02
    CreateSprite(BITMAP_LIGHT, p, 0.8f, Light, o);
    b->TransformPosition(BoneTransform[7], Position, p, true);  // Zx03
    CreateSprite(BITMAP_LIGHT, p, 0.8f, Light, o);
    b->TransformPosition(BoneTransform[8], Position, p, true);  // Zx04
    CreateSprite(BITMAP_LIGHT, p, 2.0f, Light, o);
    b->TransformPosition(BoneTransform[9], Position, p, true);  // Zx05
    CreateSprite(BITMAP_LIGHT, p, 0.8f, Light, o);

    float  fLumi = absf((sinf(WorldTime * 0.001f))) * 0.8f + 0.2f;
    vec3_t vDLight;
    Vector(fLumi * 0.8f, fLumi * 0.1f, fLumi * 0.3f, vDLight);
    float fRendomScale = (float)(rand() % 10) / 20.0f + 0.8f;  // (0.5~1.25)
    Vector(0.8f, 0.2f, 0.4f, Light);
    b->TransformPosition(BoneTransform[2], Position, p, true);  // Red01
    CreateSprite(BITMAP_LIGHT, p, 2.0f, vDLight, o);
    CreateSprite(BITMAP_SHINY + 6, p, fRendomScale, Light, o);
    b->TransformPosition(BoneTransform[3], Position, p, true);  // Red02
    CreateSprite(BITMAP_LIGHT, p, 2.0f, vDLight, o);
    CreateSprite(BITMAP_SHINY + 6, p, fRendomScale, Light, o);

    vec3_t vColor;
    VectorCopy(p, o->EyeRight);
    Vector(0.9f, 0.f, 0.f, vColor);
    if (rand_fps_check(1))
    {
        CreateJoint(BITMAP_JOINT_ENERGY, p, p, o->Angle, 47, o, 25.f);
    }
}

void RenderImperialStaffAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.f, 0.f, 0.f, Position);
    Vector(0.3f, 0.3f, 0.9f, Light);
    b->TransformPosition(BoneTransform[2], Position, p, true);  // Zx01
    CreateSprite(BITMAP_LIGHT, p, 2.f, Light, o);
    CreateSprite(BITMAP_LIGHT, p, 2.f, Light, o);
    b->TransformPosition(BoneTransform[3], Position, p, true);  // Zx02
    CreateSprite(BITMAP_LIGHT, p, 2.5f, Light, o);
    CreateSprite(BITMAP_LIGHT, p, 2.5f, Light, o);
    b->TransformPosition(BoneTransform[4], Position, p, true);  // Zx03
    CreateSprite(BITMAP_LIGHT, p, 3.f, Light, o);
    Vector(0.7f, 0.1f, 0.2f, Light);
    b->TransformPosition(BoneTransform[5], Position, p, true);  // Zx04
    CreateSprite(BITMAP_LIGHT, p, 2.f, Light, o);
    Vector(0.9f, 0.3f, 0.5f, Light);
    CreateSprite(BITMAP_SHINY + 6, p, 0.8f, Light, o);

    float fRendomScale = (float)(rand() % 15) / 20.0f + 1.0f;
    CreateSprite(BITMAP_SHINY + 1, p, fRendomScale, Light, o);
    CreateSprite(BITMAP_SHINY + 1, p, fRendomScale - 0.3f, Light, o, 90.0f);
    if (rand_fps_check(1))
    {
        CreateParticle(BITMAP_SPARK + 1, p, o->Angle, Light, 11, 2.0f);
        CreateJoint(BITMAP_JOINT_ENERGY, p, p, o->Angle, 17, o, 30.f);
        //vec3_t vColor;
        //Vector(0.f, 0.f, 0.9f, vColor);
        //CreateEffect(MODEL_EFFECT_TRACE, p, o->Angle, vColor, 0, NULL, -1, 0, 0, 0, 30.f);
    }

    // 잔상

    VectorCopy(p, o->EyeLeft);

    Vector(0.7f, 0.7f, 0.7f, Light);
    CreateSprite(BITMAP_SHINY + 2, p, 2.f, Light, o);
}

void RenderStaffVariant32Aura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    float  fRandomScale;
    vec3_t vLight1, vLight2;
    Vector(0.9f, 0.7f, 0.4f, vLight1);
    Vector(0.9f, 0.1f, 0.3f, vLight2);

    b->TransformByObjectBone(Position, Object, 1);  // Zx01
    Vector(1.0f, 0.1f, 0.2f, Light);
    CreateSprite(BITMAP_SHINY + 6, Position, 0.7f, Light, o);
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.6f, Light, o);
    CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);

    Vector(0.7f, 0.1f, 0.6f, Light);
    CreateSprite(BITMAP_SHOCK_WAVE, Position, 0.65f, Light, o, -((int)(WorldTime * 0.05f) % 360));
    // Object->Timer
    // Object->EyeRight
    Object->Timer += 0.01f * FPS_ANIMATION_FACTOR;
    if (Object->Timer <= 0.1f || Object->Timer > 0.9f)
    {
        Object->Timer = 0.15f;
        Vector(0.7f, 0.1f, 0.6f, Object->EyeRight);
    }
    if (Object->Timer > 0.5f)
    {
        Object->EyeRight[0] *= 0.95f;
        Object->EyeRight[1] *= 0.95f;
        Object->EyeRight[2] *= 0.95f;
    }

    CreateSprite(BITMAP_SHOCK_WAVE, Position, Object->Timer, Object->EyeRight, o);

    Vector(0.9f, 0.5f, 0.2f, Light);
    fRandomScale = (float)(rand() % 5) / 25.0f + 0.3f;  // (0.3~0.4)
    CreateSprite(BITMAP_LIGHTMARKS, Position, fRandomScale, Light, o);

    b->TransformByObjectBone(Position, Object, 2);  // Zx02
    CreateSprite(BITMAP_SHINY + 6, Position, 0.3f, vLight1, o);
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.4f, vLight2, o);

    b->TransformByObjectBone(Position, Object, 3);  // Zx03
    CreateSprite(BITMAP_SHINY + 6, Position, 0.2f, vLight1, o);
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.3f, vLight2, o);
}

void RenderCrimsongloryAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    vec3_t vDLight;
    Vector(0.8f, 0.6f, 0.2f, Light);
    b->TransformByObjectBone(Position, Object, 4);  // Zx03
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 5);  // Zx04
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 6);  // Zx05
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 7);  // Zx06
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 8);  // Zx07
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 9);  // Zx08
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 10);  // Zx09
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);

    float fLumi = absf((sinf(WorldTime * 0.0005f)));
    Vector(fLumi * 1.f, fLumi * 1.f, fLumi * 1.f, vDLight);
    b->TransformByObjectBone(Position, Object, 1);  // Zx01
    CreateSprite(BITMAP_FLARE_RED, Position, 0.5f, vDLight, o);
    b->TransformByObjectBone(Position, Object, 2);  // Zx02
    CreateSprite(BITMAP_FLARE_RED, Position, 0.3f, vDLight, o);
    b->TransformByObjectBone(Position, Object, 3);  // Zx002
    CreateSprite(BITMAP_FLARE_RED, Position, 0.3f, vDLight, o);
}

void RenderSalamanderShieldAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.9f, 0.f, 0.2f, Light);
    b->TransformByObjectBone(Position, Object, 1);  // Zx01
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);

    if (rand_fps_check(1))
    {
        Vector(1.f, 1.f, 1.f, Light);
        switch (rand() % 3)
        {
            case 0:
                CreateParticle(BITMAP_FIRE_HIK1, Position, Object->Angle, Light, 0, 0.7f);
                break;
            case 1:
                CreateParticle(BITMAP_FIRE_CURSEDLICH, Position, Object->Angle, Light, 4, 0.7f);
                break;
            case 2:
                CreateParticle(BITMAP_FIRE_HIK3, Position, Object->Angle, Light, 0, 0.7);
                break;
        }
    }
}

void RenderGuardianShiledAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.f, 0.f, 0.f, Position);
    float fLumi = fabs(sinf(WorldTime * 0.001f)) + 0.1f;
    Vector(0.8f * fLumi, 0.3f * fLumi, 0.8f * fLumi, Light);
    b->TransformPosition(BoneTransform[1], Position, p, true);  // b01
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[2], Position, p, true);  // Zx01
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[3], Position, p, true);  // Zx05
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[4], Position, p, true);  // Zx04
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[5], Position, p, true);  // Object04
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[6], Position, p, true);  // Object05
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[7], Position, p, true);  // Zx02
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[8], Position, p, true);  // Object01
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[9], Position, p, true);  // Object03
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
}

void RenderCrossShieldAura(LinkedWeaponEffectScratch& scratch)
{
    auto* Object = scratch.item;
    auto* b = scratch.model;
    vec3_t vPos, vLight;
    Vector(0.f, 0.f, 0.f, vPos);
    float fLumi = fabs(sinf(WorldTime * 0.001f)) + 0.1f;
    Vector(0.2f * fLumi, 0.2f * fLumi, 0.8f * fLumi, vLight);
    b->TransformByObjectBone(vPos, Object, 4);
    CreateSprite(BITMAP_LIGHT, vPos, 1.2f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 5);
    CreateSprite(BITMAP_LIGHT, vPos, 1.2f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 6);
    CreateSprite(BITMAP_LIGHT, vPos, 1.2f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 7);
    CreateSprite(BITMAP_LIGHT, vPos, 1.2f, vLight, Object);

    Vector(0.2f * fLumi, 0.6f * fLumi, 0.6f * fLumi, vLight);
    b->TransformByObjectBone(vPos, Object, 8);
    CreateSprite(BITMAP_LIGHT, vPos, 1.4f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 9);
    CreateSprite(BITMAP_LIGHT, vPos, 1.4f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 10);
    CreateSprite(BITMAP_LIGHT, vPos, 1.4f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 11);
    CreateSprite(BITMAP_LIGHT, vPos, 1.4f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 12);
    CreateSprite(BITMAP_LIGHT, vPos, 1.4f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 13);
    CreateSprite(BITMAP_LIGHT, vPos, 1.4f, vLight, Object);
}

void RenderChromaticStaffAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    vec3_t vPos, vLight;

    b->TransformByObjectBone(vPos, Object, 8);
    Vector(0.9f, 0.1f, 0.4f, vLight);
    CreateSprite(BITMAP_LIGHT, vPos, 3.5f, vLight, Object);
    vLight[0] = 0.1f + 0.8f * absf(sinf(WorldTime * 0.0008f));
    vLight[1] = 0.1f * absf(sinf(WorldTime * 0.0008f));
    vLight[2] = 0.1f + 0.4f * absf(sinf(WorldTime * 0.0008f));
    CreateSprite(BITMAP_MAGIC, vPos, 0.3f, vLight, Object);
    if (rand_fps_check(1))
    {
        CreateEffect(MODEL_MOONHARVEST_MOON, vPos, o->Angle, vLight, 2, NULL, -1, 0, 0, 0, 0.12f);
    }

    Vector(0.8f, 0.8f, 0.2f, vLight);
    CreateSprite(BITMAP_SHINY + 1, vPos, 1.0f, vLight, Object);

    //작은 구슬
    for (int i = 1; i < 8; i++)
    {
        b->TransformByObjectBone(vPos, Object, i);
        Vector(0.8f, 0.1f, 0.4f, vLight);
        CreateSprite(BITMAP_LIGHT, vPos, 0.6f, vLight, Object);
        CreateSprite(BITMAP_MAGIC, vPos, 0.12f, vLight, Object);
        Vector(0.8f, 0.8f, 0.2f, vLight);
        CreateSprite(BITMAP_SHINY + 1, vPos, 0.3f, vLight, Object);
    }
}

void RenderRavenStickAura(LinkedWeaponEffectScratch& scratch)
{
    auto* Object = scratch.item;
    auto* b = scratch.model;
    vec3_t vPos, vLight;

    //zx01
    b->TransformByObjectBone(vPos, Object, 1);
    Vector(0.4f, 0.2f, 1.0f, vLight);
    CreateSprite(BITMAP_SHINY + 6, vPos, 1.4f, vLight, Object);
    Vector(0.7f, 0.1f, 0.9f, vLight);
    CreateSprite(BITMAP_LIGHT, vPos, 1.5f, vLight, Object);
    Vector(0.0f, 0.0f, 1.0f, vLight);
    CreateSprite(BITMAP_SHINY + 2, vPos, 1.5f, vLight, Object);
    Vector(0.4f, 0.4f, 1.0f, vLight);
    CreateSprite(BITMAP_PIN_LIGHT, vPos, 0.7f, vLight, Object, -((int)(WorldTime * 0.04f) % 360));
    CreateSprite(BITMAP_PIN_LIGHT, vPos, 0.8f, vLight, Object, -((int)(WorldTime * 0.03f) % 360));

    float quarterAngle, theta, fSize;
    quarterAngle = Q_PI / 180.0f * (int(WorldTime * 0.02f) % 90);
    theta        = absf(sinf(quarterAngle + Q_PI / 2));
    fSize        = absf(sinf(quarterAngle)) * 0.5f;
    Vector(0.7f * theta, 0.1f * theta, 0.9f * theta, vLight);
    CreateSprite(BITMAP_MAGIC, vPos, fSize, vLight, Object);
    quarterAngle = Q_PI / 180.0f * (int(WorldTime * 0.05f) % 60 + 30);
    theta        = absf(sinf(quarterAngle + Q_PI / 2));
    fSize        = absf(sinf(quarterAngle)) * 0.5f;
    Vector(0.1f + 0.7f * theta, 0.1f * theta, 0.1f + 0.3f * theta, vLight);
    CreateSprite(BITMAP_MAGIC, vPos, fSize, vLight, Object);

    //zx02
    Vector(0.9f, 0.0f, 0.1f, vLight);
    b->TransformByObjectBone(vPos, Object, 2);
    CreateSprite(BITMAP_SHINY + 6, vPos, 0.8f, vLight, Object);

    //zx03
    Vector(0.9f, 0.4f, 0.7f, vLight);
    b->TransformByObjectBone(vPos, Object, 3);
    CreateSprite(BITMAP_SHINY + 6, vPos, 0.6f, vLight, Object);
}

void RenderBeurobaAura(LinkedWeaponEffectScratch& scratch)
{
    auto* Object = scratch.item;
    auto* b = scratch.model;
    vec3_t vPos, vLight;

    //zx01, zx02
    Vector(0.9f, 0.2f, 0.7f, vLight);
    b->TransformByObjectBone(vPos, Object, 3);
    CreateSprite(BITMAP_SHINY + 6, vPos, 0.8f, vLight, Object);
    CreateSprite(BITMAP_SHINY + 6, vPos, 0.3f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 4);
    CreateSprite(BITMAP_SHINY + 6, vPos, 0.8f, vLight, Object);
    CreateSprite(BITMAP_SHINY + 6, vPos, 0.3f, vLight, Object);

    //bone02
    Vector(0.2f, 0.9f, 0.1f, vLight);
    b->TransformByObjectBone(vPos, Object, 5);
    CreateSprite(BITMAP_LIGHT, vPos, 1.5f, vLight, Object);
}

void RenderStrykerScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    vec3_t vPos, vLight;
    float  fSize = 0.0f;

    //rx01
    b->TransformByObjectBone(vPos, Object, 5);
    Vector(0.5f, 0.8f, 0.9f, vLight);
    CreateSprite(BITMAP_SHINY + 1, vPos, 0.5f, vLight, Object);
    Vector(0.4f, 0.7f, 0.9f, vLight);
    CreateSprite(BITMAP_LIGHTMARKS, vPos, 1.0f, vLight, Object);

    Vector(0.4f, 0.6f, 0.9f, vLight);
    if (int(WorldTime) % 14 == 0)
        CreateParticle(BITMAP_SHINY + 6, vPos, o->Angle, vLight, 1);

    //rx02
    Vector(0.5f, 0.6f, 0.9f, vLight);
    b->TransformByObjectBone(vPos, Object, 6);
    CreateSprite(BITMAP_SHINY + 1, vPos, 1.1f, vLight, Object);

    //zx 01, 02
    Vector(0.8f, 0.5f, 0.2f, vLight);
    b->TransformByObjectBone(vPos, Object, 2);
    CreateSprite(BITMAP_SHINY + 1, vPos, 0.5f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 3);
    CreateSprite(BITMAP_SHINY + 1, vPos, 0.5f, vLight, Object);

    //zx03
    Vector(1.0f, 1.0f, 1.0f, vLight);
    b->TransformByObjectBone(vPos, Object, 4);
    fSize = 0.5f * absf((sinf(WorldTime * 0.0015f)));
    CreateSprite(BITMAP_FLARE, vPos, fSize, vLight, Object);
}

void RenderAirLynBowAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    vec3_t vPos, vLight;
    float  quarterAngle, theta, fSize;

    //zx02, 03
    Vector(0.2f, 0.8f, 0.5f, vLight);
    int iBoneNum[2] = {7, 11};

    for (int i = 0; i < 2; i++)
    {
        b->TransformByObjectBone(vPos, Object, iBoneNum[i]);

        CreateSprite(BITMAP_LIGHT, vPos, 0.8f, vLight, Object);
        CreateSprite(BITMAP_LIGHT, vPos, 0.8f, vLight, Object);

        quarterAngle = Q_PI / 180.0f * (int(WorldTime * 0.02f) % 90);
        theta        = absf(sinf(quarterAngle + Q_PI / 2));
        fSize        = absf(sinf(quarterAngle)) * 0.3f;
        Vector(0.2f * theta, 0.8f * theta, 0.5f * theta, vLight);
        CreateSprite(BITMAP_SHOCK_WAVE, vPos, fSize, vLight, Object);

        quarterAngle = Q_PI / 180.0f * (int(WorldTime * 0.05f) % 60 + 30);
        theta        = absf(sinf(quarterAngle + Q_PI / 2));
        fSize        = absf(sinf(quarterAngle)) * 0.3f;
        Vector(0.2f * theta, 0.8f * theta, 0.5f * theta, vLight);
        CreateSprite(BITMAP_SHOCK_WAVE, vPos, fSize, vLight, Object);
    }

    //model_bow action, frame
    if (Engine::Object::IsAttackAction(o->CurrentAction))
    {
        Vector(0.2f, 0.8f, 0.5f, vLight);
        for (int i = 0; i < 8; i++)
        {
            b->TransformByObjectBone(vPos, Object, 22 + i);
            CreateSprite(BITMAP_FLARE, vPos, 0.4f, vLight, Object);
        }
    }
}

void RenderSword35WingAura(LinkedWeaponEffectScratch& scratch)
{
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    vec3_t vLight;
    float  fSize = (double)(rand() % 30) / 300.0;
    Vector(0.18f, 0.45f, 0.22f, vLight);
    Vector(0.f, 0.f, 0.f, p);
    for (int i = 0; i < 8; ++i)
    {
        b->TransformPosition(BoneTransform[3 + i], p, Position, true);
        CreateSprite(BITMAP_LIGHT_MARKS, Position, fSize + 0.3f, vLight, Object, rand() % 360);
    }
    for (int i = 0; i < 8; ++i)
    {
        b->TransformPosition(BoneTransform[13 + i], p, Position, true);
        CreateSprite(BITMAP_LIGHT_MARKS, Position, fSize + 0.3f, vLight, Object, rand() % 360);
    }
}


using WeaponAuraHandler = void (*)(LinkedWeaponEffectScratch&);
struct WeaponAuraRoute
{
    int modelType;
    WeaponAuraHandler draw;
};

constexpr WeaponAuraRoute kWeaponAuraRoutes[] = {
    {MODEL_TIGER_BOW, RenderTigerBowAura},
    {MODEL_SILVER_BOW, RenderTigerBowAura},
    {MODEL_CHAOS_NATURE_BOW, RenderTigerBowAura},
    {MODEL_CELESTIAL_BOW, RenderTigerBowAura},
    {MODEL_DIVINE_STAFF_OF_ARCHANGEL, RenderDivineStaffOfArchangelAura},
    {MODEL_SYLPH_WIND_BOW, RenderSylphWindBowAura},
    {MODEL_SOLEIL_SCEPTER, RenderSoleilScepterAura},
    {MODEL_BONE_BLADE, RenderBoneBladeAura},
    {MODEL_EXPLOSION_BLADE, RenderExplosionBladeAura},
    {MODEL_GRAND_VIPER_STAFF, RenderGrandViperStaffAura},
    {MODEL_DAYBREAK, RenderDaybreakAura},
    {MODEL_SWORD_DANCER, RenderSwordDancerAura},
    {MODEL_SHINING_SCEPTER, RenderShiningScepterAura},
    {MODEL_ALBATROSS_BOW, RenderAlbatrossBowAura},
    {MODEL_PLATINA_STAFF, RenderPlatinaStaffAura},
    {MODEL_STAFF_OF_KUNDUN, RenderStaffOfKundunAura},
    {MODEL_GREAT_LORD_SCEPTER, RenderGreatLordScepterAura},
    {MODEL_DIVINE_SWORD_OF_ARCHANGEL, RenderDivineSwordOfArchangelAura},
    {MODEL_DIVINE_CB_OF_ARCHANGEL, RenderDivineCbOfArchangelAura},
    {MODEL_GREAT_REIGN_CROSSBOW, RenderGreatReignCrossbowAura},
    {MODEL_GRAND_SOUL_SHIELD, RenderGrandSoulShieldAura},
    {MODEL_ELEMENTAL_MACE, RenderElementalMaceAura},
    {MODEL_BATTLE_SCEPTER, RenderBattleScepterAura},
    {MODEL_MASTER_SCEPTER, RenderMasterScepterAura},
    {MODEL_GREAT_SCEPTER, RenderGreatScepterAura},
    {MODEL_LORD_SCEPTER, RenderLordScepterAura},
    {MODEL_DIVINE_SCEPTER_OF_ARCHANGEL, RenderDivineScepterOfArchangelAura},
    {MODEL_KNIGHT_BLADE, RenderKnightBladeAura},
    {MODEL_ARROW_VIPER_BOW, RenderArrowViperBowAura},
    {MODEL_DARK_REIGN_BLADE, RenderDarkReignBladeAura},
    {MODEL_RUNE_BLADE, RenderDarkReignBladeAura},
    {MODEL_DRAGON_SPEAR, RenderDragonSpearAura},
    {MODEL_FLAMBERGE, RenderFlambergeAura},
    {MODEL_SWORD_BREAKER, RenderSwordBreakerAura},
    {MODEL_IMPERIAL_SWORD, RenderImperialSwordAura},
    {MODEL_FROST_MACE, RenderFrostMaceAura},
    {MODEL_ABSOLUTE_SCEPTER, RenderAbsoluteScepterAura},
    {MODEL_STINGER_BOW, RenderStingerBowAura},
    {MODEL_DEADLY_STAFF, RenderDeadlyStaffAura},
    {MODEL_IMPERIAL_STAFF, RenderImperialStaffAura},
    {MODEL_STAFF + 32, RenderStaffVariant32Aura},
    {MODEL_CRIMSONGLORY, RenderCrimsongloryAura},
    {MODEL_SALAMANDER_SHIELD, RenderSalamanderShieldAura},
    {MODEL_GUARDIAN_SHILED, RenderGuardianShiledAura},
    {MODEL_CROSS_SHIELD, RenderCrossShieldAura},
    {MODEL_CHROMATIC_STAFF, RenderChromaticStaffAura},
    {MODEL_RAVEN_STICK, RenderRavenStickAura},
    {MODEL_BEUROBA, RenderBeurobaAura},
    {MODEL_STRYKER_SCEPTER, RenderStrykerScepterAura},
    {MODEL_AIR_LYN_BOW, RenderAirLynBowAura},
    {MODEL_SWORD_35_WING, RenderSword35WingAura},
};

constexpr auto BuildWeaponAuraIndex()
{
    std::array<WeaponAuraHandler, MAX_MODELS> index{};
    for (const auto& route : kWeaponAuraRoutes)
        index[route.modelType] = route.draw;
    return index;
}

constexpr auto kWeaponAuraIndex = BuildWeaponAuraIndex();

void RenderLinkedWeaponAura(CHARACTER* character, OBJECT* object, OBJECT* item, BMD* model, int modelType,
                           vec3_t& relative, vec3_t& position)
{
    // Keep the random draw even when this model does not have a dedicated aura.
    const float luminosity = (float)(rand() % 30 + 70) * 0.005f;
    const auto handler = kWeaponAuraIndex[modelType];
    if (handler == nullptr)
        return;

    vec3_t light;
    LinkedWeaponEffectScratch scratch{character, object, item, model, modelType, relative, position, light, luminosity};
    handler(scratch);
}
}

namespace
{
struct ArmorAttachmentPose
{
    int modelType;
    vec3_t anglesDeg;
    vec3_t offsetWorld;
};

constexpr ArmorAttachmentPose kArmorAttachmentPoses[] = {
    {MODEL_15GRADE_ARMOR_OBJ_ARMLEFT, {0.f, -90.f, 0.f}, {30.f, 0.f, 20.f}},
    {MODEL_15GRADE_ARMOR_OBJ_ARMRIGHT, {0.f, -90.f, 0.f}, {30.f, 0.f, -20.f}},
    {MODEL_15GRADE_ARMOR_OBJ_BODYLEFT, {0.f, -90.f, 0.f}, {5.f, -20.f, 0.f}},
    {MODEL_15GRADE_ARMOR_OBJ_BODYRIGHT, {0.f, -90.f, 0.f}, {5.f, -20.f, 0.f}},
    {MODEL_15GRADE_ARMOR_OBJ_BOOTLEFT, {0.f, 90.f, 180.f}, {20.f, 15.f, -10.f}},
    {MODEL_15GRADE_ARMOR_OBJ_BOOTRIGHT, {0.f, 90.f, 180.f}, {20.f, 15.f, 10.f}},
    {MODEL_15GRADE_ARMOR_OBJ_HEAD, {180.f, -90.f, 0.f}, {28.f, 20.f, 0.f}},
    {MODEL_15GRADE_ARMOR_OBJ_PANTLEFT, {0.f, 90.f, 180.f}, {25.f, 5.f, -5.f}},
    {MODEL_15GRADE_ARMOR_OBJ_PANTRIGHT, {0.f, 90.f, 180.f}, {25.f, 5.f, 5.f}},
};

bool TryArmorAttachmentPose(int modelType, float matrix[3][4])
{
    for (const auto& pose : kArmorAttachmentPoses)
    {
        if (pose.modelType != modelType)
            continue;
        AngleMatrix(pose.anglesDeg, matrix);
        for (int axis = 0; axis < 3; ++axis)
            matrix[axis][3] = pose.offsetWorld[axis];
        return true;
    }
    return false;
}

void ApplyShieldAttachmentOffset(int Type, vec3_t Angle, float Matrix[3][4])
{
    if (Type == MODEL_ELEMENTAL_SHIELD)
    {
        Vector(30.f, 0.f, 90.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = -20.f;
        Matrix[1][3] = 0.f;
        Matrix[2][3] = -20.f;
    }
    else if (Type == MODEL_LEGENDARY_SHIELD || Type == MODEL_GRAND_SOUL_SHIELD)
    {
        Vector(50.f, 0.f, 90.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = -28.f;
        Matrix[1][3] = 0.f;
        Matrix[2][3] = -25.f;
    }
    else if (Type == MODEL_SKULL_SHIELD)
    {
        Vector(30.f, 0.f, 90.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = -15.f;
        Matrix[1][3] = 0.f;
        Matrix[2][3] = -25.f;
    }
    else
    {
        Matrix[0][3] = -10.f;
        Matrix[1][3] = 0.f;
        Matrix[2][3] = 0.f;
    }
}

void SetStandardAttachmentPose(int Type, vec3_t Angle, float Matrix[3][4])
{
    if (Type == MODEL_DRAGON_SOUL_STAFF)
    {
        Vector(90.f + 20.f, 180.f, 90.f, Angle);
        AngleMatrix(Angle, Matrix);
    }
    else
    {
        Vector(90.f - 20.f, 0.f, 90.f, Angle);
        AngleMatrix(Angle, Matrix);
    }

    if (Type == MODEL_ARROW_VIPER_BOW)
    {
        Vector(-60.f, 0.f, -80.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = -5.f;
        Matrix[1][3] = 20.f;
        Matrix[2][3] = 0.f;
    }
    else if (Type == MODEL_STINGER_BOW)
    {
        Vector(-60.f, 0.f, -80.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = -5.f;
        Matrix[1][3] = 20.f;
        Matrix[2][3] = -5.f;
    }
    else if (Type == MODEL_AIR_LYN_BOW)
    {
        Vector(90.f, 0.f, -80.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = 10.f;
        Matrix[1][3] = 20.f;
        Matrix[2][3] = -5.f;
    }
    else if (Type >= MODEL_BOW && Type < MODEL_BOW + MAX_ITEM_INDEX)
    {
        Matrix[0][3] = -10.f;
        Matrix[1][3] = 5.f;
        Matrix[2][3] = 10.f;
    }
    else if (Type == MODEL_DRAGON_SOUL_STAFF)
    {
        Matrix[0][3] = -10.f;
        Matrix[1][3] = 5.f;
        Matrix[2][3] = -10.f;
    }
    else if (Type == MODEL_STAFF_OF_DESTRUCTION)
    {
        Matrix[0][3] = -10.f;
        Matrix[1][3] = 5.f;
        Matrix[2][3] = 10.f;
    }
    else if (Type >= MODEL_SHIELD && Type < MODEL_SHIELD + MAX_ITEM_INDEX)
    {
        ApplyShieldAttachmentOffset(Type, Angle, Matrix);
    }
    else
    {
        Matrix[0][3] = -20.f;
        Matrix[1][3] = 5.f;
        Matrix[2][3] = 40.f;
    }
}

void SelectLinkedAttachmentPose(int monsterType, int Type, float x, float y, float z,
                                float Matrix[3][4])
{
    vec3_t Angle{};
    if (monsterType >= MONSTER_STATUE_OF_SAINT_1 && monsterType <= MONSTER_STATUE_OF_SAINT_3)
    {
        SetStatueWeaponTransform(Type, Angle, Matrix);
    }
    else if (Type == MODEL_SWORD_35_WING)
    {
        Vector(x, y, z, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = 15.f;
        Matrix[1][3] = -5.f;
        Matrix[2][3] = 0.f;
    }
    else if (Type == MODEL_CAPE_OF_OVERRULE)
    {
        Vector(0.f, 90.f, 0.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = 10.f;
        Matrix[1][3] = -15.f;
        Matrix[2][3] = 0.f;
    }
    else if (Type >= MODEL_CAPE_OF_EMPEROR)
    {
        Vector(0.f, 90.f, 0.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = -47.f;
        Matrix[1][3] = -7.f;
        Matrix[2][3] = 0.f;
    }

    else if ((Type >= MODEL_CROSSBOW && Type < MODEL_ARROWS) ||
             (Type >= MODEL_SAINT_CROSSBOW && Type < MODEL_CELESTIAL_BOW) ||
             (Type >= MODEL_DIVINE_CB_OF_ARCHANGEL && Type < MODEL_ARROW_VIPER_BOW))
    {
        Vector(0.f, 20.f, 180.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = -10.f;
        Matrix[1][3] = 8.f;
        Matrix[2][3] = 40.f;
    }
    else if (!TryArmorAttachmentPose(Type, Matrix))
    {
        SetStandardAttachmentPose(Type, Angle, Matrix);
    }
}

struct LinkedEquipmentPlacement
{
    CHARACTER* character;
    OBJECT* owner;
    OBJECT* item;
    BMD* model;
    PART_t* part;
    int modelType;
    float x;
    float y;
    float z;
    bool boneLinked;
    bool rightHand;
};

void PlaceBoneLinkedEquipment(const LinkedEquipmentPlacement& placement)
{
    auto* c = placement.character;
    auto* o = placement.owner;
    auto* Object = placement.item;
    auto* b = placement.model;
    auto* f = placement.part;
    const int Type = placement.modelType;
    const bool bRightHandItem = placement.rightHand;
    float Matrix[3][4]{{1.f, 0.f, 0.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {0.f, 0.f, 1.f, 0.f}};
    SelectLinkedAttachmentPose(c->MonsterIndex, Type, placement.x, placement.y, placement.z, Matrix);

    if (g_CMonkSystem.IsRagefighterCommonWeapon(c->Class, Type))
    {
        Matrix[1][3] += 10.0f;
        Matrix[2][3] += 25.0f;
        b->BodyScale = 0.9f;
    }

    if (bRightHandItem == false && !(Type >= MODEL_SHIELD && Type < MODEL_SHIELD + MAX_ITEM_INDEX) &&
        Type != MODEL_ARROW_VIPER_BOW)
    {
        vec3_t vNewAngle;
        float  mNewRot[3][4];
        float  _Angle = 275.0f;
        if (g_CMonkSystem.IsRagefighterCommonWeapon(c->Class, Type))
        {
            _Angle = 265.0f;
            Matrix[1][3] += 7.0f;
        }
        Vector(145.f, 0.f, _Angle, vNewAngle);
        AngleMatrix(vNewAngle, mNewRot);
        mNewRot[0][3] = 0.f;
        mNewRot[1][3] = 10.f;
        mNewRot[2][3] = -30.f;

        Render::Skeletal::Pose::Compose(Matrix, mNewRot, Matrix);
    }

    R_ConcatTransforms(o->BoneTransform[f->LinkBone], Matrix, ParentMatrix);
    VectorCopy(c->Object.Position, b->BodyOrigin);
    Vector(0.f, 0.f, 0.f, Object->Angle);
}

void PlaceFreeLinkedEquipment(const LinkedEquipmentPlacement& placement, vec3_t p, vec3_t Position)
{
    auto* o = placement.owner;
    auto* Object = placement.item;
    auto* b = placement.model;
    auto* f = placement.part;
    const float x = placement.x;
    const float y = placement.y;
    const float z = placement.z;
    Vector(x, y, z, p);
    const auto& ownerBone = o->BoneTransform[f->LinkBone];
    VectorRotate(p, ownerBone, Position);
    VectorScale(Position, o->Scale, Position);
    VectorAdd(o->Position, Position, b->BodyOrigin);
    Vector(0.f, 0.f, 0.f, Object->Angle);
    // Wings and other unlinked items still use the owner's orientation.
    std::memcpy(ParentMatrix, ownerBone, sizeof(ParentMatrix));
}

void ApplyBossHeadAttachment(OBJECT* Object, BMD* b, int Type)
{
    if (Type == MODEL_BOSS_HEAD)
    {
        VectorAdd(b->BodyOrigin, BossHeadPosition, b->BodyOrigin);
        b->BoneHead = 0;
        Vector(0.f, 0.f, WorldTime, Object->Angle);
    }
}

void PrepareLinkedEquipmentModel(CHARACTER* c, OBJECT* o, OBJECT* Object, BMD* b, PART_t* f,
                                 int Type, int& RenderType)
{
    b->ContrastEnable = o->ContrastEnable;
    b->BodyScale      = o->Scale;
    b->CurrentAction  = f->CurrentAction;
    b->BodyHeight     = 0.f;

    Object->Type = Type;
    ItemObjectAttribute(Object);
    Object->EnableShadow    = o->EnableShadow;
    Object->m_bRenderShadow = o->m_bRenderShadow;
    Object->m_bySkillCount  = o->m_bySkillCount;
    b->LightEnable          = Object->LightEnable;
    b->LightEnable          = false;

    g_CharacterCopyBuff(Object, o);

    switch (Type)
    {
        case MODEL_WING_OF_RUIN:
            f->PlaySpeed = 0.15f;
            break;
    }

    if (c->MonsterIndex >= MONSTER_TERRIBLE_BUTCHER && c->MonsterIndex <= MONSTER_DOPPELGANGER_SUM)
    {
        if (gMapManager.WorldActive == WD_65DOPPLEGANGER1)
            RenderType = RENDER_DOPPELGANGER | RENDER_TEXTURE;
        else
            RenderType = RENDER_DOPPELGANGER | RENDER_BRIGHT | RENDER_TEXTURE;
    }
}

void AnimateLinkedEquipment(CHARACTER* c, OBJECT* o, OBJECT* Object, BMD* b, PART_t* f,
                            int Type, bool Link, vec3_t Position)
{
    if ((c->Skill == AT_SKILL_PENETRATION || c->Skill == AT_SKILL_PENETRATION_STR) &&
        ((o->Type == MODEL_PLAYER && Engine::Object::IsAttackAction(o->CurrentAction))))
    {
        if (o->AnimationFrame >= 5.f && o->AnimationFrame <= 10.f)
        {
            f->PriorAnimationFrame = 2.f;
            f->AnimationFrame      = 3.2f;
        }
    }
    if ((f->Type >= MODEL_WINGS_OF_DARKNESS && f->Type <= MODEL_WINGS_OF_DARKNESS) && c->SafeZone)
    {
        b->CurrentAction = 1;
    }
    if (!Link || (Type < MODEL_BOW || Type >= MODEL_BOW + MAX_ITEM_INDEX) || Type == MODEL_STINGER_BOW)
    {
        if (!g_isCharacterBuff(o, eDeBuff_Stun) && !g_isCharacterBuff(o, eDeBuff_Sleep))
        {
            b->PlayAnimation(&f->AnimationFrame, &f->PriorAnimationFrame, &f->PriorAction, f->PlaySpeed, Position,
                             Object->Angle);
        }
    }

    VectorCopy(b->BodyOrigin, Object->Position);
}

void ProjectLinkedEquipment(CHARACTER* c, OBJECT* Object, BMD* b, PART_t* f,
                            int Type, bool Link, bool Translate)
{
    OBB_t OBB{};
    vec3_t Temp{};
    b->Animation(BoneTransform, f->AnimationFrame, f->PriorAnimationFrame, f->PriorAction, Object->Angle, Object->Angle,
                 true, true, ParentMatrix);
    if (g_CMonkSystem.IsRagefighterCommonWeapon(c->Class, Type) && !Link)
    {
        float _KnightScale = 0.9f;
        if (Type == MODEL_FLAIL)
            b->InterpolationTrans(BoneTransform[0], BoneTransform[2], _KnightScale);
        b->Transform(BoneTransform, Temp, Temp, &OBB, Translate, _KnightScale);
    }
    else
        b->Transform(BoneTransform, Temp, Temp, &OBB, Translate);
}

void DrawLinkedEquipmentMesh(CHARACTER* c, OBJECT* o, OBJECT* Object, int Type, int Level,
                             int Option1, int RenderType)
{
    if (Type != MODEL_CAPE_OF_LORD        // Cape of Lord
        && Type != MODEL_CAPE_OF_FIGHTER  // Cape of Fighter
        && Type != MODEL_WING + 130       // Small Cape of Lord
        && Type != MODEL_WING + 135       // Small Cape of Fighter
    )
    {
        RenderPartObjectEffect(
            Object, Type, c->Light, o->Alpha, Level, Option1, false, 0,
            RenderType | ((c->MonsterIndex == MONSTER_METAL_BALROG || c->MonsterIndex == MONSTER_ORC_ARCHER_OF_DOOM)
                              ? (RENDER_EXTRA | RENDER_TEXTURE)
                              : RENDER_TEXTURE));
    }
}

void DrawLinkedEquipmentShadow(OBJECT* o, BMD* b, int Type)
{
    if (gMapManager.WorldActive != WD_10HEAVEN && gMapManager.InHellas() == FALSE &&
        !g_Direction.m_CKanturu.IsMayaScene() && !IsWingShadowDisabledDebug())  // DXP-23 diagnostic
    {
        switch (Type)  // 날개인지 검사
        {
            case MODEL_WINGS_OF_ELF:     // Wings of Elf
            case MODEL_WINGS_OF_HEAVEN:  // Wings of Heaven
            case MODEL_WINGS_OF_SATAN:   // Wings of Satan
            case MODEL_WING_OF_CURSE:    // Wing of Curse

            case MODEL_WINGS_OF_SPIRITS:   // Wings of Spirits
            case MODEL_WINGS_OF_SOUL:      // Wings of Soul
            case MODEL_WINGS_OF_DRAGON:    // Wings of Dragon
            case MODEL_WINGS_OF_DARKNESS:  // Wings of Darkness
            case MODEL_WINGS_OF_DESPAIR:   // Wings of Despair

            case MODEL_WING_OF_STORM:      // Wing of Storm
            case MODEL_WING_OF_ETERNAL:    // Wing of Eternal
            case MODEL_WING_OF_ILLUSION:   // Wing of Illusion
            case MODEL_WING_OF_RUIN:       // Wing of Ruin
            case MODEL_WING_OF_DIMENSION:  // Wing of Dimension

            case MODEL_WING + 131:  // Small Wing of Curse
            case MODEL_WING + 132:  // Small Wings of Elf
            case MODEL_WING + 133:  // Small Wings of Heaven
            case MODEL_WING + 134:  // Small Wings of Satan
                b->RenderBodyShadow();
                break;

            case MODEL_CAPE_OF_LORD:      // Cape of Lord
            case MODEL_CAPE_OF_FIGHTER:   // Cape of Fighter
            case MODEL_CAPE_OF_EMPEROR:   // Cape of Emperor
            case MODEL_CAPE_OF_OVERRULE:  // Cape of Overrule
            case MODEL_WING + 130:        // Small Cape of Lord
            case MODEL_WING + 135:        // Little Warrior's Cloak
                b->RenderBodyShadow(-1, -1, -1, -1, o->m_pCloth, o->m_byNumCloth);
                break;
            default:
                if (o->m_pCloth)
                {
                    b->RenderBodyShadow(-1, -1, -1, -1, o->m_pCloth, o->m_byNumCloth);
                }
                break;
        }
    }
}

}

void RenderLinkObject(float x, float y, float z, CHARACTER* c, PART_t* f, int Type, int Level, int Option1, bool Link,
                      bool Translate, int RenderType, bool bRightHandItem)
{
    if (c == nullptr || f == nullptr || Type < 0 || Type >= MAX_MODELS ||
        Type >= static_cast<int>(std::size(g_ItemObject)))
    {
        return;
    }

    OBJECT* o = &c->Object;
    if (!o->BoneTransform || o->Type < 0 || o->Type >= MAX_MODELS || f->LinkBone < 0 ||
        f->LinkBone >= MAX_BONES)
        return;
    BMD* b = &Models[Type];

    if (o->SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER || o->SubType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER)
    {
        if (Type >= MODEL_WING && Type <= MODEL_WINGS_OF_DARKNESS)
            return;                                                               // 1st and 2nd Wings
        else if (Type >= MODEL_WING_OF_STORM && Type <= MODEL_WING_OF_DIMENSION)  // 3rd Wings
            return;
        else if (Type >= MODEL_WING + 130 && Type <= MODEL_WING + 135)
            return;  // Small Wings and Capes
        else if (Type >= MODEL_CAPE_OF_FIGHTER && Type <= MODEL_CAPE_OF_OVERRULE)
            return;  // Capes
    }

    if (Type >= MODEL_BOOK_OF_SAHAMUTT && Type <= MODEL_STAFF + 29)
    {
        return;
    }

    if (g_isCharacterBuff(o, eBuff_Cloaking))
        return;

    Render::Skeletal::ScopedLinkedPose poseScope(*b);
    if (!poseScope)
        return;
    OBJECT* item = &g_ItemObject[Type];
    PrepareLinkedEquipmentModel(c, o, item, b, f, Type, RenderType);

    vec3_t p{}, Position{};
    const LinkedEquipmentPlacement placement{c, o, item, b, f, Type, x, y, z, Link, bRightHandItem};
    if (placement.boneLinked)
        PlaceBoneLinkedEquipment(placement);
    else
        PlaceFreeLinkedEquipment(placement, p, Position);
    ApplyBossHeadAttachment(item, b, Type);

    AnimateLinkedEquipment(c, o, item, b, f, Type, Link, Position);
    ProjectLinkedEquipment(c, item, b, f, Type, Link, Translate);
    DrawLinkedEquipmentMesh(c, o, item, Type, Level, Option1, RenderType);
    if (item->EnableShadow)
        return;

    RenderLinkedWeaponAura(c, o, item, b, Type, p, Position);
    DrawLinkedEquipmentShadow(o, b, Type);
}

void RenderLight(OBJECT* o, int Texture, float Scale, int Bone, float x, float y, float z)
{
    BMD*   b = &Models[o->Type];
    vec3_t p, Position;
    Vector(x, y, z, p);
    b->TransformPosition(o->BoneTransform[Bone], p, Position, true);
    float  Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.7f;
    vec3_t Light;
    Vector(Luminosity * 1.f, Luminosity * 0.6f, Luminosity * 0.4f, Light);
    CreateSprite(Texture, Position, Scale, Light, o);
}

void RenderEye(OBJECT* o, int Left, int Right, float fSize = 1.0f)
{
    BMD*   b = &Models[o->Type];
    vec3_t p, Position;
    float  Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.8f;
    vec3_t Light;
    Vector(Luminosity, Luminosity, Luminosity, Light);
    Vector(5.f, 0.f, 0.f, p);
    b->TransformPosition(o->BoneTransform[Left], p, Position, true);
    //CreateParticle(BITMAP_SHINY+3,Position,o->Angle,Light);
    CreateSprite(BITMAP_SHINY + 3, Position, fSize, Light, NULL);
    Vector(-5.f, 0.f, 0.f, p);
    b->TransformPosition(o->BoneTransform[Right], p, Position, true);
    //CreateParticle(BITMAP_SHINY+3,Position,o->Angle,Light);
    CreateSprite(BITMAP_SHINY + 3, Position, fSize, Light, NULL);
    VectorCopy(Position, o->EyeLeft);
}

namespace
{
void RenderGoldenDragonAura(OBJECT* object, BMD* model, vec3_t relativePosition)
{
    constexpr float kFireEffectScaleFactor = 1.6f;
    constexpr int kGlowBones[] = {0, 4, 57, 60, 87};
    constexpr int kFireBones[] = {57, 60, 66, 78, 91};
    constexpr int kEmitFireReferenceFrames = 1;
    const float effectScale = object->Scale * kFireEffectScaleFactor;
    vec3_t light;
    vec3_t position;

    Vector(0.f, 0.f, 0.f, relativePosition);
    Vector(1.0f, 0.6f, 0.1f, light);
    for (int bone : kGlowBones)
    {
        model->TransformPosition(object->BoneTransform[bone], relativePosition, position, true);
        CreateSprite(BITMAP_LIGHTMARKS, position, 2.5f, light, object);
    }

    Vector(1.0f, 0.8f, 0.1f, light);
    if (!rand_fps_check(kEmitFireReferenceFrames))
        return;

    for (int bone : kFireBones)
    {
        model->TransformPosition(object->BoneTransform[bone], relativePosition, position, true);
        CreateEffect(MODEL_EFFECT_FIRE_HIK3_MONO, position, object->Angle, light, 1, nullptr,
                     -1, 0, 0, 0, effectScale);
    }
}

void RenderMonsterReflectiveCoat(CHARACTER* c, OBJECT* o, BMD* b, vec3_t p)
{
    vec3_t vBackupBodyLight;

    float Bright = 1.f;
    if (c->MonsterIndex == MONSTER_ZAIKAN)
        Bright = 0.5f;
    if (c->MonsterIndex == MONSTER_GOLDEN_BUDGE_DRAGON ||
        (78 <= c->MonsterIndex && c->MonsterIndex <= MONSTER_GOLDEN_WHEEL) ||
        (c->MonsterIndex >= MONSTER_GOLDEN_DARK_KNIGHT && c->MonsterIndex <= MONSTER_GOLDEN_RABBIT))
    {
        if (c->MonsterIndex >= MONSTER_GOLDEN_DARK_KNIGHT)
        {
            VectorCopy(Models[o->Type].BodyLight, vBackupBodyLight);
            Vector(1.f, 0.6f, 0.3f, Models[o->Type].BodyLight);
        }

        if (c->MonsterIndex == MONSTER_GOLDEN_GREAT_DRAGON)
        {
            Vector(1.f, 0.0f, 0.0f, Models[o->Type].BodyLight);

            RenderGoldenDragonAura(o, b, p);
        }
        RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_METAL | RENDER_BRIGHT, Bright);
    }

    if (c->MonsterIndex == MONSTER_METAL_BALROG)
    {
        RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha,
                                  RENDER_CHROME | RENDER_BRIGHT | RENDER_EXTRA, Bright);
    }
    else
    {
        RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_CHROME | RENDER_BRIGHT, Bright);
    }

    if (c->MonsterIndex >= MONSTER_GOLDEN_DARK_KNIGHT && c->MonsterIndex <= MONSTER_GOLDEN_RABBIT)
    {
        VectorCopy(vBackupBodyLight, Models[o->Type].BodyLight);
    }
}

struct CharacterEffectScratch
{
    vec3_t& relative;
    vec3_t& worldPosition;
    vec3_t& light;
};

void RenderAlquamosEyes(OBJECT* o, BMD* b, CharacterEffectScratch scratch)
{
    float Luminosity = (float)(rand() % 30 + 70) * 0.01f;
    Vector(Luminosity * 0.8f, Luminosity * 0.9f, Luminosity * 1.f, scratch.light);

    for (int i = 0; i < 9; ++i)
    {
        b->TransformPosition(o->BoneTransform[g_chStar[i]], scratch.relative, scratch.worldPosition, true);
        CreateSprite(BITMAP_LIGHT, scratch.worldPosition, 0.6f, scratch.light, o);
    }

    Vector(Luminosity * 0.6f, Luminosity * 0.7f, Luminosity * 0.8f, scratch.light);

    if (rand_fps_check(1))
    {
        for (int i = 0; i < 3; i++)
        {
            Vector((float)(rand() % 20 - 10), (float)(rand() % 20 - 10), (float)(rand() % 20 - 10), scratch.relative);
            b->TransformPosition(o->BoneTransform[rand() % b->NumBones], scratch.relative, scratch.worldPosition, true);
            CreateParticle(BITMAP_SPARK + 1, scratch.worldPosition, o->Angle, scratch.light, 3);
        }
    }
}

void RenderQueenRainerEyes(OBJECT* o, BMD* b, CharacterEffectScratch scratch)
{
    b->TransformPosition(o->BoneTransform[20], scratch.relative, scratch.worldPosition, true);
    CreateSprite(BITMAP_LIGHT, scratch.worldPosition, 0.8f, scratch.light, o);
}

void RenderCrustCloth(CHARACTER* c, OBJECT* o)
{
    if (!c->Object.m_pCloth)
    {
        int   iTex   = (c->MonsterIndex == MONSTER_MEGA_CRUST) ? BITMAP_ROBE + 3 : BITMAP_ROBE + 5;
        auto* pCloth = new CPhysicsCloth[1];
        pCloth[0].Create(&(c->Object), 19, 0.0f, 10.0f, 0.0f, 5, 15, 30.0f, 300.0f, iTex, iTex,
                         PCT_RUBBER | PCT_MASK_ALPHA);
        c->Object.m_pCloth     = (void*)pCloth;
        c->Object.m_byNumCloth = 1;
    }
    auto* pCloth = (CPhysicsCloth*)c->Object.m_pCloth;
    if (!pCloth[0].Move2(0.005f, 5))
    {
        DeleteCloth(c, o);
    }
    else
    {
        pCloth[0].Render();
    }
}

void RenderDrakanEmbers(CHARACTER* c, OBJECT* o, BMD* b, CharacterEffectScratch scratch)
{
    vec3_t pos1, pos2;
    switch (c->MonsterIndex)
    {
        case MONSTER_DRAKAN:
            Vector(0.1f, 0.1f, 1.f, scratch.light);

            for (int i = 13; i < 27; ++i)
            {
                b->TransformPosition(o->BoneTransform[i], scratch.relative, scratch.worldPosition, true);
                CreateSprite(BITMAP_LIGHT, scratch.worldPosition, 0.8f, scratch.light, o);

                VectorCopy(scratch.worldPosition, pos2);
                if ((i >= 14 && i <= 16 || i == 23) && rand_fps_check(1))
                {
                    CreateJoint(BITMAP_JOINT_THUNDER, pos1, pos2, o->Angle, 7, NULL, 20.f);
                }
                VectorCopy(scratch.worldPosition, pos1);
            }

            for (int i = 52; i < 59; ++i)
            {
                b->TransformPosition(o->BoneTransform[i], scratch.relative, scratch.worldPosition, true);
                CreateSprite(BITMAP_LIGHT, scratch.worldPosition, 0.8f, scratch.light, o);
            }
            break;
        case MONSTER_GREAT_DRAKAN:
            Vector(1.f, 1.f, 1.0f, scratch.light);

            if (rand_fps_check(1))
            {
                for (int i = 18; i < 19; ++i)
                {
                    Vector(0.f, 0.f, 0.f, scratch.relative);
                    b->TransformPosition(o->BoneTransform[i], scratch.relative, scratch.worldPosition, true);
                    CreateParticle(BITMAP_FIRE, scratch.worldPosition, o->Angle, scratch.light, 0, 0.3f);
                }
            }
            break;
    }

    int RenderType = (c->MonsterIndex == MONSTER_DRAKAN) ? 0 : RENDER_EXTRA;
    RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_CHROME | RENDER_BRIGHT | RenderType,
                              1.f);

    if (c->MonsterIndex == MONSTER_DRAKAN)
    {
        RenderPartObjectBodyColor2(&Models[o->Type], o, o->Type, o->Alpha,
                                   RENDER_CHROME2 | RENDER_LIGHTMAP | RENDER_BRIGHT, 1.f);
    }
}

void RenderDarkPhoenix(CHARACTER* c, OBJECT* o, bool Translate, int Select)
{
    float fSin = 0.5f * (1.0f + sinf((float)((int)WorldTime % 10000) * 0.001f));
    RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_CHROME | RENDER_BRIGHT,
                              0.3f + fSin * 0.7f);
    fSin              = 0.3f * (1.0f - fSin) + 0.3f;
    o->BlendMeshLight = fSin;
    o->BlendMesh      = 0;
    RenderObject(o, Translate, 2, 0);
    RenderObject(o, Translate, 3, 0);
    o->BlendMesh = -1;
    memcpy(g_fBoneSave[2], o->BoneTransform[24], 3 * 4 * sizeof(float));
    o->Type++;
    RenderObject(o, Translate, Select, 0);
    memcpy(g_fBoneSave[0], o->BoneTransform[23], 3 * 4 * sizeof(float));
    memcpy(g_fBoneSave[1], o->BoneTransform[14], 3 * 4 * sizeof(float));

    if (!c->Object.m_pCloth)
    {
        auto* pCloth = new CPhysicsCloth[1];
        pCloth[0].Create(o, 10, 0.0f, -10.0f, 0.0f, 5, 12, 15.0f, 240.0f, BITMAP_PHO_R_HAIR, BITMAP_PHO_R_HAIR,
                         PCT_RUBBER | PCT_MASK_ALPHA);
        pCloth[0].AddCollisionSphere(0.0f, 0.0f, 40.0f, 30.0f, 10);
        o->m_pCloth     = (void*)pCloth;
        o->m_byNumCloth = 1;
    }
    auto* pCloth = (CPhysicsCloth*)c->Object.m_pCloth;
    if (!pCloth[0].Move2(0.005f, 5))
    {
        DeleteCloth(c, o);
    }
    else
    {
        pCloth[0].Render();
    }
    o->Type--;
}

void RenderMonsterModelEffects(CHARACTER* c, OBJECT* o, BMD* b, CharacterEffectScratch scratch,
                               bool Translate, int Select)
{
    if (c->MonsterIndex == MONSTER_BALROG || c->MonsterIndex == MONSTER_GOLDEN_BUDGE_DRAGON ||
        c->MonsterIndex == MONSTER_SILVER_VALKYRIE || c->MonsterIndex == MONSTER_ZAIKAN ||
        c->MonsterIndex == MONSTER_METAL_BALROG || (78 <= c->MonsterIndex && c->MonsterIndex <= MONSTER_GOLDEN_WHEEL) ||
        (c->MonsterIndex >= MONSTER_GOLDEN_DARK_KNIGHT && c->MonsterIndex <= MONSTER_GOLDEN_RABBIT))
        RenderMonsterReflectiveCoat(c, o, b, scratch.relative);
    else if (c->MonsterIndex == MONSTER_ALQUAMOS)
        RenderAlquamosEyes(o, b, scratch);
    else if (c->MonsterIndex == MONSTER_QUEEN_RAINER)
        RenderQueenRainerEyes(o, b, scratch);
    else if (c->MonsterIndex == MONSTER_MEGA_CRUST || c->MonsterIndex == MONSTER_ALPHA_CRUST ||
             c->MonsterIndex == MONSTER_OMEGA_WING)
        RenderCrustCloth(c, o);
    else if (c->MonsterIndex == MONSTER_DRAKAN || c->MonsterIndex == MONSTER_GREAT_DRAKAN)
        RenderDrakanEmbers(c, o, b, scratch);
    else if (c->MonsterIndex == MONSTER_DARK_PHOENIX)
        RenderDarkPhoenix(c, o, Translate, Select);
}

void RenderMonsterAttachments(CHARACTER* c, OBJECT* o, bool Translate)
{
    if (c->MonsterIndex == MONSTER_GOLDEN_TITAN || c->MonsterIndex == MONSTER_GOLDEN_SOLDIER)
    {
        RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_METAL | RENDER_BRIGHT, 1.f,
                                  BITMAP_SHINY + 1);
    }

    if (c->MonsterIndex == MONSTER_RED_DRAGON)
    {
        PART_t* w        = &c->Wing;
        w->Type          = MODEL_BOSS_HEAD;
        w->LinkBone      = 9;
        w->CurrentAction = 1;
        w->PriorAction   = 1;
        w->PlaySpeed     = 0.2f;
        RenderLinkObject(0.f, 0.f, -40.f, c, w, w->Type, 0, 0, false, Translate);

        w->Type          = MODEL_PRINCESS;
        w->LinkBone      = 61;
        float  TempScale = o->Scale;
        vec3_t TempLight;
        VectorCopy(c->Light, TempLight);
        Vector(1.f, 1.f, 1.f, c->Light);
        o->Scale = 0.9f;
        RenderLinkObject(0.f, -40.f, 45.f, c, w, w->Type, 0, 0, false, Translate);
        VectorCopy(TempLight, c->Light);
        o->Scale = TempScale;
    }
    else if (c->MonsterIndex >= MONSTER_STATUE_OF_SAINT_1 && c->MonsterIndex <= MONSTER_STATUE_OF_SAINT_3)
    {
        PART_t* w        = &c->Wing;
        w->LinkBone      = 1;
        w->CurrentAction = 1;
        w->PriorAction   = 1;
        w->PlaySpeed     = 0.2f;
        float TempScale  = o->Scale;
        o->Scale         = 0.7f;

        if (c->MonsterIndex == MONSTER_STATUE_OF_SAINT_1)
            w->Type = MODEL_DIVINE_STAFF_OF_ARCHANGEL;
        if (c->MonsterIndex == MONSTER_STATUE_OF_SAINT_2)
            w->Type = MODEL_DIVINE_SWORD_OF_ARCHANGEL;
        if (c->MonsterIndex == MONSTER_STATUE_OF_SAINT_3)
        {
            w->Type  = MODEL_DIVINE_CB_OF_ARCHANGEL;
            o->Scale = 0.9f;
        }

        RenderLinkObject(0.f, 0.f, 0.f, c, w, w->Type, 0, 0, true, true);
        o->Scale = TempScale;
    }
    else if (c->MonsterIndex == MONSTER_WHITE_WIZARD)
    {
        RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_BRIGHT | RENDER_EXTRA, 1.0f);
    }
}

void RenderCherryBlossomVisuals(OBJECT* o, vec3_t Light)
{
    if (o->Type == MODEL_NPC_CHERRYBLOSSOM)
    {
        vec3_t vRelativePos, vtaWorldPos, vLight, vLight1, vLight2;
        BMD*   b = &Models[MODEL_NPC_CHERRYBLOSSOM];

        Vector(0.f, 0.f, 0.f, vRelativePos);
        Vector(1.f, 0.6f, 0.8f, vLight);
        Vector(0.3f, 0.3f, 0.3f, vLight1);
        Vector(1.f, 1.f, 1.f, vLight2);

        float Scale      = absf(sinf(WorldTime * 0.002f)) * 0.2f;
        float Luminosity = absf(sinf(WorldTime * 0.002f)) * 0.4f;
        Vector(0.5f + Luminosity, 0.0f + Luminosity, 0.0f + Luminosity, Light);

        if (rand_fps_check(2))
        {
            VectorCopy(o->Position, b->BodyOrigin);
            b->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                         o->HeadAngle);
            b->TransformPosition(BoneTransform[43], vRelativePos, vtaWorldPos, false);
            vtaWorldPos[2] += 20.f;

            CreateParticle(BITMAP_CHERRYBLOSSOM_EVENT_PETAL, vtaWorldPos, o->Angle,
                           rand_fps_check(3) ? vLight : vLight1, 1, 0.3f);
        }

        VectorCopy(o->Position, b->BodyOrigin);
        b->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle);
        b->TransformPosition(BoneTransform[43], vRelativePos, vtaWorldPos, false);
        vtaWorldPos[2] += 20.f;

        if (rand_fps_check(1))
        {
            CreateParticle(BITMAP_SPARK + 1, vtaWorldPos, o->Angle, rand_fps_check(3) ? vLight2 : vLight1, 25,
                           Scale + 0.2f);
            CreateParticle(BITMAP_SPARK + 1, vtaWorldPos, o->Angle, rand_fps_check(2) ? vLight2 : vLight1, 25,
                           Scale + 0.3f);
        }

        Vector(0.7f, 0.5f, 0.2f, vLight);
        CreateSprite(BITMAP_LIGHT, vtaWorldPos, 2.f, vLight, o, 0.f);

        Vector(0.7f, 0.2f, 0.6f, vLight);
        VectorCopy(o->Position, b->BodyOrigin);
        b->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle);
        b->TransformPosition(BoneTransform[3], vRelativePos, vtaWorldPos, false);
        CreateSprite(BITMAP_LIGHT, vtaWorldPos, 5.f, vLight, o, 0.f);

        int iRedFlarePos[] = {53, 56, 59, 62};
        for (int i = 0; i < 4; ++i)
        {
            Vector(0.9f, 0.4f, 0.8f, vLight);
            VectorCopy(o->Position, b->BodyOrigin);
            b->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                         o->HeadAngle);
            b->TransformPosition(BoneTransform[iRedFlarePos[i]], vRelativePos, vtaWorldPos, false);

            CreateSprite(BITMAP_LIGHT, vtaWorldPos, 1.5f, vLight, o, 0.f);

            if (rand_fps_check(3))
            {
                auto randpos = (float)(rand() % 30 + 5);

                if (rand_fps_check(2))
                {
                    vtaWorldPos[0] += randpos;
                }
                else
                {
                    vtaWorldPos[0] -= randpos;
                }

                Vector(1.f, 0.8f, 0.4f, vLight);
                CreateParticle(BITMAP_SPARK + 1, vtaWorldPos, o->Angle, vLight, 15, Scale + 0.4f);
            }
        }
    }
}

}

namespace
{
struct AvatarRenderScratch
{
    CHARACTER* character;
    OBJECT* object;
    BMD* model;
    int select;
    bool translate;
    vec3_t& relative;
    vec3_t& position;
    vec3_t& light;
    vec3_t cloakLight;
    bool fullset = false;
    bool cloak = false;
    float luminosity = 0.f;
};

bool PrepareCharacterRenderBase(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    BYTE byRender = CHARACTER_NONE;

    switch (c->MonsterIndex)
    {
        case MONSTER_MAGIC_SKELETON_1:
        case MONSTER_MAGIC_SKELETON_2:
        case MONSTER_MAGIC_SKELETON_3:
        case MONSTER_MAGIC_SKELETON_4:
        case MONSTER_MAGIC_SKELETON_5:
        case MONSTER_MAGIC_SKELETON_6:
        case MONSTER_MAGIC_SKELETON_7: {
            BOOL bRender = Calc_RenderObject(o, Translate, Select, 0);

            if (!c->Object.m_pCloth)
            {
                auto* pCloth = new CPhysicsClothMesh[1];
                pCloth[0].Create(&(c->Object), 2, 18, PCT_HEAVY);
                pCloth[0].AddCollisionSphere(0.0f, 0.0f, 0.0f, 50.0f, 18);
                pCloth[0].AddCollisionSphere(0.0f, -20.0f, 0.0f, 30.0f, 18);
                c->Object.m_pCloth     = (void*)pCloth;
                c->Object.m_byNumCloth = 1;
            }
            auto* pCloth = (CPhysicsCloth*)c->Object.m_pCloth;

            if (pCloth)
            {
                if (!pCloth[0].Move2(0.005f, 5))
                {
                    DeleteCloth(c, o);
                }
                else
                {
                    pCloth[0].Render();
                }
            }
            if (bRender)
            {
                Draw_RenderObject(o, Translate, Select, 0);
            }
        }
        break;

        default:
            if (o->Type == MODEL_PLAYER)
            {
                byRender = CHARACTER_ANIMATION;
            }
            else
                byRender = CHARACTER_RENDER_OBJ;
            break;
    }

    if (o->Type == MODEL_PLAYER &&
        (o->SubType == MODEL_XMAS_EVENT_CHA_SSANTA || o->SubType == MODEL_XMAS_EVENT_CHA_SNOWMAN ||
         o->SubType == MODEL_XMAS_EVENT_CHA_DEER))
    {
        OBJECT* pOwner = o->Owner;
        if (pOwner == nullptr || pOwner->Live == false)
        {
            DeleteCharacter(c, o);
            return false;
        }

        VectorCopy(pOwner->Position, o->Position);
        VectorCopy(pOwner->Angle, o->Angle);
        o->PriorAction         = pOwner->PriorAction;
        o->PriorAnimationFrame = pOwner->PriorAnimationFrame;
        o->CurrentAction       = pOwner->CurrentAction;
        o->AnimationFrame      = pOwner->AnimationFrame;

        if (GetMillisecondsTimestamp() - o->m_dwTime >= XMAS_EVENT_TIME.count())
        {
            DeleteCharacter(c, o);
            return false;
        }
    }
    else if (o->Type == MODEL_PLAYER && o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL ||
             o->Type == MODEL_PLAYER && o->SubType == MODEL_PANDA ||
             o->Type == MODEL_PLAYER && o->SubType == MODEL_SKELETON_CHANGED)
    {
        if (o->m_iAnimation >= 1)
        {
            o->m_iAnimation = 0;
            SetPlayerStop(c);
        }
    }

    if (byRender == CHARACTER_ANIMATION)
        Calc_ObjectAnimation(o, Translate, Select);

    if (o->Alpha >= 0.5f && c->HideShadow == false)
    {
        if (gMapManager.WorldActive != WD_10HEAVEN && (o->Type == MODEL_PLAYER) &&
            (!(MODEL_HORN_OF_UNIRIA <= c->Helper.Type && c->Helper.Type <= MODEL_HORN_OF_DINORANT) || c->SafeZone) &&
            gMapManager.InHellas() == false)
        {
            if (gMapManager.InBloodCastle() && o->m_bActionStart && c->Dead > 0)
            {
                float height = RequestTerrainHeight(o->Position[0], o->Position[1]);
                if (height < o->Position[2])
                {
                    o->Position[2] = height;
                }
            }
            o->EnableShadow = true;
            for (int i = MAX_BODYPART - 1; i >= 0; i--)
            {
                PART_t* p = &c->BodyPart[i];
                if (p->Type != -1)
                {
                    int Type = p->Type;

                    RenderPartObject(&c->Object, Type, p, c->Light, o->Alpha, 0, 0, 0, false, false, Translate);
                }
                else
                {
                    RenderPartObject(&c->Object, MODEL_SHADOW_BODY, NULL, c->Light, o->Alpha, 0, 0, 0, false, false,
                                     Translate);
                }
            }

            for (int i = 0; i < 2; i++)
            {
                if (c->Weapon[i].Type >= MODEL_SHORT_BOW && c->Weapon[i].Type <= MODEL_BOW + 32)
                {
                    continue;
                }

                PART_t* p = &c->Weapon[i];

                if (p->Type != -1 && c->SafeZone == false)
                {
                    int    Type       = p->Type;
                    PART_t ShadowPart = *p;

                    RenderLinkObject(0.f, 0.f, 0.f, c, &ShadowPart, Type, 0, 0, false, Translate);
                }
            }
            o->EnableShadow = false;
        }
    }

    if (byRender == CHARACTER_RENDER_OBJ)
    {
        if (MONSTER_METAL_BALROG == c->MonsterIndex || MONSTER_ALPHA_CRUST == c->MonsterIndex ||
            MONSTER_GREAT_DRAKAN == c->MonsterIndex || MONSTER_WHITE_WIZARD == c->MonsterIndex ||
            MONSTER_ORC_SOLDIER_OF_DOOM == c->MonsterIndex || MONSTER_ORC_ARCHER_OF_DOOM == c->MonsterIndex ||
            MONSTER_MUTANT_HERO == c->MonsterIndex || MONSTER_OMEGA_WING == c->MonsterIndex ||
            MONSTER_AXE_HERO == c->MonsterIndex || MONSTER_GIGAS_GOLEM == c->MonsterIndex ||
            MONSTER_SCOUTHERO == c->MonsterIndex || MONSTER_WEREWOLFHERO == c->MonsterIndex ||
            MONSTER_VALAM == c->MonsterIndex || MONSTER_SOLAM == c->MonsterIndex || MONSTER_SCOUT == c->MonsterIndex ||
            319 == c->MonsterIndex)
        {
            RenderObject(o, Translate, Select, c->MonsterIndex);
        }
        else
        {
            if ((c->MonsterIndex == MONSTER_DREADFEAR && o->CurrentAction == MONSTER01_ATTACK2))
            {
                RenderObject_AfterImage(o, Translate, Select, 0);
            }
            else
            {
                RenderObject(o, Translate, Select, 0);
            }
        }
    }

    if ((o->Type != MODEL_PLAYER && o->Kind != KIND_TRAP && c->MonsterIndex != MONSTER_ICE_QUEEN &&
         c->MonsterIndex != MONSTER_ICE_MONSTER && c->MonsterIndex != MONSTER_RED_DRAGON &&
         c->MonsterIndex != MONSTER_ELF_LALA && c->MonsterIndex != MONSTER_ZAIKAN &&
         c->MonsterIndex != MONSTER_DEATH_BEAM_KNIGHT && c->MonsterIndex != MONSTER_GATE_TO_KALIMA_1) &&
        gMapManager.WorldActive != WD_10HEAVEN)
    {
        if (o->Alpha >= 0.3f)
        {
            if (gMapManager.InBloodCastle() == true && o->m_bActionStart && c->Dead > 0)
            {
                float height = RequestTerrainHeight(o->Position[0], o->Position[1]);
                if (height < o->Position[2])
                {
                    o->Position[2] = height;
                }
            }

            if (c->MonsterIndex == MONSTER_ARCHANGEL)
                o->HiddenMesh = 2;
            else if (c->MonsterIndex == MONSTER_MESSENGER_OF_ARCH)
                o->HiddenMesh = 2;

            if (o->Type != MODEL_STATUE_OF_SAINT && o->Type != MODEL_CASTLE_GATE &&
                !(o->Type >= MODEL_FACE && o->Type <= MODEL_FACE + 6))
            {
                o->EnableShadow = true;
                RenderPartObject(&c->Object, o->Type, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate);
                o->EnableShadow = false;
            }
            if (c->MonsterIndex == MONSTER_ARCHANGEL || c->MonsterIndex == MONSTER_MESSENGER_OF_ARCH)
            {
                EnableAlphaBlend();

                vec3_t Position, Light;

                VectorCopy(o->Position, Position);
                Position[2] += 20.f;

                float Luminosity = sinf(WorldTime * 0.0015f) * 0.3f + 0.8f;

                Vector(Luminosity * 0.5f, Luminosity * 0.5f, Luminosity, Light);
                RenderTerrainAlphaBitmap(BITMAP_MAGIC + 1, o->Position[0], o->Position[1], 2.7f, 2.7f, Light,
                                         -o->Angle[2]);

                o->HiddenMesh = -1;
            }
        }
    }
    return true;
}

void RenderCharacterMonsterOrFestivalEffects(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    RenderMonsterModelEffects(c, o, b, {p, Position, Light}, Translate, Select);
    RenderMonsterAttachments(c, o, Translate);

    if (o->Type == MODEL_LUNAR_RABBIT)
    {
        vec3_t vLight;
        vec3_t vPos, vRelatedPos;
        Vector(0.3f, 0.3f, 0.0f, vLight);
        Vector(0.f, 0.f, 0.f, vRelatedPos);

        if (o->CurrentAction == MONSTER01_WALK)
        {
            o->m_iAnimation++;
            if (rand_fps_check(20))
                PlayBuffer(SOUND_MOONRABBIT_WALK);
        }

        if (o->CurrentAction == MONSTER01_SHOCK)
        {
            if (o->AnimationFrame > 2.f && o->AnimationFrame <= 3.f && rand_fps_check(1))
                PlayBuffer(SOUND_MOONRABBIT_DAMAGE);
        }

        if (o->CurrentAction == MONSTER01_DIE)
        {
            if (o->AnimationFrame > 1.f && o->AnimationFrame <= 2.f && rand_fps_check(1))
                PlayBuffer(SOUND_MOONRABBIT_DEAD);

            if (o->AnimationFrame > 9.f)
            {
                if (o->SubType != -1)
                {
                    Vector(0.5f, 0.5f, 0.0f, vLight);
                    BoneManager::GetBonePosition(o, L"Rabbit_1", vPos);

                    Vector(0.7f, 1.0f, 0.6f, vLight);
                    vec3_t vMoonPos;
                    VectorCopy(vPos, vMoonPos);
                    vMoonPos[2] += 28.f;
                    CreateEffect(MODEL_MOONHARVEST_MOON, vMoonPos, o->Angle, vLight, 0, NULL, -1, 0, 0, 0, 0.5f);

                    Vector(0.4f, 0.4f, 0.8f, vLight);
                    CreateParticle(BITMAP_EXPLOTION_MONO, vPos, o->Angle, vLight, 10, 1.0f);

                    Vector(1.0f, 1.0f, 1.0f, vLight);
                    for (int i = 0; i < 200; i++)
                    {
                        CreateParticle(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 21);
                    }

                    for (int i = 0; i < 150; i++)
                    {
                        CreateParticle(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 22);
                    }
                    Vector(1.0f, 1.0f, 1.0f, vLight);
                    switch (o->SubType)
                    {
                        case 0: {
                            for (int i = 0; i < 10; i++)
                            {
                                CreateEffect(MODEL_MOONHARVEST_GAM, vPos, o->Angle, vLight);
                            }
                        }
                        break;
                        case 1: {
                            for (int i = 0; i < 5; i++)
                            {
                                CreateEffect(MODEL_MOONHARVEST_SONGPUEN1, vPos, o->Angle, vLight);
                                CreateEffect(MODEL_MOONHARVEST_SONGPUEN2, vPos, o->Angle, vLight);
                            }
                        }
                        break;
                        case 2: {
                            for (int i = 0; i < 10; i++)
                            {
                                CreateEffect(MODEL_NEWYEARSDAY_EVENT_BEKSULKI, vPos, o->Angle, vLight);
                            }
                        }
                        break;
                    }

                    o->SubType = -1;

                    if (o->AnimationFrame <= 10.f)
                    {
                        // flare
                        Vector(1.0f, 0.0f, 0.0f, vLight);
                        CreateSprite(BITMAP_LIGHT, vPos, 8.0f, vLight, o);
                    }
                }
            }
        }
        else
        {
            BoneManager::GetBonePosition(o, L"Rabbit_1", vPos);  // Bip01 Spine
            Vector(0.4f, 0.4f, 0.9f, vLight);
            CreateSprite(BITMAP_LIGHT, vPos, 3.0f, vLight, o);  // flare01.jpg

            BoneManager::GetBonePosition(o, L"Rabbit_2", vPos);  // Bip01 Head
            Vector(0.4f, 0.4f, 0.9f, vLight);
            CreateSprite(BITMAP_LIGHT, vPos, 2.0f, vLight, o);  // flare01.jpg

            BoneManager::GetBonePosition(o, L"Rabbit_4", vPos);  // Bip01 Pelvis
            Vector(0.4f, 0.4f, 0.9f, vLight);
            CreateSprite(BITMAP_LIGHT, vPos, 1.0f, vLight, o);  // flare01.jpg
        }
    }

    RenderCherryBlossomVisuals(o, Light);
}

void ChooseCharacterCapeColor(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& CloakLight = scratch.cloakLight;
    auto& fullset = scratch.fullset;
    auto& bCloak = scratch.cloak;
    fullset = false;
    if (o->Type == MODEL_PLAYER)
    {
        if (c->HideShadow == false)
        {
            fullset = CheckFullSet(c);
        }
    }

    bCloak = false;

    if ((c->Class == CLASS_DARK || gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD ||
         gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER) &&
        o->Type == MODEL_PLAYER)
    {
        if (c->Change == false || (c->Change == true && c->Object.Type == MODEL_PLAYER))
        {
            bCloak = true;
        }
    }

    if (c->MonsterIndex == MONSTER_DEATH_KING || c->MonsterIndex == MONSTER_NIGHTMARE)
    {
        bCloak = true;
    }

    if (c->MonsterIndex >= MONSTER_TERRIBLE_BUTCHER && c->MonsterIndex <= MONSTER_DOPPELGANGER_SUM)
    {
        bCloak = false;
    }

    if (gMapManager.InChaosCastle() == true)
    {
        bCloak = false;
    }

    Vector(1.f, 1.f, 1.f, CloakLight);
    if (c->GuildMarkIndex != -1)
    {
        if (EnableSoccer)
        {
            if (wcscmp(GuildMark[Hero->GuildMarkIndex].GuildName, GuildMark[c->GuildMarkIndex].GuildName) == 0)
            {
                bCloak = true;
                if (HeroSoccerTeam == 0)
                {
                    Vector(1.f, 0.2f, 0.f, CloakLight);
                }
                else
                {
                    Vector(0.f, 0.2f, 1.f, CloakLight);
                }
            }
            if (wcscmp(GuildWarName, GuildMark[c->GuildMarkIndex].GuildName) == 0)
            {
                bCloak = true;
                if (HeroSoccerTeam == 0)
                {
                    Vector(0.f, 0.2f, 1.f, CloakLight);
                }
                else
                {
                    Vector(1.f, 0.2f, 0.f, CloakLight);
                }
            }
        }
        if (SoccerObserver)
        {
            if (wcscmp(SoccerTeamName[0], GuildMark[c->GuildMarkIndex].GuildName) == 0)
            {
                bCloak = true;
                Vector(1.f, 0.2f, 0.f, CloakLight);
            }
            if (wcscmp(SoccerTeamName[1], GuildMark[c->GuildMarkIndex].GuildName) == 0)
            {
                bCloak = true;
                Vector(0.f, 0.2f, 1.f, CloakLight);
            }
        }
    }

    if (g_DuelMgr.IsDuelEnabled())
    {
        if (g_DuelMgr.IsDuelPlayer(c, DUEL_ENEMY, FALSE))
        {
            bCloak = true;
            Vector(1.f, 0.2f, 0.f, CloakLight);
        }
        else if (g_DuelMgr.IsDuelPlayer(c, DUEL_HERO, FALSE))
        {
            bCloak = true;
            Vector(0.f, 0.2f, 1.f, CloakLight);
        }
    }
}

void SetCharacterLighting(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Light = scratch.light;
    if (SceneFlag == CHARACTER_SCENE)
    {
        Vector(0.4f, 0.4f, 0.4f, Light);
    }
    else
    {
        RequestTerrainLight(o->Position[0], o->Position[1], Light);
    }

    VectorAdd(Light, o->Light, c->Light);
}

void RenderCharacterSpecialModelShading(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    if (o->Type == MODEL_DARK_PHEONIX_SHIELD)
    {
        Vector(.6f, .6f, .6f, c->Light);
    }

    else if (c->MonsterIndex >= MONSTER_TERRIBLE_BUTCHER && c->MonsterIndex <= MONSTER_DOPPELGANGER_SUM)
    {
        c->HideShadow = true;

        if (gMapManager.WorldActive == WD_65DOPPLEGANGER1)
        {
            Vector(0.5f, 0.7f, 1.0f, c->Light);
            c->Object.Alpha = 0.7f;
        }
        else
        {
            Vector(1.0f, 0.3f, 0.1f, c->Light);
        }

        if (gMapManager.WorldActive == WD_65DOPPLEGANGER1)
            ;
        else if (o->CurrentAction != PLAYER_DIE1)
        {
            // 			if (!g_isCharacterBuff((&c->Object), eBuff_Doppelganger_Ascension))
            // 			{
            c->Object.Alpha = 1.0f;
            // 			}
        }
        else
        {
            c->Object.Alpha -= 0.07f * FPS_ANIMATION_FACTOR;
            float fAlpha = c->Object.Alpha;
            if (fAlpha < 0)
                fAlpha = 0;

            Vector(1.0f * fAlpha, 0.3f * fAlpha, 0.1f * fAlpha, c->Light);

            // 			vec3_t vLight;
            vec3_t vPos;
            BMD*   b = &Models[o->Type];

            //Vector(0.5f, 0.5f, 0.5f, vLight);

            int iNumBones = Models[o->Type].NumBones;
            if (iNumBones > 0 && rand_fps_check(1))
            {
                Models[o->Type].TransformByObjectBone(vPos, o, rand() % iNumBones);
                CreateParticle(BITMAP_TWINTAIL_WATER, vPos, o->Angle, c->Light, 2, 0.5f);
            }
        }
        c->Object.BlendMesh = -1;

        if (g_isCharacterBuff((&c->Object), eBuff_Doppelganger_Ascension))
        {
            // Frame-normalized hover rise so an idle ascended monster floats up at
            // the same rate at any refresh rate (unscaled it rose ~6x faster at 144fps).
            o->Position[2] += 2.0f * FPS_ANIMATION_FACTOR;
        }
    }
}

void RenderHeroEquipmentBuffs(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Light = scratch.light;
    if (c == Hero)
    {
        vec3_t AbilityLight = {1.f, 1.f, 1.f};
        if (CharacterAttribute->Ability & ABILITY_FAST_ATTACK_SPEED)
        {
            AbilityLight[0] *= 0.9f;
            AbilityLight[1] *= 0.5f;
            AbilityLight[2] *= 0.5f;
        }
        if (CharacterAttribute->Ability & ABILITY_PLUS_DAMAGE)
        {
            AbilityLight[0] *= 0.5f;
            AbilityLight[1] *= 0.9f;
            AbilityLight[2] *= 0.5f;
        }
        if (CharacterAttribute->Ability & ABILITY_FAST_ATTACK_RING)
        {
            AbilityLight[0] *= 0.9f;
            AbilityLight[1] *= 0.5f;
            AbilityLight[2] *= 0.5f;
        }
        if (CharacterAttribute->Ability & ABILITY_FAST_ATTACK_SPEED2)
        {
            AbilityLight[0] *= 0.9f;
            AbilityLight[1] *= 0.5f;
            AbilityLight[2] *= 0.5f;
        }
        if (SceneFlag == CHARACTER_SCENE)
        {
            Vector(0.5f, 0.5f, 0.5f, Light);
            VectorAdd(Light, o->Light, c->Light);
        }
        else
            VectorCopy(AbilityLight, c->Light);
    }
}

void RenderAvatarBodyAndCostume(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    if (o->Kind == KIND_NPC && gMapManager.WorldActive == WD_0LORENCIA && o->Type == MODEL_PLAYER &&
        (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3))
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, c->Level, 0, 0, false, false, Translate,
                         Select);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER &&
             gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER &&
             (o->SubType == MODEL_SKELETON_PCBANG || o->SubType == MODEL_HALLOWEEN || o->SubType == MODEL_PANDA ||
              o->SubType == MODEL_SKELETON_CHANGED || o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL ||
              o->SubType == MODEL_SKELETON1))
    {
        PART_t  tempPart = c->BodyPart[BODYPART_ARMOR];
        PART_t* p        = &tempPart;
        if (o->CurrentAction == PLAYER_SKILL_DRAGONKICK)
        {
            p->Type = o->SubType;
            RenderCharacter_AfterImage(c, p, Translate, Select, 2.5f, 1.0f);
        }
        else if (o->CurrentAction == PLAYER_SKILL_DARKSIDE_READY || o->CurrentAction == PLAYER_SKILL_DARKSIDE_ATTACK)
        {
            OBJECT* pObj = &c->Object;
            if (pObj->m_sTargetIndex < 0 || c->JumpTime > 0)
            {
                RenderPartObject(&c->Object, o->SubType, p, c->Light, o->Alpha, 0, 0, 0, false, false, Translate,
                                 Select);
            }
            else
            {
                p->Type = o->SubType;
                g_CMonkSystem.DarksideRendering(c, p, Translate, Select);
            }
        }
        else
        {
            RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate,
                             Select);
        }

        if (o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL)
        {
            if (c->m_pTempParts == NULL)
            {
                c->m_pTempParts = (CSIPartsMDL*)new CSParts(MODEL_XMAS_EVENT_EARRING, 20);
                auto*   pParts  = (CSIPartsMDL*)c->m_pTempParts;
                OBJECT* pObj    = pParts->GetObject();
                pObj->Velocity  = 0.25f;
                pObj->Owner     = &c->Object;
            }
            else
            {
                RenderParts(c);
            }
        }
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_SKELETON_PCBANG)
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_HALLOWEEN)
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER)
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER)
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_PANDA)
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_SKELETON_CHANGED)
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL)
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);

        if (c->m_pTempParts == NULL)
        {
            c->m_pTempParts = (CSIPartsMDL*)new CSParts(MODEL_XMAS_EVENT_EARRING, 20);
            auto*   pParts  = (CSIPartsMDL*)c->m_pTempParts;
            OBJECT* pObj    = pParts->GetObject();
            pObj->Velocity  = 0.25f;
            pObj->Owner     = &c->Object;
        }
        else
        {
            auto*   pParts = (CSIPartsMDL*)c->m_pTempParts;
            OBJECT* pObj   = pParts->GetObject();

            RenderParts(c);
        }
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_GM_CHARACTER)
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);

        if (!g_isCharacterBuff(o, eBuff_Cloaking))
        {
            vec3_t vLight, vPos;
            Vector(0.4f, 0.6f, 0.8f, vLight);
            VectorCopy(o->Position, vPos);
            vPos[2] += 100.f;
            CreateSprite(BITMAP_LIGHT, vPos, 6.0f, vLight, o, 0.5f);

            float fLumi;
            fLumi = sinf(WorldTime * 0.05f) * 0.4f + 0.9f;
            Vector(fLumi * 0.3f, fLumi * 0.5f, fLumi * 0.8f, vLight);
            CreateSprite(BITMAP_LIGHT, vPos, 2.0f, vLight, o);

            Vector(0.3f, 0.2f, 1.f, vLight);
            RenderAurora(BITMAP_MAGIC + 1, RENDER_BRIGHT, o->Position[0], o->Position[1], 2.5f, 2.5f, vLight);

            Vector(1.0f, 1.0f, 1.f, vLight);
            fLumi = sinf(WorldTime * 0.0015f) * 0.3f + 0.5f;
            EnableAlphaBlend();
            Vector(fLumi * vLight[0], fLumi * vLight[1], fLumi * vLight[2], vLight);
            RenderTerrainAlphaBitmap(BITMAP_GM_AURORA, o->Position[0], o->Position[1], 1.5f, 1.5f, vLight,
                                     WorldTime * 0.01f);
            RenderTerrainAlphaBitmap(BITMAP_GM_AURORA, o->Position[0], o->Position[1], 1.f, 1.f, vLight,
                                     -WorldTime * 0.01f);
            //RenderAurora ( BITMAP_GM_AURORA, RENDER_BRIGHT, o->Position[0], o->Position[1], 1.5f, 1.5f, vLight );

            if (c->Object.m_pCloth == NULL)
            {
                int iNumCloth = 2;

                auto* pCloth = new CPhysicsCloth[iNumCloth];

                pCloth[0].Create(o, 20, 0.0f, 5.0f, 10.0f, 6, 5, 30.0f, 70.0f, BITMAP_GM_HAIR_1, BITMAP_GM_HAIR_1,
                                 PCT_COTTON | PCT_SHORT_SHOULDER | PCT_MASK_ALPHA);
                pCloth[0].SetWindMinMax(10, 20);
                pCloth[0].AddCollisionSphere(-10.f, 20.0f, 20.0f, 27.0f, 17);
                pCloth[0].AddCollisionSphere(10.f, 20.0f, 20.0f, 27.0f, 17);

                pCloth[1].Create(o, 20, 0.0f, 5.0f, 25.0f, 4, 4, 30.0f, 40.0f, BITMAP_GM_HAIR_3, BITMAP_GM_HAIR_3,
                                 PCT_COTTON | PCT_SHORT_SHOULDER | PCT_MASK_ALPHA);
                pCloth[1].SetWindMinMax(8, 15);
                pCloth[1].AddCollisionSphere(-10.f, 20.0f, 20.0f, 27.0f, 17);
                pCloth[1].AddCollisionSphere(10.f, 20.0f, 20.0f, 27.0f, 17);

                o->m_pCloth     = (void*)pCloth;
                o->m_byNumCloth = iNumCloth;
            }

            auto* pCloth = (CPhysicsCloth*)c->Object.m_pCloth;

            if (pCloth != nullptr)
            {
                for (int i = 0; i < o->m_byNumCloth; ++i)
                {
                    if (pCloth[i].Move2(0.005f, 5) == false)
                    {
                        DeleteCloth(c, o);
                        break;
                    }
                    else
                    {
                        vec3_t vLight;
                        Vector(1.f, 1.f, 1.f, vLight);
                        pCloth[i].Render(&vLight);
                    }
                }
            }

            DisableAlphaBlend();
        }
    }
    else if (o->Type == MODEL_PLAYER &&
             (o->SubType == MODEL_XMAS_EVENT_CHA_SSANTA || o->SubType == MODEL_XMAS_EVENT_CHA_SNOWMAN ||
              o->SubType == MODEL_XMAS_EVENT_CHA_DEER))
    {
        vec3_t vOriginPos;
        VectorCopy(o->Position, vOriginPos);
        o->Position[0] += 50.f;
        o->Position[1] += 50.f;
        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);

        VectorCopy(vOriginPos, o->Position);
        o->Position[0] -= 50.f;
        o->Position[1] -= 50.f;
        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);

        VectorCopy(vOriginPos, o->Position);
        o->Position[0] += 50.f;
        o->Position[1] -= 50.f;
        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
        VectorCopy(vOriginPos, o->Position);
    }
    else if (o->Type == MODEL_PLAYER && (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3))
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    else if (!c->Change)
    {
#ifndef GUILD_WAR_EVENT
        if ((o->Kind == KIND_PLAYER && gMapManager.InChaosCastle() == true))
        {
            int     RenderType = RENDER_TEXTURE;
            PART_t* p          = &c->BodyPart[BODYPART_HEAD];
            if (c == Hero)
            {
                RenderType |= RENDER_CHROME;
            }

            if ((o->CurrentAction == PLAYER_SKILL_DRAGONKICK) &&
                (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER))
            {
                PART_t angelPart = *p;
                angelPart.Type   = MODEL_ANGEL;
                RenderCharacter_AfterImage(c, &angelPart, Translate, Select, 2.5f, 1.0f);
            }
            else if ((gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER))
            {
                OBJECT* pObj = &c->Object;
                if (pObj->m_sTargetIndex < 0 || c->JumpTime > 0)
                {
                    RenderPartObject(&c->Object, MODEL_ANGEL, p, c->Light, o->Alpha, 0, 0, 0, false, false, Translate,
                                     Select, RenderType);
                }
                else
                {
                    PART_t angelPart = *p;
                    angelPart.Type   = MODEL_ANGEL;
                    g_CMonkSystem.DarksideRendering(c, &angelPart, Translate, Select);
                }
            }
            else
            {
                RenderPartObject(&c->Object, MODEL_ANGEL, p, c->Light, o->Alpha, 0, 0, 0, false, false, Translate,
                                 Select, RenderType);
            }
        }
        else
#endif  // GUILD_WAR_EVENT
        {
            for (int i = MAX_BODYPART - 1; i >= 0; i--)
            {
                PART_t* p = &c->BodyPart[i];
                if (p->Type != -1)
                {
                    int Type = p->Type;

                    if (CLASS_SUMMONER == gCharacterManager.GetBaseClass(c->Class))
                    {
                        int nItemType    = (Type - MODEL_ITEM) / MAX_ITEM_INDEX;
                        int nItemSubType = (Type - MODEL_ITEM) % MAX_ITEM_INDEX;

                        if (nItemType >= 7 && nItemType <= 11 && (nItemSubType == 10 || nItemSubType == 11))
                        {
                            Type = MODEL_HELM2 + (nItemType - 7) * MODEL_ITEM_COMMON_NUM + nItemSubType - 10;
                        }
                    }
                    else if (CLASS_RAGEFIGHTER == gCharacterManager.GetBaseClass(c->Class))
                    {
                        Type = g_CMonkSystem.ModifyTypeCommonItemMonk(Type);
                    }

                    BMD* b = &Models[Type];

                    if (CLASS_RAGEFIGHTER == gCharacterManager.GetBaseClass(c->Class))
                    {
                        b->Skin =
                            gCharacterManager.GetBaseClass(c->Class) * 2 + gCharacterManager.IsThirdClass(c->Class);
                    }
                    else
                    {
                        b->Skin =
                            gCharacterManager.GetBaseClass(c->Class) * 2 + gCharacterManager.IsSecondClass(c->Class);
                    }

                    if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD && i == BODYPART_HELM)
                    {
                        o->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.1f + 0.7f;
                        if (i == BODYPART_HELM)
                        {
                            int index = Type - MODEL_HELM;
                            if (index == 0 || index == 5 || index == 6 || index == 8 || index == 9)
                            {
                                Type              = MODEL_MASK_HELM + index;
                                Models[Type].Skin = b->Skin;
                            }
                        }
                    }

                    if (c->MonsterIndex >= MONSTER_TERRIBLE_BUTCHER && c->MonsterIndex <= MONSTER_DOPPELGANGER_SUM)
                    {
                        if (gMapManager.WorldActive == WD_65DOPPLEGANGER1)
                            RenderPartObject(&c->Object, Type, p, c->Light, o->Alpha, p->Level, p->ExcellentFlags,
                                             p->AncientDiscriminator, false, false, Translate, Select,
                                             RENDER_DOPPELGANGER | RENDER_TEXTURE);
                        else
                            RenderPartObject(&c->Object, Type, p, c->Light, o->Alpha, p->Level, p->ExcellentFlags,
                                             p->AncientDiscriminator, false, false, Translate, Select,
                                             RENDER_DOPPELGANGER | RENDER_BRIGHT | RENDER_TEXTURE);
                        // 						RenderPartObject(&c->Object,Type,p,c->Light,o->Alpha,p->Level<<3,p->Option1,p->ExtOption,false,false,Translate,
                        // 							Select,RENDER_DOPPELGANGER|RENDER_BRIGHT|RENDER_CHROME);
                    }
                    else
                    {
                        if ((o->CurrentAction == PLAYER_SKILL_DRAGONKICK) &&
                            (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER))
                        {
                            RenderCharacter_AfterImage(c, p, Translate, Select, 2.5f, 1.0f);
                        }
                        else if ((o->CurrentAction == PLAYER_SKILL_DARKSIDE_READY) &&
                                 (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER))
                        {
                            if (o->m_sTargetIndex < 0 || c->JumpTime > 0)
                            {
                                RenderPartObject(&c->Object, Type, p, c->Light, o->Alpha, p->Level, p->ExcellentFlags,
                                                 p->AncientDiscriminator, false, false, Translate, Select);
                            }
                            else
                            {
                                g_CMonkSystem.DarksideRendering(c, p, Translate, Select);
                            }
                        }
                        else
                        {
                            RenderPartObject(&c->Object, Type, p, c->Light, o->Alpha, p->Level, p->ExcellentFlags,
                                             p->AncientDiscriminator, false, false, Translate, Select);
                        }
                    }
                }
            }
        }

        if (gMapManager.InChaosCastle() == false)
        {
            if (c->GuildMarkIndex >= 0 && o->Type == MODEL_PLAYER && o->Alpha != 0.0f &&
                (c->GuildMarkIndex == MARK_EDIT ||
                 g_GuildCache.IsExistGuildMark(GuildMark[c->GuildMarkIndex].Key) == TRUE) &&
                (!g_isCharacterBuff(o, eBuff_Cloaking)))
            {
                CreateGuildMark(c->GuildMarkIndex);
                if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
                {
                    vec3_t vPos;
                    if (c->BodyPart[BODYPART_ARMOR].Type == MODEL_SACRED_ARMOR ||
                        c->BodyPart[BODYPART_ARMOR].Type == MODEL_STORM_HARD_ARMOR ||
                        c->BodyPart[BODYPART_ARMOR].Type == MODEL_PIERCING_ARMOR ||
                        c->BodyPart[BODYPART_ARMOR].Type == MODEL_PHOENIX_SOUL_ARMOR)
                    {
                        Vector(5.0f, 0.0f, -35.0f, vPos);
                    }
                    else
                    {
                        Vector(5.0f, 0.0f, -21.0f, vPos);
                    }
                    RenderGuild(o, c->BodyPart[BODYPART_ARMOR].Type, vPos);
                }
                else
                {
                    RenderGuild(o, c->BodyPart[BODYPART_ARMOR].Type);
                }
            }
        }
    }
}

void RenderCharacterCapeAndClassMark(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& CloakLight = scratch.cloakLight;
    auto& bCloak = scratch.cloak;
    if (bCloak)
    {
        if (!c->Object.m_pCloth)
        {
            if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD)
            {
                int numCloth = 4;
                if (c->Wing.Type == MODEL_CAPE_OF_EMPEROR)
                {
                    numCloth = 6;
                }
                else
                {
                    numCloth = 4;
                }

                auto* pCloth = new CPhysicsCloth[numCloth];

                pCloth[0].Create(o, 20, 0.0f, 0.0f, 20.0f, 6, 5, 30.0f, 70.0f, BITMAP_ROBE + 6, BITMAP_ROBE + 6,
                                 PCT_CURVED | PCT_RUBBER2 | PCT_MASK_LIGHT | PLS_STRICTDISTANCE | PCT_SHORT_SHOULDER |
                                     PCT_NORMAL_THICKNESS | PCT_OPT_HAIR);
                pCloth[0].SetWindMinMax(10, 50);
                pCloth[0].AddCollisionSphere(-10.f, 20.0f, 20.0f, 27.0f, 17);
                pCloth[0].AddCollisionSphere(10.f, 20.0f, 20.0f, 27.0f, 17);

                pCloth[1].Create(o, 20, 0.0f, 5.0f, 18.0f, 5, 5, 30.0f, 70.0f, BITMAP_ROBE + 6, BITMAP_ROBE + 6,
                                 PCT_CURVED | PCT_RUBBER2 | PCT_MASK_BLEND | PLS_STRICTDISTANCE | PCT_SHORT_SHOULDER |
                                     PCT_NORMAL_THICKNESS | PCT_OPT_HAIR);
                pCloth[1].SetWindMinMax(8, 40);
                pCloth[1].AddCollisionSphere(-10.f, 20.0f, 20.0f, 27.0f, 17);
                pCloth[1].AddCollisionSphere(10.f, 20.0f, 20.0f, 27.0f, 17);

                if (c->Wing.Type == MODEL_CAPE_OF_EMPEROR)
                {
                    pCloth[2].Create(o, 19, 0.0f, 8.0f, 10.0f, 10, 10, 180.0f, 180.0f, BITMAP_ROBE + 9, BITMAP_ROBE + 9,
                                     PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY | PCT_MASK_ALPHA);
                    pCloth[2].AddCollisionSphere(-10.f, -10.0f, -10.0f, 25.0f, 17);
                    pCloth[2].AddCollisionSphere(10.f, -10.0f, -10.0f, 25.0f, 17);
                    pCloth[2].AddCollisionSphere(-10.f, -10.0f, 20.0f, 27.0f, 17);
                    pCloth[2].AddCollisionSphere(10.f, -10.0f, 20.0f, 27.0f, 17);
                }
                else if (c->Wing.Type == MODEL_WING + 130)
                {
                    pCloth[2].Create(o, 19, 0.0f, 8.0f, 10.0f, 10, 10, 100.0f, 100.0f, BITMAP_ROBE + 7, BITMAP_ROBE + 7,
                                     PCT_CURVED | PCT_SHORT_SHOULDER | PCT_MASK_ALPHA);
                    pCloth[2].AddCollisionSphere(-10.f, -10.0f, -10.0f, 25.0f, 17);
                    pCloth[2].AddCollisionSphere(10.f, -10.0f, -10.0f, 25.0f, 17);
                    pCloth[2].AddCollisionSphere(-10.f, -10.0f, 20.0f, 27.0f, 17);
                    pCloth[2].AddCollisionSphere(10.f, -10.0f, 20.0f, 27.0f, 17);
                }
                else
                {
                    //
                    pCloth[2].Create(o, 19, 0.0f, 8.0f, 10.0f, 10, 10, 180.0f, 180.0f, BITMAP_ROBE + 7, BITMAP_ROBE + 7,
                                     PCT_CURVED | PCT_SHORT_SHOULDER | PCT_MASK_ALPHA);
                    pCloth[2].AddCollisionSphere(-10.f, -10.0f, -10.0f, 25.0f, 17);
                    pCloth[2].AddCollisionSphere(10.f, -10.0f, -10.0f, 25.0f, 17);
                    pCloth[2].AddCollisionSphere(-10.f, -10.0f, 20.0f, 27.0f, 17);
                    pCloth[2].AddCollisionSphere(10.f, -10.0f, 20.0f, 27.0f, 17);
                }

                if (c->Wing.Type == MODEL_CAPE_OF_EMPEROR)
                {
                    numCloth = 6;
                }
                else
                {
                    numCloth = 3;
                }

                if (c->BodyPart[BODYPART_ARMOR].Type == static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_DARK_LORD)
                {
                    pCloth[3].Create(o, 18, 0.0f, 10.0f, -5.0f, 5, 5, 50.0f, 90.0f, BITMAP_DARK_LOAD_SKIRT,
                                     BITMAP_DARK_LOAD_SKIRT,
                                     PCT_MASK_ALPHA | PCT_HEAVY | PCT_STICKED | PCT_SHORT_SHOULDER);
                    pCloth[3].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
                    if (numCloth == 3)
                        numCloth = 4;
                }
                else if (c->BodyPart[BODYPART_ARMOR].Type ==
                         static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_LORDEMPEROR)
                {
                    pCloth[3].Create(o, 18, 0.0f, 10.0f, -5.0f, 5, 5, 50.0f, 90.0f, BITMAP_DARKLOAD_SKIRT_3RD,
                                     BITMAP_DARKLOAD_SKIRT_3RD,
                                     PCT_MASK_ALPHA | PCT_HEAVY | PCT_STICKED | PCT_SHORT_SHOULDER);
                    pCloth[3].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
                    if (numCloth == 3)
                        numCloth = 4;
                }

                if (c->Wing.Type == MODEL_CAPE_OF_EMPEROR)
                {
                    pCloth[4].Create(o, 19, 30.0f, 15.0f, 10.0f, 2, 5, 12.0f, 200.0f, BITMAP_ROBE + 10,
                                     BITMAP_ROBE + 10, PCT_FLAT | PCT_SHAPE_NORMAL | PCT_COTTON | PCT_MASK_ALPHA);
                    pCloth[4].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
                    pCloth[4].AddCollisionSphere(0.f, 0.0f, 0.0f, 35.0f, 17);

                    pCloth[5].Create(o, 19, -30.0f, 20.0f, 10.0f, 2, 5, 12.0f, 200.0f, BITMAP_ROBE + 10,
                                     BITMAP_ROBE + 10, PCT_FLAT | PCT_SHAPE_NORMAL | PCT_COTTON | PCT_MASK_ALPHA);
                    pCloth[5].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
                    pCloth[5].AddCollisionSphere(0.f, 0.0f, 0.0f, 35.0f, 17);
                }

                o->m_pCloth     = (void*)pCloth;
                o->m_byNumCloth = numCloth;
            }
            else if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
            {
                int numCloth = (c->Wing.Type == MODEL_CAPE_OF_OVERRULE) ? 3 : 1;

                auto* pCloth = new CPhysicsCloth[numCloth];

                if (c->Wing.Type == MODEL_CAPE_OF_OVERRULE)
                {
                    pCloth[0].Create(o, 19, 0.0f, 15.0f, 5.0f, 10, 10, 180.0f, 170.0f, BITMAP_MANTOE, BITMAP_MANTOE,
                                     PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY | PCT_MASK_ALPHA);
                    pCloth[0].AddCollisionSphere(-10.f, -10.0f, -10.0f, 35.0f, 17);
                    pCloth[0].AddCollisionSphere(10.f, -10.0f, -10.0f, 35.0f, 17);
                    pCloth[0].AddCollisionSphere(-10.f, -10.0f, 20.0f, 37.0f, 17);
                    pCloth[0].AddCollisionSphere(10.f, -10.0f, 20.0f, 37.0f, 17);
                }
                else if (c->Wing.Type == MODEL_WING + 135)
                {
                    pCloth[0].Create(o, 19, 0.0f, 15.0f, 5.0f, 10, 10, 150.0f, 130.0f, BITMAP_NCCAPE, BITMAP_NCCAPE,
                                     PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY | PCT_MASK_ALPHA);
                    pCloth[0].AddCollisionSphere(-10.f, -10.0f, -10.0f, 35.0f, 17);
                    pCloth[0].AddCollisionSphere(10.f, -10.0f, -10.0f, 35.0f, 17);
                    pCloth[0].AddCollisionSphere(-10.f, -10.0f, 20.0f, 37.0f, 17);
                    pCloth[0].AddCollisionSphere(10.f, -10.0f, 20.0f, 37.0f, 17);
                }
                else
                {
                    pCloth[0].Create(o, 19, 0.0f, 15.0f, 5.0f, 10, 10, 180.0f, 170.0f, BITMAP_NCCAPE, BITMAP_NCCAPE,
                                     PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY | PCT_MASK_ALPHA);
                    pCloth[0].AddCollisionSphere(-10.f, -10.0f, -10.0f, 35.0f, 17);
                    pCloth[0].AddCollisionSphere(10.f, -10.0f, -10.0f, 35.0f, 17);
                    pCloth[0].AddCollisionSphere(-10.f, -10.0f, 20.0f, 37.0f, 17);
                    pCloth[0].AddCollisionSphere(10.f, -10.0f, 20.0f, 37.0f, 17);
                }

                if (c->Wing.Type == MODEL_CAPE_OF_OVERRULE)
                {
                    pCloth[1].Create(o, 19, 25.0f, 15.0f, 2.0f, 2, 5, 12.0f, 180.0f, BITMAP_MANTO01, BITMAP_MANTO01,
                                     PCT_FLAT | PCT_SHAPE_NORMAL | PCT_COTTON | PCT_ELASTIC_RAGE_L | PCT_MASK_ALPHA);
                    pCloth[1].AddCollisionSphere(0.0f, -15.0f, -20.0f, 35.0f, 2);
                    pCloth[1].AddCollisionSphere(0.0f, 0.0f, 0.0f, 45.0f, 17);

                    pCloth[2].Create(o, 19, -25.0f, 15.0f, 2.0f, 2, 5, 12.0f, 180.0f, BITMAP_MANTO01, BITMAP_MANTO01,
                                     PCT_FLAT | PCT_SHAPE_NORMAL | PCT_COTTON | PCT_ELASTIC_RAGE_R | PCT_MASK_ALPHA);
                    pCloth[2].AddCollisionSphere(0.0f, -15.0f, -20.0f, 35.0f, 2);
                    pCloth[2].AddCollisionSphere(0.0f, 0.0f, 0.0f, 50.0f, 17);
                }

                o->m_pCloth     = (void*)pCloth;
                o->m_byNumCloth = numCloth;
            }
            else
            {
                auto* pCloth = new CPhysicsCloth[1];

                if (c->MonsterIndex == MONSTER_DEATH_KING)
                {
                    pCloth[0].Create(o, 19, 0.0f, 10.0f, 0.0f, 10, 10, 55.0f, 140.0f, BITMAP_ROBE + 2, BITMAP_ROBE + 2,
                                     PCT_CURVED | PCT_MASK_ALPHA);
                    pCloth[0].AddCollisionSphere(-10.f, -10.0f, -10.0f, 35.0f, 17);
                    pCloth[0].AddCollisionSphere(10.f, -10.0f, -10.0f, 35.0f, 17);
                    pCloth[0].AddCollisionSphere(0.f, -10.0f, -40.0f, 50.0f, 19);
                }
                else if (c->MonsterIndex == MONSTER_NIGHTMARE)
                {
                    pCloth[0].Create(o, 2, 0.0f, 0.0f, 0.0f, 6, 6, 180.0f, 100.0f, BITMAP_NIGHTMARE_ROBE,
                                     BITMAP_NIGHTMARE_ROBE, PCT_CYLINDER | PCT_MASK_ALPHA);
                }
                else
                {
                    if (c->Wing.Type == MODEL_WING_OF_RUIN)
                    {
                        pCloth[0].Create(o, 19, 0.0f, 15.0f, 0.0f, 10, 10, 120.0f, 120.0f, BITMAP_ROBE + 8,
                                         BITMAP_ROBE + 8, PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY | PCT_MASK_ALPHA);
                    }
                    else
                    {
                        pCloth[0].Create(o, 19, 0.0f, 10.0f, 0.0f, 10, 10, /*45.0f*/ 75.0f, 120.0f, BITMAP_ROBE,
                                         BITMAP_ROBE + 1, PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY);
                    }
                }
                o->m_pCloth     = (void*)pCloth;
                o->m_byNumCloth = 1;
            }
        }
        else if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD)
        {
            if ((c->BodyPart[BODYPART_ARMOR].Type != static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_DARK_LORD &&
                 c->BodyPart[BODYPART_ARMOR].Type != static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_LORDEMPEROR) &&
                o->m_byNumCloth == 4)
            {
                if (o && o->m_pCloth)
                {
                    auto* pCloth = (CPhysicsCloth*)o->m_pCloth;
                    pCloth[3].Destroy();

                    o->m_byNumCloth = 3;
                }
            }
            else if (c->BodyPart[BODYPART_ARMOR].Type == static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_DARK_LORD &&
                     o->m_byNumCloth == 3)
            {
                if (o && o->m_pCloth)
                {
                    auto* pCloth = (CPhysicsCloth*)o->m_pCloth;

                    pCloth[3].Create(o, 18, 0.0f, 8.0f, -5.0f, 5, 5, 50.0f, 90.0f, BITMAP_DARK_LOAD_SKIRT,
                                     BITMAP_DARK_LOAD_SKIRT,
                                     PCT_MASK_ALPHA | PCT_HEAVY | PCT_STICKED | PCT_CURVED | PCT_SHORT_SHOULDER);
                    pCloth[3].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
                    o->m_byNumCloth = 4;
                }
            }
            else if (c->BodyPart[BODYPART_ARMOR].Type == static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_LORDEMPEROR &&
                     o->m_byNumCloth == 3)
            {
                if (o && o->m_pCloth)
                {
                    auto* pCloth = (CPhysicsCloth*)o->m_pCloth;

                    pCloth[3].Create(o, 18, 0.0f, 8.0f, -5.0f, 5, 5, 50.0f, 90.0f, BITMAP_DARKLOAD_SKIRT_3RD,
                                     BITMAP_DARKLOAD_SKIRT_3RD,
                                     PCT_MASK_ALPHA | PCT_HEAVY | PCT_STICKED | PCT_CURVED | PCT_SHORT_SHOULDER);
                    pCloth[3].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
                    o->m_byNumCloth = 4;
                }
            }
            else if (c->BodyPart[BODYPART_ARMOR].Type != static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_DARK_LORD &&
                     c->BodyPart[BODYPART_ARMOR].Type != static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_LORDEMPEROR &&
                     o->m_byNumCloth == 6)
            {
                if (o && o->m_pCloth)
                {
                    auto* pCloth = (CPhysicsCloth*)o->m_pCloth;
                    if (pCloth[3].GetOwner() != NULL)
                        pCloth[3].Destroy();
                }
            }
            else if (c->BodyPart[BODYPART_ARMOR].Type == static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_DARK_LORD &&
                     o->m_byNumCloth == 6)
            {
                if (o && o->m_pCloth)
                {
                    auto* pCloth = (CPhysicsCloth*)o->m_pCloth;
                    if (pCloth[3].GetOwner() == NULL)
                    {
                        pCloth[3].Create(o, 18, 0.0f, 8.0f, -5.0f, 5, 5, 50.0f, 90.0f, BITMAP_DARK_LOAD_SKIRT,
                                         BITMAP_DARK_LOAD_SKIRT,
                                         PCT_MASK_ALPHA | PCT_HEAVY | PCT_STICKED | PCT_CURVED | PCT_SHORT_SHOULDER);
                        pCloth[3].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
                    }
                }
            }
            else if (c->BodyPart[BODYPART_ARMOR].Type == static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_LORDEMPEROR &&
                     o->m_byNumCloth == 6)
            {
                if (o && o->m_pCloth)
                {
                    auto* pCloth = (CPhysicsCloth*)o->m_pCloth;
                    if (pCloth[3].GetOwner() == NULL)
                    {
                        pCloth[3].Create(o, 18, 0.0f, 8.0f, -5.0f, 5, 5, 50.0f, 90.0f, BITMAP_DARKLOAD_SKIRT_3RD,
                                         BITMAP_DARKLOAD_SKIRT_3RD,
                                         PCT_MASK_ALPHA | PCT_HEAVY | PCT_STICKED | PCT_CURVED | PCT_SHORT_SHOULDER);
                        pCloth[3].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
                    }
                }
            }
        }
        auto* pCloth = (CPhysicsCloth*)c->Object.m_pCloth;

        if (!g_isCharacterBuff(o, eBuff_Cloaking))
        {
            for (int i = 0; i < o->m_byNumCloth; i++)
            {
                if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD)
                {
                    if (i == 2 && ((c->Wing.Type != MODEL_CAPE_OF_LORD && c->Wing.Type != MODEL_CAPE_OF_EMPEROR &&
                                    c->Wing.Type != MODEL_WING + 130) &&
                                   (CloakLight[0] == 1.f && CloakLight[1] == 1.f && CloakLight[2] == 1.f)))
                    {
                        continue;
                    }
                    if ((i >= 0 && i <= 1) && g_ChangeRingMgr->CheckDarkLordHair(c->Object.SubType) == true)
                    {
                        continue;
                    }
                    if (i == 3 && g_ChangeRingMgr->CheckDarkLordHair(c->Object.SubType) == true)
                    {
                        continue;
                    }
                }
                if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
                {
                    if (i == 0 && ((c->Wing.Type != MODEL_CAPE_OF_FIGHTER && c->Wing.Type != MODEL_CAPE_OF_OVERRULE &&
                                    c->Wing.Type != MODEL_WING + 135) &&
                                   (CloakLight[0] == 1.f && CloakLight[1] == 1.f && CloakLight[2] == 1.f)))
                    {
                        continue;
                    }
                }
                if (i == 0 && g_ChangeRingMgr->CheckDarkCloak(c->Class, c->Object.SubType) == true)
                {
                    continue;
                }

                if (c->Object.SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER ||
                    c->Object.SubType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER)
                {
                    continue;
                }

                float Flag = 0.005f;
                if (g_isCharacterBuff(o, eDeBuff_Stun) || g_isCharacterBuff(o, eDeBuff_Sleep))
                {
                    Flag = 0.0f;
                }

                if (pCloth[i].GetOwner() == NULL)
                {
                    continue;
                }
                else if (!pCloth[i].Move2(Flag, 5))
                {
                    DeleteCloth(c, o);
                    break;
                }
                else
                {
                    pCloth[i].Render(&CloakLight);
                }
            }
        }  // if( !g_isCharacterBuff(o, eBuff_Cloaking) )
    }  //if ( bCloak )
}

void RenderCharacterNameAndSiegeMarks(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Luminosity = (float)(rand() % 30 + 70) * 0.01f;
    if (c->PK >= PVP_MURDERER2)
    {
        Vector(1.f, 0.1f, 0.1f, c->Light);
    }
    else
    {
        VectorAdd(Light, o->Light, c->Light);

        int nCastle = BLOODCASTLE_NUM + (gMapManager.WorldActive - WD_11BLOODCASTLE_END);
        if (nCastle > 0 && nCastle <= BLOODCASTLE_NUM)  //. 블러드 캐슬일경우
        {
            if ((c->MonsterIndex >= MONSTER_DARK_SKULL_SOLDIER_1 && c->MonsterIndex <= MONSTER_MAGIC_SKELETON_1) ||
                (c->MonsterIndex >= MONSTER_DARK_SKULL_SOLDIER_2 && c->MonsterIndex <= MONSTER_MAGIC_SKELETON_2) ||
                (c->MonsterIndex == MONSTER_GIANT_OGRE_3 || c->MonsterIndex == MONSTER_RED_SKELETON_KNIGHT_3 ||
                 c->MonsterIndex == MONSTER_MAGIC_SKELETON_3) ||
                (c->MonsterIndex >= MONSTER_DARK_SKULL_SOLDIER_4 && c->MonsterIndex <= MONSTER_MAGIC_SKELETON_4) ||
                (c->MonsterIndex >= MONSTER_DARK_SKULL_SOLDIER_5 && c->MonsterIndex <= MONSTER_MAGIC_SKELETON_5) ||
                (c->MonsterIndex >= MONSTER_DARK_SKULL_SOLDIER_6 && c->MonsterIndex <= MONSTER_MAGIC_SKELETON_6) ||
                (c->MonsterIndex >= MONSTER_CHIEF_SKELETON_WARRIOR_7 && c->MonsterIndex <= MONSTER_MAGIC_SKELETON_7))
            {
                int level = nCastle / 3;
                if (level)
                    Vector(level * 0.5f, 0.1f, 0.1f, c->Light);
            }
        }
    }
}

void RenderCharacterBackAndHandEquipment(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    if (!gMapManager.InChaosCastle() && !(gMapManager.IsCursedTemple() && !c->SafeZone))
    {
        NextGradeObjectRender(c);
    }

    for (int i = 0; i < 2; i++)
    {
        if (g_CMonkSystem.EqualItemModelType(c->Weapon[i].Type) == MODEL_PHOENIX_SOUL_STAR)
        {
            g_CMonkSystem.RenderPhoenixGloves(c, i);
        }
    }

    bool Bind = false;
    Bind      = RenderCharacterBackItem(c, o, Translate);

    if (!Bind)
    {
        if (!g_isCharacterBuff(o, eBuff_Cloaking))
        {
            constexpr float CritDamageEffectInterval = 1200.0f;
            if (g_isCharacterBuff(o, eBuff_AddCriticalDamage) && o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER &&
                (c->LastCritDamageEffect < WorldTime - CritDamageEffectInterval))
            {
                c->LastCritDamageEffect = WorldTime;
                bool  renderSkillWave   = (rand() % 20) ? true : false;
                short weaponType        = -1;
                Vector(0.f, 0.f, 0.f, p);
                Vector(1.f, 0.6f, 0.3f, Light);
                if (c->Weapon[0].Type != -1 &&
                    c->Weapon[0].Type != MODEL_ARROWS &&
                    c->Weapon[0].LinkBone >= 0 && c->Weapon[0].LinkBone < b->NumBones)
                {
                    b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
                    if (c->Weapon[0].Type >= MODEL_BOW && c->Weapon[0].Type < MODEL_BOW + MAX_ITEM_INDEX)
                    {
                        weaponType = 1;
                    }
                    CreateEffect(BITMAP_FLARE_FORCE, Position, o->Angle, o->Light, 1, o, weaponType,
                                 c->Weapon[0].LinkBone);
                    if (renderSkillWave == false)
                    {
                        CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 0);
                    }
                }
                if (c->Weapon[1].Type != -1 && c->Weapon[1].Type != MODEL_BOLT &&
                    c->Weapon[1].LinkBone >= 0 && c->Weapon[1].LinkBone < b->NumBones &&
                    (c->Weapon[1].Type < MODEL_SHIELD || c->Weapon[1].Type >= MODEL_SHIELD + MAX_ITEM_INDEX))
                {
                    b->TransformPosition(o->BoneTransform[c->Weapon[1].LinkBone], p, Position, true);
                    if (c->Weapon[1].Type >= MODEL_BOW && c->Weapon[1].Type < MODEL_BOW + MAX_ITEM_INDEX)
                    {
                        weaponType = 1;
                    }
                    CreateEffect(BITMAP_FLARE_FORCE, Position, o->Angle, o->Light, 1, o, weaponType,
                                 c->Weapon[1].LinkBone);
                    if (renderSkillWave == false)
                    {
                        CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 1);
                    }
                }

                PlayBuffer(SOUND_CRITICAL, o);
            }
        }

        c->PostMoveProcess_Process();

        for (int i = 0; i < 2; i++)
        {
            if (i == 0)
            {
                if (o->CurrentAction == PLAYER_ATTACK_SKILL_FURY_STRIKE && o->AnimationFrame <= 4.f)
                {
                    continue;
                }

                if (true == c->PostMoveProcess_IsProcessing())
                {
                    c->Skill = 0;

                    continue;
                }
            }

            PART_t* w = &c->Weapon[i];
            if (w->Type != -1 && w->Type != MODEL_BOLT && w->Type != MODEL_ARROWS && w->Type != MODEL_DARK_RAVEN_ITEM)
            {
                if (o->CurrentAction == PLAYER_ATTACK_BOW || o->CurrentAction == PLAYER_ATTACK_CROSSBOW ||
                    o->CurrentAction == PLAYER_ATTACK_FLY_BOW || o->CurrentAction == PLAYER_ATTACK_FLY_CROSSBOW)
                {
                    if (w->Type == MODEL_STINGER_BOW)
                    {
                        w->CurrentAction = 1;
                    }
                    else
                    {
                        w->CurrentAction = 0;
                    }
                    w->PlaySpeed = Models[MODEL_PLAYER].Actions[PLAYER_ATTACK_BOW].PlaySpeed;
                }
                else if (w->Type == MODEL_FLAIL)
                {
                    if (o->CurrentAction >= PLAYER_ATTACK_SWORD_RIGHT1 &&
                        o->CurrentAction <= PLAYER_ATTACK_SWORD_RIGHT2)
                    {
                        w->CurrentAction = 2;
                        w->PlaySpeed     = Models[MODEL_PLAYER].Actions[PLAYER_ATTACK_SWORD_RIGHT1].PlaySpeed;
                    }
                    else
                    {
                        w->CurrentAction = 1;
                        w->PlaySpeed     = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed;
                    }
                }
                else if (w->Type == MODEL_CRYSTAL_SWORD)
                {
                    w->CurrentAction = 0;
                    w->PlaySpeed     = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed * 2.f;
                }
                else if (w->Type == MODEL_STAFF_OF_RESURRECTION)
                {
                    w->CurrentAction = 0;
                    w->PlaySpeed     = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed * 15.f;
                }
                else if (w->Type == MODEL_PHOENIX_SOUL_STAR)
                {
                    if (w->AnimationFrame < 2.f)
                    {
                        w->CurrentAction = 0;
                        w->PlaySpeed     = Models[MODEL_PLAYER].Actions[PLAYER_STOP_RAGEFIGHTER].PlaySpeed * 1.5f;
                        PlayBuffer(SOUND_EMPIREGUARDIAN_DEFENDER_ATTACK02);
                    }
                    else
                    {
                        w->AnimationFrame = 2.f;
                    }
                }
                else if (w->Type >= MODEL_SWORD && w->Type < MODEL_SWORD + MAX_ITEM_INDEX)
                {
                    w->CurrentAction = 0;
                    w->PlaySpeed     = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed;
                }
                else if (w->Type == MODEL_STINGER_BOW)
                {
                    w->CurrentAction = 0;
                    w->PlaySpeed     = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed;
                }
                else if ((w->Type == MODEL_FROST_MACE) || (w->Type == MODEL_ABSOLUTE_SCEPTER))
                {
                    w->CurrentAction = 0;
                    w->PlaySpeed     = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed;
                }
                else if (w->Type == MODEL_RAVEN_STICK)
                {
                    w->CurrentAction = 0;
                    w->PlaySpeed     = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed;
                }
                else
                {
                    w->CurrentAction       = 0;
                    w->PlaySpeed           = 0.f;
                    w->AnimationFrame      = 0.001f;
                    w->PriorAnimationFrame = 0.f;
                }

                if (g_CMonkSystem.IsSwordformGloves(w->Type))
                    g_CMonkSystem.RenderSwordformGloves(c, w->Type, i, o->Alpha, Translate, Select);
                else
                    RenderLinkObject(0.f, 0.f, 0.f, c, w, w->Type, w->Level, w->ExcellentFlags, false, Translate);

                if (w->Level >= 7)
                {
                    Vector(Luminosity * 0.5f, Luminosity * 0.4f, Luminosity * 0.3f, Light);
                }
                else if (w->Level >= 5)
                {
                    Vector(Luminosity * 0.3f, Luminosity * 0.3f, Luminosity * 0.5f, Light);
                }
                else if (w->Level >= 3)
                {
                    Vector(Luminosity * 0.5f, Luminosity * 0.3f, Luminosity * 0.3f, Light);
                }
                else
                {
                    Vector(Luminosity * 0.3f, Luminosity * 0.3f, Luminosity * 0.3f, Light);
                }
                float Scale;
                if (c->PK < PVP_MURDERER2 && c->Level != 4)
                {
                    bool Success = true;

                    switch (w->Type)
                    {
                        case MODEL_SWORD_OF_ASSASSIN:
                        case MODEL_BLADE:
                        case MODEL_DOUBLE_BLADE:
                            Vector(0.f, -110.f, 5.f, Position);
                            break;
                        case MODEL_SERPENT_SWORD:
                        case MODEL_SWORD_OF_SALAMANDER:
                            Vector(0.f, -110.f, -5.f, Position);
                            break;
                        case MODEL_FALCHION:
                        case MODEL_LIGHT_SABER:
                            Vector(0.f, -110.f, 0.f, Position);
                            break;
                        case MODEL_LIGHTING_SWORD:
                        case MODEL_LEGENDARY_SWORD:
                            Vector(0.f, -150.f, 0.f, Position);
                            break;
                        case MODEL_HELIACAL_SWORD:
                            Vector(Luminosity, Luminosity, Luminosity, Light);
                            Vector(0.f, -160.f, 0.f, Position);
                            break;
                        case MODEL_DARK_BREAKER:
                            Success = false;
                            Scale   = sinf(WorldTime * 0.004f) * 10.f + 20.f;
                            {
                                vec3_t pos1, pos2;

                                Vector(0.f, -20.f, -40.f, Position);
                                Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, pos1, true);
                                Vector(0.f, -160.f, -10.f, Position);
                                Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, pos2, true);
                                CreateJoint(BITMAP_FLARE + 1, pos1, pos2, o->Angle, 4, o, Scale);

                                Vector(0.f, -10.f, 28.f, Position);
                                Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, pos1, true);
                                Vector(0.f, -145.f, 18.f, Position);
                                Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, pos2, true);
                                CreateJoint(BITMAP_FLARE + 1, pos1, pos2, o->Angle, 4, o, Scale);
                            }
                            break;

                        case MODEL_THUNDER_BLADE: {
                            Success = false;

                            Vector(0.f, -20.f, 15.f, Position);
                            Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);

                            Scale = sinf(WorldTime * 0.004f) * 0.3f + 0.3f;
                            Vector(Scale * 0.2f, Scale * 0.2f, Scale * 1.f, Light);
                            CreateSprite(BITMAP_SHINY + 1, p, Scale + 1.f, Light, o, 0);

                            Vector(0.f, -133.f, 7.f, Position);
                            Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, Position, true);

                            Scale = (Scale * 20.f) + 20.f;
                            CreateJoint(BITMAP_JOINT_THUNDER, p, Position, o->Angle, 10, NULL, Scale);
                            CreateJoint(BITMAP_JOINT_THUNDER, p, Position, o->Angle, 10, NULL, Scale);
                            CreateJoint(BITMAP_JOINT_THUNDER, p, Position, o->Angle, 10, NULL, Scale);
                        }
                        break;
                        case MODEL_DRAGON_SOUL_STAFF:
                            Success = false;
                            Vector(0.f, -120.f, 5.f, Position);
                            Vector(Luminosity * 0.6f, Luminosity * 0.6f, Luminosity * 2.f, Light);
                            Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
                            CreateSprite(BITMAP_SHINY + 1, p, 1.5f, Light, o);
                            CreateSprite(BITMAP_LIGHT, p, Luminosity + 1.f, Light, o);

                            Vector(0.f, 100.f, 10.f, Position);
                            Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
                            CreateSprite(BITMAP_LIGHT, p, Luminosity + 1.f, Light, o);
                            break;
                        case MODEL_GORGON_STAFF:
                            Success = false;
                            Vector(0.f, -90.f, 0.f, Position);
                            Vector(Luminosity * 0.4f, Luminosity * 0.8f, Luminosity * 0.6f, Light);
                            Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
                            CreateSprite(BITMAP_SHINY + 1, p, 2.f, Light, o);
                            break;
                        case MODEL_LEGENDARY_SHIELD:
                            Success = false;
                            Vector(20.f, 0.f, 0.f, Position);
                            Vector(Luminosity * 0.4f, Luminosity * 0.6f, Luminosity * 1.5f, Light);
                            Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
                            CreateSprite(BITMAP_SHINY + 1, p, 1.5f, Light, o);
                            break;
                        case MODEL_LEGENDARY_STAFF:
                            Success = false;
                            Vector(0.f, -145.f, 0.f, Position);
                            Vector(Luminosity * 0.4f, Luminosity * 0.6f, Luminosity * 1.f, Light);
                            Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
                            CreateSprite(BITMAP_SHINY + 1, p, 1.5f, Light, o);
                            CreateSprite(BITMAP_LIGHTNING + 1, p, 0.3f, Light, o);
                            break;
                        case MODEL_CHAOS_LIGHTNING_STAFF:
                            Success = false;
                            Vector(Luminosity * 0.4f, Luminosity * 0.6f, Luminosity * 1.f, Light);
                            RenderBrightEffect(b, BITMAP_SHINY + 1, 27, 2.f, Light, o);

                            for (int j = 28; j <= 37; j++)
                            {
                                RenderBrightEffect(b, BITMAP_LIGHT, j, 1.5f, Light, o);
                            }
                            break;
                        case MODEL_STAFF_OF_RESURRECTION:
                            Success = false;
                            Vector(0.f, -145.f, 0.f, Position);
                            Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
                            Vector(Luminosity * 1.f, Luminosity * 0.6f, Luminosity * 0.4f, Light);
                            CreateSprite(BITMAP_SPARK, p, 3.f, Light, o);
                            CreateSprite(BITMAP_SHINY + 2, p, 1.5f, Light, o);

                            for (int j = 0; j < 4; j++)
                            {
                                Vector((float)(rand() % 20 - 10), (float)(rand() % 20 - 10 - 90.f),
                                       (float)(rand() % 20 - 10), Position);
                                Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
                                if (rand_fps_check(1))
                                {
                                    CreateParticle(BITMAP_SPARK, p, o->Angle, Light, 1);
                                }
                            }
                            Vector(Luminosity * 1.f, Luminosity * 0.2f, Luminosity * 0.1f, Light);

                            for (int j = 0; j < 10; j++)
                            {
                                if (rand() % 4 < 3)
                                {
                                    Vector(0.f, -j * 20 + 60.f, 0.f, Position);
                                    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
                                    CreateSprite(BITMAP_LIGHT, p, 1.f, Light, o);
                                }
                            }
                            break;
                        case MODEL_VIOLENT_WIND_STICK:
                            Success = false;
                            Vector(Luminosity * 0.2f, Luminosity * 0.3f, Luminosity * 1.4f, Light);
                            Vector(0.f, 0.f, 0.f, Position);
                            b->TransformPosition(BoneTransform[1], Position, p, true);
                            CreateSprite(BITMAP_SHINY + 1, p, 1.f, Light, o, -(int)WorldTime * 0.1f);
                            b->TransformPosition(BoneTransform[2], Position, p, true);
                            CreateSprite(BITMAP_SHINY + 1, p, 0.5f, Light, o, (int)WorldTime * 0.1f);
                            break;
                        case MODEL_RED_WING_STICK:
                            Success = false;
                            Vector(Luminosity * 1.0f, Luminosity * 0.3f, Luminosity * 0.4f, Light);
                            Vector(0.f, 0.f, 0.f, Position);
                            b->TransformPosition(BoneTransform[1], Position, p, true);
                            CreateSprite(BITMAP_SHINY + 1, p, 1.f, Light, o, -(int)WorldTime * 0.1f);
                            CreateSprite(BITMAP_SHINY + 1, p, 1.f, Light, o, -(int)WorldTime * 0.13f);
                            break;
                        case MODEL_ANCIENT_STICK:
                            Success    = false;
                            Scale      = absf(sinf(WorldTime * 0.002f)) * 0.2f;
                            Luminosity = absf(sinf(WorldTime * 0.002f)) * 0.4f;
                            Vector(0.5f + Luminosity, 0.2f + Luminosity, 0.9f + Luminosity, Light);

                            for (int j = 1; j <= 4; ++j)
                                RenderBrightEffect(b, BITMAP_LIGHT, j, Scale + 1.0f, Light, o);
                            break;
                        case MODEL_DEMONIC_STICK:
                            Success    = false;
                            Scale      = absf(sinf(WorldTime * 0.002f)) * 0.2f;
                            Luminosity = absf(sinf(WorldTime * 0.002f)) * 0.4f;
                            Vector(0.5f + Luminosity, 0.2f + Luminosity, 0.9f + Luminosity, Light);

                            for (int j = 1; j <= 2; ++j)
                            {
                                RenderBrightEffect(b, BITMAP_SHINY + 1, j, Scale + 1.0f, Light, o);
                                RenderBrightEffect(b, BITMAP_LIGHT, j, Scale + 1.0f, Light, o);
                            }
                            Vector(0.8f + Luminosity, 0.6f + Luminosity, 0.3f + Luminosity, Light);
                            RenderBrightEffect(b, BITMAP_LIGHT, 3, Scale + 1.0f, Light, o);
                            break;
                        case MODEL_STORM_BLITZ_STICK:
                            Success    = false;
                            Scale      = absf(sinf(WorldTime * 0.002f)) * 0.2f;
                            Luminosity = absf(sinf(WorldTime * 0.002f)) * 0.4f;
                            Vector(0.5f + Luminosity, 0.2f + Luminosity, 0.9f + Luminosity, Light);

                            for (int j = 2; j <= 3; ++j)
                                RenderBrightEffect(b, BITMAP_LIGHT, j, Scale + 1.0f, Light, o);

                            Vector(0.8f + Luminosity, 0.6f + Luminosity, 0.3f + Luminosity, Light);
                            RenderBrightEffect(b, BITMAP_SHINY + 2, 2, Scale + 1.0f, Light, o);
                            break;
                        case MODEL_ETERNAL_WING_STICK:
                            Success = false;
                            Vector(1.0f, 0.2f, 0.1f, Light);
                            Vector(0.f, 0.f, 0.f, Position);
                            b->TransformPosition(BoneTransform[2], Position, p, true);
                            CreateSprite(BITMAP_EVENT_CLOUD, p, 0.25f, Light, o, -(int)WorldTime * 0.1f);
                            CreateSprite(BITMAP_EVENT_CLOUD, p, 0.25f, Light, o, -(int)WorldTime * 0.2f);
                            Vector(1.0f, 0.4f, 0.3f, Light);
                            RenderBrightEffect(b, BITMAP_SHINY + 1, 2, 1.0f, Light, o);
                            Vector(1.0f, 0.2f, 0.0f, Light);
                            if (rand_fps_check(1))
                            {
                                CreateParticle(BITMAP_SPARK + 1, p, o->Angle, Light, 16, 1.0f);
                                CreateParticle(BITMAP_SPARK + 1, p, o->Angle, Light, 23, 1.0f);
                            }

#ifdef ASG_ADD_ETERNALWING_STICK_EFFECT
                            if (rand_fps_check(20))
                                CreateParticle(BITMAP_SPARK + 1, p, o->Angle, Light, 20, 1.0f);
                            Vector(1.0f, 0.0f, 0.0f, Light);
                            RenderBrightEffect(b, BITMAP_LIGHT, 2, 3.0f, Light, o);
#endif  // ASG_ADD_ETERNALWING_STICK_EFFECT
                            break;
                        case MODEL_SAINT_CROSSBOW:
                            Success = false;
                            Vector(Luminosity * 0.4f, Luminosity * 0.6f, Luminosity * 1.f, Light);

                            for (int j = 0; j < 6; j++)
                            {
                                Vector(0.f, -10.f, -j * 20.f, Position);
                                Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
                                CreateSprite(BITMAP_LIGHT, p, 2.f, Light, o);
                            }
                            break;
                        case MODEL_CRYSTAL_SWORD:
                            Success = false;
                            Vector(Luminosity * 1.f, Luminosity * 0.6f, Luminosity * 0.4f, Light);

                            for (int j = 0; j < 8; j++)
                            {
                                if (rand() % 4 < 3)
                                {
                                    Vector(0.f, -j * 20 - 30.f, 0.f, Position);
                                    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
                                    CreateSprite(BITMAP_LIGHT, p, 1.f, Light, o);
                                }
                            }
                            break;
                        case MODEL_CHAOS_DRAGON_AXE:
                            Success = false;
                            Vector(0.f, -84.f, 0.f, Position);
                            Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
                            Scale = sinf(WorldTime * 0.004f) * 0.3f + 0.7f;
                            Vector(Scale * 1.f, Scale * 0.2f, Scale * 0.1f, Light);
                            CreateSprite(BITMAP_SHINY + 1, p, Scale + 1.5f, Light, o);

                            for (int j = 0; j < 5; j++)
                            {
                                Vector(0.f, -j * 20.f - 10.f, 0.f, Position);
                                Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
                                CreateSprite(BITMAP_SHINY + 1, p, 1.f, Light, o);
                            }
                            Vector(Scale * 0.5f, Scale * 0.1f, Scale * 0.05f, Light);
                            RenderBrightEffect(b, BITMAP_SHINY + 1, 2, 1.f, Light, o);
                            RenderBrightEffect(b, BITMAP_SHINY + 1, 6, 1.f, Light, o);
                            break;
                        case MODEL_BLUEWING_CROSSBOW:
                        case MODEL_AQUAGOLD_CROSSBOW:
                            Success = false;
                            if (w->Type == MODEL_BLUEWING_CROSSBOW)
                            {
                                Vector(Luminosity * 0.2f, Luminosity * 0.4f, Luminosity * 0.6f, Light);
                            }
                            else
                            {
                                Vector(Luminosity * 0.6f, Luminosity * 0.4f, Luminosity * 0.2f, Light);
                            }

                            for (int j = 0; j < 6; j++)
                            {
                                Vector(0.f, -20.f, (float)(-j * 20), Position);
                                Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
                                CreateSprite(BITMAP_LIGHT, p, 2.f, Light, o);
                            }
                            break;
                        default:
                            Success = false;
                    }
                    if (Success)
                    {
                        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
                        CreateSprite(BITMAP_LIGHT, p, 1.4f, Light, o);
                    }
                }
            }
        }
    }

    else
    {
        for (int i = 0; i < 2; i++)
        {
            if (c->Weapon[i].Type == MODEL_PHOENIX_SOUL_STAR)
            {
                if (c->Weapon[i].AnimationFrame > 0.f)
                {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_DEFENDER_ATTACK02);
                    c->Weapon[i].CurrentAction       = 0;
                    c->Weapon[i].AnimationFrame      = 0;
                    c->Weapon[i].PriorAnimationFrame = 0;
                    c->Weapon[i].PlaySpeed           = 0;
                }
            }
        }
    }
}

void RenderCharacterModelBuffs(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& fullset = scratch.fullset;
    auto& Luminosity = scratch.luminosity;
    switch (o->Type)
    {
        case MODEL_PLAYER:
            Vector(0.f, 0.f, 0.f, p);

            if (c->Class == CLASS_SOULMASTER)
            {
                if (!g_isCharacterBuff(o, eBuff_Cloaking))
                {
                    Vector(-4.f, 11.f, 0.f, p);
                    Vector(1.f, 1.f, 1.f, Light);
                    b->TransformPosition(o->BoneTransform[19], p, Position, true);
                    //CreateSprite(BITMAP_SPARK+1,Position,0.6f,Light,NULL); //Effect Point Armor SM

                    float scale = sinf(WorldTime * 0.001f) * 0.4f;
                    //CreateSprite(BITMAP_SHINY+1,Position,scale,Light,NULL); //Effect Point Armor SM
                }
            }
            if (o->CurrentAction == PLAYER_SKILL_FLASH || o->CurrentAction == PLAYER_ATTACK_RIDE_ATTACK_FLASH ||
                o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_FLASH)
            {
                if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD ||
                    o->CurrentAction == PLAYER_ATTACK_RIDE_ATTACK_FLASH ||
                    o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_FLASH)
                {
                    if (o->AnimationFrame >= 1.2f && o->AnimationFrame < 1.6f)
                    {
                        vec3_t Angle;
                        Vector(1.f, 0.f, 0.f, Angle);
                        CreateEffect(BITMAP_GATHERING, o->Position, o->Angle, o->Light, 2, o);

                        PlayBuffer(SOUND_ELEC_STRIKE_READY);
                    }

                    if (o->AnimationFrame < 2.f)
                    {
                        if (PartyNumber > 0 /*&& rand_fps_check(2)*/)
                        {
                            if (g_pPartyManager->IsPartyMemberChar(c) == false)
                                break;

                            for (int i = 0; i < PartyNumber; ++i)
                            {
                                PARTY_t* p = &Party[i];
                                if (p->index < 0 || p->index >= MAX_CHARACTERS_CLIENT)
                                    continue;

                                CHARACTER* tc = &CharactersClient[p->index];
                                if (tc != c)
                                {
                                    VectorCopy(tc->Object.Position, Position);
                                    Position[2] += 150.f;
                                    CreateJoint(BITMAP_JOINT_ENERGY, Position, Position, o->Angle, 12, o, 20.f);
                                    CreateJoint(BITMAP_JOINT_ENERGY, Position, Position, o->Angle, 13, o, 20.f);
                                }
                            }
                        }
                    }

                    if (o->AnimationFrame >= 7 && o->AnimationFrame < 8)
                    {
                        vec3_t Angle, Light;

                        if (c->Weapon[0].LinkBone >= 0 && c->Weapon[0].LinkBone < b->NumBones)
                            b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
                        else
                            VectorCopy(o->Position, Position);

                        Vector(0.8f, 0.5f, 1.f, Light);
                        Vector(180.f, 45.f, 0.f, Angle);
                        CreateEffect(MODEL_DARKLORD_SKILL, Position, Angle, Light, 2);

                        Vector(0.f, 0.f, o->Angle[2], Angle);
                        CreateEffect(MODEL_DARKLORD_SKILL, Position, Angle, Light, 2);
                    }
                }
                else
                {
                    if (g_isCharacterBuff(o, eBuff_Cloaking) &&
                        c->Weapon[0].LinkBone >= 0 && c->Weapon[0].LinkBone < b->NumBones)
                    {
                        b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
                        Vector(0.1f, 0.1f, 1.f, Light);
                        float Scale = o->AnimationFrame * 0.1f;
                        CreateSprite(BITMAP_LIGHTNING + 1, Position, Scale * 0.3f, Light, o);
                        CreateSprite(BITMAP_LIGHTNING + 1, Position, Scale * 1.f, o->Light, o, -(int)WorldTime * 0.1f);
                        CreateSprite(BITMAP_LIGHTNING + 1, Position, Scale * 2.5f, o->Light, o, (int)WorldTime * 0.1f);
                    }
                }
            }
            else if (o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB ||
                     o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_UNI ||
                     o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_DINO ||
                     o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_FENRIR)
            {
                vec3_t vLight, vRelativePos, vWorldPos;
                Vector(1.0f, 1.0f, 1.0f, vLight);
                Vector(0.f, 0.f, 0.f, vRelativePos);
                Vector(0.f, 0.f, 0.f, vWorldPos);
                // 27 "Bip01 R Forearm"
                b->TransformPosition(o->BoneTransform[27], vRelativePos, vWorldPos, true);

                Vector(0.2f, 0.2f, 1.0f, vLight);
                CreateEffect(MODEL_FENRIR_THUNDER, vWorldPos, o->Angle, vLight, 2, o);
                CreateEffect(MODEL_FENRIR_THUNDER, vWorldPos, o->Angle, vLight, 2, o);
            }
            else if (o->CurrentAction >= PLAYER_SKILL_SLEEP && o->CurrentAction <= PLAYER_SKILL_SLEEP_FENRIR)
            {
                auto iSkillType = CharacterAttribute->Skill[Hero->CurrentSkill];

                vec3_t vLight, vRelativePos, vWorldPos;
                Vector(1.0f, 1.0f, 1.0f, vLight);
                Vector(0.f, 0.f, 0.f, vRelativePos);
                Vector(0.f, 0.f, 0.f, vWorldPos);
                b->TransformPosition(o->BoneTransform[37], vRelativePos, vWorldPos, true);  // "Bip01 L Hand"

                float fRot = (WorldTime * 0.0006f) * 360.0f;

                // shiny
                if (iSkillType == AT_SKILL_ALICE_SLEEP || iSkillType == AT_SKILL_ALICE_SLEEP_STR)
                {
                    Vector(0.5f, 0.2f, 0.8f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_BLIND)
                {
                    Vector(1.0f, 1.0f, 1.0f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_THORNS)
                {
                    Vector(0.8f, 0.5f, 0.2f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_BERSERKER || iSkillType == AT_SKILL_ALICE_BERSERKER_STR)
                {
                    Vector(1.0f, 0.1f, 0.2f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_WEAKNESS)
                {
                    Vector(0.8f, 0.1f, 0.1f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_ENERVATION)
                {
                    Vector(0.25f, 1.0f, 0.7f, vLight);
                }

                if (iSkillType == AT_SKILL_ALICE_SLEEP || iSkillType == AT_SKILL_ALICE_SLEEP_STR ||
                    iSkillType == AT_SKILL_ALICE_THORNS || iSkillType == AT_SKILL_ALICE_BERSERKER ||
                    iSkillType == AT_SKILL_ALICE_BERSERKER_STR || iSkillType == AT_SKILL_ALICE_WEAKNESS ||
                    iSkillType == AT_SKILL_ALICE_ENERVATION)
                {
                    CreateSprite(BITMAP_SHINY + 5, vWorldPos, 1.0f, vLight, o, fRot);
                    CreateSprite(BITMAP_SHINY + 5, vWorldPos, 0.7f, vLight, o, -fRot);
                }
                else if (iSkillType == AT_SKILL_ALICE_BLIND)
                {
                    CreateSprite(BITMAP_SHINY + 5, vWorldPos, 1.0f, vLight, o, fRot, 1);
                    CreateSprite(BITMAP_SHINY + 5, vWorldPos, 0.7f, vLight, o, -fRot, 1);
                }

                // pin_light
                if (iSkillType == AT_SKILL_ALICE_SLEEP || iSkillType == AT_SKILL_ALICE_SLEEP_STR)
                {
                    Vector(0.7f, 0.0f, 0.8f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_BLIND)
                {
                    Vector(1.0f, 1.0f, 1.0f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_THORNS)
                {
                    Vector(0.8f, 0.5f, 0.2f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_BERSERKER || iSkillType == AT_SKILL_ALICE_BERSERKER_STR)
                {
                    Vector(1.0f, 0.1f, 0.2f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_WEAKNESS)
                {
                    Vector(0.8f, 0.1f, 0.1f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_ENERVATION)
                {
                    Vector(0.25f, 1.f, 0.7f, vLight);
                }

                if (iSkillType == AT_SKILL_ALICE_SLEEP || iSkillType == AT_SKILL_ALICE_SLEEP_STR ||
                    iSkillType == AT_SKILL_ALICE_THORNS || iSkillType == AT_SKILL_ALICE_BERSERKER ||
                    iSkillType == AT_SKILL_ALICE_BERSERKER_STR || iSkillType == AT_SKILL_ALICE_WEAKNESS ||
                    iSkillType == AT_SKILL_ALICE_ENERVATION)
                {
                    CreateSprite(BITMAP_PIN_LIGHT, vWorldPos, 1.7f, vLight, o, (float)(rand() % 360));
                    CreateSprite(BITMAP_PIN_LIGHT, vWorldPos, 1.5f, vLight, o, (float)(rand() % 360));
                }
                else if (iSkillType == AT_SKILL_ALICE_BLIND)
                {
                    CreateSprite(BITMAP_PIN_LIGHT, vWorldPos, 1.7f, vLight, o, (float)(rand() % 360), 1);
                    CreateSprite(BITMAP_PIN_LIGHT, vWorldPos, 1.5f, vLight, o, (float)(rand() % 360), 1);
                }

                // cra04, clud64
                if (iSkillType == AT_SKILL_ALICE_SLEEP || iSkillType == AT_SKILL_ALICE_SLEEP_STR)
                {
                    Vector(0.6f, 0.1f, 0.8f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_BLIND)
                {
                    Vector(1.0f, 1.0f, 1.0f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_THORNS)
                {
                    Vector(0.8f, 0.5f, 0.2f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_BERSERKER || iSkillType == AT_SKILL_ALICE_BERSERKER_STR)
                {
                    Vector(1.0f, 0.1f, 0.2f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_WEAKNESS)
                {
                    Vector(0.8f, 0.1f, 0.1f, vLight);
                }
                else if (iSkillType == AT_SKILL_ALICE_ENERVATION)
                {
                    Vector(0.25f, 1.f, 0.7f, vLight);
                }
                if (rand_fps_check(1))
                {
                    if (iSkillType == AT_SKILL_ALICE_SLEEP || iSkillType == AT_SKILL_ALICE_SLEEP_STR ||
                        iSkillType == AT_SKILL_ALICE_THORNS || iSkillType == AT_SKILL_ALICE_BERSERKER ||
                        iSkillType == AT_SKILL_ALICE_BERSERKER_STR || iSkillType == AT_SKILL_ALICE_WEAKNESS ||
                        iSkillType == AT_SKILL_ALICE_ENERVATION)
                    {
                        CreateParticle(BITMAP_LIGHT + 2, vWorldPos, o->Angle, vLight, 0, 1.0f);
                        CreateParticle(BITMAP_CLUD64, vWorldPos, o->Angle, vLight, 3, 0.5f);
                    }
                    else if (iSkillType == AT_SKILL_ALICE_BLIND)
                    {
                        CreateParticle(BITMAP_LIGHT + 2, vWorldPos, o->Angle, vLight, 4, 1.0f);
                        CreateParticle(BITMAP_CLUD64, vWorldPos, o->Angle, vLight, 5, 0.5f);
                    }
                }
            }
            // ChainLighting
            else if (o->CurrentAction == PLAYER_SKILL_CHAIN_LIGHTNING)
            {
                vec3_t vRelativePos, vWorldPos, vLight;
                Vector(0.f, 0.f, 0.f, vRelativePos);
                Vector(0.4f, 0.4f, 0.8f, vLight);

                b->TransformPosition(o->BoneTransform[37], vRelativePos, vWorldPos, true);  // "Bip01 L Hand"

                if (rand_fps_check(1))
                {
                    CreateEffect(MODEL_FENRIR_THUNDER, vWorldPos, o->Angle, vLight, 2, o);
                    CreateEffect(MODEL_FENRIR_THUNDER, vWorldPos, o->Angle, vLight, 2, o);
                }

                CreateSprite(BITMAP_LIGHT, vWorldPos, 1.5f, vLight, o, 0.f);

                b->TransformPosition(o->BoneTransform[28], vRelativePos, vWorldPos, true);  // "Bip01 R Hand"
                if (rand_fps_check(1))
                {
                    CreateEffect(MODEL_FENRIR_THUNDER, vWorldPos, o->Angle, vLight, 2, o);
                    CreateEffect(MODEL_FENRIR_THUNDER, vWorldPos, o->Angle, vLight, 2, o);
                }

                CreateSprite(BITMAP_LIGHT, vWorldPos, 1.5f, vLight, o, 0.f);
            }

            if (g_isCharacterBuff(o, eBuff_Attack) || g_isCharacterBuff(o, eBuff_HelpNpc))
            {
                if (!g_isCharacterBuff(o, eBuff_Cloaking))
                {
                    for (int i = 0; i < 2; i++)
                    {
                        if (c->Weapon[i].Type == -1 || c->Weapon[i].LinkBone < 7 ||
                            c->Weapon[i].LinkBone >= b->NumBones)
                            continue;
                        Luminosity = (float)(rand() % 30 + 70) * 0.01f;
                        Vector(Luminosity * 1.f, Luminosity * 0.3f, Luminosity * 0.2f, Light);
                        b->TransformPosition(o->BoneTransform[c->Weapon[i].LinkBone], p, Position, true);
                        CreateSprite(BITMAP_SHINY + 1, Position, 1.5f, Light, o);
                        b->TransformPosition(o->BoneTransform[c->Weapon[i].LinkBone - 6], p, Position, true);
                        CreateSprite(BITMAP_SHINY + 1, Position, 1.5f, Light, o);
                        b->TransformPosition(o->BoneTransform[c->Weapon[i].LinkBone - 7], p, Position, true);
                        CreateSprite(BITMAP_SHINY + 1, Position, 1.5f, Light, o);
                    }
                    if (!SearchJoint(MODEL_SPEARSKILL, o, 4) && !SearchJoint(MODEL_SPEARSKILL, o, 9))
                    {
                        for (int i = 0; i < 5; i++)
                        {
                            CreateJoint(MODEL_SPEARSKILL, o->Position, o->Position, o->Angle, 4, o, 20.0f, -1, 0, 0,
                                        c->TargetCharacter);
                        }
                    }
                }
            }
            else if (g_isCharacterBuff(o, eBuff_Defense))
            {
                if (!g_isCharacterBuff(o, eBuff_Cloaking))
                {
                    if (SearchJoint(MODEL_SPEARSKILL, o, 4) == false && SearchJoint(MODEL_SPEARSKILL, o, 9) == false)
                    {
                        for (int i = 0; i < 5; ++i)
                        {
                            CreateJoint(MODEL_SPEARSKILL, o->Position, o->Position, o->Angle, 4, o, 20.0f, -1, 0, 0,
                                        c->TargetCharacter);
                        }
                    }
                }
            }

            if (g_isCharacterBuff((&c->Object), eBuff_PcRoomSeal1) ||
                g_isCharacterBuff((&c->Object), eBuff_PcRoomSeal2) ||
                g_isCharacterBuff((&c->Object), eBuff_PcRoomSeal3) || g_isCharacterBuff((&c->Object), eBuff_Seal1) ||
                g_isCharacterBuff((&c->Object), eBuff_Seal2) || g_isCharacterBuff((&c->Object), eBuff_Seal3) ||
                g_isCharacterBuff((&c->Object), eBuff_Seal4))
            {
                if (SearchJoint(MODEL_SPEARSKILL, o, 10) == false && SearchJoint(MODEL_SPEARSKILL, o, 11) == false)
                {
                    for (int i = 0; i < 3; ++i)
                    {
                        CreateJoint(MODEL_SPEARSKILL, o->Position, o->Position, o->Angle, 10, o, 12.0f, -1, 0, 0,
                                    c->Key);
                    }
                }
            }
            else
            {
                DeleteJoint(MODEL_SPEARSKILL, o, 10);
                DeleteJoint(MODEL_SPEARSKILL, o, 11);
            }
            if (g_isCharacterBuff((&c->Object), eBuff_Thorns))
            {
                if (SearchJoint(BITMAP_FLARE, o, 43) == false)
                {
                    vec3_t vLight;
                    Vector(0.9f, 0.6f, 0.1f, vLight);
                    CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 43, o, 50.f, 0, 0, 0, 0, vLight);
                }
            }
            else
            {
                DeleteJoint(BITMAP_FLARE, o, 43);
            }

            if (g_isCharacterBuff((&c->Object), eBuff_Berserker))
            {
                if (!SearchEffect(BITMAP_ORORA, o, 0))
                {
                    vec3_t vLight[2];
                    Vector(0.9f, 0.0f, 0.1f, vLight[0]);
                    Vector(1.0f, 1.0f, 1.0f, vLight[1]);
                    for (int i = 0; i < 4; ++i)
                    {
                        CreateEffect(BITMAP_ORORA, o->Position, o->Angle, vLight[0], i, o);
                        if (i == 2 || i == 3)
                            CreateEffect(BITMAP_SPARK + 2, o->Position, o->Angle, vLight[1], i, o);
                    }
                    CreateEffect(BITMAP_LIGHT_MARKS, o->Position, o->Angle, vLight[0], 0, o);
                }
            }
            else
            {
                for (int i = 0; i < 4; ++i)
                {
                    DeleteEffect(BITMAP_ORORA, o, i);
                    if (i == 2 || i == 3)
                        DeleteEffect(BITMAP_SPARK + 2, o, i);
                }
                DeleteEffect(BITMAP_LIGHT_MARKS, o);
            }

            if (g_isCharacterBuff((&c->Object), eDeBuff_Blind))
            {
                if (SearchEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o, 3) == false)
                {
                    vec3_t vLight;
                    Vector(1.0f, 1.f, 1.f, vLight);
                    CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o->Position, o->Angle, vLight, 3, o);
                }
            }
            else
            {
                DeleteEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o, 3);
            }

            if (g_isCharacterBuff((&c->Object), eDeBuff_Sleep))
            {
                if (SearchEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o, 4) == false)
                {
                    vec3_t vLight;
                    Vector(0.8f, 0.3f, 0.9f, vLight);
                    CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o->Position, o->Angle, vLight, 4, o);
                }
            }
            else
            {
                DeleteEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o, 4);
            }

            if (g_isCharacterBuff((&c->Object), eDeBuff_AttackDown))
            {
                if (!SearchEffect(BITMAP_SHINY + 6, o, 1))
                {
                    vec3_t vLight;
                    Vector(1.4f, 0.2f, 0.2f, vLight);
                    CreateEffect(BITMAP_SHINY + 6, o->Position, o->Angle, vLight, 1, o, -1, 0, 0, 0, 0.5f);
                    CreateEffect(BITMAP_PIN_LIGHT, o->Position, o->Angle, vLight, 1, o, -1, 0, 0, 0, 1.f);
                }
            }
            else
            {
                DeleteEffect(BITMAP_SHINY + 6, o, 1);
                DeleteEffect(BITMAP_PIN_LIGHT, o, 1);
            }

            if (g_isCharacterBuff((&c->Object), eDeBuff_DefenseDown))
            {
                if (!SearchEffect(BITMAP_SHINY + 6, o, 2))
                {
                    vec3_t vLight;
                    Vector(0.25f, 1.0f, 0.7f, vLight);
                    CreateEffect(BITMAP_SHINY + 6, o->Position, o->Angle, vLight, 2, o, -1, 0, 0, 0, 0.5f);
                    CreateEffect(BITMAP_PIN_LIGHT, o->Position, o->Angle, vLight, 2, o, -1, 0, 0, 0, 1.f);
                }
            }
            else
            {
                DeleteEffect(BITMAP_SHINY + 6, o, 2);
                DeleteEffect(BITMAP_PIN_LIGHT, o, 2);
            }

            if (g_isCharacterBuff((&c->Object), eDeBuff_SahamuttDOT))
            {
                g_SummonSystem.CreateDamageOfTimeEffect(AT_SKILL_SUMMON_EXPLOSION, &c->Object);
            }
            else
            {
                g_SummonSystem.RemoveDamageOfTimeEffect(AT_SKILL_SUMMON_EXPLOSION, &c->Object);
            }

            if (g_isCharacterBuff((&c->Object), eDeBuff_NeilDOT))
            {
                g_SummonSystem.CreateDamageOfTimeEffect(AT_SKILL_SUMMON_REQUIEM, &c->Object);
            }
            else
            {
                g_SummonSystem.RemoveDamageOfTimeEffect(AT_SKILL_SUMMON_REQUIEM, &c->Object);
            }

            if (g_isCharacterBuff((&c->Object), eBuff_SwellOfMagicPower))
            {
                if (!g_isCharacterBuff((&c->Object), eBuff_Cloaking))
                {
                    if (!SearchEffect(MODEL_SWELL_OF_MAGICPOWER_BUFF_EFF, o, 0))
                    {
                        vec3_t vLight;
                        Vector(0.7f, 0.2f, 0.9f, vLight);
                        CreateEffect(MODEL_SWELL_OF_MAGICPOWER_BUFF_EFF, o->Position, o->Angle, vLight, 0, o);
                    }
                }
            }
            else
            {
                DeleteEffect(MODEL_SWELL_OF_MAGICPOWER_BUFF_EFF, o, 0);
            }

            if (gMapManager.InChaosCastle() == false)
            {
                if (c->ExtendState)
                {
                    if ((o->CurrentAction < PLAYER_WALK_MALE || o->CurrentAction == PLAYER_DARKLORD_STAND ||
                         o->CurrentAction == PLAYER_STOP_RIDE_HORSE ||
                         o->CurrentAction == PLAYER_STOP_TWO_HAND_SWORD_TWO) &&
                        c->ExtendStateTime >= 100)
                    {
                        Vector(0.2f, 0.7f, 0.9f, Light);
                        CreateEffect(BITMAP_LIGHT, o->Position, o->Angle, Light, 3, o);

                        c->ExtendStateTime = 0;
                    }
                    // Reference-frame timer (threshold 100 = 4.0s at 25fps); accumulate
                    // the frame factor so the idle sparkle cadence is fps-independent.
                    c->ExtendStateTime += FPS_ANIMATION_FACTOR;
                }

                if (fullset && g_pOption->GetRenderLevel() >= 2)
                {
                    PartObjectColor(c->BodyPart[5].Type, o->Alpha, 0.5f, Light);

                    if (!g_isCharacterBuff(o, eBuff_Cloaking))
                    {
                        for (int i = 0; i < 2; i++)
                        {
                            if (c->Weapon[i].Type == -1 || c->Weapon[i].LinkBone < 7 ||
                                c->Weapon[i].LinkBone >= b->NumBones)
                                continue;
                            b->TransformPosition(o->BoneTransform[c->Weapon[i].LinkBone], p, Position, true);
                            CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);
                            b->TransformPosition(o->BoneTransform[c->Weapon[i].LinkBone - 6], p, Position, true);
                            CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);
                            b->TransformPosition(o->BoneTransform[c->Weapon[i].LinkBone - 7], p, Position, true);
                            CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);
                        }
                    }
                    if ((c->BodyPart[BODYPART_BOOTS].Type >= MODEL_DRAGON_KNIGHT_BOOTS &&
                         c->BodyPart[BODYPART_BOOTS].Type <= MODEL_SUNLIGHT_BOOTS) ||
                        c->BodyPart[BODYPART_BOOTS].Type == MODEL_AURA_BOOTS)
                    {
                        if (EquipmentLevelSet > 9)
                        {
                            VectorCopy(o->Light, Light);

                            if (c->BodyPart[BODYPART_BOOTS].Type == MODEL_DRAGON_KNIGHT_BOOTS)
                                Vector(0.65f, 0.3f, 0.1f, o->Light);
                            if (c->BodyPart[BODYPART_BOOTS].Type == MODEL_VENOM_MIST_BOOTS)
                                Vector(0.1f, 0.1f, 0.9f, o->Light);
                            if (c->BodyPart[BODYPART_BOOTS].Type == MODEL_SYLPHID_RAY_BOOTS)
                                Vector(0.0f, 0.32f, 0.24f, o->Light);
                            if (c->BodyPart[BODYPART_BOOTS].Type == MODEL_VOLCANO_BOOTS)
                                Vector(0.5f, 0.24f, 0.8f, o->Light);
                            if (c->BodyPart[BODYPART_BOOTS].Type == MODEL_SUNLIGHT_BOOTS)
                                Vector(0.6f, 0.4f, 0.0f, o->Light);
                            if (c->BodyPart[BODYPART_BOOTS].Type == MODEL_AURA_BOOTS)
                                Vector(0.6f, 0.3f, 0.4f, o->Light);
                            if (EquipmentLevelSet == 10 && rand_fps_check(4))
                            {
                                Vector(0.0f, -18.0f, 50.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                                Vector(0.0f, 0.0f, 70.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                                Vector(0.0f, 18.0f, 50.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                            }
                            else if (EquipmentLevelSet == 11 && rand_fps_check(3))
                            {
                                Vector(0.0f, -18.0f, 50.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                                Vector(0.0f, 0.0f, 70.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                                Vector(0.0f, 18.0f, 50.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                            }
                            else if (EquipmentLevelSet == 12 && rand_fps_check(2))
                            {
                                Vector(0.0f, -18.0f, 50.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                                Vector(0.0f, 0.0f, 70.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                                Vector(0.0f, 18.0f, 50.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                            }
                            else if (EquipmentLevelSet == 13 && rand_fps_check(1))
                            {
                                Vector(0.0f, -20.0f, 50.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                                Vector(0.0f, 0.0f, 70.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                                Vector(0.0f, 20.0f, 50.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                            }
                            else if (EquipmentLevelSet == 14 && rand_fps_check(1))
                            {
                                Vector(0.0f, -20.0f, 50.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                                Vector(0.0f, 0.0f, 70.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                                Vector(0.0f, 20.0f, 50.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                            }
                            else if (EquipmentLevelSet == 15 && rand_fps_check(1))
                            {
                                Vector(0.0f, -20.0f, 50.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                                Vector(0.0f, 0.0f, 70.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                                Vector(0.0f, 20.0f, 50.0f, p);
                                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
                            }

                            VectorCopy(Light, o->Light);
                        }
                    }

                    if (EquipmentLevelSet > 9)
                    {
                        constexpr int kEquipmentSparkleReferenceFrames = 20;
                        if (rand_fps_check(kEquipmentSparkleReferenceFrames))
                        {
                            VectorCopy(o->Light, Light);
                            Vector(1.f, 1.f, 1.f, o->Light);

                            if (EquipmentLevelSet == 10)
                            {
                                CreateParticle(BITMAP_FLARE, o->Position, o->Angle, o->Light, 0, 0.19f, o);
                            }
                            else if (EquipmentLevelSet == 11)
                            {
                                if (rand_fps_check(8))
                                {
                                    CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 0, o);
                                }
                                else
                                {
                                    CreateParticle(BITMAP_FLARE, o->Position, o->Angle, o->Light, 0, 0.19f, o);
                                }
                            }
                            else if (EquipmentLevelSet == 12)
                            {
                                if (rand_fps_check(6))
                                {
                                    CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 0);
                                    CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 1);
                                }
                                else if (rand_fps_check(3))
                                {
                                    CreateParticle(BITMAP_FLARE, o->Position, o->Angle, o->Light, 0, 0.19f, o);
                                }
                            }
                            else if (EquipmentLevelSet == 13)
                            {
                                if (rand_fps_check(6))
                                {
                                    CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 0);
                                    CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 1);
                                }

                                if (rand_fps_check(4))
                                {
                                    CreateParticle(BITMAP_FLARE, o->Position, o->Angle, o->Light, 0, 0.19f, o);
                                    CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 7, o, 20, 40, 1);
                                }
                            }
                            else if (EquipmentLevelSet == 14)
                            {
                                if (rand_fps_check(6))
                                {
                                    CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 0);
                                    CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 1);
                                }

                                if (rand_fps_check(4))
                                {
                                    CreateParticle(BITMAP_FLARE, o->Position, o->Angle, o->Light, 0, 0.19f, o);
                                    CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 7, o, 20, 40, 1);
                                }
                            }
                            else if (EquipmentLevelSet == 15)
                            {
                                if (rand_fps_check(6))
                                {
                                    CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 0);
                                    CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 1);
                                }

                                if (rand_fps_check(4))
                                {
                                    CreateParticle(BITMAP_FLARE, o->Position, o->Angle, o->Light, 0, 0.19f, o);
                                    CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 7, o, 20, 40, 1);
                                }
                            }
                            VectorCopy(Light, o->Light);
                        }

                        if (EquipmentLevelSet == 15 && g_pOption->GetRenderLevel() >= 4 && rand_fps_check(1))
                        {
                            //left
                            vec3_t vColor;
                            Vector(13.0f, 10.0f, 3.0f, p);
                            b->TransformPosition(o->BoneTransform[20], p, Position, true);
                            VectorCopy(Position, o->EyeLeft);

                            Vector(0.09f, 0.09f, 0.8f, vColor);
                            CreateJoint(BITMAP_JOINT_ENERGY, Position, o->Position, o->Angle, 55, o, 6.0f, -1, 0, 0, -1,
                                        vColor);
                            auto fRad = (float)sinf((WorldTime) * 0.002f);
                            Vector(0.2f, 0.4f, 0.8f, vColor);
                            CreateSprite(BITMAP_SHINY + 6, Position, 0.5f * fRad, vColor, o);

                            Vector(0.1f, 0.15f, 1.0f, vColor);
                            CreateSprite(BITMAP_PIN_LIGHT, Position, 1.3f * fRad + 0.5f, vColor, o, 100.0f);

                            // right
                            Vector(13.0f, 10.0f, -3.0f, p);
                            b->TransformPosition(o->BoneTransform[20], p, Position, true);
                            VectorCopy(Position, o->EyeRight);

                            Vector(0.09f, 0.09f, 0.8f, vColor);
                            CreateJoint(BITMAP_JOINT_ENERGY, Position, o->Position, o->Angle, 56, o, 6.0f, -1, 0, 0, -1,
                                        vColor);

                            Vector(0.2f, 0.4f, 0.8f, vColor);
                            CreateSprite(BITMAP_SHINY + 6, Position, 0.5f * fRad, vColor, o);

                            Vector(0.1f, 0.15f, 1.0f, vColor);
                            CreateSprite(BITMAP_PIN_LIGHT, Position, 1.3f * fRad + 0.5f, vColor, o, 80.0f);
                        }
                    }
                }
            }
            break;
        case MODEL_BULL_FIGHTER:
        case MODEL_DEATH_COW:
            if ((o->Type == MODEL_BULL_FIGHTER && c->Level == 1) || (o->Type == MODEL_DEATH_COW))
                RenderEye(o, 22, 23);
            break;
        case MODEL_CRUST:
            RenderEye(o, 26, 27, 2.0f);
            break;
        case MODEL_HYDRA:
            RenderLight(o, BITMAP_LIGHTNING + 1, 1.f, 63, 0.f, 0.f, 20.f);
            RenderLight(o, BITMAP_SHINY + 2, 4.f, 63, 0.f, 0.f, 20.f);
            break;
        case MODEL_VEPAR:
            RenderLight(o, BITMAP_LIGHTNING + 1, 0.5f, 30, 0.f, 0.f, -5.f);
            RenderLight(o, BITMAP_LIGHTNING + 1, 0.5f, 39, 0.f, 0.f, -5.f);
            RenderLight(o, BITMAP_SPARK, 4.f, 30, 0.f, 0.f, -5.f);
            RenderLight(o, BITMAP_SPARK, 4.f, 39, 0.f, 0.f, -5.f);
            RenderLight(o, BITMAP_SHINY + 2, 2.f, 30, 0.f, 0.f, -5.f);
            RenderLight(o, BITMAP_SHINY + 2, 2.f, 39, 0.f, 0.f, -5.f);
            break;
        case MODEL_LIZARD:
            RenderEye(o, 42, 43);
            RenderLight(o, BITMAP_SPARK, 2.f, 26, 0.f, 0.f, 0.f);
            RenderLight(o, BITMAP_SPARK, 2.f, 31, 0.f, 0.f, 0.f);
            RenderLight(o, BITMAP_SPARK, 2.f, 36, 0.f, 0.f, 0.f);
            RenderLight(o, BITMAP_SPARK, 2.f, 41, 0.f, 0.f, 0.f);
            RenderLight(o, BITMAP_SHINY + 2, 1.f, 26, 0.f, 0.f, 0.f);
            RenderLight(o, BITMAP_SHINY + 2, 1.f, 31, 0.f, 0.f, 0.f);
            RenderLight(o, BITMAP_SHINY + 2, 1.f, 36, 0.f, 0.f, 0.f);
            RenderLight(o, BITMAP_SHINY + 2, 1.f, 41, 0.f, 0.f, 0.f);
            break;
        case MODEL_BAHAMUT:
            RenderLight(o, BITMAP_SPARK, 4.f, 9, 0.f, 0.f, 5.f);
            RenderLight(o, BITMAP_SHINY + 2, 3.f, 9, 0.f, 0.f, 5.f);
            break;
        case MODEL_MIX_NPC:
            RenderLight(o, BITMAP_LIGHT, 1.5f, 32, 0.f, 0.f, 0.f);
            break;
        case MODEL_NPC_SEVINA:
            RenderLight(o, BITMAP_LIGHT, 2.5f, 6, 0.f, 0.f, 0.f);
            break;
        case MODEL_NPC_DEVILSQUARE: {
            Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.35f + 0.65f;

            float Scale = 0.3f;
            Vector(Luminosity, Luminosity, Luminosity, Light);

            Vector(3.5f, -12.f, 10.f, p);
            b->TransformPosition(o->BoneTransform[20], p, Position, 1);
            CreateSprite(BITMAP_LIGHTNING + 1, Position, Scale, Light, o, (WorldTime / 50.0f));
            CreateSprite(BITMAP_LIGHTNING + 1, Position, Scale, Light, o, ((-WorldTime) / 50.0f));

            if (rand_fps_check(30))
            {
                p[0] = Position[0] + rand() % 100 - 50;
                p[1] = Position[1] + rand() % 100 - 50;
                p[2] = Position[2] + rand() % 100 - 50;

                CreateJoint(BITMAP_JOINT_ENERGY, p, Position, o->Angle, 6, NULL, 20.f);
            }
        }
        break;
        case MODEL_NPC_CASTEL_GATE: {
            vec3_t vPos, vRelative;
            float  fLumi, fScale;

            fLumi = (sinf(WorldTime * 0.002f) + 2.0f) * 0.5f;
            Vector(fLumi * 1.0f, fLumi * 0.5f, fLumi * 0.3f, Light);
            fScale = fLumi / 2.0f;

            Vector(4.0f, 3.0f, -4.0f, vRelative);
            b->TransformPosition(o->BoneTransform[2], vRelative, vPos, true);

            CreateSprite(BITMAP_LIGHT, vPos, fScale, Light, o);
            CreateSprite(BITMAP_KANTURU_2ND_EFFECT1, vPos, fScale, Light, o);

            Vector(5.0f, 3.0f, 2.0f, vRelative);
            b->TransformPosition(o->BoneTransform[4], vRelative, vPos, true);

            CreateSprite(BITMAP_LIGHT, vPos, fScale, Light, o);
            CreateSprite(BITMAP_KANTURU_2ND_EFFECT1, vPos, fScale, Light, o);

            if (rand_fps_check(4))
            {
                Vector(-20.0f, 10.0f, 0.0f, vRelative);
                b->TransformPosition(o->BoneTransform[3], vRelative, vPos, true);

                vec3_t Angle;
                VectorCopy(o->Angle, Angle);
                Angle[0] += 120.0f;
                Angle[2] -= 60.0f;

                Vector(1.0f, 1.0f, 1.0f, Light);

                CreateParticle(BITMAP_FLAME, vPos, Angle, Light, 10, o->Scale / 2);
            }
        }
        break;
        case MODEL_SHADOW:
            Vector(0.f, 0.f, 0.f, p);
            Luminosity = 1.f;
            if (c->Level == 0)
            {
                Vector(Luminosity * 1.f, Luminosity * 1.f, Luminosity * 1.f, Light);
            }
            else
            {
                Vector(Luminosity * 1.f, Luminosity * 0.4f, Luminosity * 0.f, Light);
                Vector(Luminosity * 0.2f, Luminosity * 0.7f, Luminosity * 0.1f, Light);
            }

            for (int i = 0; i < b->NumBones; i++)
            {
                if (!b->Bones[i].Dummy)
                {
                    if ((i >= 15 && i <= 20) || (i >= 27 && i <= 32))
                    {
                    }
                    else
                    {
                        b->TransformPosition(o->BoneTransform[i], p, Position, true);
                        if (c->Level == 0)
                            CreateSprite(BITMAP_SHINY + 1, Position, 2.5f, Light, o, 0.f, 1);
                        else
                            CreateSprite(BITMAP_MAGIC + 1, Position, 0.8f, Light, o, 0.f);
                        if (rand_fps_check(4) && o->CurrentAction >= MONSTER01_ATTACK1 &&
                            o->CurrentAction <= MONSTER01_ATTACK2)
                        {
                            CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);
                        }
                        //CreateParticle(BITMAP_SMOKE,Position,o->Angle,Light,1);
                    }
                }
            }
            break;
        case MODEL_SEED_MASTER: {
            float fLumi, fScale;
            fScale = 2.0f;
            b->TransformByObjectBone(Position, o, 39);

            fLumi = (sinf(WorldTime * 0.001f) + 1.0f) * 0.3f + 0.4f;
            Vector(fLumi * 0.5f, fLumi * 0.5f, fLumi * 0.5f, Light);
            CreateSprite(BITMAP_FLARE, Position, fScale, Light, o);
        }
        break;
        case MODEL_SEED_INVESTIGATOR: {
            float fLumi, fScale;
            fScale = 1.0f;
            for (int i = 69; i <= 70; ++i)
            {
                b->TransformByObjectBone(Position, o, i);

                fLumi = (sinf(WorldTime * 0.001f) + 1.0f) * 0.3f + 0.4f;
                Vector(fLumi * 0.5f, fLumi * 0.5f, fLumi * 0.5f, Light);
                CreateSprite(BITMAP_FLARE_BLUE, Position, fScale, Light, o);
            }
        }
        break;
        default: {
            if (RenderHellasMonsterVisual(c, o, b))
                break;
            if (battleCastle::RenderBattleCastleMonsterVisual(c, o, b))
                break;
            if (M31HuntingGround::RenderHuntingGroundMonsterVisual(c, o, b))
                break;
            if (M34CryingWolf2nd::RenderCryingWolf2ndMonsterVisual(c, o, b))
                break;
            if (M34CryWolf1st::RenderCryWolf1stMonsterVisual(c, o, b))
                break;
            if (M33Aida::RenderAidaMonsterVisual(c, o, b))
                break;
            if (M37Kanturu1st::RenderKanturu1stMonsterVisual(c, o, b))
                break;
            if (M38Kanturu2nd::Render_Kanturu2nd_MonsterVisual(c, o, b))
                break;
            if (M39Kanturu3rd::RenderKanturu3rdMonsterVisual(c, o, b))
                break;
            if (SEASON3A::CGM3rdChangeUp::Instance().RenderBalgasBarrackMonsterVisual(c, o, b))
                break;
            if (g_CursedTemple->RenderMonsterVisual(c, o, b))
                break;
            if (SEASON3B::GMNewTown::RenderMonsterVisual(c, o, b))
                break;
            if (SEASON3C::GMSwampOfQuiet::RenderMonsterVisual(c, o, b))
                break;
            if (TheMapProcess().RenderMonsterVisual(c, o, b) == true)
                break;
        }
    }
}

void FinalizeVisibleCharacter(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (SceneFlag == MAIN_SCENE)
    {
        if (o->Kind == KIND_PLAYER && gMapManager.InBloodCastle() == false && gMapManager.InChaosCastle() == false &&
            gMapManager.InBattleCastle() == false)
        {
            RenderProtectGuildMark(c);
        }
    }

    giPetManager::RenderPet(c);

    if (gCharacterManager.GetBaseClass(c->Class) == CLASS_SUMMONER)
    {
        PART_t* w = &c->Weapon[1];
        g_SummonSystem.MoveEquipEffect(c, w->Type, w->Level, w->ExcellentFlags);
    }
}

}

void RenderCharacter(CHARACTER* c, OBJECT* o, int Select)
{
    if (g_isCharacterBuff(o, eBuff_CrywolfNPCHide))
    {
        return;
    }

    BMD* b = &Models[o->Type];
    if (Models[o->Type].NumActions == 0)
        return;

    bool Translate = true;

    vec3_t p, Position, Light;

    Vector(0.f, 0.f, 0.f, p);
    Vector(1.f, 1.f, 1.f, Light);

    AvatarRenderScratch scratch{c, o, b, Select, Translate, p, Position, Light, {}};
    if (!PrepareCharacterRenderBase(scratch))
        return;

    RenderCharacterMonsterOrFestivalEffects(scratch);
    ChooseCharacterCapeColor(scratch);
    SetCharacterLighting(scratch);
    RenderCharacterSpecialModelShading(scratch);
    RenderHeroEquipmentBuffs(scratch);
    RenderAvatarBodyAndCostume(scratch);
    RenderCharacterCapeAndClassMark(scratch);
    RenderCharacterNameAndSiegeMarks(scratch);
    RenderCharacterBackAndHandEquipment(scratch);
    RenderCharacterModelBuffs(scratch);
    FinalizeVisibleCharacter(scratch);
}

namespace
{
enum class SiegeCharacterTeam
{
    Unassigned,
    AttackOne,
    AttackTwo,
    AttackThree,
    Defense
};

SiegeCharacterTeam GetSiegeCharacterTeam(int mark)
{
    switch (mark)
    {
        case PARTS_ATTACK_KING_TEAM_MARK:
        case PARTS_ATTACK_TEAM_MARK:
            return SiegeCharacterTeam::AttackOne;
        case PARTS_ATTACK_KING_TEAM_MARK2:
        case PARTS_ATTACK_TEAM_MARK2:
            return SiegeCharacterTeam::AttackTwo;
        case PARTS_ATTACK_KING_TEAM_MARK3:
        case PARTS_ATTACK_TEAM_MARK3:
            return SiegeCharacterTeam::AttackThree;
        case PARTS_DEFENSE_KING_TEAM_MARK:
        case PARTS_DEFENSE_TEAM_MARK:
            return SiegeCharacterTeam::Defense;
    }
    return SiegeCharacterTeam::Unassigned;
}

bool HideCloakedSiegeOpponent(CHARACTER* character)
{
    if (character == Hero || !battleCastle::IsBattleCastleStart() ||
        !g_isCharacterBuff(&character->Object, eBuff_Cloaking))
        return false;

    const auto heroTeam = GetSiegeCharacterTeam(Hero->EtcPart);
    if (heroTeam == SiegeCharacterTeam::Unassigned || heroTeam == GetSiegeCharacterTeam(character->EtcPart))
        return false;

    if (Hero->TargetCharacter == character->Key)
        Hero->TargetCharacter = -1;
    return true;
}

void RenderVisibleRosterCharacter(CHARACTER* character, int index)
{
    auto* object = &character->Object;
    auto& prepared = characterPreparedPoses[index];
    if (!object->EnableBoneMatrix && object->BoneTransform && object->Type >= 0 && object->Type < MAX_MODELS)
    {
        // 2D visibility can include characters outside the eager 3D pose budget.
        CharacterPoseJob job{object, &prepared};
        EvaluateCharacterPose(&job, 0);
    }

    Render::Skeletal::Pose::UsePreparedPose reuse(prepared);
    if (index != SelectedCharacter && index != SelectedNpc)
        RenderCharacter(character, object);
    else
        RenderCharacter(character, object, true);

    if (object->Type == MODEL_PLAYER)
        battleCastle::CreateBattleCastleCharacter_Visual(character, object);

#ifdef _EDITOR
    if (s_bShowCharacterPickBoxes)
        RenderCharacterPickBoxDebug(object);
#endif
}
}

void RenderCharactersClient()
{
#ifdef _EDITOR
    s_bShowCharacterPickBoxes = DevEditor_ShouldShowCharacterPickBoxes();
#endif

    WaitCharactersAnimation();

    for (int index = 0; index < MAX_CHARACTERS_CLIENT; ++index)
    {
        auto* character = &CharactersClient[index];
        auto* object = &character->Object;
        if (HideCloakedSiegeOpponent(character))
            continue;

        constexpr int kInvisibleHeroControlFlag = 0x04;
        if (character == Hero && (Hero->CtlCode & kInvisibleHeroControlFlag) && SceneFlag == MAIN_SCENE)
        {
            object->OBB.StartPos[0] = 1000.0f;
            object->OBB.XAxis[0] = object->OBB.YAxis[1] = object->OBB.ZAxis[2] = 1.0f;
            continue;
        }

        if (object->Live && object->Visible)
            RenderVisibleRosterCharacter(character, index);
    }

    if (gMapManager.InBattleCastle() || gMapManager.WorldActive == WD_31HUNTING_GROUND)
        battleCastle::InitEtcSetting();
}

void RenderProtectGuildMark(CHARACTER* c)
{
    if (c->GuildType == GT_ANGEL)
    {
        if (c->ProtectGuildMarkWorldTime == 0 || WorldTime - c->ProtectGuildMarkWorldTime > 5000.0f)
        {
            OBJECT* o = &c->Object;
            CreateEffect(MODEL_PROTECTGUILD, o->Position, o->Angle, o->Light, 0, o);
            c->ProtectGuildMarkWorldTime = WorldTime;
        }
    }
}

void ClearCharacters(int Key)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;
        if (o->Live && c->Key != Key)
        {
            o->Live = false;

            BoneManager::UnregisterBone(c);

            for (int j = 0; j < MAX_MOUNTS; j++)
            {
                OBJECT* b = &Mounts[j];
                if (b->Live && b->Owner == o)
                    b->Live = false;
            }
        }

        DeletePet(c);
        DeleteCloth(c, o);
        DeleteParts(c);
    }
}

void DeleteCharacter(int Key)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;
        if (o->Live && c->Key == Key)
        {
            o->Live = false;

            BoneManager::UnregisterBone(c);

            for (int j = 0; j < MAX_MOUNTS; j++)
            {
                OBJECT* b = &Mounts[j];
                if (b->Live && b->Owner == o)
                    b->Live = false;
            }
            DeletePet(c);
            DeleteCloth(c, o);
            DeleteParts(c);
            return;
        }
    }
}

void DeleteCharacter(CHARACTER* c, OBJECT* o)
{
    o->Live = false;

    BoneManager::UnregisterBone(c);

    for (int j = 0; j < MAX_MOUNTS; j++)
    {
        OBJECT* b = &Mounts[j];
        if (b->Live && b->Owner == o)
            b->Live = false;
    }

    DeletePet(c);
    DeleteCloth(c, o);
    DeleteParts(c);
}

int FindCharacterIndex(int Key)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        if (c->Object.Live && c->Key == Key)
        {
            return i;
        }
    }
    return MAX_CHARACTERS_CLIENT;
}

int FindCharacterIndexByMonsterIndex(int Type)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        if (c->Object.Live && c->MonsterIndex == Type)
        {
            return i;
        }
    }
    return MAX_CHARACTERS_CLIENT;
}

int HangerBloodCastleQuestItem(int Key)
{
    int index = MAX_CHARACTERS_CLIENT;
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        if (c->Object.Live && c->Key == Key)
        {
            index = i;
        }
        c->EtcPart = 0;
    }
    return index;
}

void SetAllAction(int Action)
{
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
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;
        if (o->BoneTransform != NULL)
        {
            delete[] o->BoneTransform;
            o->BoneTransform = NULL;
        }
        DeletePet(c);
        DeleteCloth(c, o);
        DeleteParts(c);
    }
    OBJECT* o = &CharacterView.Object;
    if (o->BoneTransform != NULL)
    {
        delete[] o->BoneTransform;
        o->BoneTransform = NULL;
    }
    DeletePet(&CharacterView);
    DeleteCloth(&CharacterView, o);
    DeleteParts(&CharacterView);

    BoneManager::UnregisterAll();
}

namespace
{
void ResetSpawnCharacter(CHARACTER* c, int Type, unsigned char PositionX, unsigned char PositionY)
{
    OBJECT* o    = &c->Object;
    c->PositionX = PositionX;
    c->PositionY = PositionY;
    c->TargetX   = PositionX;
    c->TargetY   = PositionY;
    if (c != Hero)
    {
        c->byExtensionSkill = 0;
    }
    c->m_pParts = NULL;

    giPetManager::DeletePet(c);

    int Index = TERRAIN_INDEX_REPEAT((c->PositionX), (c->PositionY));
    if ((TerrainWall[Index] & TW_SAFEZONE) == TW_SAFEZONE)
        c->SafeZone = true;
    else
        c->SafeZone = false;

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
    {
        c->Class = CLASS_WIZARD;
    }

    if (Type == MODEL_PLAYER)
    {
        o->PriorAction   = 1;
        o->CurrentAction = 1;
    }
    else
    {
        o->PriorAction   = 0;
        o->CurrentAction = 0;
    }
    o->AnimationFrame      = 0.002f;
    o->PriorAnimationFrame = 0;
    c->JumpTime            = 0;
    o->HiddenMesh          = -1;
    c->MoveSpeed           = 10;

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
    o->Position[0] = (float)((c->PositionX) * TERRAIN_SCALE) + 0.5f * TERRAIN_SCALE;
    o->Position[1] = (float)((c->PositionY) * TERRAIN_SCALE) + 0.5f * TERRAIN_SCALE;

    o->InitialSceneTime = WorldTime;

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

    Vector(0.f, 0.f, Rotation, o->Angle);
    Vector(0.f, 0.f, 0.f, c->Light);
    Vector(0.f, 0.f, 0.f, o->Light);
}

void ResetSpawnAttachments(CHARACTER* c, OBJECT* o)
{
    if (o->BoneTransform != NULL)
    {
        delete[] o->BoneTransform;
        o->BoneTransform = NULL;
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
    c->Wing.Type   = -1;
    c->Helper.Type = -1;
    c->Flag.Type   = -1;

    c->LongRangeAttack = -1;
    c->CollisionTime   = 0;
    o->CollisionRange  = 200.f;
    c->Rot             = 0.f;
    c->Level           = 0;
    c->Item            = -1;

    for (int i = 0; i < 32; ++i)
        c->OwnerID[i] = 0;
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

template<typename Preset, std::size_t Count>
constexpr auto BuildCharacterModelPresetIndex(const Preset (&presets)[Count])
{
    std::array<std::uint8_t, MAX_MODELS> index{};
    static_assert(Count < 255);
    for (std::uint8_t i = 0; i < Count; ++i)
        index[presets[i].modelType] = i + 1;
    return index;
}

constexpr auto kBoundsPresetIndex = BuildCharacterModelPresetIndex(kCharacterBounds);
constexpr auto kWeaponBonePresetIndex = BuildCharacterModelPresetIndex(kWeaponAttachmentBones);

void ApplyCharacterBounds(OBJECT* object, int modelType)
{
    const int index = modelType >= 0 && modelType < MAX_MODELS ? kBoundsPresetIndex[modelType] : 0;
    const auto& bounds = (index != 0) ? kCharacterBounds[index - 1] : kDefaultCharacterBounds;
    for (int axis = 0; axis < 3; ++axis)
    {
        object->BoundingBoxMin[axis] = bounds.minimumWorld[axis];
        object->BoundingBoxMax[axis] = bounds.maximumWorld[axis];
    }
}

void ApplyCharacterWeaponBones(CHARACTER* character, int modelType)
{
    character->Object.BlendMesh = -1;
    character->Object.BlendMeshLight = 1.f;

    const int index = modelType >= 0 && modelType < MAX_MODELS ? kWeaponBonePresetIndex[modelType] : 0;
    if (index != 0)
    {
        const auto& bones = kWeaponAttachmentBones[index - 1];
        if (bones.rightBone != -1)
            character->Weapon[0].LinkBone = bones.rightBone;
        if (bones.leftBone != -1)
            character->Weapon[1].LinkBone = bones.leftBone;
        return;
    }

    if (SettingHellasMonsterLinkBone(character, modelType))
        return;
    if (battleCastle::SettingBattleCastleMonsterLinkBone(character, modelType))
        return;

    constexpr int kDefaultRightWeaponBone = 33;
    constexpr int kDefaultLeftWeaponBone = 42;
    character->Weapon[0].LinkBone = kDefaultRightWeaponBone;
    character->Weapon[1].LinkBone = kDefaultLeftWeaponBone;
}
}

void CreateCharacterPointer(CHARACTER* character, int modelType, unsigned char tileX, unsigned char tileY, float yawDeg)
{
    auto* object = &character->Object;
    ResetSpawnCharacter(character, modelType, tileX, tileY);
    ResetSpawnAnimation(character, object, modelType);
    InitializeCharacterSpawnTransform(character, object, yawDeg);
    ApplyCharacterBounds(object, modelType);
    ResetSpawnAttachments(character, object);
    ApplyCharacterWeaponBones(character, modelType);
}

CHARACTER* CreateCharacter(int Key, int Type, unsigned char PositionX, unsigned char PositionY, float Rotation)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;
        if (o->Live && c->Key == Key)
        {
            CreateCharacterPointer(c, Type, PositionX, PositionY, Rotation);
            g_CharacterClearBuff(o);
            return c;
        }
    }

    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;
        if (!o->Live)
        {
            BoneManager::UnregisterBone(c);
            DeletePet(c);
            DeleteCloth(c, o);
            DeleteParts(c);
            CreateCharacterPointer(c, Type, PositionX, PositionY, Rotation);
            g_CharacterClearBuff(o);
            c->Key = Key;
            return c;
        }
    }

    // CharactersClient is allocated with an extra overflow sentinel slot (MAX_CHARACTERS_CLIENT + 1)
    // in Winmain.cpp because hundreds of CreateCharacter callers dereference the returned pointer directly.
    CHARACTER* sentinel = &CharactersClient[MAX_CHARACTERS_CLIENT];
    BoneManager::UnregisterBone(sentinel);
    DeletePet(sentinel);
    DeleteCloth(sentinel, &sentinel->Object);
    DeleteParts(sentinel);
    CreateCharacterPointer(sentinel, Type, PositionX, PositionY, Rotation);
    g_CharacterClearBuff(&sentinel->Object);
    sentinel->Object.Live = false;
    sentinel->Key         = Key;
    return sentinel;
}

namespace
{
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
    }
    return false;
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
}

void SetCharacterScale(CHARACTER* character)
{
    if (character->Change)
        return;

    const auto& helm = character->BodyPart[BODYPART_HELM];
    auto& head = character->BodyPart[BODYPART_HEAD];
    head.Type = ExposesCharacterHead(helm.Type) ? static_cast<int>(MODEL_BODY_HELM) + character->SkinIndex : -1;

    const auto baseClass = gCharacterManager.GetBaseClass(character->Class);
    if (SceneFlag == CHARACTER_SCENE)
    {
        constexpr float kRageFighterSelectionScale = 1.35f;
        constexpr float kStandardSelectionScale = 1.2f;
        character->Object.Scale = baseClass == CLASS_RAGEFIGHTER ? kRageFighterSelectionScale
                                                               : kStandardSelectionScale;
        return;
    }

    for (const auto& preset : kClassBodyScales)
    {
        if (preset.characterClass != baseClass)
            continue;
        character->Object.Scale = character->Skin == 0 ? preset.defaultSkinScale : preset.alternateSkinScale;
        return;
    }
}

void SetChangeClass(CHARACTER* c)
{
    if (c->Object.Type != MODEL_PLAYER)
        return;

    bool Success = true;

    if (Engine::Object::IsSitOrPoseAction(c->Object.CurrentAction))
        Success = false;
    if (Engine::Object::IsAttackAction(c->Object.CurrentAction))
        Success = false;
    if (Success)
        SetPlayerStop(c);

    if (c->BodyPart[BODYPART_HELM].Type >= MODEL_BODY_HELM)
    {
        c->BodyPart[BODYPART_HELM].Type                 = static_cast<int>(MODEL_BODY_HELM) + c->SkinIndex;
        c->BodyPart[BODYPART_HELM].Level                = 0;
        c->BodyPart[BODYPART_HELM].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_HELM].AncientDiscriminator = 0;
    }
    if (c->BodyPart[BODYPART_ARMOR].Type >= MODEL_BODY_ARMOR)
    {
        c->BodyPart[BODYPART_ARMOR].Type                 = static_cast<int>(MODEL_BODY_ARMOR) + c->SkinIndex;
        c->BodyPart[BODYPART_ARMOR].Level                = 0;
        c->BodyPart[BODYPART_ARMOR].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_ARMOR].AncientDiscriminator = 0;
    }
    if (c->BodyPart[BODYPART_PANTS].Type >= MODEL_BODY_PANTS)
    {
        c->BodyPart[BODYPART_PANTS].Type                 = static_cast<int>(MODEL_BODY_PANTS) + c->SkinIndex;
        c->BodyPart[BODYPART_PANTS].Level                = 0;
        c->BodyPart[BODYPART_PANTS].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_PANTS].AncientDiscriminator = 0;
    }
    if (c->BodyPart[BODYPART_GLOVES].Type >= MODEL_BODY_GLOVES)
    {
        c->BodyPart[BODYPART_GLOVES].Type                 = static_cast<int>(MODEL_BODY_GLOVES) + c->SkinIndex;
        c->BodyPart[BODYPART_GLOVES].Level                = 0;
        c->BodyPart[BODYPART_GLOVES].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_GLOVES].AncientDiscriminator = 0;
    }
    if (c->BodyPart[BODYPART_BOOTS].Type >= MODEL_BODY_BOOTS)
    {
        c->BodyPart[BODYPART_BOOTS].Type                 = static_cast<int>(MODEL_BODY_BOOTS) + c->SkinIndex;
        c->BodyPart[BODYPART_BOOTS].Level                = 0;
        c->BodyPart[BODYPART_BOOTS].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_BOOTS].AncientDiscriminator = 0;
    }

    SetCharacterScale(c);
}

DWORD GetGuildRelationShipTextColor(BYTE GuildRelationShip)
{
    DWORD dwColor = 0;

    if (GuildRelationShip == GR_NONE)
        dwColor = (255 << 24) + (255 << 16) + (230 << 8) + (230);
    else if (GuildRelationShip == GR_RIVAL || GuildRelationShip == GR_RIVALUNION)
        dwColor = (255 << 24) + (0 << 16) + (30 << 8) + (255);
    else
        dwColor = (255 << 24) + (0 << 16) + (255 << 8) + (200);

    return dwColor;
}

DWORD GetGuildRelationShipBGColor(BYTE GuildRelationShip)
{
    DWORD dwColor = 0;

    if (GuildRelationShip == GR_NONE)
        dwColor = (150 << 24) + (50 << 16) + (30 << 8) + (10);
    else if (GuildRelationShip == GR_RIVAL || GuildRelationShip == GR_RIVALUNION)
        dwColor = (150 << 24) + (0 << 16) + (0 << 8) + (0);
    else
        dwColor = (150 << 24) + (80 << 16) + (50 << 8) + (20);

    return dwColor;
}

CHARACTER* FindCharacterByID(wchar_t* szName)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        if (c->Object.Live && !wcscmp(szName, c->ID))
        {
            return c;
        }
    }
    return NULL;
}

CHARACTER* FindCharacterByKey(int Key)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        if (c->Object.Live && c->Key == Key)
        {
            return c;
        }
    }
    return NULL;
}

extern int HeroIndex;

CHARACTER* CreateHero(int Index, CLASS_TYPE Class, int Skin, float x, float y, float Rotate)
{
    CHARACTER* c = &CharactersClient[Index];
    OBJECT*    o = &c->Object;
    CreateCharacterPointer(c, MODEL_PLAYER, 0, 0, Rotate);
    Vector(0.3f, 0.3f, 0.3f, o->Light);
    c->Key         = Index;
    o->Position[0] = x;
    o->Position[1] = y;
    c->Class       = Class;
    c->SkinIndex   = gCharacterManager.GetSkinModelIndex(c->Class);
    c->Skin        = Skin;

    g_CharacterClearBuff(o);

    if (SceneFlag == LOG_IN_SCENE)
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
        //c->Helper.Level = 13;
    }
    else
    {
        c->BodyPart[BODYPART_HELM].Type   = static_cast<int>(MODEL_BODY_HELM) + c->SkinIndex;
        c->BodyPart[BODYPART_ARMOR].Type  = static_cast<int>(MODEL_BODY_ARMOR) + c->SkinIndex;
        c->BodyPart[BODYPART_PANTS].Type  = static_cast<int>(MODEL_BODY_PANTS) + c->SkinIndex;
        c->BodyPart[BODYPART_GLOVES].Type = static_cast<int>(MODEL_BODY_GLOVES) + c->SkinIndex;
        c->BodyPart[BODYPART_BOOTS].Type  = static_cast<int>(MODEL_BODY_BOOTS) + c->SkinIndex;
        c->Weapon[0].Type                 = -1;
        c->Weapon[1].Type                 = -1;
        c->Wing.Type                      = -1;
        c->Helper.Type                    = -1;
    }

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

    portal->Level = Index - 152 + 1;
    constexpr size_t nameLength = MAX_USERNAME_SIZE + 1;
    wchar_t name[nameLength]{};
    if (ID != nullptr)
    {
        CMultiLanguage::ConvertFromUtf8(name, ID, MAX_USERNAME_SIZE);
    }

    wchar_t templateText[nameLength]{};
    wcsncpy_s(templateText, portal->ID, _TRUNCATE);

    const wchar_t* placeholder    = wcsstr(templateText, L"%ls");
    size_t         placeholderLen = 3;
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
        CreateJoint(BITMAP_JOINT_THUNDER + 1, portal->Object.Position, portal->Object.Position, portal->Object.Angle, 1,
                    NULL, 60.f + rand() % 10);
        CreateJoint(BITMAP_JOINT_THUNDER + 1, portal->Object.Position, portal->Object.Position, portal->Object.Angle, 1,
                    NULL, 50.f + rand() % 10);
        CreateJoint(BITMAP_JOINT_THUNDER + 1, portal->Object.Position, portal->Object.Position, portal->Object.Angle, 1,
                    NULL, 50.f + rand() % 10);
        CreateJoint(BITMAP_JOINT_THUNDER + 1, portal->Object.Position, portal->Object.Position, portal->Object.Angle, 1,
                    NULL, 60.f + rand() % 10);
    }
    return portal;
}

namespace
{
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
    }
}
}

BOOL PlayMonsterSoundGlobal(OBJECT* object)
{
    constexpr float kMaximumGlobalSoundDistanceWorld = 500.0f;
    const float deltaX = object->Position[0] - Hero->Object.Position[0];
    const float deltaY = object->Position[1] - Hero->Object.Position[1];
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
    }
    return FALSE;
}

bool IsBackItem(CHARACTER* c, int iType)
{
    int iBowType = gCharacterManager.GetEquipedBowType(c);
    if (iBowType != BOWTYPE_NONE)
    {
        return true;
    }

    if (iType >= MODEL_SWORD && iType < MODEL_SHIELD + MAX_ITEM_INDEX &&
        !(iType >= MODEL_BOOK_OF_SAHAMUTT && iType <= MODEL_STAFF + 29))
    {
        return true;
    }

    return false;
}

namespace
{
bool ShouldBindBackWeapon(CHARACTER* c, OBJECT* o)
{
    bool bBindBack = false;

    if (c->SafeZone)
    {
        bBindBack = true;
    }
    if (o->CurrentAction >= PLAYER_GREETING1 && o->CurrentAction <= PLAYER_SALUTE1)
    {
        bBindBack = true;
    }
    if ((gMapManager.WorldActive == WD_7ATLANSE || gMapManager.InHellas() ||
         gMapManager.WorldActive == WD_67DOPPLEGANGER3) &&
        (o->CurrentAction == PLAYER_WALK_SWIM || o->CurrentAction == PLAYER_RUN_SWIM))
    {
        bBindBack = true;
    }

    if (gMapManager.InBloodCastle() == true)
    {
        bBindBack = false;
        // Note: Removed legacy 'if (IsGMCharacter()) return bBindBack;' early exit
        // so GM characters display wings, pets, and quest items in Blood Castle.
    }
    if (gMapManager.InChaosCastle() == true)
    {
        bBindBack = false;
    }
    return bBindBack;
}

void RenderStowedWeapon(CHARACTER* c, OBJECT* o, int i, int iType, int iLevel, int iOption1, bool bTranslate)
{
    PART_t* w = &c->Wing;

    float fAnimationFrameBackUp = w->AnimationFrame;

    w->LinkBone = 47;

    if (o->CurrentAction == PLAYER_FLY || o->CurrentAction == PLAYER_FLY_CROSSBOW)
    {
        w->PlaySpeed = 1.f;
    }
    else
    {
        w->PlaySpeed = 0.25f;
    }

    PART_t t_Part = *w;

    if (iType >= MODEL_SWORD && iType < MODEL_SHIELD + MAX_ITEM_INDEX)
    {
        t_Part.CurrentAction       = 0;
        t_Part.AnimationFrame      = 0.f;
        t_Part.PlaySpeed           = 0.f;
        t_Part.PriorAction         = 0;
        t_Part.PriorAnimationFrame = 0.f;
    }

    if (iType == MODEL_STINGER_BOW)
    {
        PART_t* pWeapon        = &c->Weapon[1];
        BYTE    byTempLinkBone = pWeapon->LinkBone;
        pWeapon->CurrentAction = 2;
        pWeapon->PlaySpeed     = 0.25f;
        pWeapon->LinkBone      = 47;
        RenderLinkObject(0.f, 0.f, 15.f, c, pWeapon, iType, iLevel, iOption1, true, bTranslate);
        pWeapon->LinkBone = byTempLinkBone;
    }
    else if (g_CMonkSystem.IsSwordformGloves(iType))
        g_CMonkSystem.RenderSwordformGloves(c, iType, i, o->Alpha, bTranslate);
    else
    {
        bool bRightHandItem = false;
        if (i == 0)
            bRightHandItem = true;
        RenderLinkObject(0.f, 0.f, 15.f, c, &t_Part, iType, iLevel, iOption1, true, bTranslate, 0,
                         bRightHandItem);
    }

    w->AnimationFrame = fAnimationFrameBackUp;
}

void RenderStowedWeapons(CHARACTER* c, OBJECT* o, bool bBindBack, bool bTranslate)
{
    bool bBack       = false;

    for (int i = 0; i < 2; ++i)
    {
        int iType    = c->Weapon[i].Type;
        int iLevel   = c->Weapon[i].Level;
        int iOption1 = c->Weapon[i].ExcellentFlags;

        if (iType < 0)
            continue;

        if (o->Kind == KIND_NPC && gMapManager.WorldActive == WD_0LORENCIA && o->Type == MODEL_PLAYER &&
            (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3))
        {
            if (i == 0)
            {
                bBack  = true;
                iType  = MODEL_GOLDEN_CROSSBOW;
                iLevel = 8;
            }
        }

        if (IsBackItem(c, iType) == true)
        {
            bBack = true;
        }

        if (iType == MODEL_BOLT || iType == MODEL_ARROWS)
        {
            bBack = true;
        }
        else
        {
            if (bBindBack == false)
                bBack = false;
        }

        if (bBack && iType != -1)
        {
            RenderStowedWeapon(c, o, i, iType, iLevel, iOption1, bTranslate);
        }

    }
}

void RenderBackQuestItem(CHARACTER* c, OBJECT* o, bool bTranslate)
{
    // Blood Castle Archangel Quest Item Check: Bounded to 1..3 to prevent default iType=0
    // from rendering Models[0] (Blood Castle stone wall map object) on character back.
    if (gMapManager.InBloodCastle() && (c->EtcPart >= 1 && c->EtcPart <= 3))
    {
        PART_t* w = &c->Wing;

        int iType    = 0;
        int iLevel   = 0;
        int iOption1 = 0;

        w->LinkBone = 47;
        if (o->CurrentAction == PLAYER_FLY || o->CurrentAction == PLAYER_FLY_CROSSBOW)
            w->PlaySpeed = 1.f;
        else
            w->PlaySpeed = 0.25f;

        switch (c->EtcPart)
        {
            case 1:
                iType = MODEL_DIVINE_STAFF_OF_ARCHANGEL;
                break;
            case 2:
                iType = MODEL_DIVINE_SWORD_OF_ARCHANGEL;
                break;
            case 3:
                iType = MODEL_DIVINE_CB_OF_ARCHANGEL;
                break;
        }

        if (iType != 0)
        {
            RenderLinkObject(0.f, 0.f, 15.f, c, w, iType, iLevel, iOption1, true, bTranslate);
        }
    }
}

void RenderAvatarWing(CHARACTER* c, OBJECT* o, bool bTranslate)
{
    PART_t* w = &c->Wing;
    if (w->Type != -1)
    {
        w->LinkBone = 47;
        if (o->CurrentAction == PLAYER_FLY || o->CurrentAction == PLAYER_FLY_CROSSBOW)
        {
            if (w->Type == MODEL_WING_OF_STORM)
            {
                w->PlaySpeed = 0.5f;
            }
            else
            {
                w->PlaySpeed = 1.f;
            }
        }
        else
        {
            w->PlaySpeed = 0.25f;
        }

        switch (w->Type)
        {
            case MODEL_CAPE_OF_EMPEROR:
            case MODEL_CAPE_OF_OVERRULE:
                w->LinkBone = 19;
                RenderLinkObject(0.f, 0.f, 15.f, c, w, w->Type, w->Level, w->ExcellentFlags, true, bTranslate);
                break;
            default:
                RenderLinkObject(0.f, 0.f, 15.f, c, w, w->Type, w->Level, w->ExcellentFlags, false, bTranslate);
                break;
        }
    }
}

void RenderBackImp(CHARACTER* c, OBJECT* o, bool bTranslate)
{
    int iType    = c->Helper.Type;
    int iLevel   = c->Helper.Level;
    int iOption1 = 0;
    if (iType == MODEL_IMP)
    {
        PART_t* w    = &c->Helper;
        w->LinkBone  = 34;
        w->PlaySpeed = 0.5f;
        iOption1     = w->ExcellentFlags;
        vec3_t vRelativePos;
        if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER &&
            (c->BodyPart[BODYPART_ARMOR].Type == MODEL_SACRED_ARMOR ||
             c->BodyPart[BODYPART_ARMOR].Type == MODEL_STORM_HARD_ARMOR ||
             c->BodyPart[BODYPART_ARMOR].Type == MODEL_PIERCING_ARMOR ||
             c->BodyPart[BODYPART_ARMOR].Type == MODEL_PHOENIX_SOUL_ARMOR))
        {
            RenderLinkObject(20.f, -5.f, 20.f, c, w, iType, iLevel, iOption1, false, bTranslate);
            Vector(20.f, -5.f, 35.f, vRelativePos);
        }
        else
        {
            RenderLinkObject(20.f, 0.f, 0.f, c, w, iType, iLevel, iOption1, false, bTranslate);
            Vector(20.f, 0.f, 15.f, vRelativePos);
        }

        vec3_t vPos;
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], vRelativePos, vPos, true);

        vec3_t vLight;
        float  fLuminosity = (float)(rand() % 30 + 70) * 0.01f;
        Vector(fLuminosity * 0.5f, fLuminosity * 0.f, fLuminosity * 0.f, vLight);
        CreateSprite(BITMAP_LIGHT, vPos, 1.5f, vLight, o);
    }
}

}

bool RenderCharacterBackItem(CHARACTER* c, OBJECT* o, bool bTranslate)
{
    const bool bindOnBack = ShouldBindBackWeapon(c, o);
    if (o->Type != MODEL_PLAYER)
        return bindOnBack;

    RenderStowedWeapons(c, o, bindOnBack, bTranslate);
    RenderBackQuestItem(c, o, bTranslate);

    CreatePartsFactory(c);
    RenderParts(c);

    if (!gMapManager.InChaosCastle())
    {
        RenderAvatarWing(c, o, bTranslate);
        RenderBackImp(c, o, bTranslate);
    }
    return bindOnBack;
}

bool IsPlayer(CHARACTER* c)
{
    return c && c->Object.Kind == KIND_PLAYER;
}

bool IsMonster(CHARACTER* c)
{
    return c && c->Object.Kind == KIND_MONSTER;
}
