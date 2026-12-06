// 职责：本机角色手柄战斗反馈。
// 契约：只在主线程消费已校验的消息，保持既有处理顺序。
#include "stdafx.h"
#include "Network/Server/PacketFeedback.h"
#include "Network/Server/CastleSiegePackets.h"
#include <algorithm>
#include <cstdlib>
#include <memory>
#include "UI/Legacy/UIManager.h"
#include "Core/Haptics/ClientCombatFeedback.h"
#include "Network/Server/WSclient.h"

#include "Core/Platform/PlatformDetect.h"
#include "GameLogic/Items/InventoryUtils.h"

#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
#include "GameShop/InGameShopSystem.h"
#include "GameShop/MsgBoxIGSCommon.h"
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM

#ifdef PBG_ADD_SECRETBUFF
#include "FatigueTimeSystem.h"
#endif  //PBG_ADD_SECRETBUFF
#include <codecvt>
#include <cwchar>
#include <limits>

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
