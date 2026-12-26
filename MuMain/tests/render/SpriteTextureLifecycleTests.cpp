// Exercise the real bitmap store and Sprite across load, resize and retirement.
// Only the GPU upload and draw submission endpoints are recording boundaries.
#include "stdafx.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Sprites/Sprite.h"

#include <array>
#include <cerrno>
#include <cstdlib>
#include <doctest.h>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <system_error>

CErrorReport g_ErrorReport;
CGlobalBitmap Bitmaps;
unsigned int WindowHeight = REFERENCE_HEIGHT;

namespace
{
constexpr GLuint kLoginSlot = BITMAP_LOG_IN + 2;
constexpr GLuint kOtherSlot = BITMAP_LOG_IN + 3;
constexpr unsigned kOztHeaderSize = 22;
constexpr unsigned kBgraBits = 32;
constexpr unsigned kAlphaBits = 8;
constexpr unsigned kTrueColorTga = 2;
constexpr std::array<unsigned char, 4> kBgra{13, 47, 131, 255};
constexpr std::array<unsigned char, 4> kRgba{131, 47, 13, 255};

struct GraphicsCalls
{
    unsigned uploads = 0;
    unsigned releases = 0;
    unsigned draws = 0;
    unsigned binds = 0;
    int lastSlot = -1;
    bool textured = false;
    RHI::TextureDesc lastUpload{};
    std::array<unsigned char, 4> firstPixel{};
};

constinit GraphicsCalls graphics;

std::filesystem::path MakeTemporaryDirectory()
{
    auto name = (std::filesystem::temp_directory_path() / "mu-sprite-texture-XXXXXX").string();
    if (!mkdtemp(name.data()))
        throw std::system_error(errno, std::generic_category(), "mkdtemp");
    return std::filesystem::path(name);
}

struct TinyBitmaps
{
    TinyBitmaps()
    {
        g_CoreProfile = true; // The fixture records submissions, not OpenGL state.
        g_HDRemaster = false;
        g_fScreenRate_x = g_fScreenRate_y = 1.0f;
    }

    ~TinyBitmaps()
    {
        if (!retireAtShutdown)
            Bitmaps.UnloadAllImages();
        g_CoreProfile = savedCoreProfile;
        g_HDRemaster = savedRemaster;
        g_fScreenRate_x = savedScaleX;
        g_fScreenRate_y = savedScaleY;
        std::error_code ignored;
        std::filesystem::remove_all(directory, ignored);
    }

    std::wstring Write(const char* name, unsigned char width, unsigned char height) const
    {
        // The legacy OZT container is a 4-byte prefix and a standard BGRA TGA.
        std::array<unsigned char, kOztHeaderSize> header{};
        header[6] = kTrueColorTga;
        header[16] = width;
        header[18] = height;
        header[20] = kBgraBits;
        header[21] = kAlphaBits;
        const auto stem = directory / name;
        std::ofstream file(stem.string() + ".OZT", std::ios::binary);
        file.write(reinterpret_cast<const char*>(header.data()), header.size());
        for (unsigned pixel = 0; pixel < unsigned(width) * height; ++pixel)
            file.write(reinterpret_cast<const char*>(kBgra.data()), kBgra.size());
        file.close();
        REQUIRE(file.good());
        return stem.wstring() + L".tga";
    }

    void LeaveStoreForShutdown() { retireAtShutdown = true; }

private:
    std::filesystem::path directory = MakeTemporaryDirectory();
    bool retireAtShutdown = false;
    bool savedCoreProfile = g_CoreProfile;
    bool savedRemaster = g_HDRemaster;
    float savedScaleX = g_fScreenRate_x;
    float savedScaleY = g_fScreenRate_y;
};

void ExpectTexturedDraw(CSprite& sprite, GLuint slot)
{
    const auto draws = graphics.draws;
    const auto binds = graphics.binds;
    sprite.Show();
    sprite.Render();
    CHECK(graphics.draws == draws + 1);
    CHECK(graphics.binds == binds + 1);
    CHECK(graphics.lastSlot == static_cast<int>(slot));
    CHECK(graphics.textured);
}

void ExpectNoDraw(CSprite& sprite)
{
    const auto draws = graphics.draws;
    const auto binds = graphics.binds;
    sprite.Show();
    sprite.Render();
    CHECK(graphics.draws == draws);
    CHECK(graphics.binds == binds);
}
}

namespace RHI
{
const Caps& GetCaps()
{
    static const Caps caps{.maxTextureSize = 1024};
    return caps;
}

TextureHandle CreateTexture(const TextureDesc& desc, const void* pixels)
{
    REQUIRE(pixels != nullptr);
    const auto* rgba = static_cast<const unsigned char*>(pixels);
    std::copy_n(rgba, graphics.firstPixel.size(), graphics.firstPixel.begin());
    graphics.lastUpload = desc;
    return TextureHandle{++graphics.uploads};
}

void DestroyTexture(TextureHandle handle)
{
    if (handle.IsValid())
        ++graphics.releases;
}
}

void BindTexture(int slot)
{
    graphics.lastSlot = slot;
    ++graphics.binds;
}

PassthroughShader& PassthroughShader::Instance()
{
    static PassthroughShader shader;
    return shader;
}

PassthroughShader::~PassthroughShader() = default;

void PassthroughShader::SetUseTexture(bool use)
{
    graphics.textured = use;
}

namespace IR
{
void Begin(GLenum) { ++graphics.draws; }
void Color4ub(uint8_t, uint8_t, uint8_t, uint8_t) {}
void TexCoord2f(float, float) {}
void Vertex2f(float, float) {}
void End() {}
}

TEST_CASE("sprite_texture_unload_reload")
{
    TinyBitmaps files;
    const auto original = files.Write("original", 2, 4);
    const auto replacement = files.Write("replacement", 4, 2);
    REQUIRE(Bitmaps.LoadImage(kLoginSlot, original));
    REQUIRE(Bitmaps.LoadImage(kLoginSlot, original));
    CHECK(graphics.firstPixel == kRgba);

    CSprite oldSprite;
    oldSprite.Create(2, 4, kLoginSlot, 0, nullptr, 0, 0, true);
    oldSprite.SetSizeArt(5, 7);
    const auto releases = graphics.releases;
    Bitmaps.UnloadImage(kLoginSlot);
    CHECK(graphics.releases == releases);
    CHECK(oldSprite.GetTexWidth() == 2);
    CHECK(oldSprite.GetTexHeight() == 4);
    ExpectTexturedDraw(oldSprite, kLoginSlot);

    oldSprite.Show(false);
    Bitmaps.UnloadImage(kLoginSlot);
    CHECK(graphics.releases == releases + 1);
    CHECK(Bitmaps.FindTexture(kLoginSlot) == nullptr);
    g_fScreenRate_x = g_fScreenRate_y = 2.0f;
    CSprite::RefreshAllResolutionScales();
    CHECK(oldSprite.GetWidth() == 10);
    CHECK(oldSprite.GetHeight() == 14);
    CHECK(oldSprite.GetTexWidth() == 0);
    CHECK(oldSprite.GetTexHeight() == 0);
    ExpectNoDraw(oldSprite);

    REQUIRE(Bitmaps.LoadImage(kLoginSlot, replacement));
    CHECK(graphics.lastUpload.width == 4);
    CHECK(graphics.lastUpload.height == 2);
    CSprite::RefreshAllResolutionScales();
    CHECK(oldSprite.GetTexWidth() == 0);
    ExpectNoDraw(oldSprite);

    CSprite newSprite;
    newSprite.Create(4, 2, kLoginSlot);
    CHECK(newSprite.GetTexWidth() == 4);
    CHECK(newSprite.GetTexHeight() == 2);
    ExpectTexturedDraw(newSprite, kLoginSlot);

    oldSprite.Create(4, 2, kLoginSlot);
    CHECK(oldSprite.GetTexWidth() == 4);
    CHECK(oldSprite.GetTexHeight() == 2);
    ExpectTexturedDraw(oldSprite, kLoginSlot);
}

TEST_CASE("sprite_texture_forced_retirement")
{
    TinyBitmaps files;
    const auto original = files.Write("shared", 2, 4);
    REQUIRE(Bitmaps.LoadImage(kLoginSlot, original));
    REQUIRE(Bitmaps.LoadImage(kLoginSlot, original));
    REQUIRE(Bitmaps.LoadImage(kOtherSlot, original));
    REQUIRE(Bitmaps.FindTexture(kLoginSlot)->Ref == 2);

    CSprite retired;
    CSprite unrelated;
    retired.Create(2, 4, kLoginSlot);
    unrelated.Create(2, 4, kOtherSlot);
    Bitmaps.UnloadImage(kLoginSlot, true);
    CSprite::RefreshAllResolutionScales();
    CHECK(Bitmaps.FindTexture(kLoginSlot) == nullptr);
    CHECK(retired.GetTexWidth() == 0);
    ExpectNoDraw(retired);
    CHECK(unrelated.GetTexWidth() == 2);
    ExpectTexturedDraw(unrelated, kOtherSlot);
}

TEST_CASE("sprite_texture_replace_occupied_slot")
{
    TinyBitmaps files;
    REQUIRE(Bitmaps.LoadImage(kLoginSlot, files.Write("old", 2, 4)));
    CSprite sprite;
    sprite.Create(2, 4, kLoginSlot);
    ExpectTexturedDraw(sprite, kLoginSlot);

    // Different filenames in an occupied slot take the loader's forced replacement path.
    REQUIRE(Bitmaps.LoadImage(kLoginSlot, files.Write("new", 4, 2)));
    REQUIRE(Bitmaps.FindTexture(kLoginSlot) != nullptr);
    CHECK(sprite.GetTexWidth() == 0);
    ExpectNoDraw(sprite);

    sprite.Create(4, 2, kLoginSlot);
    CHECK(sprite.GetTexWidth() == 4);
    ExpectTexturedDraw(sprite, kLoginSlot);
}

TEST_CASE("sprite_texture_bulk_release")
{
    TinyBitmaps files;
    const auto reused = Bitmaps.LoadImage(files.Write("dynamic", 2, 2));
    REQUIRE(reused != BITMAP_UNKNOWN);
    CSprite retired;
    retired.Create(2, 2, reused);
    ExpectTexturedDraw(retired, reused);

    Bitmaps.UnloadAllImages();
    CSprite::RefreshAllResolutionScales();
    CHECK(retired.GetTexWidth() == 0);
    REQUIRE(Bitmaps.LoadImage(files.Write("new-dynamic", 4, 4)) == reused);
    ExpectNoDraw(retired);

    CSprite colorQuad;
    colorQuad.Create(8, 8);
    colorQuad.Show();
    const auto draws = graphics.draws;
    const auto binds = graphics.binds;
    colorQuad.Render();
    CHECK(graphics.draws == draws + 1);
    CHECK(graphics.binds == binds);
    CHECK_FALSE(graphics.textured);
}

TEST_CASE("sprite_texture_query_before_load")
{
    TinyBitmaps files;
    constexpr GLuint kQuickCacheSlot = BITMAP_MAPTILE_BEGIN;
    const auto firstImage = files.Write("tile_first", 4, 2);
    const auto secondImage = files.Write("tile_second", 2, 4);

    // Querying an unloaded QuickCache index seeds m_pNullBitmap in CBitmapCache.
    BITMAP_t* missing = Bitmaps.GetTexture(kQuickCacheSlot);
    REQUIRE(missing != nullptr);
    CHECK(missing->TextureNumber == 0);
    CHECK(std::wstring_view(missing->FileName) == L"CGlobalBitmap::GetTexture Error!!!");
    CHECK(Bitmaps.FindTexture(kQuickCacheSlot) == nullptr);

    // RegisterTexture must invalidate the negative cache entry so lookups see the new bitmap.
    REQUIRE(Bitmaps.LoadImage(kQuickCacheSlot, firstImage));
    BITMAP_t* loaded = Bitmaps.FindTexture(kQuickCacheSlot);
    REQUIRE(loaded != nullptr);
    CHECK(loaded->BitmapIndex == kQuickCacheSlot);
    CHECK(loaded->TextureNumber != 0);
    CHECK(loaded->Width == 4.0f);
    CHECK(loaded->Height == 2.0f);
    CHECK(Bitmaps.GetTexture(kQuickCacheSlot) == loaded);

    // Unload clears the cache; querying again re-seeds m_pNullBitmap, which reload must clear.
    Bitmaps.UnloadImage(kQuickCacheSlot);
    CHECK(Bitmaps.FindTexture(kQuickCacheSlot) == nullptr);
    CHECK(Bitmaps.GetTexture(kQuickCacheSlot)->TextureNumber == 0);

    REQUIRE(Bitmaps.LoadImage(kQuickCacheSlot, secondImage));
    BITMAP_t* reloaded = Bitmaps.FindTexture(kQuickCacheSlot);
    REQUIRE(reloaded != nullptr);
    CHECK(reloaded->TextureNumber != 0);
    CHECK(reloaded->Width == 2.0f);
    CHECK(reloaded->Height == 4.0f);
    CHECK(Bitmaps.GetTexture(kQuickCacheSlot) == reloaded);
}

TEST_CASE("sprite_texture_bitmap_cache_overwrite")
{
    CBitmapCache cache;
    REQUIRE(cache.Create());

    BITMAP_t first{};
    first.TextureNumber = 101;
    BITMAP_t second{};
    second.TextureNumber = 202;

    const std::array<GLuint, 4> mapCacheSlots{
        BITMAP_PLAYER_TEXTURE_END,
        kLoginSlot,
        BITMAP_EFFECT_TEXTURE_BEGIN,
        BITMAP_NONAMED_TEXTURES_BEGIN + 1,
    };

    for (GLuint slot : mapCacheSlots)
    {
        // Null pointers must never be stored in map caches where Find() increments dwCallCount.
        cache.Add(slot, nullptr);
        BITMAP_t* out = &first;
        CHECK_FALSE(cache.Find(slot, &out));

        cache.Add(slot, &first);
        REQUIRE(cache.Find(slot, &out));
        CHECK(out == &first);

        cache.Add(slot, &second);
        REQUIRE(cache.Find(slot, &out));
        CHECK(out == &second);
    }
}

TEST_CASE("sprite_texture_static_shutdown")
{
    TinyBitmaps files;
    REQUIRE(Bitmaps.LoadImage(kLoginSlot, files.Write("shutdown", 2, 2)));
    CSprite transient;
    transient.Create(2, 2, kLoginSlot);
    CHECK(transient.GetTexWidth() == 2);

    // The global store will now tear down after the lazily constructed registry.
    files.LeaveStoreForShutdown();
}
