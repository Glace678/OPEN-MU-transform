#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Network::TravelQuotes
{
struct Requirements
{
    int level;
    int zen;

    [[nodiscard]] constexpr bool Meets(int characterLevel, std::uint32_t wallet) const
    {
        return level >= 0 && characterLevel >= level && zen >= 0 && wallet >= static_cast<std::uint32_t>(zen);
    }
};

class QuoteCache
{
public:
    static constexpr std::uint8_t PacketCode = 0xFA;
    static constexpr std::uint8_t Subtype = 1;
    static constexpr std::uint8_t Version = 1;
    static constexpr std::size_t HeaderSize = 8;
    static constexpr std::size_t EntrySize = 8;
    static constexpr std::size_t MaximumEntries = 256;

    // Parse into a bounded temporary table; a partial or malformed message does not overwrite a current snapshot.
    [[nodiscard]] bool Receive(std::span<const std::uint8_t> packet);
    void Reset();

    [[nodiscard]] Requirements Resolve(int warpIndex, Requirements legacy) const;

private:
    struct Entry
    {
        std::uint16_t index{};
        Requirements requirements{};
    };

    std::array<Entry, MaximumEntries> m_entries{};
    std::size_t m_count{};
};

QuoteCache& Cache();
}
