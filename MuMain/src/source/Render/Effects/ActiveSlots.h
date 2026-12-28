#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>

namespace Render::Effects
{
// Slots never move (owners and rendering cases keep raw pointers / original IDs).
// Only the dense, ascending index moves. Slot order remains the legacy alpha/depth
// order; adding a higher slot from inside an update still visits it in that pass.
template<int Capacity>
class ActiveSlots
{
    static_assert(Capacity > 0 && Capacity < 65535);
    using Id = std::uint16_t;
    std::array<Id, Capacity> active{}, recycled{};
    std::array<std::uint64_t, Capacity> leases{};
    std::array<double, Capacity> births{};
    int count = 0, freed = 0, virgin = 0, inPass = 0;
    double lastFullCheck = -1.;

    template<class Slot> void Reap(const Slot* slots)
    {
        int keep = 0;
        for (int i = 0; i < count; ++i)
        {
            const Id id = active[i];
            if (slots[id].Live)
                active[keep++] = id;
            else
            {
                recycled[freed++] = id;
                std::push_heap(recycled.begin(), recycled.begin() + freed, std::greater<Id>{});
            }
        }
        count = keep;
    }

public:
    const std::uint64_t& Generation(int id) const { return leases[id]; }
    double Born(int id) const { return births[id]; }
    void RebaselineBirths(double now)
    {
        if (!std::isfinite(now))
            return;
        for (int i = 0; i < count; ++i)
        {
            const Id id = active[i];
            births[id] = std::min(births[id], now);
        }
    }
    template<class Slot> int Acquire(const Slot* slots, double epoch)
    {
        // Map unload may clear Live directly. Do not scan a completely full
        // pool for every failed spawn. Never recycle the object whose callback
        // is on the stack, even if that callback already marked itself dead.
        if (virgin == Capacity && freed == 0 && inPass == 0 &&
            (epoch != lastFullCheck || (count && !slots[active[0]].Live)))
        {
            lastFullCheck = epoch;
            Reap(slots);
        }
        int id;
        if (freed)
        {
            std::pop_heap(recycled.begin(), recycled.begin() + freed, std::greater<Id>{});
            id = recycled[--freed];
        }
        else if (virgin < Capacity) id = virgin++;
        else return -1;

        auto where = active.begin() + count;
        if (count && active[count - 1] > id)
        {
            where = std::lower_bound(active.begin(), where, id);
            std::move_backward(where, active.begin() + count, active.begin() + count + 1);
        }
        *where = static_cast<Id>(id);
        ++count;
        ++leases[id];
        births[id] = epoch;
        return id;
    }

    template<class Slot> class View
    {
        ActiveSlots& pool;
        const Slot* slots;
        int extra;

    public:
        View(ActiveSlots& p, const Slot* s, int following) : pool(p), slots(s), extra(following) { ++pool.inPass; }
        View(const View&) = delete;
        View& operator=(const View&) = delete;
        ~View() { if (--pool.inPass == 0) pool.Reap(slots); }

        struct End {};
        struct Iterator
        {
            View& view;
            int pos, id;

            void Select()
            {
                while (pos < view.pool.count && !view.slots[view.pool.active[pos]].Live) ++pos;
                id = pos < view.pool.count ? int(view.pool.active[pos]) : Capacity;
            }
            int operator*() const { return id; }
            bool operator!=(End) const { return id < Capacity + view.extra; }
            Iterator& operator++()
            {
                if (id >= Capacity) { ++id; return *this; }
                // A nested spawn can insert before this cursor. No release
                // compacts the array until the outermost View has exited.
                if (view.pool.active[pos] == id) ++pos;
                else pos = static_cast<int>(std::upper_bound(view.pool.active.begin() + pos,
                    view.pool.active.begin() + view.pool.count, id) - view.pool.active.begin());
                Select();
                return *this;
            }
        };
        Iterator begin() { Iterator it{*this, 0, 0}; it.Select(); return it; }
        End end() const { return {}; }
    };
    template<class Slot> View<Slot> Visit(const Slot* slots, int following = 0)
    {
        return View<Slot>(*this, slots, following);
    }
};
}
