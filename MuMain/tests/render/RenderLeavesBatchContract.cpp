// Purpose: verify OMU-15 RenderLeaves world-space batching, CryWolf inactive rain early skip,
// world-space vertex equivalence, and MainScene single-pass weather dispatch predicates.
// Entry points: RenderLeaves(), RenderPlane3D(), IsSpriteWeatherMap(), ShouldRenderSpriteLeaves().
// Invariant: runs headlessly with SDL3 offscreen OpenGL 3.3 Core and synthetic 2x2 TGA textures.
#include "stdafx.h"
#include "IRStreamMeter.h"
#include "App/Platform/Windows/Winmain.h"
#include "Camera/CameraState.h"
#include "Core/Math/ZzzMathLib.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/SceneUBO.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Scenes/MainScene.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/MapManager.h"
#include <SDL3/SDL.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

extern int HeroTile;

extern "C" SEASON3B::CNewUIOptionWindow* __wrap__ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv(const void*)
{
    static SEASON3B::CNewUIOptionWindow optionWindow;
    return &optionWindow;
}

namespace
{
using FrameProfiler::Counter;

constexpr int kWidth  = 128;
constexpr int kHeight = 128;
using Pixels          = std::array<unsigned char, kWidth * kHeight * 3>;

void Require(bool ok, const char* why)
{
    if (!ok)
        throw std::runtime_error(why);
}

std::filesystem::path WriteSolidOzt(const std::filesystem::path& dir, const char* stem)
{
    const auto oztPath = dir / (std::string(stem) + ".ozt");
    // MU OZT format: 4-byte prefix + 18-byte TGA header (22 bytes total) + 2x2 BGRA pixels.
    unsigned char ozt[38] = {};
    ozt[6]                = 2;   // uncompressed true-color
    ozt[16]               = 2;   // width = 2
    ozt[18]               = 2;   // height = 2
    ozt[20]               = 32;  // bpp = 32
    ozt[21]               = 8;   // 8-bit alpha
    for (int i = 0; i < 4; ++i)
    {
        ozt[22 + i * 4 + 0] = 255;
        ozt[22 + i * 4 + 1] = 240;
        ozt[22 + i * 4 + 2] = 220;
        ozt[22 + i * 4 + 3] = 255;
    }
    std::ofstream out(oztPath, std::ios::binary);
    out.write(reinterpret_cast<const char*>(ozt), sizeof(ozt));
    Require(out.good(), "failed to write synthetic OZT");
    return dir / (std::string(stem) + ".tga");
}

void ResetCounters()
{
    FrameProfiler::g_CountersEnabled = true;
    for (int c = 0; c < static_cast<int>(Counter::Count_); ++c)
    {
        FrameProfiler::CounterValue(static_cast<Counter>(c)) = 0;
        for (int p = 0; p < static_cast<int>(FrameProfiler::Pass::Count_); ++p)
            FrameProfiler::CounterValue(static_cast<FrameProfiler::Pass>(p), static_cast<Counter>(c)) = 0;
    }
}

void SetIdentityCameraMatrices()
{
    static constexpr float kIdentity[16] = {1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f,
                                            0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f};
    GlobalUBO::Instance().SetModel(kIdentity);
    GlobalUBO::Instance().SetOrtho(-100.f, 100.f, -100.f, 100.f, -500.f, 500.f);
    std::memset(g_Camera.Matrix, 0, sizeof(g_Camera.Matrix));
    g_Camera.Matrix[0][0] = 1.f;
    g_Camera.Matrix[1][1] = 1.f;
    g_Camera.Matrix[2][2] = 1.f;
}

struct OffscreenDevice
{
    SDL_Window*           window{};
    SDL_GLContext         context{};
    std::filesystem::path tempDir;

    void Start()
    {
        Require(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);
        window  = SDL_CreateWindow("RenderLeaves contract", kWidth, kHeight, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        context = window ? SDL_GL_CreateContext(window) : nullptr;
        Require(context && SDL_GL_MakeCurrent(window, context), SDL_GetError());
        g_CoreProfile = true;
        Require(RHI::Init(nullptr, kWidth, kHeight), "RHI::Init failed");
        RHI::SetViewport(0, 0, kWidth, kHeight);
        GlobalUBO::Instance().Create();
        SceneUBO::Instance().Create();
        PassthroughShader::Instance().Create();
        Require(PassthroughShader::Instance().IsCreated(), "PassthroughShader init failed");
        IR::Create();

        tempDir = std::filesystem::temp_directory_path() / "omu15_leaves_contract";
        std::filesystem::create_directories(tempDir);
        const auto leafPath = WriteSolidOzt(tempDir, "leaf01");
        const auto rainPath = WriteSolidOzt(tempDir, "rain01");
        Require(Bitmaps.LoadImage(BITMAP_LEAF1, leafPath.wstring(), GL_LINEAR, GL_CLAMP_TO_EDGE),
                "LoadImage BITMAP_LEAF1 failed");
        Require(Bitmaps.LoadImage(BITMAP_RAIN, rainPath.wstring(), GL_LINEAR, GL_CLAMP_TO_EDGE),
                "LoadImage BITMAP_RAIN failed");
    }

    void Close()
    {
        Bitmaps.UnloadAllImages();
        IR::Destroy();
        PassthroughShader::Instance().Destroy();
        SceneUBO::Instance().Destroy();
        GlobalUBO::Instance().Destroy();
        RHI::Shutdown();
        if (context)
            SDL_GL_DestroyContext(context);
        if (window)
            SDL_DestroyWindow(window);
        SDL_Quit();
        std::error_code ec;
        std::filesystem::remove_all(tempDir, ec);
    }
};

void PopulateLeaves(int textureType)
{
    for (int i = 0; i < MAX_LEAVES; ++i)
    {
        PARTICLE& p = Leaves[i];
        std::memset(&p, 0, sizeof(p));
        p.Live        = true;
        p.Type        = textureType;
        p.Scale       = 5.f;
        p.Position[0] = -40.f + static_cast<float>(i % 20) * 4.f;
        p.Position[1] = -40.f + static_cast<float>(i / 20) * 8.f;
        p.Position[2] = 0.f;
        p.Angle[0]    = static_cast<float>((i * 17) % 360);
        p.Angle[1]    = static_cast<float>((i * 29) % 360);
        p.Angle[2]    = static_cast<float>((i * 43) % 360);
        p.Light[0]    = 1.f;
        p.Light[1]    = 1.f;
        p.Light[2]    = 1.f;
    }
}

void VerifyWorldSpaceVertexEquivalence()
{
    vec3_t position = {18.5f, -12.25f, 4.75f};
    vec3_t angle    = {33.f, 57.f, 119.f};
    const float w   = 14.f;
    const float h   = 18.f;

    float localMatrix[3][4];
    AngleMatrix(angle, localMatrix);

    float worldMatrix[3][4];
    AngleMatrix(angle, worldMatrix);
    worldMatrix[0][3] = position[0];
    worldMatrix[1][3] = position[1];
    worldMatrix[2][3] = position[2];

    vec3_t corners[4];
    Vector(-w, -w, h, corners[3]);
    Vector(w, w, h, corners[2]);
    Vector(w, w, -h, corners[1]);
    Vector(-w, -w, -h, corners[0]);

    for (int j = 0; j < 4; ++j)
    {
        vec3_t localV, worldV;
        VectorTransform(corners[j], localMatrix, localV);
        VectorAdd(localV, position, localV);
        VectorTransform(corners[j], worldMatrix, worldV);
        for (int axis = 0; axis < 3; ++axis)
        {
            Require(std::fabs(localV[axis] - worldV[axis]) < 1e-5f,
                    "world-space baked vertex does not match SetModel + AngleMatrix");
        }
    }

    // Visual offscreen pixel parity: legacy PushModel/SetModel/PopModel vs baked worldMatrix.
    SetIdentityCameraMatrices();
    EnableAlphaTest();
    DisableDepthTest();
    PassthroughShader::Instance().SetUseFog(false);
    BindTexture(BITMAP_LEAF1);

    RHI::BeginFrame();
    RHI::Clear(true, true, 0.f, 0.f, 0.f, 1.f);
    GlobalUBO::Instance().PushModel();
    GlobalUBO::Instance().SetModel(position, 1.0f);
    RenderPlane3D(w, h, localMatrix);
    GlobalUBO::Instance().PopModel();
    IR::Flush();
    Pixels legacyPixels{};
    Require(RHI::ReadColorFramebuffer(0, 0, kWidth, kHeight, legacyPixels.data()), "legacy readback failed");

    RHI::BeginFrame();
    RHI::Clear(true, true, 0.f, 0.f, 0.f, 1.f);
    RenderPlane3D(w, h, worldMatrix);
    IR::Flush();
    Pixels worldPixels{};
    Require(RHI::ReadColorFramebuffer(0, 0, kWidth, kHeight, worldPixels.data()), "world readback failed");

    bool anyLit = false;
    for (std::size_t i = 0; i < legacyPixels.size(); ++i)
    {
        if (legacyPixels[i] != 0)
            anyLit = true;
        Require(legacyPixels[i] == worldPixels[i], "rendered pixels differ between SetModel and baked worldMatrix");
    }
    Require(anyLit, "equivalence quad did not rasterize any visible pixels");
}

void VerifyLorenciaBatching()
{
    SetIdentityCameraMatrices();
    gMapManager.WorldActive = WD_0LORENCIA;
    PopulateLeaves(BITMAP_LEAF1);

    RHI::BeginFrame();
    IR::Flush();
    ResetCounters();
    IRMeter::Begin();
    RenderLeaves();
    IR::Flush();
    IRMeter::End();

    const uint32_t irDraws      = FrameProfiler::CounterValue(Counter::IRDraws);
    const uint32_t irBreakMat   = FrameProfiler::CounterValue(Counter::IRBreakMatrix);
    const uint32_t irVertices   = FrameProfiler::CounterValue(Counter::IRVertices);
    const std::size_t uboWrites = IRMeter::uboUpdates;

    Require(uboWrites == 0, "expected 0 RHI::UpdateUniformBlock calls during Lorencia RenderLeaves");
    Require(irBreakMat == 0, "expected 0 IRBreakMatrix flushes during Lorencia RenderLeaves");
    Require(irDraws == 1, "expected 200 same-texture leaves to merge into 1 IR draw call");
    Require(irVertices == static_cast<uint32_t>(MAX_LEAVES * 6) || irVertices == static_cast<uint32_t>(MAX_LEAVES * 4),
            "unexpected IRVertices count for 200 batched quads");
}

void VerifyCryWolfRain()
{
    SetIdentityCameraMatrices();
    gMapManager.WorldActive = WD_34CRYWOLF_1ST;
    PopulateLeaves(BITMAP_RAIN);

    // Inactive CryWolf rain (weather == 0): must do zero texture binds, zero UBO uploads, zero draws.
    weather = 0;
    RHI::BeginFrame();
    IR::Flush();
    ResetCounters();
    IRMeter::Begin();
    RenderLeaves();
    IR::Flush();
    IRMeter::End();

    Require(IRMeter::uboUpdates == 0, "inactive CryWolf rain must perform 0 UBO uploads");
    Require(FrameProfiler::CounterValue(Counter::IRBreakMatrix) == 0, "inactive CryWolf rain must have 0 matrix breaks");
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 0, "inactive CryWolf rain must emit 0 IRDraws");
    Require(FrameProfiler::CounterValue(Counter::IRVertices) == 0, "inactive CryWolf rain must emit 0 IRVertices");
    Require(FrameProfiler::CounterValue(Counter::TextureBinds) == 0, "inactive CryWolf rain must perform 0 TextureBinds");

    // Active CryWolf rain (weather == 1): 200 raindrops batch into 1 draw call with 0 UBO uploads.
    weather = 1;
    RHI::BeginFrame();
    IR::Flush();
    ResetCounters();
    IRMeter::Begin();
    RenderLeaves();
    IR::Flush();
    IRMeter::End();

    Require(IRMeter::uboUpdates == 0, "active CryWolf rain must perform 0 UBO uploads");
    Require(FrameProfiler::CounterValue(Counter::IRBreakMatrix) == 0, "active CryWolf rain must have 0 matrix breaks");
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 1, "active CryWolf rain must merge into 1 IR draw call");
    Require(FrameProfiler::CounterValue(Counter::IRVertices) > 0, "active CryWolf rain must emit vertices");
}

void VerifyMainScenePassDispatch()
{
    const auto countPasses = [](bool renderWeatherEffects) {
        const int worldPass  = (renderWeatherEffects && !IsSpriteWeatherMap()) ? 1 : 0;
        const int spritePass = (renderWeatherEffects && ShouldRenderSpriteLeaves()) ? 1 : 0;
        return std::pair<int, int>{worldPass, spritePass};
    };

    const int worldMaps[] = {WD_0LORENCIA,         WD_3NORIA,           WD_34CRYWOLF_1ST,
                             WD_63PK_FIELD,        WD_66DOPPLEGANGER2,  WD_69EMPIREGUARDIAN1,
                             WD_70EMPIREGUARDIAN2, WD_71EMPIREGUARDIAN3, WD_72EMPIREGUARDIAN4,
                             WD_79UNITEDMARKETPLACE, WD_55LOGINSCENE};
    for (int mapId : worldMaps)
    {
        gMapManager.WorldActive = mapId;
        HeroTile                = 0;
        Require(!IsSpriteWeatherMap(), "3D-plane weather map misclassified as sprite map");
        Require(!ShouldRenderSpriteLeaves(), "3D-plane weather map must not render in sprite pass");
        const auto [worldOn, spriteOn]   = countPasses(true);
        const auto [worldOff, spriteOff] = countPasses(false);
        Require(worldOn == 1 && spriteOn == 0, "3D-plane map must dispatch RenderLeaves once outside BeginSprite");
        Require(worldOff == 0 && spriteOff == 0, "renderWeatherEffects=false must suppress 3D-plane RenderLeaves");
    }

    // Devias outdoor tile: sprite pass only.
    gMapManager.WorldActive = WD_2DEVIAS;
    HeroTile                = 0;
    Require(IsSpriteWeatherMap() && ShouldRenderSpriteLeaves(), "Devias outdoor must render in sprite pass");
    Require(countPasses(true) == std::pair<int, int>{0, 1}, "Devias outdoor must run exactly once inside BeginSprite");
    Require(countPasses(false) == std::pair<int, int>{0, 0}, "renderWeatherEffects=false must suppress Devias snow");

    // Devias indoor tiles (HeroTile == 3 or >= 10): suppressed in both passes.
    for (int indoorTile : {3, 10, 12})
    {
        HeroTile = indoorTile;
        Require(IsSpriteWeatherMap(), "Devias indoor is still a sprite weather map");
        Require(!ShouldRenderSpriteLeaves(), "Devias indoor tile must skip sprite leaves");
        Require(countPasses(true) == std::pair<int, int>{0, 0}, "Devias indoor must not render leaves in either pass");
    }

    // Ice City and Santa Town: sprite pass only.
    for (int spriteMap : {WD_57ICECITY, WD_58ICECITY_BOSS, WD_65DOPPLEGANGER1, WD_62SANTA_TOWN})
    {
        gMapManager.WorldActive = spriteMap;
        HeroTile                = 3;  // Devias indoor rule must not affect Ice City or Santa Town.
        Require(IsSpriteWeatherMap() && ShouldRenderSpriteLeaves(), "Ice City / Santa Town must use sprite pass");
        Require(countPasses(true) == std::pair<int, int>{0, 1}, "sprite map must run once inside BeginSprite");
        Require(countPasses(false) == std::pair<int, int>{0, 0}, "renderWeatherEffects=false must suppress sprite map");
    }
}
}  // namespace

int main()
{
    OffscreenDevice device;
    try
    {
        device.Start();
        VerifyWorldSpaceVertexEquivalence();
        VerifyLorenciaBatching();
        VerifyCryWolfRain();
        VerifyMainScenePassDispatch();
        device.Close();
        std::printf("RENDER_LEAVES_BATCH_OK\n");
        return 0;
    }
    catch (const std::exception& ex)
    {
        std::fprintf(stderr, "FAIL: %s\n", ex.what());
        device.Close();
        return 1;
    }
}
