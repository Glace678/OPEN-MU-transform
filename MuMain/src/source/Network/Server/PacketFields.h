// PacketFields 只读取已验证边界内的协议整数。
// 调用者先检查包头或条目长度，然后按偏移读取。
// C2 封包的总长是大端，编年史 ID 与商店/传送价格是小端。
// 绝不按宿主字宽、内存对齐或宿主字节序解释网络缓冲区。
// 热路径不分配，也不保存借用的 span。
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace Network::PacketFields
{
using Bytes = std::span<const std::uint8_t>;

inline std::uint16_t Little16(Bytes packet, std::size_t offset)
{
    const unsigned high = static_cast<unsigned>(packet[offset + 1]) << 8;
    return static_cast<std::uint16_t>(high | packet[offset]);
}

inline std::uint32_t Little32(Bytes packet, std::size_t offset)
{
    const auto low = Little16(packet, offset);
    const auto high = static_cast<std::uint32_t>(Little16(packet, offset + 2));
    return (high << 16) | low;
}

inline bool MatchesWideLength(Bytes packet)
{
    constexpr std::size_t highByteOffset = 1;
    constexpr std::size_t lowByteOffset = 2;
    const std::size_t high = static_cast<std::size_t>(packet[highByteOffset]) << 8;
    return (high | packet[lowByteOffset]) == packet.size();
}
}
