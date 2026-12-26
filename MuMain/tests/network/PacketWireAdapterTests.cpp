// In-process contracts for known server responses and their naturally aligned legacy counterparts.
#include "stdafx.h"
#include "Network/Server/PacketWireAdapters.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string_view>

namespace
{
namespace Wire = Network::Server::Wire;

bool Check(bool condition, const char* message)
{
    if (!condition)
        std::fprintf(stderr, "Wire adapter: %s\n", message);
    return condition;
}

template<std::size_t N>
std::array<BYTE, N> Frame(BYTE head, BYTE type = 0xC1)
{
    static_assert(N <= 255);
    std::array<BYTE, N> bytes{type, static_cast<BYTE>(N), head};
    return bytes;
}

void PutU16(std::span<BYTE> bytes, std::size_t offset, std::uint16_t value)
{
    bytes[offset] = static_cast<BYTE>(value);
    bytes[offset + 1] = static_cast<BYTE>(value >> 8);
}

void PutU32(std::span<BYTE> bytes, std::size_t offset, std::uint32_t value)
{
    for (std::size_t index = 0; index < sizeof(value); ++index)
        bytes[offset + index] = static_cast<BYTE>(value >> (index * 8));
}

template<std::size_t N>
std::array<BYTE, N> C2Frame(BYTE head, BYTE type = 0xC2)
{
    static_assert(N >= 4 && N <= 65535);
    std::array<BYTE, N> bytes{type, static_cast<BYTE>(N >> 8), static_cast<BYTE>(N & 0xFF), head};
    return bytes;
}

template<std::size_t N, typename Reader>
bool CheckInvalidC2Frame(const std::array<BYTE, N>& bytes, Reader read, const char* name)
{
    alignas(std::uint32_t) std::array<BYTE, N + 1> storage{};
    std::copy(bytes.begin(), bytes.end(), storage.begin() + 1);
    const std::span<const BYTE> unaligned{storage.data() + 1, N};
    return Check(!read(unaligned), name);
}

template<typename Reader>
bool CheckMalformedC2List(BYTE head, BYTE otherHead, Reader read, const char* label)
{
    auto wrongType = C2Frame<9>(head, 0xC1);
    wrongType[4] = 1;
    auto wrongHead = C2Frame<9>(otherHead);
    wrongHead[4] = 1;
    auto badLength = C2Frame<9>(head);
    badLength[2] = 10;
    auto negativeCount = C2Frame<9>(head);
    negativeCount[4] = 1;
    PutU32(negativeCount, 5, 0xFFFFFFFFu);
    auto minNegativeCount = C2Frame<9>(head);
    minNegativeCount[4] = 1;
    PutU32(minNegativeCount, 5, 0x80000000u);
    auto overflowCount = C2Frame<9>(head);
    overflowCount[4] = 1;
    PutU32(overflowCount, 5, 0x7FFFFFFFu);
    auto truncatedHeader = C2Frame<8>(head);
    auto extraTrailingByte = C2Frame<10>(head);
    extraTrailingByte[4] = 1;
    return Check(!read(std::span<const BYTE>{}), label) &&
           CheckInvalidC2Frame(wrongType, read, label) &&
           CheckInvalidC2Frame(wrongHead, read, label) &&
           CheckInvalidC2Frame(badLength, read, label) &&
           CheckInvalidC2Frame(negativeCount, read, label) &&
           CheckInvalidC2Frame(minNegativeCount, read, label) &&
           CheckInvalidC2Frame(overflowCount, read, label) &&
           CheckInvalidC2Frame(truncatedHeader, read, label) &&
           CheckInvalidC2Frame(extraTrailingByte, read, label);
}

template<std::size_t N, typename Reader, typename Verify>
bool CheckFrame(const std::array<BYTE, N>& bytes, Reader read, Verify verify, const char* name)
{
    // The frame parser must work even when the caller's byte span has no POD alignment.
    alignas(std::uint32_t) std::array<BYTE, N + 1> storage{};
    std::copy(bytes.begin(), bytes.end(), storage.begin() + 1);
    const std::span<const BYTE> full{storage.data() + 1, N};
    const auto result = read(full);
    return Check(result && verify(*result), name) &&
           Check(!read(full.first(N - 1)), "partial span did not respect declared frame size");
}

template<std::size_t N>
std::array<BYTE, N> CastleNpcFrame(BYTE sub, std::size_t numberOffset)
{
    auto bytes = Frame<N>(0xB2);
    bytes[3] = sub;
    bytes[4] = 1;
    PutU32(bytes, numberOffset, 277);
    PutU32(bytes, numberOffset + 4, 18);
    return bytes;
}

bool BuyContract()
{
    const auto verify = [](const PMSG_ANS_NPCBUY& packet) {
        return packet.Header.Header.HeadCode == 0xB2 && packet.Header.SubCode == 0x05 &&
               packet.btResult == 1 && packet.iNpcNumber == 277 && packet.iNpcIndex == 18;
    };
    return CheckFrame(CastleNpcFrame<13>(0x05, 5), Wire::ReadCastleNpcBuy, verify, "packed buy") &&
           CheckFrame(CastleNpcFrame<16>(0x05, 8), Wire::ReadCastleNpcBuy, verify, "legacy buy");
}

bool RepairContract()
{
    auto packed = CastleNpcFrame<21>(0x06, 5);
    PutU32(packed, 13, 123456);
    PutU32(packed, 17, 234567);
    auto legacy = CastleNpcFrame<24>(0x06, 8);
    PutU32(legacy, 16, 123456);
    PutU32(legacy, 20, 234567);
    const auto verify = [](const PMSG_ANS_NPCREPAIR& packet) {
        return packet.btResult == 1 && packet.iNpcNumber == 277 && packet.iNpcIndex == 18 &&
               packet.iNpcHP == 123456 && packet.iNpcMaxHP == 234567;
    };
    return CheckFrame(packed, Wire::ReadCastleNpcRepair, verify, "packed repair") &&
           CheckFrame(legacy, Wire::ReadCastleNpcRepair, verify, "legacy repair") &&
           Check(!Wire::ReadCastleNpcUpgrade(packed), "a repair response entered the upgrade adapter");
}

bool UpgradeContract()
{
    auto packed = CastleNpcFrame<21>(0x07, 5);
    PutU32(packed, 13, 1);
    PutU32(packed, 17, 5);
    auto legacy = CastleNpcFrame<24>(0x07, 8);
    PutU32(legacy, 16, 1);
    PutU32(legacy, 20, 5);
    const auto verify = [](const PMSG_ANS_NPCUPGRADE& packet) {
        return packet.btResult == 1 && packet.iNpcNumber == 277 && packet.iNpcIndex == 18 &&
               packet.iNpcUpType == 1 && packet.iNpcUpValue == 5;
    };
    return CheckFrame(packed, Wire::ReadCastleNpcUpgrade, verify, "packed upgrade") &&
           CheckFrame(legacy, Wire::ReadCastleNpcUpgrade, verify, "legacy upgrade");
}

bool CrownContract()
{
    auto packed = Frame<9>(0xB2);
    packed[3] = 0x15;
    PutU32(packed, 5, 45555);
    auto legacy = Frame<12>(0xB2);
    legacy[3] = 0x15;
    PutU32(legacy, 8, 45555);
    const auto verify = [](const PRECEIVE_CROWN_STATE& packet) {
        return packet.m_Header.m_bySubCode == 0x15 && packet.m_byCrownState == 0 &&
               packet.m_dwCrownAccessTime == 45555;
    };
    return CheckFrame(packed, Wire::ReadCrownAccess, verify, "packed crown") &&
           CheckFrame(legacy, Wire::ReadCrownAccess, verify, "legacy crown");
}

template<std::size_t N>
std::array<BYTE, N> HuntFrame(std::size_t priceOffset)
{
    auto bytes = Frame<N>(0xB9);
    bytes[3] = 0x03;
    bytes[4] = bytes[5] = 1;
    PutU32(bytes, priceOffset, 30'000);
    PutU32(bytes, priceOffset + 4, 90'000);
    PutU32(bytes, priceOffset + 8, 1'000);
    return bytes;
}

bool HuntContract()
{
    const auto verify = [](const PRECEIVE_CASTLE_HUNTZONE_INFO& packet) {
        return packet.m_byResult == 1 && packet.m_byEnable == 1 && packet.m_iCurrPrice == 30'000 &&
               packet.m_iMaxPrice == 90'000 && packet.m_iUnitPrice == 1'000;
    };
    return CheckFrame(HuntFrame<18>(6), Wire::ReadHuntZone, verify, "packed hunting guard") &&
           CheckFrame(HuntFrame<20>(8), Wire::ReadHuntZone, verify, "legacy hunting guard");
}

constexpr std::string_view Sender = "HeroSender";
constexpr std::string_view Timestamp = "2026-12-09 15:23:45";
constexpr std::string_view PackedSubject = "12345678901234567890123456789012";
constexpr std::string_view LegacySubject = "123456789012345678901234567890123456789012345678901234567890";

template<std::size_t N>
std::array<BYTE, N> LetterFrame(std::string_view subject)
{
    auto bytes = Frame<N>(0xC6, 0xC3);
    PutU16(bytes, 4, 1025);
    std::copy(Sender.begin(), Sender.end(), bytes.begin() + 6);
    std::copy(Timestamp.begin(), Timestamp.end(), bytes.begin() + 16);
    std::copy(subject.begin(), subject.end(), bytes.begin() + 46);
    bytes[46 + subject.size()] = 2;
    return bytes;
}

bool LetterFields(const FS_LETTER_ALERT& packet, std::string_view subject)
{
    const auto actualSubject = std::string_view(packet.Subject, sizeof(packet.Subject));
    const auto suffix = actualSubject.substr(subject.size());
    return packet.Header.Code == 0xC3 && packet.Index == 1025 && packet.Read == 2 &&
           std::string_view(packet.Name, sizeof(packet.Name)) == Sender &&
           std::string_view(packet.Date, sizeof(packet.Date)) == "2026-12-09" && packet.Separator == ' ' &&
           std::string_view(packet.Time, sizeof(packet.Time)) == "15:23:45" && actualSubject.starts_with(subject) &&
           std::all_of(suffix.begin(), suffix.end(), [](char item) { return item == '\0'; });
}

bool LetterContract()
{
    const auto packedCheck = [](const FS_LETTER_ALERT& packet) { return LetterFields(packet, PackedSubject); };
    const auto legacyCheck = [](const FS_LETTER_ALERT& packet) { return LetterFields(packet, LegacySubject); };
    return CheckFrame(LetterFrame<79>(PackedSubject), Wire::ReadLetter, packedCheck, "32-byte packed subject") &&
           CheckFrame(LetterFrame<107>(LegacySubject), Wire::ReadLetter, legacyCheck, "60-byte legacy subject") &&
           CheckFrame(LetterFrame<108>(LegacySubject), Wire::ReadLetter, legacyCheck, "legacy letter tail padding");
}

bool GuildRelationshipContract()
{
    const std::array<BYTE, 7> packed{0xC1, 7, 0xE5, 2, 1, 0x01, 0x04};
    auto legacy = Frame<14>(0xE5);
    PutU32(legacy, 4, 2);
    PutU32(legacy, 8, 1);
    legacy[12] = 0x01;
    legacy[13] = 0x04;
    const auto verify = [](const PMSG_GUILD_RELATIONSHIP& packet) {
        return packet.byRelationShipType == GuildRelationshipType::Hostility &&
               packet.byRequestType == GuildRequestType::Join &&
               packet.byTargetUserIndexH == 0x01 && packet.byTargetUserIndexL == 0x04;
    };
    return CheckFrame(packed, Wire::ReadGuildRelationship, verify, "packed guild relationship") &&
           CheckFrame(legacy, Wire::ReadGuildRelationship, verify, "legacy guild relationship");
}

bool TempleSkillContract()
{
    auto packed = Frame<11>(0xBF);
    packed[3] = 2;
    packed[4] = 1;
    packed[5] = 0x01;
    packed[6] = 0x23;
    PutU16(packed, 7, 277);
    PutU16(packed, 9, 18);
    auto legacy = Frame<12>(0xBF);
    std::copy_n(packed.begin() + 3, 4, legacy.begin() + 3);
    PutU16(legacy, 8, 277);
    PutU16(legacy, 10, 18);
    const auto verify = [](const PMSG_CURSED_TEMPLE_USE_MAGIC_RESULT& packet) {
        return packet.MagicResult == 1 && packet.MagicH == 0x01 && packet.MagicL == 0x23
            && packet.wSourceObjIndex == 277 && packet.wTargetObjIndex == 18;
    };
    return CheckFrame(packed, Wire::ReadTempleSkill, verify, "current skill reply")
        && CheckFrame(legacy, Wire::ReadTempleSkill, verify, "legacy skill reply");
}

template<std::size_t PartyCount>
std::array<BYTE, 14 + PartyCount * 5> TempleStateFrame(BYTE type = 0xC1)
{
    auto bytes = Frame<14 + PartyCount * 5>(0xBF, type);
    bytes[3] = 0x01;
    PutU16(bytes, 4, 420);
    PutU16(bytes, 6, 0x0345);
    bytes[8] = 171;
    bytes[9] = 89;
    bytes[10] = 3;
    bytes[11] = 2;
    bytes[12] = 0;
    bytes[13] = static_cast<BYTE>(PartyCount);
    for (std::size_t i = 0; i < PartyCount; ++i)
    {
        const std::size_t offset = 14 + i * 5;
        PutU16(bytes, offset, static_cast<std::uint16_t>(1000 + i));
        bytes[offset + 2] = static_cast<BYTE>(45 + (i % 2));
        bytes[offset + 3] = static_cast<BYTE>(120 + i * 3);
        bytes[offset + 4] = static_cast<BYTE>(60 + i * 4);
    }
    return bytes;
}

bool VerifyTempleState(const Wire::TempleStateUpdate& update, std::size_t expectedCount)
{
    const auto& header = update.header;
    if (header.h.m_Header.HeadCode != 0xBF || header.h.m_bySubCode != 0x01 || header.wRemainSec != 420 ||
        header.btUserIndex != 0x0345 || header.btX != 171 || header.btY != 89 ||
        header.btAlliedPoint != 3 || header.btIllusionPoint != 2 || header.btMyTeam != 0 ||
        header.btPartyCount != expectedCount || update.partyCount != expectedCount)
        return false;
    const auto members = update.PartyMembers();
    if (members.size() != expectedCount)
        return false;
    for (std::size_t i = 0; i < expectedCount; ++i)
    {
        if (members[i].wPartyUserIndex != static_cast<WORD>(1000 + i) ||
            members[i].byMapNumber != static_cast<BYTE>(45 + (i % 2)) ||
            members[i].btX != static_cast<BYTE>(120 + i * 3) ||
            members[i].btY != static_cast<BYTE>(60 + i * 4))
            return false;
    }
    return true;
}

bool TempleStateContract()
{
    auto truncated = Frame<23>(0xBF);
    truncated[3] = 0x01;
    truncated[13] = 2;
    auto tooMany = Frame<44>(0xBF);
    tooMany[3] = 0x01;
    tooMany[13] = 6;
    auto wrongSub = TempleStateFrame<1>();
    wrongSub[3] = 0x02;
    return CheckFrame(TempleStateFrame<0>(), Wire::ReadTempleState,
                      [](const Wire::TempleStateUpdate& u) { return VerifyTempleState(u, 0); },
                      "illusion temple state 0 party") &&
           CheckFrame(TempleStateFrame<1>(), Wire::ReadTempleState,
                      [](const Wire::TempleStateUpdate& u) { return VerifyTempleState(u, 1); },
                      "illusion temple state 1 party") &&
           CheckFrame(TempleStateFrame<5>(), Wire::ReadTempleState,
                      [](const Wire::TempleStateUpdate& u) { return VerifyTempleState(u, 5); },
                      "illusion temple state 5 party") &&
           CheckFrame(TempleStateFrame<1>(0xC3), Wire::ReadTempleState,
                      [](const Wire::TempleStateUpdate& u) { return VerifyTempleState(u, 1); },
                      "illusion temple state C3 header") &&
           Check(!Wire::ReadTempleState(truncated), "truncated temple state accepted") &&
           Check(!Wire::ReadTempleState(tooMany), "out-of-range party count accepted") &&
           Check(!Wire::ReadTempleState(wrongSub), "wrong subcode accepted for temple state");
}

struct ExpectedTemplePlayer
{
    std::string_view name;
    BYTE mapNumber;
    BYTE team;
    BYTE classCode;
    std::uint32_t addedExp;
};

constexpr std::array<ExpectedTemplePlayer, 3> SampleTemplePlayers{{
    {"Knight0001", 45, 0, 16, 1'234'567u},
    {"ElfHero", 45, 1, 32, 890'123u},
    {"Wizard9", 46, 0, 0, 45'000u},
}};

template<std::size_t PlayerCount>
std::array<BYTE, 10 + PlayerCount * 17> TempleResultFrame(BYTE type = 0xC1)
{
    auto bytes = Frame<10 + PlayerCount * 17>(0xBF, type);
    bytes[3] = 0x04;
    bytes[4] = 4;
    bytes[5] = 2;
    bytes[6] = static_cast<BYTE>(PlayerCount);
    bytes[7] = 0xAA;
    bytes[8] = 0xBB;
    bytes[9] = 0xCC;
    for (std::size_t i = 0; i < PlayerCount; ++i)
    {
        const auto& src = SampleTemplePlayers[i];
        const std::size_t offset = 10 + i * 17;
        std::copy(src.name.begin(), src.name.end(), bytes.begin() + offset);
        bytes[offset + 10] = src.mapNumber;
        bytes[offset + 11] = src.team;
        bytes[offset + 12] = src.classCode;
        PutU32(bytes, offset + 13, src.addedExp);
    }
    return bytes;
}

bool VerifyTempleResult(const Wire::TempleResultUpdate& update, std::size_t expectedCount)
{
    if (update.header.h.m_Header.HeadCode != 0xBF || update.header.h.m_bySubCode != 0x04 ||
        update.header.btAlliedPoint != 4 || update.header.btIllusionPoint != 2 ||
        update.header.btUserCount != expectedCount || update.playerCount != expectedCount)
        return false;
    const auto players = update.Players();
    if (players.size() != expectedCount)
        return false;
    for (std::size_t i = 0; i < expectedCount; ++i)
    {
        const auto& expected = SampleTemplePlayers[i];
        const auto actualName = std::string_view(players[i].GameId, sizeof(players[i].GameId));
        const auto suffix = actualName.substr(expected.name.size());
        if (!actualName.starts_with(expected.name) ||
            !std::all_of(suffix.begin(), suffix.end(), [](char c) { return c == '\0'; }) ||
            players[i].byMapNumber != expected.mapNumber || players[i].btTeam != expected.team ||
            static_cast<BYTE>(players[i].btClass) != expected.classCode ||
            static_cast<std::uint32_t>(players[i].nAddExp) != expected.addedExp)
            return false;
    }
    return true;
}

bool TempleResultContract()
{
    auto shortHeader = Frame<7>(0xBF);
    shortHeader[3] = 0x04;
    auto truncated = Frame<43>(0xBF);
    truncated[3] = 0x04;
    truncated[6] = 2;
    auto tooMany = Frame<255>(0xBF);
    tooMany[3] = 0x04;
    tooMany[6] = 15;
    auto wrongSub = TempleResultFrame<1>();
    wrongSub[3] = 0x01;
    return CheckFrame(TempleResultFrame<0>(), Wire::ReadTempleResult,
                      [](const Wire::TempleResultUpdate& u) { return VerifyTempleResult(u, 0); },
                      "illusion temple result 0 players") &&
           CheckFrame(TempleResultFrame<3>(), Wire::ReadTempleResult,
                      [](const Wire::TempleResultUpdate& u) { return VerifyTempleResult(u, 3); },
                      "illusion temple result 3 players") &&
           CheckFrame(TempleResultFrame<1>(0xC3), Wire::ReadTempleResult,
                      [](const Wire::TempleResultUpdate& u) { return VerifyTempleResult(u, 1); },
                      "illusion temple result C3 header") &&
           Check(!Wire::ReadTempleResult(shortHeader), "7-byte short result header accepted") &&
           Check(!Wire::ReadTempleResult(truncated), "truncated temple result accepted") &&
           Check(!Wire::ReadTempleResult(tooMany), "out-of-range player count accepted") &&
           Check(!Wire::ReadTempleResult(wrongSub), "wrong subcode accepted for temple result");
}

bool SoccerTimeContract()
{
    auto packed = Frame<6>(0xF3);
    packed[3] = 0x22;
    PutU16(packed, 4, 300);
    auto legacy = Frame<8>(0xF3);
    legacy[3] = 0x22;
    legacy[4] = 2;
    PutU16(legacy, 6, 300);
    return CheckFrame(packed, Wire::ReadSoccerTime, [](const Wire::SoccerTimeUpdate& packet) {
               return packet.seconds == 300 && !packet.legacyType;
           }, "packed soccer update has time only") &&
           CheckFrame(legacy, Wire::ReadSoccerTime, [](const Wire::SoccerTimeUpdate& packet) {
               return packet.seconds == 300 && packet.legacyType == 2;
           }, "legacy soccer update includes type");
}

bool VerifyNpcListTwoEntries(const Wire::CastleSiegeNpcList& list)
{
    if (list.result != 1 || list.entries.size() != 2)
        return false;
    const auto& first = list.entries[0];
    const auto& second = list.entries[1];
    return first.iNpcNumber == 277 && first.iNpcIndex == 1 && first.iNpcDfLevel == 2 &&
           first.iNpcRgLevel == 3 && first.iNpcMaxHp == 1900000 && first.iNpcHp == 1500000 &&
           first.btNpcX == 112 && first.btNpcY == 161 && first.btNpcLive == 1 &&
           second.iNpcNumber == 283 && second.iNpcIndex == 4 && second.iNpcDfLevel == 1 &&
           second.iNpcRgLevel == 0 && second.iNpcMaxHp == 2500000 && second.iNpcHp == 0 &&
           second.btNpcX == 93 && second.btNpcY == 204 && second.btNpcLive == 0;
}

bool CastleSiegeNpcListContract()
{
    // Ground-truth byte vectors emitted by OpenMU ServerToClientPacketsRef.cs (CastleSiegeNpcListRef).
    const std::array<BYTE, 9> packedEmpty{0xC2, 0x00, 0x09, 0xB3, 0x01, 0x00, 0x00, 0x00, 0x00};
    const std::array<BYTE, 9> packedEmptyC4{0xC4, 0x00, 0x09, 0xB3, 0x02, 0x00, 0x00, 0x00, 0x00};
    const std::array<BYTE, 63> packedTwo{
        0xC2, 0x00, 0x3F, 0xB3, 0x01, 0x02, 0x00, 0x00, 0x00,
        0x15, 0x01, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00,
        0xE0, 0xFD, 0x1C, 0x00, 0x60, 0xE3, 0x16, 0x00, 0x70, 0xA1, 0x01,
        0x1B, 0x01, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0xA0, 0x25, 0x26, 0x00, 0x00, 0x00, 0x00, 0x00, 0x5D, 0xCC, 0x00};
    auto legacyEmpty = C2Frame<12>(0xB3);
    legacyEmpty[4] = 1;
    auto legacyTwo = C2Frame<68>(0xB3);
    legacyTwo[4] = 1;
    PutU32(legacyTwo, 8, 2);
    std::copy_n(packedTwo.begin() + 9, 27, legacyTwo.begin() + 12);
    std::copy_n(packedTwo.begin() + 36, 27, legacyTwo.begin() + 40);
    auto truncatedEntry = C2Frame<35>(0xB3);
    truncatedEntry[4] = 1;
    PutU32(truncatedEntry, 5, 1);
    const auto verifyEmpty = [](BYTE expectedResult) {
        return [expectedResult](const Wire::CastleSiegeNpcList& list) {
            return list.result == expectedResult && list.entries.empty();
        };
    };
    return CheckFrame(packedEmpty, Wire::ReadCastleSiegeNpcList, verifyEmpty(1), "0xB3 packed empty") &&
           CheckFrame(packedEmptyC4, Wire::ReadCastleSiegeNpcList, verifyEmpty(2), "0xB3 C4 empty") &&
           CheckFrame(packedTwo, Wire::ReadCastleSiegeNpcList, VerifyNpcListTwoEntries, "0xB3 packed two") &&
           CheckFrame(legacyEmpty, Wire::ReadCastleSiegeNpcList, verifyEmpty(1), "0xB3 legacy empty") &&
           CheckFrame(legacyTwo, Wire::ReadCastleSiegeNpcList, VerifyNpcListTwoEntries, "0xB3 legacy two") &&
           CheckInvalidC2Frame(truncatedEntry, Wire::ReadCastleSiegeNpcList, "0xB3 truncated entry") &&
           CheckMalformedC2List(0xB3, 0xB4, Wire::ReadCastleSiegeNpcList, "0xB3 malformed");
}

bool VerifyRegisteredGuildTwoEntries(const Wire::CastleSiegeRegisteredGuildList& list)
{
    if (list.result != 1 || list.entries.size() != 2)
        return false;
    const auto& first = list.entries[0];
    const auto& second = list.entries[1];
    return std::string_view(first.guildName.data(), 7) == "Knights" && first.guildName[7] == '\0' &&
           first.markCount == 0x01020304u && first.isGiveUp == 0 && first.seqNum == 1 &&
           std::string_view(second.guildName.data(), second.guildName.size()) == "Dragons8" &&
           second.markCount == 258u && second.isGiveUp == 1 && second.seqNum == 2;
}

bool CastleSiegeRegisteredGuildListContract()
{
    // Ground-truth byte vectors emitted by OpenMU ServerToClientPacketsRef.cs (CastleSiegeRegisteredGuildListRef).
    const std::array<BYTE, 9> packedEmpty{0xC2, 0x00, 0x09, 0xB4, 0x01, 0x00, 0x00, 0x00, 0x00};
    const std::array<BYTE, 37> packedTwo{
        0xC2, 0x00, 0x25, 0xB4, 0x01, 0x02, 0x00, 0x00, 0x00,
        0x4B, 0x6E, 0x69, 0x67, 0x68, 0x74, 0x73, 0x00, 0x01, 0x02, 0x03, 0x04, 0x00, 0x01,
        0x44, 0x72, 0x61, 0x67, 0x6F, 0x6E, 0x73, 0x38, 0x00, 0x00, 0x01, 0x02, 0x01, 0x02};
    auto legacyEmpty = C2Frame<12>(0xB4);
    legacyEmpty[4] = 1;
    auto legacyTwo = C2Frame<40>(0xB4);
    legacyTwo[4] = 1;
    PutU32(legacyTwo, 8, 2);
    std::copy_n(packedTwo.begin() + 9, 28, legacyTwo.begin() + 12);
    auto truncatedEntry = C2Frame<22>(0xB4);
    truncatedEntry[4] = 1;
    PutU32(truncatedEntry, 5, 1);
    const auto verifyEmpty = [](const Wire::CastleSiegeRegisteredGuildList& list) {
        return list.result == 1 && list.entries.empty();
    };
    return CheckFrame(packedEmpty, Wire::ReadCastleSiegeRegisteredGuildList, verifyEmpty, "0xB4 packed empty") &&
           CheckFrame(packedTwo, Wire::ReadCastleSiegeRegisteredGuildList, VerifyRegisteredGuildTwoEntries,
                      "0xB4 packed two") &&
           CheckFrame(legacyEmpty, Wire::ReadCastleSiegeRegisteredGuildList, verifyEmpty, "0xB4 legacy empty") &&
           CheckFrame(legacyTwo, Wire::ReadCastleSiegeRegisteredGuildList, VerifyRegisteredGuildTwoEntries,
                      "0xB4 legacy two") &&
           CheckInvalidC2Frame(truncatedEntry, Wire::ReadCastleSiegeRegisteredGuildList, "0xB4 truncated entry") &&
           CheckMalformedC2List(0xB4, 0xB5, Wire::ReadCastleSiegeRegisteredGuildList, "0xB4 malformed");
}

bool VerifyGuildListTwoEntries(const Wire::CastleSiegeGuildList& list)
{
    if (list.result != 1 || list.entries.size() != 2)
        return false;
    const auto& first = list.entries[0];
    const auto& second = list.entries[1];
    return first.joinSide == 1 && first.guildInvolved == 1 &&
           std::string_view(first.guildName.data(), 7) == "Defend1" && first.guildName[7] == '\0' &&
           first.score == 0x00010203 &&
           second.joinSide == 2 && second.guildInvolved == 0 &&
           std::string_view(second.guildName.data(), second.guildName.size()) == "Attack99" &&
           second.score == 420;
}

bool CastleSiegeGuildListContract()
{
    // Ground-truth byte vectors emitted by OpenMU ServerToClientPacketsRef.cs (CastleSiegeGuildListRef).
    const std::array<BYTE, 9> packedEmpty{0xC2, 0x00, 0x09, 0xB5, 0x01, 0x00, 0x00, 0x00, 0x00};
    const std::array<BYTE, 37> packedTwo{
        0xC2, 0x00, 0x25, 0xB5, 0x01, 0x02, 0x00, 0x00, 0x00,
        0x01, 0x01, 0x44, 0x65, 0x66, 0x65, 0x6E, 0x64, 0x31, 0x00, 0x03, 0x02, 0x01, 0x00,
        0x02, 0x00, 0x41, 0x74, 0x74, 0x61, 0x63, 0x6B, 0x39, 0x39, 0xA4, 0x01, 0x00, 0x00};
    auto legacyEmpty = C2Frame<12>(0xB5);
    legacyEmpty[4] = 1;
    auto legacyTwo = C2Frame<44>(0xB5);
    legacyTwo[4] = 1;
    PutU32(legacyTwo, 8, 2);
    std::copy_n(packedTwo.begin() + 9, 10, legacyTwo.begin() + 12);
    PutU32(legacyTwo, 24, 0x00010203u);
    std::copy_n(packedTwo.begin() + 23, 10, legacyTwo.begin() + 28);
    PutU32(legacyTwo, 40, 420u);
    auto truncatedEntry = C2Frame<22>(0xB5);
    truncatedEntry[4] = 1;
    PutU32(truncatedEntry, 5, 1);
    const auto verifyEmpty = [](const Wire::CastleSiegeGuildList& list) {
        return list.result == 1 && list.entries.empty();
    };
    return CheckFrame(packedEmpty, Wire::ReadCastleSiegeGuildList, verifyEmpty, "0xB5 packed empty") &&
           CheckFrame(packedTwo, Wire::ReadCastleSiegeGuildList, VerifyGuildListTwoEntries, "0xB5 packed two") &&
           CheckFrame(legacyEmpty, Wire::ReadCastleSiegeGuildList, verifyEmpty, "0xB5 legacy empty") &&
           CheckFrame(legacyTwo, Wire::ReadCastleSiegeGuildList, VerifyGuildListTwoEntries, "0xB5 legacy two") &&
           CheckInvalidC2Frame(truncatedEntry, Wire::ReadCastleSiegeGuildList, "0xB5 truncated entry") &&
           CheckMalformedC2List(0xB5, 0xB3, Wire::ReadCastleSiegeGuildList, "0xB5 malformed");
}
}

int main()
{
    const bool valid = BuyContract() && RepairContract() && UpgradeContract() && CrownContract() &&
                       HuntContract() && LetterContract() && GuildRelationshipContract() &&
                       SoccerTimeContract() && TempleSkillContract() && TempleStateContract() &&
                       TempleResultContract() && CastleSiegeNpcListContract() &&
                       CastleSiegeRegisteredGuildListContract() && CastleSiegeGuildListContract();
    if (valid)
        std::puts("14 wire layouts: packed, legacy, and span bounds verified");
    return valid ? 0 : 1;
}
