// Purpose: verify per-map terrain alpha cutout rules, Kanturu 3rd texture 100 skip, and alphaTest bucket separation.
// Entry points: doctest cases linked into test_map_native_contract.
// Collaborators: TerrainTilePass, TerrainLegacyTiles, TerrainShader, MapManager and GlobalBitmap.
// Invariant: tests restore global world and terrain tile state and use synthetic textures with no game assets.
#include "stdafx.h"
#include "doctest.h"

#include "Render/Core/BindState.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Shaders/TerrainShader.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Terrain/TerrainPipelineParts.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "World/MapInfra/MapManager.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace
{
struct TerrainCutoutTestFixture
{
    const int previousWorld = gMapManager.WorldActive;
    const int previousIndex1 = TerrainIndex1;
    const int previousIndex2 = TerrainIndex2;
    const int previousIndex3 = TerrainIndex3;
    const int previousIndex4 = TerrainIndex4;
    std::array<unsigned char, 4> savedLayer1{};
    std::array<unsigned char, 4> savedLayer2{};
    std::array<float, 4> savedAlpha{};
    std::array<int, 4> indices{
        TERRAIN_INDEX(10, 10),
        TERRAIN_INDEX(11, 10),
        TERRAIN_INDEX(11, 11),
        TERRAIN_INDEX(10, 11),
    };

    TerrainCutoutTestFixture()
    {
        for (std::size_t i = 0; i < indices.size(); ++i)
        {
            savedLayer1[i] = TerrainMappingLayer1[indices[i]];
            savedLayer2[i] = TerrainMappingLayer2[indices[i]];
            savedAlpha[i]  = TerrainMappingAlpha[indices[i]];
        }
        TerrainIndex1 = indices[0];
        TerrainIndex2 = indices[1];
        TerrainIndex3 = indices[2];
        TerrainIndex4 = indices[3];
        Render::Terrain::ResetTerrainBuckets();
    }

    ~TerrainCutoutTestFixture()
    {
        Render::Terrain::ResetTerrainBuckets();
        for (std::size_t i = 0; i < indices.size(); ++i)
        {
            TerrainMappingLayer1[indices[i]] = savedLayer1[i];
            TerrainMappingLayer2[indices[i]] = savedLayer2[i];
            TerrainMappingAlpha[indices[i]]  = savedAlpha[i];
        }
        TerrainIndex1 = previousIndex1;
        TerrainIndex2 = previousIndex2;
        TerrainIndex3 = previousIndex3;
        TerrainIndex4 = previousIndex4;
        gMapManager.WorldActive = previousWorld;
    }

    void SetTileMapping(unsigned char layer1, unsigned char layer2, float cornerAlpha)
    {
        for (int index : indices)
        {
            TerrainMappingLayer1[index] = layer1;
            TerrainMappingLayer2[index] = layer2;
            TerrainMappingAlpha[index]  = cornerAlpha;
        }
    }
};

#if defined(__linux__)
bool WriteUncompressedOzt32(const std::filesystem::path& oztPath, int width, int height,
                            const std::vector<std::uint8_t>& bgra)
{
    std::array<std::uint8_t, 22> header{};
    header[4 + 2]  = 2;  // Uncompressed true-color TGA after 4-byte OZT prefix.
    header[4 + 12] = static_cast<std::uint8_t>(width & 0xFF);
    header[4 + 13] = static_cast<std::uint8_t>((width >> 8) & 0xFF);
    header[4 + 14] = static_cast<std::uint8_t>(height & 0xFF);
    header[4 + 15] = static_cast<std::uint8_t>((height >> 8) & 0xFF);
    header[4 + 16] = 32;
    header[4 + 17] = 8;  // 8-bit alpha, bottom-left origin.
    std::ofstream out(oztPath, std::ios::binary);
    if (!out)
        return false;
    out.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
    out.write(reinterpret_cast<const char*>(bgra.data()), static_cast<std::streamsize>(bgra.size()));
    return out.good();
}

void SavePpmIfRequested(const char* name, int width, int height, const std::vector<std::uint8_t>& rgba)
{
    const char* dumpDir = std::getenv("MU_OMU14_DUMP_DIR");
    if (dumpDir == nullptr || dumpDir[0] == '\0')
        return;
    const std::filesystem::path outPath = std::filesystem::path(dumpDir) / name;
    std::ofstream out(outPath, std::ios::binary);
    if (!out)
        return;
    out << "P6\n" << width << " " << height << "\n255\n";
    for (int y = height - 1; y >= 0; --y)
    {
        for (int x = 0; x < width; ++x)
        {
            const std::size_t off = static_cast<std::size_t>((y * width + x) * 4);
            out.put(static_cast<char>(rgba[off + 0]));
            out.put(static_cast<char>(rgba[off + 1]));
            out.put(static_cast<char>(rgba[off + 2]));
        }
    }
}

bool LoadSyntheticCutoutTextures(const std::filesystem::path& tempDir)
{
    constexpr int texSize = 64;
    auto buildTex = [&](auto pixelFn) {
        std::vector<std::uint8_t> bgra(static_cast<std::size_t>(texSize * texSize * 4), 0);
        for (int y = 0; y < texSize; ++y)
        {
            for (int x = 0; x < texSize; ++x)
            {
                const auto c = pixelFn(x, y);
                const std::size_t off = static_cast<std::size_t>((y * texSize + x) * 4);
                bgra[off + 0] = c[2];
                bgra[off + 1] = c[1];
                bgra[off + 2] = c[0];
                bgra[off + 3] = c[3];
            }
        }
        return bgra;
    };

    const auto p0   = tempDir / "tile0.tga";
    const auto p3   = tempDir / "tile3.tga";
    const auto p100 = tempDir / "tile100.tga";
    const auto bgra0 = buildTex([](int, int) { return std::array<std::uint8_t, 4>{40, 180, 40, 255}; });
    const auto bgra3 = buildTex([](int x, int) {
        const std::uint8_t a = x < 32 ? 255 : 0;
        return std::array<std::uint8_t, 4>{220, 40, 40, a};
    });
    const auto bgra100 = buildTex([](int, int y) {
        const std::uint8_t a = y < 32 ? 255 : 0;
        return std::array<std::uint8_t, 4>{40, 100, 240, a};
    });

    if (!WriteUncompressedOzt32(tempDir / "tile0.OZT", texSize, texSize, bgra0) ||
        !WriteUncompressedOzt32(tempDir / "tile3.OZT", texSize, texSize, bgra3) ||
        !WriteUncompressedOzt32(tempDir / "tile100.OZT", texSize, texSize, bgra100))
    {
        return false;
    }
    return Bitmaps.LoadImage(BITMAP_MAPTILE + 0, p0.wstring(), GL_NEAREST, GL_REPEAT) &&
           Bitmaps.LoadImage(BITMAP_MAPTILE + 3, p3.wstring(), GL_NEAREST, GL_REPEAT) &&
           Bitmaps.LoadImage(BITMAP_MAPTILE + 100, p100.wstring(), GL_NEAREST, GL_REPEAT);
}

void SetupFixedCameraAndTerrain(int widthPx, int heightPx)
{
    constexpr float left = 10.f * TERRAIN_SCALE;
    constexpr float right = 13.f * TERRAIN_SCALE;
    constexpr float bottom = 10.f * TERRAIN_SCALE;
    constexpr float top = 11.f * TERRAIN_SCALE;

    glViewport(0, 0, widthPx, heightPx);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(left, right, bottom, top, -100.f, 100.f);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    GlobalUBO::Instance().SetOrtho(left, right, bottom, top, -100.f, 100.f);

    gMapManager.WorldActive = WD_39KANTURU_3RD;
    TerrainFlag = TERRAIN_MAP_NORMAL;
    FogEnable = false;

    for (int y = 10; y <= 11; ++y)
    {
        for (int x = 10; x <= 13; ++x)
        {
            const int idx = TERRAIN_INDEX(x, y);
            BackTerrainHeight[idx] = 0.f;
            TerrainWall[idx] = 0;
            TerrainMappingAlpha[idx] = 0.f;
            Vector(1.f, 1.f, 1.f, PrimaryTerrainLight[idx]);
            Vector(1.f, 1.f, 1.f, TerrainLight[idx]);
        }
    }
    TerrainMappingLayer1[TERRAIN_INDEX(10, 10)] = 0;
    TerrainMappingLayer1[TERRAIN_INDEX(11, 10)] = 3;
    TerrainMappingLayer1[TERRAIN_INDEX(12, 10)] = 100;
    TerrainMappingLayer2[TERRAIN_INDEX(10, 10)] = 255;
    TerrainMappingLayer2[TERRAIN_INDEX(11, 10)] = 255;
    TerrainMappingLayer2[TERRAIN_INDEX(12, 10)] = 255;
}

std::vector<std::uint8_t> ReadColorBuffer(int widthPx, int heightPx)
{
    glFinish();
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(widthPx * heightPx * 4), 0);
    glReadPixels(0, 0, widthPx, heightPx, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    return pixels;
}

std::array<std::uint8_t, 4> SamplePixel(const std::vector<std::uint8_t>& rgba, int widthPx, int x, int y)
{
    const std::size_t off = static_cast<std::size_t>((y * widthPx + x) * 4);
    return {rgba[off + 0], rgba[off + 1], rgba[off + 2], rgba[off + 3]};
}

void DrawThreeRegressionTiles(bool afterPass)
{
    for (int xi = 10; xi <= 12; ++xi)
    {
        if (afterPass)
            RenderTerrainTile_After(static_cast<float>(xi), 10.f, xi, 10, 1.f, 1, false);
        else
            RenderTerrainTile(static_cast<float>(xi), 10.f, xi, 10, 1.f, 1, false);
    }
}
#endif
}  // namespace

TEST_CASE("Per-map terrain alpha cutout classification mirrors legacy RenderFace")
{
    TerrainCutoutTestFixture fixture;
    using Render::Terrain::TerrainTextureUsesAlphaCutout;

    struct CutoutRule
    {
        int world;
        int cutoutTexture;
    };
    constexpr std::array<CutoutRule, 14> rules{{
        {WD_39KANTURU_3RD, 3},
        {WD_45CURSEDTEMPLE_LV1, 4},
        {WD_45CURSEDTEMPLE_LV2, 4},
        {WD_45CURSEDTEMPLE_LV3, 4},
        {WD_45CURSEDTEMPLE_LV4, 4},
        {WD_45CURSEDTEMPLE_LV5, 4},
        {WD_45CURSEDTEMPLE_LV6, 4},
        {WD_51HOME_6TH_CHAR, 2},
        {WD_69EMPIREGUARDIAN1, 10},
        {WD_70EMPIREGUARDIAN2, 10},
        {WD_71EMPIREGUARDIAN3, 10},
        {WD_72EMPIREGUARDIAN4, 10},
        {WD_73NEW_LOGIN_SCENE, 10},
        {WD_74NEW_CHARACTER_SCENE, 10},
    }};

    for (const CutoutRule& rule : rules)
    {
        gMapManager.WorldActive = rule.world;
        CHECK(TerrainTextureUsesAlphaCutout(rule.cutoutTexture));
        CHECK_FALSE(TerrainTextureUsesAlphaCutout(0));
        CHECK_FALSE(TerrainTextureUsesAlphaCutout(rule.cutoutTexture + 1));
    }

#ifdef ASG_ADD_MAP_KARUTAN
    for (int karutanWorld : {static_cast<int>(WD_80KARUTAN1), static_cast<int>(WD_81KARUTAN2)})
    {
        gMapManager.WorldActive = karutanWorld;
        CHECK(TerrainTextureUsesAlphaCutout(12));
        CHECK_FALSE(TerrainTextureUsesAlphaCutout(0));
        CHECK_FALSE(TerrainTextureUsesAlphaCutout(10));
    }
#endif

    gMapManager.WorldActive = WD_0LORENCIA;
    for (int tex : {2, 3, 4, 10, 12})
    {
        CHECK_FALSE(TerrainTextureUsesAlphaCutout(tex));
    }
}

TEST_CASE("Kanturu 3rd skips texture 100 in shader terrain pass for opaque and blended tiles")
{
    TerrainCutoutTestFixture fixture;
    using Render::Terrain::QueueShaderTerrainTile;
    using Render::Terrain::ShouldSkipShaderTerrainTile;
    using Render::Terrain::SnapshotTerrainBuckets;

    gMapManager.WorldActive = WD_39KANTURU_3RD;
    CHECK(ShouldSkipShaderTerrainTile(100));
    CHECK_FALSE(ShouldSkipShaderTerrainTile(3));
    CHECK_FALSE(ShouldSkipShaderTerrainTile(101));

    // Base layer texture 100 with non-opaque corners -> skipped.
    fixture.SetTileMapping(100, 1, 0.0f);
    QueueShaderTerrainTile(10.f, 10.f, 10, 10);
    CHECK(SnapshotTerrainBuckets().empty());

    // Overlay layer texture 100 with all corners opaque -> active base texture is 100 -> skipped.
    fixture.SetTileMapping(1, 100, 1.0f);
    QueueShaderTerrainTile(10.f, 10.f, 10, 10);
    CHECK(SnapshotTerrainBuckets().empty());

    // Non-Kanturu maps do not skip texture 100.
    gMapManager.WorldActive = WD_0LORENCIA;
    CHECK_FALSE(ShouldSkipShaderTerrainTile(100));
}

TEST_CASE("Terrain draw buckets separate alpha-tested and opaque tiles with identical textures")
{
    TerrainCutoutTestFixture fixture;
    using Render::Terrain::AppendShaderTerrainTile;
    using Render::Terrain::SnapshotTerrainBuckets;
    using Render::Terrain::TileUvLayer;
    using Render::Terrain::TileUvLayers;

    const TileUvLayers sharedLayers{
        TileUvLayer{101u, {0.25f, 0.25f}, false},
        TileUvLayer{102u, {0.25f, 0.25f}, false},
    };

    AppendShaderTerrainTile(sharedLayers, false);
    AppendShaderTerrainTile(sharedLayers, false);
    AppendShaderTerrainTile(sharedLayers, true);

    const auto buckets = SnapshotTerrainBuckets();
    REQUIRE(buckets.size() == 2);

    CHECK(buckets[0].texBase == 101u);
    CHECK(buckets[0].texOverlay == 102u);
    CHECK_FALSE(buckets[0].alphaTest);
    CHECK(buckets[0].indexCount == 12u);

    CHECK(buckets[1].texBase == 101u);
    CHECK(buckets[1].texOverlay == 102u);
    CHECK(buckets[1].alphaTest);
    CHECK(buckets[1].indexCount == 6u);
}

#if defined(__linux__)
TEST_CASE("Fixed-camera shader terrain cutout and Kanturu 3rd after-pass match legacy RenderFace pixels")
{
    if (std::getenv("MU_RUN_TERRAIN_GL_REGRESSION") == nullptr)
        return;

    constexpr int widthPx = 300;
    constexpr int heightPx = 100;
    REQUIRE(SDL_Init(SDL_INIT_VIDEO));
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_Window* window = SDL_CreateWindow("omu14_regression", widthPx, heightPx, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    REQUIRE(window != nullptr);
    SDL_GLContext ctx = SDL_GL_CreateContext(window);
    REQUIRE(ctx != nullptr);

    RHI::Init(nullptr, widthPx, heightPx);
    GlobalUBO::Instance().Create();
    PassthroughShader::Instance().Create();
    IR::Create();
    SetAlphaFuncRef(0.25f);
    glAlphaFunc(GL_GREATER, 0.25f);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glClearColor(32.f / 255.f, 0.f, 48.f / 255.f, 1.f);

    const auto tempDir = std::filesystem::temp_directory_path() / "omu14_terrain_cutout_textures";
    std::filesystem::create_directories(tempDir);
    REQUIRE(LoadSyntheticCutoutTextures(tempDir));
    SetupFixedCameraAndTerrain(widthPx, heightPx);

    // 1. Legacy pass (TerrainShader not created): RenderFace() + RenderFace_After().
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    DisableAlphaBlend();
    DrawThreeRegressionTiles(false);
    DrawThreeRegressionTiles(true);
    IR::Flush();
    const auto legacyPixels = ReadColorBuffer(widthPx, heightPx);
    SavePpmIfRequested("omu14_legacy.ppm", widthPx, heightPx, legacyPixels);

    // 2. Shader pass: QueueShaderTerrainTile() + FlushTerrainBuckets() + RenderFace_After().
    TerrainShader::Instance().Create();
    REQUIRE(TerrainShader::Instance().IsCreated());
    CreateTerrainVBO();
    UploadTerrainLightVBO();

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    DisableAlphaBlend();
    TerrainShader::Instance().Bind();
    TerrainShader::Instance().SetWaterMove(0.f);
    BindVAO(g_VAO_Terrain);
    Render::Terrain::BindCurrentTerrainLightBuffer();
    DrawThreeRegressionTiles(false);
    Render::Terrain::FlushTerrainBuckets();
    CHECK(g_AlphaRef == doctest::Approx(-1.0f));
    BindVAO(0);
    TerrainShader::Instance().Unbind();

    const auto shaderMainPixels = ReadColorBuffer(widthPx, heightPx);
    SavePpmIfRequested("omu14_shader_main.ppm", widthPx, heightPx, shaderMainPixels);

    // Before after-pass: tile 0 opaque green, tile 1 cutout (red left / magenta right), tile 2 skipped (magenta).
    CHECK(SamplePixel(shaderMainPixels, widthPx, 50, 50) == std::array<std::uint8_t, 4>{40, 180, 40, 255});
    CHECK(SamplePixel(shaderMainPixels, widthPx, 125, 50) == std::array<std::uint8_t, 4>{220, 40, 40, 255});
    CHECK(SamplePixel(shaderMainPixels, widthPx, 175, 50) == std::array<std::uint8_t, 4>{32, 0, 48, 255});
    CHECK(SamplePixel(shaderMainPixels, widthPx, 250, 25) == std::array<std::uint8_t, 4>{32, 0, 48, 255});
    CHECK(SamplePixel(shaderMainPixels, widthPx, 250, 75) == std::array<std::uint8_t, 4>{32, 0, 48, 255});

    DrawThreeRegressionTiles(true);
    IR::Flush();
    const auto shaderFullPixels = ReadColorBuffer(widthPx, heightPx);
    SavePpmIfRequested("omu14_shader_full.ppm", widthPx, heightPx, shaderFullPixels);

    // After RenderTerrainTile_After(): tile 2 (Kanturu 3rd tex 100) draws opaque blue top half (GL y=75)
    // and discards alpha=0 bottom half (GL y=25).
    CHECK(SamplePixel(shaderFullPixels, widthPx, 250, 75) == std::array<std::uint8_t, 4>{40, 100, 240, 255});
    CHECK(SamplePixel(shaderFullPixels, widthPx, 250, 25) == std::array<std::uint8_t, 4>{32, 0, 48, 255});

    // Compare shader + after-pass against legacy RenderFace + after-pass across the whole frame.
    int mismatchCount = 0;
    for (std::size_t i = 0; i < legacyPixels.size(); i += 4)
    {
        const int dr = std::abs(static_cast<int>(legacyPixels[i + 0]) - static_cast<int>(shaderFullPixels[i + 0]));
        const int dg = std::abs(static_cast<int>(legacyPixels[i + 1]) - static_cast<int>(shaderFullPixels[i + 1]));
        const int db = std::abs(static_cast<int>(legacyPixels[i + 2]) - static_cast<int>(shaderFullPixels[i + 2]));
        if (dr > 2 || dg > 2 || db > 2)
            ++mismatchCount;
    }
    CHECK(mismatchCount == 0);

    DestroyTerrainVBO();
    IR::Destroy();
    TerrainShader::Instance().Destroy();
    PassthroughShader::Instance().Destroy();
    GlobalUBO::Instance().Destroy();
    Bitmaps.UnloadImage(BITMAP_MAPTILE + 0, true);
    Bitmaps.UnloadImage(BITMAP_MAPTILE + 3, true);
    Bitmaps.UnloadImage(BITMAP_MAPTILE + 100, true);
    std::filesystem::remove_all(tempDir);
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
#endif
