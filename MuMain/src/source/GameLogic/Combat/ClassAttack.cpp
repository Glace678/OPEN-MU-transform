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
void AttackCommon(CHARACTER* c, int Skill, float Distance)
{
    OBJECT* o = &c->Object;

    int ClassIndex = gCharacterManager.GetBaseClass(c->Class);

    int iMana, iSkillMana;
    gSkillManager.GetSkillInformation(Skill, 1, NULL, &iMana, NULL, &iSkillMana);

    if (o->Type == MODEL_PLAYER)
    {
        bool Success = true;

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
        if (Success && iEnergy > (CharacterAttribute->Energy + CharacterAttribute->AddEnergy))
        {
            Success = false;
        }

        switch (Skill)
        {
            case AT_SKILL_STUN: {
                //	                        if ( CheckTile( c, o, Distance ) )
                {
                    o->Angle[2] = CreateAngle2D(o->Position, c->TargetPosition);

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
                    SendRequestMagicContinue(Skill, (c->PositionX), (c->PositionY), (BYTE)(o->Angle[2] / 360.f * 256.f),
                                             byValue, pos, TKey, 0);
                    SetAttackSpeed();

                    if (c->Helper.Type == MODEL_DARK_HORSE_ITEM && !c->SafeZone)
                    {
                        SetAction(o, PLAYER_ATTACK_RIDE_ATTACK_MAGIC);
                    }
                    else if (c->Helper.Type == MODEL_HORN_OF_UNIRIA && !c->SafeZone)
                    {
                        SetAction(o, PLAYER_SKILL_RIDER);
                    }
                    else if (c->Helper.Type == MODEL_HORN_OF_DINORANT && !c->SafeZone)
                    {
                        SetAction(o, PLAYER_SKILL_RIDER_FLY);
                    }
                    else if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone)
                    {
                        SetAction(o, PLAYER_FENRIR_ATTACK_MAGIC);
                    }
                    else
                    {
                        SetAction(o, PLAYER_SKILL_VITALITY);
                    }
                    c->Movement = 0;
                }
            }
            break;

            case AT_SKILL_REMOVAL_STUN: {
                if (SelectedCharacter == -1)
                {
                    SendRequestMagic(Skill, HeroKey);
                }
                else
                {
                    SendRequestMagic(Skill, CharactersClient[SelectedCharacter].Key);
                }

                if (c->Helper.Type == MODEL_DARK_HORSE_ITEM && !c->SafeZone)
                {
                    SetAction(o, PLAYER_ATTACK_RIDE_ATTACK_MAGIC);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_UNIRIA && !c->SafeZone)
                {
                    SetAction(o, PLAYER_SKILL_RIDER);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_DINORANT && !c->SafeZone)
                {
                    SetAction(o, PLAYER_SKILL_RIDER_FLY);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone)
                {
                    SetAction(o, PLAYER_FENRIR_ATTACK_MAGIC);
                }
                else
                {
                    SetAction(o, PLAYER_ATTACK_REMOVAL);
                }
                c->Movement = 0;
            }
            break;

            case AT_SKILL_MANA:
                if (SelectedCharacter == -1)
                {
                    SendRequestMagic(Skill, HeroKey);
                }
                else
                {
                    SendRequestMagic(Skill, CharactersClient[SelectedCharacter].Key);
                }

                if (c->Helper.Type == MODEL_DARK_HORSE_ITEM && !c->SafeZone)
                {
                    SetAction(o, PLAYER_ATTACK_RIDE_ATTACK_MAGIC);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_UNIRIA && !c->SafeZone)
                {
                    SetAction(o, PLAYER_SKILL_RIDER);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_DINORANT && !c->SafeZone)
                {
                    SetAction(o, PLAYER_SKILL_RIDER_FLY);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone)
                {
                    SetAction(o, PLAYER_FENRIR_ATTACK_MAGIC);
                }
                else
                    SetAction(o, PLAYER_SKILL_VITALITY);
                c->Movement = 0;
                break;

            case AT_SKILL_INVISIBLE:

                if (SelectedCharacter == -1)
                {
                    SendRequestMagic(Skill, HeroKey);
                }
                else
                {
                    if (CharactersClient[SelectedCharacter].Object.Kind == KIND_PLAYER)
                        SendRequestMagic(Skill, CharactersClient[SelectedCharacter].Key);
                }

                if (c->Helper.Type == MODEL_DARK_HORSE_ITEM && !c->SafeZone)
                {
                    SetAction(o, PLAYER_ATTACK_RIDE_ATTACK_MAGIC);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_UNIRIA && !c->SafeZone)
                {
                    SetAction(o, PLAYER_SKILL_RIDER);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_DINORANT && !c->SafeZone)
                {
                    SetAction(o, PLAYER_SKILL_RIDER_FLY);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone)
                {
                    SetAction(o, PLAYER_FENRIR_ATTACK_MAGIC);
                }
                else
                    SetAction(o, PLAYER_SKILL_VITALITY);
                c->Movement = 0;
                break;

            case AT_SKILL_REMOVAL_INVISIBLE:
                if (SelectedCharacter == -1)
                {
                    SendRequestMagic(Skill, HeroKey);
                }
                else
                {
                    SendRequestMagic(Skill, CharactersClient[SelectedCharacter].Key);
                }

                if (c->Helper.Type == MODEL_DARK_HORSE_ITEM && !c->SafeZone)
                {
                    SetAction(o, PLAYER_ATTACK_RIDE_ATTACK_MAGIC);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_UNIRIA && !c->SafeZone)
                {
                    SetAction(o, PLAYER_SKILL_RIDER);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_DINORANT && !c->SafeZone)
                {
                    SetAction(o, PLAYER_SKILL_RIDER_FLY);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone)
                {
                    SetAction(o, PLAYER_FENRIR_ATTACK_MAGIC);
                }
                else
                    SetAction(o, PLAYER_ATTACK_REMOVAL);
                c->Movement = 0;
                break;

            case AT_SKILL_REMOVAL_BUFF:

                if (SelectedCharacter == -1)
                {
                    SendRequestMagic(Skill, HeroKey);
                }
                else
                {
                    SendRequestMagic(Skill, CharactersClient[SelectedCharacter].Key);
                }

                if (c->Helper.Type == MODEL_DARK_HORSE_ITEM && !c->SafeZone)
                {
                    SetAction(o, PLAYER_ATTACK_RIDE_ATTACK_MAGIC);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_UNIRIA && !c->SafeZone)
                {
                    SetAction(o, PLAYER_SKILL_RIDER);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_DINORANT && !c->SafeZone)
                {
                    SetAction(o, PLAYER_SKILL_RIDER_FLY);
                }
                else if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone)
                {
                    SetAction(o, PLAYER_FENRIR_ATTACK_MAGIC);
                }
                else
                    SetAction(o, PLAYER_SKILL_VITALITY);
                c->Movement = 0;
                break;
        }
    }
    c->SkillSuccess = true;
}
}
