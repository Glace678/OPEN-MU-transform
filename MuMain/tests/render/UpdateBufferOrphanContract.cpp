// Native SDL offscreen + Mesa regression test for RHI::UpdateBuffer map-discard orphaning
// and input guards. Wraps SDL_GL_GetProcAddress to count real glBufferData/glBufferSubData
// calls forwarded to Mesa, and verifies GPU buffer readback and GL_NO_ERROR.
#include "stdafx.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Render/RHI/RHI.h"

#include <SDL3/SDL.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

#ifndef APIENTRY
#define APIENTRY
#endif

extern "C" SDL_FunctionPointer __real_SDL_GL_GetProcAddress(const char* name);

namespace
{
using PFNGLBUFFERDATAPROC_TEST    = void(APIENTRY*)(GLenum, GLsizeiptr, const void*, GLenum);
using PFNGLBUFFERSUBDATAPROC_TEST = void(APIENTRY*)(GLenum, GLintptr, GLsizeiptr, const void*);
using PFNGLBINDBUFFERPROC_TEST    = void(APIENTRY*)(GLenum, GLuint);
using PFNGLGETBUFFERSUBDATAPROC_T = void(APIENTRY*)(GLenum, GLintptr, GLsizeiptr, void*);

PFNGLBUFFERDATAPROC_TEST    g_RealBufferData    = nullptr;
PFNGLBUFFERSUBDATAPROC_TEST g_RealBufferSubData = nullptr;

int        g_BufferDataOrphanCount = 0;
int        g_BufferSubDataCount    = 0;
GLsizeiptr g_LastOrphanSizeBytes   = 0;

void APIENTRY MeteredBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage)
{
    if (target == GL_ARRAY_BUFFER && data == nullptr)
    {
        ++g_BufferDataOrphanCount;
        g_LastOrphanSizeBytes = size;
    }
    g_RealBufferData(target, size, data, usage);
}

void APIENTRY MeteredBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void* data)
{
    if (target == GL_ARRAY_BUFFER)
        ++g_BufferSubDataCount;
    g_RealBufferSubData(target, offset, size, data);
}

void ResetMeters()
{
    g_BufferDataOrphanCount = 0;
    g_BufferSubDataCount    = 0;
    g_LastOrphanSizeBytes   = 0;
    FrameProfiler::ResetCounters();
}

void Require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

std::vector<uint8_t> MakePattern(size_t sizeBytes, uint8_t seed)
{
    std::vector<uint8_t> bytes(sizeBytes);
    for (size_t i = 0; i < sizeBytes; ++i)
        bytes[i] = static_cast<uint8_t>((static_cast<size_t>(seed) * 31u + i) & 0xFFu);
    return bytes;
}

std::vector<uint8_t> ReadBackBuffer(RHI::BufferHandle handle, size_t sizeBytes)
{
    auto fnBind = reinterpret_cast<PFNGLBINDBUFFERPROC_TEST>(__real_SDL_GL_GetProcAddress("glBindBuffer"));
    auto fnGetSub =
        reinterpret_cast<PFNGLGETBUFFERSUBDATAPROC_T>(__real_SDL_GL_GetProcAddress("glGetBufferSubData"));
    Require(fnBind != nullptr && fnGetSub != nullptr, "glBindBuffer / glGetBufferSubData must resolve");

    std::vector<uint8_t> actual(sizeBytes, 0);
    fnBind(GL_ARRAY_BUFFER, handle.id);
    fnGetSub(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(sizeBytes), actual.data());
    fnBind(GL_ARRAY_BUFFER, 0);
    Require(glGetError() == GL_NO_ERROR, "glGetBufferSubData raised GL error");
    return actual;
}

struct OffscreenContext
{
    SDL_Window*   window  = nullptr;
    SDL_GLContext context = nullptr;

    void Create()
    {
        Require(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);
        window  = SDL_CreateWindow("UpdateBuffer orphan contract", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        context = window ? SDL_GL_CreateContext(window) : nullptr;
        Require(context && SDL_GL_MakeCurrent(window, context), SDL_GetError());
        std::fprintf(stderr, "GL: %s / %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
    }

    void Close()
    {
        if (context)
            SDL_GL_DestroyContext(context);
        if (window)
            SDL_DestroyWindow(window);
        SDL_Quit();
    }
};

void VerifyOrphanAndReadback(RHI::BufferHandle handle)
{
    constexpr int    kUpdateCalls = 10;
    constexpr size_t kWriteBytes  = 512;
    constexpr size_t kCapBytes    = 1024;

    ResetMeters();
    std::vector<uint8_t> lastPayload;
    for (int i = 0; i < kUpdateCalls; ++i)
    {
        lastPayload = MakePattern(kWriteBytes, static_cast<uint8_t>(i + 1));
        RHI::UpdateBuffer(handle, lastPayload.data(), lastPayload.size());
    }

    Require(glGetError() == GL_NO_ERROR, "UpdateBuffer 512B into 1024B raised GL error");
    Require(g_BufferDataOrphanCount == kUpdateCalls, "expected 10 glBufferData orphan calls");
    Require(g_BufferSubDataCount == kUpdateCalls, "expected 10 glBufferSubData calls");
    Require(g_LastOrphanSizeBytes == static_cast<GLsizeiptr>(kCapBytes), "orphan size must preserve 1024B capacity");
    Require(FrameProfiler::CounterValue(FrameProfiler::Counter::BufferOrphans) == static_cast<uint32_t>(kUpdateCalls),
            "FrameProfiler BufferOrphans count mismatch");
    Require(ReadBackBuffer(handle, kWriteBytes) == lastPayload, "512B readback mismatch after UpdateBuffer");

    // Empty, null, and invalid-handle calls must be no-ops without corrupting prior bytes.
    ResetMeters();
    RHI::UpdateBuffer(handle, nullptr, kWriteBytes);
    RHI::UpdateBuffer(handle, lastPayload.data(), 0);
    RHI::UpdateBuffer(RHI::BufferHandle{}, lastPayload.data(), kWriteBytes);
    Require(glGetError() == GL_NO_ERROR, "guarded UpdateBuffer calls raised GL error");
    Require(g_BufferDataOrphanCount == 0, "guarded UpdateBuffer calls must not orphan");
    Require(g_BufferSubDataCount == 0, "guarded UpdateBuffer calls must not upload");
    Require(ReadBackBuffer(handle, kWriteBytes) == lastPayload, "guarded calls corrupted existing buffer data");

    // Growing past initial capacity must orphan at the larger size and upload cleanly.
    constexpr size_t kGrowBytes = 2048;
    const auto       growData   = MakePattern(kGrowBytes, 99);
    ResetMeters();
    RHI::UpdateBuffer(handle, growData.data(), growData.size());
    Require(glGetError() == GL_NO_ERROR, "growing UpdateBuffer raised GL error");
    Require(g_BufferDataOrphanCount == 1, "growing UpdateBuffer must orphan once");
    Require(g_LastOrphanSizeBytes == static_cast<GLsizeiptr>(kGrowBytes), "growing orphan size mismatch");
    Require(g_BufferSubDataCount == 1, "growing UpdateBuffer must upload once");
    Require(ReadBackBuffer(handle, kGrowBytes) == growData, "2048B readback mismatch after grow");
}
}

extern "C" SDL_FunctionPointer __wrap_SDL_GL_GetProcAddress(const char* name)
{
    SDL_FunctionPointer realProc = __real_SDL_GL_GetProcAddress(name);
    if (!realProc || !name)
        return realProc;
    if (std::strcmp(name, "glBufferData") == 0)
    {
        g_RealBufferData = reinterpret_cast<PFNGLBUFFERDATAPROC_TEST>(realProc);
        return reinterpret_cast<SDL_FunctionPointer>(MeteredBufferData);
    }
    if (std::strcmp(name, "glBufferSubData") == 0)
    {
        g_RealBufferSubData = reinterpret_cast<PFNGLBUFFERSUBDATAPROC_TEST>(realProc);
        return reinterpret_cast<SDL_FunctionPointer>(MeteredBufferSubData);
    }
    return realProc;
}

int main()
{
    OffscreenContext ctx;
    try
    {
        ctx.Create();
        FrameProfiler::g_CountersEnabled = true;

        // Pre-init guard: UpdateBuffer before RHI::Init must be a no-op.
        const auto preInitData = MakePattern(512, 7);
        ResetMeters();
        RHI::UpdateBuffer(RHI::BufferHandle{1}, preInitData.data(), preInitData.size());
        Require(g_BufferDataOrphanCount == 0 && g_BufferSubDataCount == 0, "pre-init UpdateBuffer issued GL calls");

        Require(RHI::Init(nullptr, 64, 64), "RHI::Init failed");
        while (glGetError() != GL_NO_ERROR)
        {
        }

        const RHI::BufferHandle handle = RHI::CreateVertexBuffer(nullptr, 1024, RHI::BufferUsage::Dynamic);
        Require(handle.IsValid(), "CreateVertexBuffer failed");
        Require(glGetError() == GL_NO_ERROR, "CreateVertexBuffer raised GL error");

        VerifyOrphanAndReadback(handle);

        RHI::DestroyBuffer(handle);
        RHI::Shutdown();

        // Post-shutdown guard: UpdateBuffer after RHI::Shutdown must be a no-op.
        ResetMeters();
        RHI::UpdateBuffer(RHI::BufferHandle{1}, preInitData.data(), preInitData.size());
        Require(g_BufferDataOrphanCount == 0 && g_BufferSubDataCount == 0,
                "post-shutdown UpdateBuffer issued GL calls");

        ctx.Close();
        std::fputs("UPDATE_BUFFER_ORPHAN_OK\n", stderr);
        return 0;
    }
    catch (const std::exception& ex)
    {
        std::fprintf(stderr, "UpdateBufferOrphanContract failed: %s\n", ex.what());
        ctx.Close();
        return 1;
    }
}
