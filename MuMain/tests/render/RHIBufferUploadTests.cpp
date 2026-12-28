// Mesa OpenGL 3.3 Core Profile regression tests for RHI buffer uploads (OMU-16).
#include "stdafx.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Core/Utilities/Log/ErrorReport.h"
#include "Render/Core/BindState.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/RHI/RHI.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include <SDL3/SDL.h>
#include <array>
#include <cstdint>
#include <doctest.h>

// Minimal stubs for non-buffer symbols referenced by RHI_GL.cpp when linked standalone.
bool         FogEnable = false;
CErrorReport g_ErrorReport;
CErrorReport::CErrorReport() {}
CErrorReport::~CErrorReport() {}
void         CErrorReport::Write(const wchar_t*) {}
void         CErrorReport::WriteFormatted(const wchar_t*, ...) {}
void         BindTexture2D(int, GLuint) {}
void         InvalidateTextureCache() {}
void         InvalidateActiveTextureUnitCache() {}
void         BindVAO(GLuint) {}
void         InvalidateVAOCache() {}
void         EnableCullFace() {}
void         DisableCullFace() {}
void         EnableDepthTest() {}
void         DisableDepthTest() {}
void         EnableDepthMask() {}
void         DisableDepthMask() {}
void         EnableAlphaTest(bool) {}
void         EnableAlphaBlend() {}
void         EnableAlphaBlend2() {}
void         EnableAlphaBlend3() {}
void         EnableAlphaBlend4() {}
void         EnableAlphaBlendMinus() {}
void         EnableLightMap() {}
void         DisableAlphaBlend() {}
void         PlatformSwapBuffers(bool) {}
namespace IR
{
void Flush(FlushCause) {}
void Destroy() {}
}  // namespace IR

namespace
{
using FrameProfiler::Counter;

void DrainGlErrors()
{
    while (glGetError() != GL_NO_ERROR)
    {
    }
}

struct OffscreenGlFixture
{
    SDL_Window*   window  = nullptr;
    SDL_GLContext context = nullptr;

    OffscreenGlFixture()
    {
        REQUIRE(SDL_Init(SDL_INIT_VIDEO));
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);
        window = SDL_CreateWindow("RHI Buffer Upload Test", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        REQUIRE(window != nullptr);
        context = SDL_GL_CreateContext(window);
        REQUIRE(context != nullptr);
        REQUIRE(SDL_GL_MakeCurrent(window, context));
        REQUIRE(RHI::Init(nullptr, 64, 64));
        DrainGlErrors();
    }

    ~OffscreenGlFixture()
    {
        RHI::Shutdown();
        if (context)
            SDL_GL_DestroyContext(context);
        if (window)
            SDL_DestroyWindow(window);
        SDL_Quit();
    }
};
}  // namespace

TEST_CASE("rhi_zero_byte_and_null_uploads")
{
    OffscreenGlFixture gl;
    FrameProfiler::g_CountersEnabled = true;

    const std::array<uint8_t, 64> payload = {1, 2, 3, 4};
    const std::array<uint8_t, 64> updated = {5, 6, 7, 8};

    auto vbo = RHI::CreateVertexBuffer(nullptr, 256, RHI::BufferUsage::Dynamic);
    REQUIRE(vbo.IsValid());
    CHECK(glGetError() == GL_NO_ERROR);

    CHECK(RHI::AppendBuffer(vbo, payload.data(), payload.size()) == 0);
    CHECK(glGetError() == GL_NO_ERROR);

    const uint32_t updatesBeforeEmptyAppend = FrameProfiler::CounterValue(Counter::BufferUpdates);
    CHECK(RHI::AppendBuffer(vbo, payload.data(), 0) == 0);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK(RHI::AppendBuffer(vbo, nullptr, payload.size()) == 0);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK(RHI::AppendBuffer(vbo, nullptr, 0) == 0);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK(FrameProfiler::CounterValue(Counter::BufferUpdates) == updatesBeforeEmptyAppend);

    // Subsequent valid append must continue from byte 64 without corruption.
    CHECK(RHI::AppendBuffer(vbo, payload.data(), payload.size()) == payload.size());
    CHECK(glGetError() == GL_NO_ERROR);

    auto ubo = RHI::CreateUniformBlock(payload.size(), 0);
    REQUIRE(ubo.IsValid());
    RHI::BeginFrame();
    RHI::UpdateUniformBlock(ubo, payload.data(), payload.size());
    CHECK(glGetError() == GL_NO_ERROR);

    const uint32_t updatesBeforeEmptyUbo = FrameProfiler::CounterValue(Counter::BufferUpdates);
    const uint32_t skipsBeforeEmptyUbo   = FrameProfiler::CounterValue(Counter::UboSkips);
    RHI::UpdateUniformBlock(ubo, payload.data(), 0);
    CHECK(glGetError() == GL_NO_ERROR);
    RHI::UpdateUniformBlock(ubo, nullptr, payload.size());
    CHECK(glGetError() == GL_NO_ERROR);
    RHI::UpdateUniformBlock(ubo, nullptr, 0);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK(FrameProfiler::CounterValue(Counter::BufferUpdates) == updatesBeforeEmptyUbo);
    CHECK(FrameProfiler::CounterValue(Counter::UboSkips) == skipsBeforeEmptyUbo);

    // Same-frame dirty check remains intact after empty UBO calls.
    RHI::UpdateUniformBlock(ubo, payload.data(), payload.size());
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK(FrameProfiler::CounterValue(Counter::UboSkips) == skipsBeforeEmptyUbo + 1);

    RHI::UpdateUniformBlock(ubo, updated.data(), updated.size());
    CHECK(glGetError() == GL_NO_ERROR);

    RHI::DestroyUniformBlock(ubo);
    RHI::DestroyBuffer(vbo);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("rhi_append_buffer_state_and_wrap_growth")
{
    OffscreenGlFixture gl;
    FrameProfiler::g_CountersEnabled = true;

    const std::array<uint8_t, 128>  chunk{};
    const std::array<uint8_t, 1024> oversize{};

    auto vbo = RHI::CreateVertexBuffer(nullptr, 256, RHI::BufferUsage::Dynamic);
    auto aux = RHI::CreateVertexBuffer(nullptr, 64, RHI::BufferUsage::Dynamic);
    REQUIRE(vbo.IsValid());
    REQUIRE(aux.IsValid());

    RHI::BeginFrame();
    FrameProfiler::CounterValue(Counter::BufferOrphans) = 0;

    // Two 128B appends fill the initial 256B ring without orphaning.
    CHECK(RHI::AppendBuffer(vbo, chunk.data(), chunk.size()) == 0);
    CHECK(RHI::AppendBuffer(vbo, chunk.data(), chunk.size()) == 128);
    CHECK(FrameProfiler::CounterValue(Counter::BufferOrphans) == 0);

    // First wrap orphans at 256B; second wrap in the same frame grows to 512B.
    CHECK(RHI::AppendBuffer(vbo, chunk.data(), chunk.size()) == 0);
    CHECK(FrameProfiler::CounterValue(Counter::BufferOrphans) == 1);
    CHECK(RHI::AppendBuffer(vbo, chunk.data(), chunk.size()) == 128);
    CHECK(RHI::AppendBuffer(vbo, chunk.data(), chunk.size()) == 0);
    CHECK(FrameProfiler::CounterValue(Counter::BufferOrphans) == 2);

    // 512B capacity now holds 4x 128B chunks without another orphan.
    CHECK(RHI::AppendBuffer(vbo, chunk.data(), chunk.size()) == 128);
    CHECK(RHI::AppendBuffer(vbo, chunk.data(), chunk.size()) == 256);
    CHECK(RHI::AppendBuffer(vbo, chunk.data(), chunk.size()) == 384);
    CHECK(FrameProfiler::CounterValue(Counter::BufferOrphans) == 2);

    // Oversize append grows to 2x requested size (2048B).
    RHI::BeginFrame();
    CHECK(RHI::AppendBuffer(vbo, oversize.data(), oversize.size()) == 0);
    CHECK(RHI::AppendBuffer(vbo, oversize.data(), oversize.size()) == 1024);

    // UpdateBuffer auto-grow on a second buffer works alongside AppendBuffer state.
    RHI::UpdateBuffer(aux, chunk.data(), chunk.size());
    CHECK(glGetError() == GL_NO_ERROR);

    RHI::DestroyBuffer(aux);
    RHI::DestroyBuffer(vbo);
    CHECK(glGetError() == GL_NO_ERROR);
}
