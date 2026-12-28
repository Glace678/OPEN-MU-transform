// Native SDL + Mesa 3.3 Core Profile contract for OMU-16:
// 1. SceneUBO::SetFog / SetFogEnabled flush pending IR batches (IR::FlushCause::Uniform)
//    before binding 1 changes, preserving per-quad fog colors in real framebuffer readback.
// 2. SceneUBO and GlobalUBO skip redundant flushes/uploads when inputs match current state,
//    and reset dirty state across Destroy()/Create() so the first post-recreation upload runs.
// 3. GlobalUBO::SetProjView matches SetProj+SetView bit-for-bit and halves UBO updates/binds
//    in an alternating 7-round A/B benchmark.
#include "stdafx.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/SceneUBO.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/PassthroughShader.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace
{
constexpr int Width  = 128;
constexpr int Height = 64;
using Pixels         = std::array<unsigned char, Width * Height * 3>;
using Clock          = std::chrono::steady_clock;
using FrameProfiler::Counter;

void Require(bool ok, const char* why)
{
    if (!ok)
        throw std::runtime_error(why);
}

struct Device
{
    SDL_Window*        window{};
    SDL_GLContext      context{};
    RHI::TextureHandle whiteTexture{};

    void Create()
    {
        Require(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);
        window  = SDL_CreateWindow("OMU-16 UBO contract", Width, Height, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        context = window ? SDL_GL_CreateContext(window) : nullptr;
        Require(context && SDL_GL_MakeCurrent(window, context), SDL_GetError());

        GLint profile{};
        glGetIntegerv(GL_CONTEXT_PROFILE_MASK, &profile);
        Require((profile & GL_CONTEXT_CORE_PROFILE_BIT) != 0, "a real core profile is required");
        std::fprintf(stderr, "GL: %s / %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));

        g_CoreProfile = true;
        Require(RHI::Init(nullptr, Width, Height), "RHI init");
        RHI::SetViewport(0, 0, Width, Height);
        GlobalUBO::Instance().Create();
        GlobalUBO::Instance().SetOrtho(0.f, static_cast<float>(Width), 0.f, static_cast<float>(Height));
        SceneUBO::Instance().Create();
        PassthroughShader::Instance().Create();
        Require(PassthroughShader::Instance().IsCreated(), "passthrough init");
        constexpr unsigned char whitePixel[4] = {255, 255, 255, 255};
        whiteTexture                          = RHI::CreateTexture({1, 1}, whitePixel);
        Require(whiteTexture.IsValid(), "white texture");
        PassthroughShader::Instance().SetTexture(whiteTexture.id);
        IR::Create();
    }

    void Close()
    {
        IR::Destroy();
        RHI::DestroyTexture(whiteTexture);
        PassthroughShader::Instance().Destroy();
        SceneUBO::Instance().Destroy();
        GlobalUBO::Instance().Destroy();
        RHI::Shutdown();
        SDL_GL_DestroyContext(context);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }
};

void QueueWhiteQuad(float x, float y, float w, float h)
{
    IR::Begin(GL_QUADS);
    IR::Color4f(1.f, 1.f, 1.f, 1.f);
    IR::Vertex2f(x, y);
    IR::Vertex2f(x + w, y);
    IR::Vertex2f(x + w, y + h);
    IR::Vertex2f(x, y + h);
    IR::End();
}

void ResetCounters()
{
    FrameProfiler::g_CountersEnabled = true;
    for (int i = 0; i < static_cast<int>(Counter::Count_); ++i)
        FrameProfiler::CounterValue(static_cast<Counter>(i)) = 0;
}

const unsigned char* PixelAt(const Pixels& pixels, int x, int y)
{
    return &pixels[3 * (y * Width + x)];
}

void CheckSceneUBOFogFlushesIR()
{
    IR::Flush();
    DisableAlphaBlend();
    DisableCullFace();
    DisableDepthTest();
    PassthroughShader::Instance().SetUseTexture(false);
    PassthroughShader::Instance().SetUseFog(true);
    RHI::Clear(true, true, 0, 0, 0, 1);
    RHI::BeginFrame();

    const float redFog[3]  = {1.f, 0.f, 0.f};
    const float blueFog[3] = {0.f, 0.f, 1.f};

    // Ortho z=0 maps to gl_FragCoord.z=0.5, so fogStart=0.0/fogEnd=0.01 yields fogFactor=0 (100% fog color).
    SceneUBO::Instance().SetFog(0.0f, 0.01f, redFog, true);
    ResetCounters();

    QueueWhiteQuad(4.f, 8.f, 32.f, 48.f);
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 0, "quad 1 should still be queued in IR");

    SceneUBO::Instance().SetFog(0.0f, 0.01f, blueFog, true);
    const bool setFogFlushed = FrameProfiler::CounterValue(Counter::IRDraws) == 1 &&
                               FrameProfiler::CounterValue(Counter::IRBreakUniform) == 1;
    std::fprintf(stderr, "SceneUBO::SetFog flushedIR=%s (IRDraws=%u, IRBreakUniform=%u)\n",
                 setFogFlushed ? "YES" : "NO", FrameProfiler::CounterValue(Counter::IRDraws),
                 FrameProfiler::CounterValue(Counter::IRBreakUniform));
    Require(setFogFlushed, "SceneUBO::SetFog did not flush pending IR batch with FlushCause::Uniform");

    QueueWhiteQuad(48.f, 8.f, 32.f, 48.f);
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 1, "quad 2 should still be queued in IR");

    SceneUBO::Instance().SetFogEnabled(false);
    const bool setFogEnabledFlushed = FrameProfiler::CounterValue(Counter::IRDraws) == 2 &&
                                      FrameProfiler::CounterValue(Counter::IRBreakUniform) == 2;
    std::fprintf(stderr, "SceneUBO::SetFogEnabled flushedIR=%s (IRDraws=%u, IRBreakUniform=%u)\n",
                 setFogEnabledFlushed ? "YES" : "NO", FrameProfiler::CounterValue(Counter::IRDraws),
                 FrameProfiler::CounterValue(Counter::IRBreakUniform));
    Require(setFogEnabledFlushed, "SceneUBO::SetFogEnabled did not flush pending IR batch with FlushCause::Uniform");

    QueueWhiteQuad(92.f, 8.f, 32.f, 48.f);
    IR::Flush();

    Pixels image{};
    Require(RHI::ReadColorFramebuffer(0, 0, Width, Height, image.data()), "fog framebuffer readback failed");
    Require(glGetError() == GL_NO_ERROR, "GL error during fog flush check");

    const unsigned char* p1 = PixelAt(image, 20, 32);
    const unsigned char* p2 = PixelAt(image, 64, 32);
    const unsigned char* p3 = PixelAt(image, 108, 32);
    std::fprintf(stderr, "Fog readback: q1=(%u,%u,%u) q2=(%u,%u,%u) q3=(%u,%u,%u)\n",
                 p1[0], p1[1], p1[2], p2[0], p2[1], p2[2], p3[0], p3[1], p3[2]);
    Require(p1[0] > 240 && p1[1] < 15 && p1[2] < 15, "quad 1 did not preserve red fog before SetFog");
    Require(p2[0] < 15 && p2[1] < 15 && p2[2] > 240, "quad 2 did not preserve blue fog before SetFogEnabled(false)");
    Require(p3[0] > 240 && p3[1] > 240 && p3[2] > 240, "quad 3 should render unfogged white");
}

void CheckSceneUBODirtyAndRecreation()
{
    const float greenFog[3] = {0.f, 1.f, 0.f};
    RHI::BeginFrame();
    SceneUBO::Instance().SetFog(0.0f, 0.01f, greenFog, true);

    ResetCounters();
    QueueWhiteQuad(4.f, 8.f, 24.f, 24.f);
    SceneUBO::Instance().SetFog(0.0f, 0.01f, greenFog, true);
    SceneUBO::Instance().SetFogEnabled(true);
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 0, "unchanged fog must not flush IR");
    Require(FrameProfiler::CounterValue(Counter::BufferUpdates) == 0, "unchanged fog must not upload UBO");
    IR::Flush();

    // Recreate SceneUBO: Create() must reset dirty state and upload m_Data to the new GPU UBO.
    RHI::Clear(true, true, 0, 0, 0, 1);
    RHI::BeginFrame();
    SceneUBO::Instance().Destroy();
    ResetCounters();
    SceneUBO::Instance().Create();
    Require(FrameProfiler::CounterValue(Counter::BufferUpdates) > 0,
            "SceneUBO::Create after Destroy must upload to GPU");

    PassthroughShader::Instance().SetUseFog(true);
    QueueWhiteQuad(16.f, 16.f, 32.f, 32.f);
    IR::Flush();

    Pixels image{};
    Require(RHI::ReadColorFramebuffer(0, 0, Width, Height, image.data()), "recreated SceneUBO readback failed");
    const unsigned char* p = PixelAt(image, 32, 32);
    Require(p[0] < 15 && p[1] > 240 && p[2] < 15, "recreated SceneUBO did not upload green fog state");
    PassthroughShader::Instance().SetUseFog(false);
}

void MakeTestMatrices(int index, float proj[16], float view[16])
{
    const float offset = static_cast<float>(index) * 0.01f;
    const float p[16]  = {1.2f + offset, 0.f, 0.f, 0.f,  0.f, 1.8f + offset, 0.f,   0.f,
                          0.f,           0.f, -1.f, -1.f, 0.f, 0.f,           -0.2f, 0.f};
    const float v[16]  = {1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f,
                          0.f, 0.f, 1.f, 0.f, 1.f + offset, -2.f, -5.f, 1.f};
    std::memcpy(proj, p, sizeof(p));
    std::memcpy(view, v, sizeof(v));
}

void CheckGlobalUBOSetProjViewAndDirtyChecks()
{
    float proj[16]{};
    float view[16]{};
    MakeTestMatrices(7, proj, view);

    GlobalUBO::Instance().SetProj(proj);
    GlobalUBO::Instance().SetView(view);
    float expectedProj[16]{};
    float expectedView[16]{};
    float expectedMVP[16]{};
    std::memcpy(expectedProj, GlobalUBO::Instance().GetProj(), sizeof(expectedProj));
    std::memcpy(expectedView, GlobalUBO::Instance().GetView(), sizeof(expectedView));
    std::memcpy(expectedMVP, GlobalUBO::Instance().GetMVP(), sizeof(expectedMVP));

    GlobalUBO::Instance().SetOrtho(0.f, static_cast<float>(Width), 0.f, static_cast<float>(Height));
    GlobalUBO::Instance().SetProjView(proj, view);
    Require(std::memcmp(expectedProj, GlobalUBO::Instance().GetProj(), sizeof(expectedProj)) == 0,
            "SetProjView proj mismatch");
    Require(std::memcmp(expectedView, GlobalUBO::Instance().GetView(), sizeof(expectedView)) == 0,
            "SetProjView view mismatch");
    Require(std::memcmp(expectedMVP, GlobalUBO::Instance().GetMVP(), sizeof(expectedMVP)) == 0,
            "SetProjView MVP mismatch");

    const float model[16] = {2.f, 0.f, 0.f, 0.f, 0.f, 2.f, 0.f, 0.f,
                             0.f, 0.f, 2.f, 0.f, 3.f, 4.f, 5.f, 1.f};
    GlobalUBO::Instance().SetModel(model);
    GlobalUBO::Instance().SetTime(12.5f, 0.016f);

    RHI::BeginFrame();
    ResetCounters();
    GlobalUBO::Instance().SetProj(proj);
    GlobalUBO::Instance().SetView(view);
    GlobalUBO::Instance().SetProjView(proj, view);
    GlobalUBO::Instance().SetModel(model);
    GlobalUBO::Instance().SetTime(12.5f, 0.016f);
    Require(FrameProfiler::CounterValue(Counter::BufferUpdates) == 0,
            "identical GlobalUBO setters must skip UBO upload");

    // Recreate GlobalUBO: Create() must upload even though CPU mirrors are unchanged.
    GlobalUBO::Instance().Destroy();
    RHI::BeginFrame();
    ResetCounters();
    GlobalUBO::Instance().Create();
    Require(FrameProfiler::CounterValue(Counter::BufferUpdates) > 0,
            "GlobalUBO::Create after Destroy must upload to GPU");

    // Restore identity model & ortho for any subsequent rendering.
    const float identity[16] = {1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f,
                                0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f};
    GlobalUBO::Instance().SetModel(identity);
    GlobalUBO::Instance().SetOrtho(0.f, static_cast<float>(Width), 0.f, static_cast<float>(Height));
}

struct ABSample
{
    double   microseconds;
    uint32_t bufferUpdates;
};

ABSample RunPairBatch(bool combined, int pairs)
{
    float projA[16]{};
    float viewA[16]{};
    float projB[16]{};
    float viewB[16]{};
    MakeTestMatrices(1, projA, viewA);
    MakeTestMatrices(2, projB, viewB);

    RHI::BeginFrame();
    ResetCounters();
    const auto start = Clock::now();
    for (int i = 0; i < pairs; ++i)
    {
        const float* p = (i & 1) ? projA : projB;
        const float* v = (i & 1) ? viewA : viewB;
        if (combined)
        {
            GlobalUBO::Instance().SetProjView(p, v);
        }
        else
        {
            GlobalUBO::Instance().SetProj(p);
            GlobalUBO::Instance().SetView(v);
        }
    }
    const auto stop = Clock::now();
    return {std::chrono::duration<double, std::micro>(stop - start).count(),
            FrameProfiler::CounterValue(Counter::BufferUpdates)};
}

void BenchmarkSetProjViewAB()
{
    constexpr int kRounds = 7;
    constexpr int kPairs  = 500;

    // Warm up the UBO ring before timing.
    (void)RunPairBatch(false, 32);
    (void)RunPairBatch(true, 32);

    std::array<double, kRounds> splitUs{};
    std::array<double, kRounds> combinedUs{};
    uint32_t                    splitUpdates    = 0;
    uint32_t                    combinedUpdates = 0;

    for (int r = 0; r < kRounds; ++r)
    {
        ABSample a{};
        ABSample b{};
        if (r % 2 == 0)
        {
            a = RunPairBatch(false, kPairs);
            b = RunPairBatch(true, kPairs);
        }
        else
        {
            b = RunPairBatch(true, kPairs);
            a = RunPairBatch(false, kPairs);
        }
        Require(a.bufferUpdates > 0 && a.bufferUpdates == b.bufferUpdates * 2,
                "SetProjView must halve UBO buffer updates vs split SetProj+SetView");
        splitUpdates    = a.bufferUpdates;
        combinedUpdates = b.bufferUpdates;
        splitUs[r]      = a.microseconds;
        combinedUs[r]   = b.microseconds;
    }

    std::sort(splitUs.begin(), splitUs.end());
    std::sort(combinedUs.begin(), combinedUs.end());
    const double splitP50    = splitUs[kRounds / 2];
    const double combinedP50 = combinedUs[kRounds / 2];
    const double pctChange   = ((combinedP50 - splitP50) / splitP50) * 100.0;
    std::fprintf(stderr, "AB4 (%d rounds, %d pairs): BufferUpdates %u -> %u (-50.0%%), p50 %.1f us -> %.1f us (%.1f%%)\n",
                 kRounds, kPairs, splitUpdates, combinedUpdates, splitP50, combinedP50, pctChange);
}
}

int main()
{
    try
    {
        Device device;
        device.Create();
        CheckSceneUBOFogFlushesIR();
        CheckSceneUBODirtyAndRecreation();
        CheckGlobalUBOSetProjViewAndDirtyChecks();
        BenchmarkSetProjViewAB();
        device.Close();
        std::fputs("UBO_FLUSH_BATCH_OK\n", stderr);
    }
    catch (const std::exception& failure)
    {
        std::fprintf(stderr, "ubo_flush_and_batch_contract: %s\n", failure.what());
        return 1;
    }
    return 0;
}
