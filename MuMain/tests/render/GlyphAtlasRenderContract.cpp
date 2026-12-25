// Purpose: Native Mesa offscreen OpenGL contract test for persistent GPU GlyphAtlas rendering.
// Entry points: main() running warmed-frame batching, zero-upload, and framebuffer parity checks.
// Collaborators: CUIRenderTextOriginal, Render::Text::SharedGlyphAtlas, RHI, IR, FrameProfiler.
// Invariant: Consecutive warmed RenderText calls merge into one IR draw with zero texture uploads.
#include "stdafx.h"
#include "Core/Platform/BundledFonts.h"
#include "Core/Platform/GameTextDC.h"
#include "Core/Text/OutlineText.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/SceneUBO.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Textures/GlyphAtlas.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "UI/Legacy/UIControls.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
constexpr int kWidth  = 640;
constexpr int kHeight = 480;

void Require(bool ok, const char* why)
{
    if (!ok)
        throw std::runtime_error(why);
}

struct OffscreenDevice
{
    SDL_Window*   window{};
    SDL_GLContext context{};

    void Create()
    {
        Require(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);
        window  = SDL_CreateWindow("GlyphAtlas contract", kWidth, kHeight, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        context = window ? SDL_GL_CreateContext(window) : nullptr;
        Require(context && SDL_GL_MakeCurrent(window, context), SDL_GetError());
        g_CoreProfile   = true;
        WindowWidth     = kWidth;
        WindowHeight    = kHeight;
        g_fScreenRate_x = 1.f;
        g_fScreenRate_y = 1.f;
        Require(RHI::Init(nullptr, kWidth, kHeight), "RHI init");
        RHI::SetViewport(0, 0, kWidth, kHeight);
        GlobalUBO::Instance().Create();
        GlobalUBO::Instance().SetOrtho(0.f, static_cast<float>(kWidth), 0.f, static_cast<float>(kHeight));
        SceneUBO::Instance().Create();
        PassthroughShader::Instance().Create();
        Require(PassthroughShader::Instance().IsCreated(), "passthrough init");
        IR::Create(IR::QuadPath::Indexed);
    }

    void Close()
    {
        g_pRenderText->Release();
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

void ResetFrame()
{
    IR::Flush();
    DisableAlphaBlend();
    DisableCullFace();
    DisableDepthTest();
    PassthroughShader::Instance().SetUseFog(false);
    RHI::Clear(true, true, 0.f, 0.f, 0.f, 1.f);
    RHI::BeginFrame();
}

void VerifyWarmedBatching(HFONT font)
{
    auto& atlas = Render::Text::SharedGlyphAtlas();
    g_pRenderText->SetFont(font);
    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 220, 120, 255);

    // Cold frame: warms Latin, CJK, digits, and punctuation glyphs into the persistent GPU atlas.
    ResetFrame();
    g_pRenderText->RenderText(16, 20, L"Valhalla 0123456789 / HP MP");
    g_pRenderText->RenderText(16, 52, L"勇者大陆 戰盟 账号");
    IR::Flush();
    const std::uint64_t uploadsAfterWarm = atlas.UploadCount();
    Require(uploadsAfterWarm > 0u, "cold frame did not populate GPU glyph atlas");

    // Warmed frame: consecutive labels + dynamic numbers must emit zero uploads and merge into 1 IR draw.
    ResetFrame();
    FrameProfiler::g_CountersEnabled = true;
    FrameProfiler::CounterValue(FrameProfiler::Counter::IRDraws)        = 0;
    FrameProfiler::CounterValue(FrameProfiler::Counter::IRBreakTexture) = 0;

    g_pRenderText->RenderText(16, 20, L"HP 9876 / 5432");
    g_pRenderText->SetTextColor(120, 220, 255, 255);
    g_pRenderText->RenderText(16, 52, L"MP 1024 / 2048");
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->RenderText(16, 84, L"勇者大陆 戰盟 账号");
    g_pRenderText->RenderText(16, 116, L"Valhalla 314159");
    IR::Flush();

    Require(atlas.UploadCount() == uploadsAfterWarm, "warmed frame performed unexpected atlas texture uploads");
    Require(FrameProfiler::CounterValue(FrameProfiler::Counter::IRBreakTexture) == 0u,
            "warmed consecutive RenderText calls flushed on texture");
    Require(FrameProfiler::CounterValue(FrameProfiler::Counter::IRDraws) == 1u,
            "warmed consecutive RenderText calls did not merge into a single IR draw");
    Require(glGetError() == GL_NO_ERROR, "GL error during warmed batching check");
}

void VerifyFramebufferParity(HFONT font, const char* dumpPath)
{
    g_pRenderText->SetFont(font);
    g_pRenderText->SetBgColor(0, 0, 0, 0);
    const std::wstring_view text = L"Webzen 骨直返 0123";
    g_pRenderText->SetTextColor(240, 180, 90, 255);

    ResetFrame();
    g_pRenderText->RenderText(20, 30, text.data());
    IR::Flush();

    std::vector<std::uint8_t> fb(static_cast<std::size_t>(kWidth) * kHeight * 3u, 0u);
    Require(RHI::ReadColorFramebuffer(0, 0, kWidth, kHeight, fb.data()), "ReadColorFramebuffer failed");

    if (dumpPath && dumpPath[0] != '\0')
    {
        if (FILE* f = std::fopen(dumpPath, "wb"))
        {
            std::fprintf(f, "P6\n%d %d\n255\n", kWidth, kHeight);
            std::fwrite(fb.data(), 1, fb.size(), f);
            std::fclose(f);
        }
    }

    // Compare against CPU PaintLabel + TintCoverage blended over black.
    std::vector<std::uint8_t> cpuCov(static_cast<std::size_t>(kWidth) * kHeight * 3u, 0u);
    Core::Text::PaintLabel(text, {20, false}, {cpuCov.data(), kWidth, kHeight, kWidth * 3}, 20, 30, {255, 255, 255},
                           {0, 0, 0});

    int maxDiff = 0;
    int litPixels = 0;
    for (int y = 0; y < kHeight; ++y)
    {
        for (int x = 0; x < kWidth; ++x)
        {
            const std::size_t off = (static_cast<std::size_t>(y) * kWidth + x) * 3u;
            const unsigned    cov = cpuCov[off];
            if (cov > 0u)
                ++litPixels;
            const int expR = static_cast<int>((240u * cov + 127u) / 255u);
            const int expG = static_cast<int>((180u * cov + 127u) / 255u);
            const int expB = static_cast<int>((90u * cov + 127u) / 255u);
            maxDiff        = std::max(maxDiff, std::abs(static_cast<int>(fb[off + 0u]) - expR));
            maxDiff        = std::max(maxDiff, std::abs(static_cast<int>(fb[off + 1u]) - expG));
            maxDiff        = std::max(maxDiff, std::abs(static_cast<int>(fb[off + 2u]) - expB));
        }
    }
    Require(litPixels > 100, "rendered text has too few lit pixels");
    Require(maxDiff <= 1, "GPU glyph atlas framebuffer diverged from CPU PaintLabel reference");

    // Regression: a direct RHI::BindTexture(otherTex, 0) (bypassing CachTexture) between two warmed
    // RenderText calls must still rebind the glyph atlas rather than sampling the clobbering texture.
    const std::uint8_t solidWhite[16] = {255, 255, 255, 255, 255, 255, 255, 255,
                                         255, 255, 255, 255, 255, 255, 255, 255};
    RHI::TextureDesc   clobberDesc{};
    clobberDesc.width  = 2;
    clobberDesc.height = 2;
    RHI::TextureHandle clobberTex = RHI::CreateTexture(clobberDesc, solidWhite);
    Require(clobberTex.IsValid(), "clobber texture creation failed");
    ResetFrame();
    g_pRenderText->RenderText(20, 30, text.data());
    IR::Flush();
    RHI::BindTexture(clobberTex, 0);
    ResetFrame();
    g_pRenderText->RenderText(20, 30, text.data());
    IR::Flush();
    std::vector<std::uint8_t> fbAfterClobber(static_cast<std::size_t>(kWidth) * kHeight * 3u, 0u);
    Require(RHI::ReadColorFramebuffer(0, 0, kWidth, kHeight, fbAfterClobber.data()),
            "ReadColorFramebuffer after unit-0 clobber failed");
    RHI::DestroyTexture(clobberTex);
    Require(fbAfterClobber == fb, "GPU glyph atlas sampled wrong texture after unit-0 clobber");
}
}  // namespace

int main(int argc, char** argv)
{
    OffscreenDevice dev;
    try
    {
        dev.Create();
        mu::pixel::SetRegion(mu::pixel::Region::Common);
        HFONT font = MuConfigureFontRole(Core::Text::FontRole::Body, nullptr, 20, FW_NORMAL);
        Require(g_pRenderText->Create(nullptr), "CUIRenderText::Create failed");

        VerifyWarmedBatching(font);
        VerifyFramebufferParity(font, argc > 1 ? argv[1] : nullptr);

        MuReleaseFontRole(font);
        dev.Close();
        std::printf("GLYPH_ATLAS_RENDER_OK\n");
        return 0;
    }
    catch (const std::exception& e)
    {
        std::fprintf(stderr, "GlyphAtlasRenderContract failed: %s\n", e.what());
        return 1;
    }
}
