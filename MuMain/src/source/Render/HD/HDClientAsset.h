#pragma once

#include "Render/HD/HDAssetCache.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Render::HD
{
inline constexpr int kMaxTextureDimension = 4096;
mu::hd::Options DeviceOptions();

// Uses the same case-insensitive asset path resolution as the game loader.
std::filesystem::path SourcePath(const std::wstring& logicalPath);
std::vector<std::uint8_t> ReadOriginal(const std::filesystem::path& path);
std::optional<std::vector<std::uint8_t>> TryRemaster(mu::hd::AssetKind kind,
                                                     const std::filesystem::path& source,
                                                     std::span<const std::uint8_t> original);
}
