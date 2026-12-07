// Purpose: Execute Dark Knight attack and skill routing.
// Entry points: AttackKnight.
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
struct KnightCast
{
    CHARACTER* c;
    OBJECT* o;
    ActionSkillType skill;
    float distance;
};

bool KnightWeaponPermitsSkill(ActionSkillType Skill, int iTypeL, int iTypeR)
{
    return ((iTypeR != -1 && (iTypeR < ITEM_STAFF || iTypeR >= ITEM_STAFF + MAX_ITEM_INDEX) &&
          (iTypeL < ITEM_STAFF || iTypeL >= ITEM_STAFF + MAX_ITEM_INDEX)) ||
         Skill == AT_SKILL_SWELL_LIFE || Skill == AT_SKILL_SWELL_LIFE_STR || Skill == AT_SKILL_SWELL_LIFE_PROFICIENCY ||
         Skill == AT_SKILL_ADD_CRITICAL || Skill == AT_SKILL_ADD_CRITICAL_STR1 || Skill == AT_SKILL_ADD_CRITICAL_STR2 ||
         Skill == AT_SKILL_ADD_CRITICAL_STR3 || Skill == AT_SKILL_PARTY_TELEPORT || Skill == AT_SKILL_THUNDER_STRIKE ||
         Skill == AT_SKILL_EARTHSHAKE || Skill == AT_SKILL_EARTHSHAKE_STR || Skill == AT_SKILL_EARTHSHAKE_MASTERY ||
         Skill == AT_SKILL_BRAND_OF_SKILL || Skill == AT_SKILL_PLASMA_STORM_FENRIR || Skill == AT_SKILL_FIRE_SCREAM ||
         Skill == AT_SKILL_FIRE_SCREAM_STR || Skill == AT_SKILL_GIGANTIC_STORM || Skill == AT_SKILL_CHAOTIC_DISEIER ||
         Skill == AT_SKILL_TWISTING_SLASH || Skill == AT_SKILL_TWISTING_SLASH_STR ||
         Skill == AT_SKILL_TWISTING_SLASH_STR_MG || Skill == AT_SKILL_TWISTING_SLASH_MASTERY);
}

bool KnightMapPermitsSkill(ActionSkillType Skill)
{
    bool Success = true;

    if (Skill == AT_SKILL_PARTY_TELEPORT && PartyNumber <= 0)
    {
        Success = false;
    }

    if (!g_csItemOption.IsNonWeaponSkillOrIsSkillEquipped(Skill))
    {
        Success = false;
    }

    if (Skill == AT_SKILL_PARTY_TELEPORT && g_DuelMgr.IsDuelEnabled())
    {
        Success = false;
    }

    if (Skill == AT_SKILL_PARTY_TELEPORT &&
        (IsDoppelGanger1() || IsDoppelGanger2() || IsDoppelGanger3() || IsDoppelGanger4()))
    {
        Success = false;
    }

    if (Skill == AT_SKILL_EARTHSHAKE || Skill == AT_SKILL_EARTHSHAKE_STR || Skill == AT_SKILL_EARTHSHAKE_MASTERY)
    {
        BYTE t_DarkLife = 0;
        t_DarkLife      = CharacterMachine->Equipment[EQUIPMENT_HELPER].Durability;
        if (t_DarkLife == 0)
            Success = false;
    }

    if (gMapManager.InChaosCastle())
    {
        if (Skill == AT_SKILL_EARTHSHAKE || Skill == AT_SKILL_EARTHSHAKE_STR ||
            Skill == AT_SKILL_EARTHSHAKE_MASTERY || Skill == AT_SKILL_RIDER ||
            (static_cast<int>(Skill) >= static_cast<int>(AT_PET_COMMAND_DEFAULT) &&
             static_cast<int>(Skill) <= static_cast<int>(AT_PET_COMMAND_TARGET)) ||
            Skill == AT_SKILL_PLASMA_STORM_FENRIR)
        {
            Success = false;
        }
    }
    else
    {
        if (Skill == AT_SKILL_EARTHSHAKE || Skill == AT_SKILL_EARTHSHAKE_STR ||
            Skill == AT_SKILL_EARTHSHAKE_MASTERY)
        {
            BYTE t_DarkLife = 0;
            t_DarkLife      = CharacterMachine->Equipment[EQUIPMENT_HELPER].Durability;
            if (t_DarkLife == 0)
                Success = false;
        }
    }
    return Success;
}

bool KnightCanAffordSkill(ActionSkillType Skill, int ClassIndex, int iMana, int iSkillMana, bool Success)
{
    if (iMana > CharacterAttribute->Mana)
    {
        int Index = g_pMyInventory->FindManaItemIndex();
        if (Index != -1)
        {
            SendRequestUse(Index, 0);
        }
        Success = false;
    }
    if (Success && iSkillMana > CharacterAttribute->SkillMana)
    {
        Success = false;
    }
    if (Success && !gSkillManager.CheckSkillDelay(Hero->CurrentSkill))
    {
        Success = false;
    }

    int iEnergy;
    gSkillManager.GetSkillInformation_Energy(Skill, &iEnergy);
    if (iEnergy > (CharacterAttribute->Energy + CharacterAttribute->AddEnergy))
    {
        Success = false;
    }
    if (ClassIndex == CLASS_DARK_LORD)
    {
        int iCharisma;
        gSkillManager.GetSkillInformation_Charisma(Skill, &iCharisma);
        if (iCharisma > (CharacterAttribute->Charisma + CharacterAttribute->AddCharisma))
        {
            Success = false;
        }
    }
    return Success;
}

void SendKnightTwistingSlash(const KnightCast& cast)
{
    const auto& [c, o, Skill, Distance] = cast;
    o->Angle[2] = CreateAngle2D(o->Position, c->TargetPosition);
    {
        BYTE PathX[1];
        BYTE PathY[1];
        PathX[0] = (c->PositionX);
        PathY[0] = (c->PositionY);

        SendCharacterMove(c->Key, o->Angle[2], 1, &PathX[0], &PathY[0], TargetX, TargetY);

        WORD TKey = 0xffff;
        if (g_MovementSkill.m_iTarget != -1)
        {
            TKey = getTargetCharacterKey(c, g_MovementSkill.m_iTarget);
        }
        SendRequestMagicContinue(Skill, (c->PositionX), (c->PositionY),
                                 (BYTE)(o->Angle[2] / 360.f * 256.f), 0, 0, TKey, 0);
        SetAttackSpeed();
        SetAction(o, PLAYER_ATTACK_SKILL_WHEEL);

        c->Movement = 0;
    }
}

void SendKnightFireSlash(const KnightCast& cast)
{
    const auto& [c, o, Skill, Distance] = cast;
    o->Angle[2] = CreateAngle2D(o->Position, c->TargetPosition);
    {
        WORD       Strength;
        const WORD notStrength = 596;
        Strength               = CharacterAttribute->Strength + CharacterAttribute->AddStrength;
        if (Strength < notStrength)
        {
            return;
        }

        if (CheckTile(c, o, Distance))
        {
            BYTE byValue = GetDestValue((c->PositionX), (c->PositionY), TargetX, TargetY);

            WORD TKey = 0xffff;
            if (g_MovementSkill.m_iTarget != -1)
            {
                TKey = getTargetCharacterKey(c, g_MovementSkill.m_iTarget);
            }
            SendRequestMagicContinue(Skill, (c->PositionX), (c->PositionY),
                                     (BYTE)(o->Angle[2] / 360.f * 256.f), byValue, 0, TKey, 0);
            SetAttackSpeed();

            SetAction(o, PLAYER_ATTACK_SKILL_WHEEL);
            c->Movement = 0;
        }
    }
}

void SendKnightPowerSlash(const KnightCast& cast)
{
    const auto& [c, o, Skill, Distance] = cast;
    if (c->Helper.Type < MODEL_HORN_OF_UNIRIA ||
        c->Helper.Type > MODEL_DARK_HORSE_ITEM && c->Helper.Type != MODEL_HORN_OF_FENRIR)
    {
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
            SendRequestMagicContinue(Skill, (c->PositionX), (c->PositionY),
                                     ((o->Angle[2] / 360.f) * 255), byValue, angle, TKey, 0);
            SetAttackSpeed();
            if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone)
            {
                SetAction(o, PLAYER_FENRIR_ATTACK_MAGIC);
            }
            else
            {
                SetAction(o, PLAYER_ATTACK_TWO_HAND_SWORD_TWO);
            }
            c->Movement = 0;
        }
    }
}

void PlayKnightChaoticImpact(const KnightCast& cast)
{
    const auto& [c, o, Skill, Distance] = cast;
    vec3_t Light, Position, P, dp;

    float Matrix[3][4];
    Vector(0.f, -20.f, 0.f, P);
    Vector(0.f, 0.f, 0.f, P);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(P, Matrix, dp);
    VectorAdd(dp, o->Position, Position);

    Vector(0.5f, 0.5f, 0.5f, Light);
    for (int i = 0; i < 5; ++i)
    {
        CreateEffect(BITMAP_SHINY + 6, Position, o->Angle, Light, 3, o, -1, 0, 0, 0, 0.5f);
    }

    VectorCopy(o->Position, Position);

    for (int i = 0; i < 8; i++)
    {
        Position[0] = (o->Position[0] - 119.f) + (float)(rand() % 240);
        Position[2] = (o->Position[2] + 49.f) + (float)(rand() % 60);
        CreateJoint(BITMAP_2LINE_GHOST, Position, o->Position, o->Angle, 0, o, 20.f, o->PKKey, 0,
                    o->m_bySkillSerialNum);
    }
    if (c == Hero && SelectedCharacter >= 0 && SelectedCharacter < MAX_CHARACTERS_CLIENT)
    {
        vec3_t     Pos;
        CHARACTER* sc = &CharactersClient[SelectedCharacter];
        VectorCopy(sc->Object.Position, Pos);
        CreateBomb(Pos, true, 6);
    }
    PlayBuffer(SOUND_SKILL_CAOTIC);
}

void SendKnightChaoticStrike(const KnightCast& cast)
{
    const auto& [c, o, Skill, Distance] = cast;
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
        if (g_MovementSkill.m_iTarget >= 0 && g_MovementSkill.m_iTarget < MAX_CHARACTERS_CLIENT)
        {
            TKey = getTargetCharacterKey(c, g_MovementSkill.m_iTarget);
            if (TKey == 0xffff)
            {
                CHARACTER* st = &CharactersClient[g_MovementSkill.m_iTarget];
                TKey          = st->Key;
            }
        }
        SendRequestMagicContinue(Skill, (c->PositionX), (c->PositionY), ((o->Angle[2] / 360.f) * 255),
                                 byValue, angle, TKey, 0);
        SetAttackSpeed();
        c->Movement = 0;

        if (c->Helper.Type == MODEL_HORN_OF_FENRIR)
        {
            SetAction(o, PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE);
        }
        else if ((c->Helper.Type >= MODEL_HORN_OF_UNIRIA) && (c->Helper.Type <= MODEL_DARK_HORSE_ITEM))
        {
            SetAction(o, PLAYER_ATTACK_RIDE_STRIKE);
        }
        else
        {
            SetAction(o, PLAYER_ATTACK_STRIKE);
        }

        PlayKnightChaoticImpact(cast);
    }
    else
    {
        if (PathFinding2(c->PositionX, c->PositionY, TargetX, TargetY, &c->Path, Distance))
        {
            c->Movement = true;
        }
    }
}

void SendKnightFlameStrike(const KnightCast& cast)
{
    const auto& [c, o, Skill, Distance] = cast;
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
        SendRequestMagicContinue(Skill, (c->PositionX), (c->PositionY), ((o->Angle[2] / 360.f) * 255),
                                 byValue, angle, TKey, 0);
        SetAttackSpeed();
        SetAction(o, PLAYER_SKILL_FLAMESTRIKE);
        c->Movement = 0;
        //c->AttackTime = 15;
    }
}

void SendKnightGiganticStorm(const KnightCast& cast)
{
    const auto& [c, o, Skill, Distance] = cast;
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
        SendRequestMagicContinue(Skill, (c->PositionX), (c->PositionY), ((o->Angle[2] / 360.f) * 255),
                                 byValue, angle, TKey, 0);
        SetAttackSpeed();
        SetAction(o, PLAYER_SKILL_GIGANTICSTORM);
        c->Movement = 0;
    }
}

void SendKnightFireScream(const KnightCast& cast)
{
    const auto& [c, o, Skill, Distance] = cast;
    if (CheckTile(c, o, Distance))
    {
        int  TargetX = (int)(c->TargetPosition[0] / TERRAIN_SCALE);
        int  TargetY = (int)(c->TargetPosition[1] / TERRAIN_SCALE);
        BYTE byValue = GetDestValue((c->PositionX), (c->PositionY), TargetX, TargetY);

        BYTE pos =
            CalcTargetPos(o->Position[0], o->Position[1], c->TargetPosition[0], c->TargetPosition[1]);
        WORD TKey = 0xffff;
        if (g_MovementSkill.m_iTarget != -1)
        {
            TKey = getTargetCharacterKey(c, g_MovementSkill.m_iTarget);
        }
        o->Angle[2] = CreateAngle2D(o->Position, c->TargetPosition);
        CheckClientArrow(o);
        SendRequestMagicContinue(Skill, (c->PositionX), (c->PositionY),
                                 (BYTE)(o->Angle[2] / 360.f * 256.f), byValue, pos, TKey, 0);

        SetAttackSpeed();
        {
            if ((c->Helper.Type >= MODEL_HORN_OF_UNIRIA && c->Helper.Type <= MODEL_DARK_HORSE_ITEM) &&
                !c->SafeZone)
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
        }
        c->Movement = 0;
    }
    else
    {
        Attacking = -1;
    }
}

void SendKnightMountStrike(const KnightCast& cast)
{
    const auto& [c, o, Skill, Distance] = cast;
    if (Skill != AT_SKILL_THUNDER_STRIKE && (c->Helper.Type != MODEL_DARK_HORSE_ITEM || c->SafeZone))
        return;
    if (CheckTile(c, o, Distance))
    {
        int  TargetX = (int)(c->TargetPosition[0] / TERRAIN_SCALE);
        int  TargetY = (int)(c->TargetPosition[1] / TERRAIN_SCALE);
        BYTE byValue = GetDestValue((c->PositionX), (c->PositionY), TargetX, TargetY);

        BYTE pos =
            CalcTargetPos(o->Position[0], o->Position[1], c->TargetPosition[0], c->TargetPosition[1]);
        WORD TKey = 0xffff;
        if (g_MovementSkill.m_iTarget != -1)
        {
            TKey = getTargetCharacterKey(c, g_MovementSkill.m_iTarget);
        }
        o->Angle[2] = CreateAngle2D(o->Position, c->TargetPosition);
        SendRequestMagicContinue(Skill, (c->PositionX), (c->PositionY),
                                 (BYTE)(o->Angle[2] / 360.f * 256.f), byValue, pos, TKey, 0);
        SetAttackSpeed();

        if (Skill == AT_SKILL_THUNDER_STRIKE)
        {
            if (c->Helper.Type == MODEL_DARK_HORSE_ITEM && !c->SafeZone)
            {
                SetAction(o, PLAYER_ATTACK_RIDE_ATTACK_FLASH);
            }
            else if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone)
            {
                SetAction(o, PLAYER_FENRIR_ATTACK_DARKLORD_FLASH);
            }
            else
            {
                SetAction(o, PLAYER_SKILL_FLASH);
            }
        }
        else if (Skill == AT_SKILL_EARTHSHAKE || Skill == AT_SKILL_EARTHSHAKE_STR ||
                 Skill == AT_SKILL_EARTHSHAKE_MASTERY)
        {
            SetAction(o, PLAYER_ATTACK_DARKHORSE);
            PlayBuffer(SOUND_EARTH_QUAKE);
        }
        c->Movement = 0;
    }
    else
    {
        Attacking = -1;
    }
}

void SendKnightRagefulBlow(const KnightCast& cast)
{
    const auto& [c, o, Skill, Distance] = cast;
    o->Angle[2] = CreateAngle2D(o->Position, c->TargetPosition);

    int TargetX = (int)(c->TargetPosition[0] / TERRAIN_SCALE);
    int TargetY = (int)(c->TargetPosition[1] / TERRAIN_SCALE);

    if (CheckTile(c, o, Distance))
    {
        BYTE pos =
            CalcTargetPos(o->Position[0], o->Position[1], c->TargetPosition[0], c->TargetPosition[1]);
        WORD TKey = 0xffff;
        if (g_MovementSkill.m_iTarget != -1)
        {
            TKey = getTargetCharacterKey(c, g_MovementSkill.m_iTarget);
        }
        SendRequestMagicContinue(Skill, (c->PositionX), (c->PositionY),
                                 (BYTE)(o->Angle[2] / 360.f * 256.f), 0, pos, TKey, 0);
        SetAction(o, PLAYER_ATTACK_SKILL_FURY_STRIKE);
        c->Movement = 0;
    }
    else
    {
        Attacking = -1;
    }
}

void SendKnightDestruction(const KnightCast& cast)
{
    const auto& [c, o, Skill, Distance] = cast;
    o->Angle[2] = CreateAngle2D(o->Position, c->TargetPosition);

    int TargetX = (int)(c->TargetPosition[0] / TERRAIN_SCALE);
    int TargetY = (int)(c->TargetPosition[1] / TERRAIN_SCALE);
    if (CheckTile(c, o, Distance))
    {
        BYTE pos =
            CalcTargetPos(o->Position[0], o->Position[1], c->TargetPosition[0], c->TargetPosition[1]);
        WORD TKey = 0xffff;
        if (g_MovementSkill.m_iTarget != -1)
        {
            TKey = getTargetCharacterKey(c, g_MovementSkill.m_iTarget);
        }
        SendRequestMagicContinue(Skill, TargetX, TargetY, (BYTE)(o->Angle[2] / 360.f * 256.f), 0, pos,
                                 TKey, 0);
        SetAction(o, PLAYER_SKILL_BLOW_OF_DESTRUCTION);
        c->Movement = 0;
    }
    else
    {
        Attacking = -1;
    }
}

void SendKnightPlasmaStorm(const KnightCast& cast)
{
    const auto& [c, o, Skill, Distance] = cast;
    int TargetX = (int)(c->TargetPosition[0] / TERRAIN_SCALE);
    int TargetY = (int)(c->TargetPosition[1] / TERRAIN_SCALE);
    if (CheckTile(c, o, Distance))
    {
        BYTE pos =
            CalcTargetPos(o->Position[0], o->Position[1], c->TargetPosition[0], c->TargetPosition[1]);
        WORD TKey = 0xffff;
        if (g_MovementSkill.m_iTarget != -1)
        {
            o->Angle[2] = CreateAngle2D(o->Position, c->TargetPosition);

            gSkillManager.CheckSkillDelay(Hero->CurrentSkill);

            TKey                    = getTargetCharacterKey(c, g_MovementSkill.m_iTarget);
            c->m_iFenrirSkillTarget = g_MovementSkill.m_iTarget;
            SendRequestMagicContinue(Skill, (c->PositionX), (c->PositionY),
                                     (BYTE)(o->Angle[2] / 360.f * 256.f), 0, pos, TKey,
                                     &o->m_bySkillSerialNum);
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

bool DispatchKnightSkill(const KnightCast& cast)
{
    const auto& [c, o, Skill, Distance] = cast;
    switch (Skill)
    {
        case AT_SKILL_TWISTING_SLASH:
        case AT_SKILL_TWISTING_SLASH_STR:
        case AT_SKILL_TWISTING_SLASH_STR_MG:
        case AT_SKILL_TWISTING_SLASH_MASTERY:
            SendKnightTwistingSlash(cast);
            break;
        case AT_SKILL_FIRE_SLASH:
        case AT_SKILL_FIRE_SLASH_STR:
            SendKnightFireSlash(cast);
            break;
        case AT_SKILL_POWER_SLASH:
        case AT_SKILL_POWER_SLASH_STR:
            SendKnightPowerSlash(cast);
            break;
        case AT_SKILL_CHAOTIC_DISEIER:
            SendKnightChaoticStrike(cast);
            break;
        case AT_SKILL_FLAME_STRIKE:
            SendKnightFlameStrike(cast);
            break;
        case AT_SKILL_GIGANTIC_STORM:
            SendKnightGiganticStorm(cast);
            break;
        case AT_SKILL_PARTY_TELEPORT:
            if (gMapManager.IsCursedTemple() && !g_pMyInventory->IsItem(ITEM_POTION + 64, true))
            {
                return false;
            }
            SendRequestMagic(Skill, HeroKey);
            c->Movement = 0;
            break;
        case AT_SKILL_ADD_CRITICAL:
        case AT_SKILL_ADD_CRITICAL_STR1:
        case AT_SKILL_ADD_CRITICAL_STR2:
        case AT_SKILL_ADD_CRITICAL_STR3:
            SendRequestMagic(Skill, HeroKey);
            c->Movement = 0;
            break;
        case AT_SKILL_BRAND_OF_SKILL:
            SendRequestMagic(Skill, HeroKey);
            c->Movement = 0;
            break;
        case AT_SKILL_FIRE_SCREAM:
        case AT_SKILL_FIRE_SCREAM_STR:
            SendKnightFireScream(cast);
            break;
        case AT_SKILL_EARTHSHAKE:
        case AT_SKILL_EARTHSHAKE_STR:
        case AT_SKILL_EARTHSHAKE_MASTERY:
        case AT_SKILL_THUNDER_STRIKE:
            SendKnightMountStrike(cast);
            break;
        case AT_SKILL_SWELL_LIFE:
        case AT_SKILL_SWELL_LIFE_STR:
        case AT_SKILL_SWELL_LIFE_PROFICIENCY:
            SendRequestMagic(Skill, HeroKey);
            SetAction(o, PLAYER_SKILL_VITALITY);
            c->Movement = 0;
            break;
        case AT_SKILL_RAGEFUL_BLOW:
        case AT_SKILL_RAGEFUL_BLOW_STR:
        case AT_SKILL_RAGEFUL_BLOW_MASTERY:
            SendKnightRagefulBlow(cast);
            break;
        case AT_SKILL_STRIKE_OF_DESTRUCTION:
        case AT_SKILL_STRIKE_OF_DESTRUCTION_STR:
            SendKnightDestruction(cast);
            break;
        case AT_SKILL_PLASMA_STORM_FENRIR:
            SendKnightPlasmaStorm(cast);
            break;
    }
    return true;
}
}

void AttackKnight(CHARACTER* c, ActionSkillType Skill, float Distance)
{
    const int ClassIndex = gCharacterManager.GetBaseClass(c->Class);
    int iMana, iSkillMana;
    gSkillManager.GetSkillInformation(Skill, 1, NULL, &iMana, NULL, &iSkillMana);

    const int iTypeL = CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT].Type;
    const int iTypeR = CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT].Type;
    if (KnightWeaponPermitsSkill(Skill, iTypeL, iTypeR) &&
        KnightCanAffordSkill(Skill, ClassIndex, iMana, iSkillMana, KnightMapPermitsSkill(Skill)) &&
        !DispatchKnightSkill({c, &c->Object, Skill, Distance}))
        return;

    c->SkillSuccess = true;
}
}
