// 职责：单体与范围技能表现。
// 契约：只在主线程消费已校验的消息，保持既有处理顺序。
#include "stdafx.h"
#include "Network/Server/PacketFeedback.h"
#include "Network/Server/CastleSiegePackets.h"
#include "Network/Server/GuildPackets.h"
#include "Network/Server/PacketText.h"
#include "UI/Chat/Chat.h"
#include <algorithm>
#include <cstdlib>
#include <memory>
#include "UI/Legacy/UIManager.h"
#include "Guild/GuildCache.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "UI/Chat/Whisper.h"
#include "Core/Input/ImeInput.h"
#include "Core/Input/GamepadService.h"
#include "Core/Haptics/ClientCombatFeedback.h"
#include "Core/Haptics/CombatFeedback.h"
#include "Network/Server/WSclient.h"
#include "UI/NewUI/HUD/Notices.h"
#include "UI/NewUI/HUD/ServerNoticeLocalization.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Pathing/ZzzPath.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Scenes/SceneCore.h"
#include "Network/Reconnect/ReconnectManager.h"
#include "Network/Login/LocalAutoLogin.h"
#include "Network/Login/LocalLoginCredentials.h"
#include "Network/Server/PacketBoundsGuards.h"
#include "I18N/All.h"

#include "Audio/DSPlaySound.h"

#include "GameLogic/Events/MatchEvent.h"
#include "Engine/AI/GOBoid.h"
#include "GameLogic/Quests/CSQuest.h"
#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "GameLogic/NPCs/npcBreeder.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "GameLogic/Pets/w_PetProcess.h"
#include "Network/Server/CSMapServer.h"
#include "Network/Server/ServerResultHapticPolicy.h"
#include "Network/Server/CombatHapticPolicy.h"
#include "Network/Server/GameplayCueTypes.h"
#include "Core/Platform/PlatformDetect.h"
#include "Network/Server/SoloCashShopPackets.h"
#include "Network/Server/MerchantPricePackets.h"
#include "Network/Server/TravelQuoteCache.h"
#include "Network/Server/SoloBudgetSheet.h"
#include "Network/Server/ChronicleReader.h"
#include "Network/Server/SoloItemSheet.h"
#include "Network/Server/ItemWireLayout.h"
#include "Network/Server/PacketDispatchPolicy.h"
#include "Data/GameConfig/GameConfig.h"
#include "GameLogic/NPCs/npcGateSwitch.h"
#include "GameLogic/Items/CComGem.h"
#include "GameLogic/Items/InventoryUtils.h"
#include "UI/Legacy/UIMapName.h"  // rozy
#include "GameLogic/Commands/ChatCommandCatalog.h"
#include "UI/Legacy/UIMng.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Character/CSParts.h"
#include "Engine/Physics/PhysicsManager.h"
#include "GameLogic/Events/Event.h"
#include "GameLogic/Items/MixMgr.h"
#include "World/MapInfra/MapManager.h"
#include "UI/Legacy/UIGuardsMan.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Dialogs/NewUICommonMessageBox.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "UI/NewUI/Inventory/NewUIInventoryCtrl.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "GameLogic/Skills/SummonSystem.h"
#include "GameLogic/Skills/SkillManager.h"

#include "Character/CharacterManager.h"

#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
#include "GameShop/InGameShopSystem.h"
#include "GameShop/MsgBoxIGSCommon.h"
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM

#include "World/MapInfra/w_MapHeaders.h"

#include "World/MapInfra/PortalMgr.h"
#include "GameLogic/Combat/DuelMgr.h"

#include "GameLogic/Social/GambleSystem.h"
#include "GameLogic/Quests/QuestMng.h"
#include "Scenes/SceneCommon.h"
#ifdef PBG_ADD_SECRETBUFF
#include "FatigueTimeSystem.h"
#endif  //PBG_ADD_SECRETBUFF
#include <codecvt>
#include <cwchar>
#include <limits>

#include "ServerListManager.h"
#include "GameLogic/Social/MonkSystem.h"

#include "Dotnet/Connection.h"

#include "MUHelper/MuHelper.h"
#include "PacketDomainHandlers.h"

namespace
{
struct TargetedMagicVisual
{
    CHARACTER* caster;
    CHARACTER* target;
    WORD skill;
    int targetIndex;
};

template<class Visual>
struct SkillVisualRoute
{
    WORD skill;
    void (*apply)(const Visual&);
};

template<class Visual, std::size_t Count>
consteval auto BuildSkillVisualRoutes(const SkillVisualRoute<Visual> (&routes)[Count])
{
    using Handler = void (*)(const Visual&);
    std::array<Handler, MAX_SKILLS> handlers{};
    for (const auto& route : routes)
    {
        if (route.skill >= handlers.size() || handlers[route.skill])
            throw "invalid or duplicate skill visual route";
        handlers[route.skill] = route.apply;
    }
    return handlers;
}

void ApplyTargetedMonsterSummonVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto targetObject = &visual.target->Object;
    switch (visual.skill)
    {
        case AT_SKILL_MONSTER_SUMMON:
            SetPlayerAttack(caster);
            break;
        case AT_SKILL_RECOVER: {
            OBJECT* o = casterObject;
            vec3_t  Light, Position, P, dp;
            vec3_t  vFirePosition;

            float Matrix[3][4];

            if (caster != Hero)
            {
                Vector(0.f, -220.f, 130.f, P);
                AngleMatrix(o->Angle, Matrix);
                VectorRotate(P, Matrix, dp);
                VectorAdd(dp, o->Position, Position);
                Vector(0.7f, 0.6f, 0.f, Light);
                CreateEffect(BITMAP_IMPACT, Position, o->Angle, Light, 0, o);
                SetAction(o, PLAYER_RECOVER_SKILL);
                caster->AttackTime = 1;
            }

            o = targetObject;

            Vector(0.4f, 0.6f, 1.f, Light);
            Vector(0.f, 0.f, 0.f, P);
            AngleMatrix(o->Angle, Matrix);
            VectorRotate(P, Matrix, dp);
            VectorAdd(dp, o->Position, Position);
            Position[2] += 130;
            VectorCopy(o->Position, Position);
            for (int i = 0; i < 19; ++i)
            {
                CreateJoint(BITMAP_FLARE, Position, Position, o->Angle, 47, o, 40, 2);
            }
            Vector(0.3f, 0.2f, 0.1f, Light);
            CreateEffect(MODEL_SUMMON, Position, o->Angle, Light, 0);
            CreateEffect(BITMAP_TWLIGHT, Position, o->Angle, Light, 0);
            CreateEffect(BITMAP_TWLIGHT, Position, o->Angle, Light, 1);
            CreateEffect(BITMAP_TWLIGHT, Position, o->Angle, Light, 2);

            if (o->Type >= 0 && o->Type < MAX_MODELS && Models[o->Type].NumBones > 0)
            {
                int iNumBones = Models[o->Type].NumBones;
                for (int i = 0; i < 2; ++i)
                {
                    Models[o->Type].TransformByObjectBone(vFirePosition, o, rand() % iNumBones);
                    CreateEffect(BITMAP_FLARE, vFirePosition, o->Angle, Light, 3);
                }
            }
        }

        break;
        case AT_SKILL_MONSTER_MAGIC_DEF:
            caster->AttackTime = 1;
            g_CharacterRegisterBuff(casterObject, eBuff_WizDefense);
            SetPlayerAttack(caster);
            break;

        case AT_SKILL_MONSTER_PHY_DEF:
            caster->AttackTime = 1;
            g_CharacterRegisterBuff(casterObject, eBuff_Defense);
            SetPlayerAttack(caster);
            break;
    }
}

void ApplyTargetedHealingVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    switch (visual.skill)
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
#ifdef ADD_ELF_SUMMON
        case AT_SKILL_SUMMON + 7:
#endif  // ADD_ELF_SUMMON
            if (caster->MonsterIndex != MONSTER_DARK_PHOENIX)
            {
                PlayBuffer(SOUND_SKILL_DEFENSE);
            }
        case AT_SKILL_SOUL_BARRIER:
        case AT_SKILL_SOUL_BARRIER_STR:
        case AT_SKILL_SOUL_BARRIER_PROFICIENCY:
            if (caster != Hero)
            {
                SetPlayerMagic(caster);
                casterObject->AnimationFrame = 0;
            }
            caster->AttackTime = 1;
            break;
    }
}

void ApplyTargetedLightningVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto target = visual.target;
    const auto targetObject = &visual.target->Object;
    switch (visual.skill)
    {
        case AT_SKILL_LIGHTNING:
        case AT_SKILL_LIGHTNING_STR:
        case AT_SKILL_LIGHTNING_STR_MG:
            if (casterObject->Type != MODEL_QUEEN_BEE)
                PlayBuffer(SOUND_THUNDER01);
            if (targetObject->CurrentAction == PLAYER_POSE1 || targetObject->CurrentAction == PLAYER_POSE_FEMALE1 ||
                targetObject->CurrentAction == PLAYER_SIT1 || targetObject->CurrentAction == PLAYER_SIT_FEMALE1)
                SetPlayerStop(target);
        case AT_SKILL_FIREBALL:
        case AT_SKILL_METEO:
        case AT_SKILL_ICE:
        case AT_SKILL_ICE_STR:
        case AT_SKILL_ICE_STR_MG:
        case AT_SKILL_ENERGYBALL:
        case AT_SKILL_POWERWAVE:
        case AT_SKILL_POISON:
        case AT_SKILL_POISON_STR:
        case AT_SKILL_FLAME:
        case AT_SKILL_FLAME_STR:
        case AT_SKILL_FLAME_STR_MG:
            if (caster != Hero)
            {
                if (casterObject->Type == MODEL_PLAYER)
                {
                    SetPlayerMagic(caster);
                    casterObject->AnimationFrame = 0;
                }
                else
                {
                    SetPlayerAttack(caster);
                    casterObject->AnimationFrame = 0;
                }
            }
            caster->AttackTime = 1;
            break;

        case AT_SKILL_TELEPORT_ALLY:
            CreateTeleportBegin(targetObject);
            CreateTeleportEnd(casterObject);

            PlayBuffer(SOUND_TELEKINESIS, casterObject);
            break;

        case AT_SKILL_TELEPORT:
            if (gMapManager.WorldActive == WD_39KANTURU_3RD && casterObject->Type == MODEL_DARK_SKULL_SOLDIER_5)
            {
                vec3_t Light;
                Vector(1.0f, 1.0f, 1.0f, Light);
                casterObject->AlphaTarget = 0.f;
                CreateEffect(BITMAP_SPARK + 1, casterObject->Position, casterObject->Angle, Light);
                CreateEffect(BITMAP_SPARK + 1, casterObject->Position, casterObject->Angle, Light);
                PlayBuffer(SOUND_KANTURU_3RD_NIGHTMARE_TELE);
            }
            else
                CreateTeleportBegin(casterObject);
            break;
    }
}

void ApplyTargetedForceVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    switch (visual.skill)
    {
        case AT_SKILL_FORCE:
        case AT_SKILL_FORCE_WAVE:
        case AT_SKILL_FORCE_WAVE_STR:
            if ((caster->Helper.Type >= MODEL_HORN_OF_UNIRIA &&
                 caster->Helper.Type <= MODEL_DARK_HORSE_ITEM) && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_ATTACK_RIDE_STRIKE);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_FENRIR && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE);
            }
            else
            {
                SetAction(casterObject, PLAYER_ATTACK_STRIKE);
            }
            caster->AttackTime = 1;
            PlayBuffer(SOUND_SKILL_SWORD1);
            break;
        case AT_SKILL_FIREBURST:
        case AT_SKILL_FIREBURST_STR:
        case AT_SKILL_FIREBURST_MASTERY:
            if ((caster->Helper.Type >= MODEL_HORN_OF_UNIRIA &&
                 caster->Helper.Type <= MODEL_DARK_HORSE_ITEM) && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_ATTACK_RIDE_STRIKE);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_FENRIR && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE);
            }
            else
            {
                SetAction(casterObject, PLAYER_ATTACK_STRIKE);
            }
            caster->AttackTime = 1;
            PlayBuffer(SOUND_ATTACK_FIRE_BUST);
            break;

        case AT_SKILL_FALLING_SLASH:
        case AT_SKILL_FALLING_SLASH_STR:
            SetAction(casterObject,
                      static_cast<int>(PLAYER_ATTACK_SKILL_SWORD1) + AT_SKILL_FALLING_SLASH - AT_SKILL_FALLING_SLASH);
            caster->AttackTime = 1;
            PlayBuffer(SOUND_SKILL_SWORD1);
            break;

        case AT_SKILL_LUNGE:
        case AT_SKILL_LUNGE_STR:
            SetAction(casterObject,
                      static_cast<int>(PLAYER_ATTACK_SKILL_SWORD1) + AT_SKILL_LUNGE - AT_SKILL_FALLING_SLASH);
            caster->AttackTime = 1;
            PlayBuffer(SOUND_SKILL_SWORD2);
            break;

        case AT_SKILL_UPPERCUT:
            SetAction(casterObject,
                      static_cast<int>(PLAYER_ATTACK_SKILL_SWORD1) + AT_SKILL_UPPERCUT - AT_SKILL_FALLING_SLASH);
            caster->AttackTime = 1;
            PlayBuffer(SOUND_SKILL_SWORD3);
            break;
    }
}

void ApplyTargetedCycloneVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    switch (visual.skill)
    {
        case AT_SKILL_CYCLONE:
        case AT_SKILL_CYCLONE_STR:
        case AT_SKILL_CYCLONE_STR_MG:
            SetAction(casterObject,
                      static_cast<int>(PLAYER_ATTACK_SKILL_SWORD1) + AT_SKILL_CYCLONE - AT_SKILL_FALLING_SLASH);
            caster->AttackTime = 1;
            PlayBuffer(SOUND_SKILL_SWORD4);
            break;

        case AT_SKILL_SLASH:  //베기
        case AT_SKILL_SLASH_STR:
            if (caster->SwordCount % 2 == 0)
            {
                SetAction(casterObject,
                      static_cast<int>(PLAYER_ATTACK_SKILL_SWORD1) + AT_SKILL_SLASH - AT_SKILL_FALLING_SLASH);
            }
            else
            {
                SetAction(casterObject, PLAYER_ATTACK_TWO_HAND_SWORD1 + 2);
                //SetAction(casterObject,PLAYER_ATTACK_TWO_HAND_SWORD1+caster->SwordCount%3);
            }
            caster->SwordCount++;
            caster->AttackTime = 1;
            PlayBuffer(SOUND_SKILL_SWORD4);
            break;
        case AT_SKILL_POWER_SLASH:
        case AT_SKILL_POWER_SLASH_STR:
            SetAction(casterObject, PLAYER_ATTACK_TWO_HAND_SWORD_TWO);
            caster->AttackTime = 1;
            PlayBuffer(SOUND_SKILL_SWORD4);
            break;

        case AT_SKILL_IMPALE:  // 창찌르기
            if (caster->Helper.Type == MODEL_HORN_OF_FENRIR)
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_SPEAR);
            else
                SetAction(casterObject, PLAYER_ATTACK_SKILL_SPEAR);
            caster->AttackTime = 1;
            break;
        case AT_SKILL_DEATHSTAB:
        case AT_SKILL_DEATHSTAB_STR:
            SetAction(casterObject, PLAYER_ATTACK_DEATHSTAB);
            if (caster != Hero && casterObject->Type == MODEL_PLAYER)
            {
                casterObject->AnimationFrame = 0;
            }
            caster->AttackTime = 1;
            break;
        case AT_SKILL_TRIPLE_SHOT:
        case AT_SKILL_TRIPLE_SHOT_STR:
        case AT_SKILL_TRIPLE_SHOT_MASTERY:
            SetPlayerBow(caster);
            caster->AttackTime = 1;
            break;
        case AT_SKILL_MULTI_SHOT:
            SetPlayerBow(caster);
            if (caster != Hero && casterObject->Type == MODEL_PLAYER)
            {
                casterObject->AnimationFrame = 0;
            }
            caster->AttackTime = 1;
            break;
        case AT_SKILL_BLAST_CROSSBOW4:
            SetPlayerBow(caster);
            caster->AttackTime = 1;
            break;
    }
}

void ApplyTargetedFireSlashVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto target = visual.target;
    const auto targetObject = &visual.target->Object;
    switch (visual.skill)
    {
        case AT_SKILL_FIRE_SLASH:
        case AT_SKILL_FIRE_SLASH_STR:
            if (caster->SkillSuccess)
            {
                DeleteEffect(BITMAP_SKULL, targetObject, 0);
                vec3_t Light = {1.0f, 1.f, 1.f};
                CreateEffect(BITMAP_SKULL, targetObject->Position, targetObject->Angle, Light, 0, targetObject);

                PlayBuffer(SOUND_BLOODATTACK, targetObject);
                g_CharacterRegisterBuff(targetObject, eDeBuff_Defense);
            }
            if (casterObject->Type != MODEL_PLAYER)
            {
                SetPlayerAttack(caster);
                casterObject->AnimationFrame = 0;
                caster->AttackTime     = 1;
            }
            break;

        case AT_SKILL_PENETRATION:
        case AT_SKILL_PENETRATION_STR:
            SetPlayerBow(caster);
            caster->AttackTime = 1;
            break;

        case AT_SKILL_ICE_ARROW:
        case AT_SKILL_ICE_ARROW_STR:
            SetPlayerBow(caster);
            if (caster->SkillSuccess)
            {
                DeleteEffect(MODEL_ICE, targetObject, 1);

                vec3_t Angle;
                VectorCopy(targetObject->Angle, Angle);

                CreateEffect(MODEL_ICE, targetObject->Position, Angle, targetObject->Light, 1, targetObject);

                Angle[2] += 180.f;
                CreateEffect(MODEL_ICE, targetObject->Position, Angle, targetObject->Light, 2, targetObject);

                target->Movement = false;
                SetPlayerStop(target);

                g_CharacterRegisterBuff(targetObject, eDeBuff_Harden);
            }
            caster->AttackTime = 1;
            break;

        case AT_SKILL_RUSH:
            SetAction(casterObject, PLAYER_ATTACK_RUSH);
            caster->AttackTime = 1;
            PlayBuffer(SOUND_SKILL_SWORD2);
            break;
    }
}

void ApplyTargetedJavelinVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto targetObject = &visual.target->Object;
    switch (visual.skill)
    {
        case AT_SKILL_JAVELIN:
            if (caster != Hero)
            {
                if (casterObject->Type == MODEL_PLAYER)
                {
                    SetPlayerMagic(caster);
                    casterObject->AnimationFrame = 0;
                }
            }
            casterObject->AnimationFrame = 0;
            caster->AttackTime     = 1;
            break;

        case AT_SKILL_DEATH_CANNON:
            SetAction(casterObject, PLAYER_ATTACK_DEATH_CANNON);
            casterObject->AnimationFrame = 0;
            caster->AttackTime     = 1;
            break;

        case AT_SKILL_DEEPIMPACT:
            SetPlayerHighBow(caster);
            caster->AttackTime = 1;
            break;

        case AT_SKILL_SPACE_SPLIT:
            if ((caster->Helper.Type >= MODEL_HORN_OF_UNIRIA &&
                 caster->Helper.Type <= MODEL_DARK_HORSE_ITEM) && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_ATTACK_RIDE_STRIKE);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_FENRIR && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE);
            }
            else
            {
                SetAction(casterObject, PLAYER_ATTACK_STRIKE);
            }
            caster->AttackTime = 1;
            PlayBuffer(SOUND_ATTACK_FIRE_BUST);
            break;

        case AT_SKILL_BRAND_OF_SKILL:

            g_CharacterRegisterBuff(targetObject, eBuff_AddSkill);

            if (caster->Helper.Type == MODEL_DARK_HORSE_ITEM && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_ATTACK_RIDE_ATTACK_MAGIC);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_FENRIR && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_MAGIC);
            }
            else
            {
                SetAction(casterObject, PLAYER_SKILL_HAND1);
            }
            caster->AttackTime = 1;
            break;
    }
}

void ApplyTargetedSpiralSlashVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto targetObject = &visual.target->Object;
    switch (visual.skill)
    {
        case AT_SKILL_SPIRAL_SLASH:
            SetAction(casterObject, PLAYER_ATTACK_ONE_FLASH);
            caster->AttackTime = 1;
            PlayBuffer(SOUND_SKILL_SWORD2);
            break;

        case AT_SKILL_STUN:
            if (caster->Helper.Type == MODEL_DARK_HORSE_ITEM && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_ATTACK_RIDE_ATTACK_MAGIC);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_UNIRIA && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_SKILL_RIDER);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_DINORANT && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_SKILL_RIDER_FLY);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_FENRIR && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_MAGIC);
            }
            else
            {
                SetAction(casterObject, PLAYER_SKILL_VITALITY);
            }
            caster->AttackTime = 1;
            break;

        case AT_SKILL_REMOVAL_STUN:
            if (caster->Helper.Type == MODEL_DARK_HORSE_ITEM && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_ATTACK_RIDE_ATTACK_MAGIC);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_UNIRIA && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_SKILL_RIDER);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_DINORANT && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_SKILL_RIDER_FLY);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_FENRIR && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_MAGIC);
            }
            else
            {
                SetAction(casterObject, PLAYER_ATTACK_REMOVAL);
            }

            if (caster->SkillSuccess)
            {
                UnRegisterBuff(eDeBuff_Stun, targetObject);
            }
            caster->AttackTime = 1;
            break;
    }
}

void ApplyTargetedInvisibleVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto targetObject = &visual.target->Object;
    switch (visual.skill)
    {
        case AT_SKILL_INVISIBLE:
            if (caster->Helper.Type == MODEL_DARK_HORSE_ITEM && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_ATTACK_RIDE_ATTACK_MAGIC);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_UNIRIA && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_SKILL_RIDER);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_DINORANT && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_SKILL_RIDER_FLY);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_FENRIR && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_MAGIC);
            }
            else
                SetAction(casterObject, PLAYER_SKILL_VITALITY);
            if (caster->SkillSuccess && !g_isCharacterBuff(targetObject, eBuff_Cloaking) &&
                casterObject != targetObject)
            {
                g_CharacterRegisterBuff(targetObject, eBuff_Cloaking);
            }
            caster->AttackTime = 1;
            break;

        case AT_SKILL_REMOVAL_INVISIBLE:
            if (caster->Helper.Type == MODEL_DARK_HORSE_ITEM && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_ATTACK_RIDE_ATTACK_MAGIC);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_UNIRIA && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_SKILL_RIDER);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_DINORANT && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_SKILL_RIDER_FLY);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_FENRIR && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_MAGIC);
            }
            else
                SetAction(casterObject, PLAYER_ATTACK_REMOVAL);
            if (caster->SkillSuccess)
            {
                UnRegisterBuff(eBuff_Cloaking, targetObject);
            }
            caster->AttackTime = 1;
            break;
    }
}

void ApplyTargetedManaVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto targetObject = &visual.target->Object;
    switch (visual.skill)
    {
        case AT_SKILL_MANA:
            if (caster->Helper.Type == MODEL_DARK_HORSE_ITEM && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_ATTACK_RIDE_ATTACK_MAGIC);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_UNIRIA && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_SKILL_RIDER);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_DINORANT && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_SKILL_RIDER_FLY);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_FENRIR && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_MAGIC);
            }
            else
                SetAction(casterObject, PLAYER_SKILL_VITALITY);
            if (caster->SkillSuccess)
            {
                g_CharacterRegisterBuff(casterObject, eBuff_AddMana);

                CreateEffect(MODEL_MANA_RUNE, casterObject->Position, casterObject->Angle, casterObject->Light);
            }
            caster->AttackTime = 1;
            break;

        case AT_SKILL_REMOVAL_BUFF:
            if (caster->SkillSuccess)
            {
                UnRegisterBuff(eBuff_Attack, targetObject);
                UnRegisterBuff(eBuff_Defense, targetObject);
                UnRegisterBuff(eBuff_Life, targetObject);
                UnRegisterBuff(eBuff_WizDefense, targetObject);
                UnRegisterBuff(eBuff_AddCriticalDamage, targetObject);
                UnRegisterBuff(eBuff_AddMana, targetObject);
            }
            if (caster->Helper.Type == MODEL_DARK_HORSE_ITEM && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_ATTACK_RIDE_ATTACK_MAGIC);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_UNIRIA && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_SKILL_RIDER);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_DINORANT && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_SKILL_RIDER_FLY);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_FENRIR && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_MAGIC);
            }
            else
                SetAction(casterObject, PLAYER_SKILL_VITALITY);
            caster->AttackTime = 1;
            break;
    }
}

void ApplyTargetedImproveAgVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto targetObject = &visual.target->Object;
    switch (visual.skill)
    {
        case AT_SKILL_IMPROVE_AG:
            if (!g_isCharacterBuff(targetObject, eBuff_AddAG))
            {
                DeleteEffect(BITMAP_LIGHT, targetObject, 2);
                DeleteJoint(BITMAP_JOINT_HEALING, targetObject, 9);

                CreateEffect(BITMAP_LIGHT, targetObject->Position, targetObject->Angle,
                             targetObject->Light, 2, targetObject);
            }

            g_CharacterRegisterBuff(targetObject, eBuff_AddAG);

            if (caster != Hero)
            {
                SetPlayerMagic(caster);
                casterObject->AnimationFrame = 0;
            }
            caster->AttackTime = 1;
            break;
        case AT_SKILL_ADD_CRITICAL:
            SetAttackSpeed();

            g_CharacterRegisterBuff(targetObject, eBuff_AddCriticalDamage);

            if (caster->Helper.Type == MODEL_DARK_HORSE_ITEM && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_ATTACK_RIDE_ATTACK_MAGIC);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_FENRIR && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_MAGIC);
            }
            else
            {
                SetAction(casterObject, PLAYER_SKILL_HAND1);
            }
            caster->AttackTime = 1;
            break;
        case AT_SKILL_PARTY_TELEPORT:
            if ((caster->Helper.Type >= MODEL_HORN_OF_UNIRIA &&
                 caster->Helper.Type <= MODEL_DARK_HORSE_ITEM) && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_ATTACK_RIDE_TELEPORT);
            }
            else if (caster->Helper.Type == MODEL_HORN_OF_FENRIR && !caster->SafeZone)
            {
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_DARKLORD_TELEPORT);
            }
            else
            {
                SetAction(casterObject, PLAYER_ATTACK_TELEPORT);
            }
            if (casterObject->Type != MODEL_PLAYER)
            {
                SetPlayerAttack(caster);
                casterObject->AnimationFrame = 0;
            }
            caster->AttackTime = 1;
            break;
    }
}

void ApplyTargetedSwellLifeVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto targetObject = &visual.target->Object;
    switch (visual.skill)
    {
        case AT_SKILL_SWELL_LIFE:
        case AT_SKILL_SWELL_LIFE_STR:
        case AT_SKILL_SWELL_LIFE_PROFICIENCY:
            if (!g_isCharacterBuff(targetObject, eBuff_Life))
            {
                DeleteEffect(BITMAP_LIGHT, targetObject, 1);

                CreateEffect(BITMAP_LIGHT, targetObject->Position, targetObject->Angle,
                             targetObject->Light, 1, targetObject);
            }

            g_CharacterRegisterBuff(targetObject, eBuff_Life);

            SetAction(casterObject, PLAYER_SKILL_VITALITY);
            caster->AttackTime = 1;
            break;

        case AT_SKILL_RIDER:
            if (gMapManager.WorldActive == WD_8TARKAN || gMapManager.WorldActive == WD_10HEAVEN ||
                g_Direction.m_CKanturu.IsMayaScene())
                SetAction(casterObject, PLAYER_SKILL_RIDER_FLY);
            else
                SetAction(casterObject, PLAYER_SKILL_RIDER);
            caster->AttackTime = 1;
            break;

        case AT_SKILL_BOSS:
            caster->AttackTime = 1;
            break;

        case AT_SKILL_COMBO:
            CreateEffect(MODEL_COMBO, casterObject->Position, casterObject->Angle, casterObject->Light);
            PlayBuffer(SOUND_COMBO);
            break;
        case AT_SKILL_NOVA_BEGIN:
            SetAction(casterObject, PLAYER_SKILL_HELL_BEGIN);
            PlayBuffer(SOUND_NUKE1);
            casterObject->m_bySkillCount = 0;
            break;
        case AT_SKILL_NOVA:
            SetAction(casterObject, PLAYER_SKILL_HELL_START);
            if (caster == Hero)
            {
                MouseRButtonPop  = false;
                MouseRButtonPush = false;
                MouseRButton     = false;

                MouseRButtonPress = 0;
            }
            caster->AttackTime = 1;
            break;
    }
}

void ApplyTargetedFireScreamVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto targetObject = &visual.target->Object;
    switch (visual.skill)
    {
        case AT_SKILL_FIRE_SCREAM:
        case AT_SKILL_FIRE_SCREAM_STR: {
            if (caster->Helper.Type == MODEL_HORN_OF_FENRIR)
            {
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE);
            }
            else if (caster->Helper.Type >= MODEL_HORN_OF_UNIRIA &&
                         caster->Helper.Type <= MODEL_DARK_HORSE_ITEM)
            {
                SetAction(casterObject, PLAYER_ATTACK_RIDE_STRIKE);
            }
            else
            {
                SetAction(casterObject, PLAYER_ATTACK_STRIKE);
            }
            PlayBuffer(SOUND_FIRE_SCREAM);
        }
        break;
        case AT_SKILL_EXPLODE: {
            vec3_t Pos;
            float  addx, addz;
            for (int iaa = 0; iaa < 3; iaa++)
            {
                addx = rand() % 160;
                addz = rand() % 160;
                Vector(targetObject->Position[0] + addx, targetObject->Position[1] + addz,
                       targetObject->Position[2], Pos);

                CreateBomb(Pos, true);
            }
        }
        break;
        case AT_SKILL_INFINITY_ARROW:
        case AT_SKILL_INFINITY_ARROW_STR: {
            CharacterMachine->InfinityArrowAdditionalMana = 10;
            CreateEffect(MODEL_INFINITY_ARROW, casterObject->Position, casterObject->Angle,
                         casterObject->Light, 0, casterObject);
            PlayBuffer(SOUND_INFINITYARROW);
        }
        break;
        case AT_SKILL_ALICE_CHAINLIGHTNING:
        case AT_SKILL_ALICE_CHAINLIGHTNING_STR: {
            caster->AttackTime = 1;
            PlayBuffer(SOUND_SKILL_CHAIN_LIGHTNING);
        }
        break;
    }
}

void ApplyTargetedAliceSleepVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto targetObject = &visual.target->Object;
    const auto skill = visual.skill;
    switch (visual.skill)
    {
        case AT_SKILL_ALICE_SLEEP:
        case AT_SKILL_ALICE_SLEEP_STR: {
            caster->AttackTime = 1;

            switch (caster->Helper.Type)
            {
                case MODEL_HORN_OF_UNIRIA:
                    SetAction(casterObject, PLAYER_SKILL_SLEEP_UNI);
                    break;
                case MODEL_HORN_OF_DINORANT:
                    SetAction(casterObject, PLAYER_SKILL_SLEEP_DINO);
                    break;
                case MODEL_HORN_OF_FENRIR:
                    SetAction(casterObject, PLAYER_SKILL_SLEEP_FENRIR);
                    break;
                default:
                    SetAction(casterObject, PLAYER_SKILL_SLEEP);
                    break;
            }

            PlayBuffer(SOUND_SUMMON_SKILL_SLEEP);
        }
        break;
        case AT_SKILL_ALICE_BLIND:
            caster->AttackTime = 1;  // todo: what is this?

            SetAttackSpeed();
            SetAction(casterObject, PLAYER_SKILL_SLEEP);  // todo: check if same action for this skill

            PlayBuffer(SOUND_SUMMON_SKILL_BLIND);
            break;
        case AT_SKILL_ALICE_THORNS:
            caster->AttackTime = 1;  // todo: what is this?

            SetAttackSpeed();
            SetAction(casterObject, PLAYER_SKILL_SLEEP);  // todo: check if same action for this skill

            g_CharacterRegisterBuff(targetObject, eBuff_Thorns);

            PlayBuffer(SOUND_SUMMON_SKILL_THORNS);
            break;
        case AT_SKILL_ALICE_BERSERKER:
        case AT_SKILL_ALICE_BERSERKER_STR:
            caster->AttackTime = 1;  // todo: what is this?

            SetAttackSpeed();
            SetAction(casterObject, PLAYER_SKILL_SLEEP);  // todo: check if same action for this skill

            g_CharacterRegisterBuff(targetObject, eBuff_Berserker);

            PlayBuffer(SOUND_SKILL_BERSERKER);
            break;
    }
}

void ApplyTargetedExpansionOfWizardryVisuals(const TargetedMagicVisual& visual)
{
    const auto casterObject = &visual.caster->Object;
    const auto targetObject = &visual.target->Object;
    switch (visual.skill)
    {
        case AT_SKILL_EXPANSION_OF_WIZARDRY:
        case AT_SKILL_EXPANSION_OF_WIZARDRY_STR:
        case AT_SKILL_EXPANSION_OF_WIZARDRY_MASTERY: {
            SetAttackSpeed();
            SetAction(casterObject, PLAYER_SKILL_SWELL_OF_MP);

            g_CharacterRegisterBuff(targetObject, eBuff_SwellOfMagicPower);

            vec3_t vLight;
            Vector(0.3f, 0.2f, 0.9f, vLight);
            CreateEffect(MODEL_SWELL_OF_MAGICPOWER, casterObject->Position, casterObject->Angle,
                          vLight, 0, casterObject);
            PlayBuffer(SOUND_SKILL_SWELL_OF_MAGICPOWER);
        }
        break;
        case AT_SKILL_DOPPELGANGER_SELFDESTRUCTION: {
            SetAction(casterObject, MONSTER01_APEAR);
            casterObject->m_bActionStart = FALSE;
        }
        break;
    }
}

void ApplyTargetedChaoticDiseierVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    switch (visual.skill)
    {
        case AT_SKILL_CHAOTIC_DISEIER: {
            if (casterObject->Type == MODEL_PLAYER)
            {
                if (caster->Helper.Type == MODEL_HORN_OF_FENRIR)
                {
                    SetAction(&caster->Object, PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE);
                }
                else if (caster->Helper.Type >= MODEL_HORN_OF_UNIRIA &&
                         caster->Helper.Type <= MODEL_DARK_HORSE_ITEM)
                {
                    SetAction(&caster->Object, PLAYER_ATTACK_RIDE_STRIKE);
                }
                else
                {
                    SetAction(&caster->Object, PLAYER_ATTACK_STRIKE);
                }
            }
            else
            {
                SetPlayerAttack(caster);
            }

            OBJECT* o = casterObject;
            vec3_t  Light, Position, P, dp;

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
            if (caster == Hero && SelectedCharacter >= 0 && SelectedCharacter < MAX_CHARACTERS_CLIENT)
            {
                vec3_t     Pos;
                CHARACTER* st = &CharactersClient[SelectedCharacter];
                VectorCopy(st->Object.Position, Pos);
                CreateBomb(Pos, true);
            }
            PlayBuffer(SOUND_SKILL_CAOTIC);
        }
        break;
    }
}

void ApplyTargetedKillingBlowVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto targetIndex = visual.targetIndex;
    const auto skill = visual.skill;
    switch (visual.skill)
    {
        case AT_SKILL_KILLING_BLOW:
        case AT_SKILL_KILLING_BLOW_STR:
        case AT_SKILL_KILLING_BLOW_MASTERY: {
            g_CMonkSystem.SetRageSkillAni(skill, casterObject);
            casterObject->m_sTargetIndex = targetIndex;
            caster->AttackTime     = 1;

            if (caster != Hero)
            {
                g_CMonkSystem.RageCreateEffect(casterObject, skill);
            }
        }
        break;
    }
}

void ApplyTargetedAttUpOurforcesVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto targetObject = &visual.target->Object;
    const auto skill = visual.skill;
    switch (visual.skill)
    {
        case AT_SKILL_ATT_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES_STR:
        case AT_SKILL_DEF_UP_OURFORCES:
        case AT_SKILL_DEF_UP_OURFORCES_STR:
        case AT_SKILL_DEF_UP_OURFORCES_MASTERY: {
            if (caster == Hero)
            {
                if (casterObject->CurrentAction == PLAYER_SKILL_ATT_UP_OURFORCES)
                {
                    SendRequestAction(caster->Object, AT_RAGEBUFF_1);
                }
                else
                {
                    SendRequestAction(caster->Object, AT_RAGEBUFF_2);
                }
            }
            OBJECT* _pObj = targetObject;
            if (caster != Hero)
            {
                _pObj = casterObject;
                g_CMonkSystem.RageCreateEffect(_pObj, skill);
            }

            if (skill == AT_SKILL_HP_UP_OURFORCES || skill == AT_SKILL_HP_UP_OURFORCES_STR)
            {
                DeleteEffect(BITMAP_LIGHT_RED, _pObj, 0);
                CreateEffect(BITMAP_LIGHT_RED, _pObj->Position, _pObj->Angle, _pObj->Light, 0, _pObj, -1, 0, 0, 0,
                             1.5f);
            }
            else if (skill == AT_SKILL_DEF_UP_OURFORCES || skill == AT_SKILL_DEF_UP_OURFORCES_STR ||
                     skill == AT_SKILL_DEF_UP_OURFORCES_MASTERY)
            {
                DeleteEffect(BITMAP_LIGHT_RED, _pObj, 2);
                CreateEffect(BITMAP_LIGHT_RED, _pObj->Position, _pObj->Angle, _pObj->Light, 2, _pObj, -1, 0, 0, 0,
                             1.5f);

                vec3_t vLight;
                Vector(0.7f, 0.7f, 1.0f, vLight);
                DeleteEffect(MODEL_WINDFOCE, _pObj, 1);
                CreateEffect(MODEL_WINDFOCE, _pObj->Position, _pObj->Angle, vLight, 1, _pObj, -1, 0, 0, 0, 1.0f);
            }
            else if (skill == AT_SKILL_ATT_UP_OURFORCES)
            {
                DeleteEffect(BITMAP_LIGHT_RED, _pObj, 1);
                CreateEffect(BITMAP_LIGHT_RED, _pObj->Position, _pObj->Angle, _pObj->Light, 1, _pObj, -1, 0, 0, 0,
                             1.5f);
            }

            switch (skill)
            {
                case AT_SKILL_ATT_UP_OURFORCES:
                    g_CharacterRegisterBuff(_pObj, eBuff_Att_up_Ourforces);
                    break;
                case AT_SKILL_HP_UP_OURFORCES:
                case AT_SKILL_HP_UP_OURFORCES_STR:
                    g_CharacterRegisterBuff(_pObj, eBuff_Hp_up_Ourforces);
                    break;
                case AT_SKILL_DEF_UP_OURFORCES:
                case AT_SKILL_DEF_UP_OURFORCES_STR:
                case AT_SKILL_DEF_UP_OURFORCES_MASTERY:
                    g_CharacterRegisterBuff(_pObj, eBuff_Def_up_Ourforces);
                    break;
            }
            caster->AttackTime = 1;
        }
        break;
    }
}

void ApplyTargetedBeastUppercutVisuals(const TargetedMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto targetObject = &visual.target->Object;
    const auto skill = visual.skill;
    switch (visual.skill)
    {
        case AT_SKILL_BEAST_UPPERCUT:
        case AT_SKILL_BEAST_UPPERCUT_STR:
        case AT_SKILL_BEAST_UPPERCUT_MASTERY: {
            caster->AttackTime = 1;
        }
        break;
        case AT_SKILL_CHAIN_DRIVE:
        case AT_SKILL_CHAIN_DRIVE_STR:
        case AT_SKILL_DRAGON_KICK: {
            caster->AttackTime = 1;
            if (caster != Hero)
                g_CMonkSystem.RageCreateEffect(casterObject, skill);
        }
        break;
        case AT_SKILL_OCCUPY: {
            SetAction(casterObject, PLAYER_ATTACK_RUSH);
            caster->AttackTime = 1;
            PlayBuffer(SOUND_SKILL_SWORD2);
        }
        break;
        case AT_SKILL_DRAGON_ROAR:
        case AT_SKILL_DRAGON_ROAR_STR: {
            vec3_t vLight;
            Vector(1.0f, 1.0f, 1.0f, vLight);
            if (g_CMonkSystem.SetLowerEffEct())
            {
                CreateEffect(MODEL_VOLCANO_OF_MONK, targetObject->Position, targetObject->Angle,
                             vLight, g_CMonkSystem.GetLowerEffCnt(), targetObject,
                             -1, 0, 0, 0, 0.8f);
            }

            CreateEffect(MODEL_TARGETMON_EFFECT, targetObject->Position, targetObject->Angle,
                         vLight, 0, targetObject, -1, 0, 0, 0, 1.0f);
            StopBuffer(SOUND_RAGESKILL_DRAGONLOWER_ATTACK, true);
            PlayBuffer(SOUND_RAGESKILL_DRAGONLOWER_ATTACK);
        }
        break;
        case AT_SKILL_DARKSIDE:
        case AT_SKILL_DARKSIDE_STR: {
            if (caster != Hero)
                g_CMonkSystem.SetDarksideCnt();
        }
        break;
    }
}
constexpr SkillVisualRoute<TargetedMagicVisual> kTargetedMagicRoutes[] = {
    {AT_SKILL_MONSTER_SUMMON, ApplyTargetedMonsterSummonVisuals},
    {AT_SKILL_RECOVER, ApplyTargetedMonsterSummonVisuals},
    {AT_SKILL_MONSTER_MAGIC_DEF, ApplyTargetedMonsterSummonVisuals},
    {AT_SKILL_MONSTER_PHY_DEF, ApplyTargetedMonsterSummonVisuals},
    {AT_SKILL_HEALING, ApplyTargetedHealingVisuals},
    {AT_SKILL_HEALING_STR, ApplyTargetedHealingVisuals},
    {AT_SKILL_ATTACK, ApplyTargetedHealingVisuals},
    {AT_SKILL_ATTACK_STR, ApplyTargetedHealingVisuals},
    {AT_SKILL_ATTACK_MASTERY, ApplyTargetedHealingVisuals},
    {AT_SKILL_DEFENSE, ApplyTargetedHealingVisuals},
    {AT_SKILL_DEFENSE_STR, ApplyTargetedHealingVisuals},
    {AT_SKILL_DEFENSE_MASTERY, ApplyTargetedHealingVisuals},
    {AT_SKILL_SUMMON, ApplyTargetedHealingVisuals},
    {AT_SKILL_SUMMON + 1, ApplyTargetedHealingVisuals},
    {AT_SKILL_SUMMON + 2, ApplyTargetedHealingVisuals},
    {AT_SKILL_SUMMON + 3, ApplyTargetedHealingVisuals},
    {AT_SKILL_SUMMON + 4, ApplyTargetedHealingVisuals},
    {AT_SKILL_SUMMON + 5, ApplyTargetedHealingVisuals},
    {AT_SKILL_SUMMON + 6, ApplyTargetedHealingVisuals},
#ifdef ADD_ELF_SUMMON
    {AT_SKILL_SUMMON + 7, ApplyTargetedHealingVisuals},
#endif
    {AT_SKILL_SOUL_BARRIER, ApplyTargetedHealingVisuals},
    {AT_SKILL_SOUL_BARRIER_STR, ApplyTargetedHealingVisuals},
    {AT_SKILL_SOUL_BARRIER_PROFICIENCY, ApplyTargetedHealingVisuals},
    {AT_SKILL_LIGHTNING, ApplyTargetedLightningVisuals},
    {AT_SKILL_LIGHTNING_STR, ApplyTargetedLightningVisuals},
    {AT_SKILL_LIGHTNING_STR_MG, ApplyTargetedLightningVisuals},
    {AT_SKILL_FIREBALL, ApplyTargetedLightningVisuals},
    {AT_SKILL_METEO, ApplyTargetedLightningVisuals},
    {AT_SKILL_ICE, ApplyTargetedLightningVisuals},
    {AT_SKILL_ICE_STR, ApplyTargetedLightningVisuals},
    {AT_SKILL_ICE_STR_MG, ApplyTargetedLightningVisuals},
    {AT_SKILL_ENERGYBALL, ApplyTargetedLightningVisuals},
    {AT_SKILL_POWERWAVE, ApplyTargetedLightningVisuals},
    {AT_SKILL_POISON, ApplyTargetedLightningVisuals},
    {AT_SKILL_POISON_STR, ApplyTargetedLightningVisuals},
    {AT_SKILL_FLAME, ApplyTargetedLightningVisuals},
    {AT_SKILL_FLAME_STR, ApplyTargetedLightningVisuals},
    {AT_SKILL_FLAME_STR_MG, ApplyTargetedLightningVisuals},
    {AT_SKILL_TELEPORT_ALLY, ApplyTargetedLightningVisuals},
    {AT_SKILL_TELEPORT, ApplyTargetedLightningVisuals},
    {AT_SKILL_FORCE, ApplyTargetedForceVisuals},
    {AT_SKILL_FORCE_WAVE, ApplyTargetedForceVisuals},
    {AT_SKILL_FORCE_WAVE_STR, ApplyTargetedForceVisuals},
    {AT_SKILL_FIREBURST, ApplyTargetedForceVisuals},
    {AT_SKILL_FIREBURST_STR, ApplyTargetedForceVisuals},
    {AT_SKILL_FIREBURST_MASTERY, ApplyTargetedForceVisuals},
    {AT_SKILL_FALLING_SLASH, ApplyTargetedForceVisuals},
    {AT_SKILL_FALLING_SLASH_STR, ApplyTargetedForceVisuals},
    {AT_SKILL_LUNGE, ApplyTargetedForceVisuals},
    {AT_SKILL_LUNGE_STR, ApplyTargetedForceVisuals},
    {AT_SKILL_UPPERCUT, ApplyTargetedForceVisuals},
    {AT_SKILL_CYCLONE, ApplyTargetedCycloneVisuals},
    {AT_SKILL_CYCLONE_STR, ApplyTargetedCycloneVisuals},
    {AT_SKILL_CYCLONE_STR_MG, ApplyTargetedCycloneVisuals},
    {AT_SKILL_SLASH, ApplyTargetedCycloneVisuals},
    {AT_SKILL_SLASH_STR, ApplyTargetedCycloneVisuals},
    {AT_SKILL_POWER_SLASH, ApplyTargetedCycloneVisuals},
    {AT_SKILL_POWER_SLASH_STR, ApplyTargetedCycloneVisuals},
    {AT_SKILL_IMPALE, ApplyTargetedCycloneVisuals},
    {AT_SKILL_DEATHSTAB, ApplyTargetedCycloneVisuals},
    {AT_SKILL_DEATHSTAB_STR, ApplyTargetedCycloneVisuals},
    {AT_SKILL_TRIPLE_SHOT, ApplyTargetedCycloneVisuals},
    {AT_SKILL_TRIPLE_SHOT_STR, ApplyTargetedCycloneVisuals},
    {AT_SKILL_TRIPLE_SHOT_MASTERY, ApplyTargetedCycloneVisuals},
    {AT_SKILL_MULTI_SHOT, ApplyTargetedCycloneVisuals},
    {AT_SKILL_BLAST_CROSSBOW4, ApplyTargetedCycloneVisuals},
    {AT_SKILL_FIRE_SLASH, ApplyTargetedFireSlashVisuals},
    {AT_SKILL_FIRE_SLASH_STR, ApplyTargetedFireSlashVisuals},
    {AT_SKILL_PENETRATION, ApplyTargetedFireSlashVisuals},
    {AT_SKILL_PENETRATION_STR, ApplyTargetedFireSlashVisuals},
    {AT_SKILL_ICE_ARROW, ApplyTargetedFireSlashVisuals},
    {AT_SKILL_ICE_ARROW_STR, ApplyTargetedFireSlashVisuals},
    {AT_SKILL_RUSH, ApplyTargetedFireSlashVisuals},
    {AT_SKILL_JAVELIN, ApplyTargetedJavelinVisuals},
    {AT_SKILL_DEATH_CANNON, ApplyTargetedJavelinVisuals},
    {AT_SKILL_DEEPIMPACT, ApplyTargetedJavelinVisuals},
    {AT_SKILL_SPACE_SPLIT, ApplyTargetedJavelinVisuals},
    {AT_SKILL_BRAND_OF_SKILL, ApplyTargetedJavelinVisuals},
    {AT_SKILL_SPIRAL_SLASH, ApplyTargetedSpiralSlashVisuals},
    {AT_SKILL_STUN, ApplyTargetedSpiralSlashVisuals},
    {AT_SKILL_REMOVAL_STUN, ApplyTargetedSpiralSlashVisuals},
    {AT_SKILL_INVISIBLE, ApplyTargetedInvisibleVisuals},
    {AT_SKILL_REMOVAL_INVISIBLE, ApplyTargetedInvisibleVisuals},
    {AT_SKILL_MANA, ApplyTargetedManaVisuals},
    {AT_SKILL_REMOVAL_BUFF, ApplyTargetedManaVisuals},
    {AT_SKILL_IMPROVE_AG, ApplyTargetedImproveAgVisuals},
    {AT_SKILL_ADD_CRITICAL, ApplyTargetedImproveAgVisuals},
    {AT_SKILL_PARTY_TELEPORT, ApplyTargetedImproveAgVisuals},
    {AT_SKILL_SWELL_LIFE, ApplyTargetedSwellLifeVisuals},
    {AT_SKILL_SWELL_LIFE_STR, ApplyTargetedSwellLifeVisuals},
    {AT_SKILL_SWELL_LIFE_PROFICIENCY, ApplyTargetedSwellLifeVisuals},
    {AT_SKILL_RIDER, ApplyTargetedSwellLifeVisuals},
    {AT_SKILL_BOSS, ApplyTargetedSwellLifeVisuals},
    {AT_SKILL_COMBO, ApplyTargetedSwellLifeVisuals},
    {AT_SKILL_NOVA_BEGIN, ApplyTargetedSwellLifeVisuals},
    {AT_SKILL_NOVA, ApplyTargetedSwellLifeVisuals},
    {AT_SKILL_FIRE_SCREAM, ApplyTargetedFireScreamVisuals},
    {AT_SKILL_FIRE_SCREAM_STR, ApplyTargetedFireScreamVisuals},
    {AT_SKILL_EXPLODE, ApplyTargetedFireScreamVisuals},
    {AT_SKILL_INFINITY_ARROW, ApplyTargetedFireScreamVisuals},
    {AT_SKILL_INFINITY_ARROW_STR, ApplyTargetedFireScreamVisuals},
    {AT_SKILL_ALICE_CHAINLIGHTNING, ApplyTargetedFireScreamVisuals},
    {AT_SKILL_ALICE_CHAINLIGHTNING_STR, ApplyTargetedFireScreamVisuals},
    {AT_SKILL_ALICE_SLEEP, ApplyTargetedAliceSleepVisuals},
    {AT_SKILL_ALICE_SLEEP_STR, ApplyTargetedAliceSleepVisuals},
    {AT_SKILL_ALICE_BLIND, ApplyTargetedAliceSleepVisuals},
    {AT_SKILL_ALICE_THORNS, ApplyTargetedAliceSleepVisuals},
    {AT_SKILL_ALICE_BERSERKER, ApplyTargetedAliceSleepVisuals},
    {AT_SKILL_ALICE_BERSERKER_STR, ApplyTargetedAliceSleepVisuals},
    {AT_SKILL_EXPANSION_OF_WIZARDRY, ApplyTargetedExpansionOfWizardryVisuals},
    {AT_SKILL_EXPANSION_OF_WIZARDRY_STR, ApplyTargetedExpansionOfWizardryVisuals},
    {AT_SKILL_EXPANSION_OF_WIZARDRY_MASTERY, ApplyTargetedExpansionOfWizardryVisuals},
    {AT_SKILL_DOPPELGANGER_SELFDESTRUCTION, ApplyTargetedExpansionOfWizardryVisuals},
    {AT_SKILL_CHAOTIC_DISEIER, ApplyTargetedChaoticDiseierVisuals},
    {AT_SKILL_KILLING_BLOW, ApplyTargetedKillingBlowVisuals},
    {AT_SKILL_KILLING_BLOW_STR, ApplyTargetedKillingBlowVisuals},
    {AT_SKILL_KILLING_BLOW_MASTERY, ApplyTargetedKillingBlowVisuals},
    {AT_SKILL_ATT_UP_OURFORCES, ApplyTargetedAttUpOurforcesVisuals},
    {AT_SKILL_HP_UP_OURFORCES, ApplyTargetedAttUpOurforcesVisuals},
    {AT_SKILL_HP_UP_OURFORCES_STR, ApplyTargetedAttUpOurforcesVisuals},
    {AT_SKILL_DEF_UP_OURFORCES, ApplyTargetedAttUpOurforcesVisuals},
    {AT_SKILL_DEF_UP_OURFORCES_STR, ApplyTargetedAttUpOurforcesVisuals},
    {AT_SKILL_DEF_UP_OURFORCES_MASTERY, ApplyTargetedAttUpOurforcesVisuals},
    {AT_SKILL_BEAST_UPPERCUT, ApplyTargetedBeastUppercutVisuals},
    {AT_SKILL_BEAST_UPPERCUT_STR, ApplyTargetedBeastUppercutVisuals},
    {AT_SKILL_BEAST_UPPERCUT_MASTERY, ApplyTargetedBeastUppercutVisuals},
    {AT_SKILL_CHAIN_DRIVE, ApplyTargetedBeastUppercutVisuals},
    {AT_SKILL_CHAIN_DRIVE_STR, ApplyTargetedBeastUppercutVisuals},
    {AT_SKILL_DRAGON_KICK, ApplyTargetedBeastUppercutVisuals},
    {AT_SKILL_OCCUPY, ApplyTargetedBeastUppercutVisuals},
    {AT_SKILL_DRAGON_ROAR, ApplyTargetedBeastUppercutVisuals},
    {AT_SKILL_DRAGON_ROAR_STR, ApplyTargetedBeastUppercutVisuals},
    {AT_SKILL_DARKSIDE, ApplyTargetedBeastUppercutVisuals},
    {AT_SKILL_DARKSIDE_STR, ApplyTargetedBeastUppercutVisuals},
};
constexpr auto kTargetedMagicHandlers = BuildSkillVisualRoutes(kTargetedMagicRoutes);
}

BOOL ReceiveMagic(const BYTE* ReceiveBuffer, int Size, BOOL bEncrypted)
{
    (void)bEncrypted;
    if (Size < static_cast<int>(sizeof(PRECEIVE_MAGIC)))
        return TRUE;
    auto Data      = (LPPRECEIVE_MAGIC)ReceiveBuffer;
    int  SourceKey = ((int)(Data->SourceKeyH) << 8) + Data->SourceKeyL;
    int  TargetKey = ((int)(Data->TargetKeyH) << 8) + Data->TargetKeyL;
    int  Success   = (TargetKey >> 15);

    WORD MagicNumber = ((WORD)(Data->MagicH) << 8) + Data->MagicL;

    if (MagicNumber == AT_SKILL_ATTACK || MagicNumber == AT_SKILL_DEFENSE || MagicNumber == AT_SKILL_ATTACK_STR ||
        MagicNumber == AT_SKILL_DEFENSE_STR || MagicNumber == AT_SKILL_ATTACK_MASTERY ||
        MagicNumber == AT_SKILL_DEFENSE_MASTERY)
    {
        if (Success == false)
        {
            if (SourceKey == HeroKey)
            {
                ConfirmLocalSkill(SourceKey, MagicNumber, TargetKey & 0x7fff, Cue::SkillDenied, false);
                g_pSystemLogBox->AddText(I18N::Game::StongerEffectHasTakenPlace, SEASON3B::TYPE_SYSTEM_MESSAGE);
            }
            return FALSE;
        }
    }

    TargetKey &= 0x7FFF;

    int Index       = FindCharacterIndex(SourceKey);
    int TargetIndex = FindCharacterIndex(TargetKey);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
        return (TRUE);

    // Nova preparation is sent with target zero. Attribution uses the
    // actual caster before any visual path requires a target in range.
    ConfirmLocalSkill(SourceKey, MagicNumber, TargetIndex >= 0 && TargetIndex < MAX_CHARACTERS_CLIENT ? TargetKey : -1,
                      TargetedCastCue(MagicNumber));
    if (TargetIndex < 0 || TargetIndex >= MAX_CHARACTERS_CLIENT)
        return (TRUE);

    AttackPlayer  = Index;
    CHARACTER* sc = &CharactersClient[Index];
    CHARACTER* tc = &CharactersClient[TargetIndex];
    OBJECT*    so = &sc->Object;
    OBJECT*    to = &tc->Object;

    if (MagicNumber != AT_SKILL_COMBO)
    {
        if (sc != Hero && MagicNumber != AT_SKILL_TELEPORT && MagicNumber != AT_SKILL_TELEPORT_ALLY && to->Visible)
            so->Angle[2] = CreateAngle2D(so->Position, to->Position);
        sc->TargetCharacter = TargetIndex;

        if (MagicNumber == AT_SKILL_PLASMA_STORM_FENRIR)
            sc->m_iFenrirSkillTarget = TargetIndex;

        sc->SkillSuccess = (Success != 0);
        sc->Skill        = MagicNumber;
    }
    const TargetedMagicVisual visual{sc, tc, MagicNumber, TargetIndex};
    if (MagicNumber < kTargetedMagicHandlers.size() && kTargetedMagicHandlers[MagicNumber])
        kTargetedMagicHandlers[MagicNumber](visual);

#ifdef CONSOLE_DEBUG
    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x19 [ReceiveMagic(%d)]", MagicNumber);
#endif  // CONSOLE_DEBUG

    return (TRUE);
}

namespace
{
struct AreaMagicVisual
{
    CHARACTER* caster;
    LPPRECEIVE_MAGIC_CONTINUE payload;
    WORD skill;
};

void ApplyAreaTripleShotVisuals(const AreaMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    switch (visual.skill)
    {
        case AT_SKILL_TRIPLE_SHOT:
        case AT_SKILL_TRIPLE_SHOT_STR:
        case AT_SKILL_TRIPLE_SHOT_MASTERY:
            SetPlayerAttack(caster);
            break;
        case AT_SKILL_BLAST_CROSSBOW4:
            SetPlayerAttack(caster);
            break;
        case AT_SKILL_DECAY:
        case AT_SKILL_DECAY_STR:
        case AT_SKILL_ICE_STORM:
            SetPlayerMagic(caster);
            break;

        case AT_SKILL_PENETRATION:
        case AT_SKILL_PENETRATION_STR:
            SetPlayerAttack(caster);
            break;

        case AT_SKILL_FLASH:
            SetAction(casterObject, PLAYER_SKILL_FLASH);
            break;

        case AT_SKILL_HELL_FIRE:
        case AT_SKILL_HELL_FIRE_STR:
            SetAction(casterObject, PLAYER_SKILL_HELL);
            break;

        case AT_SKILL_INFERNO:
        case AT_SKILL_INFERNO_STR:
        case AT_SKILL_INFERNO_STR_MG:
            SetAction(casterObject, PLAYER_SKILL_INFERNO);
            break;
        case AT_SKILL_TWISTING_SLASH:
        case AT_SKILL_TWISTING_SLASH_STR:
        case AT_SKILL_TWISTING_SLASH_MASTERY:
        case AT_SKILL_TWISTING_SLASH_STR_MG:
#ifdef YDG_ADD_SKILL_RIDING_ANIMATIONS
            switch (caster->Helper.Type)
            {
                case MODEL_HORN_OF_UNIRIA:
                    SetAction(casterObject, PLAYER_ATTACK_SKILL_WHEEL_UNI);
                    break;
                case MODEL_HORN_OF_DINORANT:
                    SetAction(casterObject, PLAYER_ATTACK_SKILL_WHEEL_DINO);
                    break;
                case MODEL_HORN_OF_FENRIR:
                    SetAction(casterObject, PLAYER_ATTACK_SKILL_WHEEL_FENRIR);
                    break;
                default:
                    SetAction(casterObject, PLAYER_ATTACK_SKILL_WHEEL);
                    break;
            }
#else   // YDG_ADD_SKILL_RIDING_ANIMATIONS
            SetAction(casterObject, PLAYER_ATTACK_SKILL_WHEEL);
#endif  // YDG_ADD_SKILL_RIDING_ANIMATIONS
            break;
    }
}

void ApplyAreaFireScreamVisuals(const AreaMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    switch (visual.skill)
    {
        case AT_SKILL_FIRE_SCREAM:
        case AT_SKILL_FIRE_SCREAM_STR: {
            if (caster->Helper.Type == MODEL_HORN_OF_FENRIR)
            {
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE);
            }
            else if (caster->Helper.Type >= MODEL_HORN_OF_UNIRIA &&
                         caster->Helper.Type <= MODEL_DARK_HORSE_ITEM)
            {
                SetAction(casterObject, PLAYER_ATTACK_RIDE_STRIKE);
            }
            else
            {
                SetAction(casterObject, PLAYER_ATTACK_STRIKE);
            }
            PlayBuffer(SOUND_FIRE_SCREAM);
        }
        break;

        case AT_SKILL_THUNDER_STRIKE:
            if (caster->Helper.Type == MODEL_HORN_OF_FENRIR)
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_DARKLORD_FLASH);
            else
                SetAction(casterObject, PLAYER_SKILL_FLASH);
            break;
        case AT_SKILL_EARTHSHAKE:
        case AT_SKILL_EARTHSHAKE_STR:
        case AT_SKILL_EARTHSHAKE_MASTERY:
            SetAction(casterObject, PLAYER_ATTACK_DARKHORSE);
            PlayBuffer(SOUND_EARTH_QUAKE);
            break;
        case AT_SKILL_RAGEFUL_BLOW:
        case AT_SKILL_RAGEFUL_BLOW_STR:
        case AT_SKILL_RAGEFUL_BLOW_MASTERY:

            SetAction(casterObject, PLAYER_ATTACK_SKILL_FURY_STRIKE);
            break;
        case AT_SKILL_STRIKE_OF_DESTRUCTION:
        case AT_SKILL_STRIKE_OF_DESTRUCTION_STR:
            SetAction(casterObject, PLAYER_SKILL_BLOW_OF_DESTRUCTION);
            break;
        case AT_SKILL_IMPALE:
            if (caster->Helper.Type == MODEL_HORN_OF_FENRIR)
                SetAction(casterObject, PLAYER_FENRIR_ATTACK_SPEAR);
            else
                SetAction(casterObject, PLAYER_ATTACK_SKILL_SPEAR);
            break;
    }
}

void ApplyAreaFireSlashVisuals(const AreaMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    switch (visual.skill)
    {
        case AT_SKILL_FIRE_SLASH:
        case AT_SKILL_FIRE_SLASH_STR:
#ifdef YDG_ADD_SKILL_RIDING_ANIMATIONS
            switch (caster->Helper.Type)
            {
                case MODEL_HORN_OF_UNIRIA:
                    SetAction(casterObject, PLAYER_ATTACK_SKILL_WHEEL_UNI);
                    break;
                case MODEL_HORN_OF_DINORANT:
                    SetAction(casterObject, PLAYER_ATTACK_SKILL_WHEEL_DINO);
                    break;
                case MODEL_HORN_OF_FENRIR:
                    SetAction(casterObject, PLAYER_ATTACK_SKILL_WHEEL_FENRIR);
                    break;
                default:
                    SetAction(casterObject, PLAYER_ATTACK_SKILL_WHEEL);
                    break;
            }
#else   // YDG_ADD_SKILL_RIDING_ANIMATIONS
            SetAction(casterObject, PLAYER_ATTACK_SKILL_WHEEL);
#endif  // YDG_ADD_SKILL_RIDING_ANIMATIONS
            break;
        case AT_SKILL_POWER_SLASH:
        case AT_SKILL_POWER_SLASH_STR:
            SetAction(casterObject, PLAYER_ATTACK_TWO_HAND_SWORD_TWO);
            break;
        case AT_SKILL_DEATHSTAB:
        case AT_SKILL_DEATHSTAB_STR:
            SetAction(casterObject, PLAYER_ATTACK_DEATHSTAB);
            break;

        case AT_SKILL_STUN:
            SetAction(casterObject, PLAYER_SKILL_VITALITY);
            break;

        case AT_SKILL_INVISIBLE:
            SetAction(casterObject, PLAYER_SKILL_VITALITY);
            break;

        case AT_SKILL_PLASMA_STORM_FENRIR:
            SetAction_Fenrir_Skill(caster, casterObject);
            break;
    }
}

void ApplyAreaChaoticDiseierVisuals(const AreaMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    switch (visual.skill)
    {
        case AT_SKILL_CHAOTIC_DISEIER: {
            if (caster->Helper.Type == MODEL_HORN_OF_FENRIR)
            {
                SetAction(&caster->Object, PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE);
            }
            else if (caster->Helper.Type >= MODEL_HORN_OF_UNIRIA &&
                         caster->Helper.Type <= MODEL_DARK_HORSE_ITEM)
            {
                SetAction(&caster->Object, PLAYER_ATTACK_RIDE_STRIKE);
            }
            else
            {
                SetAction(&caster->Object, PLAYER_ATTACK_STRIKE);
            }

            OBJECT* o = casterObject;
            vec3_t  Light, Position, P, dp;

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
            if (caster == Hero && SelectedCharacter >= 0 && SelectedCharacter < MAX_CHARACTERS_CLIENT)
            {
                vec3_t     Pos;
                CHARACTER* st = &CharactersClient[SelectedCharacter];
                VectorCopy(st->Object.Position, Pos);
                CreateBomb(Pos, true);
            }
            PlayBuffer(SOUND_SKILL_CAOTIC);
        }
        break;
    }
}

void ApplyAreaMultiShotVisuals(const AreaMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    switch (visual.skill)
    {
        case AT_SKILL_MULTI_SHOT: {
            SetPlayerBow(caster);
            OBJECT* o = casterObject;
            vec3_t  Light, Position, P, dp;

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
                CHARACTER* target = &CharactersClient[i];
                if (target == caster)
                {
                    Key = i;
                    break;
                }
            }

            CreateEffect(MODEL_BLADE_SKILL, Position, o->Angle, Light, 1, o, Key);
        }
        break;
    }
}

void ApplyAreaRecoverVisuals(const AreaMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    switch (visual.skill)
    {
        case AT_SKILL_RECOVER: {
            //			OBJECT* o = casterObject;
            vec3_t Light, Position, P, dp;
            vec3_t vFirePosition;

            float Matrix[3][4];

            OBJECT* o = casterObject;

            Vector(0.4f, 0.6f, 1.f, Light);
            Vector(0.f, 0.f, 0.f, P);
            AngleMatrix(o->Angle, Matrix);
            VectorRotate(P, Matrix, dp);
            VectorAdd(dp, o->Position, Position);
            Position[2] += 130;
            VectorCopy(o->Position, Position);
            for (int i = 0; i < 19; ++i)
            {
                CreateJoint(BITMAP_FLARE, Position, Position, o->Angle, 47, o, 40, 2);
            }
            Vector(0.3f, 0.2f, 0.1f, Light);
            CreateEffect(MODEL_SUMMON, Position, o->Angle, Light, 0);
            CreateEffect(BITMAP_TWLIGHT, Position, o->Angle, Light, 0);
            CreateEffect(BITMAP_TWLIGHT, Position, o->Angle, Light, 1);
            CreateEffect(BITMAP_TWLIGHT, Position, o->Angle, Light, 2);

            if (o->Type >= 0 && o->Type < MAX_MODELS && Models[o->Type].NumBones > 0)
            {
                int iNumBones = Models[o->Type].NumBones;
                for (int i = 0; i < 2; ++i)
                {
                    Models[o->Type].TransformByObjectBone(vFirePosition, o, rand() % iNumBones);
                    CreateEffect(BITMAP_FLARE, vFirePosition, o->Angle, Light, 3);
                }
            }
            PlayBuffer(SOUND_SKILL_RECOVER);
        }
        break;
        case AT_SKILL_ALICE_LIGHTNINGORB: {
            switch (caster->Helper.Type)
            {
                case MODEL_HORN_OF_UNIRIA:
                    SetAction(casterObject, PLAYER_SKILL_LIGHTNING_ORB_UNI);
                    break;
                case MODEL_HORN_OF_DINORANT:
                    SetAction(casterObject, PLAYER_SKILL_LIGHTNING_ORB_DINO);
                    break;
                case MODEL_HORN_OF_FENRIR:
                    SetAction(casterObject, PLAYER_SKILL_LIGHTNING_ORB_FENRIR);
                    break;
                default:
                    SetAction(casterObject, PLAYER_SKILL_LIGHTNING_ORB);
                    break;
            }
        }
        break;
    }
}

void ApplyAreaAliceDrainlifeVisuals(const AreaMagicVisual& visual)
{
    const auto caster = visual.caster;
    const auto casterObject = &visual.caster->Object;
    const auto payload = visual.payload;
    const auto skill = visual.skill;
    switch (visual.skill)
    {
        case AT_SKILL_ALICE_DRAINLIFE:
        case AT_SKILL_ALICE_DRAINLIFE_STR: {
            switch (caster->Helper.Type)
            {
                case MODEL_HORN_OF_UNIRIA:
                    SetAction(casterObject, PLAYER_SKILL_DRAIN_LIFE_UNI);
                    break;
                case MODEL_HORN_OF_DINORANT:
                    SetAction(casterObject, PLAYER_SKILL_DRAIN_LIFE_DINO);
                    break;
                case MODEL_HORN_OF_FENRIR:
                    SetAction(casterObject, PLAYER_SKILL_DRAIN_LIFE_FENRIR);
                    break;
                default:
                    SetAction(casterObject, PLAYER_SKILL_DRAIN_LIFE);
                    break;
            }
        }
        break;
        case AT_SKILL_ALICE_WEAKNESS:
        case AT_SKILL_ALICE_ENERVATION:
            switch (caster->Helper.Type)
            {
                case MODEL_HORN_OF_UNIRIA:
                    SetAction(casterObject, PLAYER_SKILL_SLEEP_UNI);
                    break;
                case MODEL_HORN_OF_DINORANT:
                    SetAction(casterObject, PLAYER_SKILL_SLEEP_DINO);
                    break;
                case MODEL_HORN_OF_FENRIR:
                    SetAction(casterObject, PLAYER_SKILL_SLEEP_FENRIR);
                    break;
                default:
                    SetAction(casterObject, PLAYER_SKILL_SLEEP);
                    break;
            }
            break;

        case AT_SKILL_SUMMON_EXPLOSION:
        case AT_SKILL_SUMMON_REQUIEM:
        case AT_SKILL_SUMMON_POLLUTION: {
            g_SummonSystem.CastSummonSkill(skill, caster, casterObject, payload->PositionX, payload->PositionY);
        }
        break;
        case AT_SKILL_FLAME_STRIKE:
            SetAction(casterObject, PLAYER_SKILL_FLAMESTRIKE);
            break;
        case AT_SKILL_GIGANTIC_STORM:
            SetAction(casterObject, PLAYER_SKILL_GIGANTICSTORM);
            break;

        case AT_SKILL_LIGHTNING_SHOCK:
        case AT_SKILL_LIGHTNING_SHOCK_STR:
            SetAction(casterObject, PLAYER_SKILL_LIGHTNING_SHOCK);
            break;
        case AT_SKILL_DRAGON_ROAR:
        case AT_SKILL_DRAGON_ROAR_STR: {
            if (caster != Hero)
                g_CMonkSystem.RageCreateEffect(casterObject, skill);

            g_CMonkSystem.SetRageSkillAni(skill, casterObject);
        }
        break;
    }
}
constexpr SkillVisualRoute<AreaMagicVisual> kAreaMagicRoutes[] = {
    {AT_SKILL_TRIPLE_SHOT, ApplyAreaTripleShotVisuals},
    {AT_SKILL_TRIPLE_SHOT_STR, ApplyAreaTripleShotVisuals},
    {AT_SKILL_TRIPLE_SHOT_MASTERY, ApplyAreaTripleShotVisuals},
    {AT_SKILL_BLAST_CROSSBOW4, ApplyAreaTripleShotVisuals},
    {AT_SKILL_DECAY, ApplyAreaTripleShotVisuals},
    {AT_SKILL_DECAY_STR, ApplyAreaTripleShotVisuals},
    {AT_SKILL_ICE_STORM, ApplyAreaTripleShotVisuals},
    {AT_SKILL_PENETRATION, ApplyAreaTripleShotVisuals},
    {AT_SKILL_PENETRATION_STR, ApplyAreaTripleShotVisuals},
    {AT_SKILL_FLASH, ApplyAreaTripleShotVisuals},
    {AT_SKILL_HELL_FIRE, ApplyAreaTripleShotVisuals},
    {AT_SKILL_HELL_FIRE_STR, ApplyAreaTripleShotVisuals},
    {AT_SKILL_INFERNO, ApplyAreaTripleShotVisuals},
    {AT_SKILL_INFERNO_STR, ApplyAreaTripleShotVisuals},
    {AT_SKILL_INFERNO_STR_MG, ApplyAreaTripleShotVisuals},
    {AT_SKILL_TWISTING_SLASH, ApplyAreaTripleShotVisuals},
    {AT_SKILL_TWISTING_SLASH_STR, ApplyAreaTripleShotVisuals},
    {AT_SKILL_TWISTING_SLASH_MASTERY, ApplyAreaTripleShotVisuals},
    {AT_SKILL_TWISTING_SLASH_STR_MG, ApplyAreaTripleShotVisuals},
    {AT_SKILL_FIRE_SCREAM, ApplyAreaFireScreamVisuals},
    {AT_SKILL_FIRE_SCREAM_STR, ApplyAreaFireScreamVisuals},
    {AT_SKILL_THUNDER_STRIKE, ApplyAreaFireScreamVisuals},
    {AT_SKILL_EARTHSHAKE, ApplyAreaFireScreamVisuals},
    {AT_SKILL_EARTHSHAKE_STR, ApplyAreaFireScreamVisuals},
    {AT_SKILL_EARTHSHAKE_MASTERY, ApplyAreaFireScreamVisuals},
    {AT_SKILL_RAGEFUL_BLOW, ApplyAreaFireScreamVisuals},
    {AT_SKILL_RAGEFUL_BLOW_STR, ApplyAreaFireScreamVisuals},
    {AT_SKILL_RAGEFUL_BLOW_MASTERY, ApplyAreaFireScreamVisuals},
    {AT_SKILL_STRIKE_OF_DESTRUCTION, ApplyAreaFireScreamVisuals},
    {AT_SKILL_STRIKE_OF_DESTRUCTION_STR, ApplyAreaFireScreamVisuals},
    {AT_SKILL_IMPALE, ApplyAreaFireScreamVisuals},
    {AT_SKILL_FIRE_SLASH, ApplyAreaFireSlashVisuals},
    {AT_SKILL_FIRE_SLASH_STR, ApplyAreaFireSlashVisuals},
    {AT_SKILL_POWER_SLASH, ApplyAreaFireSlashVisuals},
    {AT_SKILL_POWER_SLASH_STR, ApplyAreaFireSlashVisuals},
    {AT_SKILL_DEATHSTAB, ApplyAreaFireSlashVisuals},
    {AT_SKILL_DEATHSTAB_STR, ApplyAreaFireSlashVisuals},
    {AT_SKILL_STUN, ApplyAreaFireSlashVisuals},
    {AT_SKILL_INVISIBLE, ApplyAreaFireSlashVisuals},
    {AT_SKILL_PLASMA_STORM_FENRIR, ApplyAreaFireSlashVisuals},
    {AT_SKILL_CHAOTIC_DISEIER, ApplyAreaChaoticDiseierVisuals},
    {AT_SKILL_MULTI_SHOT, ApplyAreaMultiShotVisuals},
    {AT_SKILL_RECOVER, ApplyAreaRecoverVisuals},
    {AT_SKILL_ALICE_LIGHTNINGORB, ApplyAreaRecoverVisuals},
    {AT_SKILL_ALICE_DRAINLIFE, ApplyAreaAliceDrainlifeVisuals},
    {AT_SKILL_ALICE_DRAINLIFE_STR, ApplyAreaAliceDrainlifeVisuals},
    {AT_SKILL_ALICE_WEAKNESS, ApplyAreaAliceDrainlifeVisuals},
    {AT_SKILL_ALICE_ENERVATION, ApplyAreaAliceDrainlifeVisuals},
    {AT_SKILL_SUMMON_EXPLOSION, ApplyAreaAliceDrainlifeVisuals},
    {AT_SKILL_SUMMON_REQUIEM, ApplyAreaAliceDrainlifeVisuals},
    {AT_SKILL_SUMMON_POLLUTION, ApplyAreaAliceDrainlifeVisuals},
    {AT_SKILL_FLAME_STRIKE, ApplyAreaAliceDrainlifeVisuals},
    {AT_SKILL_GIGANTIC_STORM, ApplyAreaAliceDrainlifeVisuals},
    {AT_SKILL_LIGHTNING_SHOCK, ApplyAreaAliceDrainlifeVisuals},
    {AT_SKILL_LIGHTNING_SHOCK_STR, ApplyAreaAliceDrainlifeVisuals},
    {AT_SKILL_DRAGON_ROAR, ApplyAreaAliceDrainlifeVisuals},
    {AT_SKILL_DRAGON_ROAR_STR, ApplyAreaAliceDrainlifeVisuals},
};
constexpr auto kAreaMagicHandlers = BuildSkillVisualRoutes(kAreaMagicRoutes);
}

BOOL ReceiveMagicContinue(const BYTE* ReceiveBuffer, int Size, BOOL bEncrypted)
{
    (void)bEncrypted;
    if (Size < static_cast<int>(sizeof(PRECEIVE_MAGIC_CONTINUE)))
        return TRUE;
    auto Data        = (LPPRECEIVE_MAGIC_CONTINUE)ReceiveBuffer;
    int  Key         = ((int)(Data->KeyH) << 8) + Data->KeyL;
    WORD MagicNumber = ((WORD)(Data->MagicH) << 8) + Data->MagicL;

    int Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
        return (TRUE);

    CHARACTER* sc = &CharactersClient[Index];
    OBJECT*    so = &sc->Object;

    ConfirmLocalSkill(Key, MagicNumber, -1, Cue::SkillArea);
    sc->Skill = MagicNumber;

    if (MagicNumber == AT_SKILL_PLASMA_STORM_FENRIR)
        sc->m_iFenrirSkillTarget = Index;

    so->Angle[2] = (Data->Angle / 255.f) * 360.f;

    if (so->Type == MODEL_PLAYER)
    {
        if (sc != Hero)
        {
            const AreaMagicVisual visual{sc, Data, MagicNumber};
            if (MagicNumber < kAreaMagicHandlers.size() && kAreaMagicHandlers[MagicNumber])
                kAreaMagicHandlers[MagicNumber](visual);
            else
                SetPlayerMagic(sc);
            so->AnimationFrame = 0;
        }
    }
    else
    {
        SetPlayerAttack(sc);
        so->AnimationFrame = 0;
    }
    sc->AttackTime      = 1;
    sc->TargetCharacter = -1;
    sc->AttackFlag      = ATTACK_FAIL;
    sc->SkillX          = Data->PositionX;
    sc->SkillY          = Data->PositionY;

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x1E [ReceiveMagicContinue(%d)]", MagicNumber);

    return (TRUE);
}

// ChainLightning
void ReceiveChainMagic(std::span<const BYTE> ReceiveBuffer)
{
    auto pPacketData = safe_cast<PRECEIVE_CHAIN_MAGIC>(ReceiveBuffer, "ReceiveChainMagic");
    if (pPacketData == nullptr)
        return;

    int srcIndex = FindCharacterIndex(pPacketData->wUserIndex);
    if (srcIndex < 0 || srcIndex >= MAX_CHARACTERS_CLIENT)
        return;

    CHARACTER* pSourceChar   = &CharactersClient[srcIndex];
    OBJECT*    pSourceObject = &pSourceChar->Object;
    OBJECT*    pTempObject   = nullptr;

    //SetAction(pSourceObject, PLAYER_SKILL_CHAIN_LIGHTNING);

    switch (pSourceChar->Helper.Type)
    {
        case MODEL_HORN_OF_UNIRIA:
            SetAction(pSourceObject, PLAYER_SKILL_CHAIN_LIGHTNING_UNI);
            break;
        case MODEL_HORN_OF_DINORANT:
            SetAction(pSourceObject, PLAYER_SKILL_CHAIN_LIGHTNING_DINO);
            break;
        case MODEL_HORN_OF_FENRIR:
            SetAction(pSourceObject, PLAYER_SKILL_CHAIN_LIGHTNING_FENRIR);
            break;
        default:
            SetAction(pSourceObject, PLAYER_SKILL_CHAIN_LIGHTNING);
            break;
    }

    pSourceChar->Skill = ((WORD)(pPacketData->MagicH) << 8) + pPacketData->MagicL;

    if (sizeof(PRECEIVE_CHAIN_MAGIC) + static_cast<std::size_t>(pPacketData->byCount) *
            sizeof(PRECEIVE_CHAIN_MAGIC_OBJECT) <= ReceiveBuffer.size())
        ConfirmLocalSkill(pPacketData->wUserIndex, pSourceChar->Skill, -1, Cue::SkillArea);
    pTempObject = pSourceObject;

    int iOffset = sizeof(PRECEIVE_CHAIN_MAGIC);
    for (int i = 0; i < (int)(pPacketData->byCount); i++)
    {
        if (iOffset < 0 || static_cast<size_t>(iOffset) + sizeof(PRECEIVE_CHAIN_MAGIC_OBJECT) > ReceiveBuffer.size())
            break;

        const auto* pPacketData2 = reinterpret_cast<const PRECEIVE_CHAIN_MAGIC_OBJECT*>(ReceiveBuffer.data() + iOffset);
        int         dstIndex     = FindCharacterIndex(pPacketData2->wTargetIndex);
        if (dstIndex >= 0 && dstIndex < MAX_CHARACTERS_CLIENT)
        {
            CHARACTER* pTargetChar   = &CharactersClient[dstIndex];
            OBJECT*    pTargetObject = &pTargetChar->Object;

            if (pTempObject != pTargetObject && pTargetObject != nullptr && pTargetObject->Live == true)
            {
                vec3_t vAngle;
                Vector(-60.f, 0.f, pSourceObject->Angle[2], vAngle);

                //SetPlayerStop(pTargetChar);

                CreateEffect(MODEL_CHAIN_LIGHTNING, pSourceObject->Position, vAngle, pSourceObject->Light, i,
                             pTempObject, -1, 0, 0, 0, 0.f, pPacketData2->wTargetIndex);
            }

            pTempObject = pTargetObject;
        }

        iOffset += sizeof(PRECEIVE_CHAIN_MAGIC_OBJECT);
    }
}

static void ApplyMagicPositionHit(int targetIndex, int targetKey)
{
    if (targetIndex < 0 || targetIndex >= MAX_CHARACTERS_CLIENT)
        return;

    auto* character = &CharactersClient[targetIndex];
    auto* object = &character->Object;
    if (rand_fps_check(2))
        SetPlayerShock(character, character->Hit);

    if (character->Hit <= 0)
        return;

    vec3_t light;
    Vector(1.f, 0.6f, 0.f, light);
    CreatePoint(object->Position, character->Hit, light);
    if (targetKey != HeroKey)
        return;

    if (character->Hit >= CharacterAttribute->Life)
        CharacterAttribute->Life = 0;
    else
        CharacterAttribute->Life -= character->Hit;
}

void ReceiveMagicPosition(const BYTE* ReceiveBuffer, int Size)
{
    if (Size < static_cast<int>(sizeof(PRECEIVE_MAGIC_POSITIONS)))
        return;

    auto Data        = (LPPRECEIVE_MAGIC_POSITIONS)ReceiveBuffer;
    int  SourceKey   = ((int)(Data->KeyH) << 8) + Data->KeyL;
    WORD MagicNumber = ((WORD)(Data->MagicH) << 8) + Data->MagicL;
    int  Index       = FindCharacterIndex(SourceKey);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
        return;

    AttackPlayer = Index;

    CHARACTER* c = &CharactersClient[Index];
    OBJECT*    o = &c->Object;
    if (sizeof(PRECEIVE_MAGIC_POSITIONS) + static_cast<std::size_t>(Data->Count) *
            sizeof(PRECEIVE_MAGIC_POSITION) <= static_cast<std::size_t>(Size))
        ConfirmLocalSkill(SourceKey, MagicNumber, -1, Cue::SkillArea);
    CreateMagicShiny(c);
    PlayBuffer(SOUND_MAGIC);
    SetAction(o, PLAYER_SKILL_HELL);
    c->Skill      = MagicNumber;
    c->AttackTime = 1;

    int Offset = sizeof(PRECEIVE_MAGIC_POSITIONS);
    for (int i = 0; i < Data->Count; i++)
    {
        if (Offset < 0 || Offset + static_cast<int>(sizeof(PRECEIVE_MAGIC_POSITION)) > Size)
            break;

        auto Data2       = (LPPRECEIVE_MAGIC_POSITION)(ReceiveBuffer + Offset);
        int  TargetKey   = ((int)(Data2->KeyH) << 8) + Data2->KeyL;
        int  targetIndex = FindCharacterIndex(TargetKey);
        ApplyMagicPositionHit(targetIndex, TargetKey);
        Offset += sizeof(PRECEIVE_MAGIC_POSITION);
    }
}

void ReceiveSkillCount(const BYTE* ReceiveBuffer, int Size)
{
    if (Size < static_cast<int>(sizeof(PRECEIVE_EX_SKILL_COUNT)))
        return;
    auto Data        = (LPPRECEIVE_EX_SKILL_COUNT)ReceiveBuffer;
    int  TargetKey   = ((int)(Data->KeyH) << 8) + Data->KeyL;
    int  targetIndex = FindCharacterIndex(TargetKey);
    if (targetIndex < 0 || targetIndex >= MAX_CHARACTERS_CLIENT)
        return;

    CHARACTER* tc = &CharactersClient[targetIndex];
    OBJECT*    to = &tc->Object;

    if (TargetKey == HeroKey)
    {
        if (auto* state = HeroCombatFeedback())
        {
            const auto now = SDL_GetTicks();
            PlayCombatPhrase(state->NovaStage(Data->m_byType, Data->m_byCount, now), now);
        }
    }
    switch (Data->m_byType)
    {
        case AT_SKILL_NOVA_BEGIN:
            break;

        case AT_SKILL_NOVA:
            to->m_bySkillCount = Data->m_byCount;
            break;
    }
}
