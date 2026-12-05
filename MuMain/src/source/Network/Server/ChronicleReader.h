#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Network::Chronicle
{
inline constexpr std::uint8_t Code = 0xED;
inline constexpr std::size_t Header = 13, MaxRequest = 768, PageBytes = 192, MaxPages = 48;

enum class Feed : std::uint8_t { Journal, Company, Models };

class Reader
{
public:
    std::vector<std::uint8_t> Request(std::string_view command);
    bool Receive(std::span<const std::uint8_t> frame);
    void Reset();
    const std::string& Text() const { return Text(active_); }
    const std::string& Text(Feed feed) const { return text_[static_cast<std::size_t>(feed)]; }
    const std::string& Cue() const { return cue_; }
    const std::array<std::string,3>& Panel() const { return panel_; }
    std::uint64_t Revision() const { return revision_; }
    std::uint64_t Epoch() const { return epoch_; }
    bool Pending() const { return pending_ != 0; }
    bool Pending(Feed feed) const { return Pending() && active_ == feed; }

private:
    std::uint32_t serial_{}, pending_{}, lastCompleted_{};
    std::uint16_t next_{};
    std::uint64_t revision_{}, epoch_{};
    Feed active_ = Feed::Journal;
    std::array<std::string,3> text_;
    std::string cue_;
    std::array<std::string,3> panel_;
};

Reader& Journal();
// Returns the longest prefix made entirely of valid Unicode scalars within the byte bound.
std::size_t SafePrefix(std::string_view value, std::size_t maximum);
}
