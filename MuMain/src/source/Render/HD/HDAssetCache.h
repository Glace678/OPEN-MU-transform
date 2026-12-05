#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace mu::hd
{
enum class AssetKind { Bmd, Ozj, Ozt };

struct Options
{
    int textureScale = 4;
    int maxTextureDimension = 4096;
    // The live client disables conversion while the low-priority warmer is active.
    // Offline tools and explicit non-prewarmed mode retain the legacy behavior.
    bool buildOnMiss = true;
};

struct RebuiltAsset
{
    // A mounted art pack is authoritative: an absent/rejected replacement
    // never triggers implicit processing of the stock asset.
    bool packMounted = false;
    std::optional<std::vector<std::uint8_t>> bytes;
};

bool IsRebuiltAssetPath(const std::filesystem::path& source, AssetKind kind);
RebuiltAsset LoadRebuiltAsset(AssetKind kind, const std::filesystem::path& source,
    std::span<const std::uint8_t> original, int deviceLimit);

struct CacheInfo
{
    bool hit = false;
    bool stored = false;
    std::string error;
};

struct CacheStats
{
    std::uint64_t hits, builds, writes, fallbacks;
};

// No GL, Blender, or network calls. The caller retains the original buffer;
// nullopt means use the game's original path/bytes.
// Optional, separately installed artist-authored package. Never generates or writes assets.
std::optional<std::vector<std::uint8_t>> TryRebuiltAsset(AssetKind kind, const std::filesystem::path& source,
    std::span<const std::uint8_t> original, int deviceLimit);
bool IsTargetPath(const std::filesystem::path& source, AssetKind kind);
std::optional<std::vector<std::uint8_t>> ResolveAsset(AssetKind kind, const std::filesystem::path& actualSource,
    std::span<const std::uint8_t> original, const Options& options, CacheInfo* info = nullptr);
CacheStats GetCacheStats();

// One low-priority worker for unvisited originals. Start/stop from the Main
// lifecycle, not from a rendering API or the offline CLI. No file overwrites.
void StartBackgroundWarmup(const std::filesystem::path& dataRoot, Options options);
void StopBackgroundWarmup();
bool BackgroundWarmupActive();
} // namespace mu::hd
