// 职责：公开可丢弃的 V1 生成缓存和命中、生成、回退统计。
// 入口：ResolveAsset；艺术包加载声明由 RebuiltAsset.h 提供。
// 上游：高清素材解析器、后台预读与离线烘焙器。
// 下游：HDAssetCache.cpp 调用纹理与网格转换内核。
// 不变量：源素材保留所有权；空结果允许使用原始素材。
#pragma once

#include "Render/HD/RebuiltAsset.h"

namespace mu::hd
{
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
bool IsTargetPath(const std::filesystem::path& source, AssetKind kind);
std::optional<std::vector<std::uint8_t>> ResolveAsset(AssetKind kind, const std::filesystem::path& actualSource,
    std::span<const std::uint8_t> original, const Options& options, CacheInfo* info = nullptr);
CacheStats GetCacheStats();

} // namespace mu::hd
