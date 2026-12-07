// Purpose: Index equipped-set option totals and contributor counts.
// Entry points: Clear and Add on equipment rebuild, Find on live stat queries.
// Collaborators: CSItemOption preserves the separately ordered tooltip rows.
// Invariant: Inactive, zero and out-of-range values are not indexed.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace GameLogic::Items
{
class ActiveSetOptionIndex
{
public:
    struct Total
    {
        int value{};
        int count{};
        friend constexpr bool operator==(Total, Total) = default;
    };

    void Clear() { m_totals = {}; }

    void Add(std::uint8_t option, int value, bool active)
    {
        if (!active || value == 0)
            return;
        auto& total = m_totals[option];
        total.value += value;
        ++total.count;
    }

    [[nodiscard]] Total Find(int option) const
    {
        if (option < 0 || static_cast<std::size_t>(option) >= m_totals.size())
            return {};
        return m_totals[static_cast<std::size_t>(option)];
    }

private:
    std::array<Total, 256> m_totals{};
};
}
