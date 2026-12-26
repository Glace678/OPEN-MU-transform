// 职责：安装包的路径优先级、只读 MURMD 校验和后台预读。
// 入口：LoadRebuiltAsset、StartBackgroundWarmup、StopBackgroundWarmup。
// 上游：HDClientAsset 在生成缓存之前选择已安装艺术包。
// 下游：AssetPaths 与 TurboJPEG；旧生成缓存仍由 HDAssetCache 管理。
// 不变量：原始素材和安装包均不写入；预读线程先于缓存析构退出。
#include "Render/HD/RebuiltAsset.h"

#include "Render/HD/AssetPaths.h"
#include "Render/HD/HDAssetCache.h"
#include "turbojpeg.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <fstream>
#include <functional>
#include <list>
#include <map>
#include <mutex>
#include <thread>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__linux__)
#include <sys/resource.h>
#endif

namespace mu::hd
{
namespace
{
using namespace asset_paths;

std::mutex warmMutex;
std::atomic<bool> warmActive{false};
bool warmStarted = false;

constexpr std::array<std::uint32_t, 256> MakeArtCrcTable()
{
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t n = 0; n < table.size(); ++n)
    {
        auto v = n;
        for (unsigned bit = 0; bit < 8; ++bit)
            v = (v >> 1) ^ ((v & 1u) ? 0xedb88320u : 0u);
        table[n] = v;
    }
    return table;
}

constexpr auto ArtCrcTable = MakeArtCrcTable();
std::uint32_t artCrc(std::span<const std::uint8_t> bytes)
{
    std::uint32_t crc = 0xffffffffu;
    for (auto b : bytes)
        crc = ArtCrcTable[(crc ^ b) & 255u] ^ (crc >> 8);
    return crc ^ 0xffffffffu;
}

enum class ArtEntry { Missing, Valid, Rejected };
ArtEntry artEntry(const fs::path& path, bool directory)
{
    std::error_code ec;
    const auto st = fs::symlink_status(path, ec);
    if (st.type() == fs::file_type::not_found || ec == std::errc::no_such_file_or_directory)
        return ArtEntry::Missing;
    if (ec || !(directory ? fs::is_directory(st) : fs::is_regular_file(st))) return ArtEntry::Rejected;
#ifdef _WIN32
    const auto flags = GetFileAttributesW(path.c_str());
    if (flags == INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_REPARSE_POINT)) return ArtEntry::Rejected;
#endif
    return ArtEntry::Valid;
}

bool packPresent(const fs::path& data)
{
    const auto cache = data / "HDCache";
    const auto state = artEntry(cache, true);
    if (state != ArtEntry::Valid) return state == ArtEntry::Rejected;
    return artEntry(cache / "Rebuilt-v2", true) != ArtEntry::Missing ||
           artEntry(cache / "Rebuilt-v1", true) != ArtEntry::Missing;
}

struct ArtCandidate
{
    fs::path file;
    std::string route;
    int version = 0;
};

ArtCandidate chooseArt(const Address& at)
{
    const auto cache = at.root / "HDCache";
    if (artEntry(cache, true) != ArtEntry::Valid) return {};
    auto route = asciiLower(utf8(at.relative));
    if (route.size() > 1024) return {};
    const fs::path normalized(std::u8string(route.begin(), route.end()));
    const auto domain = asciiLower(utf8(*normalized.begin()));
    for (const int version : {2, 1})
    {
        if (version == 1 && !(category(domain) || domain == "item")) continue;
        auto base = cache / (version == 2 ? "Rebuilt-v2" : "Rebuilt-v1");
        auto state = artEntry(base, true);
        if (state == ArtEntry::Rejected) return {}; // Never bypass a malformed overlay.
        if (state == ArtEntry::Missing) continue;
        for (const auto& part : normalized.parent_path())
        {
            base /= part;
            state = artEntry(base, true);
            if (state != ArtEntry::Valid) break;
        }
        if (state == ArtEntry::Rejected) return {};
        if (state == ArtEntry::Missing) continue;
        auto file = base / normalized.filename();
        file += ".mhd";
        state = artEntry(file, false);
        if (state == ArtEntry::Rejected) return {};
        if (state == ArtEntry::Valid) return {std::move(file), std::move(route), version};
    }
    return {};
}

struct ArtStamp
{
    std::uintmax_t size;
    fs::file_time_type modified;
    bool operator==(const ArtStamp&) const = default;
};
std::optional<ArtStamp> artStamp(const fs::path& path)
{
    if (artEntry(path, false) != ArtEntry::Valid) return {};
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec) return {};
    const auto modified = fs::last_write_time(path, ec);
    if (ec) return {};
    return ArtStamp{size, modified};
}

struct ArtRigFingerprint
{
    fs::path path;
    ArtStamp stamp;
    std::uint32_t crc;
};
std::mutex rigMutex;
std::optional<ArtRigFingerprint> lastArtRig;
bool artRigMatches(const fs::path& path, std::uint32_t wantedSize, std::uint32_t wantedCrc)
{
    const auto stamp = artStamp(path);
    if (!stamp || stamp->size != wantedSize || stamp->size == 0 || stamp->size > MaxModel) return false;
    {
        std::lock_guard guard(rigMutex);
        if (lastArtRig && lastArtRig->path == path && lastArtRig->stamp == *stamp)
            return lastArtRig->crc == wantedCrc;
    }
    // Do not hold the rig lock across I/O, including on the worker.
    const auto raw = loadOriginal(path, MaxModel);
    if (!raw || raw->size() != stamp->size || artStamp(path) != stamp) return false;
    const auto crc = artCrc(*raw);
    std::lock_guard guard(rigMutex);
    lastArtRig = ArtRigFingerprint{path, *stamp, crc};
    return crc == wantedCrc;
}

struct ArtSize { unsigned w, h; };
std::optional<ArtSize> artTextureSize(AssetKind kind, std::span<const std::uint8_t> bytes, bool replacement)
{
    unsigned w = 0, h = 0;
    if (kind == AssetKind::Ozt)
    {
        if (bytes.size() < 22 || bytes[20] != 32) return {};
        w = bytes[16] | (unsigned(bytes[17]) << 8);
        h = bytes[18] | (unsigned(bytes[19]) << 8);
        const auto expected = std::uint64_t{w} * h * 4 + 22;
        if (expected > bytes.size() || (replacement && expected != bytes.size())) return {};
    }
    else
    {
        if (kind != AssetKind::Ozj || bytes.size() <= 24) return {};
        auto handle = tjInitDecompress();
        if (!handle) return {};
        int x = 0, y = 0, subsampling = 0, color = 0;
        const int status = tjDecompressHeader3(handle, bytes.data() + 24,
            static_cast<unsigned long>(bytes.size() - 24), &x, &y, &subsampling, &color);
        tjDestroy(handle);
        if (status != 0 || x <= 0 || y <= 0) return {};
        w = static_cast<unsigned>(x); h = static_cast<unsigned>(y);
    }
    if (w == 0 || h == 0 || w > 4096 || h > 4096) return {};
    return ArtSize{w, h};
}

bool artPayloadMatches(AssetKind kind, const Bytes& bytes, std::span<const std::uint8_t> original,
                       unsigned declaredMax, unsigned deviceLimit, int version)
{
    if (kind == AssetKind::Bmd)
        return declaredMax == 0 && bytes.size() >= 4 && bytes[0] == 'B' && bytes[1] == 'M' &&
               bytes[2] == 'D' && (bytes[3] == 10 || bytes[3] == 12);
    const auto hd = artTextureSize(kind, bytes, true);
    const auto base = artTextureSize(kind, original, false);
    if (!hd || !base) return false;
    const auto actualMax = std::max(hd->w, hd->h);
    const auto gpuMax = std::bit_ceil(actualMax);
    const auto scale = hd->w / base->w;
    // v1 records store padded max and could contain a same-size paint edit.
    // v2 stores the image's pre-padding max and requires actual upsizing.
    return gpuMax <= deviceLimit && declaredMax == (version == 1 ? gpuMax : actualMax) &&
           scale >= (version == 1 ? 1u : 2u) && std::has_single_bit(scale) &&
           hd->w == base->w * scale && hd->h == base->h * scale;
}

constexpr std::size_t ArtBudget = 48u << 20;
constexpr std::size_t ArtEntryBudget = 512;
struct PreparedArtwork
{
    ArtStamp stamp;
    std::uint32_t originalSize, originalCrc, rigSize, rigCrc;
    std::uint32_t declaredMaxDimension;
    Bytes payload;
};
struct PrefetchEntry
{
    PreparedArtwork artwork;
    std::list<fs::path>::iterator orderIt;
};
std::mutex artMutex;
std::atomic<std::size_t> prefetchBytes{0};
std::atomic<std::uint64_t> prefetchHits{0};
std::atomic<std::uint64_t> prefetchEvictions{0};
std::map<fs::path, PrefetchEntry> prefetchedArt;
std::list<fs::path> prefetchOrder;

enum class LoadMode { Foreground, Prefetch };
constexpr int MaxTextureDimensionPx = 4096;
constexpr std::size_t ArtHeaderSizeBytes = 44;
using ArtHeader = std::array<std::uint8_t, ArtHeaderSizeBytes>;

struct ArtHeaderValues
{
    std::uint32_t kind;
    std::uint32_t originalSize;
    std::uint32_t originalCrc;
    std::uint32_t rigSize;
    std::uint32_t rigCrc;
    std::uint32_t payloadSize;
    std::uint32_t payloadCrc;
    std::uint32_t declaredMaxDimension;
    std::uint32_t routeCrc;
};

std::uint32_t readU32Le(const ArtHeader& header, unsigned offset)
{
    return std::uint32_t(header[offset]) | (std::uint32_t(header[offset + 1]) << 8) |
           (std::uint32_t(header[offset + 2]) << 16) | (std::uint32_t(header[offset + 3]) << 24);
}

std::optional<ArtHeaderValues> readArtHeader(std::ifstream& stream, int version)
{
    ArtHeader header{};
    if (!stream.read(reinterpret_cast<char*>(header.data()), header.size()))
        return {};
    constexpr std::array<std::uint8_t, 7> tag{'M', 'U', 'R', 'M', 'D', '0', '0'};
    if (!std::equal(tag.begin(), tag.end(), header.begin()) || header[tag.size()] != '0' + version)
        return {};
    // Magic/version consume the first eight bytes; all following words are on-disk little endian.
    return ArtHeaderValues{
        readU32Le(header, 8), readU32Le(header, 12), readU32Le(header, 16),
        readU32Le(header, 20), readU32Le(header, 24), readU32Le(header, 28),
        readU32Le(header, 32), readU32Le(header, 36), readU32Le(header, 40)};
}

bool matchesRig(const Address& address, bool sharedRig, std::uint32_t size, std::uint32_t crc)
{
    if (!sharedRig)
        return size == 0 && crc == 0;
    const auto rigPath = caseChild(address.root / *address.relative.begin(), "Player.bmd");
    return artRigMatches(rigPath, size, crc);
}

std::optional<PreparedArtwork> takePrefetched(const fs::path& cacheKey)
{
    std::lock_guard guard(artMutex);
    const auto entry = prefetchedArt.find(cacheKey);
    if (entry == prefetchedArt.end())
        return {};
    const auto entryBytes = entry->second.artwork.payload.size();
    const auto currentBytes = prefetchBytes.load(std::memory_order_relaxed);
    prefetchBytes.store(entryBytes <= currentBytes ? currentBytes - entryBytes : 0, std::memory_order_relaxed);
    prefetchOrder.erase(entry->second.orderIt);
    auto cached = std::move(entry->second.artwork);
    prefetchedArt.erase(entry);
    return cached;
}

void retainPrefetched(const fs::path& cacheKey, PreparedArtwork&& artwork)
{
    const auto length = artwork.payload.size();
    if (length > ArtBudget)
        return;
    std::lock_guard guard(artMutex);
    auto currentBytes = prefetchBytes.load(std::memory_order_relaxed);
    if (const auto existing = prefetchedArt.find(cacheKey); existing != prefetchedArt.end())
    {
        const auto oldBytes = existing->second.artwork.payload.size();
        currentBytes = oldBytes <= currentBytes ? currentBytes - oldBytes : 0;
        prefetchOrder.erase(existing->second.orderIt);
        prefetchedArt.erase(existing);
        prefetchBytes.store(currentBytes, std::memory_order_relaxed);
    }
    while (!prefetchOrder.empty() &&
           (prefetchedArt.size() >= ArtEntryBudget || currentBytes > ArtBudget - length))
    {
        const auto oldestKey = std::move(prefetchOrder.front());
        prefetchOrder.pop_front();
        const auto oldest = prefetchedArt.find(oldestKey);
        if (oldest != prefetchedArt.end())
        {
            const auto evictedBytes = oldest->second.artwork.payload.size();
            currentBytes = evictedBytes <= currentBytes ? currentBytes - evictedBytes : 0;
            prefetchedArt.erase(oldest);
            prefetchBytes.store(currentBytes, std::memory_order_relaxed);
            prefetchEvictions.fetch_add(1, std::memory_order_relaxed);
        }
    }
    prefetchOrder.push_back(cacheKey);
    const auto orderIt = std::prev(prefetchOrder.end());
    prefetchedArt.emplace(cacheKey, PrefetchEntry{std::move(artwork), orderIt});
    prefetchBytes.store(currentBytes + length, std::memory_order_relaxed);
}

std::optional<Bytes> readArt(AssetKind kind, const Address& addr, const ArtCandidate& candidate,
    std::span<const std::uint8_t> original, int deviceLimit, LoadMode mode)
{
    const auto stamp = artStamp(candidate.file);
    const auto limit = kind == AssetKind::Bmd ? MaxModel : MaxTexture;
    if (!stamp || stamp->size <= ArtHeaderSizeBytes || stamp->size - ArtHeaderSizeBytes > limit ||
        original.empty() || original.size() > limit)
        return {};
    const auto payloadSize = stamp->size - ArtHeaderSizeBytes;
    const auto sourceCrc = artCrc(original);
    const bool sharedRig = kind == AssetKind::Bmd && candidate.route.starts_with("player/") &&
                           candidate.route != "player/player.bmd";

    const auto cacheKey = fs::absolute(candidate.file).lexically_normal();
    if (mode == LoadMode::Foreground)
    {
        auto cached = takePrefetched(cacheKey);
        const auto requiredLimit = cached && cached->declaredMaxDimension > 0u
            ? std::bit_ceil(cached->declaredMaxDimension)
            : 0u;
        if (cached && cached->stamp == *stamp && cached->originalSize == original.size() &&
            cached->originalCrc == sourceCrc &&
            cached->declaredMaxDimension <= static_cast<unsigned>(deviceLimit) &&
            requiredLimit <= static_cast<unsigned>(deviceLimit) &&
            matchesRig(addr, sharedRig, cached->rigSize, cached->rigCrc))
        {
            prefetchHits.fetch_add(1, std::memory_order_relaxed);
            return std::move(cached->payload);
        }
    }
    else if (payloadSize > ArtBudget)
        return {};

    std::ifstream stream(candidate.file, std::ios::binary);
    const auto header = readArtHeader(stream, candidate.version);
    const auto routeBytes = std::span(reinterpret_cast<const std::uint8_t*>(candidate.route.data()),
                                      candidate.route.size());
    if (!header || header->kind != static_cast<unsigned>(kind) || header->originalSize != original.size() ||
        header->originalCrc != sourceCrc || header->payloadSize != payloadSize ||
        header->declaredMaxDimension > static_cast<unsigned>(deviceLimit) ||
        header->routeCrc != artCrc(routeBytes) || !matchesRig(addr, sharedRig, header->rigSize, header->rigCrc))
        return {};

    Bytes bytes(header->payloadSize);
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())) ||
        stream.peek() != std::char_traits<char>::eof() || artStamp(candidate.file) != stamp)
        return {};
    if (artCrc(bytes) != header->payloadCrc ||
        !artPayloadMatches(kind, bytes, original, header->declaredMaxDimension, deviceLimit, candidate.version))
        return {};
    if (mode == LoadMode::Foreground)
        return bytes;

    retainPrefetched(cacheKey, PreparedArtwork{
        *stamp, header->originalSize, sourceCrc, header->rigSize, header->rigCrc,
        header->declaredMaxDimension, std::move(bytes)});
    return {};
}

void prefetchArt(AssetKind kind, const Address& address, const fs::path& source,
    int deviceLimit, std::uint64_t limit)
{
    const auto candidate = chooseArt(address);
    if (candidate.file.empty())
        return;
    if (const auto bytes = loadOriginal(source, limit))
        (void)readArt(kind, address, candidate, *bytes, deviceLimit, LoadMode::Prefetch);
}
// Some supported mobile standard libraries still lack std::jthread.
// Join before destroying either the legacy locks or the prepared art cache.
struct WarmWorker
{
    std::atomic<bool> stop{false};
    std::thread thread;
    void stopAndJoin()
    {
        stop.store(true);
        if (thread.joinable())
            thread.join();
    }

    ~WarmWorker() { stopAndJoin(); }
};

WarmWorker& warmWorker()
{
    // Started only from the running client, after the caches in both translation
    // units have been initialized. Join before either cache tears down at exit.
    static WarmWorker worker;
    return worker;
}

void warm(WarmWorker& worker, fs::path data, Options options)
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
            fs::recursive_directory_iterator it(part, fs::directory_options::skip_permission_denied, scanError);
            const fs::recursive_directory_iterator filesEnd;
            for (; !scanError && it != filesEnd; it.increment(scanError))
            {
                if (worker.stop.load(std::memory_order_relaxed)) return;
                const auto s = it->symlink_status(scanError);
                if (!scanError && fs::is_regular_file(s) && kindFor(it->path())) paths.push_back(it->path());
            }
        }
        std::sort(paths.begin(), paths.end());
        for (const auto& path : paths)
        {
            if (worker.stop.load(std::memory_order_relaxed)) return;
            const auto kind = *kindFor(path);
            const auto limit = kind == AssetKind::Bmd ? MaxModel : MaxTexture;
            if (installed)
            {
                if (const auto at = address(path, kind, AssetDomains::InstalledArt))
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
    try { return address(source, kind, AssetDomains::InstalledArt).has_value(); }
    catch (const std::exception&) { return false; }
}

RebuiltAsset LoadRebuiltAsset(AssetKind kind, const fs::path& source,
    std::span<const std::uint8_t> original, int deviceLimit)
{
    try
    {
        if (deviceLimit < 1 || deviceLimit > MaxTextureDimensionPx) return {};
        const auto at = address(source, kind, AssetDomains::InstalledArt);
        if (!at || !packPresent(at->root)) return {};
        const auto candidate = chooseArt(*at);
        if (candidate.file.empty()) return {true, {}};
        return {true, readArt(kind, *at, candidate, original, deviceLimit, LoadMode::Foreground)};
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

void StartBackgroundWarmup(const fs::path& dataRoot, Options options)
{
    std::lock_guard guard(warmMutex);
    if (warmStarted) return;
    try
    {
        auto normal = dataRoot.lexically_normal();
        if (normal.filename().empty()) normal = normal.parent_path();
        if (asciiLower(utf8(normal.filename())) != "data" || !fs::is_directory(normal)) return;
        auto& worker = warmWorker();
        worker.stop.store(false);
        worker.thread = std::thread(warm, std::ref(worker), fs::absolute(normal), options);
        warmStarted = true;
        warmActive.store(true);
    }
    catch (const std::system_error&) { /* On-demand conversion still works. */ }
}
void StopBackgroundWarmup()
{
    std::lock_guard guard(warmMutex);
    warmWorker().stopAndJoin();
    warmStarted = false;
    warmActive.store(false);
    ClearPrefetchedArt();
}
bool BackgroundWarmupActive() { return warmActive.load(std::memory_order_relaxed); }

void ClearPrefetchedArt()
{
    std::lock_guard guard(artMutex);
    prefetchedArt.clear();
    prefetchOrder.clear();
    prefetchBytes.store(0, std::memory_order_relaxed);
}

PrefetchStats GetPrefetchedArtStats()
{
    std::lock_guard guard(artMutex);
    return PrefetchStats{
        prefetchedArt.size(),
        prefetchBytes.load(std::memory_order_relaxed),
        prefetchHits.load(std::memory_order_relaxed),
        prefetchEvictions.load(std::memory_order_relaxed),
    };
}
} // namespace mu::hd
