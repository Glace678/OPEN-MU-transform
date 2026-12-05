#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mu::hd
{
// CPU-only deterministic BMD transform. On success output contains a complete
// compatible BMD (possibly unchanged if all geometry was locked); on failure
// output remains unchanged. relative identifies the original client asset.
[[nodiscard]] bool RemasterBmd(std::span<const std::uint8_t> source, std::string_view relative,
                               std::span<const std::uint8_t> playerSkeleton,
                               std::vector<std::uint8_t>& output, std::string& error);
}
