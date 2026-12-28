// Native SDL + Mesa regression test for BindTexture2D negative-slot guard and IR flush narrowing.
#include "stdafx.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Render/Core/BindState.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/SceneUBO.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/PassthroughShader.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <stdexcept>

namespace
{
using FrameProfiler::Counter;

constexpr int kWidth = 64;
constexpr int kHeight = 64;

void Require(bool ok, const char* why)
{
    if (!ok)
        throw std::runtime_error(why);
}

void DrainGLErrors()
{
    while (glGetError() != GL_NO_ERROR) {}
}

void EmitQuad(float x)
{
    IR::Begin(GL_QUADS);
    IR::Color4f(1.f, 1.f, 1.f, 1.f);
    IR::TexCoord2f(0.f, 0.f);
    IR::Vertex2f(x, 0.f);
    IR::TexCoord2f(1.f, 0.f);
    IR::Vertex2f(x + 8.f, 0.f);
    IR::TexCoord2f(1.f, 1.f);
    IR::Vertex2f(x + 8.f, 8.f);
    IR::TexCoord2f(0.f, 1.f);
    IR::Vertex2f(x, 8.f);
    IR::End();
}

void ResetCounters()
{
    FrameProfiler::g_CountersEnabled = true;
    FrameProfiler::CounterValue(Counter::IRDraws) = 0;
    FrameProfiler::CounterValue(Counter::IRBreakTexture) = 0;
    FrameProfiler::CounterValue(Counter::TextureBinds) = 0;
}

struct Device
{
    SDL_Window* window{};
    SDL_GLContext context{};
    RHI::TextureHandle tex0{};
    RHI::TextureHandle tex1{};

    void Create()
    {
        Require(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);
        window = SDL_CreateWindow("BindState contract", kWidth, kHeight, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        context = window ? SDL_GL_CreateContext(window) : nullptr;
        Require(context && SDL_GL_MakeCurrent(window, context), SDL_GetError());
        std::fprintf(stderr, "GL: %s / %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
        g_CoreProfile = true;
        Require(RHI::Init(nullptr, kWidth, kHeight), "RHI init failed");
        RHI::SetViewport(0, 0, kWidth, kHeight);
        GlobalUBO::Instance().Create();
        GlobalUBO::Instance().SetOrtho(0.f, kWidth, 0.f, kHeight);
        SceneUBO::Instance().Create();
        PassthroughShader::Instance().Create();
        Require(PassthroughShader::Instance().IsCreated(), "PassthroughShader init failed");
        IR::Create();
        constexpr unsigned char white[16] = {255, 255, 255, 255, 255, 255, 255, 255,
                                             255, 255, 255, 255, 255, 255, 255, 255};
        constexpr unsigned char blue[16] = {0, 0, 255, 255, 0, 0, 255, 255,
                                            0, 0, 255, 255, 0, 0, 255, 255};
        tex0 = RHI::CreateTexture({2, 2}, white);
        tex1 = RHI::CreateTexture({2, 2}, blue);
        Require(tex0.IsValid() && tex1.IsValid(), "fixture texture creation failed");
    }

    void Close()
    {
        IR::Destroy();
        RHI::DestroyTexture(tex1);
        RHI::DestroyTexture(tex0);
        PassthroughShader::Instance().Destroy();
        SceneUBO::Instance().Destroy();
        GlobalUBO::Instance().Destroy();
        RHI::Shutdown();
        SDL_GL_DestroyContext(context);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }
};

void CheckNegativeSlotGuard(GLuint tex0, GLuint tex1)
{
    BindTexture2D(0, tex0);
    IR::Flush();
    DrainGLErrors();
    ResetCounters();

    EmitQuad(0.f);
    BindTexture2D(-1, tex0);
    BindTexture2D(-42, tex1);
    Require(glGetError() == GL_NO_ERROR, "negative slot produced a GL error");
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 0, "negative slot flushed pending IR batch");
    Require(FrameProfiler::CounterValue(Counter::IRBreakTexture) == 0, "negative slot recorded a texture flush");
    Require(FrameProfiler::CounterValue(Counter::TextureBinds) == 0, "negative slot issued a texture bind");

    GLint activeUnit = 0;
    GLint boundTex = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeUnit);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &boundTex);
    Require(activeUnit == GL_TEXTURE0, "negative slot altered active texture unit");
    Require(static_cast<GLuint>(boundTex) == tex0, "negative slot altered unit-0 binding");

    // Also verify negative slot does not match the -1 sentinel after InvalidateActiveTextureUnitCache().
    InvalidateActiveTextureUnitCache();
    BindTexture2D(-1, tex1);
    Require(glGetError() == GL_NO_ERROR, "negative slot after active-unit invalidation produced a GL error");
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 0, "negative slot after invalidation flushed IR");
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &boundTex);
    Require(static_cast<GLuint>(boundTex) == tex0, "negative slot after invalidation overwrote unit-0 binding");

    IR::Flush();
}

void CheckActiveUnitSwitchWithoutTextureChange(GLuint tex0, GLuint tex1)
{
    BindTexture2D(0, tex0);
    BindTexture2D(1, tex1);
    IR::Flush();
    DrainGLErrors();
    ResetCounters();

    EmitQuad(0.f);
    // Unit 1 is currently active, while unit 0 already has tex0 bound.
    BindTexture2D(0, tex0);
    Require(glGetError() == GL_NO_ERROR, "active-unit switch produced a GL error");
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 0, "active-unit-only switch flushed pending IR batch");
    Require(FrameProfiler::CounterValue(Counter::IRBreakTexture) == 0, "active-unit-only switch recorded IR break");
    Require(FrameProfiler::CounterValue(Counter::TextureBinds) == 0, "same-texture rebind issued glBindTexture");

    GLint activeUnit = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeUnit);
    Require(activeUnit == GL_TEXTURE0, "BindTexture2D did not switch active texture unit to 0");

    // A second quad must merge with the still-pending batch into one draw call.
    EmitQuad(16.f);
    IR::Flush();
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 1, "merged quads did not submit in a single draw");
}

void CheckTextureChangeFlushesIR(GLuint tex0, GLuint tex1)
{
    BindTexture2D(0, tex0);
    IR::Flush();
    DrainGLErrors();
    ResetCounters();

    EmitQuad(0.f);
    BindTexture2D(0, tex1);
    Require(glGetError() == GL_NO_ERROR, "texture change produced a GL error");
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 1, "texture change did not flush pending IR batch");
    Require(FrameProfiler::CounterValue(Counter::IRBreakTexture) == 1, "texture change did not record texture break");
    Require(FrameProfiler::CounterValue(Counter::TextureBinds) == 1, "texture change did not bind texture");

    GLint boundTex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &boundTex);
    Require(static_cast<GLuint>(boundTex) == tex1, "unit 0 did not bind tex1");
}

void CheckUntrackedHighSlotConservativelyFlushes(GLuint tex0)
{
    GLint maxUnits = 0;
    glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &maxUnits);
    Require(maxUnits > 8, "Mesa core 3.3 must expose > 8 texture units");

    BindTexture2D(0, tex0);
    IR::Flush();
    DrainGLErrors();
    ResetCounters();

    EmitQuad(0.f);
    BindTexture2D(8, tex0);
    Require(glGetError() == GL_NO_ERROR, "untracked slot 8 produced a GL error");
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 1, "first untracked slot bind did not flush IR");
    Require(FrameProfiler::CounterValue(Counter::IRBreakTexture) == 1, "first untracked slot bind missed break");

    EmitQuad(16.f);
    BindTexture2D(8, tex0);
    Require(glGetError() == GL_NO_ERROR, "repeated untracked slot 8 produced a GL error");
    Require(FrameProfiler::CounterValue(Counter::IRDraws) == 2, "repeated untracked slot bind did not flush IR");
    Require(FrameProfiler::CounterValue(Counter::IRBreakTexture) == 2, "repeated untracked slot bind missed break");
}
}  // namespace

int main()
{
    try
    {
        Device device;
        device.Create();
        CheckNegativeSlotGuard(device.tex0.id, device.tex1.id);
        CheckActiveUnitSwitchWithoutTextureChange(device.tex0.id, device.tex1.id);
        CheckTextureChangeFlushesIR(device.tex0.id, device.tex1.id);
        CheckUntrackedHighSlotConservativelyFlushes(device.tex0.id);
        device.Close();
        std::fputs("BIND_STATE_OK\n", stderr);
    }
    catch (const std::exception& failure)
    {
        std::fprintf(stderr, "bind_state_contract: %s\n", failure.what());
        return 1;
    }
    return 0;
}
