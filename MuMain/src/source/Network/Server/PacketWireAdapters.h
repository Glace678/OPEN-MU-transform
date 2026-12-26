// 职责：将当前 OpenMU 响应与完整旧帧转换为客户端内部 POD，不修改输入帧。
// 入口：接收处理器传入已解密的单个短头帧（C1/C3）或长头帧（C2/C4）；字段按 ServerToClientPacketsRef.cs 读取。
// 不变量：不将线格式当作宿主结构体，不从短标题或缺省字段读取额外字节。
#pragma once

#include "WSclient.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <vector>

namespace Network::Server::Wire
{
namespace Detail
{
enum class Layout { Packed, Legacy };

struct ShortFrameFormat
{
    BYTE head;
    std::optional<BYTE> sub;
    std::size_t packedBytes;
    std::size_t legacyFieldEnd;
};

// Legacy minima stop at the last field, not at optional struct tail padding.
inline constexpr ShortFrameFormat NpcBuy{0xB2, 0x05, 13, 16};
inline constexpr ShortFrameFormat NpcRepair{0xB2, 0x06, 21, 24};
inline constexpr ShortFrameFormat NpcUpgrade{0xB2, 0x07, 21, 24};
inline constexpr ShortFrameFormat CrownAccess{0xB2, 0x15, 9, 12};
inline constexpr ShortFrameFormat HuntZone{0xB9, 0x03, 18, 20};
inline constexpr ShortFrameFormat Letter{0xC6, std::nullopt, 79, 107};
inline constexpr ShortFrameFormat GuildRelationship{0xE5, std::nullopt, 7, 14};
inline constexpr ShortFrameFormat SoccerTime{0xF3, 0x22, 6, 8};

inline constexpr std::size_t HeadOffset = 2;
inline constexpr std::size_t SubOffset = 3;
inline constexpr std::size_t ResultOffset = 4;
inline constexpr std::size_t PackedCastleValueOffset = 5;
inline constexpr std::size_t LegacyCastleValueOffset = 8;
inline constexpr std::size_t DwordBytes = 4;

[[nodiscard]] inline std::optional<Layout> SelectLayout(std::span<const BYTE> bytes, const ShortFrameFormat& format)
{
    if (bytes.size() <= HeadOffset || bytes.size() != bytes[1] ||
        (bytes[0] != 0xC1 && bytes[0] != 0xC3) || bytes[HeadOffset] != format.head)
        return std::nullopt;
    if (format.sub && (bytes.size() <= SubOffset || bytes[SubOffset] != *format.sub))
        return std::nullopt;
    if (bytes.size() == format.packedBytes)
        return Layout::Packed;
    if (bytes.size() >= format.legacyFieldEnd)
        return Layout::Legacy;
    return std::nullopt;
}

inline PBMSG_HEADER ReadHeader(std::span<const BYTE> bytes)
{
    return {bytes[0], bytes[1], bytes[HeadOffset]};
}

inline PBMSG_HEADER2 ReadHeader2(std::span<const BYTE> bytes)
{
    return {ReadHeader(bytes), bytes[SubOffset]};
}

// Only invoked after the enclosing layout's entire field range was checked.
inline std::uint16_t ReadU16(std::span<const BYTE> bytes, std::size_t offset)
{
    return static_cast<std::uint16_t>(bytes[offset] | (std::uint16_t{bytes[offset + 1]} << 8));
}

inline std::uint32_t ReadU32(std::span<const BYTE> bytes, std::size_t offset)
{
    return std::uint32_t{bytes[offset]} | (std::uint32_t{bytes[offset + 1]} << 8) |
           (std::uint32_t{bytes[offset + 2]} << 16) | (std::uint32_t{bytes[offset + 3]} << 24);
}

inline INT ReadInt(std::span<const BYTE> bytes, std::size_t offset)
{
    return std::bit_cast<INT>(ReadU32(bytes, offset));
}

inline std::uint16_t ReadU16BE(std::span<const BYTE> bytes, std::size_t offset)
{
    return static_cast<std::uint16_t>((std::uint16_t{bytes[offset]} << 8) | bytes[offset + 1]);
}

inline std::uint32_t ReadU32BE(std::span<const BYTE> bytes, std::size_t offset)
{
    return (std::uint32_t{bytes[offset]} << 24) | (std::uint32_t{bytes[offset + 1]} << 16) |
           (std::uint32_t{bytes[offset + 2]} << 8) | std::uint32_t{bytes[offset + 3]};
}

inline bool HasShortSubHeader(std::span<const BYTE> bytes, BYTE head, BYTE sub, std::size_t minBytes)
{
    return bytes.size() >= minBytes && bytes.size() == bytes[1] &&
           (bytes[0] == 0xC1 || bytes[0] == 0xC3) &&
           bytes[HeadOffset] == head && bytes[SubOffset] == sub;
}

struct C2ListFormat
{
    BYTE head;
    std::size_t packedHeaderBytes;
    std::size_t packedCountOffset;
    std::size_t packedEntryBytes;
    std::size_t legacyHeaderBytes;
    std::size_t legacyCountOffset;
    std::size_t legacyEntryBytes;
};

struct C2ListHeader
{
    Layout layout;
    BYTE result;
    std::size_t count;
    std::size_t entriesOffset;
    std::size_t entryBytes;
};

inline constexpr std::size_t C2HeadOffset = 3;
inline constexpr std::size_t C2ResultOffset = 4;
inline constexpr std::size_t C2PackedCountOffset = 5;
inline constexpr std::size_t C2PackedHeaderBytes = 9;
inline constexpr std::size_t C2LegacyCountOffset = 8;
inline constexpr std::size_t C2LegacyHeaderBytes = 12;

inline constexpr C2ListFormat CastleSiegeNpcListFormat{
    0xB3, C2PackedHeaderBytes, C2PackedCountOffset, 27, C2LegacyHeaderBytes, C2LegacyCountOffset, 28};
inline constexpr C2ListFormat CastleSiegeRegisteredGuildListFormat{
    0xB4, C2PackedHeaderBytes, C2PackedCountOffset, 14, C2LegacyHeaderBytes, C2LegacyCountOffset, 14};
inline constexpr C2ListFormat CastleSiegeGuildListFormat{
    0xB5, C2PackedHeaderBytes, C2PackedCountOffset, 14, C2LegacyHeaderBytes, C2LegacyCountOffset, 16};

[[nodiscard]] inline bool MatchesListBounds(
    std::size_t frameBytes, std::size_t headerBytes, std::size_t entryBytes, INT rawCount)
{
    if (rawCount < 0 || frameBytes < headerBytes)
        return false;
    const auto payloadBytes = frameBytes - headerBytes;
    const auto count = static_cast<std::size_t>(rawCount);
    return payloadBytes % entryBytes == 0 && payloadBytes / entryBytes == count;
}

[[nodiscard]] inline std::optional<C2ListHeader> SelectC2ListLayout(
    std::span<const BYTE> bytes, const C2ListFormat& format)
{
    if (bytes.size() <= C2HeadOffset || (bytes[0] != 0xC2 && bytes[0] != 0xC4) ||
        ReadU16BE(bytes, 1) != bytes.size() || bytes[C2HeadOffset] != format.head)
        return std::nullopt;
    if (bytes.size() >= format.packedHeaderBytes)
    {
        const INT packedCount = ReadInt(bytes, format.packedCountOffset);
        if (MatchesListBounds(bytes.size(), format.packedHeaderBytes, format.packedEntryBytes, packedCount))
        {
            return C2ListHeader{
                Layout::Packed, bytes[C2ResultOffset], static_cast<std::size_t>(packedCount),
                format.packedHeaderBytes, format.packedEntryBytes};
        }
    }
    if (bytes.size() >= format.legacyHeaderBytes)
    {
        const INT legacyCount = ReadInt(bytes, format.legacyCountOffset);
        if (MatchesListBounds(bytes.size(), format.legacyHeaderBytes, format.legacyEntryBytes, legacyCount))
        {
            return C2ListHeader{
                Layout::Legacy, bytes[C2ResultOffset], static_cast<std::size_t>(legacyCount),
                format.legacyHeaderBytes, format.legacyEntryBytes};
        }
    }
    return std::nullopt;
}

inline std::size_t CastleValueOffset(Layout layout)
{
    return layout == Layout::Legacy ? LegacyCastleValueOffset : PackedCastleValueOffset;
}

template<typename Packet>
std::optional<std::size_t> ReadCastleNpc(std::span<const BYTE> bytes, const ShortFrameFormat& format, Packet& packet)
{
    const auto layout = SelectLayout(bytes, format);
    if (!layout)
        return std::nullopt;
    const auto offset = CastleValueOffset(*layout);
    packet.Header = {ReadHeader(bytes), bytes[SubOffset]};
    packet.btResult = bytes[ResultOffset];
    packet.iNpcNumber = ReadInt(bytes, offset);
    packet.iNpcIndex = ReadInt(bytes, offset + DwordBytes);
    return offset + 2 * DwordBytes;
}
}

[[nodiscard]] inline std::optional<PMSG_ANS_NPCBUY> ReadCastleNpcBuy(std::span<const BYTE> bytes)
{
    PMSG_ANS_NPCBUY packet{};
    if (!Detail::ReadCastleNpc(bytes, Detail::NpcBuy, packet))
        return std::nullopt;
    return packet;
}

[[nodiscard]] inline std::optional<PMSG_ANS_NPCREPAIR> ReadCastleNpcRepair(std::span<const BYTE> bytes)
{
    PMSG_ANS_NPCREPAIR packet{};
    const auto offset = Detail::ReadCastleNpc(bytes, Detail::NpcRepair, packet);
    if (!offset)
        return std::nullopt;
    packet.iNpcHP = Detail::ReadInt(bytes, *offset);
    packet.iNpcMaxHP = Detail::ReadInt(bytes, *offset + Detail::DwordBytes);
    return packet;
}

[[nodiscard]] inline std::optional<PMSG_ANS_NPCUPGRADE> ReadCastleNpcUpgrade(std::span<const BYTE> bytes)
{
    PMSG_ANS_NPCUPGRADE packet{};
    const auto offset = Detail::ReadCastleNpc(bytes, Detail::NpcUpgrade, packet);
    if (!offset)
        return std::nullopt;
    packet.iNpcUpType = Detail::ReadInt(bytes, *offset);
    packet.iNpcUpValue = Detail::ReadInt(bytes, *offset + Detail::DwordBytes);
    return packet;
}

[[nodiscard]] inline std::optional<PRECEIVE_CROWN_STATE> ReadCrownAccess(std::span<const BYTE> bytes)
{
    const auto layout = Detail::SelectLayout(bytes, Detail::CrownAccess);
    if (!layout)
        return std::nullopt;
    return PRECEIVE_CROWN_STATE{
        Detail::ReadHeader2(bytes), bytes[Detail::ResultOffset],
        Detail::ReadU32(bytes, Detail::CastleValueOffset(*layout))};
}

[[nodiscard]] inline std::optional<PRECEIVE_CASTLE_HUNTZONE_INFO> ReadHuntZone(std::span<const BYTE> bytes)
{
    const auto layout = Detail::SelectLayout(bytes, Detail::HuntZone);
    if (!layout)
        return std::nullopt;
    constexpr std::size_t EnableOffset = 5;
    constexpr std::size_t PackedPriceOffset = 6;
    const bool legacy = *layout == Detail::Layout::Legacy;
    const auto offset = legacy ? Detail::LegacyCastleValueOffset : PackedPriceOffset;
    const auto enabled = legacy ? bytes[EnableOffset] : static_cast<BYTE>(bytes[EnableOffset] & 1);
    return PRECEIVE_CASTLE_HUNTZONE_INFO{
        Detail::ReadHeader2(bytes), bytes[Detail::ResultOffset], enabled, Detail::ReadInt(bytes, offset),
        Detail::ReadInt(bytes, offset + Detail::DwordBytes), Detail::ReadInt(bytes, offset + 2 * Detail::DwordBytes)};
}

// The current skill-result ids follow byte-sized fields without native WORD alignment padding.
[[nodiscard]] inline std::optional<PMSG_CURSED_TEMPLE_USE_MAGIC_RESULT> ReadTempleSkill(std::span<const BYTE> bytes)
{
    constexpr Detail::ShortFrameFormat Format{0xBF, 0x02, 11, 12};
    const auto layout = Detail::SelectLayout(bytes, Format);
    if (!layout)
        return std::nullopt;
    const std::size_t source = *layout == Detail::Layout::Packed ? 7 : 8;
    return PMSG_CURSED_TEMPLE_USE_MAGIC_RESULT{
        Detail::ReadHeader2(bytes), bytes[4], bytes[5], bytes[6],
        Detail::ReadU16(bytes, source), Detail::ReadU16(bytes, source + 2)};
}

inline constexpr std::size_t MaxTemplePartyMembers = 5;
inline constexpr std::size_t MaxTempleResultPlayers = 14;

struct TempleStateUpdate
{
    PMSG_CURSED_TAMPLE_STATE header{};
    std::array<PMSG_CURSED_TAMPLE_PARTY_POS, MaxTemplePartyMembers> party{};
    std::size_t partyCount = 0;

    [[nodiscard]] std::span<const PMSG_CURSED_TAMPLE_PARTY_POS> PartyMembers() const
    {
        return {party.data(), partyCount};
    }
};

// OpenMU IllusionTempleState (0xBF/0x01): 14-byte header + partyCount * 5-byte entries.
[[nodiscard]] inline std::optional<TempleStateUpdate> ReadTempleState(std::span<const BYTE> bytes)
{
    constexpr std::size_t HeaderBytes = 14;
    constexpr std::size_t EntryBytes = 5;
    if (!Detail::HasShortSubHeader(bytes, 0xBF, 0x01, HeaderBytes))
        return std::nullopt;
    const std::size_t partyCount = bytes[13];
    if (partyCount > MaxTemplePartyMembers || bytes.size() < HeaderBytes + partyCount * EntryBytes)
        return std::nullopt;

    TempleStateUpdate update{};
    update.header = PMSG_CURSED_TAMPLE_STATE{
        Detail::ReadHeader2(bytes), Detail::ReadU16(bytes, 4), Detail::ReadU16(bytes, 6),
        bytes[8], bytes[9], bytes[10], bytes[11], bytes[12], bytes[13]};
    update.partyCount = partyCount;
    for (std::size_t i = 0; i < partyCount; ++i)
    {
        const std::size_t offset = HeaderBytes + i * EntryBytes;
        update.party[i] = PMSG_CURSED_TAMPLE_PARTY_POS{
            Detail::ReadU16(bytes, offset), bytes[offset + 2], bytes[offset + 3], bytes[offset + 4]};
    }
    return update;
}

struct TempleResultUpdate
{
    PMSG_CURSED_TEMPLE_RESULT header{};
    std::array<PMSG_CURSED_TEMPLE_USER_ADD_EXP, MaxTempleResultPlayers> players{};
    std::size_t playerCount = 0;

    [[nodiscard]] std::span<const PMSG_CURSED_TEMPLE_USER_ADD_EXP> Players() const
    {
        return {players.data(), playerCount};
    }
};

// OpenMU IllusionTempleResult (0xBF/0x04): 10-byte header (3 reserved bytes at 7..9) + playerCount * 17-byte entries.
[[nodiscard]] inline std::optional<TempleResultUpdate> ReadTempleResult(std::span<const BYTE> bytes)
{
    constexpr std::size_t HeaderBytes = 10;
    constexpr std::size_t EntryBytes = 17;
    constexpr std::size_t NameBytes = 10;
    constexpr std::size_t ExpOffset = 13;
    static_assert(sizeof(PMSG_CURSED_TEMPLE_USER_ADD_EXP::GameId) == NameBytes);
    static_assert((255 - HeaderBytes) / EntryBytes == MaxTempleResultPlayers);
    if (!Detail::HasShortSubHeader(bytes, 0xBF, 0x04, HeaderBytes))
        return std::nullopt;
    const std::size_t playerCount = bytes[6];
    if (playerCount > MaxTempleResultPlayers || bytes.size() < HeaderBytes + playerCount * EntryBytes)
        return std::nullopt;

    TempleResultUpdate update{};
    update.header = PMSG_CURSED_TEMPLE_RESULT{Detail::ReadHeader2(bytes), bytes[4], bytes[5], bytes[6]};
    update.playerCount = playerCount;
    for (std::size_t i = 0; i < playerCount; ++i)
    {
        const std::size_t offset = HeaderBytes + i * EntryBytes;
        auto& entry = update.players[i];
        std::memcpy(entry.GameId, bytes.data() + offset, NameBytes);
        entry.byMapNumber = bytes[offset + 10];
        entry.btTeam = bytes[offset + 11];
        entry.btClass = static_cast<SERVER_CLASS_TYPE>(bytes[offset + 12]);
        entry.nAddExp = Detail::ReadInt(bytes, offset + ExpOffset);
    }
    return update;
}

[[nodiscard]] inline std::optional<FS_LETTER_ALERT> ReadLetter(std::span<const BYTE> bytes)
{
    const auto layout = Detail::SelectLayout(bytes, Detail::Letter);
    if (!layout)
        return std::nullopt;
    constexpr std::size_t IndexOffset = 4;
    constexpr std::size_t NameOffset = 6;
    constexpr std::size_t DateOffset = 16;
    constexpr std::size_t SeparatorOffset = 26;
    constexpr std::size_t TimeOffset = 27;
    constexpr std::size_t ReservedOffset = 35;
    constexpr std::size_t SubjectOffset = 46;
    constexpr std::size_t PackedSubjectBytes = 32;
    FS_LETTER_ALERT packet{};
    static_assert(sizeof(packet.Name) == DateOffset - NameOffset);
    static_assert(sizeof(packet.Date) == SeparatorOffset - DateOffset);
    static_assert(sizeof(packet.Time) == ReservedOffset - TimeOffset);
    static_assert(sizeof(packet.Reserved) == SubjectOffset - ReservedOffset);
    static_assert(sizeof(packet.Subject) == 60);
    packet.Header = Detail::ReadHeader(bytes);
    packet.Index = Detail::ReadU16(bytes, IndexOffset);
    std::memcpy(packet.Name, bytes.data() + NameOffset, sizeof(packet.Name));
    std::memcpy(packet.Date, bytes.data() + DateOffset, sizeof(packet.Date));
    packet.Separator = static_cast<char>(bytes[SeparatorOffset]);
    std::memcpy(packet.Time, bytes.data() + TimeOffset, sizeof(packet.Time));
    std::memcpy(packet.Reserved, bytes.data() + ReservedOffset, sizeof(packet.Reserved));
    const auto subjectBytes = *layout == Detail::Layout::Legacy ? sizeof(packet.Subject) : PackedSubjectBytes;
    std::memcpy(packet.Subject, bytes.data() + SubjectOffset, subjectBytes);
    packet.Read = bytes[SubjectOffset + subjectBytes];
    return packet;
}

[[nodiscard]] inline std::optional<PMSG_GUILD_RELATIONSHIP> ReadGuildRelationship(std::span<const BYTE> bytes)
{
    const auto layout = Detail::SelectLayout(bytes, Detail::GuildRelationship);
    if (!layout)
        return std::nullopt;
    constexpr std::size_t PackedRelationshipOffset = 3;
    constexpr std::size_t PackedRequestOffset = 4;
    constexpr std::size_t PackedTargetOffset = 5;
    constexpr std::size_t LegacyRelationshipOffset = 4;
    constexpr std::size_t LegacyRequestOffset = 8;
    constexpr std::size_t LegacyTargetOffset = 12;
    const bool legacy = *layout == Detail::Layout::Legacy;
    const auto relationship = legacy ? Detail::ReadU32(bytes, LegacyRelationshipOffset) :
                                       bytes[PackedRelationshipOffset];
    const auto request = legacy ? Detail::ReadU32(bytes, LegacyRequestOffset) : bytes[PackedRequestOffset];
    const auto targetOffset = legacy ? LegacyTargetOffset : PackedTargetOffset;
    return PMSG_GUILD_RELATIONSHIP{
        Detail::ReadHeader(bytes), static_cast<GuildRelationshipType>(relationship),
        static_cast<GuildRequestType>(request), bytes[targetOffset], bytes[targetOffset + 1]};
}

struct SoccerTimeUpdate
{
    WORD seconds;
    std::optional<BYTE> legacyType;
};

[[nodiscard]] inline std::optional<SoccerTimeUpdate> ReadSoccerTime(std::span<const BYTE> bytes)
{
    const auto layout = Detail::SelectLayout(bytes, Detail::SoccerTime);
    if (!layout)
        return std::nullopt;
    constexpr std::size_t PackedTimeOffset = 4;
    constexpr std::size_t LegacyTypeOffset = 4;
    constexpr std::size_t LegacyTimeOffset = 6;
    if (*layout == Detail::Layout::Legacy)
        return SoccerTimeUpdate{Detail::ReadU16(bytes, LegacyTimeOffset), bytes[LegacyTypeOffset]};
    return SoccerTimeUpdate{Detail::ReadU16(bytes, PackedTimeOffset), std::nullopt};
}

struct CastleSiegeNpcList
{
    BYTE result;
    std::vector<PMSG_NPCDBLIST> entries;
};

[[nodiscard]] inline std::optional<CastleSiegeNpcList> ReadCastleSiegeNpcList(std::span<const BYTE> bytes)
{
    const auto header = Detail::SelectC2ListLayout(bytes, Detail::CastleSiegeNpcListFormat);
    if (!header)
        return std::nullopt;
    CastleSiegeNpcList packet{header->result, {}};
    packet.entries.reserve(header->count);
    for (std::size_t index = 0; index < header->count; ++index)
    {
        const std::size_t entryOffset = header->entriesOffset + index * header->entryBytes;
        packet.entries.push_back(PMSG_NPCDBLIST{
            Detail::ReadInt(bytes, entryOffset),
            Detail::ReadInt(bytes, entryOffset + 4),
            Detail::ReadInt(bytes, entryOffset + 8),
            Detail::ReadInt(bytes, entryOffset + 12),
            Detail::ReadInt(bytes, entryOffset + 16),
            Detail::ReadInt(bytes, entryOffset + 20),
            bytes[entryOffset + 24],
            bytes[entryOffset + 25],
            bytes[entryOffset + 26],
        });
    }
    return packet;
}

struct CastleSiegeRegisteredGuildEntry
{
    std::array<char, MAX_GUILDNAME> guildName;
    DWORD markCount;
    BYTE isGiveUp;
    BYTE seqNum;
};

struct CastleSiegeRegisteredGuildList
{
    BYTE result;
    std::vector<CastleSiegeRegisteredGuildEntry> entries;
};

[[nodiscard]] inline std::optional<CastleSiegeRegisteredGuildList> ReadCastleSiegeRegisteredGuildList(
    std::span<const BYTE> bytes)
{
    static_assert(MAX_GUILDNAME == 8);
    const auto header = Detail::SelectC2ListLayout(bytes, Detail::CastleSiegeRegisteredGuildListFormat);
    if (!header)
        return std::nullopt;
    CastleSiegeRegisteredGuildList packet{header->result, {}};
    packet.entries.reserve(header->count);
    for (std::size_t index = 0; index < header->count; ++index)
    {
        const std::size_t entryOffset = header->entriesOffset + index * header->entryBytes;
        CastleSiegeRegisteredGuildEntry entry{};
        std::memcpy(entry.guildName.data(), bytes.data() + entryOffset, entry.guildName.size());
        entry.markCount = Detail::ReadU32BE(bytes, entryOffset + MAX_GUILDNAME);
        entry.isGiveUp = bytes[entryOffset + 12];
        entry.seqNum = bytes[entryOffset + 13];
        packet.entries.push_back(entry);
    }
    return packet;
}

struct CastleSiegeGuildEntry
{
    BYTE joinSide;
    BYTE guildInvolved;
    std::array<char, MAX_GUILDNAME> guildName;
    INT score;
};

struct CastleSiegeGuildList
{
    BYTE result;
    std::vector<CastleSiegeGuildEntry> entries;
};

[[nodiscard]] inline std::optional<CastleSiegeGuildList> ReadCastleSiegeGuildList(std::span<const BYTE> bytes)
{
    static_assert(MAX_GUILDNAME == 8);
    const auto header = Detail::SelectC2ListLayout(bytes, Detail::CastleSiegeGuildListFormat);
    if (!header)
        return std::nullopt;
    constexpr std::size_t PackedScoreOffset = 10;
    constexpr std::size_t LegacyScoreOffset = 12;
    const std::size_t scoreOffset = header->layout == Detail::Layout::Legacy ? LegacyScoreOffset : PackedScoreOffset;
    CastleSiegeGuildList packet{header->result, {}};
    packet.entries.reserve(header->count);
    for (std::size_t index = 0; index < header->count; ++index)
    {
        const std::size_t entryOffset = header->entriesOffset + index * header->entryBytes;
        CastleSiegeGuildEntry entry{};
        entry.joinSide = bytes[entryOffset];
        entry.guildInvolved = bytes[entryOffset + 1];
        std::memcpy(entry.guildName.data(), bytes.data() + entryOffset + 2, entry.guildName.size());
        entry.score = Detail::ReadInt(bytes, entryOffset + scoreOffset);
        packet.entries.push_back(entry);
    }
    return packet;
}
}
