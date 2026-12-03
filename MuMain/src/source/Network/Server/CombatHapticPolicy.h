#pragma once

#include "Core/Haptics/Haptics.h"
#include <span>

namespace Network::Server
{
using Core::Haptics::HapticEvent;

// 0x26 / FD is an explicit failed use, not the 0xFF current-stats refresh.
constexpr bool IsItemUseFailure(std::span<const std::uint8_t> packet)
{
    return (packet.size() == 9 || packet.size() == 12) && packet[0] == 0xC1 &&
           packet[1] == packet.size() && packet[2] == 0x26 && packet[3] == 0xFD;
}

// The paired OpenMU server sends ObjectHitExtended to the victim and attacker
// (or summon owner), not to all observers. Unlike animation, it has no source
// field: never attribute it using the last animation observed on the client.
constexpr std::optional<HapticEvent> HitFeedback(bool heroVictim, bool personalOutgoingResult,
                                                 bool damage, unsigned kind, bool multi)
{
    if (heroVictim)
        return damage ? std::optional{HapticEvent::Injured} : std::nullopt;
    if (!personalOutgoingResult || kind == 4 || kind == 5) // passive reflected / poison ticks are not strikes
        return std::nullopt;
    if (!damage)
        return HapticEvent::Miss;
    if (multi || kind == 1 || kind == 2) // ignore defence / excellent
        return HapticEvent::HeavyHit;
    if (kind == 3)
        return HapticEvent::CriticalHit;
    return HapticEvent::NormalHit;
}

constexpr std::optional<HapticEvent> KillFeedback(bool heroVictim, bool heroKiller, bool monster, bool boss)
{
    if (heroVictim)
        return HapticEvent::Died;
    if (heroKiller && monster)
        return boss ? HapticEvent::BossDefeated : HapticEvent::MonsterDefeated;
    return std::nullopt;
}
}
