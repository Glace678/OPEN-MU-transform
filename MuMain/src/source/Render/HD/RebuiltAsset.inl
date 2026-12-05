// Included in HDAssetCache.cpp. MURMD00[12] is shared with the pack writer.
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
        std::unique_lock guard(rigMutex, std::try_to_lock);
        if (guard && lastArtRig && lastArtRig->path == path && lastArtRig->stamp == *stamp)
            return lastArtRig->crc == wantedCrc;
    }
    // Do not hold the rig lock across I/O, including on the worker.
    const auto raw = loadOriginal(path, MaxModel);
    if (!raw || raw->size() != stamp->size || artStamp(path) != stamp) return false;
    const auto crc = artCrc(*raw);
    std::unique_lock guard(rigMutex, std::try_to_lock);
    if (guard) lastArtRig = ArtRigFingerprint{path, *stamp, crc};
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
    int deviceLimit;
    Bytes payload;
};
std::mutex artMutex;
std::atomic<std::size_t> prefetchBytes{0};
std::map<fs::path, PreparedArtwork> prefetchedArt;

std::optional<Bytes> readArt(AssetKind kind, const Address& addr, const ArtCandidate& candidate,
                             std::span<const std::uint8_t> original, int deviceLimit, bool prepare)
{
    const auto stamp = artStamp(candidate.file);
    constexpr std::size_t headerSize = 44;
    const auto limit = kind == AssetKind::Bmd ? MaxModel : MaxTexture;
    if (!stamp || stamp->size <= headerSize || stamp->size - headerSize > limit ||
        original.empty() || original.size() > limit) return {};
    const auto sourceCrc = artCrc(original);
    const bool sharedRig = kind == AssetKind::Bmd && candidate.route.starts_with("player/") &&
                           candidate.route != "player/player.bmd";
    const auto rigMatches = [&](std::uint32_t size, std::uint32_t crc) {
        return sharedRig ? artRigMatches(caseChild(addr.root / *addr.relative.begin(), "Player.bmd"), size, crc)
                         : size == 0 && crc == 0;
    };

    const auto cacheKey = fs::absolute(candidate.file).lexically_normal();
    if (!prepare)
    {
        std::optional<PreparedArtwork> cached;
        {
            std::unique_lock guard(artMutex, std::try_to_lock);
            if (guard)
            {
                if (auto it = prefetchedArt.find(cacheKey); it != prefetchedArt.end())
                {
                    prefetchBytes -= it->second.payload.size();
                    cached = std::move(it->second);
                    prefetchedArt.erase(it);
                }
            }
        }
        if (cached && cached->stamp == *stamp && cached->originalSize == original.size() &&
            cached->originalCrc == sourceCrc && cached->deviceLimit == deviceLimit &&
            rigMatches(cached->rigSize, cached->rigCrc))
            return std::move(cached->payload);
    }

    if (prepare && (stamp->size - headerSize > ArtBudget - prefetchBytes.load())) return {};
    std::ifstream stream(candidate.file, std::ios::binary);
    std::array<std::uint8_t, headerSize> h{};
    if (!stream.read(reinterpret_cast<char*>(h.data()), h.size())) return {};
    constexpr std::array<std::uint8_t, 7> tag{'M','U','R','M','D','0','0'};
    if (!std::equal(tag.begin(), tag.end(), h.begin()) || h[7] != '0' + candidate.version) return {};
    auto u32 = [&h](unsigned i) -> std::uint32_t {
        return std::uint32_t(h[i]) | (std::uint32_t(h[i + 1]) << 8) |
               (std::uint32_t(h[i + 2]) << 16) | (std::uint32_t(h[i + 3]) << 24);
    };
    const auto keyBytes = std::span(reinterpret_cast<const std::uint8_t*>(candidate.route.data()),
                                    candidate.route.size());
    if (u32(8) != static_cast<unsigned>(kind) || u32(12) != original.size() ||
        u32(16) != sourceCrc || u32(28) != stamp->size - headerSize ||
        u32(36) > static_cast<unsigned>(deviceLimit) || u32(40) != artCrc(keyBytes) ||
        !rigMatches(u32(20), u32(24))) return {};

    Bytes bytes(u32(28));
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())) ||
        stream.peek() != std::char_traits<char>::eof() || artStamp(candidate.file) != stamp ||
        artCrc(bytes) != u32(32) || !artPayloadMatches(kind, bytes, original, u32(36), deviceLimit, candidate.version))
        return {};
    if (!prepare) return bytes;

    std::unique_lock guard(artMutex, std::try_to_lock);
    if (guard && prefetchedArt.size() < ArtEntryBudget &&
        bytes.size() <= ArtBudget - prefetchBytes.load())
    {
        const auto length = bytes.size();
        const auto [entry, inserted] = prefetchedArt.try_emplace(cacheKey, PreparedArtwork{
            *stamp, u32(12), sourceCrc, u32(20), u32(24), deviceLimit, std::move(bytes)});
        if (inserted) prefetchBytes += length;
        (void)entry;
    }
    return {};
}

void prefetchArt(AssetKind kind, const Address& at, const fs::path& source, int deviceLimit, std::uint64_t limit)
{
    const auto candidate = chooseArt(at);
    if (candidate.file.empty()) return;
    if (const auto bytes = loadOriginal(source, limit)) (void)readArt(kind, at, candidate, *bytes, deviceLimit, true);
}
