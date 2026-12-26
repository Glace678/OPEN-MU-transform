// Responsibility: Validate and decode 0xF6 0x0C / 0xF6 0x1B quest request/reward packet spans.
// Entry points: TryParseQuestRequestRewardPacket, ApplyQuestRequestRewardPacket.
// Collaborators: CQuestMng::SetQuestRequestReward (QuestMng.cpp), QuestRequestRewardPacketTests.cpp.
// Invariants: Never reads past packet.size(); never reads offset 12 or 152 when counts are zero;
//             rejects counts > 5 and truncated payloads before any item deletion or creation.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace GameLogic::Quests
{
inline constexpr std::size_t  kQuestRequestRewardHeaderSize = 12;
inline constexpr std::size_t  kQuestRequestEntrySize        = 28;
inline constexpr std::size_t  kQuestRewardEntrySize         = 24;
inline constexpr std::size_t  kMaxQuestRequestCount         = 5;
inline constexpr std::size_t  kMaxQuestRewardCount          = 5;
inline constexpr std::size_t  kQuestRewardSectionOffset     =
    kQuestRequestRewardHeaderSize + kQuestRequestEntrySize * kMaxQuestRequestCount;
inline constexpr std::size_t  kQuestRequestRewardFullSize   =
    kQuestRewardSectionOffset + kQuestRewardEntrySize * kMaxQuestRewardCount;
inline constexpr std::size_t  kQuestItemInfoLength          = 15;

inline constexpr std::size_t  kHeaderRequestCountOffset     = 5;
inline constexpr std::size_t  kHeaderRewardCountOffset      = 6;
inline constexpr std::size_t  kHeaderRandRewardCountOffset  = 7;
inline constexpr std::size_t  kHeaderQuestIndexOffset       = 8;

inline constexpr std::size_t  kEntryTypeOffset              = 0;
inline constexpr std::size_t  kEntryIndexOffset             = 2;
inline constexpr std::size_t  kEntryValueOffset             = 4;
inline constexpr std::size_t  kRequestCurValueOffset        = 8;
inline constexpr std::size_t  kRequestItemInfoOffset        = 12;
inline constexpr std::size_t  kRewardItemInfoOffset         = 8;

inline constexpr std::uint8_t kQuestRequestTypeNone         = 0;
inline constexpr std::uint8_t kQuestRequestTypeItem         = 3;
inline constexpr std::uint8_t kQuestRewardTypeNone          = 0x00;
inline constexpr std::uint8_t kQuestRewardTypeItem          = 0x04;
inline constexpr std::uint8_t kQuestRewardTypeRandomFlag    = 0x20;
inline constexpr std::uint8_t kQuestRewardTypeRandomMask    = 0xE0;
inline constexpr std::uint8_t kQuestRewardTypeBaseMask      = 0x1F;

struct ParsedQuestRequest
{
    std::uint32_t                                type{};
    std::uint16_t                                index{};
    std::uint32_t                                value{};
    std::uint32_t                                curValue{};
    std::array<std::uint8_t, kQuestItemInfoLength> itemInfo{};
};

struct ParsedQuestReward
{
    std::uint32_t                                type{};
    std::uint16_t                                index{};
    std::uint32_t                                value{};
    std::array<std::uint8_t, kQuestItemInfoLength> itemInfo{};
};

struct ParsedQuestRequestReward
{
    std::uint32_t                                          questIndex{};
    std::uint8_t                                           requestCount{};
    std::uint8_t                                           generalRewardCount{};
    std::uint8_t                                           randRewardCount{};
    std::uint8_t                                           randGiveCount{};
    std::array<ParsedQuestRequest, kMaxQuestRequestCount>  requests{};
    std::array<ParsedQuestReward, kMaxQuestRewardCount>    rewards{};
};

inline constexpr std::size_t RequiredQuestRequestRewardPacketSize(std::uint8_t requestCount,
                                                                  std::uint8_t rewardCount) noexcept
{
    if (rewardCount > 0)
        return kQuestRewardSectionOffset + static_cast<std::size_t>(rewardCount) * kQuestRewardEntrySize;
    if (requestCount > 0)
        return kQuestRequestRewardHeaderSize + static_cast<std::size_t>(requestCount) * kQuestRequestEntrySize;
    return kQuestRequestRewardHeaderSize;
}

namespace Detail
{
inline std::uint16_t ReadLe16(const std::uint8_t* bytes) noexcept
{
    std::uint16_t value = 0;
    std::memcpy(&value, bytes, sizeof(value));
    return value;
}

inline std::uint32_t ReadLe32(const std::uint8_t* bytes) noexcept
{
    std::uint32_t value = 0;
    std::memcpy(&value, bytes, sizeof(value));
    return value;
}

inline ParsedQuestRequest ReadRequestEntry(const std::uint8_t* entry) noexcept
{
    ParsedQuestRequest req{};
    req.type     = entry[kEntryTypeOffset];
    req.index    = ReadLe16(entry + kEntryIndexOffset);
    req.value    = ReadLe32(entry + kEntryValueOffset);
    req.curValue = ReadLe32(entry + kRequestCurValueOffset);
    std::memcpy(req.itemInfo.data(), entry + kRequestItemInfoOffset, kQuestItemInfoLength);
    return req;
}

inline ParsedQuestReward ReadRewardEntry(const std::uint8_t* entry) noexcept
{
    ParsedQuestReward rew{};
    rew.type  = entry[kEntryTypeOffset];
    rew.index = ReadLe16(entry + kEntryIndexOffset);
    rew.value = ReadLe32(entry + kEntryValueOffset);
    std::memcpy(rew.itemInfo.data(), entry + kRewardItemInfoOffset, kQuestItemInfoLength);
    return rew;
}

inline void ParseRequestSection(std::span<const std::uint8_t> packet, std::uint8_t requestCount,
                                ParsedQuestRequestReward& out) noexcept
{
    if (requestCount == 0)
    {
        out.requestCount = 1;
        return;
    }

    const std::uint8_t* first = packet.data() + kQuestRequestRewardHeaderSize;
    if (first[kEntryTypeOffset] == kQuestRequestTypeNone)
    {
        out.requestCount = 1;
        return;
    }

    out.requestCount = requestCount;
    for (std::size_t i = 0; i < requestCount; ++i)
    {
        const std::uint8_t* entry = first + i * kQuestRequestEntrySize;
        out.requests[i]           = ReadRequestEntry(entry);
    }
}

inline void ParseRewardSection(std::span<const std::uint8_t> packet, std::uint8_t rewardCount,
                               std::uint8_t randGiveCount, ParsedQuestRequestReward& out) noexcept
{
    if (rewardCount == 0)
    {
        out.generalRewardCount = 1;
        return;
    }

    const std::uint8_t* first = packet.data() + kQuestRewardSectionOffset;
    if (first[kEntryTypeOffset] == kQuestRewardTypeNone)
    {
        out.generalRewardCount = 1;
        return;
    }

    out.randGiveCount = randGiveCount;
    std::array<ParsedQuestReward, kMaxQuestRewardCount> tempRand{};
    std::uint8_t                                        generalCount = 0;
    std::uint8_t                                        randCount    = 0;

    for (std::size_t i = 0; i < rewardCount; ++i)
    {
        ParsedQuestReward entry = ReadRewardEntry(first + i * kQuestRewardEntrySize);
        if ((entry.type & kQuestRewardTypeRandomMask) == kQuestRewardTypeRandomFlag)
        {
            entry.type            = entry.type & kQuestRewardTypeBaseMask;
            tempRand[randCount++] = entry;
        }
        else
        {
            out.rewards[generalCount++] = entry;
        }
    }

    out.generalRewardCount = generalCount;
    for (std::uint8_t i = 0; i < randCount; ++i)
    {
        out.rewards[generalCount + i] = tempRand[i];
    }
    out.randRewardCount = randCount;
}
}  // namespace Detail

inline bool TryParseQuestRequestRewardPacket(std::span<const std::uint8_t> packet,
                                             ParsedQuestRequestReward&     out) noexcept
{
    out = {};
    if (packet.size() < kQuestRequestRewardHeaderSize)
        return false;

    const std::uint8_t requestCount  = packet[kHeaderRequestCountOffset];
    const std::uint8_t rewardCount   = packet[kHeaderRewardCountOffset];
    const std::uint8_t randGiveCount = packet[kHeaderRandRewardCountOffset];

    if (requestCount > kMaxQuestRequestCount || rewardCount > kMaxQuestRewardCount)
        return false;

    const std::size_t requiredSize = RequiredQuestRequestRewardPacketSize(requestCount, rewardCount);
    if (packet.size() < requiredSize)
        return false;

    out.questIndex = Detail::ReadLe32(packet.data() + kHeaderQuestIndexOffset);
    Detail::ParseRequestSection(packet, requestCount, out);
    Detail::ParseRewardSection(packet, rewardCount, randGiveCount, out);
    return true;
}

template <typename QuestMap, typename DeleteItemFn, typename CreateItemFn>
bool ApplyQuestRequestRewardPacket(QuestMap& questMap, std::span<const std::uint8_t> packet,
                                   DeleteItemFn&& deleteItem, CreateItemFn&& createItem)
{
    ParsedQuestRequestReward parsed{};
    if (!TryParseQuestRequestRewardPacket(packet, parsed))
        return false;

    if (const auto it = questMap.find(parsed.questIndex); it != questMap.end())
    {
        const auto& oldEntry = it->second;
        const auto  oldReqs  = std::min<std::size_t>(oldEntry.m_byRequestCount, kMaxQuestRequestCount);
        for (std::size_t i = 0; i < oldReqs; ++i)
            deleteItem(oldEntry.m_aRequest[i].m_pItem);

        const auto oldRewards = std::min<std::size_t>(
            static_cast<std::size_t>(oldEntry.m_byGeneralRewardCount) + oldEntry.m_byRandRewardCount,
            kMaxQuestRewardCount);
        for (std::size_t i = 0; i < oldRewards; ++i)
            deleteItem(oldEntry.m_aReward[i].m_pItem);
    }

    typename QuestMap::mapped_type nextEntry{};
    nextEntry.m_byRequestCount       = parsed.requestCount;
    nextEntry.m_byGeneralRewardCount = parsed.generalRewardCount;
    nextEntry.m_byRandRewardCount    = parsed.randRewardCount;
    nextEntry.m_byRandGiveCount      = parsed.randGiveCount;

    for (std::size_t i = 0; i < parsed.requestCount; ++i)
    {
        const auto& src             = parsed.requests[i];
        auto&       dst             = nextEntry.m_aRequest[i];
        dst.m_dwType                = src.type;
        dst.m_wIndex                = src.index;
        dst.m_dwValue               = src.value;
#ifdef ASG_ADD_TIME_LIMIT_QUEST
        dst.m_dwCurValue            = src.curValue;
#else
        dst.m_wCurValue             = static_cast<decltype(dst.m_wCurValue)>(src.curValue);
#endif
        if (src.type == kQuestRequestTypeItem)
            dst.m_pItem = createItem(std::span<const std::uint8_t>(src.itemInfo));
    }

    const std::size_t totalRewards =
        static_cast<std::size_t>(parsed.generalRewardCount) + parsed.randRewardCount;
    for (std::size_t i = 0; i < totalRewards; ++i)
    {
        const auto& src = parsed.rewards[i];
        auto&       dst = nextEntry.m_aReward[i];
        dst.m_dwType    = src.type;
        dst.m_wIndex    = src.index;
        dst.m_dwValue   = src.value;
        if (src.type == kQuestRewardTypeItem)
            dst.m_pItem = createItem(std::span<const std::uint8_t>(src.itemInfo));
    }

    questMap[parsed.questIndex] = nextEntry;
    return true;
}
}  // namespace GameLogic::Quests
