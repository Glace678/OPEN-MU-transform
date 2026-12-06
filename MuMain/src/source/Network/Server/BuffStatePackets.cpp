// 职责：增益状态与特效生命周期。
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

static bool ClearExceptionalBuff(eBuffState buff, OBJECT* o)
{
    switch (buff)
    {
        case eBuff_SoulPotion: {
            if (o->Type >= MODEL_CRYWOLF_ALTAR1 && o->Type <= MODEL_CRYWOLF_ALTAR5)
            {
                g_CharacterUnRegisterBuff(o, eBuff_CrywolfAltarEnable);
                return false;
            }
        }
        break;

        case eBuff_RemovalMagic: {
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
        }
        break;
    }

    return true;
}

bool CheckExceptionBuff(eBuffState buff, OBJECT* o, bool iserase)
{
    if (iserase)
        return ClearExceptionalBuff(buff, o);

    switch (buff)
    {
        case eBuff_CastleRegimentAttack3: {
            g_CharacterUnRegisterBuff(o, eBuff_CastleRegimentDefense);
        }
        break;
        case eBuff_SoulPotion: {
            if (o->Type >= MODEL_CRYWOLF_ALTAR1 && o->Type <= MODEL_CRYWOLF_ALTAR5)
            {
                g_CharacterRegisterBuff(o, eBuff_CrywolfAltarEnable);
                return false;
            }
        }
        break;
        case eBuff_CastleGateIsOpen: {
            if (o->Type >= MODEL_CRYWOLF_ALTAR1 && o->Type <= MODEL_CRYWOLF_ALTAR5)
            {
                g_CharacterRegisterBuff(o, eBuff_CrywolfAltarDisable);
                return false;
            }
        }
        break;
        case eBuff_CastleRegimentDefense: {
            if (o->Type >= MODEL_CRYWOLF_ALTAR1 && o->Type <= MODEL_CRYWOLF_ALTAR5)
            {
                g_CharacterRegisterBuff(o, eBuff_CrywolfAltarContracted);
                return false;
            }
            else
            {
                g_TokenCharacterBuff(o, eBuff_CastleRegimentDefense);
                return false;
            }
        }
        break;
        case eBuff_CastleRegimentAttack1: {
            if (o->Type >= MODEL_CRYWOLF_ALTAR1 && o->Type <= MODEL_CRYWOLF_ALTAR5)
            {
                g_CharacterRegisterBuff(o, eBuff_CrywolfAltarAttempt);
                return false;
            }
            else if (g_isCharacterBuff(o, eBuff_CastleRegimentDefense))
            {
                g_CharacterUnRegisterBuff(o, eBuff_CastleRegimentDefense);
            }
        }
        break;
        case eBuff_RemovalMagic: {
            if (o->Type >= MODEL_CRYWOLF_ALTAR1 && o->Type <= MODEL_CRYWOLF_ALTAR5)
            {
                g_CharacterRegisterBuff(o, eBuff_CrywolfAltarOccufied);
                return false;
            }
        }
        break;
        case eBuff_CastleRegimentAttack2: {
            if (g_isCharacterBuff(o, eBuff_CastleRegimentDefense))
                g_CharacterUnRegisterBuff(o, eBuff_CastleRegimentDefense);
        }
        break;
    }
    return true;
}

static bool StartHalloweenAndSealsLogic(eBuffState buff, int bufftime)
{
    switch (buff)
    {
        case eBuff_Hellowin1:
        case eBuff_Hellowin2:
        case eBuff_Hellowin3:
        case eBuff_Hellowin4:
        case eBuff_Hellowin5: {
            g_RegisterBuffTime(buff, bufftime);

            if (buff == eBuff_Hellowin2)
            {
                CharacterMachine->CalculateDamage();
            }
            if (buff == eBuff_Hellowin3)
            {
                CharacterMachine->CalculateDefense();
            }
        }
        return true;
        case eBuff_PcRoomSeal1:
        case eBuff_PcRoomSeal2:
        case eBuff_PcRoomSeal3: {
            g_RegisterBuffTime(buff, bufftime);
        }
        return true;
        case eBuff_Seal1:
        case eBuff_Seal2:
        case eBuff_Seal3:
        case eBuff_Seal4:
        case eBuff_Seal_HpRecovery:
        case eBuff_Seal_MpRecovery:
        case eBuff_GuardCharm:
        case eBuff_ItemGuardCharm:
        case eBuff_AscensionSealMaster:
        case eBuff_WealthSealMaster:
        case eBuff_NewWealthSeal:
        case eBuff_AG_Addition:
        case eBuff_SD_Addition:
        case eBuff_PartyExpBonus: {
            g_RegisterBuffTime(buff, bufftime);
        }
        return true;
    }
    return false;
}

static bool StartScrollsAndPotionsLogic(eBuffState buff, int bufftime)
{
    switch (buff)
    {
        case eBuff_EliteScroll1:
        case eBuff_EliteScroll2:
        case eBuff_EliteScroll3:
        case eBuff_EliteScroll4:
        case eBuff_EliteScroll5:
        case eBuff_EliteScroll6:
        case eBuff_Scroll_Battle:
        case eBuff_Scroll_Strengthen:
        case eBuff_Scroll_Healing: {
            g_RegisterBuffTime(buff, bufftime);

            if (buff == eBuff_EliteScroll2)
            {
                CharacterMachine->CalculateDefense();
            }
            else if (buff == eBuff_EliteScroll3)
            {
                CharacterMachine->CalculateDamage();
            }
            else if (buff == eBuff_EliteScroll4)
            {
                CharacterMachine->CalculateMagicDamage();
            }
        }
        return true;
        case eBuff_SecretPotion1:
        case eBuff_SecretPotion2:
        case eBuff_SecretPotion3:
        case eBuff_SecretPotion4:
        case eBuff_SecretPotion5: {
            g_RegisterBuffTime(buff, bufftime);

            CharacterMachine->CalculateAll();
        }
        return true;
        case eBuff_CherryBlossom_Liguor:
        case eBuff_CherryBlossom_RiceCake:
        case eBuff_CherryBlossom_Petal: {
            g_RegisterBuffTime(buff, bufftime);

            if (buff == eBuff_CherryBlossom_Petal)
            {
                CharacterMachine->CalculateDamage();
            }
        }
        return true;
        case eBuff_SwellOfMagicPower: {
            g_RegisterBuffTime(buff, bufftime);

            if (buff == eBuff_SwellOfMagicPower)
            {
                CharacterMachine->CalculateMagicDamage();
            }
        }
        return true;
    }
    return false;
}

static bool StartSeasonalAndDuelLogic(eBuffState buff, int bufftime)
{
    switch (buff)
    {
        case eBuff_BlessingOfXmax:
        case eBuff_CureOfSanta:
        case eBuff_SafeGuardOfSanta:
        case eBuff_StrengthOfSanta:
        case eBuff_DefenseOfSanta:
        case eBuff_QuickOfSanta:
        case eBuff_LuckOfSanta: {
            g_RegisterBuffTime(buff, bufftime);

            wchar_t _Temp[256] = {};

            if (buff == eBuff_BlessingOfXmax)
            {
                g_pSystemLogBox->AddText(I18N::Game::TheAttackAndDefensePowerHaveIncreased,
                                         SEASON3B::TYPE_SYSTEM_MESSAGE);
                CharacterMachine->CalculateDamage();
                CharacterMachine->CalculateDefense();
            }
            else if (buff == eBuff_StrengthOfSanta)
            {
                mu_swprintf_trunc(_Temp, I18N::Game::AttackPowerHasIncreasedOfD, 30);
                g_pSystemLogBox->AddText(_Temp, SEASON3B::TYPE_SYSTEM_MESSAGE);

                CharacterMachine->CalculateDamage();
            }
            else if (buff == eBuff_DefenseOfSanta)
            {
                mu_swprintf_trunc(_Temp, I18N::Game::DefenseHasIncreasedOfD, 100);
                g_pSystemLogBox->AddText(_Temp, SEASON3B::TYPE_SYSTEM_MESSAGE);

                CharacterMachine->CalculateDefense();
            }
            else if (buff == eBuff_QuickOfSanta)
            {
                mu_swprintf_trunc(_Temp, I18N::Game::AttackSpeedHasIncreasedOfD, 15);
                g_pSystemLogBox->AddText(_Temp, SEASON3B::TYPE_SYSTEM_MESSAGE);
            }
            else if (buff == eBuff_LuckOfSanta)
            {
                mu_swprintf_trunc(_Temp, I18N::Game::AGRecoverySpeedHasIncreasedOfD, 10);
                g_pSystemLogBox->AddText(_Temp, SEASON3B::TYPE_SYSTEM_MESSAGE);
            }
            else if (buff == eBuff_CureOfSanta)
            {
                mu_swprintf_trunc(_Temp, I18N::Game::MaximumLifeHasBeenIncreasedOfD, 500);
                g_pSystemLogBox->AddText(_Temp, SEASON3B::TYPE_SYSTEM_MESSAGE);
            }
            else if (buff == eBuff_SafeGuardOfSanta)
            {
                mu_swprintf_trunc(_Temp, I18N::Game::MaximumManaHasIncreasedOfD, 500);
                g_pSystemLogBox->AddText(_Temp, SEASON3B::TYPE_SYSTEM_MESSAGE);
            }
        }
        return true;
        case eBuff_DuelWatch: {
            g_pNewUISystem->HideAll();
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_MAINFRAME);
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_BUFF_WINDOW);
            g_pNewUISystem->Show(SEASON3B::INTERFACE_DUELWATCH_MAINFRAME);
            g_pNewUISystem->Show(SEASON3B::INTERFACE_DUELWATCH_USERLIST);
        }
        return true;
        case eBuff_HonorOfGladiator: {
            g_RegisterBuffTime(buff, bufftime);
        }
        return true;
    }
    return false;
}

void InsertBuffLogicalEffect(eBuffState buff, OBJECT* o, const int bufftime)
{
    if (!o || !Hero || o != &Hero->Object)
        return;

    if (StartHalloweenAndSealsLogic(buff, bufftime))
        return;
    if (StartScrollsAndPotionsLogic(buff, bufftime))
        return;
    (void)StartSeasonalAndDuelLogic(buff, bufftime);
}

static bool ClearHalloweenAndSealsLogic(eBuffState buff)
{
    switch (buff)
    {
        case eBuff_Hellowin1:
        case eBuff_Hellowin2:
        case eBuff_Hellowin3:
        case eBuff_Hellowin4:
        case eBuff_Hellowin5: {
            g_UnRegisterBuffTime(buff);

            if (buff == eBuff_Hellowin2)
            {
                int iBaseClass = gCharacterManager.GetBaseClass(Hero->Class);

                if (iBaseClass == CLASS_WIZARD || iBaseClass == CLASS_DARK || iBaseClass == CLASS_SUMMONER)
                {
                    CharacterMachine->CalculateMagicDamage();
                }
                else
                {
                    CharacterMachine->CalculateDamage();
                }
            }
            else if (buff == eBuff_Hellowin3)
            {
                CharacterMachine->CalculateDefense();
            }
        }
        return true;
        case eBuff_PcRoomSeal1:
        case eBuff_PcRoomSeal2:
        case eBuff_PcRoomSeal3: {
            g_UnRegisterBuffTime(buff);
        }
        return true;
        case eBuff_Seal1:
        case eBuff_Seal2:
        case eBuff_Seal3:
        case eBuff_Seal4:
        case eBuff_Seal_HpRecovery:
        case eBuff_Seal_MpRecovery:
        case eBuff_GuardCharm:
        case eBuff_ItemGuardCharm:
        case eBuff_AscensionSealMaster:
        case eBuff_WealthSealMaster:
        case eBuff_NewWealthSeal:
        case eBuff_AG_Addition:
        case eBuff_SD_Addition:
        case eBuff_PartyExpBonus: {
            g_UnRegisterBuffTime(buff);
        }
        return true;
    }
    return false;
}

static bool ClearScrollsAndPotionsLogic(eBuffState buff)
{
    switch (buff)
    {
        case eBuff_EliteScroll1:
        case eBuff_EliteScroll2:
        case eBuff_EliteScroll3:
        case eBuff_EliteScroll4:
        case eBuff_EliteScroll5:
        case eBuff_EliteScroll6:
        case eBuff_Scroll_Battle:
        case eBuff_Scroll_Strengthen:
        case eBuff_Scroll_Healing: {
            g_UnRegisterBuffTime(buff);

            if (buff == eBuff_EliteScroll2)
            {
                CharacterMachine->CalculateDefense();
            }
            else if (buff == eBuff_EliteScroll3)
            {
                CharacterMachine->CalculateDamage();
            }
            else if (buff == eBuff_EliteScroll4)
            {
                CharacterMachine->CalculateMagicDamage();
            }
        }
        return true;
        case eBuff_SecretPotion1:
        case eBuff_SecretPotion2:
        case eBuff_SecretPotion3:
        case eBuff_SecretPotion4:
        case eBuff_SecretPotion5: {
            g_UnRegisterBuffTime(buff);

            CharacterMachine->CalculateAll();
        }
        return true;
        case eBuff_CherryBlossom_Liguor:
        case eBuff_CherryBlossom_RiceCake:
        case eBuff_CherryBlossom_Petal: {
            g_UnRegisterBuffTime(buff);

            if (buff == eBuff_CherryBlossom_Petal)
            {
                CharacterMachine->CalculateDamage();
            }
        }
        return true;
        case eBuff_SwellOfMagicPower: {
            g_UnRegisterBuffTime(buff);

            CharacterMachine->CalculateMagicDamage();
        }
        return true;
    }
    return false;
}

static bool ClearSeasonalAndDuelLogic(eBuffState buff)
{
    switch (buff)
    {
        case eBuff_BlessingOfXmax:
        case eBuff_CureOfSanta:
        case eBuff_SafeGuardOfSanta:
        case eBuff_StrengthOfSanta:
        case eBuff_DefenseOfSanta:
        case eBuff_QuickOfSanta:
        case eBuff_LuckOfSanta: {
            g_UnRegisterBuffTime(buff);

            if (buff == eBuff_BlessingOfXmax)
            {
                CharacterMachine->CalculateDamage();
                CharacterMachine->CalculateDefense();
            }
            else if (buff == eBuff_StrengthOfSanta)
            {
                CharacterMachine->CalculateDamage();
            }
            else if (buff == eBuff_DefenseOfSanta)
            {
                CharacterMachine->CalculateDefense();
            }
        }
        return true;
        case eBuff_DuelWatch: {
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_DUELWATCH_MAINFRAME);
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_DUELWATCH_USERLIST);
            g_pNewUISystem->Show(SEASON3B::INTERFACE_MAINFRAME);
            g_pNewUISystem->Show(SEASON3B::INTERFACE_BUFF_WINDOW);
        }
        return true;
        case eBuff_HonorOfGladiator: {
            g_UnRegisterBuffTime(buff);
        }
        return true;
    }
    return false;
}

void ClearBuffLogicalEffect(eBuffState buff, OBJECT* o)
{
    if (!o || !Hero || o != &Hero->Object)
        return;

    if (ClearHalloweenAndSealsLogic(buff))
        return;
    if (ClearScrollsAndPotionsLogic(buff))
        return;
    (void)ClearSeasonalAndDuelLogic(buff);
}

static void StartStunVisual(OBJECT* o)
{
    DeleteEffect(BITMAP_SKULL, o, 5);

    vec3_t Angle;
    vec3_t Position;
    VectorCopy(o->Position, Position);
    Vector(0.f, 0.f, 90.f, Angle);
    CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 8, o, 30.0f);
    Position[2] -= 10.f;
    Vector(0.f, 0.f, 180.f, Angle);
    CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 8, o, 30.0f);
    Position[2] -= 10.f;
    Vector(0.f, 0.f, 270.f, Angle);
    CreateJoint(MODEL_SPEARSKILL, Position, Position, Angle, 8, o, 30.0f);
}

static bool StartTempleAndDebuffVisuals(eBuffState buff, OBJECT* o)
{
    switch (buff)
    {
        case eBuff_CursedTempleProdection: {
            if (o->Type == MODEL_PLAYER)
            {
                DeleteEffect(MODEL_CURSEDTEMPLE_PRODECTION_SKILL, o);
                DeleteEffect(MODEL_SHIELD_CRASH, o);
                DeleteEffect(BITMAP_SHOCK_WAVE, o);
                vec3_t Light;
                Vector(0.3f, 0.3f, 0.8f, Light);
                CreateEffect(MODEL_CURSEDTEMPLE_PRODECTION_SKILL, o->Position, o->Angle, Light, 0, o);
                CreateEffect(MODEL_SHIELD_CRASH, o->Position, o->Angle, Light, 1, o);
                CreateEffect(BITMAP_SHOCK_WAVE, o->Position, o->Angle, Light, 10, o);
            }
        }
        return true;
        case eBuff_WizDefense: {
            if (o->Type == MODEL_PLAYER)
            {
                PlayBuffer(SOUND_SOULBARRIER);
                DeleteJoint(MODEL_SPEARSKILL, o, 0);
                for (int j = 0; j < 5; ++j)
                {
                    CreateJoint(MODEL_SPEARSKILL, o->Position, o->Position, o->Angle, 0, o, 50.0f);
                }
            }
        }
        return true;
        case eBuff_AddAG: {
            DeleteEffect(BITMAP_LIGHT, o, 2);
            CreateEffect(BITMAP_LIGHT, o->Position, o->Angle, o->Light, 2, o);
        }
        return true;
        case eBuff_Life: {
            DeleteEffect(BITMAP_LIGHT, o, 1);
            CreateEffect(BITMAP_LIGHT, o->Position, o->Angle, o->Light, 1, o);
        }
        return true;
        case eDeBuff_Harden: {
            vec3_t Angle;
            VectorCopy(o->Angle, Angle);

            DeleteEffect(MODEL_ICE, o, 1);
            CreateEffect(MODEL_ICE, o->Position, Angle, o->Light, 1, o);

            Angle[2] += 180.f;
            CreateEffect(MODEL_ICE, o->Position, Angle, o->Light, 2, o);
        }
        return true;
        case eDeBuff_Defense: {
            vec3_t Light = {1.0f, 1.f, 1.f};
            DeleteEffect(BITMAP_SKULL, o, 0);
            CreateEffect(BITMAP_SKULL, o->Position, o->Angle, Light, 0, o);

            PlayBuffer(SOUND_BLOODATTACK, o);
        }
        return true;
        case eDeBuff_Stun:
            StartStunVisual(o);
            return true;
        case eDeBuff_NeilDOT: {
            g_SummonSystem.CreateDamageOfTimeEffect(AT_SKILL_SUMMON_REQUIEM, o);
        }
        return true;
        case eDeBuff_SahamuttDOT: {
            g_SummonSystem.CreateDamageOfTimeEffect(AT_SKILL_SUMMON_EXPLOSION, o);
        }
        return true;
    }
    return false;
}

static bool StartDebuffAndRageVisuals(eBuffState buff, OBJECT* o)
{
    switch (buff)
    {
        case eBuff_Thorns: {
            vec3_t vLight;
            Vector(0.9f, 0.6f, 0.1f, vLight);
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 43, o, 50.f, 0, 0, 0, 0, vLight);
        }
        return true;
        case eDeBuff_Blind: {
            vec3_t vLight;
            Vector(1.0f, 1.0f, 1.0f, vLight);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o->Position, o->Angle, vLight, 3, o);
        }
        return true;
        case eDeBuff_Sleep: {
            vec3_t vLight;
            Vector(0.7f, 0.1f, 0.9f, vLight);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o->Position, o->Angle, vLight, 4, o);
        }
        return true;
        case eDeBuff_AttackDown: {
            vec3_t vLight;
            Vector(1.4f, 0.2f, 0.2f, vLight);
            CreateEffect(BITMAP_SHINY + 6, o->Position, o->Angle, vLight, 1, o, -1, 0, 0, 0, 0.5f);
            CreateEffect(BITMAP_PIN_LIGHT, o->Position, o->Angle, vLight, 1, o, -1, 0, 0, 0, 1.f);
        }
        return true;
        case eDeBuff_DefenseDown: {
            vec3_t vLight;
            Vector(0.25f, 1.0f, 0.7f, vLight);
            CreateEffect(BITMAP_SHINY + 6, o->Position, o->Angle, vLight, 2, o, -1, 0, 0, 0, 0.5f);
            CreateEffect(BITMAP_PIN_LIGHT, o->Position, o->Angle, vLight, 2, o, -1, 0, 0, 0, 1.f);
        }
        return true;
        case eBuff_Berserker: {
            vec3_t vLight[2];
            Vector(0.9f, 0.0f, 0.1f, vLight[0]);
            Vector(1.0f, 1.0f, 1.0f, vLight[1]);
            for (int i = 0; i < 4; ++i)
            {
                DeleteEffect(BITMAP_ORORA, o, i);
                CreateEffect(BITMAP_ORORA, o->Position, o->Angle, vLight[0], i, o);
                if (i == 2 || i == 3)
                {
                    DeleteEffect(BITMAP_SPARK + 2, o, i);
                    CreateEffect(BITMAP_SPARK + 2, o->Position, o->Angle, vLight[1], i, o);
                }
            }
            DeleteEffect(BITMAP_LIGHT_MARKS, o);
            CreateEffect(BITMAP_LIGHT_MARKS, o->Position, o->Angle, vLight[0], 0, o);
        }
        return true;
    }
    return false;
}

static bool StartRageAndEventVisuals(eBuffState buff, OBJECT* o)
{
    switch (buff)
    {
        case eDeBuff_FlameStrikeDamage: {
            CreateEffect(BITMAP_FIRE_CURSEDLICH, o->Position, o->Angle, o->Light, 2, o);
        }
        return true;
        case eDeBuff_GiganticStormDamage: {
            DeleteEffect(BITMAP_JOINT_THUNDER, o, 0);
            CreateEffect(BITMAP_JOINT_THUNDER, o->Position, o->Angle, o->Light, 0, o);
        }
        return true;
        case eDeBuff_LightningShockDamage: {
            CreateEffect(MODEL_LIGHTNING_SHOCK, o->Position, o->Angle, o->Light, 2, o);
        }
        return true;
        case eDeBuff_BlowOfDestruction: {
            CreateEffect(MODEL_ICE, o->Position, o->Angle, o->Light);
        }
        return true;
        case eBuff_Doppelganger_Ascension: {
            PlayBuffer(SOUND_SKILL_BERSERKER);
            CreateEffect(MODEL_CHANGE_UP_EFF, o->Position, o->Angle, o->Light, 2, o);
            CreateEffect(MODEL_CHANGE_UP_CYLINDER, o->Position, o->Angle, o->Light, 2, o);
            CreateEffect(MODEL_INFINITY_ARROW3, o->Position, o->Angle, o->Light, 1, o);
        }
        return true;
        case eBuff_SD_Addition: {
            DeleteEffect(MODEL_EFFECT_SD_AURA, o);
            CreateEffect(MODEL_EFFECT_SD_AURA, o->Position, o->Angle, o->Light, 0, o);
        }
        return true;
        case eBuff_AG_Addition: {
            DeleteParticle(BITMAP_AG_ADDITION_EFFECT);

            for (int i = 0; i < 5; ++i)
            {
                CreateParticle(BITMAP_AG_ADDITION_EFFECT, o->Position, o->Angle, o->Light, 0, 1.0f, o);
                CreateParticle(BITMAP_AG_ADDITION_EFFECT, o->Position, o->Angle, o->Light, 1, 1.0f, o);
                CreateParticle(BITMAP_AG_ADDITION_EFFECT, o->Position, o->Angle, o->Light, 2, 1.0f, o);
            }
        }
        return true;
        case eBuff_Att_up_Ourforces: {
            DeleteEffect(BITMAP_LIGHT_RED, o, 1);
            CreateEffect(BITMAP_LIGHT_RED, o->Position, o->Angle, o->Light, 1, o, -1, 0, 0, 0, 1.5f);
        }
        return true;
        case eBuff_Hp_up_Ourforces: {
            DeleteEffect(BITMAP_LIGHT_RED, o, 0);
            CreateEffect(BITMAP_LIGHT_RED, o->Position, o->Angle, o->Light, 0, o, -1, 0, 0, 0, 1.5f);
        }
        return true;
        case eBuff_Def_up_Ourforces: {
            DeleteEffect(BITMAP_LIGHT_RED, o, 2);
            CreateEffect(BITMAP_LIGHT_RED, o->Position, o->Angle, o->Light, 2, o, -1, 0, 0, 0, 1.5f);
        }
        return true;
    }
    return false;
}

void InsertBuffPhysicalEffect(eBuffState buff, OBJECT* o)
{
    if (StartTempleAndDebuffVisuals(buff, o))
        return;
    if (StartDebuffAndRageVisuals(buff, o))
        return;
    (void)StartRageAndEventVisuals(buff, o);
}

static bool ClearTempleAndDebuffVisuals(eBuffState buff, OBJECT* o)
{
    switch (buff)
    {
        case eBuff_CursedTempleProdection: {
            if (g_isCharacterBuff(o, eBuff_CursedTempleProdection))
            {
                DeleteEffect(MODEL_CURSEDTEMPLE_PRODECTION_SKILL, o);
            }
        }
        return true;
        case eBuff_Defense: {
            DeleteJoint(MODEL_SPEARSKILL, o, 4);
            DeleteJoint(MODEL_SPEARSKILL, o, 9);
        }
        return true;
        case eBuff_AddAG: {
            DeleteEffect(BITMAP_LIGHT, o, 2);
        }
        return true;
        case eBuff_Life: {
            DeleteEffect(BITMAP_LIGHT, o, 1);
        }
        return true;
        case eBuff_WizDefense: {
            if (o->Type == MODEL_PLAYER)
            {
                DeleteJoint(MODEL_SPEARSKILL, o, 0);
            }
        }
        return true;
        case eBuff_HelpNpc: {
            DeleteJoint(MODEL_SPEARSKILL, o, 4);
            DeleteJoint(MODEL_SPEARSKILL, o, 9);
        }
        return true;
        case eBuff_RemovalMagic: {
            DeleteEffect(BITMAP_LIGHT, o, 2);
            DeleteEffect(BITMAP_LIGHT, o, 1);
            DeleteEffect(BITMAP_SKULL, o, 0);
            DeleteJoint(MODEL_SPEARSKILL, o, 4);
            DeleteJoint(MODEL_SPEARSKILL, o, 9);
            DeleteJoint(MODEL_SPEARSKILL, o, 0);
        }
        return true;
        case eDeBuff_CursedTempleRestraint: {
            if (g_isCharacterBuff(o, eDeBuff_CursedTempleRestraint))
            {
                DeleteEffect(MODEL_CURSEDTEMPLE_RESTRAINT_SKILL, o);
            }
        }
        return true;
        case eDeBuff_Defense: {
            DeleteEffect(BITMAP_SKULL, o, 0);
        }
        return true;
        case eDeBuff_Stun: {
            DeleteEffect(BITMAP_SKULL, o, 5);
        }
        return true;
        case eDeBuff_NeilDOT: {
            g_SummonSystem.RemoveDamageOfTimeEffect(AT_SKILL_SUMMON_REQUIEM, o);
        }
        return true;
        case eDeBuff_SahamuttDOT: {
            g_SummonSystem.RemoveDamageOfTimeEffect(AT_SKILL_SUMMON_EXPLOSION, o);
        }
        return true;
    }
    return false;
}

static bool ClearDebuffAndRageVisuals(eBuffState buff, OBJECT* o)
{
    switch (buff)
    {
        case eBuff_Thorns: {
            DeleteJoint(BITMAP_FLARE, o, 43);
        }
        return true;
        case eDeBuff_Sleep: {
            DeleteEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o, 4);
        }
        return true;
        case eDeBuff_Blind: {
            DeleteEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o, 3);
        }
        return true;
        case eDeBuff_AttackDown:
            DeleteEffect(BITMAP_SHINY + 6, o, 1);
            DeleteEffect(BITMAP_PIN_LIGHT, o, 1);
            return true;
        case eDeBuff_DefenseDown:
            DeleteEffect(BITMAP_SHINY + 6, o, 2);
            DeleteEffect(BITMAP_PIN_LIGHT, o, 2);
            return true;
        case eBuff_Berserker: {
            for (int i = 0; i < 4; ++i)
            {
                DeleteEffect(BITMAP_ORORA, o, i);
                if (i == 2 || i == 3)
                    DeleteEffect(BITMAP_SPARK + 2, o, i);
            }
            DeleteEffect(BITMAP_LIGHT_MARKS, o);
        }
        return true;
    }
    return false;
}

static bool ClearRageAndEventVisuals(eBuffState buff, OBJECT* o)
{
    switch (buff)
    {
        case eDeBuff_FlameStrikeDamage: {
            // 			DeleteEffect(BITMAP_FIRE_CURSEDLICH, o, 2);
        }
        return true;
        case eDeBuff_GiganticStormDamage: {
            // 			DeleteEffect(BITMAP_JOINT_THUNDER, o, 0);
        }
        return true;
        case eDeBuff_LightningShockDamage: {
            // 			DeleteEffect(MODEL_LIGHTNING_SHOCK, o, 2);
        }
        return true;
        case eDeBuff_BlowOfDestruction: {
        }
        return true;
        case eBuff_SwellOfMagicPower: {
            DeleteEffect(MODEL_SWELL_OF_MAGICPOWER_BUFF_EFF, o, 0);
        }
        return true;
        case eBuff_Doppelganger_Ascension: {
            DeleteEffect(BITMAP_JOINT_THUNDER, o, 0);
        }
        return true;
        case eBuff_SD_Addition: {
            DeleteEffect(MODEL_EFFECT_SD_AURA, o);
        }
        return true;
        case eBuff_AG_Addition: {
            DeleteParticle(BITMAP_AG_ADDITION_EFFECT);
        }
        return true;
        case eBuff_Att_up_Ourforces: {
            DeleteEffect(BITMAP_LIGHT_RED, o, 1);
        }
        return true;
        case eBuff_Hp_up_Ourforces: {
            DeleteEffect(BITMAP_LIGHT_RED, o, 0);
        }
        return true;
        case eBuff_Def_up_Ourforces: {
            DeleteEffect(BITMAP_LIGHT_RED, o, 2);
        }
        return true;
    }
    return false;
}

void ClearBuffPhysicalEffect(eBuffState buff, OBJECT* o)
{
    if (ClearTempleAndDebuffVisuals(buff, o))
        return;
    if (ClearDebuffAndRageVisuals(buff, o))
        return;
    (void)ClearRageAndEventVisuals(buff, o);
}

void RegisterBuff(eBuffState buff, OBJECT* o, const int bufftime)
{
    if (!o)
    {
        return;
    }

    if (gMapManager.InChaosCastle() && (!Hero || o != &Hero->Object))
    {
        return;
    }

    eBuffClass buffclasstype = g_IsBuffClass(buff);

    if (buffclasstype != eBuffClass_Count)
    {
        InsertBuffPhysicalEffect(buff, o);
    }

    if (CheckExceptionBuff(buff, o, false))
    {
        g_CharacterRegisterBuff(o, buff);

        if (buffclasstype != eBuffClass_Count)
        {
            InsertBuffLogicalEffect(buff, o, bufftime);
        }
    }
}

void UnRegisterBuff(eBuffState buff, OBJECT* o)
{
    if (!o)
    {
        return;
    }

    eBuffClass buffclasstype = g_IsBuffClass(buff);

    if (buffclasstype != eBuffClass_Count)
    {
        ClearBuffPhysicalEffect(buff, o);
    }

    if (CheckExceptionBuff(buff, o, true))
    {
        g_CharacterUnRegisterBuff(o, buff);

        if (buffclasstype != eBuffClass_Count)
        {
            ClearBuffLogicalEffect(buff, o);
        }
    }
}
