// 职责：共享的 HD 素材路径识别及限定大小的原始文件读取。
// 入口：address、kindFor、loadOriginal。
// 上游：HDAssetCache 的生成路径和 RebuiltAsset 的只读安装包。
// 下游：std::filesystem，不接触渲染线程或缓存状态。
// 不变量：扩展名和域名仅按 ASCII 折叠，保留实际路径的字节与大小写。
#include "Render/HD/AssetPaths.h"

#include <algorithm>
#include <fstream>
#include <system_error>

namespace mu::hd::asset_paths
{
std::string utf8(const fs::path& path)
{
    const auto text = path.generic_u8string();
    return {text.begin(), text.end()};
}
std::string asciiLower(std::string s)
{
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c + 'a' - 'A');
    return s;
}
bool category(const std::string& component)
{
    return component == "player" || component == "monster" || component == "npc";
}
bool artCategory(const std::string& component)
{
    if (category(component) || component == "item" || component == "interface" ||
        component == "logo" || component == "skill" || component == "effect") return true;
    if (!(component.starts_with("world") || component.starts_with("object"))) return false;
    const auto prefix = component.starts_with("world") ? std::string_view("world") : std::string_view("object");
    const auto id = std::string_view(component).substr(prefix.size());
    return !id.empty() && id.size() <= 2 && id[0] >= '1' && id[0] <= '9' &&
           (id.size() == 1 || (id[1] >= '0' && id[1] <= '9'));
}
std::optional<AssetKind> kindFor(const fs::path& path)
{
    const auto ext = asciiLower(utf8(path.extension()));
    if (ext == ".bmd") return AssetKind::Bmd;
    if (ext == ".ozj") return AssetKind::Ozj;
    if (ext == ".ozt") return AssetKind::Ozt;
    return std::nullopt;
}
std::optional<Address> address(const fs::path& source, AssetKind kind, AssetDomains domains)
{
    auto native = utf8(source);
    std::replace(native.begin(), native.end(), '\\', '/');
    const auto path = fs::path(std::u8string(native.begin(), native.end())).lexically_normal();
    if (kindFor(path) != kind)
        return {};
    fs::path root;
    fs::path relative;
    bool seen = false;
    for (const auto& component : path)
    {
        const auto name = asciiLower(utf8(component));
        if (name == "hdcache" || name == "..") return {};
        if (name == "data")
        {
            // Workstation paths can contain an outer unrelated 'Data' directory.
            if (seen) root /= relative;
            root /= component;
            relative.clear();
            seen = true;
        }
        else if (seen) relative /= component;
        else root /= component;
    }
    if (!seen || !relative.has_parent_path())
        return {};
    const auto domain = asciiLower(utf8(*relative.begin()));
    if (!(domains == AssetDomains::InstalledArt ? artCategory(domain) : category(domain))) return {};
    return Address{root, relative};
}
std::optional<Bytes> loadOriginal(const fs::path& path, std::uint64_t limit)
{
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec || size == 0 || size > limit) return {};
    std::ifstream file(path, std::ios::binary);
    if (!file) return {};
    Bytes out(static_cast<std::size_t>(size));
    if (!file.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(size))) return {};
    return out;
}
fs::path caseChild(const fs::path& parent, std::string_view name)
{
    std::error_code ec;
    auto direct = parent / name;
    if (fs::exists(fs::symlink_status(direct, ec))) return direct;
    const auto want = asciiLower(std::string(name));
    fs::path match;
    for (auto it = fs::directory_iterator(parent, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::directory_iterator{}; it.increment(ec))
    {
        if (asciiLower(utf8(it->path().filename())) != want) continue;
        if (!match.empty()) return {};
        match = it->path();
    }
    return match;
}
// Never follow a preexisting link for a cache directory or record.
bool safeDirectory(const fs::path& path, bool create)
{
    std::error_code ec;
    if (create) fs::create_directory(path, ec);
    return fs::is_directory(fs::symlink_status(path, ec)) && !ec;
}
} // namespace mu::hd::asset_paths
