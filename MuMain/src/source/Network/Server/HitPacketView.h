// Both existing ObjectHit layouts share one rendering input; no wire fields are added or reordered.
#pragma once

#include <cstdint>
#include <optional>
#include <span>

namespace Network::Server
{
struct HitPacketView
{
    std::uint16_t TargetId = 0;
    std::uint8_t DamageType = 0;
    std::uint8_t HealthStatus = 0xFF;
    std::uint8_t ShieldStatus = 0xFF;
    std::uint32_t HealthDamage = 0;
    std::uint32_t ShieldDamage = 0;
};

inline std::optional<HitPacketView> ReadHitPacket(std::span<const std::uint8_t> bytes)
{
    if (bytes.empty() || bytes[0] < 0xC1 || bytes[0] > 0xC4)
        return std::nullopt;
    const std::size_t header = (bytes[0] & 1) != 0 ? 3 : 4;
    constexpr std::size_t LegacyPayload = 7, ExtendedPayload = 13;
    if (bytes.size() < header + LegacyPayload)
        return std::nullopt;
    const auto data = bytes.subspan(header);
    HitPacketView result;
    if (data.size() == LegacyPayload)
    {
        result.TargetId = (std::uint16_t(data[0]) << 8) | data[1];
        result.HealthDamage = (std::uint16_t(data[2]) << 8) | data[3];
        result.DamageType = data[4];
        result.ShieldDamage = (std::uint16_t(data[5]) << 8) | data[6];
        return result;
    }
    if (data.size() < ExtendedPayload)
        return std::nullopt;
    const auto little32 = [&](std::size_t offset) {
        return std::uint32_t(data[offset]) | (std::uint32_t(data[offset + 1]) << 8)
            | (std::uint32_t(data[offset + 2]) << 16) | (std::uint32_t(data[offset + 3]) << 24);
    };
    result.DamageType = data[0];
    result.TargetId = data[1] | (std::uint16_t(data[2]) << 8);
    result.HealthStatus = data[3];
    result.ShieldStatus = data[4];
    result.HealthDamage = little32(5);
    result.ShieldDamage = little32(9);
    return result;
}
}
