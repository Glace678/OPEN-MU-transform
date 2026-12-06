// Select player combat, locomotion and hit reactions without changing action or audio ordering.
// Called synchronously by the character pipeline; traversal and random draws retain their original order.
#include "stdafx.h"
#include "Engine/Object/CharacterPipelineInternal.h"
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
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Scenes/MainScene.h"
#include "Scenes/SceneCore.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/w_MapHeaders.h"
#include <span>
#include <utility>
#include <limits>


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
        if (!(o->Type != MODEL_PLAYER || (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3)))
            return;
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
