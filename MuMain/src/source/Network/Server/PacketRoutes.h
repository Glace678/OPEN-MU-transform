// 职责：把已通过最小长度校验的主码/子码映射到唯一的游戏处理器。
// 契约：只为使用子码的主码分配二级表；未注册的组合不调用处理器。
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace Network::Server::Routes
{
inline constexpr int WholeHead = -1;
enum class Action : std::uint16_t
{
    Ignore,
#define MU_PACKET_ROUTE(head, sub, name, style) name,
#include "PacketRoutes.def"
#undef MU_PACKET_ROUTE
    Count
};

struct Registration
{
    std::uint8_t head;
    int sub;
    Action action;
};
inline constexpr Registration Registrations[] = {
#define MU_PACKET_ROUTE(head, sub, name, style) {head, sub, Action::name},
#include "PacketRoutes.def"
#undef MU_PACKET_ROUTE
};

consteval std::size_t CountFamilies()
{
    std::array<bool, 256> seen{};
    std::size_t families = 0;
    for (const auto& entry : Registrations)
    {
        if (entry.sub != WholeHead && !seen[entry.head])
        {
            seen[entry.head] = true;
            ++families;
        }
    }
    return families;
}

struct Index
{
    std::array<Action, 256> direct{};
    std::array<std::uint8_t, 256> family{};
    std::array<std::array<Action, 256>, CountFamilies()> sub{};
};

consteval Index BuildIndex()
{
    Index index{};
    std::uint8_t familyCount = 0;
    for (const auto& route : Registrations)
    {
        auto& id = index.family[route.head];
        auto& direct = index.direct[route.head];
        if (direct != Action::Ignore || (id && route.sub == WholeHead) || route.head == 0xED)
            throw "ambiguous or reserved game packet head";
        if (route.sub == WholeHead)
        {
            direct = route.action;
            continue;
        }
        if (!id)
            id = ++familyCount;
        auto& slot = index.sub[id - 1][route.sub];
        if (slot != Action::Ignore)
            throw "duplicate game packet subcode";
        slot = route.action;
    }
    return index;
}

inline constexpr Index ByCode = BuildIndex();

// Nine original families use PBMSG_HEADER2 even when the framing gate
// accepted a long envelope. Keep that interpretation distinct from the
// normal, length-checked framing subcode; do not silently re-route old packets.
constexpr bool UsesShortLayout(std::uint8_t head)
{
    switch (head)
    {
        case 0xF1: case 0xEB: case 0xBC: case 0x8E: case 0xF9:
        case 0xAA: case 0xF7: case 0xAF: case 0xD2:
            return true;
        default:
            return false;
    }
}

constexpr Action Resolve(std::uint8_t head, std::uint8_t framedSub, std::uint8_t shortLayoutSub)
{
    const auto id = ByCode.family[head];
    if (!id)
        return ByCode.direct[head];
    const auto sub = UsesShortLayout(head) ? shortLayoutSub : framedSub;
    return ByCode.sub[id - 1][sub];
}
}
