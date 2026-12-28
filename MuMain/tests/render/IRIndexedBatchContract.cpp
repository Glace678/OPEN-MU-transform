// Native SDL + actual RHI/Passthrough/IR. RGB pixels and profiler counters are read after real submissions.
#include "stdafx.h"
#include "IRIndexedScenes.h"
#include "IRStreamMeter.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/SceneUBO.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/PassthroughShader.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <stdexcept>

namespace
{
using namespace IRFixture;
using Pixels = std::array<unsigned char, Width * Height * 3>;
using Clock = std::chrono::steady_clock;
using FrameProfiler::Counter;

void Require(bool ok, const char* why)
{
    if (!ok)
        throw std::runtime_error(why);
}

struct Device
{
    SDL_Window* window{};
    SDL_GLContext context{};
    RHI::TextureHandle texture{};

    void Create()
    {
        Require(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);
        window = SDL_CreateWindow("Indexed IR contract", Width, Height, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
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
        GlobalUBO::Instance().SetOrtho(0.f, Width, 0.f, Height);
        SceneUBO::Instance().Create();
        PassthroughShader::Instance().Create();
        Require(PassthroughShader::Instance().IsCreated(), "passthrough init");
        constexpr unsigned char checker[] = {255, 255, 255, 255, 255, 0, 0, 0,
                                              255, 0, 0, 0, 190, 230, 255, 255};
        texture = RHI::CreateTexture({2, 2}, checker);
        Require(texture.IsValid(), "checkerboard texture");
        PassthroughShader::Instance().SetTexture(texture.id);
    }

    void Close()
    {
        IR::Destroy();
        RHI::DestroyTexture(texture);
        PassthroughShader::Instance().Destroy();
        SceneUBO::Instance().Destroy();
        GlobalUBO::Instance().Destroy();
        RHI::Shutdown();
        SDL_GL_DestroyContext(context);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }
};

void ResetState()
{
    IR::Flush();
    DisableAlphaBlend();
    DisableCullFace();
    DisableDepthTest();
    PassthroughShader::Instance().SetUseFog(false);
    RHI::Clear(true, true, 0, 0, 0, 1);
    RHI::BeginFrame();
}

template <bool DrawEach = false>
Pixels Render(int scene, IR::QuadPath path)
{
    IR::Destroy();
    IR::Create(path);
    ResetState();
    FrameProfiler::g_CountersEnabled = true;
    FrameProfiler::CounterValue(Counter::BufferOrphans) = 0;
    IRFixture::Emit<DrawEach>(scene);
    IR::Flush();
    if (scene == 5)
        Require(FrameProfiler::CounterValue(Counter::BufferOrphans) > 0, "test did not wrap the real ring");
    Pixels pixels{};
    Require(RHI::ReadColorFramebuffer(0, 0, Width, Height, pixels.data()), "readback failed");
    Require(glGetError() == GL_NO_ERROR, "GL error during render");
    return pixels;
}

bool Lit(const Pixels& pixels, int x, int y)
{
    const int off = 3 * ((Height - 1 - y) * Width + x);
    return pixels[off] || pixels[off + 1] || pixels[off + 2];
}

void CompareScenes()
{
    constexpr const char* names[] = {"quads", "mixed", "alpha cutout", "additive", "separate strips",
                                    "ring wrap + oversize begin", "unfinished primitives", "flush while open",
                                     "texture overridden after Begin", "dirty alpha threshold"};
    for (int scene = 0; scene < static_cast<int>(std::size(names)); ++scene)
    {
        const auto oracle = Render<true>(scene, IR::QuadPath::Expanded);
        const auto reference = Render(scene, IR::QuadPath::Expanded);
        const auto actual = Render(scene, IR::QuadPath::Indexed);
        int different = 0, oracleDifference = 0, covered = 0;
        for (std::size_t i = 0; i < actual.size(); i += 3)
        {
            different += !std::equal(actual.begin() + i, actual.begin() + i + 3, reference.begin() + i);
            oracleDifference += !std::equal(actual.begin() + i, actual.begin() + i + 3, oracle.begin() + i);
            covered += bool(actual[i] || actual[i + 1] || actual[i + 2]);
        }
        std::fprintf(stderr, "%s: %d mismatched pixels (%d vs unbatched), %d colored pixels\n",
                     names[scene], different, oracleDifference, covered);
        Require(!different && !oracleDifference && covered > 15, "pixel contract failed or fixture blank");
        if (scene == 2)
            Require(Lit(actual, 18, 18) && !Lit(actual, 76, 18), "alpha holes missing");
        if (scene == 4)
            Require(!Lit(actual, 68, 52), "separate strips were connected");
        if (scene == 9)
            Require(!Lit(actual, 14, 18) && Lit(actual, 62, 18), "a cached Begin missed the alpha-ref change");
    }
}

void CheckLargePerFrameAppends()
{
    std::array<unsigned char, 2304> data{};
    auto buffer = RHI::CreateVertexBuffer(nullptr, 4096, RHI::BufferUsage::Dynamic);
    Require(buffer.IsValid(), "ring fixture allocation failed");
    for (int frame = 0; frame < 3; ++frame)
    {
        RHI::BeginFrame(); // one append cannot trip the original two-wraps-in-one-frame policy
        const auto offset = RHI::AppendBuffer(buffer, data.data(), data.size());
        if (frame == 2)
            Require(offset == data.size(), "large streaming batches still orphan their backing on every frame");
        else
            Require(offset == 0, "a new allocation must start at zero");
    }
    RHI::DestroyBuffer(buffer);
}

// Two rows share one texture name and overwrite exactly the same texels.
void CheckSharedGlyphUploadOrder(RHI::TextureHandle texture)
{
    IR::Destroy();
    IR::Create();
    ResetState();
    PassthroughShader::Instance().SetTexture(texture.id);
    PassthroughShader::Instance().SetUseTexture(true);
    IR::Color4f(1, 1, 1, 1);
    const auto row = [=](int x, unsigned char r, unsigned char g) {
        const std::array<unsigned char, 16> rgba{r, g, 0, 255, r, g, 0, 255, r, g, 0, 255, r, g, 0, 255};
        RHI::UpdateTexture(texture, 0, 0, 2, 2, rgba.data());
        IR::Begin(GL_QUADS);
        IRFixture::Quad(static_cast<float>(x), 16.f, 24.f, 24.f);
        IR::End(); // queued; there is intentionally no flush between rows
    };
    row(8, 255, 0);
    row(48, 0, 255);
    IR::Flush();
    Pixels image{};
    Require(RHI::ReadColorFramebuffer(0, 0, Width, Height, image.data()), "shared atlas readback failed");
    const auto offset = [](int x) { return 3 * ((Height - 1 - 28) * Width + x); };
    const auto left = offset(20), right = offset(60);
    Require(image[left] > 240 && image[left + 1] < 15, "first queued glyph used the next glyph's texels");
    Require(image[right] < 15 && image[right + 1] > 240, "second glyph did not use the updated atlas");
}

void CheckMixedDrawCount()
{
    for (bool quadFirst : {true, false})
    {
        IR::Destroy();
        IR::Create();
        ResetState();
        FrameProfiler::g_CountersEnabled = true;
        FrameProfiler::CounterValue(Counter::IRDraws) = 0;
        if (quadFirst)
            IRFixture::SpriteBlock(1.f);
        IRFixture::Triangle();
        IRFixture::SpriteBlock(17.f);
        IRFixture::Fan();
        IR::Flush();
        Require(FrameProfiler::CounterValue(Counter::IRDraws) == 1, "compatible mixed primitives broke the batch");
    }
}

void CheckPendingBatchFlushOrdering()
{
    IR::Destroy();
    IR::Create();
    ResetState();
    PassthroughShader::Instance().SetUseTexture(false);
    FrameProfiler::g_CountersEnabled = true;
    FrameProfiler::CounterValue(Counter::IRDraws) = 0;
    FrameProfiler::CounterValue(Counter::IRBreakOther) = 0;

    const auto queueQuad = []() {
        IR::Color4f(1.f, 1.f, 1.f, 1.f);
        IR::Begin(GL_QUADS);
        PassthroughShader::Instance().SetUseTexture(false);
        IRFixture::Quad(8.f, 8.f, 40.f, 40.f);
        IR::End();
    };

    // Pending IR batch must flush before SetViewport, Clear, and ReadColorFramebuffer.
    IRMeter::Begin();
    queueQuad();
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 0, "IR batch should still be pending after End");
    RHI::SetViewport(0, 0, Width, Height);
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 1, "SetViewport did not flush pending IR batch");

    queueQuad();
    RHI::Clear(true, true, 0.f, 0.f, 0.f, 1.f);
    IRMeter::End();
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 2, "Clear did not flush pending IR batch");
    Require(IRMeter::uploadedBytes > 0, "pending IR batch did not upload before Clear");

    Pixels pixels{};
    Require(RHI::ReadColorFramebuffer(0, 0, Width, Height, pixels.data()), "readback after Clear failed");
    Require(!Lit(pixels, 20, 20), "pending IR batch rendered after Clear instead of before");

    // ReadColorFramebuffer must flush a pending IR batch before reading pixels.
    queueQuad();
    Require(RHI::ReadColorFramebuffer(0, 0, Width, Height, pixels.data()), "readback with pending batch failed");
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 3, "ReadColorFramebuffer did not flush pending batch");
    Require(Lit(pixels, 20, 20), "ReadColorFramebuffer missed pending IR quad");

    // ReadDepthPixel must flush a pending IR batch before reading depth.
    RHI::SetDepthTestEnabled(true);
    RHI::SetDepthWriteEnabled(true);
    RHI::Clear(true, true, 0.f, 0.f, 0.f, 1.f);
    queueQuad();
    float depth = 1.f;
    Require(RHI::ReadDepthPixel(20, 20, &depth), "ReadDepthPixel failed");
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 4, "ReadDepthPixel did not flush pending batch");
    Require(depth < 1.f, "ReadDepthPixel missed pending IR quad depth");
    RHI::SetDepthTestEnabled(false);

    // SetPolygonOffset must return early when unchanged and flush on state change.
    RHI::SetPolygonOffset(false);
    queueQuad();
    RHI::SetPolygonOffset(false);
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 4, "unchanged SetPolygonOffset(false) flushed");
    RHI::SetPolygonOffset(true, -1.f, -1.f);
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 5, "SetPolygonOffset(true) did not flush");
    queueQuad();
    RHI::SetPolygonOffset(true, -1.f, -1.f);
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 5, "unchanged SetPolygonOffset(true) flushed");
    RHI::SetPolygonOffset(true, -2.f, -2.f);
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 6, "SetPolygonOffset param change did not flush");
    queueQuad();
    RHI::SetPolygonOffset(false);
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 7, "SetPolygonOffset disable did not flush");
    Require(glGetError() == GL_NO_ERROR, "GL error during pending batch flush ordering check");
}

struct Sample
{
    double microseconds;
    double accumulateUs;
    std::size_t bytes;
    size_t allocs;
};

Sample Measure(IR::QuadPath path)
{
    IR::Destroy();
    IR::Create(path);
    ResetState();
    glEnable(GL_RASTERIZER_DISCARD); // time submission, not fragment fill; pixel fixtures run separately
    FrameProfiler::g_CountersEnabled = false;
    for (int warm = 0; warm < 3; ++warm)
    {
        RHI::BeginFrame();
        Grid(BenchmarkQuads, false);
        IR::Flush();
        glFinish();
    }
    RHI::BeginFrame();
    IRMeter::Begin();
    const auto start = Clock::now();
    Grid(BenchmarkQuads, false);
    const auto accumulated = Clock::now();
    IR::Flush();
    const auto stop = Clock::now();
    IRMeter::End();
    glFinish();
    glDisable(GL_RASTERIZER_DISCARD);
    const auto bytes = IRMeter::uploadedBytes;
    return {std::chrono::duration<double, std::micro>(stop - start).count(),
            std::chrono::duration<double, std::micro>(accumulated - start).count(), bytes, IRMeter::heapCalls};
}

void Benchmark()
{
    constexpr int runs = 17;
    std::array<double, runs> before{}, after{}, beforeCpu{}, afterCpu{};
    for (int i = 0; i < runs; ++i)
    {
        Sample a{}, b{};
        if (i % 2 == 0) { a = Measure(IR::QuadPath::Expanded); b = Measure(IR::QuadPath::Indexed); }
        else { b = Measure(IR::QuadPath::Indexed); a = Measure(IR::QuadPath::Expanded); }
        Require(a.bytes == 2160000 && b.bytes == 1440000, "wrong RHI upload byte count");
        Require(a.allocs == 0 && b.allocs == 0, "steady-state C++ allocation");
        before[i] = a.microseconds;
        after[i] = b.microseconds;
        beforeCpu[i] = a.accumulateUs;
        afterCpu[i] = b.accumulateUs;
    }
    std::sort(before.begin(), before.end());
    std::sort(after.begin(), after.end());
    std::sort(beforeCpu.begin(), beforeCpu.end());
    std::sort(afterCpu.begin(), afterCpu.end());
    std::fprintf(stderr, "accumulation alone: %.2f -> %.2f us\n", beforeCpu[runs/2], afterCpu[runs/2]);
    std::fprintf(stderr, "%d alternating pairs, %d quads: 2160000 -> 1440000 bytes, 0 client C/C++ heap calls; "
                "median %.2f -> %.2f us, %.3fx\n", runs, BenchmarkQuads, before[runs/2], after[runs/2],
                before[runs/2] / after[runs/2]);
}
}

int main()
{
    try
    {
        Require(IRMeter::VerifyAllocationMeter(), "heap allocation probe did not observe its controls");
        Device device;
        device.Create();
        CompareScenes();
        CheckLargePerFrameAppends();
        CheckMixedDrawCount();
        CheckSharedGlyphUploadOrder(device.texture);
        CheckPendingBatchFlushOrdering();
        Benchmark();
        device.Close();
        std::fputs("IR_FRAME_OK\n", stderr);
    }
    catch (const std::exception& failure)
    {
        std::fprintf(stderr, "ir_indexed_batch_contract: %s\n", failure.what());
        return 1;
    }
    return 0;
}
