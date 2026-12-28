// Contract test for selective texture cache invalidation on RHI::DestroyTexture.
// Entry: main() sets up an offscreen SDL3 + OpenGL 3.3 Core context with real RHI, BindState,
// PassthroughShader, and ImmediateRenderer.
// Invariants:
// - Deleting an unbound texture produces zero redundant TextureBinds on unaffected slots.
// - Deleting a bound texture invalidates every cached slot holding that ID (not just the first).
// - Deleted ID reuse forces a real glBindTexture rather than hitting a stale cache entry.
// - DestroyTexture preserves s_lastActiveSlot and GL_ACTIVE_TEXTURE.
// - Deleting an unbound texture does not break a pending ImmediateRenderer batch.
#include "stdafx.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Render/Core/BindState.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/SceneUBO.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include <SDL3/SDL.h>
#include <array>
#include <cstdio>
#include <stdexcept>

namespace
{
constexpr int kWidth = 32;
constexpr int kHeight = 32;
using FrameProfiler::Counter;

void Require(bool condition, const char* reason)
{
    if (!condition)
        throw std::runtime_error(reason);
}

RHI::TextureHandle MakeSolidTexture(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    const std::array<uint8_t, 4> pixel = {r, g, b, a};
    const auto handle = RHI::CreateTexture({1, 1}, pixel.data());
    Require(handle.IsValid(), "CreateTexture failed");
    return handle;
}

void EmitQuad(float x, float y, float size)
{
    IR::Begin(GL_QUADS);
    IR::Color4f(1.f, 1.f, 1.f, 1.f);
    IR::TexCoord2f(0.f, 0.f);
    IR::Vertex2f(x, y);
    IR::TexCoord2f(1.f, 0.f);
    IR::Vertex2f(x + size, y);
    IR::TexCoord2f(1.f, 1.f);
    IR::Vertex2f(x + size, y + size);
    IR::TexCoord2f(0.f, 1.f);
    IR::Vertex2f(x, y + size);
    IR::End();
}

struct GLFixture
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
        window = SDL_CreateWindow("TextureDestroyCacheContract", kWidth, kHeight, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        context = window ? SDL_GL_CreateContext(window) : nullptr;
        Require(context && SDL_GL_MakeCurrent(window, context), SDL_GetError());
        g_CoreProfile = true;
        Require(RHI::Init(nullptr, kWidth, kHeight), "RHI::Init failed");
        RHI::SetViewport(0, 0, kWidth, kHeight);
        GlobalUBO::Instance().Create();
        GlobalUBO::Instance().SetOrtho(0.f, static_cast<float>(kWidth), 0.f, static_cast<float>(kHeight));
        SceneUBO::Instance().Create();
        PassthroughShader::Instance().Create();
        Require(PassthroughShader::Instance().IsCreated(), "PassthroughShader init failed");
        IR::Create(IR::QuadPath::Indexed);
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

void TestUnboundDeletionAndActiveSlotPreservation()
{
    const auto tex0 = MakeSolidTexture(255, 0, 0, 255);
    const auto tex1 = MakeSolidTexture(0, 255, 0, 255);
    const auto tex2 = MakeSolidTexture(0, 0, 255, 255);
    const auto tex3 = MakeSolidTexture(255, 255, 0, 255);
    const auto unusedTex = MakeSolidTexture(128, 128, 128, 255);

    RHI::BindTexture(tex0, 0);
    RHI::BindTexture(tex1, 1);
    RHI::BindTexture(tex2, 2);
    RHI::BindTexture(tex3, 3);

    FrameProfiler::ResetCounters();
    FrameProfiler::g_CountersEnabled = true;

    RHI::DestroyTexture(unusedTex);

    GLint activeUnit = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeUnit);
    Require(activeUnit == GL_TEXTURE0 + 3, "DestroyTexture changed GL_ACTIVE_TEXTURE");

    RHI::BindTexture(tex3, 3);
    RHI::BindTexture(tex0, 0);
    RHI::BindTexture(tex1, 1);
    RHI::BindTexture(tex2, 2);
    Require(FrameProfiler::CounterValue(Counter::TextureBinds) == 0,
            "unbound DestroyTexture caused redundant TextureBinds on unaffected slots");

    RHI::DestroyTexture(tex0);
    RHI::DestroyTexture(tex1);
    RHI::DestroyTexture(tex2);
    RHI::DestroyTexture(tex3);
}

void TestBoundMultiSlotDeletion()
{
    const auto texShared = MakeSolidTexture(200, 100, 50, 255);
    const auto texOther = MakeSolidTexture(50, 100, 200, 255);

    RHI::BindTexture(texShared, 0);
    RHI::BindTexture(texShared, 2);
    RHI::BindTexture(texOther, 1);

    FrameProfiler::ResetCounters();
    FrameProfiler::g_CountersEnabled = true;

    RHI::DestroyTexture(texShared);

    GLint activeUnit = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeUnit);
    Require(activeUnit == GL_TEXTURE0 + 1, "bound DestroyTexture changed GL_ACTIVE_TEXTURE");

    // Unaffected slot 1 stays cached.
    RHI::BindTexture(texOther, 1);
    Require(FrameProfiler::CounterValue(Counter::TextureBinds) == 0,
            "bound DestroyTexture invalidated unrelated slot 1");

    // Both matching slots (0 and 2) must be invalidated and force a real bind even for texture 0.
    BindTexture2D(0, 0);
    Require(FrameProfiler::CounterValue(Counter::TextureBinds) == 1,
            "bound DestroyTexture failed to invalidate first matching slot 0");
    BindTexture2D(2, 0);
    Require(FrameProfiler::CounterValue(Counter::TextureBinds) == 2,
            "bound DestroyTexture failed to invalidate second matching slot 2");

    RHI::DestroyTexture(texOther);
}

void TestIdReuseAndZeroGuard()
{
    // Guard: InvalidateTextureCacheForId(0) must not disturb slots legitimately caching texture 0.
    BindTexture2D(0, 0);
    FrameProfiler::ResetCounters();
    FrameProfiler::g_CountersEnabled = true;
    InvalidateTextureCacheForId(0);
    BindTexture2D(0, 0);
    Require(FrameProfiler::CounterValue(Counter::TextureBinds) == 0,
            "InvalidateTextureCacheForId(0) corrupted cached zero slot");

    // Selective invalidation on a live texture must force a real rebind of the same numeric ID.
    const auto texRed = MakeSolidTexture(255, 0, 0, 255);
    RHI::BindTexture(texRed, 0);
    FrameProfiler::ResetCounters();
    InvalidateTextureCacheForId(texRed.id);
    RHI::BindTexture(texRed, 0);
    Require(FrameProfiler::CounterValue(Counter::TextureBinds) == 1,
            "InvalidateTextureCacheForId did not force rebind on matching ID");

    // Real delete + recreate: even when GL reuses the deleted numeric ID, the new texture binds and renders.
    RHI::DestroyTexture(texRed);
    const auto texGreen = MakeSolidTexture(0, 255, 0, 255);
    RHI::BindTexture(texGreen, 0);

    GLint boundId = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &boundId);
    Require(static_cast<GLuint>(boundId) == texGreen.id, "recreated texture was not bound to GL");

    DisableAlphaBlend();
    DisableCullFace();
    DisableDepthTest();
    PassthroughShader::Instance().SetUseFog(false);
    RHI::Clear(true, true, 0, 0, 0, 1);
    RHI::BeginFrame();
    PassthroughShader::Instance().SetTexture(texGreen.id);
    EmitQuad(0.f, 0.f, static_cast<float>(kWidth));
    IR::Flush();

    std::array<unsigned char, kWidth * kHeight * 3> pixels{};
    Require(RHI::ReadColorFramebuffer(0, 0, kWidth, kHeight, pixels.data()), "ReadColorFramebuffer failed");
    const size_t centerOffset = 3 * ((kHeight / 2) * kWidth + (kWidth / 2));
    Require(pixels[centerOffset] == 0 && pixels[centerOffset + 1] > 200 && pixels[centerOffset + 2] == 0,
            "recreated texture rendered wrong color after ID reuse");

    RHI::DestroyTexture(texGreen);
}

void TestImmediateRendererBatchContinuity()
{
    const auto activeTex = MakeSolidTexture(255, 255, 255, 255);
    const auto unusedTex = MakeSolidTexture(16, 32, 48, 255);

    IR::Flush();
    DisableAlphaBlend();
    DisableCullFace();
    DisableDepthTest();
    PassthroughShader::Instance().SetUseFog(false);
    RHI::Clear(true, true, 0, 0, 0, 1);
    RHI::BeginFrame();
    PassthroughShader::Instance().SetTexture(activeTex.id);

    FrameProfiler::ResetCounters();
    FrameProfiler::g_CountersEnabled = true;

    EmitQuad(2.f, 2.f, 8.f);
    RHI::DestroyTexture(unusedTex);
    BindTexture2D(0, activeTex.id);
    EmitQuad(14.f, 2.f, 8.f);

    Require(FrameProfiler::CounterValue(Counter::IRBreakTexture) == 0,
            "unbound DestroyTexture caused false IRBreakTexture flush");
    Require(FrameProfiler::CounterValue(Counter::TextureBinds) == 0,
            "unbound DestroyTexture caused redundant TextureBinds during IR batch");

    IR::Flush();
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 1,
            "unbound DestroyTexture split a compatible IR batch into multiple draws");

    RHI::DestroyTexture(activeTex);
}
}  // namespace

int main()
{
    GLFixture fixture;
    try
    {
        fixture.Create();
        TestUnboundDeletionAndActiveSlotPreservation();
        TestBoundMultiSlotDeletion();
        TestIdReuseAndZeroGuard();
        TestImmediateRendererBatchContinuity();
        Require(glGetError() == GL_NO_ERROR, "unexpected GL error");
        fixture.Close();
        std::puts("TEXTURE_DESTROY_CACHE_OK");
        return 0;
    }
    catch (const std::exception& ex)
    {
        std::fprintf(stderr, "TextureDestroyCacheContract failed: %s\n", ex.what());
        fixture.Close();
        return 1;
    }
}
