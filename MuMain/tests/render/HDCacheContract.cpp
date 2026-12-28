#include "Render/HD/HDAssetCache.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace mu::hd;
using Bytes = std::vector<std::uint8_t>;
namespace
{
void expect(bool test, const char* message) { if (!test) throw std::runtime_error(message); }
struct Temp
{
    fs::path path;
    Temp()
    {
        const auto t = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int i=0; i<64; ++i)
        {
            path = fs::temp_directory_path() / ("mu-hd-cache-contract-" + std::to_string(t) + "-" + std::to_string(i));
            if (fs::create_directory(path)) return;
        }
        throw std::runtime_error("no exclusive fixture directory");
    }
    ~Temp() { std::error_code ec; fs::remove_all(path, ec); }
};
Bytes texture(unsigned width = 8, unsigned height = 8)
{
    Bytes tex(22 + width * height * 4);
    tex[6] = 2;
    tex[16] = static_cast<std::uint8_t>(width); tex[17] = static_cast<std::uint8_t>(width >> 8);
    tex[18] = static_cast<std::uint8_t>(height); tex[19] = static_cast<std::uint8_t>(height >> 8);
    tex[20] = 32; tex[21] = 8;
    for (std::size_t i=22; i<tex.size(); i+=4)
    {
        tex[i] = 15; tex[i+1] = 72; tex[i+2] = 222; tex[i+3] = (i % 12) ? 255 : 0;
    }
    return tex;
}
void put(const fs::path& p, const Bytes& bytes)
{
    std::ofstream out(p, std::ios::binary);
    expect(static_cast<bool>(out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size())), "fixture write");
}
std::uint32_t crc(std::span<const std::uint8_t> bytes)
{
    std::uint32_t c = 0xffffffffu;
    for (auto b : bytes)
    {
        c ^= b;
        for (int bit = 0; bit < 8; ++bit) c = (c >> 1) ^ ((c & 1u) ? 0xedb88320u : 0);
    }
    return c ^ 0xffffffffu;
}
void field(Bytes& bytes, unsigned at, std::uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) bytes[at + i] = static_cast<std::uint8_t>(value >> (i * 8));
}
Bytes record(int version, AssetKind kind, const std::string& route, const Bytes& source,
             const Bytes& hd, unsigned size, const Bytes& rig = {})
{
    Bytes raw{'M','U','R','M','D','0','0',static_cast<std::uint8_t>('0' + version)};
    raw.resize(44);
    field(raw, 8, static_cast<std::uint32_t>(kind));
    field(raw, 12, static_cast<std::uint32_t>(source.size()));
    field(raw, 16, crc(source));
    field(raw, 20, static_cast<std::uint32_t>(rig.size()));
    field(raw, 24, crc(rig));
    field(raw, 28, static_cast<std::uint32_t>(hd.size()));
    field(raw, 32, crc(hd));
    field(raw, 36, size);
    field(raw, 40, crc({reinterpret_cast<const std::uint8_t*>(route.data()), route.size()}));
    raw.insert(raw.end(), hd.begin(), hd.end());
    return raw;
}
void runArt()
{
    Temp tmp;
    const auto data = tmp.path / "Data";
    const auto v2 = data / "HDCache" / "Rebuilt-v2";
    const auto v1 = data / "HDCache" / "Rebuilt-v1";
    for (const char* domain : {"Player","NPC","Item","Monster","World1","World99","Object1",
                               "Object99","Interface","Logo","Skill","Effect"})
        expect(IsRebuiltAssetPath(data / domain / "a.OZT", AssetKind::Ozt), domain);
    for (const char* invalid : {"World0","World01","World100","Object100","Objects1","HDCache","Custom"})
        expect(!IsRebuiltAssetPath(data / invalid / "a.OZT", AssetKind::Ozt), invalid);
    const auto src = texture(7, 5);
    const auto old = texture(14, 10);
    const auto hd = texture(28, 20);
    fs::create_directories(data / "Item");
    const auto path = data / "Item" / "Icon.OZT";
    put(path, src);
    expect(!LoadRebuiltAsset(AssetKind::Ozt, path, src, 64).packMounted, "no pack");
    fs::create_directories(v1 / "item");
    const auto legacy = v1 / "item" / "icon.ozt.mhd";
    const auto candidate = v2 / "item" / "icon.ozt.mhd";
    put(legacy, record(1, AssetKind::Ozt, "item/icon.ozt", src, old, 16));
    auto load = [&](const Bytes& original = Bytes{}) {
        return LoadRebuiltAsset(AssetKind::Ozt, path, original.empty() ? src : original, 64);
    };
    expect(load().bytes == old, "v1 padded NPOT");
    auto sameSize = src; sameSize[22] ^= 1;
    put(legacy, record(1, AssetKind::Ozt, "item/icon.ozt", src, sameSize, 8));
    expect(TryRebuiltAsset(AssetKind::Ozt, path, src, 64) == sameSize, "preserve a same-size v1 painter overlay");
    put(legacy, record(1, AssetKind::Ozt, "item/icon.ozt", src, old, 16));
    fs::create_directories(v2 / "item");
    expect(load().bytes == old, "v2 missing entry allows v1");
    const auto good = record(2, AssetKind::Ozt, "item/icon.ozt", src, hd, 28);
    put(candidate, good);
    expect(load().bytes == hd, "v2 pre-padding NPOT");
    expect(!LoadRebuiltAsset(AssetKind::Ozt, path, src, 30).bytes, "padded device limit");
    auto edited = src; edited[23] ^= 1;
    expect(load(edited).packMounted && !load(edited).bytes, "changed source CRC");
    edited.push_back(0);
    expect(!load(edited).bytes, "changed source length");
    auto broken = good; broken.back() ^= 1;
    put(candidate, broken);
    expect(load().packMounted && !load().bytes, "corrupt v2 must use stock, not v1");
    put(candidate, record(2, AssetKind::Ozt, "item/different.ozt", src, hd, 28));
    expect(!load().bytes, "record copied to a different route");
    put(candidate, record(2, AssetKind::Ozt, "item/icon.ozt", src, texture(28, 19), 28));
    expect(!load().bytes, "UV aspect drift");
    put(candidate, record(2, AssetKind::Ozt, "item/icon.ozt", src, sameSize, 7));
    expect(!load().bytes, "v2 must improve dimensions");
    put(candidate, record(2, AssetKind::Ozt, "item/icon.ozt", src, hd, 32));
    expect(!load().bytes, "dishonest dimensions");
    auto appended = good; appended.push_back(0);
    put(candidate, appended);
    expect(!load().bytes, "unexpected pack trailer");
    put(candidate, good);
    StartBackgroundWarmup(data, {4, 64});
    expect(BackgroundWarmupActive() && load().bytes == hd, "background and foreground agree");
    StopBackgroundWarmup();
    expect(!BackgroundWarmupActive(), "stop joins the worker");
    fs::remove(candidate);
    std::error_code ec;
    fs::create_symlink(legacy, candidate, ec);
    if (!ec) expect(load().packMounted && !load().bytes, "linked record must use stock");

    fs::create_directories(data / "Player");
    fs::create_directories(v2 / "player");
    const auto player = data / "Player" / "Helm.bmd";
    const auto rigFile = data / "Player" / "Player.bmd";
    const Bytes original{'B','M','D',10,0}, mesh{'B','M','D',12,1};
    const Bytes rig{'B','M','D',10,3};
    put(rigFile, rig); put(player, original);
    put(v2 / "player" / "helm.bmd.mhd", record(2, AssetKind::Bmd, "player/helm.bmd", original, mesh, 0, rig));
    expect(LoadRebuiltAsset(AssetKind::Bmd, player, original, 4096).bytes == mesh, "shared rig");
    auto rigChanged = rig; rigChanged.push_back(0);
    put(rigFile, rigChanged);
    expect(!LoadRebuiltAsset(AssetKind::Bmd, player, original, 4096).bytes, "changed shared rig");
}
void run()
{
    Temp tmp;
    const auto data = tmp.path / "dAtA";
    fs::create_directories(data / "MonSTer");
    const auto file = data / "MonSTer" / "Stripe.OZT";
    const auto source = texture();
    put(file, source);
    expect(IsTargetPath(file, AssetKind::Ozt) && !IsTargetPath(file, AssetKind::Ozj), "kind filtering");
    expect(IsTargetPath("game\\DATA\\PlAyEr\\face.OZJ", AssetKind::Ozj), "Windows separator or case");
    expect(!IsTargetPath("Data/Interface/texture.OZJ", AssetKind::Ozj) &&
           !IsTargetPath("Data/HDCache/Player/a.BMD", AssetKind::Bmd) &&
           !IsTargetPath("Data/PlayerOther/a.BMD", AssetKind::Bmd), "wrong rendering scope");
    expect(!ResolveAsset(AssetKind::Ozt, file, source, {4,4096,false}) &&
           !fs::exists(data / "HDCache"), "a foreground cold cache must never convert or write");

    constexpr unsigned parties = 8;
    std::array<Bytes,parties> results;
    std::array<CacheInfo,parties> detail;
    std::atomic<bool> start{false};
    std::array<std::thread,parties> threads;
    for (unsigned i=0; i<parties; ++i)
        threads[i] = std::thread([&,i] {
            while (!start.load()) std::this_thread::yield();
            if (auto out = ResolveAsset(AssetKind::Ozt, file, source, {4,4096}, &detail[i]))
                results[i] = std::move(*out);
        });
    start = true;
    for (auto& thread : threads) thread.join();
    unsigned gotHits=0, gotWrites=0;
    for (unsigned i=0; i<parties; ++i)
    {
        expect(!results[i].empty() && results[i] == results[0], "non-identical concurrent output");
        gotHits += detail[i].hit; gotWrites += detail[i].stored;
    }
    expect(gotHits == 7 && gotWrites == 1, "expected one writer with seven cached readers");
    fs::path cache;
    int files=0;
    for (const auto& e : fs::recursive_directory_iterator(data / "HDCache"))
        if (e.is_regular_file())
        {
            expect(e.path().extension() == ".hdc", "leaked temporary record");
            cache = e.path(); ++files;
        }
    expect(files == 1, "one record per key");
    // Keep byte count and header intact to exercise the payload checksum path.
    {
        std::fstream edit(cache, std::ios::in | std::ios::out | std::ios::binary);
        edit.seekp(40); edit.put(static_cast<char>(0x7d));
        expect(static_cast<bool>(edit), "corrupt fixture");
    }
    CacheInfo info;
    auto out = ResolveAsset(AssetKind::Ozt, file, source, {4,4096}, &info);
    expect(out && *out == results[0] && info.stored && !info.hit, "corrupt record not rebuilt");
    expect(ResolveAsset(AssetKind::Ozt, file, source, {4,4096,false}, &info) == out && info.hit,
           "foreground may consume an atomic cache record");
    auto two = ResolveAsset(AssetKind::Ozt, file, source, {2,4096}, &info);
    expect(two && two->size() < out->size() && info.stored && !info.hit, "scale missing from key");
    auto newer = source; newer[23] ^= 7;
    auto other = ResolveAsset(AssetKind::Ozt, file, newer, {4,4096}, &info);
    expect(other && info.stored && !info.hit, "source bytes missing from key");
    for (const auto& e : fs::recursive_directory_iterator(data / "HDCache"))
        if (e.is_regular_file()) expect(e.path().extension() == ".hdc", "temporary file remained");

    const auto readonly = tmp.path / "another" / "Data";
    fs::create_directories(readonly / "NPC");
    put(readonly / "HDCache", Bytes{1}); // portable simulation of unwritable cache directory
    auto transient = ResolveAsset(AssetKind::Ozt, readonly / "NPC" / "stripe.OZT", source, {4,4096}, &info);
    expect(transient && *transient == results[0] && !info.hit && !info.stored && !info.error.empty(),
           "cache write failure should keep usable HD result in memory");
    auto failure = ResolveAsset(AssetKind::Ozt, file, Bytes{1,2,3}, {4,4096}, &info);
    expect(!failure && !info.error.empty(), "failed transform should signal caller to use the original");
}

void runQuotaAndOrphanSweep()
{
    Temp tmp;
    const auto data = tmp.path / "Data";
    const auto cacheV1 = data / "HDCache" / "v1";
    fs::create_directories(data / "Monster");
    fs::create_directories(cacheV1 / "00");

    const auto now = fs::file_time_type::clock::now();
    const auto agedTmp = cacheV1 / "00" / "deadbeef.hdc.tmp";
    const auto agedTmpPid = cacheV1 / "00" / "cafebabe.hdc.123.456.0.tmp";
    const auto freshTmp = cacheV1 / "00" / "inflight.hdc.999.1.tmp";
    put(agedTmp, Bytes{1, 2, 3, 4});
    put(agedTmpPid, Bytes{5, 6, 7, 8});
    put(freshTmp, Bytes{9, 10, 11, 12});
    fs::last_write_time(agedTmp, now - std::chrono::seconds(120));
    fs::last_write_time(agedTmpPid, now - std::chrono::seconds(90));

    constexpr std::uint64_t quotaBytes = 12ULL << 10; // 12 KiB (~2 records at 4x scale)
    constexpr unsigned assetCount = 6;
    std::vector<fs::path> sources;
    std::vector<Bytes> payloads;
    for (unsigned i = 0; i < assetCount; ++i)
    {
        auto tex = texture(8, 8);
        tex[22] = static_cast<std::uint8_t>(i * 37 + 1);
        tex[23] = static_cast<std::uint8_t>(i * 53 + 7);
        const auto assetPath = data / "Monster" / ("Quota_" + std::to_string(i) + ".OZT");
        put(assetPath, tex);
        sources.push_back(assetPath);
        payloads.push_back(std::move(tex));
    }

    std::vector<fs::path> stamped;
    auto stampNewestRecord = [&](std::chrono::seconds age) {
        for (const auto& entry : fs::recursive_directory_iterator(cacheV1))
        {
            if (!entry.is_regular_file() || entry.path().extension() != ".hdc") continue;
            const auto& p = entry.path();
            if (std::find(stamped.begin(), stamped.end(), p) != stamped.end()) continue;
            fs::last_write_time(p, now - age);
            stamped.push_back(p);
        }
    };

    CacheInfo info;
    for (unsigned i = 0; i < assetCount; ++i)
    {
        const auto out = ResolveAsset(AssetKind::Ozt, sources[i], payloads[i], {4, 4096, true, quotaBytes}, &info);
        expect(out && info.stored && !info.hit, "quota fixture asset should build and store");
        stampNewestRecord(std::chrono::seconds((assetCount - i) * 10));
    }

    expect(!fs::exists(agedTmp), "aged .tmp orphan should be swept");
    expect(!fs::exists(agedTmpPid), "aged pid .tmp orphan should be swept");
    expect(fs::exists(freshTmp), "fresh in-flight .tmp file must not be deleted");

    std::uint64_t totalHdcBytes = 0;
    unsigned hdcCount = 0;
    for (const auto& entry : fs::recursive_directory_iterator(cacheV1))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".hdc")
        {
            totalHdcBytes += fs::file_size(entry.path());
            ++hdcCount;
        }
    }
    expect(hdcCount > 0 && totalHdcBytes <= quotaBytes, "total .hdc bytes must stay within quota");
    expect(!ResolveAsset(AssetKind::Ozt, sources.front(), payloads.front(), {4, 4096, false}, &info),
           "oldest-mtime record should have been evicted");
    expect(ResolveAsset(AssetKind::Ozt, sources.back(), payloads.back(), {4, 4096, false}, &info) && info.hit,
           "most recent record should remain cached");

    // maxCacheBytes == 0 must resolve to DefaultMaxCacheBytes (512 MiB) without evicting small entries.
    const auto zeroBudgetOut = ResolveAsset(AssetKind::Ozt, sources.front(), payloads.front(), {4, 4096, true, 0}, &info);
    expect(zeroBudgetOut && info.stored, "zero maxCacheBytes should fall back to default budget");
}
}
int main()
{
    try
    {
        run();
        runQuotaAndOrphanSweep();
        runArt();
        std::cout << "native HD cache and installed art contract passed\n";
        return 0;
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
