#include "UI/Items/TooltipRows.h"
#include "Core/Text/OutlineText.h"
#include "Core/Text/TextLineWrap.h"
#include <algorithm>

namespace UI::Items::Tooltip
{
const std::vector<Row>& WrappedRows::Get(std::span<const SourceRow> src, int width, int regular, int bold,
                                         std::uint32_t revision)
{
    const auto equal = [](const SourceRow& a, const Row& b) {
        return a.text == b.text && a.color == b.color && a.bold == b.bold;
    };
    if (width == width_ && regular == regular_ && bold == bold_ && revision == revision_ &&
        std::equal(src.begin(), src.end(), source_.begin(), source_.end(), equal))
        return rows_;
    width_    = width;
    regular_  = regular;
    bold_     = bold;
    revision_ = revision;
    source_.clear();
    rows_.clear();
    for (const auto& input : src)
    {
        const auto& original = source_.emplace_back(Row{std::wstring(input.text), input.color, input.bold});
        const Core::Text::LabelFont font{input.bold ? bold : regular, input.bold};
        if (input.text.find(L'\t') != input.text.npos || Core::Text::MeasureLabel(input.text, font) <= width)
        {
            rows_.push_back(original);  // tabs share columns; their individual cell labels fit at paint.
            continue;
        }
        const auto measure = [font](const wchar_t* p, std::size_t n) { return Core::Text::MeasureLabel({p, n}, font); };
        for (auto& text : WrapTextToWidth(original.text, width, measure))
            rows_.push_back({std::move(text), input.color, input.bold});
    }
    return rows_;
}
}
