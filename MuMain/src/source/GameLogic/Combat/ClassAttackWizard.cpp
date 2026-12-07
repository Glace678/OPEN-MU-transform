// Purpose: Execute Dark Wizard attack and skill routing.
// Entry points: AttackWizard.
// Collaborators: Skill casting gates, selected targets, and combat haptics.
// Invariant: Keep cast validation, packet payloads and haptic submissions ordered.
#include "stdafx.h"
#include "Core/Haptics/ClientCombatFeedback.h"
#include "GameLogic/Combat/ClassAttack.h"
#include "GameLogic/Combat/CombatTarget.h"
#include "GameLogic/Combat/SkillCast.h"
#include "Character/CharacterManager.h"  // gCharacterManager
#include "GameLogic/Buffs/w_Buff.h"      // UnRegisterBuff

// Includes mirror ZzzInterface.cpp, the unit these functions were extracted from.
#include "Core/Platform/Imm.h"
#include "UI/Legacy/UIManager.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/PlayerActionState.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzInterface.h"
#include "Core/Input/ImeInput.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Effects/ZzzEffect.h"
#include "Scenes/SceneCore.h"
#include "Engine/Pathing/ZzzPath.h"
#include "Audio/DSPlaySound.h"
#include "I18N/All.h"
#include "GameLogic/Events/MatchEvent.h"
#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "GameLogic/Quests/CSQuest.h"
#include "GameLogic/Items/CSItemOption.h"
#include "GameLogic/NPCs/npcBreeder.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "Character/CSParts.h"
#include "UI/Legacy/UIMapName.h"  // rozy
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Events/Event.h"
#include "UI/NewUI/NewUISystem.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "UI/Legacy/UIControls.h"
#include "GameLogic/Social/PartyManager.h"
#include "UI/NewUI/Dialogs/NewUICommonMessageBox.h"
#include "GameLogic/Skills/SummonSystem.h"
#include "GameLogic/Skills/SkillManager.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "GameLogic/Combat/DuelMgr.h"
#include "GameLogic/Items/ChangeRingManager.h"
#include "UI/NewUI/HUD/NewUIGensRanking.h"
#include "GameLogic/Social/MonkSystem.h"

extern void          SetPlayerBow(CHARACTER* c);
void                 UnRegisterBuff(eBuffState buff, OBJECT* o);  // free function defined in ZzzCharacter.cpp
extern MovementSkill g_MovementSkill;
extern int           SelectedCharacter, SelectedNpc, SelectedItem, SelectedOperate;
extern int           Attacking;
extern int           TargetX, TargetY, TargetType, TargetNpc;
extern float         TargetAngle;
extern bool          EnableFastInput;
extern int           MouseUpdateTime, MouseUpdateTimeMax;
extern int           g_iFollowCharacter;
extern int           StandTime;
extern BOOL          g_bWhileMovingZone;
extern DWORD         g_dwLatestZoneMoving;

namespace GameLogic::Combat
{
namespace
{
bool CanUseWizardSkill(int skill)
{
    const bool nova = skill == AT_SKILL_NOVA_BEGIN || skill == AT_SKILL_NOVA;
    int mana, skillMana;
    gSkillManager.GetSkillInformation(nova ? AT_SKILL_NOVA : skill, 1, nullptr, &mana, nullptr, &skillMana);
    if (skill == AT_SKILL_NOVA)
        skillMana = 0;

    int energy;
    gSkillManager.GetSkillInformation_Energy(skill, &energy);
    if (energy > CharacterAttribute->Energy + CharacterAttribute->AddEnergy)
        return false;

    if (mana > CharacterAttribute->Mana)
    {
        const int index = g_pMyInventory->FindManaItemIndex();
        if (index != -1)
            SendRequestUse(index, 0);
        return false;
    }

    if (skillMana > CharacterAttribute->SkillMana)
    {
        if (nova)
        {
            MouseRButtonPop = false;
            MouseRButtonPush = false;
            MouseRButton = false;
            MouseRButtonPress = 0;
        }
        return false;
    }

    return gSkillManager.CheckSkillDelay(Hero->CurrentSkill) != false;
}

bool IsWizardTargetSelected()
{
    return SelectedCharacter >= 0 && SelectedCharacter < MAX_CHARACTERS_CLIENT;
}

void ApproachWizardTarget(CHARACTER* actor, OBJECT* object, float distance)
{
    if (!PathFinding2(actor->PositionX, actor->PositionY, TargetX, TargetY, &actor->Path, distance))
        return;

    actor->Movement = true;
    actor->MovementType = MOVEMENT_SKILL;
    SendMove(actor, object);
}

// A failed targeted barrier stops the cast; a successful barrier enters the normal tail.
bool StopAfterSoulBarrier(CHARACTER* actor, OBJECT* object, int skill, float distance)
{
    if (!IsWizardTargetSelected())
    {
        SendRequestMagic(skill, HeroKey);
        SetPlayerMagic(actor);
        return false;
    }

    if (CharactersClient[SelectedCharacter].Object.Kind != KIND_PLAYER)
    {
        Attacking = -1;
        return true;
    }
    if (actor != Hero && !g_pPartyManager->IsPartyMember(SelectedCharacter))
        return true;

    actor->TargetCharacter = SelectedCharacter;
    if (IsWizardTargetSelected())
    {
        ZeroMemory(&g_MovementSkill, sizeof(g_MovementSkill));
        g_MovementSkill.m_bMagic = TRUE;
        g_MovementSkill.m_iSkill = Hero->CurrentSkill;
        g_MovementSkill.m_iTarget = SelectedCharacter;
    }
    if (!CheckTile(actor, object, distance))
    {
        if (IsWizardTargetSelected())
            ApproachWizardTarget(actor, object, distance);
        return true;
    }

    SendRequestMagic(skill, CharactersClient[g_MovementSkill.m_iTarget].Key);
    SetPlayerMagic(actor);
    return false;
}

void CastFenrirStorm(CHARACTER* actor, OBJECT* object, int skill, float distance)
{
    g_MovementSkill.m_iTarget = CheckAttack() ? SelectedCharacter : -1;
    const int x = static_cast<int>(actor->TargetPosition[0] / TERRAIN_SCALE);
    const int y = static_cast<int>(actor->TargetPosition[1] / TERRAIN_SCALE);
    if (!CheckTile(actor, object, distance))
    {
        if (g_MovementSkill.m_iTarget == -1)
            Attacking = -1;
        else if (PathFinding2(actor->PositionX, actor->PositionY, x, y, &actor->Path, distance * 1.2f))
            actor->Movement = true;
        return;
    }

    const BYTE position = CalcTargetPos(object->Position[0], object->Position[1],
                                        actor->TargetPosition[0], actor->TargetPosition[1]);
    if (g_MovementSkill.m_iTarget == -1)
    {
        actor->m_iFenrirSkillTarget = -1;
        return;
    }

    object->Angle[2] = CreateAngle2D(object->Position, actor->TargetPosition);
    gSkillManager.CheckSkillDelay(Hero->CurrentSkill);
    const WORD key = getTargetCharacterKey(actor, g_MovementSkill.m_iTarget);
    actor->m_iFenrirSkillTarget = g_MovementSkill.m_iTarget;
    SendRequestMagicContinue(skill, actor->PositionX, actor->PositionY,
                             static_cast<BYTE>(object->Angle[2] / 360.f * 256.f),
                             0, position, key, &object->m_bySkillSerialNum);
    actor->Movement = 0;
    if (object->Type == MODEL_PLAYER)
        SetAction_Fenrir_Skill(actor, object);
}

void CastNova(CHARACTER* actor, OBJECT* object, int skill)
{
    const bool start = skill == AT_SKILL_NOVA_BEGIN;
    const int target = start ? -1 : getTargetCharacterKey(actor, SelectedCharacter);
    SendRequestMagic(skill, target == -1 ? HeroKey : target);
    SetAttackSpeed();
    SetAction(object, start ? PLAYER_SKILL_HELL_BEGIN : PLAYER_SKILL_HELL_START);
    actor->Movement = 0;
}

void CastWizardGroundAura(CHARACTER* actor, OBJECT* object, int skill)
{
    SendRequestMagicContinue(skill, actor->PositionX, actor->PositionY,
                             static_cast<BYTE>(object->Angle[2] / 360.f * 256.f), 0, 0, 0xffff, 0);
    SetAttackSpeed();
    const bool hell = skill == AT_SKILL_HELL_FIRE || skill == AT_SKILL_HELL_FIRE_STR;
    SetAction(object, hell ? PLAYER_SKILL_HELL : PLAYER_SKILL_INFERNO);
    actor->Movement = 0;
}

bool StopAfterImmediateWizardCast(CHARACTER* actor, OBJECT* object, int skill, float distance)
{
    switch (skill)
    {
        case AT_SKILL_NOVA_BEGIN:
        case AT_SKILL_NOVA:
            CastNova(actor, object, skill);
            return true;
        case AT_SKILL_SOUL_BARRIER:
        case AT_SKILL_SOUL_BARRIER_STR:
        case AT_SKILL_SOUL_BARRIER_PROFICIENCY:
            return StopAfterSoulBarrier(actor, object, skill, distance);
        case AT_SKILL_HELL_FIRE:
        case AT_SKILL_HELL_FIRE_STR:
        case AT_SKILL_INFERNO:
        case AT_SKILL_INFERNO_STR:
        case AT_SKILL_INFERNO_STR_MG:
            CastWizardGroundAura(actor, object, skill);
            return true;
        case AT_SKILL_PLASMA_STORM_FENRIR:
            CastFenrirStorm(actor, object, skill, distance);
            return true;
        case AT_SKILL_BLOCKING:
        case AT_SKILL_FALLING_SLASH:
        case AT_SKILL_FALLING_SLASH_STR:
        case AT_SKILL_LUNGE:
        case AT_SKILL_LUNGE_STR:
        case AT_SKILL_UPPERCUT:
        case AT_SKILL_CYCLONE:
        case AT_SKILL_CYCLONE_STR:
        case AT_SKILL_CYCLONE_STR_MG:
        case AT_SKILL_SLASH:
        case AT_SKILL_SLASH_STR:
        case AT_SKILL_IMPALE:
            return true;
        case AT_SKILL_EXPANSION_OF_WIZARDRY:
        case AT_SKILL_EXPANSION_OF_WIZARDRY_STR:
        case AT_SKILL_EXPANSION_OF_WIZARDRY_MASTERY:
            if (g_isCharacterBuff(&Hero->Object, eBuff_SwellOfMagicPower) == false)
            {
                SendRequestMagic(skill, HeroKey);
                actor->Movement = 0;
            }
            return false;
        default:
            return false;
    }
}

bool CanCastWizardOutOfRange(int skill)
{
    switch (skill)
    {
        case AT_SKILL_STUN:
        case AT_SKILL_REMOVAL_STUN:
        case AT_SKILL_MANA:
        case AT_SKILL_INVISIBLE:
        case AT_SKILL_REMOVAL_INVISIBLE:
        case AT_SKILL_PLASMA_STORM_FENRIR:
        case AT_SKILL_ALICE_BERSERKER:
        case AT_SKILL_ALICE_BERSERKER_STR:
        case AT_SKILL_ALICE_WEAKNESS:
        case AT_SKILL_ALICE_ENERVATION:
            return true;
        default:
            return false;
    }
}

bool PrepareWizardCastMovement(CHARACTER* actor, OBJECT* object, int skill, float distance)
{
    if (SelectedCharacter != -1)
    {
        ZeroMemory(&g_MovementSkill, sizeof(g_MovementSkill));
        g_MovementSkill.m_bMagic = TRUE;
        g_MovementSkill.m_iSkill = Hero->CurrentSkill;
        g_MovementSkill.m_iTarget = CheckAttack() ? SelectedCharacter : -1;
    }

    if (CheckTile(actor, object, distance))
        return true;

    if (SelectedCharacter != -1 && CheckAttack())
        ApproachWizardTarget(actor, object, distance);

    return CanCastWizardOutOfRange(skill);
}

void CastWizardTargetedWeather(CHARACTER* actor, OBJECT* object, int skill, bool targetCanBeActor)
{
    WORD key = 0xffff;
    if (targetCanBeActor && g_MovementSkill.m_iTarget != -1)
        key = getTargetCharacterKey(actor, g_MovementSkill.m_iTarget);

    SendRequestMagicContinue(skill, static_cast<BYTE>(actor->TargetPosition[0] / TERRAIN_SCALE),
                             static_cast<BYTE>(actor->TargetPosition[1] / TERRAIN_SCALE),
                             static_cast<BYTE>(object->Angle[2] / 360.f * 256.f), 0, 0, key, 0);
    SetPlayerMagic(actor);
    if (targetCanBeActor)
        actor->Movement = 0;
}

bool TryCastWizardVisibleSkill(CHARACTER* actor, OBJECT* object, int skill, bool targetAcquired)
{
    if (!CheckWall(actor->PositionX, actor->PositionY, TargetX, TargetY))
        return false;

    if (SelectedCharacter != -1 && CheckAttack())
        UseSkillWizard(actor, object);
    if (!targetAcquired)
        return false;

    object->Angle[2] = CreateAngle2D(object->Position, actor->TargetPosition);
    switch (skill)
    {
        case AT_SKILL_STORM:
        case AT_SKILL_EVIL_SPIRIT:
        case AT_SKILL_EVIL_SPIRIT_STR:
        case AT_SKILL_EVIL_SPIRIT_STR_MG:
            SendRequestMagicContinue(skill, actor->PositionX, actor->PositionY,
                                     static_cast<BYTE>(object->Angle[2] / 360.f * 256.f), 0, 0, 0xffff,
                                     &object->m_bySkillSerialNum);
            SetPlayerMagic(actor);
            return true;
        case AT_SKILL_FLASH:
            SendRequestMagicContinue(skill, actor->PositionX, actor->PositionY,
                                     static_cast<BYTE>(object->Angle[2] / 360.f * 256.f), 0, 0, 0xffff, 0);
            SetAttackSpeed();
            SetAction(object, PLAYER_SKILL_FLASH);
            actor->Movement = 0;
            StandTime = 0;
            return true;
        case AT_SKILL_FLAME:
        case AT_SKILL_FLAME_STR:
        case AT_SKILL_FLAME_STR_MG:
            CastWizardTargetedWeather(actor, object, skill, false);
            return true;
        case AT_SKILL_DECAY:
        case AT_SKILL_DECAY_STR:
        case AT_SKILL_ICE_STORM:
            CastWizardTargetedWeather(actor, object, skill, true);
            return true;
        default:
            return false;
    }
}

bool HasTeleportablePose(const OBJECT& object)
{
    const auto blockedAction = object.Type == MODEL_PLAYER ? int{PLAYER_SKILL_TELEPORT} : int{MONSTER01_SHOCK};
    return object.CurrentAction != blockedAction &&
        object.Teleport != TELEPORT_BEGIN && object.Teleport != TELEPORT && object.Alpha >= 0.7f;
}

bool IsAllyTeleportTile()
{
    if (TargetX < 0 || TargetX >= TERRAIN_SIZE || TargetY < 0 || TargetY >= TERRAIN_SIZE)
        return false;

    int wall = TerrainWall[TERRAIN_INDEX(TargetX, TargetY)];
    if ((wall & TW_ACTION) == TW_ACTION)
        wall -= TW_ACTION;
    if (gMapManager.WorldActive == WD_30BATTLECASTLE)
    {
        const int x = Hero->PositionX;
        const int y = Hero->PositionY;
        if (x >= 150 && x <= 200 && y >= 180 && y <= 230)
            wall = 0;
    }
    return wall == 0;
}

bool FindAllyTeleportTile(const CHARACTER& actor)
{
    const int x = static_cast<int>(actor.Object.Position[0] / TERRAIN_SCALE);
    const int y = static_cast<int>(actor.Object.Position[1] / TERRAIN_SCALE);
    for (int rejected = 0; rejected <= 10;)
    {
        const int offsetX = rand() % 3;
        const int offsetY = rand() % 3;
        if (offsetX == 1 && offsetY == 1)
            continue;

        TargetX = (x - 1) + offsetX;
        TargetY = (y - 1) + offsetY;
        if (IsAllyTeleportTile())
            return true;
        ++rejected;
    }
    return false;
}

void CastTeleportAlly(const CHARACTER& actor)
{
    if (gMapManager.IsCursedTemple() && !g_pMyInventory->IsItem(ITEM_POTION + 64, true))
        return;
    if (!IsWizardTargetSelected() || !g_pPartyManager->IsPartyMember(SelectedCharacter) ||
        SEASON3B::CNewUIInventoryCtrl::GetPickedItem())
        return;

    CHARACTER& target = CharactersClient[SelectedCharacter];
    OBJECT& object = target.Object;
    if (!HasTeleportablePose(object) || !FindAllyTeleportTile(actor))
        return;

    object.Angle[2] = CreateAngle2D(object.Position, target.TargetPosition);
    SocketClient->ToGameServer()->SendTeleportTarget(target.Key, TargetX, TargetY);
    SetPlayerTeleport(&target);
}

bool CastNovaBeforeTeleport(CHARACTER* actor)
{
    const WORD priorSkill = g_pSkillList->GetHeroPriorSkill();
    if (actor != Hero || priorSkill != AT_SKILL_NOVA)
        return false;

    g_pSkillList->SetHeroPriorSkill(AT_SKILL_TELEPORT);
    SendRequestMagic(priorSkill, HeroKey);
    SetAttackSpeed();
    SetAction(&Hero->Object, PLAYER_SKILL_HELL_BEGIN);
    Hero->Movement = 0;
    return true;
}

bool IsSelfTeleportTile()
{
    int wall = TerrainWall[TERRAIN_INDEX_REPEAT(TargetX, TargetY)];
    if ((wall & TW_ACTION) == TW_ACTION)
        wall -= TW_ACTION;
    if ((wall & TW_HEIGHT) == TW_HEIGHT)
        wall -= TW_HEIGHT;
    return wall == 0;
}

void CastTeleportSelf(CHARACTER* actor, OBJECT* object)
{
    if (SEASON3B::CNewUIInventoryCtrl::GetPickedItem() || g_isCharacterBuff(object, eDeBuff_Stun) ||
        g_isCharacterBuff(object, eDeBuff_Sleep))
        return;

    if (CastNovaBeforeTeleport(actor) || !HasTeleportablePose(*object) || !IsSelfTeleportTile())
        return;

    object->Angle[2] = CreateAngle2D(object->Position, actor->TargetPosition);
    if (g_bWhileMovingZone || GetTickCount() - g_dwLatestZoneMoving < 3000)
        return;

    if (actor == Hero)
        Core::Haptics::Combat::OnTeleportSubmitted(TargetX, TargetY);
    SocketClient->ToGameServer()->SendEnterGateRequest(0, TargetX, TargetY);
    if (g_isCharacterBuff(object, eDeBuff_Stun))
        UnRegisterBuff(eDeBuff_Stun, object);
    if (g_isCharacterBuff(object, eDeBuff_Sleep))
        UnRegisterBuff(eDeBuff_Sleep, object);
    SetPlayerTeleport(actor);
}

bool TryCastWizardTeleport(CHARACTER* actor, OBJECT* object, int skill)
{
    if (skill == AT_SKILL_TELEPORT_ALLY)
    {
        CastTeleportAlly(*actor);
        return true;
    }
    if (skill == AT_SKILL_TELEPORT)
    {
        CastTeleportSelf(actor, object);
        return true;
    }
    return false;
}

void SetSummonTargetTile(int index)
{
    const auto& position = CharactersClient[index].Object.Position;
    TargetX = static_cast<int>(position[0] / TERRAIN_SCALE);
    TargetY = static_cast<int>(position[1] / TERRAIN_SCALE);
}

void CastOrApproachSummonTarget(CHARACTER* actor, OBJECT* object, float distance)
{
    if (CheckTile(actor, object, distance) && actor->SafeZone == false)
    {
        if (CheckWall(actor->PositionX, actor->PositionY, TargetX, TargetY))
            UseSkillSummon(actor, object);
    }
    else if (PathFinding2(actor->PositionX, actor->PositionY, TargetX, TargetY, &actor->Path, distance))
        actor->Movement = true;
}

int SummonerMountedBuffAction(const CHARACTER& actor)
{
    switch (actor.Helper.Type)
    {
        case MODEL_HORN_OF_UNIRIA:
            return PLAYER_SKILL_SLEEP_UNI;
        case MODEL_HORN_OF_DINORANT:
            return PLAYER_SKILL_SLEEP_DINO;
        case MODEL_HORN_OF_FENRIR:
            return PLAYER_SKILL_SLEEP_FENRIR;
        default:
            return PLAYER_SKILL_SLEEP;
    }
}

void CastSummonerThorns(CHARACTER* actor, OBJECT* object, int skill, float distance)
{
    if (!IsWizardTargetSelected() || CharactersClient[SelectedCharacter].Object.Kind != KIND_PLAYER)
    {
        LetHeroStop();
        SetAction(object, SummonerMountedBuffAction(*actor));
        SendRequestMagic(skill, HeroKey);
        return;
    }
    if (CharactersClient[SelectedCharacter].Dead != 0)
        return;

    g_MovementSkill.m_iTarget = SelectedCharacter;
    SetSummonTargetTile(g_MovementSkill.m_iTarget);
    CastOrApproachSummonTarget(actor, object, distance);
}

void CastSummonerLightningShock(CHARACTER* actor, OBJECT* object, int skill, float distance)
{
    object->Angle[2] = CreateAngle2D(object->Position, actor->TargetPosition);
    if (!CheckTile(actor, object, distance))
        return;

    BYTE pathX = actor->PositionX;
    BYTE pathY = actor->PositionY;
    SendCharacterMove(actor->Key, object->Angle[2], 1, &pathX, &pathY, TargetX, TargetY);
    const BYTE destination = GetDestValue(actor->PositionX, actor->PositionY, TargetX, TargetY);
    const BYTE angle = static_cast<BYTE>(((object->Angle[2] + 180.f) / 360.f) * 255.f);
    WORD key = 0xffff;
    if (g_MovementSkill.m_iTarget != -1)
        key = getTargetCharacterKey(actor, g_MovementSkill.m_iTarget);

    SendRequestMagicContinue(skill, actor->PositionX, actor->PositionY, (object->Angle[2] / 360.f) * 255,
                             destination, angle, key, 0);
    SetAttackSpeed();
    SetAction(object, PLAYER_SKILL_LIGHTNING_SHOCK);
    actor->Movement = 0;
}

bool CanCastSummonerControl()
{
    if (!IsWizardTargetSelected() || CharactersClient[SelectedCharacter].Object.Kind != KIND_PLAYER)
        return true;
    return gMapManager.InChaosCastle() == true || gMapManager.IsCursedTemple() == true ||
        (gMapManager.InBattleCastle() == true && battleCastle::IsBattleCastleStart() == true) ||
        g_DuelMgr.IsDuelEnabled();
}

void CastSummonerTargetedSkill(CHARACTER* actor, OBJECT* object, float distance)
{
    if (!IsWizardTargetSelected() || CharactersClient[SelectedCharacter].Dead != 0)
        return;

    SetSummonTargetTile(SelectedCharacter);
    if (CheckAttack() == true)
        CastOrApproachSummonTarget(actor, object, distance);
}

// Returns false only when the original cast exits before reporting SkillSuccess.
bool DispatchSummoner(CHARACTER* actor, OBJECT* object, int skill, float distance)
{
    if (g_SummonSystem.SendRequestSummonSkill(skill, actor, object) == TRUE)
        return false;
    int energy;
    gSkillManager.GetSkillInformation_Energy(skill, &energy);
    if (energy > CharacterAttribute->Energy + CharacterAttribute->AddEnergy)
        return false;

    g_MovementSkill.m_bMagic = TRUE;
    g_MovementSkill.m_iSkill = Hero->CurrentSkill;
    g_MovementSkill.m_iTarget = CheckAttack() ? SelectedCharacter : -1;
    switch (skill)
    {
        case AT_SKILL_ALICE_THORNS:
            CastSummonerThorns(actor, object, skill, distance);
            break;
        case AT_SKILL_ALICE_BERSERKER:
        case AT_SKILL_ALICE_BERSERKER_STR:
        case AT_SKILL_ALICE_WEAKNESS:
        case AT_SKILL_ALICE_ENERVATION:
            UseSkillSummon(actor, object);
            break;
        case AT_SKILL_LIGHTNING_SHOCK:
        case AT_SKILL_LIGHTNING_SHOCK_STR:
            CastSummonerLightningShock(actor, object, skill, distance);
            break;
        case AT_SKILL_ALICE_DRAINLIFE:
        case AT_SKILL_ALICE_DRAINLIFE_STR:
        case AT_SKILL_ALICE_LIGHTNINGORB:
        case AT_SKILL_ALICE_CHAINLIGHTNING:
        case AT_SKILL_ALICE_CHAINLIGHTNING_STR:
            actor->TargetCharacter = SelectedCharacter;
            CastSummonerTargetedSkill(actor, object, distance);
            break;
        case AT_SKILL_ALICE_SLEEP:
        case AT_SKILL_ALICE_SLEEP_STR:
        case AT_SKILL_ALICE_BLIND:
            if (CanCastSummonerControl())
                CastSummonerTargetedSkill(actor, object, distance);
            break;
        default:
            break;
    }
    return true;
}
}

void AttackWizard(CHARACTER* actor, int skill, float distance)
{
    OBJECT* object = &actor->Object;
    const int classIndex = gCharacterManager.GetBaseClass(actor->Class);
    if (!CanUseWizardSkill(skill))
        return;

    const bool targetAcquired = CheckTarget(actor);
    if (StopAfterImmediateWizardCast(actor, object, skill, distance))
        return;
    if (!PrepareWizardCastMovement(actor, object, skill, distance))
        return;
    if (TryCastWizardVisibleSkill(actor, object, skill, targetAcquired))
        return;

    if (classIndex == CLASS_WIZARD && targetAcquired && TryCastWizardTeleport(actor, object, skill))
        return;
    if (classIndex == CLASS_SUMMONER && targetAcquired && !DispatchSummoner(actor, object, skill, distance))
        return;

    actor->SkillSuccess = true;
}
}
