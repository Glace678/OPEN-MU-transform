// Deliberately uses only API present on both revisions. No reference/testing mode is enabled.
// compare_ir_revisions.py links this identical source to two independently built production libraries.
#include "stdafx.h"
#include "IRIndexedScenes.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/SceneUBO.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/PassthroughShader.h"
#include <SDL3/SDL.h>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <time.h>

namespace
{
thread_local bool countNew{};
thread_local std::size_t allocations{};
}
void* operator new(std::size_t bytes)
{
    if (auto* p = std::malloc(bytes ? bytes : 1))
    {
        if (countNew)
            ++allocations;
        return p;
    }
    throw std::bad_alloc();
}
void* operator new[](std::size_t bytes) { return ::operator new(bytes); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace
{
using namespace IRFixture;
using Clock = std::chrono::steady_clock;
using FrameProfiler::Counter;
struct Device
{
    SDL_Window* window{};
    SDL_GLContext context{};
    bool Start()
    {
        if (!SDL_Init(SDL_INIT_VIDEO))
            return false;
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);
        window = SDL_CreateWindow("IR cross-revision benchmark", Width, Height, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        context = window ? SDL_GL_CreateContext(window) : nullptr;
        if (!context || !SDL_GL_MakeCurrent(window, context))
            return false;
        g_CoreProfile = true;
        if (!RHI::Init(nullptr, Width, Height))
            return false;
        RHI::SetViewport(0, 0, Width, Height);
        GlobalUBO::Instance().Create();
        GlobalUBO::Instance().SetOrtho(0.f, Width, 0.f, Height);
        SceneUBO::Instance().Create();
        PassthroughShader::Instance().Create();
        IR::Create();
        glEnable(GL_RASTERIZER_DISCARD);
        FrameProfiler::g_CountersEnabled = true;
        std::fprintf(stderr, "gl=%s renderer=%s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
        return PassthroughShader::Instance().IsCreated();
    }
    void Close()
    {
        IR::Destroy();
        PassthroughShader::Instance().Destroy();
        SceneUBO::Instance().Destroy();
        GlobalUBO::Instance().Destroy();
        RHI::Shutdown();
        SDL_GL_DestroyContext(context);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }
};

long long ThreadNanos()
{
    timespec ts{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) != 0)
        std::abort();
    return static_cast<long long>(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

bool Run()
{
    for (int frame = -5; frame < 17; ++frame)
    {
        RHI::BeginFrame();
        FrameProfiler::CounterValue(Counter::IRVertices) = 0;
        allocations = 0;
        countNew = true;
        const auto cpuStart = ThreadNanos();
        const auto start = Clock::now();
        Grid(BenchmarkQuads, false);
        const auto staged = Clock::now();
        IR::Flush();
        const auto stop = Clock::now();
        const auto cpuStop = ThreadNanos();
        countNew = false;
        glFinish();
        if (glGetError() != GL_NO_ERROR)
            return false;
        const unsigned bytes = 36u * FrameProfiler::CounterValue(Counter::IRVertices);
        if (frame >= 0)
        {
            std::fprintf(stderr, "sample %u %zu %.3f %.3f %.3f\n", bytes, allocations,
                std::chrono::duration<double, std::micro>(staged - start).count(),
                std::chrono::duration<double, std::micro>(stop - start).count(), (cpuStop - cpuStart) / 1000.0);
        }
    }
    return true;
}
}

int main()
{
    Device device;
    if (!device.Start() || !Run())
        return 1;
    device.Close();
    return 0;
}
