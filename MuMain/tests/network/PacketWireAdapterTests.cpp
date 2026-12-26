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
}

int main()
{
    const bool valid = BuyContract() && RepairContract() && UpgradeContract() && CrownContract() &&
                       HuntContract() && LetterContract() && GuildRelationshipContract() &&
                       SoccerTimeContract() && TempleSkillContract() && TempleStateContract() &&
                       TempleResultContract();
    if (valid)
        std::puts("11 wire layouts: packed, legacy, and span bounds verified");
    return valid ? 0 : 1;
}
