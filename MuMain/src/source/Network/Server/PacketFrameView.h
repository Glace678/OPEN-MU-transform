// 职责：在读取主码、子码或业务字段之前验证传输层交付的帧。
// 契约：数据不足时不进入处理器；不根据后面一帧的字节补足当前帧。
#pragma once

#include "PacketDispatchPolicy.h"
#include <cstdint>
#include <span>

namespace Network::Server
{
enum class FrameError { None, MissingHeader, InvalidExtent, MissingSubcode, MissingPayload };

struct CheckedEnvelope
{
    FrameError error = FrameError::MissingHeader;
    std::span<const std::uint8_t> bytes;
    std::uint8_t head = 0;
    std::uint8_t sub = 0;
    bool shortHeader = false;
    bool encrypted = false;
    int minimum = 3;
};

inline CheckedEnvelope InspectEnvelope(std::span<const std::uint8_t> bytes)
{
    CheckedEnvelope result;
    if (bytes.size() < 3)
        return result;
    const auto format = bytes.front();
    result.shortHeader = (format & 1) != 0;
    result.encrypted = format >= 0xC3;
    const int headerSize = result.shortHeader ? 3 : 4;
    result.minimum = headerSize;
    if (bytes.size() < static_cast<std::size_t>(headerSize))
        return result;

    const auto extent = result.shortHeader ? int(bytes[1]) : int(bytes[1]) * 256 + bytes[2];
    if (extent < headerSize || static_cast<std::size_t>(extent) > bytes.size())
    {
        result.error = FrameError::InvalidExtent;
        return result;
    }
    result.bytes = bytes.first(extent);
    result.head = result.bytes[headerSize - 1];
    result.minimum = PacketDispatchPolicy::MinimumDispatchBytes(result.shortHeader, result.head);
    if (extent < result.minimum)
    {
        result.error = FrameError::MissingSubcode;
        return result;
    }
    if (PacketDispatchPolicy::IsMultiplexedHeadCode(result.head))
        result.sub = result.bytes[headerSize];
    result.minimum = PacketDispatchPolicy::ExpectedPacketMinSize(result.shortHeader, result.head, result.sub);
    result.error = extent < result.minimum ? FrameError::MissingPayload : FrameError::None;
    return result;
}
}
