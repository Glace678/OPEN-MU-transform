// Purpose: Execute Fairy Elf attack and skill routing.
// Entry points: AttackElf.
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

// File-scope state still owned by ZzzInterface.cpp (no shared header yet).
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
bool CanUseElfSkill(OBJECT* o, int Skill)
{
    int iMana, iSkillMana;
    gSkillManager.GetSkillInformation(Skill, 1, NULL, &iMana, NULL, &iSkillMana);
    if (g_isCharacterBuff(o, eBuff_InfinityArrow))
        iMana += CharacterMachine->InfinityArrowAdditionalMana;
    if (iMana > CharacterAttribute->Mana)
    {
        int Index = g_pMyInventory->FindManaItemIndex();

        if (Index != -1)
        {
            SendRequestUse(Index, 0);
        }
        return false;
    }

    if (iSkillMana > CharacterAttribute->SkillMana)
    {
        return false;
    }
    if (!gSkillManager.CheckSkillDelay(Hero->CurrentSkill))
    {
        return false;
    }

    int iEnergy;
    gSkillManager.GetSkillInformation_Energy(Skill, &iEnergy);
    if (iEnergy > (CharacterAttribute->Energy + CharacterAttribute->AddEnergy))
    {
        return false;
    }

    return true;
}

void ApplyElfSupport(CHARACTER* c, OBJECT* o, int Skill, float Distance)
{
    if (SelectedCharacter >= 0 && SelectedCharacter < MAX_CHARACTERS_CLIENT)
    {
        if (CharactersClient[SelectedCharacter].Object.Kind != KIND_PLAYER)
        {
            Attacking = -1;
            return;
        }

        if (c != Hero && !g_pPartyManager->IsPartyMember(SelectedCharacter))
            return;

        c->TargetCharacter = SelectedCharacter;

        ZeroMemory(&g_MovementSkill, sizeof(g_MovementSkill));
        g_MovementSkill.m_bMagic  = TRUE;
        g_MovementSkill.m_iSkill  = Hero->CurrentSkill;
        g_MovementSkill.m_iTarget = SelectedCharacter;

        if (!CheckTile(c, o, Distance))
        {
            if (PathFinding2(c->PositionX, c->PositionY, TargetX, TargetY, &c->Path, Distance))
            {
                c->Movement     = true;
                c->MovementType = MOVEMENT_SKILL;
                SendMove(c, o);
            }
            return;
        }

        SendRequestMagic(Skill, CharactersClient[g_MovementSkill.m_iTarget].Key);
    }
    else
    {
        SendRequestMagic(Skill, HeroKey);
    }
    SetPlayerMagic(c);
}

void SendElfPenetration(CHARACTER* c, OBJECT* o, int Skill, float Distance)
{
    if (o->Type != MODEL_PLAYER || gCharacterManager.GetEquipedBowType(Hero) == BOWTYPE_NONE)
        return;
    if (!CheckArrow() || !CheckTile(c, o, Distance))
        return;

    o->Angle[2] = CreateAngle2D(o->Position, c->TargetPosition);
    WORD targetKey = 0xffff;
    if (g_MovementSkill.m_iTarget != -1)
        targetKey = getTargetCharacterKey(c, g_MovementSkill.m_iTarget);

    SendRequestMagicContinue(Skill, c->PositionX, c->PositionY, static_cast<BYTE>(o->Angle[2] / 360.f * 256.f),
                             0, 0, targetKey, 0);
    SetPlayerAttack(c);
    if (o->Type != MODEL_PLAYER)
        CreateArrows(c, o, NULL, FindHotKey(c->Skill), 0, c->Skill);
}

bool HandleElfTargetedSkill(CHARACTER* c, OBJECT* o, int Skill, float Distance)
{
    switch (Skill)
    {
        case AT_SKILL_SUMMON:
        case AT_SKILL_SUMMON + 1:
        case AT_SKILL_SUMMON + 2:
        case AT_SKILL_SUMMON + 3:
        case AT_SKILL_SUMMON + 4:
        case AT_SKILL_SUMMON + 5:
        case AT_SKILL_SUMMON + 6:
#ifdef ADD_ELF_SUMMON
        case AT_SKILL_SUMMON + 7:
#endif  // ADD_ELF_SUMMON
            if (gMapManager.WorldActive != WD_10HEAVEN && gMapManager.InChaosCastle() == false)
                if (!g_Direction.m_CKanturu.IsMayaScene())
                {
                    SendRequestMagic(Skill, HeroKey);
                    SetPlayerMagic(c);
                }
            return true;

        case AT_SKILL_PENETRATION:
        case AT_SKILL_PENETRATION_STR:
            SendElfPenetration(c, o, Skill, Distance);
            break;

        case AT_SKILL_HEALING:
        case AT_SKILL_HEALING_STR:
        case AT_SKILL_ATTACK:
        case AT_SKILL_ATTACK_STR:
        case AT_SKILL_ATTACK_MASTERY:
        case AT_SKILL_DEFENSE:
        case AT_SKILL_DEFENSE_STR:
        case AT_SKILL_DEFENSE_MASTERY:
            ApplyElfSupport(c, o, Skill, Distance);
            return true;
    }
    return false;
}

bool PrepareElfAttackMovement(CHARACTER* c, OBJECT* o, int Skill, float Distance)
{
    if (SelectedCharacter != -1)
    {
        ZeroMemory(&g_MovementSkill, sizeof(g_MovementSkill));
        g_MovementSkill.m_bMagic  = TRUE;
        g_MovementSkill.m_iSkill  = Hero->CurrentSkill;
        g_MovementSkill.m_iTarget = CheckAttack() ? SelectedCharacter : -1;
    }
    if (CheckTile(c, o, Distance))
        return true;

    if (SelectedCharacter >= 0 && SelectedCharacter < MAX_CHARACTERS_CLIENT &&
        (Skill == AT_SKILL_HEALING || Skill == AT_SKILL_HEALING_STR || Skill == AT_SKILL_ATTACK ||
         Skill == AT_SKILL_ATTACK_STR || Skill == AT_SKILL_ATTACK_MASTERY || Skill == AT_SKILL_DEFENSE ||
         Skill == AT_SKILL_DEFENSE_STR || Skill == AT_SKILL_DEFENSE_MASTERY || CheckAttack() ||
         Skill == AT_SKILL_FIRE_SCREAM || Skill == AT_SKILL_FIRE_SCREAM_STR) &&
        CharactersClient[SelectedCharacter].Object.Kind == KIND_PLAYER &&
        PathFinding2(c->PositionX, c->PositionY, TargetX, TargetY, &c->Path, Distance))
    {
        c->Movement = true;
        c->MovementType = MOVEMENT_SKILL;
        SendMove(c, o);
    }

    return Skill == AT_SKILL_STUN || Skill == AT_SKILL_REMOVAL_STUN || Skill == AT_SKILL_MANA ||
           Skill == AT_SKILL_INVISIBLE || Skill == AT_SKILL_REMOVAL_INVISIBLE || Skill == AT_SKILL_PLASMA_STORM_FENRIR;
}

bool HandleElfWallCasts(CHARACTER* c, OBJECT* o, int Skill)
{
    if (!CheckWall(c->PositionX, c->PositionY, TargetX, TargetY) ||
        SelectedCharacter < 0 || SelectedCharacter >= MAX_CHARACTERS_CLIENT)
        return false;

    if (CharactersClient[SelectedCharacter].Object.Kind == KIND_PLAYER)
    {
        switch (Skill)
        {
            case AT_SKILL_HEALING:
            case AT_SKILL_HEALING_STR:
            case AT_SKILL_ATTACK:
            case AT_SKILL_ATTACK_STR:
            case AT_SKILL_ATTACK_MASTERY:
            case AT_SKILL_DEFENSE:
            case AT_SKILL_DEFENSE_STR:
            case AT_SKILL_DEFENSE_MASTERY:
                UseSkillElf(c, o);
                return true;
        }
    }
    const bool bowSkill = Skill == AT_SKILL_ICE_ARROW || Skill == AT_SKILL_ICE_ARROW_STR ||
                          Skill == AT_SKILL_DEEPIMPACT;
    if (CheckAttack() && bowSkill && o->Type == MODEL_PLAYER &&
        gCharacterManager.GetEquipedBowType(Hero) != BOWTYPE_NONE)
        UseSkillElf(c, o);
    return false;
}

void PlayElfMultishotEffects(CHARACTER* c, OBJECT* o)
{
    vec3_t Light, Position, P, dp;

    float Matrix[3][4];
    Vector(0.f, 20.f, 0.f, P);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(P, Matrix, dp);
    VectorAdd(dp, o->Position, Position);
    Vector(0.8f, 0.9f, 1.6f, Light);
    CreateEffect(MODEL_MULTI_SHOT3, Position, o->Angle, Light, 0);
    CreateEffect(MODEL_MULTI_SHOT3, Position, o->Angle, Light, 0);

    Vector(0.f, -20.f, 0.f, P);
    Vector(0.f, 0.f, 0.f, P);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(P, Matrix, dp);
    VectorAdd(dp, o->Position, Position);

    CreateEffect(MODEL_MULTI_SHOT1, Position, o->Angle, Light, 0);
    CreateEffect(MODEL_MULTI_SHOT1, Position, o->Angle, Light, 0);
    CreateEffect(MODEL_MULTI_SHOT1, Position, o->Angle, Light, 0);

    Vector(0.f, 20.f, 0.f, P);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(P, Matrix, dp);
    VectorAdd(dp, o->Position, Position);
    CreateEffect(MODEL_MULTI_SHOT2, Position, o->Angle, Light, 0);
    CreateEffect(MODEL_MULTI_SHOT2, Position, o->Angle, Light, 0);

    Vector(0.f, -120.f, 145.f, P);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(P, Matrix, dp);
    VectorAdd(dp, o->Position, Position);

    short Key = -1;
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* tc = &CharactersClient[i];
        if (tc == c)
        {
            Key = i;
            break;
        }
    }

    CreateEffect(MODEL_BLADE_SKILL, Position, o->Angle, Light, 1, o, Key);
    PlayBuffer(SOUND_SKILL_MULTI_SHOT);
}

bool SendElfMultishot(CHARACTER* c, OBJECT* o, int Skill, float Distance)
{
    if (!CheckArrow())
        return true;

    if (gCharacterManager.GetEquipedBowType_Skill() == BOWTYPE_NONE)
        return false;
    o->Angle[2] = CreateAngle2D(o->Position, c->TargetPosition);

    if (CheckTile(c, o, Distance))
    {
        BYTE PathX[1];
        BYTE PathY[1];
        PathX[0] = (c->PositionX);
        PathY[0] = (c->PositionY);

        SendCharacterMove(c->Key, o->Angle[2], 1, &PathX[0], &PathY[0], TargetX, TargetY);

        BYTE byValue = GetDestValue((c->PositionX), (c->PositionY), TargetX, TargetY);

        BYTE angle = (BYTE)((((o->Angle[2] + 180.f) / 360.f) * 255.f));
        WORD TKey  = 0xffff;
        if (g_MovementSkill.m_iTarget != -1)
        {
            TKey = getTargetCharacterKey(c, g_MovementSkill.m_iTarget);
        }

        SendRequestMagicContinue(Skill, (c->PositionX), (c->PositionY), ((o->Angle[2] / 360.f) * 255), byValue,
                                 angle, TKey, 0);
        SetAttackSpeed();
        //									SetAction(o, PLAYER_SKILL_FLAMESTRIKE);
        c->Movement = 0;
        //c->AttackTime = 15;

        SetPlayerBow(c);
        PlayElfMultishotEffects(c, o);
    }
    return true;
}

void SendElfFenrirAttack(CHARACTER* c, OBJECT* o, int Skill, float Distance)
{
    if (CheckAttack())
    {
        g_MovementSkill.m_iTarget = SelectedCharacter;
    }
    else
    {
        g_MovementSkill.m_iTarget = -1;
    }

    int TargetX = (int)(c->TargetPosition[0] / TERRAIN_SCALE);
    int TargetY = (int)(c->TargetPosition[1] / TERRAIN_SCALE);
    if (CheckTile(c, o, Distance))
    {
        BYTE pos  = CalcTargetPos(o->Position[0], o->Position[1], c->TargetPosition[0], c->TargetPosition[1]);
        WORD TKey = 0xffff;
        if (g_MovementSkill.m_iTarget != -1)
        {
            o->Angle[2] = CreateAngle2D(o->Position, c->TargetPosition);

            gSkillManager.CheckSkillDelay(Hero->CurrentSkill);

            TKey                    = getTargetCharacterKey(c, g_MovementSkill.m_iTarget);
            c->m_iFenrirSkillTarget = g_MovementSkill.m_iTarget;
            SendRequestMagicContinue(Skill, (c->PositionX), (c->PositionY), (BYTE)(o->Angle[2] / 360.f * 256.f),
                                     0, pos, TKey, &o->m_bySkillSerialNum);
            c->Movement = 0;

            if (o->Type == MODEL_PLAYER)
            {
                SetAction_Fenrir_Skill(c, o);
            }
        }
        else
        {
            c->m_iFenrirSkillTarget = -1;
        }
    }
    else
    {
        if (g_MovementSkill.m_iTarget != -1)
        {
            if (PathFinding2(c->PositionX, c->PositionY, TargetX, TargetY, &c->Path, Distance * 1.2f))
            {
                c->Movement = true;
            }
        }
        else
        {
            Attacking = -1;
        }
    }
}

bool HandleElfCombatSkill(CHARACTER* c, OBJECT* o, int Skill, float Distance)
{
    switch (Skill)
    {
        case AT_SKILL_INFINITY_ARROW:
        case AT_SKILL_INFINITY_ARROW_STR: {
            if (g_isCharacterBuff((&Hero->Object), eBuff_InfinityArrow) == false)
            {
                SendRequestMagic(Skill, HeroKey);
                if ((c->Helper.Type == MODEL_HORN_OF_FENRIR) || (c->Helper.Type == MODEL_HORN_OF_UNIRIA) ||
                    (c->Helper.Type == MODEL_HORN_OF_DINORANT) || (c->Helper.Type == MODEL_DARK_HORSE_ITEM))
                    SetPlayerMagic(c);
                else
                    SetAction(o, PLAYER_RUSH1);

                c->Movement = 0;
            }
        }
        break;

        case AT_SKILL_HELLOWIN_EVENT_1:
        case AT_SKILL_HELLOWIN_EVENT_2:
        case AT_SKILL_HELLOWIN_EVENT_3:
        case AT_SKILL_HELLOWIN_EVENT_4:
        case AT_SKILL_HELLOWIN_EVENT_5:
            SendRequestMagic(Skill, HeroKey);
            //					SetPlayerMagic(c);
            c->Movement = 0;
            break;
        case AT_SKILL_RECOVER: {
            vec3_t Light, Position, P, dp;

            float Matrix[3][4];

            Vector(0.f, -220.f, 130.f, P);
            AngleMatrix(o->Angle, Matrix);
            VectorRotate(P, Matrix, dp);
            VectorAdd(dp, o->Position, Position);
            Vector(0.7f, 0.6f, 0.f, Light);
            CreateEffect(BITMAP_IMPACT, Position, o->Angle, Light, 0, o);
            SetAction(o, PLAYER_RECOVER_SKILL);

            if (SelectedCharacter >= 0 && SelectedCharacter < MAX_CHARACTERS_CLIENT &&
                CharactersClient[SelectedCharacter].Object.Kind == KIND_PLAYER)
            {
                SendRequestMagic(Skill, CharactersClient[SelectedCharacter].Key);
            }
            else
            {
                SendRequestMagic(Skill, HeroKey);
            }
            //			UseSkillElf( c, o);
        }
        break;
        case AT_SKILL_MULTI_SHOT:
            return SendElfMultishot(c, o, Skill, Distance);
        case AT_SKILL_IMPROVE_AG:
            SendRequestMagic(Skill, HeroKey);
            SetPlayerMagic(c);
            c->Movement = 0;
            break;
        case AT_SKILL_PLASMA_STORM_FENRIR:
            SendElfFenrirAttack(c, o, Skill, Distance);
            break;
    }
    return true;
}

}

void AttackElf(CHARACTER* c, int Skill, float Distance)
{
    auto* object = &c->Object;
    if (!CanUseElfSkill(object, Skill))
        return;

    CheckTarget(c);
    if (HandleElfTargetedSkill(c, object, Skill, Distance) || !PrepareElfAttackMovement(c, object, Skill, Distance))
        return;
    if (HandleElfWallCasts(c, object, Skill))
        return;

    if (HandleElfCombatSkill(c, object, Skill, Distance))
        c->SkillSuccess = true;
}
}
