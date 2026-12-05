// 编年史网络适配：把导演输入编码成请求，把相同请求的分页还原到对应栏目。
// Reader::Request、Receive、Reset 是会话入口；UTF-8 限额以字节计。
// C2 长度为大端，故事序号与分页序号为小端。0 不用作请求号。
// 错页会清空会话；错序的提示或面板只拒收，不丢失已显示内容。
// 只有收到完整面板才一次替换；字符边界检查也用于输入框裁切。
#include "ChronicleReader.h"
#include "PacketFields.h"

#include <algorithm>

namespace Network::Chronicle
{
namespace
{
using PacketFields::Bytes;
constexpr std::uint8_t Wide = 0xC2;
constexpr std::uint8_t Version = 1;
constexpr std::uint8_t Command = 1;
constexpr std::uint8_t Page = 2;
constexpr std::uint8_t CueFrame = 3;
constexpr std::uint8_t PanelFrame = 4;
constexpr std::size_t IdOffset = 6;
constexpr std::size_t PageOffset = 10;
constexpr std::size_t LastPageOffset = 12;
constexpr std::size_t PanelFieldBytes = 240;
constexpr std::size_t PanelFields = 3;
constexpr std::size_t PanelBytes = PanelFields * PanelFieldBytes + PanelFields - 1;

std::string_view TrimSpaces(std::string_view text)
{
    const auto first = text.find_first_not_of(' ');
    if (first == std::string_view::npos)
        return {};
    const auto last = text.find_last_not_of(' ');
    return text.substr(first, last - first + 1);
}

bool CommandIs(std::string_view verb, std::string_view lower)
{
    const auto equalsLowerAscii = [](char input, char expected) {
        if (input >= 'A' && input <= 'Z')
            return input - 'A' + 'a' == expected;
        return input == expected;
    };
    return std::equal(verb.begin(), verb.end(), lower.begin(), lower.end(), equalsLowerAscii);
}

struct Destination
{
    Feed feed;
    bool startsTimeline;
};

Destination Route(std::string_view request)
{
    if (request.starts_with('@'))
    {
        const auto delimiter = request.find(' ');
        if (delimiter == std::string_view::npos)
            return {Feed::Journal, false};
        request.remove_prefix(delimiter + 1);
    }

    request = TrimSpaces(request);
    const auto split = request.find(' ');
    const auto verb = request.substr(0, split);
    if (CommandIs(verb, "models") || CommandIs(verb, "reload") || CommandIs(verb, "online") ||
        CommandIs(verb, "offline"))
        return {Feed::Models, false};

    std::string_view arguments;
    if (split != std::string_view::npos)
        arguments = TrimSpaces(request.substr(split + 1));
    const bool directsCompanion = CommandIs(verb, "companion") && (arguments == "escort" || arguments == "hold");
    if (CommandIs(verb, "audience") || CommandIs(verb, "perform") || directsCompanion)
        return {Feed::Company, false};

    const bool startsTimeline = CommandIs(verb, "classic") || CommandIs(verb, "new") || CommandIs(verb, "start");
    return {Feed::Journal, startsTimeline};
}

unsigned SequenceBytes(std::uint8_t first)
{
    if (first != 0 && first < 0x80)
        return 1;
    if (first >= 0xC2 && first <= 0xDF)
        return 2;
    if (first >= 0xE0 && first <= 0xEF)
        return 3;
    if (first >= 0xF0 && first <= 0xF4)
        return 4;
    return 0;
}

bool IsScalar(std::string_view sequence)
{
    const auto size = sequence.size();
    const auto first = static_cast<std::uint8_t>(sequence.front());
    if (size == 1)
        return true;

    std::uint32_t scalar = first & (0x7Fu >> size);
    for (std::size_t index = 1; index < size; ++index)
    {
        const auto next = static_cast<std::uint8_t>(sequence[index]);
        if ((next & 0xC0) != 0x80)
            return false;
        scalar = (scalar << 6) | (next & 0x3F);
    }

    if ((size == 3 && scalar < 0x800) || (size == 4 && scalar < 0x10000))
        return false;
    const bool surrogate = scalar >= 0xD800 && scalar <= 0xDFFF;
    return !surrogate && scalar <= 0x10FFFF;
}

bool MatchesSinglePart(Bytes packet, std::uint32_t expectedId)
{
    if (expectedId == 0 || PacketFields::Little32(packet, IdOffset) != expectedId)
        return false;
    return PacketFields::Little16(packet, PageOffset) == 0 && packet[LastPageOffset] == 1 &&
           PacketFields::MatchesWideLength(packet);
}

std::string_view Payload(Bytes packet)
{
    const auto bytes = packet.subspan(Header);
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

bool ParsePanel(std::string_view remaining, std::array<std::string, PanelFields>& fields)
{
    for (std::size_t index = 0; index < fields.size(); ++index)
    {
        const auto split = remaining.find('\n');
        const bool hasNext = split != std::string_view::npos;
        if (hasNext != (index + 1 < fields.size()))
            return false;
        const auto field = remaining.substr(0, split);
        if (field.empty() || SafePrefix(field, PanelFieldBytes) != field.size() ||
            field.find('\r') != std::string_view::npos)
            return false;
        fields[index] = field;
        if (hasNext)
            remaining.remove_prefix(split + 1);
    }
    return true;
}
}

std::size_t SafePrefix(std::string_view value, std::size_t maximum)
{
    const auto bound = (std::min)(maximum, value.size());
    std::size_t validatedBytes = 0;
    while (validatedBytes < bound)
    {
        const auto size = SequenceBytes(static_cast<std::uint8_t>(value[validatedBytes]));
        if (size == 0 || size > bound - validatedBytes)
            break;
        if (!IsScalar(value.substr(validatedBytes, size)))
            break;
        validatedBytes += size;
    }
    return validatedBytes;
}

std::vector<std::uint8_t> Reader::Request(std::string_view command)
{
    const auto size = SafePrefix(command, MaxRequest);
    if (size == 0 || size != command.size())
        return {}; // A truncated command could mean something different.

    const auto destination = Route(command);
    if (destination.startsTimeline)
        Reset();
    active_ = destination.feed;
    text_[static_cast<std::size_t>(active_)].clear();
    if (active_ == Feed::Journal)
        cue_.clear();
    next_ = 0;
    lastCompleted_ = 0;
    ++revision_;
    if (++serial_ == 0)
        ++serial_;
    pending_ = serial_;

    std::vector<std::uint8_t> packet(Header + size, 0);
    packet[0] = Wide;
    packet[1] = static_cast<std::uint8_t>(packet.size() >> 8);
    packet[2] = static_cast<std::uint8_t>(packet.size());
    packet[3] = Code;
    packet[4] = Version;
    packet[5] = Command;
    packet[LastPageOffset] = 1;
    for (unsigned index = 0; index < sizeof(pending_); ++index)
        packet[IdOffset + index] = static_cast<std::uint8_t>(pending_ >> (8 * index));
    std::copy(command.begin(), command.end(), packet.begin() + Header);
    return packet;
}

bool Reader::Receive(Bytes packet)
{
    if (packet.size() < Header || packet[0] != Wide || packet[3] != Code || packet[4] != Version)
        return false;

    if (packet[5] == PanelFrame)
    {
        if (packet.size() > Header + PanelBytes || !MatchesSinglePart(packet, pending_))
            return false;
        std::array<std::string, PanelFields> parsed;
        if (!ParsePanel(Payload(packet), parsed))
            return false;
        panel_ = std::move(parsed);
        ++revision_;
        return true;
    }

    if (packet.size() > Header + PageBytes)
        return false;
    const auto body = Payload(packet);
    if (packet[5] == CueFrame)
    {
        if (pending_ != 0 || !MatchesSinglePart(packet, lastCompleted_) || SafePrefix(body, body.size()) != body.size())
            return false;
        cue_.assign(body);
        ++revision_;
        return true;
    }

    if (packet[5] != Page || pending_ == 0 || PacketFields::Little32(packet, IdOffset) != pending_)
        return false;

    const auto part = PacketFields::Little16(packet, PageOffset);
    const auto finalFlag = packet[LastPageOffset];
    const bool validOrder = part == next_ && part < MaxPages;
    const bool validEnd = finalFlag <= 1 && (part + 1u != MaxPages || finalFlag == 1);
    if (!validOrder || !validEnd || !PacketFields::MatchesWideLength(packet) ||
        SafePrefix(body, body.size()) != body.size())
    {
        Reset();
        return false;
    }

    text_[static_cast<std::size_t>(active_)].append(body);
    ++next_;
    ++revision_;
    if (finalFlag)
    {
        lastCompleted_ = pending_;
        pending_ = 0;
    }
    return true;
}

void Reader::Reset()
{
    pending_ = 0;
    lastCompleted_ = 0;
    next_ = 0;
    active_ = Feed::Journal;
    text_ = {};
    cue_.clear();
    panel_ = {};
    ++revision_;
    ++epoch_;
}

Reader& Journal()
{
    static Reader reader;
    return reader;
}
}
