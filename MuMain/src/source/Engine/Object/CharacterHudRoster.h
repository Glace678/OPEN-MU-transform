// Share ordered live membership with HUD passes, without retaining any entity pointer.
// World-thread only. A spawn between simulation and HUD invalidates the projection.
#pragma once
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace Engine::Characters
{
template<std::size_t Capacity>
class HudRoster
{
    using Mask = std::array<std::uint64_t, (Capacity + 63) / 64>;

public:
    static HudRoster& Shared()
    {
        static HudRoster roster;
        return roster;
    }

    template<class Work>
    void Observe(const void* pool, bool renderPass, Work&& work)
    {
        SetPool(pool);
        if (!havePublication_)
            valid_ = false;
        const auto before = revision_;
        const bool wasValid = valid_;
        struct Reset { bool& flag; bool old; ~Reset() { flag = old; } } reset{recording_, recording_};
        recording_ = true;
        work();
        // RenderCharactersClient always ends with one scratch invalidation. That last
        // invalidation is not a birth; do not discard an otherwise up-to-date projection.
        if (renderPass && ((wasValid && revision_ == before + 1) ||
                           (havePublication_ && revision_ == publishedRevision_ + 1)))
            valid_ = true;
    }

    bool Recording() const { return recording_; }

    void Invalidate()
    {
        valid_ = false;
        ++revision_;
    }

    template<class Entries>
    void Publish(const Entries& entries)
    {
        bits_ = {};
        for (const auto& entry : entries)
            Set(static_cast<std::size_t>(entry.slot));
        valid_ = havePublication_ = true;
        publishedRevision_ = revision_;
    }

    template<class Live, class Visit>
    void ForEach(const void* pool, Live&& live, Visit&& visit)
    {
        SetPool(pool);
        if (!pool)
            return;
        if (!valid_)
        {
            bits_ = {};
            for (std::size_t slot = 0; slot < Capacity; ++slot)
                if (live(slot))
                    Set(slot);
            valid_ = true;
        }
        const Mask snapshot = bits_;
        for (std::size_t word = 0; word < snapshot.size(); ++word)
            for (auto bits = snapshot[word]; bits; bits &= bits - 1)
            {
                const auto slot = word * 64 + std::countr_zero(bits);
                if (live(slot))
                    visit(slot);
            }
    }

private:
    void Set(std::size_t slot) { bits_[slot / 64] |= std::uint64_t{1} << (slot % 64); }

    void SetPool(const void* pool)
    {
        if (pool_ == pool)
            return;
        pool_ = pool;
        havePublication_ = false;
        Invalidate();
    }

    Mask bits_{};
    const void* pool_{};
    std::uint64_t revision_{}, publishedRevision_{};
    bool recording_{}, valid_{}, havePublication_{};
};
}
