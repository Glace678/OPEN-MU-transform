#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Network::Chronicle
{
inline constexpr std::uint8_t Code = 0xED;
inline constexpr std::size_t Header = 13, MaxRequest = 768, PageBytes = 192, MaxPages = 48;

class Reader
{
public:
    std::vector<std::uint8_t> Request(std::string_view command);
    bool Receive(std::span<const std::uint8_t> frame);
    void Reset();
    const std::string& Text() const { return text_; }
    const std::string& Cue() const { return cue_; }
    std::uint64_t Revision() const { return revision_; }

private:
    std::uint32_t serial_{}, pending_{}, lastCompleted_{};
    std::uint16_t next_{};
    std::uint64_t revision_{};
    std::string text_, cue_;
};

Reader& Journal();
// Returns the longest prefix made entirely of valid Unicode scalars within the byte bound.
std::size_t SafePrefix(std::string_view value, std::size_t maximum);
}
