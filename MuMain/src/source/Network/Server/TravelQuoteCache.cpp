// 校验传送报价的等级、Zen 花费及严格递增的传送索引。
// Receive 先填充有界临时表，任何失败均保留旧快照。
// 封包长度为大端，条目为小端；Zen 不可超出本地 int 上限。
// Resolve 用二分查找已排序的索引，缺失时返回旧传送要求。
// Reset 仅使条目失效；不改变服务端收费规则。
#include "TravelQuoteCache.h"
#include "PacketFields.h"

#include <algorithm>
#include <limits>

namespace Network::TravelQuotes
{
namespace
{
constexpr std::uint8_t Wide = 0xC2;
constexpr std::size_t CountOffset = 6;
constexpr std::size_t LevelOffset = 2;
constexpr std::size_t ZenOffset = 4;
}

bool QuoteCache::Receive(std::span<const std::uint8_t> packet)
{
    if (packet.size() < HeaderSize || packet[0] != Wide || packet[3] != PacketCode
        || packet[4] != Subtype || packet[5] != Version
        || !PacketFields::MatchesWideLength(packet))
        return false;

    const std::size_t count = PacketFields::Little16(packet, CountOffset);
    if (count > MaximumEntries || packet.size() != HeaderSize + (count * EntrySize))
        return false;

    std::array<Entry, MaximumEntries> newEntries{};
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto offset = HeaderSize + i * EntrySize;
        const auto index = PacketFields::Little16(packet, offset);
        const auto level = PacketFields::Little16(packet, offset + LevelOffset);
        const auto zen = PacketFields::Little32(packet, offset + ZenOffset);
        const bool outOfOrder = i > 0 && index <= newEntries[i - 1].index;
        if (outOfOrder || zen > (std::numeric_limits<int>::max)())
            return false;
        newEntries[i] = {index, {level, static_cast<int>(zen)}};
    }

    m_entries = newEntries;
    m_count = count;
    return true;
}

void QuoteCache::Reset()
{
    m_count = 0;
}

Requirements QuoteCache::Resolve(int warpIndex, Requirements legacy) const
{
    const auto end = m_entries.begin() + m_count;
    const auto entry = std::lower_bound(m_entries.begin(), end, warpIndex,
        [](const Entry& value, int index) { return value.index < index; });
    return entry != end && entry->index == warpIndex ? entry->requirements : legacy;
}

QuoteCache& Cache()
{
    static QuoteCache cache;
    return cache;
}
}
