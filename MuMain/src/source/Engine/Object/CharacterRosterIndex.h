// Purpose: Zero-heap-allocation O(1) character roster Key->Slot index and lowest-free-slot allocator.
// Entry points: Engine::Characters::CharacterRosterIndex and g_characterRosterIndex.
// Collaborators: CharacterRosterLifecycle.cpp, ZzzCharacter.cpp, PetEntityRefs.cpp, EffectStep.h.
// Invariant: Zero dynamic allocation; slot 400 remains the miss sentinel; lowest free slot 0..399 is preserved.
#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace Engine::Characters
{
template <int Capacity = 400>
class CharacterRosterIndex
{
    static_assert(Capacity > 0 && Capacity <= 32768, "Capacity must fit in uint16_t.");

public:
    static constexpr int kMissSlot = Capacity;

    CharacterRosterIndex() noexcept { ResetMaskTail(); }

    void Reset() noexcept
    {
        ++m_tableGeneration;
        if (m_tableGeneration == 0)
        {
            m_primary.fill({});
            m_overflow.fill({});
            m_tableGeneration = 1;
        }
        m_occupiedWords.fill(0ULL);
        m_slotIndexed.fill(false);
        m_slotKeys.fill(0);
        ResetMaskTail();
    }

    std::uint32_t NextIncarnation() noexcept
    {
        ++m_incarnationCounter;
        if (m_incarnationCounter == 0)
            m_incarnationCounter = 1;
        return m_incarnationCounter;
    }

    std::uint64_t NextGeneration() noexcept
    {
        ++m_generationCounter;
        if (m_generationCounter == 0)
            m_generationCounter = 1;
        return m_generationCounter;
    }

    void MarkSentinelTouched() noexcept { m_sentinelTouched = true; }

    bool ConsumeSentinelTouched() noexcept
    {
        const bool touched = m_sentinelTouched;
        m_sentinelTouched = false;
        return touched;
    }

    bool IsSentinelTouched() const noexcept { return m_sentinelTouched; }

    void BindSlot(int slot, int key) noexcept
    {
        if (slot < 0 || slot >= Capacity)
            return;

        if (m_slotIndexed[slot])
        {
            const int previousKey = m_slotKeys[slot];
            if (LookupRawSlot(previousKey) == slot)
                EraseRawKey(previousKey);
        }

        SetOccupiedBit(slot);
        m_slotIndexed[slot] = true;
        m_slotKeys[slot] = key;
        StoreRawKey(key, static_cast<std::uint16_t>(slot));
    }

    void UnbindSlot(int slot) noexcept
    {
        if (slot < 0 || slot >= Capacity)
            return;

        ClearOccupiedBit(slot);
        if (!m_slotIndexed[slot])
            return;

        const int previousKey = m_slotKeys[slot];
        m_slotIndexed[slot] = false;
        if (LookupRawSlot(previousKey) == slot)
            EraseRawKey(previousKey);
    }

    template <typename SlotT>
    int FindSlot(const SlotT* roster, int key) noexcept
    {
        if (roster == nullptr)
            return kMissSlot;

        const int candidate = LookupRawSlot(key);
        if (candidate >= 0 && candidate < Capacity)
        {
            if (roster[candidate].Object.Live && roster[candidate].Key == key)
                return candidate;

            HealStaleCandidate(roster, candidate, key);
        }
        return kMissSlot;
    }

    template <typename SlotT>
    int AllocateLowestFreeSlot(const SlotT* roster) noexcept
    {
        if (roster == nullptr)
            return kMissSlot;

        const int fastSlot = TryFindFreeSlotInBitmap(roster);
        if (fastSlot < kMissSlot)
            return fastSlot;

        return ReconcileAndFindFreeSlot(roster);
    }

private:
    static constexpr std::size_t kWordCount = static_cast<std::size_t>((Capacity + 63) / 64);
    static constexpr std::size_t kPrimaryKeyLimit = 65536u;
    static constexpr std::size_t kOverflowCapacity = 1024u;
    static constexpr std::size_t kOverflowMask = kOverflowCapacity - 1u;

    struct PrimaryEntry
    {
        std::uint32_t generation{};
        std::uint16_t slot{};
    };

    struct OverflowEntry
    {
        std::uint32_t generation{};
        int key{};
        std::uint16_t slot{};
    };

    static constexpr std::size_t HashOverflowKey(int key) noexcept
    {
        std::uint32_t x = static_cast<std::uint32_t>(key);
        x ^= x >> 16;
        x *= 0x7feb352du;
        x ^= x >> 15;
        x *= 0x846ca68bu;
        x ^= x >> 16;
        return static_cast<std::size_t>(x);
    }

    void ResetMaskTail() noexcept
    {
        constexpr int tailBits = Capacity & 63;
        if constexpr (tailBits != 0)
            m_occupiedWords[kWordCount - 1] |= (~0ULL << tailBits);
    }

    void SetOccupiedBit(int slot) noexcept
    {
        const auto word = static_cast<std::size_t>(slot >> 6);
        const int bit = slot & 63;
        m_occupiedWords[word] |= (1ULL << bit);
    }

    void ClearOccupiedBit(int slot) noexcept
    {
        const auto word = static_cast<std::size_t>(slot >> 6);
        const int bit = slot & 63;
        m_occupiedWords[word] &= ~(1ULL << bit);
    }

    int LookupRawSlot(int key) const noexcept
    {
        const unsigned int ukey = static_cast<unsigned int>(key);
        if (ukey < kPrimaryKeyLimit)
        {
            const auto& entry = m_primary[ukey];
            return entry.generation == m_tableGeneration ? static_cast<int>(entry.slot) : -1;
        }
        return LookupOverflowSlot(key);
    }

    int LookupOverflowSlot(int key) const noexcept
    {
        std::size_t idx = HashOverflowKey(key) & kOverflowMask;
        for (std::size_t probe = 0; probe < kOverflowCapacity; ++probe)
        {
            const auto& entry = m_overflow[idx];
            if (entry.generation != m_tableGeneration)
                return -1;
            if (entry.key == key)
                return static_cast<int>(entry.slot);
            idx = (idx + 1u) & kOverflowMask;
        }
        return -1;
    }

    void StoreRawKey(int key, std::uint16_t slot) noexcept
    {
        const unsigned int ukey = static_cast<unsigned int>(key);
        if (ukey < kPrimaryKeyLimit)
        {
            m_primary[ukey] = {m_tableGeneration, slot};
            return;
        }
        StoreOverflowKey(key, slot);
    }

    void StoreOverflowKey(int key, std::uint16_t slot) noexcept
    {
        std::size_t idx = HashOverflowKey(key) & kOverflowMask;
        for (std::size_t probe = 0; probe < kOverflowCapacity; ++probe)
        {
            auto& entry = m_overflow[idx];
            if (entry.generation != m_tableGeneration || entry.key == key)
            {
                entry = {m_tableGeneration, key, slot};
                return;
            }
            idx = (idx + 1u) & kOverflowMask;
        }
    }

    void EraseRawKey(int key) noexcept
    {
        const unsigned int ukey = static_cast<unsigned int>(key);
        if (ukey < kPrimaryKeyLimit)
        {
            m_primary[ukey].generation = 0;
            return;
        }
        EraseOverflowKey(key);
    }

    void EraseOverflowKey(int key) noexcept
    {
        std::size_t idx = HashOverflowKey(key) & kOverflowMask;
        for (std::size_t probe = 0; probe < kOverflowCapacity; ++probe)
        {
            if (m_overflow[idx].generation != m_tableGeneration)
                return;
            if (m_overflow[idx].key == key)
            {
                CompactOverflowChain(idx);
                return;
            }
            idx = (idx + 1u) & kOverflowMask;
        }
    }

    void CompactOverflowChain(std::size_t emptyIdx) noexcept
    {
        std::size_t nextIdx = (emptyIdx + 1u) & kOverflowMask;
        while (m_overflow[nextIdx].generation == m_tableGeneration)
        {
            const std::size_t home = HashOverflowKey(m_overflow[nextIdx].key) & kOverflowMask;
            const std::size_t distToNext = (nextIdx - home) & kOverflowMask;
            const std::size_t gapFromEmpty = (nextIdx - emptyIdx) & kOverflowMask;
            if (distToNext >= gapFromEmpty)
            {
                m_overflow[emptyIdx] = m_overflow[nextIdx];
                emptyIdx = nextIdx;
            }
            nextIdx = (nextIdx + 1u) & kOverflowMask;
        }
        m_overflow[emptyIdx].generation = 0;
    }

    template <typename SlotT>
    void HealStaleCandidate(const SlotT* roster, int candidate, int queriedKey) noexcept
    {
        if (LookupRawSlot(queriedKey) == candidate)
            EraseRawKey(queriedKey);

        if (!roster[candidate].Object.Live)
        {
            ClearOccupiedBit(candidate);
            m_slotIndexed[candidate] = false;
            return;
        }
        BindSlot(candidate, roster[candidate].Key);
    }

    template <typename SlotT>
    int TryFindFreeSlotInBitmap(const SlotT* roster) noexcept
    {
        for (std::size_t wordIdx = 0; wordIdx < kWordCount; ++wordIdx)
        {
            while (m_occupiedWords[wordIdx] != ~0ULL)
            {
                const int bit = std::countr_one(m_occupiedWords[wordIdx]);
                const int slot = static_cast<int>(wordIdx * 64u) + bit;
                if (slot >= Capacity)
                    return kMissSlot;
                if (!roster[slot].Object.Live)
                    return slot;
                BindSlot(slot, roster[slot].Key);
            }
        }
        return kMissSlot;
    }

    template <typename SlotT>
    int ReconcileAndFindFreeSlot(const SlotT* roster) noexcept
    {
        int lowestFree = kMissSlot;
        for (int slot = 0; slot < Capacity; ++slot)
        {
            if (roster[slot].Object.Live)
                continue;
            UnbindSlot(slot);
            if (lowestFree == kMissSlot)
                lowestFree = slot;
        }
        return lowestFree;
    }

    std::array<PrimaryEntry, kPrimaryKeyLimit> m_primary{};
    std::array<OverflowEntry, kOverflowCapacity> m_overflow{};
    std::array<std::uint64_t, kWordCount> m_occupiedWords{};
    std::array<int, Capacity> m_slotKeys{};
    std::array<bool, Capacity> m_slotIndexed{};
    std::uint32_t m_tableGeneration{1};
    std::uint32_t m_incarnationCounter{0};
    std::uint64_t m_generationCounter{0};
    bool m_sentinelTouched{false};
};
}
