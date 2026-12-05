// 职责：定义原始素材与 HD 缓存共享的路径接口。
// 入口：address 将实际素材位置解析为 Data 根路径和相对位置。
// 上游：HDAssetCache、RebuiltAsset。
// 下游：AssetPaths.cpp 执行文件系统访问。
// 不变量：生成缓存与安装艺术包各自保留当前域名白名单。
#pragma once

#include "Render/HD/RebuiltAsset.h"

#include <string_view>

namespace mu::hd::asset_paths
{
namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;

constexpr std::uint64_t MaxModel = 128ULL << 20;
constexpr std::uint64_t MaxTexture = (4096ULL * 4096 * 4) + (1ULL << 20);

enum class AssetDomains { GeneratedCache, InstalledArt };

struct Address
{
    fs::path root;
    fs::path relative;
};

std::string utf8(const fs::path& path);
std::string asciiLower(std::string text);
bool category(const std::string& component);
bool artCategory(const std::string& component);
std::optional<AssetKind> kindFor(const fs::path& path);
std::optional<Address> address(const fs::path& source, AssetKind kind,
    AssetDomains domains = AssetDomains::GeneratedCache);
std::optional<Bytes> loadOriginal(const fs::path& path, std::uint64_t limit);
fs::path caseChild(const fs::path& parent, std::string_view name);
bool safeDirectory(const fs::path& path, bool create);
} // namespace mu::hd::asset_paths
