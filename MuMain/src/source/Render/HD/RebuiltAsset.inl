// Artist-baked overlays precede the old run-time smoothing cache.
// This file is included in HDAssetCache.cpp's private namespace.
constexpr std::array<std::uint32_t, 256> MakeArtCrcTable()
{
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t n = 0; n < 256; ++n)
    {
        auto c = n;
        for (unsigned i = 0; i != 8; ++i)
            c = (c >> 1) ^ ((c & 1u) ? 0xedb88320u : 0u);
        table[n] = c;
    }
    return table;
}
constexpr auto ArtCrcTable = MakeArtCrcTable();
std::uint32_t artCrc(std::span<const std::uint8_t> data)
{
    auto crc = 0xffffffffu;
    for (auto b : data) crc = ArtCrcTable[(crc ^ b) & 255u] ^ (crc >> 8);
    return crc ^ 0xffffffffu;
}
bool artDimension(AssetKind kind, const Bytes& data, int maxDimension)
{
    if (kind == AssetKind::Bmd)
        return data.size() >= 4 && data[0]=='B' && data[1]=='M' && data[2]=='D' &&
               (data[3] == 10 || data[3] == 12);
    int w=0, h=0;
    if (kind == AssetKind::Ozt)
    {
        if (data.size()<22 || data[20]!=32) return false;
        w=data[16] | (int(data[17])<<8); h=data[18] | (int(data[19])<<8);
        if (static_cast<std::uint64_t>(w)*h*4 + 22 != data.size()) return false;
    }
    else
    {
        if (data.size()<=24) return false;
        tjhandle tj=tjInitDecompress();
        if (!tj) return false;
        int subsamp=0, cs=0;
        const int result=tjDecompressHeader3(tj,data.data()+24,static_cast<unsigned long>(data.size()-24),
                                             &w,&h,&subsamp,&cs);
        tjDestroy(tj);
        if (result!=0) return false;
    }
    return w>0 && h>0 && w<=maxDimension && h<=maxDimension;
}
// Keep the warm-up thread from building a second, unused mesh or texture. The
// foreground still validates the entire record; a broken pack falls back lazily.
std::optional<fs::path> artPath(const Address& addr)
{
    const auto cache = addr.root / "HDCache";
    auto at = cache / "Rebuilt-v1";
    if (!safeDirectory(cache, false) || !safeDirectory(at, false)) return {};
    const auto key = asciiLower(utf8(addr.relative));
    const fs::path normalized(std::u8string(key.begin(), key.end()));
    for (const auto& part : normalized.parent_path())
    {
        at /= part;
        if (!safeDirectory(at, false)) return {};
    }
    auto file = at / normalized.filename();
    file += ".mhd";
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(file, ec)) || ec) return {};
    return file;
}

bool artRigMatches(const fs::path& path, std::uint32_t expectedSize, std::uint32_t expectedCrc)
{
    // Loading 477 distinct player models used to reread >1.5 GiB of the same
    // 3 MiB animation file. Recheck metadata before reusing its fingerprint and
    // reject a rig modified while it was being fingerprinted. Restart after
    // installing a different data set (the client also holds decoded bones).
    static std::mutex mutex;
    static fs::path lastPath;
    static fs::file_time_type lastStamp{};
    static std::uintmax_t lastSize = 0;
    static std::uint32_t lastCrc = 0;
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec || size != expectedSize || size == 0 || size > MaxModel) return false;
    const auto stamp = fs::last_write_time(path, ec);
    if (ec) return false;
    const std::lock_guard guard(mutex);
    if (path == lastPath && stamp == lastStamp && size == lastSize) return lastCrc == expectedCrc;
    const auto rig = loadOriginal(path, MaxModel);
    if (!rig || rig->size() != size || fs::last_write_time(path, ec) != stamp || ec) return false;
    lastCrc = artCrc(*rig);
    lastSize = size;
    lastStamp = stamp;
    lastPath = path;
    return lastCrc == expectedCrc;
}

std::optional<Bytes> readArt(AssetKind kind, const Address& addr,
                             std::span<const std::uint8_t> original, int deviceLimit)
{
    const auto candidate = artPath(addr);
    if (!candidate) return {};
    const auto& file = *candidate;
    const auto pathKey = asciiLower(utf8(addr.relative));
    std::error_code ec;
    const auto total=fs::file_size(file,ec);
    constexpr std::size_t headerSize=44;
    const auto limit=kind==AssetKind::Bmd ? MaxModel : MaxTexture;
    if (ec || total<=headerSize || total-headerSize>limit || original.empty() || original.size()>limit)
        return {};
    std::ifstream stream(file,std::ios::binary);
    std::array<std::uint8_t,headerSize> h{};
    if (!stream.read(reinterpret_cast<char*>(h.data()),h.size())) return {};
    constexpr std::array<std::uint8_t,8> tag{'M','U','R','M','D','0','0','1'};
    if (!std::equal(tag.begin(),tag.end(),h.begin())) return {};
    auto u32=[&](unsigned i) {
        return std::uint32_t(h[i]) | (std::uint32_t(h[i+1])<<8) |
               (std::uint32_t(h[i+2])<<16) | (std::uint32_t(h[i+3])<<24);
    };
    const auto keyBytes=std::span(reinterpret_cast<const std::uint8_t*>(pathKey.data()),pathKey.size());
    if (u32(8)!=static_cast<unsigned>(kind) || u32(12)!=original.size() ||
        u32(16)!=artCrc(original) || u32(28)!=total-headerSize ||
        u32(36)>static_cast<unsigned>(deviceLimit) || u32(40)!=artCrc(keyBytes)) return {};
    if (kind==AssetKind::Bmd && asciiLower(utf8(*addr.relative.begin()))=="player" &&
        asciiLower(utf8(addr.relative.filename()))!="player.bmd")
    {
        const auto skeleton=caseChild(addr.root / *addr.relative.begin(),"Player.bmd");
        if (!artRigMatches(skeleton,u32(20),u32(24))) return {};
    }
    else if (u32(20)!=0 || u32(24)!=0) return {};
    Bytes result(static_cast<std::size_t>(total-headerSize));
    if (!stream.read(reinterpret_cast<char*>(result.data()),static_cast<std::streamsize>(result.size())) ||
        artCrc(result)!=u32(32) || !artDimension(kind,result,deviceLimit)) return {};
    return result;
}
