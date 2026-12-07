// Purpose: Handle Rage Fighter attacks and cast eligibility.
// Entry points: UseSkillRagefighter and AttackRagefighter.
// Collaborators: CombatTarget and SkillExecution.
// Invariant: Keep original casts, target validation, and haptic markers.
#include "stdafx.h"
#include "Core/Haptics/ClientCombatFeedback.h"
#include "GameLogic/Combat/SkillCast.h"
#include "Character/CharacterManager.h"   // gCharacterManager
#include "GameLogic/Social/MonkSystem.h"  // g_CMonkSystem

// Includes mirror ZzzInterface.cpp, the unit these were extracted from.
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
#include "GameLogic/Combat/ClassAttack.h"
#include "GameLogic/Combat/CombatTarget.h"
#include "GameLogic/Combat/SkillExecution.h"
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

// File-scope state still owned by ZzzInterface.cpp (no shared header yet).
extern void          SetPlayerBow(CHARACTER* c);
extern MovementSkill g_MovementSkill;
extern int           SelectedCharacter, SelectedNpc, SelectedItem, SelectedOperate;
extern int           Attacking, ActionTarget;
extern int           TargetX, TargetY, TargetType, TargetNpc;
extern float         TargetAngle;
extern bool          EnableFastInput;
extern int           MouseUpdateTime, MouseUpdateTimeMax;
extern int           g_iFollowCharacter;
extern int           StandTime;

namespace GameLogic::Combat
{
namespace
{
bool IsRageTargetIndex(int index)
{
    return index >= 0 && index < MAX_CHARACTERS_CLIENT;
}

WORD RageTargetKey(WORD fallback = 0)
{
    const int target = g_MovementSkill.m_iTarget;
    return IsRageTargetIndex(target) ? CharactersClient[target].Key : fallback;
}

void AdvanceRageEffect(OBJECT* object, int skill, GameLogic::Entity::SlotLease target = {})
{
    object->m_sTargetIndex = g_MovementSkill.m_iTarget;
    g_CMonkSystem.RageCreateEffectWithTarget(object, skill, target);
}

bool UsesAdjacentStrikeTile(int skill)
{
    if (gMapManager.InBloodCastle() || skill == AT_SKILL_OCCUPY)
        return true;

    const int target = g_MovementSkill.m_iTarget;
    if (!IsRageTargetIndex(target))
        return false;

    switch (CharactersClient[target].MonsterIndex)
    {
        case MONSTER_CASTLE_GATE1:
        case MONSTER_GUARDIAN_STATUE:
        case MONSTER_LIFE_STONE:
        case MONSTER_CANON_TOWER:
            return true;
        default:
            return false;
    }
}

void OffsetRageStrikeTile(BYTE& x, BYTE& y, float facing)
{
    constexpr int dx[] = {0, -1, -1, -1, 0, 1, 1, 1};
    constexpr int dy[] = {1, 1, 0, -1, -1, -1, 0, 1};
    const int sector = abs(static_cast<int>(facing / 45.f));
    if (sector < 8)
    {
        x += dx[sector];
        y += dy[sector];
    }
}

void SendRageStrikeMovement(CHARACTER* actor, OBJECT* object, int skill)
{
    BYTE tileX = static_cast<BYTE>(actor->TargetPosition[0] / TERRAIN_SCALE);
    BYTE tileY = static_cast<BYTE>(actor->TargetPosition[1] / TERRAIN_SCALE);
    if (UsesAdjacentStrikeTile(skill))
        OffsetRageStrikeTile(tileX, tileY, object->Angle[2]);

    [[maybe_unused]] const int tile = TERRAIN_INDEX(tileX, tileY);
    vec3_t delta;
    Vector(0.f, 0.f, 0.f, delta);
    VectorSubtract(actor->TargetPosition, actor->Object.Position, delta);
    VectorNormalize(delta);
    VectorScale(delta, TERRAIN_SCALE, delta);
    VectorSubtract(actor->TargetPosition, delta, delta);
    [[maybe_unused]] const BYTE x = static_cast<BYTE>(delta[0] / TERRAIN_SCALE);
    [[maybe_unused]] const BYTE y = static_cast<BYTE>(delta[1] / TERRAIN_SCALE);
#ifdef SEND_POSITION_TO_SERVER
    if ((TerrainWall[tile] & TW_NOMOVE) != TW_NOMOVE && (TerrainWall[tile] & TW_NOGROUND) != TW_NOGROUND)
        SocketClient->ToGameServer()->SendInstantMoveRequest(x, y);
#endif
}

void CastRageLunge(CHARACTER* actor, OBJECT* object, int skill)
{
    WORD key = 0;
    const int target = g_MovementSkill.m_iTarget;
    const auto targetLease = GameLogic::Pets::CaptureCharacter(target);
    if (IsRageTargetIndex(target))
    {
        key = CharactersClient[target].Key;
        VectorCopy(CharactersClient[target].Object.Position, actor->TargetPosition);
        object->Angle[2] = CreateAngle2D(object->Position, actor->TargetPosition);
    }
    SendRequestMagic(skill, key);
    SendRageStrikeMovement(actor, object, skill);
    AdvanceRageEffect(object, skill, targetLease);
}

void SubmitRageStrike(CHARACTER* actor, int skill, WORD key)
{
    if (actor == Hero)
        Core::Haptics::Combat::OnSkillSubmitted(skill, key, false);
    SocketClient->ToGameServer()->SendRageAttackRequest(skill, key);
}

void CastRageDarkside(CHARACTER* actor, OBJECT* object, int skill)
{
    const WORD key = RageTargetKey();
    SocketClient->ToGameServer()->SendRageAttackRangeRequest(skill, key);
    SubmitRageStrike(actor, skill, key);
    AdvanceRageEffect(object, skill);
}

void CastRageDragonRoar(CHARACTER* actor, OBJECT* object, int skill)
{
    const BYTE angle = static_cast<BYTE>(((object->Angle[2] + 180.f) / 360.f) * 255.f);
    const WORD key = RageTargetKey(0xffff);
    const BYTE destination = GetDestValue(actor->PositionX, actor->PositionY, TargetX, TargetY);
    SendRequestMagicContinue(skill, actor->PositionX, actor->PositionY, (object->Angle[2] / 360.f) * 255,
                             destination, angle, key, 0);
    AdvanceRageEffect(object, skill);
}

void CastRagePartyBuff(OBJECT* object, int skill)
{
    SendRequestMagic(skill, HeroKey);
    // One random choice per cast, not a frame-rate-normalized per-frame chance.
    if (rand() % 2 == 0)
    {
        SetAction(object, PLAYER_SKILL_ATT_UP_OURFORCES);
        PlayBuffer(SOUND_RAGESKILL_BUFF_1);
    }
    else
    {
        SetAction(object, PLAYER_SKILL_HP_UP_OURFORCES);
        PlayBuffer(SOUND_RAGESKILL_BUFF_2);
    }
    g_CMonkSystem.RageCreateEffect(object, skill);
}

void CastRageFenrirStorm(CHARACTER* actor, OBJECT* object, int skill)
{
    object->Angle[2] = CreateAngle2D(object->Position, actor->TargetPosition);
    gSkillManager.CheckSkillDelay(Hero->CurrentSkill);

    const BYTE position = CalcTargetPos(object->Position[0], object->Position[1],
                                        actor->TargetPosition[0], actor->TargetPosition[1]);
    WORD key = 0xffff;
    if (IsRageTargetIndex(g_MovementSkill.m_iTarget))
        key = getTargetCharacterKey(actor, g_MovementSkill.m_iTarget);

    actor->m_iFenrirSkillTarget = g_MovementSkill.m_iTarget;
    SendRequestMagicContinue(skill, actor->PositionX, actor->PositionY,
                             static_cast<BYTE>(object->Angle[2] / 360.f * 256.f),
                             0, position, key, &object->m_bySkillSerialNum);
    actor->Movement = 0;
    if (object->Type == MODEL_PLAYER)
        SetAction_Fenrir_Skill(actor, object);
}

void CastRageCombination(CHARACTER* actor, OBJECT* object, int skill, float secondFrame, bool showEffect)
{
    const int targetIndex = g_MovementSkill.m_iTarget;
    const auto effectTarget = GameLogic::Pets::CaptureCharacter(targetIndex);
    const auto combo = GameLogic::Social::RageComboTarget::Capture(actor, targetIndex, skill);
    SubmitRageStrike(actor, skill, RageTargetKey());
    g_CMonkSystem.BeginTargetedConsecutiveState(combo, 3.0f, secondFrame);
    if (showEffect)
        AdvanceRageEffect(object, skill, effectTarget);
}

void DispatchRageSkill(CHARACTER* actor, OBJECT* object, int skill)
{
    switch (skill)
    {
        case AT_SKILL_KILLING_BLOW:
        case AT_SKILL_KILLING_BLOW_STR:
        case AT_SKILL_KILLING_BLOW_MASTERY:
        case AT_SKILL_OCCUPY:
            CastRageLunge(actor, object, skill);
            break;
        case AT_SKILL_BEAST_UPPERCUT:
        case AT_SKILL_BEAST_UPPERCUT_STR:
        case AT_SKILL_BEAST_UPPERCUT_MASTERY:
            CastRageCombination(actor, object, skill, 7.0f, false);
            break;
        case AT_SKILL_CHAIN_DRIVE:
        case AT_SKILL_CHAIN_DRIVE_STR:
            CastRageCombination(actor, object, skill, 12.0f, true);
            break;
        case AT_SKILL_DRAGON_KICK:
            CastRageCombination(actor, object, skill, 0.0f, true);
            break;
        case AT_SKILL_DARKSIDE:
        case AT_SKILL_DARKSIDE_STR:
            CastRageDarkside(actor, object, skill);
            break;
        case AT_SKILL_DRAGON_ROAR:
        case AT_SKILL_DRAGON_ROAR_STR:
            CastRageDragonRoar(actor, object, skill);
            break;
        case AT_SKILL_ATT_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES_STR:
        case AT_SKILL_DEF_UP_OURFORCES:
        case AT_SKILL_DEF_UP_OURFORCES_STR:
        case AT_SKILL_DEF_UP_OURFORCES_MASTERY:
            CastRagePartyBuff(object, skill);
            break;
        case AT_SKILL_PLASMA_STORM_FENRIR:
            CastRageFenrirStorm(actor, object, skill);
            break;
        default:
            break;
    }
}

bool CanStartRageSkill(int skill, int helper)
{
    const ITEM& left = CharacterMachine->Equipment[EQUIPMENT_RING_LEFT];
    const ITEM& right = CharacterMachine->Equipment[EQUIPMENT_RING_RIGHT];
    return !g_CMonkSystem.IsChangeringNotUseSkill(left.Type, right.Type, left.Level, right.Level) &&
        !g_CMonkSystem.IsRideNotUseSkill(skill, helper) &&
        g_CMonkSystem.IsSwordformGlovesUseSkill(skill);
}

bool HasRageSkillResources(int skill, float distance)
{
    int mana, skillMana;
    gSkillManager.GetSkillInformation(skill, 1, nullptr, &mana, nullptr, &skillMana);
    g_ConsoleDebug->Write(MCD_RECEIVE, L"AttackRagefighter ID : %d, Dis : %.2f | %d %d / %d | %d", skill, distance,
                          mana, skillMana, CharacterAttribute->Mana,
                          gSkillManager.CheckSkillDelay(Hero->CurrentSkill));

    if (CharacterAttribute->Mana < mana)
    {
        const int index = g_pMyInventory->FindManaItemIndex();
        if (index != -1)
            SendRequestUse(index, 0);
        return false;
    }
    return !(skillMana > CharacterAttribute->SkillMana);
}

void ApproachRageTarget(CHARACTER* actor, OBJECT* object, int skill, bool checkAttack)
{
    if (!IsRageTargetIndex(SelectedCharacter) || CharactersClient[SelectedCharacter].Dead != 0)
        return;

    actor->TargetCharacter = SelectedCharacter;
    TargetX = static_cast<int>(CharactersClient[SelectedCharacter].Object.Position[0] / TERRAIN_SCALE);
    TargetY = static_cast<int>(CharactersClient[SelectedCharacter].Object.Position[1] / TERRAIN_SCALE);
    if (!checkAttack)
        return;

    const float distance = gSkillManager.GetSkillDistance(skill, actor) * 1.2f;
    if (CheckTile(actor, object, distance) && actor->SafeZone == false)
    {
        const bool visible = CheckWall(actor->PositionX, actor->PositionY, TargetX, TargetY);
        g_ConsoleDebug->Write(MCD_SEND, L"check wall %d", visible);
        if (visible)
            UseSkillRagefighter(actor, object);
        return;
    }

    if (!PathFinding2(actor->PositionX, actor->PositionY, TargetX, TargetY, &actor->Path, distance))
        return;
    actor->Movement = true;
    actor->MovementType = MOVEMENT_SKILL;
    SendMove(actor, object);
}

void ApproachRageFenrirTarget(CHARACTER* actor, OBJECT* object, float distance)
{
    if (gMapManager.InChaosCastle())
        return;

    const int x = static_cast<int>(actor->TargetPosition[0] / TERRAIN_SCALE);
    const int y = static_cast<int>(actor->TargetPosition[1] / TERRAIN_SCALE);
    if (CheckTile(actor, object, distance))
    {
        if (g_MovementSkill.m_iTarget != -1)
            UseSkillRagefighter(actor, object);
        else
            actor->m_iFenrirSkillTarget = -1;
        return;
    }

    if (g_MovementSkill.m_iTarget == -1)
        Attacking = -1;
    else if (PathFinding2(actor->PositionX, actor->PositionY, x, y, &actor->Path, distance * 1.2f))
        actor->Movement = true;
}

void RouteRageAttack(CHARACTER* actor, OBJECT* object, int skill, float distance, bool checkAttack)
{
    switch (skill)
    {
        case AT_SKILL_KILLING_BLOW:
        case AT_SKILL_KILLING_BLOW_STR:
        case AT_SKILL_KILLING_BLOW_MASTERY:
        case AT_SKILL_BEAST_UPPERCUT:
        case AT_SKILL_BEAST_UPPERCUT_STR:
        case AT_SKILL_BEAST_UPPERCUT_MASTERY:
        case AT_SKILL_CHAIN_DRIVE:
        case AT_SKILL_CHAIN_DRIVE_STR:
        case AT_SKILL_DRAGON_KICK:
        case AT_SKILL_DRAGON_ROAR:
        case AT_SKILL_DRAGON_ROAR_STR:
        case AT_SKILL_OCCUPY:
        case AT_SKILL_PHOENIX_SHOT:
            ApproachRageTarget(actor, object, skill, checkAttack);
            break;
        case AT_SKILL_DARKSIDE:
        case AT_SKILL_DARKSIDE_STR:
        case AT_SKILL_ATT_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES_STR:
        case AT_SKILL_DEF_UP_OURFORCES:
        case AT_SKILL_DEF_UP_OURFORCES_STR:
        case AT_SKILL_DEF_UP_OURFORCES_MASTERY:
            UseSkillRagefighter(actor, object);
            break;
        case AT_SKILL_PLASMA_STORM_FENRIR:
            ApproachRageFenrirTarget(actor, object, distance);
            break;
        default:
            break;
    }
}
}

void UseSkillRagefighter(CHARACTER* actor, OBJECT* object)
{
    const int skill =
        g_MovementSkill.m_bMagic ? CharacterAttribute->Skill[g_MovementSkill.m_iSkill] : g_MovementSkill.m_iSkill;
    if (!CanStartRageSkill(skill, actor->Helper.Type))
        return;

    LetHeroStop();
    actor->Movement = false;
    if (object->Type == MODEL_PLAYER)
    {
        g_CMonkSystem.SetRageSkillAni(skill, object);
        SetAttackSpeed();
    }

    DispatchRageSkill(actor, object, skill);
    actor->SkillSuccess = true;
}

void AttackRagefighter(CHARACTER* actor, int skill, float distance)
{
    OBJECT* object = &actor->Object;
    if (!HasRageSkillResources(skill, distance))
        return;

    const bool success = CheckTarget(actor);
    const bool checkAttack = CheckAttack();
    g_MovementSkill.m_bMagic = TRUE;
    g_MovementSkill.m_iSkill = Hero->CurrentSkill;
    g_MovementSkill.m_iTarget = checkAttack ? SelectedCharacter : -1;

    const int selectedDead = IsRageTargetIndex(SelectedCharacter)
        ? static_cast<int>(CharactersClient[SelectedCharacter].Dead) : -1;
    g_ConsoleDebug->Write(MCD_SEND, L"AttackRagefighter ID : %d, Success : %d, SelectedCharacter: %d %d | %d", skill,
                          success, SelectedCharacter, selectedDead, checkAttack);

    if (success)
        RouteRageAttack(actor, object, skill, distance, checkAttack);

    actor->SkillSuccess = true;
}
}
