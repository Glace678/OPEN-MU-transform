// Deliberately uses only API present on both baseline (822d1530) and candidate revisions.
// compare_ir_revisions.py links this identical source to two independently built production libraries.
#include "stdafx.h"
#include "IRStreamMeter.h"
#include "App/Platform/Windows/Winmain.h"
#include "Camera/CameraState.h"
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
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/MapManager.h"
#include <SDL3/SDL.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <time.h>

extern int HeroTile;

extern "C" SEASON3B::CNewUIOptionWindow* __wrap__ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv(const void*)
{
    static SEASON3B::CNewUIOptionWindow optionWindow;
    return &optionWindow;
}

namespace
{
using Clock = std::chrono::steady_clock;
using FrameProfiler::Counter;

constexpr int kWidth         = 144;
constexpr int kHeight        = 96;
constexpr int kWarmupFrames  = 5;
constexpr int kMeasureFrames = 17;

struct WeatherScenario
{
    const char* name;
    int         worldId;
    int         weatherValue;
    int         textureType;
    bool        spritePass;
};

constexpr WeatherScenario kScenarios[] = {
    {"lorencia", WD_0LORENCIA, 0, BITMAP_LEAF1, false},
    {"crywolf_dry", WD_34CRYWOLF_1ST, 0, BITMAP_RAIN, false},
    {"crywolf_rain", WD_34CRYWOLF_1ST, 1, BITMAP_RAIN, false},
    {"devias", WD_2DEVIAS, 0, BITMAP_LEAF1, true},
};

bool WriteSolidOzt(const std::filesystem::path& oztPath)
{
    unsigned char ozt[38] = {};
    ozt[6]                = 2;
    ozt[16]               = 2;
    ozt[18]               = 2;
    ozt[20]               = 32;
    ozt[21]               = 8;
    for (int i = 0; i < 4; ++i)
    {
        ozt[22 + i * 4 + 0] = 255;
        ozt[22 + i * 4 + 1] = 255;
        ozt[22 + i * 4 + 2] = 255;
        ozt[22 + i * 4 + 3] = 255;
    }
    std::ofstream out(oztPath, std::ios::binary);
    out.write(reinterpret_cast<const char*>(ozt), sizeof(ozt));
    return out.good();
}

struct Device
{
    SDL_Window*           window{};
    SDL_GLContext         context{};
    std::filesystem::path tempDir;

    bool Start()
    {
        if (!SDL_Init(SDL_INIT_VIDEO))
            return false;
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);
        window  = SDL_CreateWindow("IR weather benchmark", kWidth, kHeight, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        context = window ? SDL_GL_CreateContext(window) : nullptr;
        if (!context || !SDL_GL_MakeCurrent(window, context))
            return false;
        g_CoreProfile = true;
        if (!RHI::Init(nullptr, kWidth, kHeight))
            return false;
        RHI::SetViewport(0, 0, kWidth, kHeight);
        GlobalUBO::Instance().Create();
        GlobalUBO::Instance().SetOrtho(-100.f, 100.f, -100.f, 100.f, -500.f, 500.f);
        SceneUBO::Instance().Create();
        PassthroughShader::Instance().Create();
        IR::Create();
        glEnable(GL_RASTERIZER_DISCARD);
        std::memset(g_Camera.Matrix, 0, sizeof(g_Camera.Matrix));
        g_Camera.Matrix[0][0] = 1.f;
        g_Camera.Matrix[1][1] = 1.f;
        g_Camera.Matrix[2][2] = 1.f;

        tempDir = std::filesystem::temp_directory_path() / "omu15_weather_bench";
        std::filesystem::create_directories(tempDir);
        const auto leafOzt  = tempDir / "leaf01.ozt";
        const auto rainOzt  = tempDir / "rain01.ozt";
        const auto leafPath = tempDir / "leaf01.tga";
        const auto rainPath = tempDir / "rain01.tga";
        if (!WriteSolidOzt(leafOzt) || !WriteSolidOzt(rainOzt))
            return false;
        if (!Bitmaps.LoadImage(BITMAP_LEAF1, leafPath.wstring(), GL_LINEAR, GL_CLAMP_TO_EDGE))
            return false;
        if (!Bitmaps.LoadImage(BITMAP_RAIN, rainPath.wstring(), GL_LINEAR, GL_CLAMP_TO_EDGE))
            return false;

        std::fprintf(stderr, "gl=%s renderer=%s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
        return PassthroughShader::Instance().IsCreated();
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

long long ThreadNanos()
{
    timespec ts{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) != 0)
        std::abort();
    return static_cast<long long>(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

void ResetCounters()
{
    for (int c = 0; c < static_cast<int>(Counter::Count_); ++c)
    {
        FrameProfiler::CounterValue(static_cast<Counter>(c)) = 0;
        for (int p = 0; p < static_cast<int>(FrameProfiler::Pass::Count_); ++p)
            FrameProfiler::CounterValue(static_cast<FrameProfiler::Pass>(p), static_cast<Counter>(c)) = 0;
    }
}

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

void ExecuteScenarioPass(const WeatherScenario& scenario)
{
    if (scenario.spritePass)
        BeginSprite();
    RenderLeaves();
    IR::Flush();
    if (scenario.spritePass)
        EndSprite();
}

bool RunScenario(const WeatherScenario& scenario)
{
    gMapManager.WorldActive = scenario.worldId;
    weather                 = scenario.weatherValue;
    HeroTile                = 0;
    PopulateLeaves(scenario.textureType);

    // One diagnostic frame to capture exact IRDraws, IRBreakMatrix, and UBO upload counts.
    RHI::BeginFrame();
    IR::Flush();
    ResetCounters();
    FrameProfiler::g_CountersEnabled = true;
    IRMeter::Begin();
    if (scenario.spritePass)
        BeginSprite();
    const std::size_t uboBeforeRender = IRMeter::uboUpdates;
    const uint32_t    matBeforeRender = FrameProfiler::CounterValue(Counter::IRBreakMatrix);
    RenderLeaves();
    IR::Flush();
    const std::size_t uboInsideRender = IRMeter::uboUpdates - uboBeforeRender;
    const uint32_t    matInsideRender = FrameProfiler::CounterValue(Counter::IRBreakMatrix) - matBeforeRender;
    const uint32_t    irDraws         = FrameProfiler::CounterValue(Counter::IRDraws);
    if (scenario.spritePass)
        EndSprite();
    IRMeter::End();
    glFinish();
    if (glGetError() != GL_NO_ERROR)
        return false;
    std::fprintf(stderr, "counts %s %u %u %zu\n", scenario.name, irDraws, matInsideRender, uboInsideRender);

    // Measure the production hot path with diagnostic counters disabled.
    FrameProfiler::g_CountersEnabled = false;
    for (int frame = -kWarmupFrames; frame < kMeasureFrames; ++frame)
    {
        RHI::BeginFrame();
        IR::Flush();
        IRMeter::Begin();
        const auto cpuStart = ThreadNanos();
        const auto start    = Clock::now();
        ExecuteScenarioPass(scenario);
        const auto stop    = Clock::now();
        const auto cpuStop = ThreadNanos();
        IRMeter::End();
        glFinish();
        if (glGetError() != GL_NO_ERROR)
            return false;
        if (frame >= 0)
        {
            const double wallUs = std::chrono::duration<double, std::micro>(stop - start).count();
            const double cpuUs  = (cpuStop - cpuStart) / 1000.0;
            std::fprintf(stderr, "sample %s %zu %.3f %.3f\n", scenario.name, IRMeter::heapCalls, wallUs, cpuUs);
        }
    }
    return true;
}
}  // namespace

int main()
{
    Device device;
    if (!IRMeter::VerifyAllocationMeter() || !device.Start())
        return 1;
    for (const auto& scenario : kScenarios)
    {
        if (!RunScenario(scenario))
        {
            device.Close();
            return 1;
        }
    }
    device.Close();
    return 0;
}
