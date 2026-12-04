#include "TravelQuoteCache.h"

#include <algorithm>
#include <limits>

namespace Network::TravelQuotes
{
namespace
{
std::uint16_t Read16(std::span<const std::uint8_t> packet, std::size_t offset)
{
    return static_cast<std::uint16_t>(packet[offset] | (static_cast<std::uint16_t>(packet[offset + 1]) << 8));
}

std::uint32_t Read32(std::span<const std::uint8_t> packet, std::size_t offset)
{
    return static_cast<std::uint32_t>(Read16(packet, offset)) |
           (static_cast<std::uint32_t>(Read16(packet, offset + 2)) << 16);
}
}

bool QuoteCache::Receive(std::span<const std::uint8_t> packet)
{
    if (packet.size() < HeaderSize || packet[0] != 0xC2 || packet[3] != PacketCode
        || packet[4] != Subtype || packet[5] != Version
        || ((static_cast<std::size_t>(packet[1]) << 8) | packet[2]) != packet.size())
        return false;

    const std::size_t count = Read16(packet, 6);
    if (count > MaximumEntries || packet.size() != HeaderSize + (count * EntrySize))
        return false;

    std::array<Entry, MaximumEntries> newEntries{};
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto offset = HeaderSize + i * EntrySize;
        const auto index = Read16(packet, offset);
        const auto level = Read16(packet, offset + 2);
        const auto zen = Read32(packet, offset + 4);
        if ((i > 0 && index <= newEntries[i - 1].index) || zen > (std::numeric_limits<int>::max)())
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
