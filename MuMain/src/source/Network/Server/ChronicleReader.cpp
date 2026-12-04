#include "ChronicleReader.h"
#include <algorithm>

namespace Network::Chronicle
{
namespace
{
constexpr std::uint8_t Wide = 0xC2, Version = 1, Command = 1, Page = 2;
std::uint32_t ReadId(std::span<const std::uint8_t> b)
{
    return std::uint32_t(b[6]) | (std::uint32_t(b[7]) << 8) | (std::uint32_t(b[8]) << 16) | (std::uint32_t(b[9]) << 24);
}

std::string_view TrimSpaces(std::string_view s)
{
    const auto first = s.find_first_not_of(' ');
    return first == std::string_view::npos ? std::string_view{} : s.substr(first,s.find_last_not_of(' ')-first+1);
}

bool CommandIs(std::string_view word,std::string_view lower)
{
    return std::equal(word.begin(),word.end(),lower.begin(),lower.end(),
        [](char a,char b) { return (a >= 'A' && a <= 'Z' ? a - 'A' + 'a' : a) == b; });
}

struct Lane { Feed feed; bool newTimeline; };
Lane Route(std::string_view request)
{
    if (request.starts_with('@'))
    {
        const auto delimiter = request.find(' ');
        if (delimiter == std::string_view::npos) return {Feed::Journal,false};
        request.remove_prefix(delimiter+1);
    }

    request=TrimSpaces(request);
    const auto split=request.find(' ');
    const auto verb=request.substr(0,split);
    const auto args=split == std::string_view::npos ? std::string_view{} : TrimSpaces(request.substr(split+1));
    if (CommandIs(verb,"models") || CommandIs(verb,"reload") || CommandIs(verb,"online") || CommandIs(verb,"offline"))
        return {Feed::Models,false};
    if (CommandIs(verb,"audience") || CommandIs(verb,"perform") ||
        (CommandIs(verb,"companion") && (args == "escort" || args == "hold")))
        return {Feed::Company,false};
    return {Feed::Journal,CommandIs(verb,"classic") || CommandIs(verb,"new") || CommandIs(verb,"start")};
}
}

std::size_t SafePrefix(std::string_view value, std::size_t maximum)
{
    const auto bound = (std::min)(maximum, value.size());
    std::size_t i = 0;
    while (i < bound)
    {
        const auto c = static_cast<std::uint8_t>(value[i]);
        const std::size_t n = c < 0x80 ? 1 : c >= 0xC2 && c <= 0xDF ? 2 : c >= 0xE0 && c <= 0xEF ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 0;
        if (!n || n > bound - i || c == 0) break;
        std::uint32_t scalar = n == 1 ? c : c & (0x7Fu >> n);
        bool valid = true;
        for (std::size_t j = 1; j < n; ++j)
        {
            const auto x = static_cast<std::uint8_t>(value[i + j]);
            if ((x & 0xC0) != 0x80) { valid = false; break; }
            scalar = (scalar << 6) | (x & 0x3F);
        }
        if (!valid || (n == 3 && scalar < 0x800) || (n == 4 && scalar < 0x10000) ||
            (scalar >= 0xD800 && scalar <= 0xDFFF) || scalar > 0x10FFFF) break;
        i += n;
    }
    return i;
}

std::vector<std::uint8_t> Reader::Request(std::string_view command)
{
    const auto size = SafePrefix(command, MaxRequest);
    if (!size || size != command.size()) return {}; // Never turn truncated player intent into a different command.
    const auto route=Route(command);
    if (route.newTimeline) Reset();
    active_=route.feed;
    text_[static_cast<std::size_t>(active_)].clear();
    if (active_ == Feed::Journal) cue_.clear();
    next_ = 0; lastCompleted_ = 0; ++revision_;
    if (++serial_ == 0) ++serial_;
    pending_ = serial_;
    std::vector<std::uint8_t> b(Header + size, 0);
    b[0] = Wide; b[1] = static_cast<std::uint8_t>(b.size() >> 8); b[2] = static_cast<std::uint8_t>(b.size());
    b[3] = Code; b[4] = Version; b[5] = Command; b[12] = 1;
    for (unsigned i = 0; i < 4; ++i) b[6 + i] = static_cast<std::uint8_t>(pending_ >> (8 * i));
    std::copy(command.begin(), command.end(), b.begin() + Header);
    return b;
}

bool Reader::Receive(std::span<const std::uint8_t> b)
{
    constexpr auto PanelFrame = 4;
    if (b.size() >= Header && b[0] == Wide && b[3] == Code && b[4] == Version && b[5] == PanelFrame)
    {
        if (!pending_ || b.size() > Header+722 || ReadId(b) != pending_ || b[10] || b[11] || b[12] != 1 ||
            b.size() != (std::size_t(b[1]) << 8 | b[2])) return false;
        std::string_view remaining(reinterpret_cast<const char*>(b.data()+Header), b.size()-Header);
        std::array<std::string,3> parsed;
        for (std::size_t i = 0; i < parsed.size(); ++i)
        {
            const auto split = remaining.find('\n');
            if ((split != std::string_view::npos) != (i < parsed.size()-1)) return false;
            const auto field = remaining.substr(0,split);
            if (field.empty() || SafePrefix(field,240) != field.size() || field.find('\r') != std::string_view::npos) return false;
            parsed[i] = field;
            if (split != std::string_view::npos) remaining.remove_prefix(split+1);
        }
        panel_ = std::move(parsed);
        ++revision_;
        return true;
    }
    if (b.size() >= Header && b.size() <= Header + PageBytes && b[0] == Wide && b[3] == Code && b[4] == Version && b[5] == 3)
    {
        if (!lastCompleted_ || pending_ || ReadId(b) != lastCompleted_ || b[10] || b[11] || b[12] != 1 ||
            b.size() != (std::size_t(b[1]) << 8 | b[2])) return false;
        const std::string_view note(reinterpret_cast<const char*>(b.data()+Header), b.size()-Header);
        if (SafePrefix(note, note.size()) != note.size()) return false;
        cue_.assign(note); ++revision_; return true;
    }
    if (!pending_ || b.size() < Header || b.size() > Header + PageBytes || b[0] != Wide || b[3] != Code ||
        b[4] != Version || b[5] != Page || ReadId(b) != pending_) return false;
    const auto part = static_cast<unsigned>(b[10]) | (static_cast<unsigned>(b[11]) << 8);
    const auto body = std::string_view(reinterpret_cast<const char*>(b.data() + Header), b.size() - Header);
    if (b.size() != (std::size_t(b[1]) << 8 | b[2]) || part != next_ || part >= MaxPages || b[12] > 1 ||
        (part + 1 == MaxPages && !b[12]) || SafePrefix(body, body.size()) != body.size())
    { Reset(); return false; }
    text_[static_cast<std::size_t>(active_)].append(body); ++next_; ++revision_;
    if (b[12]) { lastCompleted_ = pending_; pending_ = 0; }
    return true;
}

void Reader::Reset()
{
    pending_ = 0; lastCompleted_ = 0; next_ = 0; active_=Feed::Journal;
    text_ = {}; cue_.clear(); panel_ = {}; ++revision_; ++epoch_;
}

Reader& Journal()
{
    static Reader r;
    return r;
}
}
