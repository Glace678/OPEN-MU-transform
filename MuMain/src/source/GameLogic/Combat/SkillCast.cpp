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
bool UseSkillRagePosition(CHARACTER* pCha)
{
    OBJECT* pObj = &pCha->Object;

    if (pObj->CurrentAction == PLAYER_SKILL_GIANTSWING || pObj->CurrentAction == PLAYER_SKILL_STAMP ||
        pObj->CurrentAction == PLAYER_SKILL_DRAGONKICK)
    {
        if (g_CMonkSystem.IsConsecutiveAtt(pObj->AnimationFrame))
        {
            int iSkill = g_MovementSkill.m_bMagic ? CharacterAttribute->Skill[g_MovementSkill.m_iSkill]
                                                  : g_MovementSkill.m_iSkill;
            return g_CMonkSystem.SendAttackPacket(pCha, g_MovementSkill.m_iTarget, iSkill);
        }

        if (pObj->CurrentAction == PLAYER_SKILL_STAMP && pObj->AnimationFrame >= 2.0f)
        {
            pObj->m_sTargetIndex = g_MovementSkill.m_iTarget;
            g_CMonkSystem.RageCreateEffect(pObj, AT_SKILL_BEAST_UPPERCUT);
        }
    }
    else if (pObj->CurrentAction == PLAYER_SKILL_DARKSIDE_READY)
    {
        int AttTime = (int)(2.5f / Models[pObj->Type].Actions[PLAYER_SKILL_DARKSIDE_READY].PlaySpeed);
        if (pCha->AttackTime >= AttTime)
        {
            if (g_CMonkSystem.SendDarksideAtt(pObj))
            {
                pCha->AttackTime = 1;
                return true;
            }
        }
        return false;
    }
    else if (pObj->CurrentAction == PLAYER_SKILL_THRUST)
    {
        pObj->Angle[2]       = CreateAngle2D(pObj->Position, pCha->TargetPosition);
        pObj->m_sTargetIndex = g_MovementSkill.m_iTarget;
    }
    else
    {
        g_CMonkSystem.InitConsecutiveState();
        g_CMonkSystem.InitEffectOnce();
    }
    return false;
}
}
