// Purpose: frame boundary for the world-item editor overlay cache.
// Caller: RenderObjects refreshes item debug settings before RenderItems.
// The editor is the owner of the underlying options; the cache stores only per-frame snapshots.
// Invariant: these declarations do not exist in a non-editor build.
// Cull radius, when overridden, is in world units.

#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

inline std::uint32_t AdvanceGroundItemInstanceKey(std::atomic<std::uint32_t>& counter) noexcept
{
    std::uint32_t next = counter.fetch_add(1u, std::memory_order_relaxed) + 1u;
    if (next == 0u)
        next = counter.fetch_add(1u, std::memory_order_relaxed) + 1u;
    return next;
}

inline std::uint32_t NextGroundItemInstanceKey() noexcept
{
    static std::atomic<std::uint32_t> s_counter{0u};
    return AdvanceGroundItemInstanceKey(s_counter);
}

template <std::size_t Capacity>
class GroundItemActiveSlots
{
public:
    void Activate(int slot) noexcept
    {
        if (slot < 0 || static_cast<std::size_t>(slot) >= Capacity)
            return;
        const auto idx = static_cast<std::size_t>(slot);
        if (m_inList[idx])
            return;
        m_inList[idx]      = true;
        m_slots[m_count++] = static_cast<std::uint16_t>(slot);
    }

    void Clear() noexcept
    {
        m_inList.fill(false);
        m_count = 0;
    }

    template <class IsLive>
    std::span<const std::uint16_t> Compact(IsLive&& isLive)
    {
        std::size_t write = 0;
        for (std::size_t read = 0; read < m_count; ++read)
        {
            const std::uint16_t slot = m_slots[read];
            if (isLive(static_cast<int>(slot)))
                m_slots[write++] = slot;
            else
                m_inList[slot] = false;
        }
        m_count = write;
        return {m_slots.data(), m_count};
    }

private:
    std::array<std::uint16_t, Capacity> m_slots{};
    std::array<bool, Capacity>          m_inList{};
    std::size_t                         m_count = 0;
};

void                           RegisterActiveGroundItemSlot(int slot);
std::span<const std::uint16_t> CollectActiveGroundItemSlots();

#ifdef _EDITOR
void RefreshGroundItemEditorSettings();
#endif
