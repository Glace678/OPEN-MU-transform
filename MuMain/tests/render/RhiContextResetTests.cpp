// OMU-16: Verify RHI::Shutdown resets BindState caches, RHI buffer/UBO maps, and GL proc latches
// across real GL context teardown and recreation under Mesa EGL (SDL offscreen).
#include "stdafx.h"
#include "Render/Core/BindState.h"
#include "Render/Core/RenderConfig.h"
#include "Render/RHI/RHI.h"

#include <SDL3/SDL.h>
#include <array>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>

CErrorReport g_ErrorReport;
bool         FogEnable = false;

namespace
{
constexpr int      kSurfaceWidth       = 64;
constexpr int      kSurfaceHeight      = 64;
constexpr uint32_t kUboReservationTag  = 0x80000000u;
constexpr uint32_t kFirstUboHandleId   = kUboReservationTag | 1u;
constexpr size_t   kDynamicBufferBytes = 256;
constexpr size_t   kUniformBlockBytes  = 64;

void Require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void RequireNoGLError(const char* stage)
{
    const GLenum err = glGetError();
    if (err != GL_NO_ERROR)
    {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "GL error 0x%x at %s", static_cast<unsigned>(err), stage);
        throw std::runtime_error(buf);
    }
}

struct OffscreenGLContext
{
    SDL_Window*   window  = nullptr;
    SDL_GLContext context = nullptr;

    void Create(const char* title)
    {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);

        window  = SDL_CreateWindow(title, kSurfaceWidth, kSurfaceHeight, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        context = window ? SDL_GL_CreateContext(window) : nullptr;
        Require(context != nullptr && SDL_GL_MakeCurrent(window, context), SDL_GetError());

        std::fprintf(stderr, "[RhiContextResetTests] %s: GL=%s | Renderer=%s\n", title,
                     reinterpret_cast<const char*>(glGetString(GL_VERSION)),
                     reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
    }

    void Destroy()
    {
        if (context != nullptr)
        {
            SDL_GL_DestroyContext(context);
            context = nullptr;
        }
        if (window != nullptr)
        {
            SDL_DestroyWindow(window);
            window = nullptr;
        }
    }

    ~OffscreenGLContext() { Destroy(); }
};

void RunCycle(const char* label, bool leaveResourcesForShutdown, GLuint& outTexId)
{
    OffscreenGLContext gl;
    gl.Create(label);

    g_CoreProfile = true;
    Require(RHI::Init(nullptr, kSurfaceWidth, kSurfaceHeight), "RHI::Init failed");
    Require(RHI::GetCaps().glMajor >= 3, "Caps glMajor must be >= 3 after Init");
    Require(RHI::GetCaps().maxTextureSize > 0, "Caps maxTextureSize must be > 0 after Init");
    RequireNoGLError("after RHI::Init");

    GLuint texId = 0;
    glGenTextures(1, &texId);
    Require(texId != 0, "glGenTextures returned 0");
    outTexId = texId;

    BindTexture2D(0, texId);
    GLint boundTex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &boundTex);
    Require(boundTex == static_cast<GLint>(texId), "GL_TEXTURE_BINDING_2D did not match bound texture");

    GLint activeUnit = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeUnit);
    Require(activeUnit == GL_TEXTURE0, "GL_ACTIVE_TEXTURE did not match GL_TEXTURE0");

    // Exercise dynamic buffer bookkeeping (g_BufferCapacity / g_BufferWriteOffset / g_BufferWrapCount).
    const RHI::BufferHandle vbo = RHI::CreateVertexBuffer(nullptr, kDynamicBufferBytes, RHI::BufferUsage::Dynamic);
    Require(vbo.IsValid(), "CreateVertexBuffer failed");
    const std::array<uint8_t, 192> vertexBytes{};
    const size_t                   firstOffset = RHI::AppendBuffer(vbo, vertexBytes.data(), 128);
    Require(firstOffset == 0, "Initial AppendBuffer offset must be 0");
    const size_t wrappedOffset = RHI::AppendBuffer(vbo, vertexBytes.data(), 192);
    Require(wrappedOffset == 0, "Wrapped AppendBuffer offset must be 0");

    // Exercise vertex layout VAO and BindVAO cache.
    RHI::BindVertexBuffer(vbo, RHI::VertexLayout::PosUvColor, 0);

    // Exercise UBO ring, slot map, handle counter, and frame index.
    const RHI::BufferHandle ubo = RHI::CreateUniformBlock(kUniformBlockBytes, 0);
    Require(ubo.id == kFirstUboHandleId, "First UBO handle in a fresh context must restart at reservation id 1");
    const std::array<uint8_t, kUniformBlockBytes> uboBytes{1, 2, 3, 4};
    RHI::UpdateUniformBlock(ubo, uboBytes.data(), uboBytes.size());

    RHI::BeginFrame();
    RHI::SetViewport(0, 0, kSurfaceWidth, kSurfaceHeight);
    RHI::Clear(true, false, 0.1f, 0.2f, 0.3f, 1.0f);

    // Keep texId cached on slot 0 right before shutdown to reproduce stale-cache bind skips.
    BindTexture2D(0, texId);
    RequireNoGLError("before RHI::Shutdown");

    if (!leaveResourcesForShutdown)
    {
        glDeleteTextures(1, &texId);
        RHI::DestroyBuffer(vbo);
        RHI::DestroyUniformBlock(ubo);
    }

    RHI::Shutdown();
    Require(RHI::GetCaps().glMajor == 0 && RHI::GetCaps().maxTextureSize == 0, "Caps must reset on Shutdown");
    // Idempotency check: second Shutdown while already shut down must be safe.
    RHI::Shutdown();

    gl.Destroy();
}
}  // namespace

int main()
{
    try
    {
        // Idempotency check: Shutdown before Init and without any GL context must be safe.
        RHI::Shutdown();
        RHI::Shutdown();

        Require(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());

        GLuint cycle1Tex = 0;
        GLuint cycle2Tex = 0;
        RunCycle("Cycle1", true, cycle1Tex);
        RunCycle("Cycle2", false, cycle2Tex);

        // Idempotency check: Shutdown after context teardown with no current GL context.
        RHI::Shutdown();
        SDL_Quit();

        std::fprintf(stderr, "RHI_CONTEXT_RESET_OK (cycle1Tex=%u, cycle2Tex=%u)\n", cycle1Tex, cycle2Tex);
        return 0;
    }
    catch (const std::exception& ex)
    {
        std::fprintf(stderr, "RHI_CONTEXT_RESET_FAILED: %s\n", ex.what());
        SDL_Quit();
        return 1;
    }
}
