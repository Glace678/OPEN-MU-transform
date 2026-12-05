// Native runtime and the background warmer use exactly the same offline kernels.
// The cache is disposable. Original asset bytes are never opened for writing.
#include "Render/HD/HDAssetCache.h"
#include "Render/Models/BMDHDRemaster.h"
#include "Render/Sprites/TextureHDRemaster.h"
#include "turbojpeg.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <stdexcept>
#include <fstream>
#include <map>
#include <mutex>
#include <string_view>
#include <thread>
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
#ifdef __linux__
#include <sys/resource.h>
#endif
#endif

namespace mu::hd
{
namespace
{
namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;
constexpr std::array<std::uint8_t, 8> Magic{'M','U','H','D','C','0','0','1'};
constexpr std::string_view Algorithm = "MU/faithful-hd/PN3-texture4/v2";
constexpr std::uint64_t MaxModel = 128ULL << 20;
constexpr std::uint64_t MaxTexture = (4096ULL * 4096 * 4) + (1ULL << 20);
constexpr std::size_t HeaderSize = 40;
using Header = std::array<std::uint8_t, HeaderSize>;

std::atomic<std::uint64_t> hits{}, builds{}, writes{}, fallbacks{}, ticket{};
std::array<std::mutex, 64> locks;
std::mutex warmMutex;
std::atomic<bool> warmActive{false};
bool warmStarted = false;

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
    const auto id = std::string_view(component).substr(component.front() == 'w' ? 5 : 6);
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
struct Address
{
    fs::path root;
    fs::path relative;
};

std::optional<Address> address(const fs::path& source, AssetKind kind, bool art = false)
{
    auto native = utf8(source);
    std::replace(native.begin(), native.end(), '\\', '/');
    const auto path = fs::path(std::u8string(native.begin(), native.end())).lexically_normal();
    if (kindFor(path) != kind)
        return {};
    fs::path root, relative;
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
    if (!(art ? artCategory(domain) : category(domain))) return {};
    return Address{root, relative};
}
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
#include "Render/HD/RebuiltAsset.inl"

// Some supported mobile standard libraries still lack std::jthread.
// Join before destroying either the legacy locks or the prepared art cache.
struct WarmWorker
{
    std::atomic<bool> stop{false};
    std::thread thread;
    ~WarmWorker() { stop.store(true); if (thread.joinable()) thread.join(); }
};
WarmWorker warmWorker;

void warm(fs::path data, Options options)
{
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#elif defined(__linux__)
    // Linux nice values apply to threads. Do not lower the game's process
    // priority on platforms where niceness is process-wide.
    (void)setpriority(PRIO_PROCESS, 0, 8);
#endif
    try
    {
        std::vector<fs::path> paths;
        std::error_code ec;
        const bool installed = packPresent(data);
        if (!installed && !options.buildOnMiss) return;
        for (fs::directory_iterator parts(data, fs::directory_options::skip_permission_denied, ec), end;
             !ec && parts != end; parts.increment(ec))
        {
            const auto& part = parts->path();
            const auto name = asciiLower(utf8(part.filename()));
            if (!(installed ? artCategory(name) : category(name)) || !safeDirectory(part, false)) continue;
            std::error_code scanError;
            for (fs::recursive_directory_iterator it(part, fs::directory_options::skip_permission_denied, scanError), filesEnd;
                 !scanError && it != filesEnd; it.increment(scanError))
            {
                if (warmWorker.stop.load(std::memory_order_relaxed)) return;
                const auto s = it->symlink_status(scanError);
                if (!scanError && fs::is_regular_file(s) && kindFor(it->path())) paths.push_back(it->path());
            }
        }
        std::sort(paths.begin(), paths.end());
        for (const auto& path : paths)
        {
            if (warmWorker.stop.load(std::memory_order_relaxed)) return;
            const auto kind = *kindFor(path);
            const auto limit = kind == AssetKind::Bmd ? MaxModel : MaxTexture;
            if (installed)
            {
                if (const auto at = address(path, kind, true))
                    prefetchArt(kind, *at, path, options.maxTextureDimension, limit);
                if (prefetchBytes.load(std::memory_order_relaxed) >= ArtBudget) break;
            }
            else if (auto bytes = loadOriginal(path, limit))
                (void)ResolveAsset(kind, path, *bytes, options);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    catch (...) { /* The foreground game's original path is always authoritative. */ }
}
} // namespace

bool IsRebuiltAssetPath(const fs::path& source, AssetKind kind)
{
    try { return address(source, kind, true).has_value(); }
    catch (const std::exception&) { return false; }
}

RebuiltAsset LoadRebuiltAsset(AssetKind kind, const fs::path& source,
    std::span<const std::uint8_t> original, int deviceLimit)
{
    try
    {
        if (deviceLimit < 1 || deviceLimit > 4096) return {};
        const auto at = address(source, kind, true);
        if (!at || !packPresent(at->root)) return {};
        const auto candidate = chooseArt(*at);
        if (candidate.file.empty()) return {true, {}};
        return {true, readArt(kind, *at, candidate, original, deviceLimit, false)};
    }
    catch (const std::exception&) { return {true, {}}; }
}

std::optional<Bytes> TryRebuiltAsset(AssetKind kind, const fs::path& source,
    std::span<const std::uint8_t> original, int deviceLimit)
{
    // Preserve callers of the original v1 API. New callers can also observe
    // whether to fall back to stock rather than the old generated cache.
    auto result = LoadRebuiltAsset(kind, source, original, deviceLimit);
    return std::move(result.bytes);
}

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

        // Modular player parts are animated by the shared Player model. Its
        // bytes are part of the key; changing only its rest pose must invalidate
        // armor caches as reliably as changing the armor itself.
        Bytes external;
        auto first = addr->relative.begin();
        if (kind == AssetKind::Bmd && asciiLower(utf8(*first)) == "player" &&
            asciiLower(utf8(addr->relative.filename())) != "player.bmd")
        {
            const auto skeleton = caseChild(addr->root / *first, "Player.bmd");
            if (!skeleton.empty())
            {
                auto raw = loadOriginal(skeleton, MaxModel);
                if (!raw) throw std::runtime_error("unreadable shared Player skeleton");
                external = std::move(*raw);
            }
        }
        const auto sourceHash = checksum(original);
        Hash key;
        key.str(Algorithm);
        key.str(asciiLower(utf8(addr->relative)));
        key.num(static_cast<unsigned>(kind));
        key.num(original.size()); key.num(sourceHash);
        key.num(external.size()); key.num(checksum(external));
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
            ? RemasterBmd(original, relative, external, transformed, issue)
            : RemasterTexture(original, relative, options.textureScale, options.maxTextureDimension, transformed, issue);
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
void StartBackgroundWarmup(const fs::path& dataRoot, Options options)
{
    std::lock_guard guard(warmMutex);
    if (warmStarted) return;
    try
    {
        auto normal = dataRoot.lexically_normal();
        if (normal.filename().empty()) normal = normal.parent_path();
        if (asciiLower(utf8(normal.filename())) != "data" || !fs::is_directory(normal)) return;
        warmWorker.stop.store(false);
        warmWorker.thread = std::thread(warm, fs::absolute(normal), options);
        warmStarted = true;
        warmActive.store(true);
    }
    catch (const std::system_error&) { /* On-demand conversion still works. */ }
}
void StopBackgroundWarmup()
{
    std::lock_guard guard(warmMutex);
    warmWorker.stop.store(true);
    if (warmWorker.thread.joinable()) warmWorker.thread.join();
    warmStarted = false;
    warmActive.store(false);
    std::lock_guard artGuard(artMutex);
    prefetchedArt.clear();
    prefetchBytes = 0;
}
bool BackgroundWarmupActive() { return warmActive.load(std::memory_order_relaxed); }
} // namespace mu::hd
