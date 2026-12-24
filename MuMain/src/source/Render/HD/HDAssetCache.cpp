// 职责：解析和原子写入可丢弃的 V1 生成缓存。
// 入口：ResolveAsset；原始素材、共享骨骼与策略共同决定缓存键。
// 上游：HDClientAsset、后台预读与离线烘焙器。
// 下游：BMDHDRemaster、TextureHDRemaster，不持有 GPU 资源。
// 不变量：记录头保持原有小端字节序；从不打开原始素材进行写入。
#include "Render/HD/HDAssetCache.h"
#include "Render/HD/AssetPaths.h"
#include "Render/Models/BMDHDRemaster.h"
#include "Render/Sprites/TextureHDRemaster.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <stdexcept>
#include <fstream>
#include <mutex>
#include <string_view>
#include <system_error>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace mu::hd
{
namespace
{
using namespace asset_paths;
constexpr std::array<std::uint8_t, 8> Magic{'M','U','H','D','C','0','0','1'};
constexpr std::string_view Algorithm = "MU/faithful-hd/PN3-texture4/v2";
constexpr std::size_t HeaderSize = 40;
using Header = std::array<std::uint8_t, HeaderSize>;

std::atomic<std::uint64_t> hits{}, builds{}, writes{}, fallbacks{}, ticket{};
std::array<std::mutex, 64> locks;
struct Hash
{
    std::uint64_t value = 14695981039346656037ULL;
    void byte(std::uint8_t b) { value ^= b; value *= 1099511628211ULL; }
    void num(std::uint64_t x)
    {
        for (unsigned i = 0; i < 8; ++i)
            byte(static_cast<std::uint8_t>(x >> (8 * i)));
    }
    void str(std::string_view s)
    {
        num(s.size());
        for (char c : s) byte(static_cast<std::uint8_t>(c));
    }
};
std::uint64_t checksum(std::span<const std::uint8_t> bytes)
{
    Hash h;
    for (auto c : bytes) h.byte(c);
    return h.value;
}
std::string hex(std::uint64_t value)
{
    std::string s(16, '0');
    for (int i = 15; i >= 0; --i) { s[i] = "0123456789abcdef"[value & 15]; value >>= 4; }
    return s;
}
void put(Header& h, unsigned off, std::uint64_t v)
{
    for (unsigned i=0; i<8; ++i) h[off+i]=static_cast<std::uint8_t>(v >> (8 * i));
}
std::uint64_t get(const Header& h, unsigned off)
{
    std::uint64_t v = 0;
    for (unsigned i=0; i<8; ++i) v |= std::uint64_t{h[off+i]} << (8 * i);
    return v;
}
bool cacheDirs(const fs::path& data, const fs::path& shard, bool create)
{
    return safeDirectory(data / "HDCache", create) &&
           safeDirectory(data / "HDCache" / "v1", create) && safeDirectory(shard, create);
}
std::optional<Bytes> readRecord(const fs::path& path, std::uint64_t key, std::uint64_t sourceHash, std::uint64_t limit)
{
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(path, ec)) || ec) return {};
    const auto total = fs::file_size(path, ec);
    if (ec || total <= HeaderSize || total - HeaderSize > limit) return {};
    std::ifstream file(path, std::ios::binary);
    Header h{};
    if (!file.read(reinterpret_cast<char*>(h.data()), h.size()) ||
        !std::equal(Magic.begin(), Magic.end(), h.begin()) || get(h, 8) != key ||
        get(h, 16) != total - HeaderSize || get(h, 24) != sourceHash) return {};
    Bytes result(static_cast<std::size_t>(total - HeaderSize));
    if (!file.read(reinterpret_cast<char*>(result.data()), static_cast<std::streamsize>(result.size())) ||
        checksum(result) != get(h, 32)) return {};
    return result;
}
bool atomicFile(const fs::path& dest, const Header& h, const Bytes& bytes)
{
#ifdef _WIN32
    const auto pid = GetCurrentProcessId();
#else
    const auto pid = getpid();
#endif
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto tmp = dest.parent_path() / (utf8(dest.filename()) + "." + std::to_string(pid) + "." +
                                          std::to_string(stamp) + "." + std::to_string(ticket++) + ".tmp");
#ifdef _WIN32
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    auto writeBlock = [f](std::span<const std::uint8_t> v) {
        DWORD n = 0;
        return WriteFile(f, v.data(), static_cast<DWORD>(v.size()), &n, nullptr) && n == v.size();
    };
    bool ok = writeBlock(h) && writeBlock(bytes) && FlushFileBuffers(f);
    if (!CloseHandle(f)) ok = false;
    if (ok) ok = MoveFileExW(tmp.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) return false;
    auto writeBlock = [fd](std::span<const std::uint8_t> v) {
        while (!v.empty())
        {
            const auto n = ::write(fd, v.data(), v.size());
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return false;
            v = v.subspan(static_cast<std::size_t>(n));
        }
        return true;
    };
    bool ok = writeBlock(h) && writeBlock(bytes) && ::fsync(fd) == 0;
    if (::close(fd) != 0) ok = false;
    if (ok) ok = ::rename(tmp.c_str(), dest.c_str()) == 0;
#endif
    if (!ok) { std::error_code ignored; fs::remove(tmp, ignored); }
    return ok;
}

struct RigStamp
{
    std::uintmax_t sizeBytes = 0;
    fs::file_time_type modified{};
    bool operator==(const RigStamp&) const = default;
};

struct RigFingerprint
{
    fs::path path;
    RigStamp stamp;
    std::uint64_t hash = 0;
};

struct SharedRigLookup
{
    fs::path path;
    std::uint64_t sizeBytes = 0;
    std::uint64_t hash = checksum({});
    std::optional<Bytes> loadedBytes;
};

std::mutex rigCacheMutex;
std::optional<RigFingerprint> cachedRig;

std::optional<RigStamp> readRigStamp(const fs::path& path)
{
    std::error_code ec;
    const auto sizeBytes = fs::file_size(path, ec);
    if (ec || sizeBytes == 0 || sizeBytes > MaxModel)
        return {};
    const auto modified = fs::last_write_time(path, ec);
    if (ec)
        return {};
    return RigStamp{sizeBytes, modified};
}

fs::path normalizeRigPath(const fs::path& skeleton)
{
    std::error_code ec;
    const auto absolute = fs::absolute(skeleton, ec);
    return (ec ? skeleton : absolute).lexically_normal();
}

SharedRigLookup ResolveSharedRigFingerprint(const Address& address, AssetKind kind)
{
    // Modular armor is animated by Player.bmd; its rest pose is part of the cache key.
    if (kind != AssetKind::Bmd)
        return {};

    const auto domain = *address.relative.begin();
    if (asciiLower(utf8(domain)) != "player" ||
        asciiLower(utf8(address.relative.filename())) == "player.bmd")
        return {};

    const auto skeleton = caseChild(address.root / domain, "Player.bmd");
    if (skeleton.empty())
        return {};

    const auto beforeStamp = readRigStamp(skeleton);
    if (!beforeStamp)
        throw std::runtime_error("unreadable shared Player skeleton");

    const auto normalizedPath = normalizeRigPath(skeleton);
    {
        std::lock_guard guard(rigCacheMutex);
        if (cachedRig && cachedRig->path == normalizedPath && cachedRig->stamp == *beforeStamp)
            return SharedRigLookup{normalizedPath, beforeStamp->sizeBytes, cachedRig->hash, std::nullopt};
    }

    // Read and hash Player.bmd outside the mutex, then re-verify metadata to reject torn reads.
    auto raw = loadOriginal(skeleton, MaxModel);
    if (!raw)
        throw std::runtime_error("unreadable shared Player skeleton");
    const auto afterStamp = readRigStamp(skeleton);
    if (!afterStamp || *afterStamp != *beforeStamp || raw->size() != beforeStamp->sizeBytes)
        throw std::runtime_error("shared Player skeleton changed while reading");

    const auto rigHash = checksum(*raw);
    {
        std::lock_guard guard(rigCacheMutex);
        cachedRig = RigFingerprint{normalizedPath, *beforeStamp, rigHash};
    }
    return SharedRigLookup{normalizedPath, raw->size(), rigHash, std::move(raw)};
}

Bytes LoadSharedRigBytes(SharedRigLookup& rig)
{
    if (rig.path.empty())
        return {};
    if (rig.loadedBytes)
        return std::move(*rig.loadedBytes);

    auto raw = loadOriginal(rig.path, MaxModel);
    if (!raw)
        throw std::runtime_error("unreadable shared Player skeleton");
    if (raw->size() != rig.sizeBytes || checksum(*raw) != rig.hash)
        throw std::runtime_error("shared Player skeleton changed during remaster");
    return std::move(*raw);
}
} // namespace

bool IsTargetPath(const fs::path& source, AssetKind kind)
{
    try { return address(source, kind).has_value(); }
    catch (const std::exception&) { return false; }
}

std::optional<Bytes> ResolveAsset(AssetKind kind, const fs::path& actualSource,
    std::span<const std::uint8_t> original, const Options& options, CacheInfo* info)
{
    if (info) *info = {};
    try
    {
        const auto addr = address(actualSource, kind);
        if (!addr) return {};
        const std::uint64_t limit = kind == AssetKind::Bmd ? MaxModel : MaxTexture;
        if (original.empty() || original.size() > limit || (options.textureScale != 2 && options.textureScale != 4) ||
            options.maxTextureDimension < 1 || options.maxTextureDimension > 4096)
            throw std::runtime_error("unsupported asset size or HD policy");

        auto rig = ResolveSharedRigFingerprint(*addr, kind);
        const auto sourceHash = checksum(original);
        Hash key;
        key.str(Algorithm);
        key.str(asciiLower(utf8(addr->relative)));
        key.num(static_cast<unsigned>(kind));
        key.num(original.size()); key.num(sourceHash);
        key.num(rig.sizeBytes); key.num(rig.hash);
        key.num(static_cast<unsigned>(options.textureScale));
        key.num(static_cast<unsigned>(options.maxTextureDimension));
        const auto id = hex(key.value);
        const auto shard = addr->root / "HDCache" / "v1" / id.substr(0, 2);
        const auto record = shard / (id + ".hdc");
        // Cache records are atomically published. Readers do not have to wait
        // on a converter's lock or create a duplicate face/texture on a miss.
        std::unique_lock guard(locks[key.value % locks.size()], std::defer_lock);
        if (options.buildOnMiss) guard.lock();
        if (cacheDirs(addr->root, shard, false))
        {
            if (auto cached = readRecord(record, key.value, sourceHash, limit))
            {
                ++hits;
                if (info) info->hit = true;
                return cached;
            }
        }
        if (!options.buildOnMiss) return {};
        Bytes transformed;
        std::string issue;
        const auto relative = utf8(addr->relative);
        const bool ok = kind == AssetKind::Bmd
            ? RemasterBmd(original, relative, LoadSharedRigBytes(rig), transformed, issue)
            : RemasterTexture(original, relative, options.textureScale, options.maxTextureDimension,
                  transformed, issue);
        if (!ok || transformed.empty() || transformed.size() > limit)
            throw std::runtime_error(issue.empty() ? "remaster returned invalid size" : issue);
        ++builds;
        Header header{};
        std::copy(Magic.begin(), Magic.end(), header.begin());
        put(header, 8, key.value); put(header, 16, transformed.size()); put(header, 24, sourceHash);
        put(header, 32, checksum(transformed));
        if (cacheDirs(addr->root, shard, true) && atomicFile(record, header, transformed))
        {
            ++writes;
            if (info) info->stored = true;
        }
        else if (info) info->error = "HDCache unavailable; using validated HD bytes in memory";
        return transformed;
    }
    catch (const std::exception& e)
    {
        ++fallbacks;
        if (info) info->error = e.what();
        return {};
    }
}
CacheStats GetCacheStats() { return {hits.load(), builds.load(), writes.load(), fallbacks.load()}; }
} // namespace mu::hd
