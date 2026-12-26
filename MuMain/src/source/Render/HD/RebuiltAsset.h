// 职责：公开已安装艺术包的只读加载与后台预读接口。
// 入口：LoadRebuiltAsset 同时返回包是否挂载以及经校验的替代素材。
// 上游：HDClientAsset 与游戏生命周期。
// 下游：RebuiltAsset.cpp 解析安装包，HDAssetCache 负责可丢弃生成缓存。
// 不变量：已挂载但拒绝单件文件时直接回归原始素材，不能隐式生成。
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

// Optional, separately installed artist-authored package. Never generates or writes assets.
std::optional<std::vector<std::uint8_t>> TryRebuiltAsset(AssetKind kind, const std::filesystem::path& source,
    std::span<const std::uint8_t> original, int deviceLimit);

struct PrefetchStats
{
    std::size_t entries = 0;
    std::size_t bytes = 0;
    std::uint64_t hits = 0;
    std::uint64_t evictions = 0;
};

// One low-priority worker for unvisited originals. Start/stop from the Main
// lifecycle, not from a rendering API or the offline CLI. No file overwrites.
void StartBackgroundWarmup(const std::filesystem::path& dataRoot, Options options);
void StopBackgroundWarmup();
bool BackgroundWarmupActive();
void ClearPrefetchedArt();
PrefetchStats GetPrefetchedArtStats();
} // namespace mu::hd
