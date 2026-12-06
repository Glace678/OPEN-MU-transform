// Frozen from cb65f76a. Exercise dispatch selection and rejection without calling game actions or opening sockets.
#include "Core/Globals/Defined_Global.h"
#include "Network/Server/PacketFrameView.h"
#include "Network/Server/PacketRoutes.h"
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
            const auto n = minimums[h][s];
            if (PacketDispatchPolicy::ExpectedPacketMinSize(true, h, s) != static_cast<int>(n) ||
                PacketDispatchPolicy::ExpectedPacketMinSize(false, h, s) != static_cast<int>(n + 1))
                return false;
        }
    }
    return true;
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
}

int main()
{
    if (!CheckDestinations() || !CheckMinimums() || !CheckEnvelope())
        return 1;
    std::printf("%zu legacy registrations; 131072 dispatch and minimum-size comparisons each: PASS\n",
                std::size(ReferenceRows));
}
