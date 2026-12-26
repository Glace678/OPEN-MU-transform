// Responsibility: Regression tests for bounded 0xF6 0x0C and 0xF6 0x1B quest request/reward parsing.
// Entry points: doctest TEST_CASE entries registered via mu_add_test.
// Collaborators: GameLogic/Quests/QuestRequestRewardPacket.h, Network/Server/PacketRoutes.h.
// Invariants: Heap-allocated exact-size buffers let ASan/UBSan catch any out-of-bounds read.
#include "doctest.h"

#include "GameLogic/Quests/QuestRequestRewardPacket.h"
#include "Network/Server/PacketRoutes.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <span>
#include <vector>

namespace
{
namespace Quests = GameLogic::Quests;

void WriteLe16(std::vector<std::uint8_t>& buf, std::size_t offset, std::uint16_t value)
{
    std::memcpy(buf.data() + offset, &value, sizeof(value));
}

void WriteLe32(std::vector<std::uint8_t>& buf, std::size_t offset, std::uint32_t value)
{
    std::memcpy(buf.data() + offset, &value, sizeof(value));
}

std::vector<std::uint8_t> MakeHeader(std::uint8_t subCode, std::uint8_t reqCount, std::uint8_t rewCount,
                                     std::uint8_t randGiveCount, std::uint32_t questIndex,
                                     std::size_t totalSize = Quests::kQuestRequestRewardHeaderSize)
{
    std::vector<std::uint8_t> buf(totalSize, 0);
    if (totalSize >= 5)
    {
        buf[0] = 0xC2;
        buf[1] = static_cast<std::uint8_t>((totalSize >> 8) & 0xFF);
        buf[2] = static_cast<std::uint8_t>(totalSize & 0xFF);
        buf[3] = 0xF6;
        buf[4] = subCode;
    }
    if (totalSize >= Quests::kQuestRequestRewardHeaderSize)
    {
        buf[Quests::kHeaderRequestCountOffset]    = reqCount;
        buf[Quests::kHeaderRewardCountOffset]     = rewCount;
        buf[Quests::kHeaderRandRewardCountOffset] = randGiveCount;
        WriteLe32(buf, Quests::kHeaderQuestIndexOffset, questIndex);
    }
    return buf;
}

void WriteRequestEntry(std::vector<std::uint8_t>& buf, std::size_t slot, std::uint8_t type,
                       std::uint16_t index, std::uint32_t value, std::uint32_t curValue,
                       std::uint8_t itemFill = 0)
{
    const std::size_t base = Quests::kQuestRequestRewardHeaderSize + slot * Quests::kQuestRequestEntrySize;
    buf[base + Quests::kEntryTypeOffset] = type;
    WriteLe16(buf, base + Quests::kEntryIndexOffset, index);
    WriteLe32(buf, base + Quests::kEntryValueOffset, value);
    WriteLe32(buf, base + Quests::kRequestCurValueOffset, curValue);
    if (itemFill != 0)
    {
        std::memset(buf.data() + base + Quests::kRequestItemInfoOffset, itemFill, Quests::kQuestItemInfoLength);
    }
}

void WriteRewardEntry(std::vector<std::uint8_t>& buf, std::size_t slot, std::uint8_t type,
                      std::uint16_t index, std::uint32_t value, std::uint8_t itemFill = 0)
{
    const std::size_t base = Quests::kQuestRewardSectionOffset + slot * Quests::kQuestRewardEntrySize;
    buf[base + Quests::kEntryTypeOffset] = type;
    WriteLe16(buf, base + Quests::kEntryIndexOffset, index);
    WriteLe32(buf, base + Quests::kEntryValueOffset, value);
    if (itemFill != 0)
    {
        std::memset(buf.data() + base + Quests::kRewardItemInfoOffset, itemFill, Quests::kQuestItemInfoLength);
    }
}

struct FakeItem
{
    std::array<std::uint8_t, Quests::kQuestItemInfoLength> bytes{};
};

struct FakeQuestRequest
{
    std::uint32_t m_dwType{};
    std::uint16_t m_wIndex{};
    std::uint32_t m_dwValue{};
#ifdef ASG_ADD_TIME_LIMIT_QUEST
    std::uint32_t m_dwCurValue{};
#else
    std::uint16_t m_wCurValue{};
#endif
    FakeItem* m_pItem{nullptr};
};

struct FakeQuestReward
{
    std::uint32_t m_dwType{};
    std::uint16_t m_wIndex{};
    std::uint32_t m_dwValue{};
    FakeItem*     m_pItem{nullptr};
};

struct FakeQuestRequestReward
{
    std::uint8_t     m_byRequestCount{};
    std::uint8_t     m_byGeneralRewardCount{};
    std::uint8_t     m_byRandRewardCount{};
    std::uint8_t     m_byRandGiveCount{};
    FakeQuestRequest m_aRequest[Quests::kMaxQuestRequestCount]{};
    FakeQuestReward  m_aReward[Quests::kMaxQuestRewardCount]{};
};
}  // namespace

TEST_SUITE("QuestRequestRewardPacket")
{
    TEST_CASE("OMU-10: routes 0xF6 0x0C and 0xF6 0x1B resolve to quest request/reward handlers")
    {
        using Network::Server::Routes::Action;
        using Network::Server::Routes::Resolve;
        CHECK(Resolve(0xF6, 0x0C, 0x0C) == Action::ReceiveQuestQSRequestReward);
        CHECK(Resolve(0xF6, 0x1B, 0x1B) == Action::ReceiveProgressQuestRequestReward);
    }

    TEST_CASE("OMU-10: rejects frames shorter than 12-byte header")
    {
        Quests::ParsedQuestRequestReward parsed{};
        for (std::size_t size = 0; size < Quests::kQuestRequestRewardHeaderSize; ++size)
        {
            std::vector<std::uint8_t> buf(size, 0xAB);
            CHECK_FALSE(Quests::TryParseQuestRequestRewardPacket(buf, parsed));
        }
    }

    TEST_CASE("OMU-10: rejects truncated 12-byte 0xF6/0x0C and 0xF6/0x1B frames with nonzero counts")
    {
        Quests::ParsedQuestRequestReward parsed{};
        for (const std::uint8_t subCode : {std::uint8_t{0x0C}, std::uint8_t{0x1B}})
        {
            const auto reqOnly = MakeHeader(subCode, 1, 0, 0, 0x00010002);
            const auto rewOnly = MakeHeader(subCode, 0, 1, 0, 0x00010003);
            const auto both    = MakeHeader(subCode, 2, 3, 1, 0x00010004);
            CHECK_FALSE(Quests::TryParseQuestRequestRewardPacket(reqOnly, parsed));
            CHECK_FALSE(Quests::TryParseQuestRequestRewardPacket(rewOnly, parsed));
            CHECK_FALSE(Quests::TryParseQuestRequestRewardPacket(both, parsed));
        }
    }

    TEST_CASE("OMU-10: rejects partial payloads shorter than required wire size")
    {
        Quests::ParsedQuestRequestReward parsed{};

        const auto shortReq1 = MakeHeader(0x0C, 1, 0, 0, 10, 39);
        CHECK_FALSE(Quests::TryParseQuestRequestRewardPacket(shortReq1, parsed));

        const auto shortReq2 = MakeHeader(0x1B, 2, 0, 0, 11, 67);
        CHECK_FALSE(Quests::TryParseQuestRequestRewardPacket(shortReq2, parsed));

        const auto shortRewOffset = MakeHeader(0x0C, 0, 1, 0, 12, 152);
        CHECK_FALSE(Quests::TryParseQuestRequestRewardPacket(shortRewOffset, parsed));

        const auto shortRew1 = MakeHeader(0x1B, 1, 1, 0, 13, 175);
        CHECK_FALSE(Quests::TryParseQuestRequestRewardPacket(shortRew1, parsed));

        const auto shortFull = MakeHeader(0x0C, 5, 5, 2, 14, 271);
        CHECK_FALSE(Quests::TryParseQuestRequestRewardPacket(shortFull, parsed));
    }

    TEST_CASE("OMU-10: rejects request or reward counts greater than 5 even on 272-byte buffers")
    {
        Quests::ParsedQuestRequestReward parsed{};
        for (const std::uint8_t badCount : {std::uint8_t{6}, std::uint8_t{10}, std::uint8_t{255}})
        {
            const auto badReq = MakeHeader(0x0C, badCount, 0, 0, 20, Quests::kQuestRequestRewardFullSize);
            const auto badRew = MakeHeader(0x1B, 0, badCount, 0, 21, Quests::kQuestRequestRewardFullSize);
            CHECK_FALSE(Quests::TryParseQuestRequestRewardPacket(badReq, parsed));
            CHECK_FALSE(Quests::TryParseQuestRequestRewardPacket(badRew, parsed));
        }
    }

    TEST_CASE("OMU-10: zero-count 12-byte and 272-byte frames succeed without reading offset 12 or 152")
    {
        for (const std::uint8_t subCode : {std::uint8_t{0x0C}, std::uint8_t{0x1B}})
        {
            for (const std::size_t size : {Quests::kQuestRequestRewardHeaderSize,
                                           Quests::kQuestRequestRewardFullSize})
            {
                const auto buf = MakeHeader(subCode, 0, 0, 0, 0x00020005, size);
                Quests::ParsedQuestRequestReward parsed{};
                REQUIRE(Quests::TryParseQuestRequestRewardPacket(buf, parsed));
                CHECK(parsed.questIndex == 0x00020005);
                CHECK(parsed.requestCount == 1);
                CHECK(parsed.requests[0].type == Quests::kQuestRequestTypeNone);
                CHECK(parsed.generalRewardCount == 1);
                CHECK(parsed.rewards[0].type == Quests::kQuestRewardTypeNone);
                CHECK(parsed.randRewardCount == 0);
            }
        }
    }

    TEST_CASE("OMU-10: requests-only frame succeeds without dereferencing reward offset 152")
    {
        auto buf = MakeHeader(0x0C, 2, 0, 0, 0x00030001,
                              Quests::kQuestRequestRewardHeaderSize + 2 * Quests::kQuestRequestEntrySize);
        WriteRequestEntry(buf, 0, 1, 42, 10, 4);
        WriteRequestEntry(buf, 1, Quests::kQuestRequestTypeItem, 7, 1, 0, 0x5A);

        Quests::ParsedQuestRequestReward parsed{};
        REQUIRE(Quests::TryParseQuestRequestRewardPacket(buf, parsed));
        CHECK(parsed.requestCount == 2);
        CHECK(parsed.requests[0].type == 1);
        CHECK(parsed.requests[0].index == 42);
        CHECK(parsed.requests[0].value == 10);
        CHECK(parsed.requests[0].curValue == 4);
        CHECK(parsed.requests[1].type == Quests::kQuestRequestTypeItem);
        CHECK(parsed.requests[1].itemInfo[0] == 0x5A);
        CHECK(parsed.requests[1].itemInfo[Quests::kQuestItemInfoLength - 1] == 0x5A);
        CHECK(parsed.generalRewardCount == 1);
        CHECK(parsed.rewards[0].type == Quests::kQuestRewardTypeNone);
    }

    TEST_CASE("OMU-10: valid 272-byte 0xF6/0x0C and 0xF6/0x1B frames decode requests and general/random rewards")
    {
        for (const std::uint8_t subCode : {std::uint8_t{0x0C}, std::uint8_t{0x1B}})
        {
            auto buf = MakeHeader(subCode, 2, 3, 1, 0x00040009, Quests::kQuestRequestRewardFullSize);
            WriteRequestEntry(buf, 0, 1, 100, 20, 7);
            WriteRequestEntry(buf, 1, Quests::kQuestRequestTypeItem, 200, 1, 0, 0x33);

            WriteRewardEntry(buf, 0, 0x01, 0, 5000);
            WriteRewardEntry(buf, 1, static_cast<std::uint8_t>(Quests::kQuestRewardTypeRandomFlag |
                                                               Quests::kQuestRewardTypeItem),
                             300, 1, 0x77);
            WriteRewardEntry(buf, 2, 0x02, 0, 10000);

            // Shift by 1 byte to exercise unaligned reads under UBSan.
            std::vector<std::uint8_t> unaligned(buf.size() + 1, 0xEE);
            std::memcpy(unaligned.data() + 1, buf.data(), buf.size());
            const std::span<const std::uint8_t> view(unaligned.data() + 1, buf.size());

            Quests::ParsedQuestRequestReward parsed{};
            REQUIRE(Quests::TryParseQuestRequestRewardPacket(view, parsed));
            CHECK(parsed.questIndex == 0x00040009);
            CHECK(parsed.requestCount == 2);
            CHECK(parsed.generalRewardCount == 2);
            CHECK(parsed.randRewardCount == 1);
            CHECK(parsed.randGiveCount == 1);
            CHECK(parsed.rewards[0].type == 0x01);
            CHECK(parsed.rewards[0].value == 5000);
            CHECK(parsed.rewards[1].type == 0x02);
            CHECK(parsed.rewards[1].value == 10000);
            CHECK(parsed.rewards[2].type == Quests::kQuestRewardTypeItem);
            CHECK(parsed.rewards[2].index == 300);
            CHECK(parsed.rewards[2].itemInfo[0] == 0x77);
        }
    }

    TEST_CASE("OMU-10: rejected truncated frames preserve existing quest entry without deleting or creating items")
    {
        std::map<std::uint32_t, FakeQuestRequestReward> questMap;
        std::vector<FakeItem*>                          allocated;
        int                                             createCalls = 0;
        int                                             deleteCalls = 0;

        auto createItem = [&](std::span<const std::uint8_t> itemBytes) -> FakeItem* {
            ++createCalls;
            auto* item = new FakeItem{};
            std::memcpy(item->bytes.data(), itemBytes.data(), item->bytes.size());
            allocated.push_back(item);
            return item;
        };
        auto deleteItem = [&](FakeItem* item) {
            if (item == nullptr)
                return;
            ++deleteCalls;
            for (auto*& slot : allocated)
            {
                if (slot == item)
                    slot = nullptr;
            }
            delete item;
        };

        auto valid = MakeHeader(0x0C, 1, 1, 0, 99, Quests::kQuestRequestRewardFullSize);
        WriteRequestEntry(valid, 0, Quests::kQuestRequestTypeItem, 10, 1, 0, 0x11);
        WriteRewardEntry(valid, 0, Quests::kQuestRewardTypeItem, 20, 1, 0x22);

        REQUIRE(Quests::ApplyQuestRequestRewardPacket(questMap, valid, deleteItem, createItem));
        CHECK(createCalls == 2);
        CHECK(deleteCalls == 0);
        FakeItem* const originalReqItem = questMap[99].m_aRequest[0].m_pItem;
        FakeItem* const originalRewItem = questMap[99].m_aReward[0].m_pItem;
        REQUIRE(originalReqItem != nullptr);
        REQUIRE(originalRewItem != nullptr);

        // Truncated 12-byte frame and count > 5 frame for the same questIndex must not mutate state.
        const auto truncated = MakeHeader(0x0C, 2, 2, 0, 99);
        const auto badCount  = MakeHeader(0x1B, 6, 1, 0, 99, Quests::kQuestRequestRewardFullSize);
        CHECK_FALSE(Quests::ApplyQuestRequestRewardPacket(questMap, truncated, deleteItem, createItem));
        CHECK_FALSE(Quests::ApplyQuestRequestRewardPacket(questMap, badCount, deleteItem, createItem));
        CHECK(createCalls == 2);
        CHECK(deleteCalls == 0);
        CHECK(questMap[99].m_aRequest[0].m_pItem == originalReqItem);
        CHECK(questMap[99].m_aReward[0].m_pItem == originalRewItem);

        // Valid replacement frame cleans up old items and installs the new zero-count entry.
        const auto replacement = MakeHeader(0x1B, 0, 0, 0, 99);
        REQUIRE(Quests::ApplyQuestRequestRewardPacket(questMap, replacement, deleteItem, createItem));
        CHECK(deleteCalls == 2);
        CHECK(createCalls == 2);
        CHECK(questMap[99].m_byRequestCount == 1);
        CHECK(questMap[99].m_aRequest[0].m_pItem == nullptr);
        CHECK(questMap[99].m_aReward[0].m_pItem == nullptr);

        for (FakeItem* leftover : allocated)
            delete leftover;
    }
}
