// Purpose: Handle the warrior cast path.
// Entry points: SkillWarrior and UseSkillWarrior.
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
bool CastWarriorSkill(CHARACTER* c, OBJECT* o, ITEM* p, ActionSkillType iSkill)
{
    if (c == NULL)
        return false;
    if (o == NULL)
        return false;
    //if (p == NULL)	return false;
    bool Success = false;

    if (SelectedCharacter < 0 || SelectedCharacter >= MAX_CHARACTERS_CLIENT)
    {
        return false;
    }

    TargetX = (int)(CharactersClient[SelectedCharacter].Object.Position[0] / TERRAIN_SCALE);
    TargetY = (int)(CharactersClient[SelectedCharacter].Object.Position[1] / TERRAIN_SCALE);

    g_MovementSkill.m_bMagic  = FALSE;
    g_MovementSkill.m_iSkill  = iSkill;
    g_MovementSkill.m_iTarget = SelectedCharacter;
    float Distance            = gSkillManager.GetSkillDistance(iSkill, c) * 1.2f;

    if ((gMapManager.InBloodCastle() == true) &&
        ((iSkill >= AT_SKILL_FALLING_SLASH && iSkill <= AT_SKILL_SLASH) || iSkill == AT_SKILL_FALLING_SLASH_STR ||
         iSkill == AT_SKILL_LUNGE_STR || iSkill == AT_SKILL_CYCLONE_STR || iSkill == AT_SKILL_CYCLONE_STR_MG ||
         iSkill == AT_SKILL_SLASH_STR))
    {
        Distance = 1.8f;
    }

    if (CheckTile(c, o, Distance))
    {
        UseSkillWarrior(c, o);
        Success = true;
    }
    else if (PathFinding2(c->PositionX, c->PositionY, TargetX, TargetY, &c->Path, Distance))
    {
        c->Movement     = true;
        c->MovementType = MOVEMENT_SKILL;
        SendMove(c, o);
    }

    return (Success);
}

namespace
{
bool CanStartWarriorSkill(const OBJECT& object)
{
    const int action = object.CurrentAction;
    if (object.Type == MODEL_PLAYER)
    {
        return action != PLAYER_DEFENSE1 &&
            !(action >= PLAYER_ATTACK_SKILL_SWORD1 && action <= PLAYER_ATTACK_SKILL_SWORD4) &&
            action != PLAYER_ATTACK_TWO_HAND_SWORD_TWO;
    }
    return !(action >= MONSTER01_ATTACK1 && action <= MONSTER01_ATTACK2);
}

bool IsWarriorWheelSkill(ActionSkillType skill)
{
    return skill == AT_SKILL_TWISTING_SLASH || skill == AT_SKILL_TWISTING_SLASH_STR ||
        skill == AT_SKILL_TWISTING_SLASH_STR_MG || skill == AT_SKILL_TWISTING_SLASH_MASTERY ||
        skill == AT_SKILL_FIRE_SLASH || skill == AT_SKILL_FIRE_SLASH_STR;
}

bool IsMountedImpale()
{
    const int mount = Hero->Helper.Type;
    return mount == MODEL_HORN_OF_UNIRIA || mount == MODEL_HORN_OF_DINORANT ||
        mount == MODEL_DARK_HORSE_ITEM || mount == MODEL_HORN_OF_FENRIR;
}

bool IsWarriorDirectSkill(ActionSkillType skill)
{
    if (IsWarriorWheelSkill(skill))
        return true;
    switch (skill)
    {
        case AT_SKILL_IMPALE:
            return IsMountedImpale();
        case AT_SKILL_RIDER:
        case AT_SKILL_DEATHSTAB:
        case AT_SKILL_DEATHSTAB_STR:
        case AT_SKILL_FORCE:
        case AT_SKILL_FORCE_WAVE:
        case AT_SKILL_FORCE_WAVE_STR:
        case AT_SKILL_FIREBURST:
        case AT_SKILL_FIREBURST_STR:
        case AT_SKILL_FIREBURST_MASTERY:
        case AT_SKILL_RUSH:
        case AT_SKILL_SPIRAL_SLASH:
        case AT_SKILL_SPACE_SPLIT:
            return true;
        default:
            return false;
    }
}

bool FitsWarriorWeapon(const OBJECT& object, ActionSkillType skill)
{
    const int type = Hero->Weapon[0].Type;
    switch (skill)
    {
        case AT_SKILL_IMPALE:
            return object.Type == MODEL_PLAYER && type != -1 && type >= MODEL_SPEAR &&
                type < MODEL_SPEAR + MAX_ITEM_INDEX;
        case AT_SKILL_DEATHSTAB:
        case AT_SKILL_DEATHSTAB_STR:
            return type != -1 && (type < MODEL_STAFF || type >= MODEL_STAFF + MAX_ITEM_INDEX);
        case AT_SKILL_SPIRAL_SLASH:
            return type >= MODEL_SWORD && type < MODEL_SWORD + MAX_ITEM_INDEX;
        default:
            return true;
    }
}

bool HasWarriorMana(ActionSkillType skill, int* skillMana = nullptr)
{
    int mana;
    gSkillManager.GetSkillInformation(skill, 1, nullptr, &mana, nullptr, skillMana);
    if (CharacterAttribute->Mana < mana)
    {
        const int index = g_pMyInventory->FindManaItemIndex();
        if (index != -1)
            SendRequestUse(index, 0);
        return false;
    }
    return true;
}

bool CanCastWarriorDirectSkill(OBJECT* object, ActionSkillType skill)
{
    if (!FitsWarriorWeapon(*object, skill))
        return false;

    int skillMana;
    if (!HasWarriorMana(skill, &skillMana) || skillMana > CharacterAttribute->SkillMana)
        return false;

    return gSkillManager.CheckSkillDelay(g_MovementSkill.m_iSkill) != false;
}

void RouteWarriorWeaponSkill(CHARACTER* actor, OBJECT* object, ITEM* item, ActionSkillType skill, bool& success)
{
    switch (skill)
    {
        case AT_SKILL_BLOCKING:
            actor->Movement = false;
            if (object->Type == MODEL_PLAYER)
                SetAction(object, PLAYER_DEFENSE1);
            else
                SetPlayerAttack(actor);
            SendRequestMagic(skill, Hero->Key);
            success = true;
            break;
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
        case AT_SKILL_RIDER:
            if (CheckAttack())
                success = CastWarriorSkill(actor, object, item, skill);
            break;
        default:
            break;
    }
}

bool CastWarriorWeaponSkills(CHARACTER* actor, OBJECT* object, ITEM* item, ActionSkillType skill)
{
    const auto baseSkill = gSkillManager.MasterSkillToBaseSkillIndex(skill);
    bool success = false;
    for (int i = 0; i < item->SpecialNum; ++i)
    {
        if (baseSkill != item->Special[i])
            continue;
        if (!HasWarriorMana(skill) || !gSkillManager.CheckSkillDelay(Hero->CurrentSkill))
            continue;

        RouteWarriorWeaponSkill(actor, object, item, skill, success);
    }
    return success;
}

void FaceWarriorAreaSkill(CHARACTER* actor, OBJECT* object, ActionSkillType skill)
{
    if (skill != AT_SKILL_FIRE_SCREAM && skill != AT_SKILL_FIRE_SCREAM_STR && skill != AT_SKILL_CHAOTIC_DISEIER)
        return;
    if (!HasWarriorMana(skill))
        return;

    const float distance = gSkillManager.GetSkillDistance(skill, actor);
    if (!CheckTile(actor, object, distance))
        return;

    object->Angle[2] = CreateAngle2D(object->Position, actor->TargetPosition);
    if (g_MovementSkill.m_iTarget != -1)
        (void)getTargetCharacterKey(actor, g_MovementSkill.m_iTarget);
}

void SetWarriorPlayerPose(CHARACTER* actor, OBJECT* object, ActionSkillType skill)
{
    SetAttackSpeed();
    switch (skill)
    {
        case AT_SKILL_IMPALE:
            SetAction(object, actor->Helper.Type == MODEL_HORN_OF_FENRIR ?
                PLAYER_FENRIR_ATTACK_SPEAR : PLAYER_ATTACK_SKILL_SPEAR);
            break;
        case AT_SKILL_DEATHSTAB:
        case AT_SKILL_DEATHSTAB_STR:
            SetAction(object, PLAYER_ATTACK_DEATHSTAB);
            break;
        case AT_SKILL_TWISTING_SLASH:
        case AT_SKILL_TWISTING_SLASH_STR:
        case AT_SKILL_TWISTING_SLASH_STR_MG:
        case AT_SKILL_TWISTING_SLASH_MASTERY:
        case AT_SKILL_FIRE_SLASH:
        case AT_SKILL_FIRE_SLASH_STR:
            SetAction(object, PLAYER_ATTACK_SKILL_WHEEL);
            break;
        case AT_SKILL_RIDER:
            if (gMapManager.WorldActive == WD_8TARKAN || gMapManager.WorldActive == WD_10HEAVEN ||
                g_Direction.m_CKanturu.IsMayaScene())
                SetAction(object, PLAYER_SKILL_RIDER_FLY);
            else
                SetAction(object, PLAYER_SKILL_RIDER);
            break;
        case AT_SKILL_FIRE_SCREAM:
        case AT_SKILL_FIRE_SCREAM_STR:
        case AT_SKILL_CHAOTIC_DISEIER:
        case AT_SKILL_FORCE:
        case AT_SKILL_FORCE_WAVE:
        case AT_SKILL_FORCE_WAVE_STR:
        case AT_SKILL_FIREBURST:
        case AT_SKILL_FIREBURST_STR:
        case AT_SKILL_FIREBURST_MASTERY:
        case AT_SKILL_SPACE_SPLIT:
            break;
        case AT_SKILL_RUSH:
            SetAction(object, PLAYER_ATTACK_RUSH);
            break;
        default:
            if (actor->Helper.Type == MODEL_HORN_OF_FENRIR && !actor->SafeZone)
                SetAction(object, PLAYER_FENRIR_ATTACK_MAGIC);
            else
            {
                const auto baseSkill = gSkillManager.MasterSkillToBaseSkillIndex(skill);
                SetAction(object, static_cast<int>(PLAYER_ATTACK_SKILL_SWORD1) + baseSkill - AT_SKILL_FALLING_SLASH);
            }
            break;
    }
}

void EmitWarriorBladeTrails(OBJECT* object, ActionSkillType skill)
{
    switch (skill)
    {
        case AT_SKILL_FORCE:
        case AT_SKILL_FORCE_WAVE:
        case AT_SKILL_FORCE_WAVE_STR:
        case AT_SKILL_FIREBURST:
        case AT_SKILL_FIREBURST_STR:
        case AT_SKILL_FIREBURST_MASTERY:
        case AT_SKILL_SPACE_SPLIT:
        case AT_SKILL_FIRE_SCREAM:
        case AT_SKILL_FIRE_SCREAM_STR:
        case AT_SKILL_KILLING_BLOW:
        case AT_SKILL_KILLING_BLOW_STR:
        case AT_SKILL_KILLING_BLOW_MASTERY:
        case AT_SKILL_BEAST_UPPERCUT:
        case AT_SKILL_BEAST_UPPERCUT_STR:
        case AT_SKILL_BEAST_UPPERCUT_MASTERY:
            return;
        default:
            break;
    }
    vec3_t light;
    Vector(1.f, 1.f, 1.f, light);
    CreateParticle(BITMAP_SHINY + 2, object->Position, object->Angle, light, 0, 0.f, object);
    PlayBuffer(static_cast<ESound>(SOUND_BRANDISH_SWORD01 + rand() % 2));
}

bool HasWarriorSkillTarget()
{
    return g_MovementSkill.m_iTarget >= 0 && g_MovementSkill.m_iTarget < MAX_CHARACTERS_CLIENT;
}

void FaceWarriorSkillTarget(CHARACTER* actor, OBJECT* object)
{
    if (!HasWarriorSkillTarget())
        return;

    VectorCopy(CharactersClient[g_MovementSkill.m_iTarget].Object.Position, actor->TargetPosition);
    object->Angle[2] = CreateAngle2D(object->Position, actor->TargetPosition);
}

void SubmitWarriorSkill(CHARACTER* actor, OBJECT* object, ActionSkillType skill)
{
    if (skill == AT_SKILL_CHAOTIC_DISEIER)
        return;

    WORD key = 0xffff;
    if (HasWarriorSkillTarget())
        key = getTargetCharacterKey(actor, g_MovementSkill.m_iTarget);

    if (IsWarriorWheelSkill(skill))
        SendRequestMagicContinue(skill, actor->PositionX, actor->PositionY,
                                 static_cast<BYTE>(object->Angle[2] / 360.f * 256.f), 0, 0, key, 0);
    else
        SendRequestMagic(skill, key);
}

bool UsesAdjacentWarriorTile(ActionSkillType skill)
{
    if (gMapManager.InBloodCastle() == true || skill == AT_SKILL_FORCE || skill == AT_SKILL_FORCE_WAVE ||
        skill == AT_SKILL_FORCE_WAVE_STR || skill == AT_SKILL_SPIRAL_SLASH || skill == AT_SKILL_RUSH)
        return true;
    if (!HasWarriorSkillTarget())
        return false;

    const int monster = CharactersClient[g_MovementSkill.m_iTarget].MonsterIndex;
    return monster == MONSTER_CASTLE_GATE1 || monster == MONSTER_GUARDIAN_STATUE ||
        monster == MONSTER_LIFE_STONE || monster == MONSTER_CANON_TOWER;
}

void OffsetWarriorStrikeTile(BYTE& x, BYTE& y, float facing)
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

#ifdef SEND_POSITION_TO_SERVER
bool CanSendWarriorInstantMove(ActionSkillType skill)
{
    switch (skill)
    {
        case AT_SKILL_IMPALE:
        case AT_SKILL_DEATHSTAB:
        case AT_SKILL_DEATHSTAB_STR:
        case AT_SKILL_RIDER:
        case AT_SKILL_FORCE:
        case AT_SKILL_FORCE_WAVE:
        case AT_SKILL_FORCE_WAVE_STR:
        case AT_SKILL_FIREBURST:
        case AT_SKILL_FIREBURST_STR:
        case AT_SKILL_FIREBURST_MASTERY:
        case AT_SKILL_SPACE_SPLIT:
            return false;
        default:
            return true;
    }
}
#endif

void MoveAfterWarriorSkill(CHARACTER* actor, OBJECT* object, ActionSkillType skill)
{
    if (g_isCharacterBuff(object, eDeBuff_Harden) || actor->Helper.Type == MODEL_DARK_HORSE_ITEM ||
        skill == AT_SKILL_FIRE_SCREAM || skill == AT_SKILL_FIRE_SCREAM_STR)
        return;

    BYTE x = static_cast<BYTE>(actor->TargetPosition[0] / TERRAIN_SCALE);
    BYTE y = static_cast<BYTE>(actor->TargetPosition[1] / TERRAIN_SCALE);
    if (UsesAdjacentWarriorTile(skill))
        OffsetWarriorStrikeTile(x, y, object->Angle[2]);

#ifdef SEND_POSITION_TO_SERVER
    const int tile = TERRAIN_INDEX(x, y);
    if ((TerrainWall[tile] & TW_NOMOVE) != TW_NOMOVE &&
        (TerrainWall[tile] & TW_NOGROUND) != TW_NOGROUND && CanSendWarriorInstantMove(skill))
        SocketClient->ToGameServer()->SendInstantMoveRequest(x, y);
#endif
}
}

bool SkillWarrior(CHARACTER* actor, ITEM* item)
{
    OBJECT* object = &actor->Object;
    if (!CanStartWarriorSkill(*object))
        return false;

    const auto skill = CharacterAttribute->Skill[g_MovementSkill.m_iSkill];
    if (IsWarriorDirectSkill(skill))
    {
        if (!CanCastWarriorDirectSkill(object, skill))
            return false;
        if (CheckAttack())
            return CastWarriorSkill(actor, object, item, skill);
    }

    const bool fired = CastWarriorWeaponSkills(actor, object, item, skill);
    FaceWarriorAreaSkill(actor, object, skill);
    return fired;
}

void UseSkillWarrior(CHARACTER* actor, OBJECT* object)
{
    const auto skill = g_MovementSkill.m_bMagic ? CharacterAttribute->Skill[g_MovementSkill.m_iSkill]
                                               : static_cast<ActionSkillType>(g_MovementSkill.m_iSkill);
    LetHeroStop();
    actor->Movement = false;
    if (object->Type == MODEL_PLAYER)
        SetWarriorPlayerPose(actor, object, skill);
    else
        SetPlayerAttack(actor);

    EmitWarriorBladeTrails(object, skill);
    FaceWarriorSkillTarget(actor, object);
    SubmitWarriorSkill(actor, object, skill);
    MoveAfterWarriorSkill(actor, object, skill);
    actor->SkillSuccess = true;
}
}
