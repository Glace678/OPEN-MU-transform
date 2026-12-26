// 职责：在 ASan/UBSan 下验证 0xD4 与 0xAE 处理器切片守卫，拒绝截断帧且保持合法帧行为。
// 入口：独立原生测试目标 packet_subspan_guard_tests，由 CTest 执行。
// 不变量：使用按精确长度分配的堆缓冲区，确保任何越界读取或 subspan 越界都会被立即捕获。
#include "Network/Server/PacketFrameView.h"
#include "Network/Server/PacketSpanGuard.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace
{
using namespace Network::Server;

constexpr std::size_t MoveFixedBytes = 10;
constexpr std::size_t MovePathMetadataOffset = 9;
constexpr std::size_t MaxPathSteps = 15;
constexpr std::size_t MuHelperPayloadBytes = 245;

bool Expect(bool condition, const char* message)
{
    if (!condition)
    {
        std::fprintf(stderr, "packet_subspan_guard_tests FAILED: %s\n", message);
    }
    return condition;
}

bool TestTruncatedMoveCharacterFrames()
{
    const std::vector<std::uint8_t> shortEnvelope{0xC1, 0x03, 0xD4};
    const auto shortInspected = InspectEnvelope(shortEnvelope);
    if (!Expect(shortInspected.error == FrameError::MissingPayload && shortInspected.minimum == 7,
                "3-byte 0xC1 0x03 0xD4 envelope is rejected at 7-byte policy floor"))
    {
        return false;
    }
    if (!Expect(!SliceMoveCharacterHeader(shortEnvelope, MoveFixedBytes).has_value(),
                "3-byte 0xD4 frame must be rejected before subspan"))
    {
        return false;
    }

    const std::vector<std::uint8_t> sevenByteEnvelope{0xC1, 0x07, 0xD4, 0x01, 0x02, 10, 20};
    const auto sevenInspected = InspectEnvelope(sevenByteEnvelope);
    if (!Expect(sevenInspected.error == FrameError::None && sevenInspected.head == 0xD4 &&
                    sevenInspected.bytes.size() == 7,
                "7-byte 0xC1 0x07 0xD4 envelope passes InspectEnvelope for MU_ROUTE_CHECKED handler"))
    {
        return false;
    }
    if (!Expect(!SliceMoveCharacterHeader(sevenInspected.bytes, MoveFixedBytes).has_value(),
                "7-byte 0xD4 frame must be rejected before subspan(0, sizeof(PMOVE_CHARACTER))"))
    {
        return false;
    }

    for (std::size_t sizeBytes = 0; sizeBytes < MoveFixedBytes; ++sizeBytes)
    {
        std::vector<std::uint8_t> buffer(sizeBytes, 0xD4);
        if (!Expect(!SliceMoveCharacterHeader(buffer, MoveFixedBytes).has_value(),
                    "0xD4 frame shorter than PMOVE_CHARACTER must be rejected"))
        {
            return false;
        }
    }

    std::vector<std::uint8_t> missingPath{0xC1, 0x0A, 0xD4, 0x01, 0x02, 10, 20, 11, 21, 0x32};
    return Expect(SliceMoveCharacterHeader(missingPath, MoveFixedBytes).has_value(),
                  "10-byte 0xD4 fixed header should slice safely") &&
           Expect(!SliceMoveCharacterPacket(missingPath, MoveFixedBytes, MovePathMetadataOffset, MaxPathSteps)
                       .has_value(),
                  "0xD4 frame missing declared path nibbles must be rejected");
}

bool TestValidMoveCharacterFrames()
{
    const std::vector<std::uint8_t> noPathFrame{0xC1, 0x0A, 0xD4, 0x01, 0x02, 10, 20, 11, 21, 0xF0};
    const auto noPathEnv = InspectEnvelope(noPathFrame);
    const auto noPathSlice =
        SliceMoveCharacterPacket(noPathEnv.bytes, MoveFixedBytes, MovePathMetadataOffset, MaxPathSteps);
    if (!Expect(noPathEnv.error == FrameError::None && noPathSlice.has_value() &&
                    noPathSlice->size() == MoveFixedBytes && (*noPathSlice)[4] == 0x02,
                "valid 10-byte 0xD4 frame with zero path steps must pass"))
    {
        return false;
    }

    const std::vector<std::uint8_t> twoStepFrame{0xC1, 0x0B, 0xD4, 0x01, 0x02, 10, 20, 11, 21, 0x42, 0x56};
    const auto twoStepEnv = InspectEnvelope(twoStepFrame);
    const auto twoStepSlice =
        SliceMoveCharacterPacket(twoStepEnv.bytes, MoveFixedBytes, MovePathMetadataOffset, MaxPathSteps);
    if (!Expect(twoStepEnv.error == FrameError::None && twoStepSlice.has_value() &&
                    twoStepSlice->size() == MoveFixedBytes,
                "valid 11-byte 0xD4 frame with two path steps must pass"))
    {
        return false;
    }

    std::vector<std::uint8_t> maxStepFrame(MoveFixedBytes + 8, 0x00);
    maxStepFrame[0] = 0xC1;
    maxStepFrame[1] = static_cast<std::uint8_t>(maxStepFrame.size());
    maxStepFrame[2] = 0xD4;
    maxStepFrame[MovePathMetadataOffset] = 0x0F;
    const auto maxStepEnv = InspectEnvelope(maxStepFrame);
    return Expect(maxStepEnv.error == FrameError::None &&
                      SliceMoveCharacterPacket(maxStepEnv.bytes, MoveFixedBytes, MovePathMetadataOffset, MaxPathSteps)
                          .has_value(),
                  "valid 18-byte 0xD4 frame with max path steps must pass");
}

bool TestTruncatedMuHelperFrames()
{
    const std::vector<std::uint8_t> shortEnvelope{0xC1, 0x03, 0xAE};
    const auto shortInspected = InspectEnvelope(shortEnvelope);
    if (!Expect(shortInspected.error == FrameError::None && shortInspected.head == 0xAE &&
                    shortInspected.bytes.size() == 3,
                "3-byte 0xC1 0x03 0xAE envelope must reach MU_ROUTE_CHECKED handler"))
    {
        return false;
    }
    if (!Expect(!SliceMuHelperConfigurationPayload(shortInspected.bytes, MuHelperPayloadBytes).has_value(),
                "3-byte 0xAE frame must be rejected before subspan(4)"))
    {
        return false;
    }

    const std::vector<std::uint8_t> zeroPayloadEnvelope{0xC2, 0x00, 0x04, 0xAE};
    const auto zeroInspected = InspectEnvelope(zeroPayloadEnvelope);
    if (!Expect(zeroInspected.error == FrameError::None && zeroInspected.head == 0xAE &&
                    zeroInspected.bytes.size() == 4,
                "4-byte 0xC2 0x00 0x04 0xAE envelope must reach MU_ROUTE_CHECKED handler"))
    {
        return false;
    }
    if (!Expect(!SliceMuHelperConfigurationPayload(zeroInspected.bytes, MuHelperPayloadBytes).has_value(),
                "4-byte 0xAE frame with zero payload bytes must be rejected safely"))
    {
        return false;
    }

    for (std::size_t sizeBytes : {std::size_t{0}, std::size_t{1}, std::size_t{2}, std::size_t{3}, std::size_t{4},
                                  MuHelperConfigHeaderBytes + MuHelperPayloadBytes - 1})
    {
        std::vector<std::uint8_t> buffer(sizeBytes, 0xAE);
        if (!Expect(!SliceMuHelperConfigurationPayload(buffer, MuHelperPayloadBytes).has_value(),
                    "truncated 0xAE frame must be rejected"))
        {
            return false;
        }
    }
    return true;
}

bool TestValidMuHelperFrames()
{
    const std::size_t exactSizeBytes = MuHelperConfigHeaderBytes + MuHelperPayloadBytes;
    std::vector<std::uint8_t> exactFrame(exactSizeBytes, 0x00);
    exactFrame[0] = 0xC2;
    exactFrame[1] = static_cast<std::uint8_t>(exactSizeBytes >> 8);
    exactFrame[2] = static_cast<std::uint8_t>(exactSizeBytes & 0xFFu);
    exactFrame[3] = 0xAE;
    exactFrame[4] = 0x5A;
    exactFrame.back() = 0xA5;

    const auto inspected = InspectEnvelope(exactFrame);
    const auto payload = SliceMuHelperConfigurationPayload(inspected.bytes, MuHelperPayloadBytes);
    return Expect(inspected.error == FrameError::None && payload.has_value() &&
                      payload->size() == MuHelperPayloadBytes && payload->front() == 0x5A && payload->back() == 0xA5,
                  "valid 0xAE frame must slice payload after 4-byte header");
}
}

int main()
{
    if (!TestTruncatedMoveCharacterFrames() || !TestValidMoveCharacterFrames() || !TestTruncatedMuHelperFrames() ||
        !TestValidMuHelperFrames())
    {
        return 1;
    }
    std::printf("packet_subspan_guard_tests: PASS\n");
    return 0;
}
