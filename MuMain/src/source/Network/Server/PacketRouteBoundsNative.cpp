// Compile against the actual legacy declarations on every supported ABI, not a copied packet schema.
#include "stdafx.h"
#include "Network/Server/WSclient.h"
#include "Network/Server/PacketRouteBounds.h"
#include <cstddef>
#include <type_traits>

#define MU_ROUTE_NATIVE(name, bytes, type) static_assert(sizeof(std::remove_pointer_t<type>) == bytes, #name);
#define MU_ROUTE_FIELD(name, bytes, type, member) \
    static_assert(offsetof(std::remove_pointer_t<type>, member) \
        + sizeof(std::remove_pointer_t<type>::member) == bytes, #name);
#define MU_ROUTE_PREFIX(name, bytes, type, member) \
    static_assert(offsetof(std::remove_pointer_t<type>, member) == bytes, #name);
#define MU_ROUTE_EXTRA(name, bytes, type, extra) \
    static_assert(sizeof(std::remove_pointer_t<type>) + extra == bytes, #name);
#define MU_ROUTE_PAYLOAD_FREE(name)
#define MU_ROUTE_CHECKED(name)
#include "Network/Server/PacketRouteMinimums.def"
#undef MU_ROUTE_CHECKED
#undef MU_ROUTE_PAYLOAD_FREE
#undef MU_ROUTE_EXTRA
#undef MU_ROUTE_PREFIX
#undef MU_ROUTE_FIELD
#undef MU_ROUTE_NATIVE
