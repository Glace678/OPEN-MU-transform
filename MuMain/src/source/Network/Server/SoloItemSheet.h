#pragma once

#include "Network/Server/ItemWireLayout.h"
#include "Network/Server/SoloBudgetSheet.h"
#include <array>
#include <deque>
#include <map>
#include <vector>

namespace Network::SoloSheet
{
using ItemNumbers = std::array<std::uint16_t, 12>;
using ItemKey = std::array<std::uint8_t, 32>;
// Season 6 numbers: four slots per family. Two-step families use slot 1 for their third job.
inline int MinimumClassStep(std::uint16_t low, std::uint16_t high, int family)
{
    if (family < 0 || family >= 8) return 0;
    const auto mask = std::uint32_t(low) | (std::uint32_t(high) << 16);
    const auto group = (mask >> (4 * family)) & 15u;
    if (group & 1u) return 1;
    if (group & 4u) return 2;
    return (group & 10u) ? 3 : 0;
}
class ItemSheet
{
public:
    void Reset() { table.clear(); order.clear(); }
    [[nodiscard]] const ItemNumbers* Find(Bytes item) const
    {
        ItemKey key{};
        if (!Key(item, key)) return nullptr;
        const auto it = table.find(key);
        return it == table.end() ? nullptr : &it->second;
    }
    [[nodiscard]] bool Receive(Bytes packet)
    {
        if (!Header(packet, 3) || U16(packet,8) != 0) return false;
        const auto count = U16(packet,10);
        if (U16(packet,6) != count || count > 32) return false;
        std::vector<std::pair<ItemKey,ItemNumbers>> updates;
        std::size_t pos = 12;
        for (unsigned i = 0; i < count; ++i)
        {
            if (pos == packet.size()) return false;
            const unsigned n = packet[pos++];
            if (n < 5 || n > 32 || packet.size() - pos < n + 2u * ItemNumbers{}.size()) return false;
            ItemKey key{};
            const Bytes bytes = packet.subspan(pos,n);
            if (ItemWire::ExtendedLength(bytes) != n || !Key(bytes,key)) return false;
            pos += n;
            ItemNumbers values{};
            for (auto& value : values) { value = U16(packet,pos); pos += 2; }
            if (values[9] > 1) return false;
            updates.emplace_back(key, values);
        }
        if (pos != packet.size()) return false;
        for (const auto& [key,value] : updates)
        {
            if (!table.contains(key))
            {
                if (table.size() >= 4096) { table.erase(order.front()); order.pop_front(); }
                order.push_back(key);
            }
            table[key] = value;
        }
        return true;
    }
private:
    static bool Key(Bytes source, ItemKey& out)
    {
        const auto n = ItemWire::ExtendedLength(source);
        if (!n || *n > out.size()) return false;
        for (std::size_t i=0; i<*n; ++i) out[i] = source[i];
        out[3] = 0; // Durability is not intrinsic damage, an upgrade level, or a requirement.
        return true;
    }
    std::map<ItemKey,ItemNumbers> table;
    std::deque<ItemKey> order;
};
inline ItemSheet& Items() { static ItemSheet sheet; return sheet; }
}
