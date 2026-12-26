// 职责：为 MU_ROUTE_CHECKED 视图处理器提供长度前置校验的字节切片，防止 subspan 越界未定义行为。
// 入口：ReceiveMoveCharacter (0xD4) 与 ReceiveMuHelperConfigurationData (0xAE) 在访问结构体前调用。
// 不变量：不修改报文布局；长度不足时返回空可选值，绝不以越界偏移或长度调用 std::span::subspan。
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace Network::Server
{
inline constexpr std::size_t MuHelperConfigHeaderBytes = 4;

inline std::optional<std::span<const std::uint8_t>> SliceMoveCharacterHeader(
    std::span<const std::uint8_t> receiveBuffer,
    std::size_t fixedSizeBytes)
{
    if (fixedSizeBytes == 0 || receiveBuffer.size() < fixedSizeBytes)
    {
        return std::nullopt;
    }

    return receiveBuffer.subspan(0, fixedSizeBytes);
}

inline std::size_t MoveCharacterRequiredBytes(
    std::size_t fixedSizeBytes,
    std::uint8_t pathMetadata,
    std::size_t maxPathSteps)
{
    const std::size_t pathSteps = std::min<std::size_t>(pathMetadata & 0x0Fu, maxPathSteps);
    return fixedSizeBytes + (pathSteps + 1) / 2;
}

inline std::optional<std::span<const std::uint8_t>> SliceMoveCharacterPacket(
    std::span<const std::uint8_t> receiveBuffer,
    std::size_t fixedSizeBytes,
    std::size_t pathMetadataOffset,
    std::size_t maxPathSteps)
{
    const auto fixedSpan = SliceMoveCharacterHeader(receiveBuffer, fixedSizeBytes);
    if (!fixedSpan.has_value() || pathMetadataOffset >= fixedSizeBytes)
    {
        return std::nullopt;
    }

    const std::size_t requiredBytes =
        MoveCharacterRequiredBytes(fixedSizeBytes, (*fixedSpan)[pathMetadataOffset], maxPathSteps);
    if (receiveBuffer.size() < requiredBytes)
    {
        return std::nullopt;
    }

    return fixedSpan;
}

inline std::optional<std::span<const std::uint8_t>> SliceMuHelperConfigurationPayload(
    std::span<const std::uint8_t> receiveBuffer,
    std::size_t payloadSizeBytes)
{
    if (receiveBuffer.size() < MuHelperConfigHeaderBytes)
    {
        return std::nullopt;
    }
    if (receiveBuffer.size() - MuHelperConfigHeaderBytes < payloadSizeBytes)
    {
        return std::nullopt;
    }

    return receiveBuffer.subspan(MuHelperConfigHeaderBytes);
}
}
