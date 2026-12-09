// Purpose: distinguish owned world births without changing packets or object layouts.
// Fixed pools have allocation-free sidecars; only registered heap placements enter the map.
// Creation, sampling and retirement run on the same world thread as the object pools.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <unordered_map>

namespace Engine::WorldInstances
{
enum class Family { Ground, Boid, Fish, Mount };

inline std::uint64_t Next()
{
    static std::uint64_t counter{};
    if (++counter == 0)
        std::terminate(); // Never issue a previously visible identity.
    return counter;
}

template<Family Pool, std::size_t Capacity>
struct Slots
{
    inline static std::array<std::uint64_t, Capacity> ids{};

    template<class Slot>
    static void Birth(const Slot* first, const Slot* fresh)
    {
        const auto base = reinterpret_cast<std::uintptr_t>(first);
        const auto addr = reinterpret_cast<std::uintptr_t>(fresh);
        if (!first || !fresh || addr < base)
            return;
        const auto delta = addr - base;
        if (delta % sizeof(Slot) == 0 && delta / sizeof(Slot) < Capacity)
            ids[delta / sizeof(Slot)] = Next();
    }
};

inline auto& Placed()
{
    static std::unordered_map<const void*, std::uint64_t> instances;
    return instances;
}

inline std::uint64_t PlacedId(const void* address)
{
    const auto& instances = Placed();
    const auto it = instances.find(address);
    return it == instances.end() ? 0 : it->second;
}
}
