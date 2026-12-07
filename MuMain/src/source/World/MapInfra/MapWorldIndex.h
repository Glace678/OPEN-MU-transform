// Purpose: own registered map handlers and index them by world number.
// Entry points: Register, Unregister, Find and Clear.
// Collaborators: MapProcess and the handlers' immutable registration slots.
// Invariant: borrowed dispatch pointers are valid for the main-thread registry lifetime.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace World::Maps
{
template<typename Handler, std::size_t WorldCount>
class MapWorldIndex
{
public:
    template<typename World>
    bool Register(std::shared_ptr<Handler> handler, std::span<const World> worlds)
    {
        if (!handler || worlds.empty())
            return false;

        for (const World world : worlds)
        {
            const int index = static_cast<int>(world);
            if (!IsValid(index) || Find(index))
                return false;
        }

        Handler* const borrowed = handler.get();
        _owners.push_back(std::move(handler));
        for (const World world : worlds)
            _slots[static_cast<std::size_t>(world)] = borrowed;

        return true;
    }

    void Unregister(int world)
    {
        Handler* const handler = Find(world);
        if (!handler)
            return;

        std::replace(_slots.begin(), _slots.end(), handler, static_cast<Handler*>(nullptr));
        std::erase_if(_owners, [handler](const auto& owner) { return owner.get() == handler; });
    }

    template<typename Visit>
    void ForEachOwner(const Visit& visit) const
    {
        for (const auto& handler : _owners)
            visit(*handler);
    }

    void Clear()
    {
        _slots.fill(nullptr);
        _owners.clear();
    }

    [[nodiscard]] Handler* Find(int world) const noexcept
    {
        if (!IsValid(world))
            return nullptr;

        return _slots[static_cast<std::size_t>(world)];
    }

private:
    static bool IsValid(int world) noexcept
    {
        return world >= 0 && static_cast<std::size_t>(world) < WorldCount;
    }

    std::vector<std::shared_ptr<Handler>> _owners;
    std::array<Handler*, WorldCount> _slots{};
};
}
