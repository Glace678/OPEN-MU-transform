// A route cannot be added without an explicit payload contract. Native layouts are verified by the client compiler.
#pragma once

#include "PacketRoutes.h"
#include <array>
#include <cstddef>

namespace Network::Server::RouteBounds
{
consteval auto BuildMinimums()
{
    std::array<int, static_cast<std::size_t>(Routes::Action::Count)> sizes{};
    sizes.fill(-1);
    sizes[0] = 0;
#define MU_ROUTE_SET(name, bytes) \
    if (sizes[static_cast<std::size_t>(Routes::Action::name)] != -1) throw "duplicate packet payload contract"; \
    sizes[static_cast<std::size_t>(Routes::Action::name)] = bytes;
#define MU_ROUTE_NATIVE(name, bytes, type) MU_ROUTE_SET(name, bytes)
#define MU_ROUTE_FIELD(name, bytes, type, member) MU_ROUTE_SET(name, bytes)
#define MU_ROUTE_PREFIX(name, bytes, type, member) MU_ROUTE_SET(name, bytes)
#define MU_ROUTE_EXTRA(name, bytes, type, extra) MU_ROUTE_SET(name, bytes)
#define MU_ROUTE_PAYLOAD_FREE(name) MU_ROUTE_SET(name, 0)
#define MU_ROUTE_CHECKED(name) MU_ROUTE_SET(name, 0)
#include "PacketRouteMinimums.def"
#undef MU_ROUTE_CHECKED
#undef MU_ROUTE_PAYLOAD_FREE
#undef MU_ROUTE_EXTRA
#undef MU_ROUTE_PREFIX
#undef MU_ROUTE_FIELD
#undef MU_ROUTE_NATIVE
#undef MU_ROUTE_SET
    for (const auto size : sizes)
        if (size < 0)
            throw "packet route lacks a payload contract";
    return sizes;
}
inline constexpr auto Minimums = BuildMinimums();

constexpr int Minimum(Routes::Action action)
{
    const auto index = static_cast<std::size_t>(action);
    return index < Minimums.size() ? Minimums[index] : -1;
}
constexpr bool CanEnter(Routes::Action action, std::size_t size)
{
    const int required = Minimum(action);
    return required >= 0 && size >= static_cast<std::size_t>(required);
}
}
