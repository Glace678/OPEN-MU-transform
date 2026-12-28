// 职责：验证 RHI_GL 缓冲与 UBO 入口在未初始化或 RHI::Shutdown() 之后不触发任何 OpenGL 调用。
// 入口：独立 CTest 可执行程序，通过 --wrap=SDL_GL_GetProcAddress 统计 Mesa 缓冲/UBO GL 调用。
// 协作者：RHI_GL、SDL3 offscreen OpenGL 3.3 Core 上下文。
// 不变量：RHI::Init() 前创建返回无效句柄且 0 GL 调用；RHI::Shutdown() 后及上下文销毁后调用缓冲/UBO 接口均 0 GL 调用且不崩溃。

#include "stdafx.h"
#include "Render/Core/RenderConfig.h"
#include "Render/RHI/RHI.h"

#include <SDL3/SDL.h>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>

#ifndef APIENTRY
#define APIENTRY
#endif

extern "C" SDL_FunctionPointer __real_SDL_GL_GetProcAddress(const char* name);

namespace
{
constexpr int kViewportWidth = 64;
constexpr int kViewportHeight = 64;
constexpr int kUboBindingSlot = 0;
constexpr size_t kBufferBytes = 64;

using GenBuffersProc = void(APIENTRY*)(GLsizei, GLuint*);
using BindBufferProc = void(APIENTRY*)(GLenum, GLuint);
using BufferDataProc = void(APIENTRY*)(GLenum, GLsizeiptr, const void*, GLenum);
using BufferSubDataProc = void(APIENTRY*)(GLenum, GLintptr, GLsizeiptr, const void*);
using DeleteBuffersProc = void(APIENTRY*)(GLsizei, const GLuint*);
using BindBufferBaseProc = void(APIENTRY*)(GLenum, GLuint, GLuint);
using BindBufferRangeProc = void(APIENTRY*)(GLenum, GLuint, GLuint, GLintptr, GLsizeiptr);
using MapBufferRangeProc = void*(APIENTRY*)(GLenum, GLintptr, GLsizeiptr, GLbitfield);
using UnmapBufferProc = GLboolean(APIENTRY*)(GLenum);
using BufferStorageProc = void(APIENTRY*)(GLenum, GLsizeiptr, const void*, GLbitfield);
using FenceSyncProc = GLsync(APIENTRY*)(GLenum, GLbitfield);
using ClientWaitSyncProc = GLenum(APIENTRY*)(GLsync, GLbitfield, GLuint64);
using DeleteSyncProc = void(APIENTRY*)(GLsync);

struct BufferGLMeter
{
    GenBuffersProc realGenBuffers{};
    BindBufferProc realBindBuffer{};
    BufferDataProc realBufferData{};
    BufferSubDataProc realBufferSubData{};
    DeleteBuffersProc realDeleteBuffers{};
    BindBufferBaseProc realBindBufferBase{};
    BindBufferRangeProc realBindBufferRange{};
    MapBufferRangeProc realMapBufferRange{};
    UnmapBufferProc realUnmapBuffer{};
    BufferStorageProc realBufferStorage{};
    FenceSyncProc realFenceSync{};
    ClientWaitSyncProc realClientWaitSync{};
    DeleteSyncProc realDeleteSync{};

    bool counting = false;
    int totalBufferCalls = 0;
    int deleteBufferCalls = 0;
};

BufferGLMeter g_Meter;

void RecordCall(bool isDelete = false)
{
    if (!g_Meter.counting)
        return;
    ++g_Meter.totalBufferCalls;
    if (isDelete)
        ++g_Meter.deleteBufferCalls;
}

void APIENTRY MeterGenBuffers(GLsizei n, GLuint* buffers)
{
    RecordCall();
    g_Meter.realGenBuffers(n, buffers);
}

void APIENTRY MeterBindBuffer(GLenum target, GLuint buffer)
{
    RecordCall();
    g_Meter.realBindBuffer(target, buffer);
}

void APIENTRY MeterBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage)
{
    RecordCall();
    g_Meter.realBufferData(target, size, data, usage);
}

void APIENTRY MeterBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void* data)
{
    RecordCall();
    g_Meter.realBufferSubData(target, offset, size, data);
}

void APIENTRY MeterDeleteBuffers(GLsizei n, const GLuint* buffers)
{
    RecordCall(true);
    g_Meter.realDeleteBuffers(n, buffers);
}

void APIENTRY MeterBindBufferBase(GLenum target, GLuint index, GLuint buffer)
{
    RecordCall();
    g_Meter.realBindBufferBase(target, index, buffer);
}

void APIENTRY MeterBindBufferRange(GLenum target, GLuint index, GLuint buffer, GLintptr offset, GLsizeiptr size)
{
    RecordCall();
    g_Meter.realBindBufferRange(target, index, buffer, offset, size);
}

void* APIENTRY MeterMapBufferRange(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access)
{
    RecordCall();
    return g_Meter.realMapBufferRange(target, offset, length, access);
}

GLboolean APIENTRY MeterUnmapBuffer(GLenum target)
{
    RecordCall();
    return g_Meter.realUnmapBuffer(target);
}

void APIENTRY MeterBufferStorage(GLenum target, GLsizeiptr size, const void* data, GLbitfield flags)
{
    RecordCall();
    g_Meter.realBufferStorage(target, size, data, flags);
}

GLsync APIENTRY MeterFenceSync(GLenum condition, GLbitfield flags)
{
    RecordCall();
    return g_Meter.realFenceSync(condition, flags);
}

GLenum APIENTRY MeterClientWaitSync(GLsync sync, GLbitfield flags, GLuint64 timeout)
{
    RecordCall();
    return g_Meter.realClientWaitSync(sync, flags, timeout);
}

void APIENTRY MeterDeleteSync(GLsync sync)
{
    RecordCall();
    g_Meter.realDeleteSync(sync);
}

void Require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void ResetMeter(bool enable)
{
    g_Meter.totalBufferCalls = 0;
    g_Meter.deleteBufferCalls = 0;
    g_Meter.counting = enable;
}

struct OffscreenMesaDevice
{
    SDL_Window* window{};
    SDL_GLContext context{};

    void Create()
    {
        Require(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);
        window = SDL_CreateWindow("RHI Buffer Lifecycle", kViewportWidth, kViewportHeight,
                                  SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        context = window ? SDL_GL_CreateContext(window) : nullptr;
        Require(context && SDL_GL_MakeCurrent(window, context), SDL_GetError());
        g_CoreProfile = true;
        Require(RHI::Init(nullptr, kViewportWidth, kViewportHeight), "RHI::Init failed");
    }

    void DestroyContextOnly()
    {
        if (context)
        {
            SDL_GL_DestroyContext(context);
            context = nullptr;
        }
    }

    ~OffscreenMesaDevice()
    {
        DestroyContextOnly();
        if (window)
            SDL_DestroyWindow(window);
        SDL_Quit();
    }
};

void VerifyPreInitGuards()
{
    std::array<uint8_t, kBufferBytes> payload{};
    ResetMeter(true);
    const auto vb = RHI::CreateVertexBuffer(payload.data(), payload.size(), RHI::BufferUsage::Dynamic);
    const auto ib = RHI::CreateIndexBuffer(payload.data(), payload.size(), RHI::BufferUsage::Static);
    const auto ubo = RHI::CreateUniformBlock(payload.size(), kUboBindingSlot);
    ResetMeter(false);

    Require(!vb.IsValid() && !ib.IsValid() && !ubo.IsValid(), "pre-init creation must return invalid handles");
    Require(g_Meter.totalBufferCalls == 0, "pre-init creation issued GL calls");
}

void ExercisePostShutdownCalls(RHI::BufferHandle vertexBuffer, RHI::BufferHandle indexBuffer,
                               RHI::BufferHandle uniformBlock, const char* phase)
{
    std::array<uint8_t, kBufferBytes> payload{};
    payload.fill(0x5A);

    ResetMeter(true);
    RHI::DestroyBuffer(vertexBuffer);
    RHI::DestroyBuffer(indexBuffer);
    RHI::DestroyUniformBlock(uniformBlock);
    RHI::UpdateBuffer(vertexBuffer, payload.data(), payload.size());
    const size_t appendedOffset = RHI::AppendBuffer(vertexBuffer, payload.data(), payload.size());
    RHI::UpdateUniformBlock(uniformBlock, payload.data(), payload.size());
    const auto lateVb = RHI::CreateVertexBuffer(payload.data(), payload.size(), RHI::BufferUsage::Dynamic);
    const auto lateIb = RHI::CreateIndexBuffer(payload.data(), payload.size(), RHI::BufferUsage::Static);
    const auto lateUbo = RHI::CreateUniformBlock(payload.size(), kUboBindingSlot);
    const int calls = g_Meter.totalBufferCalls;
    const int deletes = g_Meter.deleteBufferCalls;
    ResetMeter(false);

    if (calls != 0 || deletes != 0)
    {
        std::fprintf(stderr, "%s: expected 0 GL calls, got total=%d delete=%d\n", phase, calls, deletes);
        throw std::runtime_error("GL call executed after RHI::Shutdown()");
    }
    Require(appendedOffset == 0, "AppendBuffer after shutdown must return 0");
    Require(!lateVb.IsValid() && !lateIb.IsValid() && !lateUbo.IsValid(),
            "post-shutdown creation must return invalid handles");
}
}  // namespace

extern "C" SDL_FunctionPointer __wrap_SDL_GL_GetProcAddress(const char* name)
{
    SDL_FunctionPointer realPtr = __real_SDL_GL_GetProcAddress(name);
    if (!realPtr || !name)
        return realPtr;

#define WRAP_GL(glName, field, wrapper)                              \
    if (std::strcmp(name, glName) == 0)                              \
    {                                                                \
        g_Meter.field = reinterpret_cast<decltype(g_Meter.field)>(realPtr); \
        return reinterpret_cast<SDL_FunctionPointer>(wrapper);       \
    }

    WRAP_GL("glGenBuffers", realGenBuffers, MeterGenBuffers);
    WRAP_GL("glBindBuffer", realBindBuffer, MeterBindBuffer);
    WRAP_GL("glBufferData", realBufferData, MeterBufferData);
    WRAP_GL("glBufferSubData", realBufferSubData, MeterBufferSubData);
    WRAP_GL("glDeleteBuffers", realDeleteBuffers, MeterDeleteBuffers);
    WRAP_GL("glBindBufferBase", realBindBufferBase, MeterBindBufferBase);
    WRAP_GL("glBindBufferRange", realBindBufferRange, MeterBindBufferRange);
    WRAP_GL("glMapBufferRange", realMapBufferRange, MeterMapBufferRange);
    WRAP_GL("glUnmapBuffer", realUnmapBuffer, MeterUnmapBuffer);
    WRAP_GL("glBufferStorage", realBufferStorage, MeterBufferStorage);
    WRAP_GL("glFenceSync", realFenceSync, MeterFenceSync);
    WRAP_GL("glClientWaitSync", realClientWaitSync, MeterClientWaitSync);
    WRAP_GL("glDeleteSync", realDeleteSync, MeterDeleteSync);
#undef WRAP_GL

    return realPtr;
}

int main()
{
    try
    {
        VerifyPreInitGuards();

        OffscreenMesaDevice device;
        device.Create();

        std::array<uint8_t, kBufferBytes> payload{};
        payload.fill(0x2B);

        ResetMeter(true);
        const auto vertexBuffer = RHI::CreateVertexBuffer(payload.data(), payload.size(), RHI::BufferUsage::Dynamic);
        const auto indexBuffer = RHI::CreateIndexBuffer(payload.data(), payload.size(), RHI::BufferUsage::Static);
        const auto uniformBlock = RHI::CreateUniformBlock(payload.size(), kUboBindingSlot);
        RHI::UpdateBuffer(vertexBuffer, payload.data(), payload.size());
        RHI::UpdateUniformBlock(uniformBlock, payload.data(), payload.size());
        const int activeCalls = g_Meter.totalBufferCalls;
        ResetMeter(false);

        Require(vertexBuffer.IsValid() && indexBuffer.IsValid() && uniformBlock.IsValid(),
                "active buffer/UBO creation failed");
        Require(activeCalls > 0, "GL meter did not intercept active Mesa buffer/UBO calls");

        RHI::Shutdown();
        ExercisePostShutdownCalls(vertexBuffer, indexBuffer, uniformBlock, "post-shutdown");

        // Mirror static destructor teardown (GlobalUBO/SceneUBO/BoneUBO) after SDL GL context destruction.
        device.DestroyContextOnly();
        ExercisePostShutdownCalls(vertexBuffer, indexBuffer, uniformBlock, "post-context-destroy");

        std::printf("RHI_BUFFER_LIFECYCLE_OK active_calls=%d\n", activeCalls);
        return 0;
    }
    catch (const std::exception& ex)
    {
        std::fprintf(stderr, "RHI buffer lifecycle contract failed: %s\n", ex.what());
        return 1;
    }
}
