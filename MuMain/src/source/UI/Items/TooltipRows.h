#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace UI::Items::Tooltip
{
struct Row
{
    std::wstring text;
    int          color{};
    bool         bold{};
};
struct SourceRow
{
    std::wstring_view text;
    int               color{};
    bool              bold{};
};
class WrappedRows
{
public:
    const std::vector<Row>& Get(std::span<const SourceRow> source, int width, int regular, int bold,
                                std::uint32_t revision);

private:
    std::vector<Row> source_, rows_;
    int              width_{}, regular_{}, bold_{};
    std::uint32_t    revision_{};
};
}
