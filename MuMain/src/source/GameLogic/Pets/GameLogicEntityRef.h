// Purpose: Bind delayed client work to the identity it originally resolved.
// Entry points: SlotLease::Capture, Resolve and SlotIndex.
// Collaborators: Character, ground-loot and skill presentation adapters.
// Invariant: A lease never switches to a replacement occupant implicitly.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace GameLogic::Entity
{
struct Identity
{
    int key{};
    int kind{};
    std::uint64_t instance{};
    bool live{};
    std::uint64_t generation{};
    friend constexpr bool operator==(Identity, Identity) = default;
};

template <class T>
int SlotIndex(const T* entry, std::span<const T> slots)
{
    if (!entry || slots.empty())
        return -1;

    const auto base = reinterpret_cast<std::uintptr_t>(slots.data());
    const auto addr = reinterpret_cast<std::uintptr_t>(entry);
    if (addr < base)
        return -1;

    const auto offset = addr - base;
    if (offset % sizeof(T) != 0 || offset / sizeof(T) >= slots.size())
        return -1;

    return static_cast<int>(offset / sizeof(T));
}

class SlotLease
{
public:
    static constexpr SlotLease Capture(int index, Identity identity, std::uint64_t epoch)
    {
        SlotLease lease;
        if (identity.live && index >= 0)
        {
            lease.m_index = index;
            lease.m_identity = identity;
            lease.m_epoch = epoch;
        }
        return lease;
    }

    template <class T, class Identify>
    [[nodiscard]] constexpr T* Resolve(std::span<T> slots, std::uint64_t epoch, Identify identify) const
    {
        if (m_index < 0 || static_cast<std::size_t>(m_index) >= slots.size() || m_epoch != epoch)
            return nullptr;

        auto& slot = slots[static_cast<std::size_t>(m_index)];
        if (!(identify(std::as_const(slot)) == m_identity))
            return nullptr;

        return &slot;
    }

    [[nodiscard]] constexpr int Index() const { return m_index; }
    [[nodiscard]] constexpr bool Captured() const { return m_index >= 0; }

private:
    int m_index = -1;
    Identity m_identity{};
    std::uint64_t m_epoch{};
};
}
