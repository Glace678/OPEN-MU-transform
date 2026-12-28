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
#include <cwctype>
#include <doctest.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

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

    std::wstring PathFor(const char* name) const { return (directory / name).wstring() + L".tga"; }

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

namespace
{
std::wstring ToLowerAscii(std::wstring text)
{
    for (wchar_t& ch : text)
    {
        if (ch >= L'A' && ch <= L'Z')
            ch = static_cast<wchar_t>(ch + (L'a' - L'A'));
    }
    return text;
}

std::wstring ToUpperAscii(std::wstring text)
{
    for (wchar_t& ch : text)
    {
        if (ch >= L'a' && ch <= L'z')
            ch = static_cast<wchar_t>(ch - (L'a' - L'A'));
    }
    return text;
}

class BoundedGlobalBitmap : public CGlobalBitmap
{
public:
    void SetNonamedEnd(GLuint endIndex) { m_uiNonamedIndexEnd = endIndex; }
    GLuint ProbeAvailable(GLuint seed) { return FindAvailableTextureIndex(seed); }
};
}

TEST_CASE("sprite_texture_filename_index_case_insensitive")
{
    TinyBitmaps files;
    const auto mixed = files.Write("MixedCase", 2, 4);
    const auto replacement = files.Write("Replacement", 4, 2);

    REQUIRE(Bitmaps.LoadImage(kLoginSlot, mixed));
    CHECK(Bitmaps.FindTexture(L"") == nullptr);
    CHECK(Bitmaps.FindTexture(ToLowerAscii(mixed)) == Bitmaps.FindTexture(kLoginSlot));
    CHECK(Bitmaps.FindTexture(ToUpperAscii(mixed)) == Bitmaps.FindTexture(kLoginSlot));

    // Unloading an earlier slot must not drop the index entry after another slot takes ownership.
    REQUIRE(Bitmaps.LoadImage(kOtherSlot, mixed));
    Bitmaps.UnloadImage(kLoginSlot, true);
    CHECK(Bitmaps.FindTexture(ToLowerAscii(mixed)) == Bitmaps.FindTexture(kOtherSlot));

    REQUIRE(Bitmaps.LoadImage(kOtherSlot, replacement));
    CHECK(Bitmaps.FindTexture(ToLowerAscii(mixed)) == nullptr);
    CHECK(Bitmaps.FindTexture(ToUpperAscii(replacement)) == Bitmaps.FindTexture(kOtherSlot));

    Bitmaps.UnloadImage(kOtherSlot, true);
    CHECK(Bitmaps.FindTexture(ToUpperAscii(replacement)) == nullptr);
}

TEST_CASE("sprite_texture_nonamed_wraparound_and_exhaustion")
{
    TinyBitmaps files;
    BoundedGlobalBitmap store;
    CHECK(store.ProbeAvailable(BITMAP_NONAMED_TEXTURES_END - 1) == BITMAP_UNKNOWN);
    CHECK(store.ProbeAvailable(BITMAP_NONAMED_TEXTURES_END) == BITMAP_UNKNOWN);

    store.SetNonamedEnd(BITMAP_NONAMED_TEXTURES_BEGIN + 4);
    const auto first = store.LoadImage(files.Write("slot1", 2, 2));
    const auto second = store.LoadImage(files.Write("slot2", 2, 2));
    const auto third = store.LoadImage(files.Write("slot3", 2, 2));
    CHECK(first == BITMAP_NONAMED_TEXTURES_BEGIN + 1);
    CHECK(second == BITMAP_NONAMED_TEXTURES_BEGIN + 2);
    CHECK(third == BITMAP_NONAMED_TEXTURES_BEGIN + 3);

    const auto overflow = store.LoadImage(files.Write("slot4", 2, 2));
    CHECK(overflow == BITMAP_UNKNOWN);
    CHECK(store.FindTexture(BITMAP_UNKNOWN) == nullptr);

    const std::array<ModelBitmapRequest, 2> exhaustedBatch{{
        {files.Write("batch_full_a", 2, 2)},
        {files.Write("batch_full_b", 2, 2)},
    }};
    std::array<GLuint, 2> exhaustedIds{0, 0};
    store.LoadModelImages(exhaustedBatch, [&](std::size_t idx, GLuint id) { exhaustedIds[idx] = id; }, 2);
    CHECK(exhaustedIds[0] == BITMAP_UNKNOWN);
    CHECK(exhaustedIds[1] == BITMAP_UNKNOWN);

    store.UnloadImage(second, true);
    const auto reused = store.LoadImage(files.Write("slot_reused", 2, 2));
    CHECK(reused == second);
    CHECK(store.LoadImage(files.Write("slot_full_again", 2, 2)) == BITMAP_UNKNOWN);

    // Dense wraparound across 2,000 occupied slots must complete iteratively without recursion.
    store.UnloadAllImages();
    constexpr GLuint kDenseSlots = 2001;
    store.SetNonamedEnd(BITMAP_NONAMED_TEXTURES_BEGIN + kDenseSlots + 1);
    GLuint lastSlot = BITMAP_UNKNOWN;
    for (GLuint i = 0; i < kDenseSlots; ++i)
    {
        const auto name = "dense_" + std::to_string(i);
        lastSlot = store.LoadImage(files.Write(name.c_str(), 1, 1));
        REQUIRE(lastSlot == BITMAP_NONAMED_TEXTURES_BEGIN + 1 + i);
    }
    store.UnloadImage(lastSlot, true);
    const auto wrapped = store.LoadImage(files.Write("dense_wrapped", 1, 1));
    CHECK(wrapped == lastSlot);
}

TEST_CASE("sprite_texture_model_batch_case_dedup")
{
    TinyBitmaps files;
    const auto fooMixed = files.Write("Foo", 2, 4);
    const auto barMixed = files.Write("Bar", 4, 2);
    const auto fooLower = files.PathFor("foo");

    const auto uploadsBeforePair = graphics.uploads;
    const std::array<ModelBitmapRequest, 2> pairBatch{{{fooMixed}, {fooLower}}};
    std::array<GLuint, 2> pairIds{BITMAP_UNKNOWN, BITMAP_UNKNOWN};
    Bitmaps.LoadModelImages(pairBatch, [&](std::size_t idx, GLuint id) { pairIds[idx] = id; }, 2);
    REQUIRE(pairIds[0] != BITMAP_UNKNOWN);
    CHECK(pairIds[1] == pairIds[0]);
    CHECK(Bitmaps.FindTexture(pairIds[0])->Ref == 2);
    CHECK(graphics.uploads == uploadsBeforePair + 1);

    Bitmaps.UnloadAllImages();
    const auto uploadsBeforeParallel = graphics.uploads;
    const std::array<ModelBitmapRequest, 3> parallelBatch{{{fooMixed}, {barMixed}, {fooLower}}};
    std::array<GLuint, 3> parallelIds{BITMAP_UNKNOWN, BITMAP_UNKNOWN, BITMAP_UNKNOWN};
    Bitmaps.LoadModelImages(parallelBatch, [&](std::size_t idx, GLuint id) { parallelIds[idx] = id; }, 2);
    REQUIRE(parallelIds[0] != BITMAP_UNKNOWN);
    REQUIRE(parallelIds[1] != BITMAP_UNKNOWN);
    CHECK(parallelIds[0] != parallelIds[1]);
    CHECK(parallelIds[2] == parallelIds[0]);
    CHECK(Bitmaps.FindTexture(parallelIds[0])->Ref == 2);
    CHECK(Bitmaps.FindTexture(parallelIds[1])->Ref == 1);
    CHECK(graphics.uploads == uploadsBeforeParallel + 2);
}
