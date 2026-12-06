// 职责：本机角色手柄战斗反馈。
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

using Cue = Core::Haptics::HapticEvent;

void ControllerCue(Cue cue)
{
    if constexpr (MU_PLATFORM_DESKTOP)
        PublishHaptic(cue);
}

using Network::Server::IsBossCueMonster;
using Network::Server::TargetedCastCue;

namespace CombatHaptics = Core::Haptics::Combat;

CombatHaptics::Feedback* HeroCombatFeedback()
{
    if (MU_PLATFORM_DESKTOP && Hero != nullptr)
    {
        auto& state = CombatHaptics::LocalFeedback();
        state.SetActor(HeroKey, Hero->Class);
        return &state;
    }
    return nullptr;
}

void PlayCombatPhrase(const Core::Haptics::ControllerPhrase& phrase, std::uint64_t now)
{
    if (phrase.count)
        Core::Input::GamepadService::Instance().PublishCombatHaptic(phrase, static_cast<double>(now));
}

void ConfirmLocalSkill(int source, unsigned id, int target, Cue unknown, bool accepted)
{
    if (source != HeroKey)
        return;
    auto* state = HeroCombatFeedback();
    if (!state)
        return;
    if (!CombatHaptics::FindSkill(id))
    {
        if (accepted)
            ControllerCue(unknown); // unmapped custom-server ID; no inferred per-skill signature
        return;
    }
    const auto now = SDL_GetTicks();
    PlayCombatPhrase(state->ConfirmedCast(id, target, now, accepted), now);
}

void Core::Haptics::Combat::OnBasicSubmitted(int target)
{
    if (auto* state = HeroCombatFeedback())
    {
        if (Hero->Object.Type != MODEL_PLAYER)
            return; // transformation art is not a weapon identifier
        const auto blade = [](int type) { return type >= MODEL_SWORD && type < MODEL_MACE + MAX_ITEM_INDEX; };
        const int right = Hero->Weapon[0].Type;
        const int left = Hero->Weapon[1].Type;
        const bool staff = right >= MODEL_STAFF && right < MODEL_STAFF + MAX_ITEM_INDEX;
        const auto style = StyleFromAnimation(Hero->Object.CurrentAction, blade(right) && blade(left), staff);
        const auto now = SDL_GetTicks();
        if (style != AttackStyle::Unidentified)
            Core::Input::GamepadService::Instance().MarkCombatHapticIntent(static_cast<double>(now));
        state->RequestBasic(target, style, now);
    }
}

void Core::Haptics::Combat::OnSkillSubmitted(unsigned skill, int target, bool area)
{
    if (auto* state = HeroCombatFeedback())
    {
        // 0/10000/0xffff are no-target values in area-skill paths.
        if (target < 0 || target > 0x7fff || (area && (target == 0 || target == 10000)))
            target = -1;
        const auto now = SDL_GetTicks();
        if (FindSkill(skill))
            Core::Input::GamepadService::Instance().MarkCombatHapticIntent(static_cast<double>(now));
        state->RequestSkill(skill, target, area, now);
    }
}

void Core::Haptics::Combat::OnTeleportSubmitted(unsigned x, unsigned y)
{
    if (auto* state = HeroCombatFeedback(); state && x < 256 && y < 256)
        state->RequestTeleport(x, y, gMapManager.WorldActive, SDL_GetTicks());
}
