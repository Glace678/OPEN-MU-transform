// Frozen from cb65f76a. Exercise dispatch selection and rejection without calling game actions or opening sockets.
#include "Core/Globals/Defined_Global.h"
#include "Network/Server/PacketFrameView.h"
#include "Network/Server/PacketRoutes.h"
#include "Network/Server/PacketRouteBounds.h"
#include "Network/Server/PacketSpanGuard.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string_view>
#include <vector>

namespace
{
namespace Routing = Network::Server::Routes;
struct Reference { unsigned head; int sub; std::string_view name; };
constexpr Reference ReferenceRows[] = {
#include "LegacyRouteManifest.inc"
};
struct Minimum { unsigned head; int sub; unsigned size; };
constexpr Minimum MinimumRows[] = {
#include "LegacyMinimumManifest.inc"
};
constexpr std::string_view Names[] = {
    "",
#define MU_PACKET_ROUTE(head, sub, name, style) #name,
#include "Network/Server/PacketRoutes.def"
#undef MU_PACKET_ROUTE
};

bool CheckDestinations()
{
    std::vector<std::array<std::string_view, 256>> reference(256);
    for (const auto& row : ReferenceRows)
    {
        if (row.sub < 0)
            reference[row.head].fill(row.name);
        else
            reference[row.head][row.sub] = row.name;
    }

    const std::array<unsigned, 9> fixed{0xF1, 0xEB, 0xBC, 0x8E, 0xF9, 0xAA, 0xF7, 0xAF, 0xD2};
    for (unsigned head = 0; head < 256; ++head)
    {
        const bool oldShortLayout = std::find(fixed.begin(), fixed.end(), head) != fixed.end();
        for (unsigned sub = 0; sub < 256; ++sub)
        {
            const auto other = static_cast<std::uint8_t>(sub ^ 0xA5u);
            auto shortRoute = Routing::Resolve(head, sub, sub);
            auto longRoute = Routing::Resolve(head, sub, other);
            if (Names[static_cast<unsigned>(shortRoute)] != reference[head][sub] ||
                Names[static_cast<unsigned>(longRoute)] != reference[head][oldShortLayout ? other : sub])
                return false;
        }
    }
    return true;
}

bool CheckMinimums()
{
    std::vector<std::array<unsigned, 256>> minimums(256);
    for (auto& row : minimums)
        row.fill(3);
    for (const auto& row : MinimumRows)
    {
        if (row.sub < 0) minimums[row.head].fill(row.size);
        else minimums[row.head][row.sub] = row.size;
    }
    for (unsigned h = 0; h < 256; ++h)
    {
        for (unsigned s = 0; s < 256; ++s)
        {
            // These two formerly over-strict gates now accept existing current/legacy layouts.
            auto n = minimums[h][s];
            if (h == 0x11) n = 10;
            if (h == 0x94) n = 8;
            if (PacketDispatchPolicy::ExpectedPacketMinSize(true, h, s) != static_cast<int>(n) ||
                PacketDispatchPolicy::ExpectedPacketMinSize(false, h, s) != static_cast<int>(n + 1))
                return false;
        }
    }
    return true;
}

bool CheckRoutePayloadCoverage()
{
    using namespace Network::Server;
    for (const auto& route : Routes::Registrations)
    {
        const auto required = RouteBounds::Minimum(route.action);
        if (required < 0 || !RouteBounds::CanEnter(route.action, static_cast<std::size_t>(required)))
            return false;
        if (required > 0 && RouteBounds::CanEnter(route.action, static_cast<std::size_t>(required - 1)))
            return false;
    }
    return RouteBounds::Minimum(Routes::Action::ReceiveRevival) == 36
        && RouteBounds::Minimum(Routes::Action::ReceiveDuelChannelList) == 92;
}

bool CheckEnvelope()
{
    using namespace Network::Server;
    constexpr std::array<std::uint8_t, 6> frame{0xC1, 5, 0xF1, 1, 1, 0};
    for (std::size_t size = 0; size < 5; ++size)
    {
        if (InspectEnvelope(std::span(frame).first(size)).error == FrameError::None)
            return false;
    }
    const auto parsed = InspectEnvelope(frame);
    constexpr std::array<std::uint8_t, 6> wide{0xC4, 0, 6, 0xF1, 1, 1};
    const auto parsedWide = InspectEnvelope(wide);
    return parsed.error == FrameError::None && parsed.bytes.size() == 5 && parsed.sub == 1 &&
           parsedWide.error == FrameError::None && parsedWide.encrypted && !parsedWide.shortHeader &&
           parsedWide.head == 0xF1 && parsedWide.sub == 1;
}

bool CheckCheckedWholeHeadSubspanGuards()
{
    using namespace Network::Server;
    constexpr std::size_t moveFixedBytes = 10;
    constexpr std::size_t movePathOffset = 9;
    constexpr std::size_t maxPathSteps = 15;
    constexpr std::size_t muHelperPayloadBytes = 245;

    if (Routing::Resolve(0xD4, 0, 0) != Routes::Action::ReceiveMoveCharacter ||
        Routing::Resolve(0xAE, 0, 0) != Routes::Action::ReceiveMuHelperConfigurationData ||
        RouteBounds::Minimum(Routes::Action::ReceiveMoveCharacter) != 0 ||
        RouteBounds::Minimum(Routes::Action::ReceiveMuHelperConfigurationData) != 0)
    {
        return false;
    }

    constexpr std::array<std::uint8_t, 3> shortMove{0xC1, 0x03, 0xD4};
    constexpr std::array<std::uint8_t, 7> truncatedMove{0xC1, 0x07, 0xD4, 0x00, 0x01, 10, 20};
    constexpr std::array<std::uint8_t, 3> truncatedHelper{0xC1, 0x03, 0xAE};
    constexpr std::array<std::uint8_t, 4> emptyHelper{0xC2, 0x00, 0x04, 0xAE};
    const auto shortMoveEnv = InspectEnvelope(shortMove);
    const auto moveEnv = InspectEnvelope(truncatedMove);
    const auto helperEnv = InspectEnvelope(truncatedHelper);
    const auto emptyHelperEnv = InspectEnvelope(emptyHelper);
    if (shortMoveEnv.error != FrameError::MissingPayload || shortMoveEnv.minimum != 7 ||
        moveEnv.error != FrameError::None || moveEnv.bytes.size() != 7 || moveEnv.head != 0xD4 ||
        helperEnv.error != FrameError::None || helperEnv.bytes.size() != 3 || helperEnv.head != 0xAE ||
        emptyHelperEnv.error != FrameError::None || emptyHelperEnv.bytes.size() != 4 || emptyHelperEnv.head != 0xAE)
    {
        return false;
    }

    if (SliceMoveCharacterPacket(shortMove, moveFixedBytes, movePathOffset, maxPathSteps).has_value() ||
        SliceMoveCharacterPacket(moveEnv.bytes, moveFixedBytes, movePathOffset, maxPathSteps).has_value() ||
        SliceMuHelperConfigurationPayload(helperEnv.bytes, muHelperPayloadBytes).has_value() ||
        SliceMuHelperConfigurationPayload(emptyHelperEnv.bytes, muHelperPayloadBytes).has_value())
    {
        return false;
    }

    constexpr std::array<std::uint8_t, 10> validMove{0xC1, 0x0A, 0xD4, 0x00, 0x01, 10, 20, 11, 21, 0x00};
    const auto validMoveEnv = InspectEnvelope(validMove);
    std::array<std::uint8_t, 4 + muHelperPayloadBytes> validHelper{};
    validHelper[0] = 0xC2;
    validHelper[1] = static_cast<std::uint8_t>(validHelper.size() >> 8);
    validHelper[2] = static_cast<std::uint8_t>(validHelper.size() & 0xFFu);
    validHelper[3] = 0xAE;
    const auto validHelperEnv = InspectEnvelope(validHelper);
    const auto moveSlice =
        SliceMoveCharacterPacket(validMoveEnv.bytes, moveFixedBytes, movePathOffset, maxPathSteps);
    const auto helperSlice = SliceMuHelperConfigurationPayload(validHelperEnv.bytes, muHelperPayloadBytes);
    return validMoveEnv.error == FrameError::None && moveSlice.has_value() && moveSlice->size() == moveFixedBytes &&
           validHelperEnv.error == FrameError::None && helperSlice.has_value() &&
           helperSlice->size() == muHelperPayloadBytes;
}
}

int main()
{
    if (!CheckDestinations() || !CheckMinimums() || !CheckRoutePayloadCoverage() || !CheckEnvelope() ||
        !CheckCheckedWholeHeadSubspanGuards())
        return 1;
    std::printf("%zu legacy registrations; 131072 dispatch and minimum-size comparisons each: PASS\n",
                std::size(ReferenceRows));
}
