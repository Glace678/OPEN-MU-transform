#include "Render/HD/HDAssetCache.h"
#include <array>
#include <atomic>
#include <bit>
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

void putU16(Bytes& b, int n)
{
    b.push_back(static_cast<std::uint8_t>(n & 255));
    b.push_back(static_cast<std::uint8_t>((n >> 8) & 255));
}
void putU32(Bytes& b, unsigned n)
{
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>((n >> (i * 8)) & 255));
}
void putF32(Bytes& b, float v) { putU32(b, std::bit_cast<unsigned>(v)); }
void putVec3(Bytes& b, std::array<float, 3> p) { for (float x : p) putF32(b, x); }
void putStr32(Bytes& b, std::string_view name)
{
    b.insert(b.end(), name.begin(), name.end());
    b.insert(b.end(), 32 - name.size(), 0);
}
Bytes syntheticBmd(bool external)
{
    Bytes b{'B','M','D',10};
    putStr32(b, external ? "armor_contract" : "player_contract");
    putU16(b, 1); putU16(b, external ? 0 : 2); putU16(b, external ? 0 : 1);
    const std::array<std::array<float, 3>, 5> points{{{0,0,0},{2,0,0},{2,2,0.2f},{0,2,0},{0,1,2}}};
    const std::array<std::array<float, 3>, 5> normals{
        {{0.15f,0.12f,0.98f},{-0.2f,0,0.98f},{-0.15f,-0.12f,0.98f},{0,-0.2f,0.98f},{0,0,1}}};
    putU16(b, 5); putU16(b, 5); putU16(b, 5); putU16(b, 3); putU16(b, 0);
    for (int i = 0; i < 5; ++i) { putU16(b, i == 4); putU16(b, 0xa2ce); putVec3(b, points[i]); }
    for (int i = 0; i < 5; ++i) { putU16(b, i == 4); putU16(b, 0x9832); putVec3(b, normals[i]); putU16(b, i); putU16(b, 0x87ef); }
    for (int i = 0; i < 5; ++i) { putF32(b, points[i][0] / 2); putF32(b, points[i][1] / 2); }
    const std::array<std::array<int, 3>, 3> faces{{{0,1,2},{0,2,3},{0,3,4}}};
    for (int i = 0; i < 3; ++i)
    {
        b.push_back(3); b.push_back(211);
        for (int j = 0; j < 3; ++j) { for (int k = 0; k < 3; ++k) putU16(b, faces[i][k]); putU16(b, 0x1234); }
        b.insert(b.end(), 38, 0x41);
    }
    putStr32(b, "fixture.jpg");
    if (!external)
    {
        putU16(b, 2); b.push_back(1);
        putVec3(b, {2,3,4}); putVec3(b, {5,6,7});
        for (int i = 0; i < 2; ++i)
        {
            b.push_back(0); putStr32(b, i ? "joint" : "root"); putU16(b, i ? 0 : -1);
            putVec3(b, i ? std::array<float, 3>{0,0,0} : std::array<float, 3>{7,-9,5});
            putVec3(b, {2,-2,3});
            putVec3(b, i ? std::array<float, 3>{0,0,0} : std::array<float, 3>{0.4f,0.2f,0.6f});
            putVec3(b, i ? std::array<float, 3>{2.0f,1.2f,0.6f} : std::array<float, 3>{1,2,3});
        }
        b.insert(b.end(), {0x19, 0x29, 0x39, 0x49});
    }
    return b;
}
int countHdcRecords(const fs::path& dataRoot)
{
    int count = 0;
    for (const auto& e : fs::recursive_directory_iterator(dataRoot / "HDCache"))
        if (e.is_regular_file() && e.path().extension() == ".hdc") ++count;
    return count;
}
void runBmdRigCache()
{
    Temp tmp;
    const auto data = tmp.path / "Data";
    fs::create_directories(data / "Player");
    const auto rigPath = data / "Player" / "Player.bmd";
    const auto armorPath = data / "Player" / "ArmorTest.bmd";
    auto rig = syntheticBmd(false);
    const auto armor = syntheticBmd(true);
    put(rigPath, rig);
    put(armorPath, armor);

    CacheInfo info;
    const auto first = ResolveAsset(AssetKind::Bmd, armorPath, armor, {4, 4096, true}, &info);
    expect(first && !first->empty() && !info.hit && info.stored, "initial Player BMD build should store");
    expect(countHdcRecords(data) == 1, "expected exactly one BMD cache record after initial build");

    // Changing texture policy must hit the exact same BMD .hdc record without rebuilding.
    const auto samePolicy = ResolveAsset(AssetKind::Bmd, armorPath, armor, {2, 2048, true}, &info);
    expect(samePolicy && *samePolicy == *first && info.hit && !info.stored,
           "BMD cache key must ignore textureScale and maxTextureDimension");
    expect(countHdcRecords(data) == 1, "texture policy change must not duplicate BMD .hdc records");

    const auto readOnlyHit = ResolveAsset(AssetKind::Bmd, armorPath, armor, {2, 2048, false}, &info);
    expect(readOnlyHit && *readOnlyHit == *first && info.hit && !info.stored,
           "foreground read-only probe should hit normalized BMD record");

    // Modifying Player.bmd with the same size + bumped mtime must invalidate cached rig metadata.
    const auto originalMtime = fs::last_write_time(rigPath);
    rig.back() ^= 0xff;
    put(rigPath, rig);
    fs::last_write_time(rigPath, originalMtime + std::chrono::seconds(2));
    const auto afterMtime = ResolveAsset(AssetKind::Bmd, armorPath, armor, {4, 4096, true}, &info);
    expect(afterMtime && !info.hit && info.stored, "same-size Player.bmd mtime change must invalidate rig cache");
    expect(countHdcRecords(data) == 2, "modified Player.bmd should write a new .hdc record");

    // Modifying Player.bmd with a different size (even with identical mtime) must also invalidate.
    const auto bumpedMtime = fs::last_write_time(rigPath);
    rig.push_back(0x77);
    put(rigPath, rig);
    fs::last_write_time(rigPath, bumpedMtime);
    const auto afterSize = ResolveAsset(AssetKind::Bmd, armorPath, armor, {4, 4096, true}, &info);
    expect(afterSize && !info.hit && info.stored, "Player.bmd size change must invalidate rig cache even on coarse mtime");
    expect(countHdcRecords(data) == 3, "size-changed Player.bmd should write a new .hdc record");
}
}
int main()
{
    try { run(); runArt(); runBmdRigCache(); std::cout << "native HD cache and installed art contract passed\n"; return 0; }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
