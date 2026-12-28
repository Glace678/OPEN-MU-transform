// 职责：验证 TerrainShader 在核心配置下绑定 SceneData 并与 PassthroughShader 线性雾一致。
// 入口：main()，支持可选 --capture <ppm路径> 导出雾效开关对比帧。
// 上游：CTest 注册为 terrain_shader_fog_contract。
// 下游：RHI、GlobalUBO、SceneUBO、TerrainShader、PassthroughShader 与 ImmediateRenderer。
// 不变量：关闭雾效像素与无雾参考逐像素一致；开启雾效与 PassthroughShader 同深度误差不超过 1 LSB。
#include "stdafx.h"
#include "Render/Core/BindState.h"
#include "Render/Core/GLProcAddress.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/SceneUBO.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Shaders/TerrainShader.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl_glext.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
constexpr int FrameWidth = 256;
constexpr int FrameHeight = 256;
constexpr float FogStart = 2000.0f;
constexpr float FogEnd = 2700.0f;
constexpr float FogColor[3] = {0.20f, 0.35f, 0.65f};
constexpr float NearDepth = 800.0f;
constexpr float MidDepth = 2350.0f;
constexpr float FarDepth = 3400.0f;

using Pixels = std::vector<unsigned char>;

struct TerrainVertex
{
    float x, y, z;
    float r, g, b;
    float alpha;
};

void Require(bool ok, const char* reason)
{
    if (!ok)
        throw std::runtime_error(reason);
}

void BuildPerspective(float fovYDeg, float aspect, float zNear, float zFar, float out[16])
{
    const float f = 1.0f / std::tan(fovYDeg * 0.5f * 3.14159265f / 180.0f);
    std::memset(out, 0, sizeof(float) * 16);
    out[0] = f / aspect;
    out[5] = f;
    out[10] = (zFar + zNear) / (zNear - zFar);
    out[11] = -1.0f;
    out[14] = (2.0f * zFar * zNear) / (zNear - zFar);
}

struct GLProcs
{
    PFNGLGENVERTEXARRAYSPROC genVertexArrays{};
    PFNGLDELETEVERTEXARRAYSPROC deleteVertexArrays{};
    PFNGLBINDVERTEXARRAYPROC bindVertexArray{};
    PFNGLGENBUFFERSPROC genBuffers{};
    PFNGLDELETEBUFFERSPROC deleteBuffers{};
    PFNGLBINDBUFFERPROC bindBuffer{};
    PFNGLBUFFERDATAPROC bufferData{};
    PFNGLENABLEVERTEXATTRIBARRAYPROC enableAttrib{};
    PFNGLVERTEXATTRIBPOINTERPROC attribPointer{};

    void Load()
    {
        genVertexArrays = reinterpret_cast<PFNGLGENVERTEXARRAYSPROC>(MuGL::GetProcAddress("glGenVertexArrays"));
        deleteVertexArrays =
            reinterpret_cast<PFNGLDELETEVERTEXARRAYSPROC>(MuGL::GetProcAddress("glDeleteVertexArrays"));
        bindVertexArray = reinterpret_cast<PFNGLBINDVERTEXARRAYPROC>(MuGL::GetProcAddress("glBindVertexArray"));
        genBuffers = reinterpret_cast<PFNGLGENBUFFERSPROC>(MuGL::GetProcAddress("glGenBuffers"));
        deleteBuffers = reinterpret_cast<PFNGLDELETEBUFFERSPROC>(MuGL::GetProcAddress("glDeleteBuffers"));
        bindBuffer = reinterpret_cast<PFNGLBINDBUFFERPROC>(MuGL::GetProcAddress("glBindBuffer"));
        bufferData = reinterpret_cast<PFNGLBUFFERDATAPROC>(MuGL::GetProcAddress("glBufferData"));
        enableAttrib =
            reinterpret_cast<PFNGLENABLEVERTEXATTRIBARRAYPROC>(MuGL::GetProcAddress("glEnableVertexAttribArray"));
        attribPointer = reinterpret_cast<PFNGLVERTEXATTRIBPOINTERPROC>(MuGL::GetProcAddress("glVertexAttribPointer"));
        Require(genVertexArrays && deleteVertexArrays && bindVertexArray && genBuffers && deleteBuffers && bindBuffer &&
                    bufferData && enableAttrib && attribPointer,
                "failed to load GL VAO/VBO functions");
    }
};

struct TestDevice
{
    SDL_Window* window{};
    SDL_GLContext context{};
    GLProcs gl{};
    GLuint vao{};
    GLuint vbo{};
    RHI::TextureHandle solidTex{};
    RHI::TextureHandle alphaTex{};
    RHI::TextureHandle checkerTex{};

    void Create()
    {
        Require(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);
        window = SDL_CreateWindow("TerrainShader fog contract", FrameWidth, FrameHeight,
                                  SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        context = window ? SDL_GL_CreateContext(window) : nullptr;
        Require(context && SDL_GL_MakeCurrent(window, context), SDL_GetError());

        GLint profile = 0;
        glGetIntegerv(GL_CONTEXT_PROFILE_MASK, &profile);
        Require((profile & GL_CONTEXT_CORE_PROFILE_BIT) != 0, "core profile required");

        g_CoreProfile = true;
        Require(RHI::Init(nullptr, FrameWidth, FrameHeight), "RHI::Init failed");
        RHI::SetViewport(0, 0, FrameWidth, FrameHeight);
        gl.Load();

        GlobalUBO::Instance().Create();
        SceneUBO::Instance().Create();
        TerrainShader::Instance().Create();
        PassthroughShader::Instance().Create();
        IR::Create();
        Require(TerrainShader::Instance().IsCreated(), "TerrainShader creation failed");
        Require(PassthroughShader::Instance().IsCreated(), "PassthroughShader creation failed");

        CreateGeometryAndTextures();
    }

    void CreateGeometryAndTextures()
    {
        gl.genVertexArrays(1, &vao);
        gl.genBuffers(1, &vbo);
        gl.bindVertexArray(vao);
        gl.bindBuffer(GL_ARRAY_BUFFER, vbo);
        gl.enableAttrib(0);
        gl.attribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(TerrainVertex), reinterpret_cast<void*>(0));
        gl.enableAttrib(1);
        gl.attribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(TerrainVertex),
                         reinterpret_cast<void*>(sizeof(float) * 3));
        gl.enableAttrib(2);
        gl.attribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(TerrainVertex),
                         reinterpret_cast<void*>(sizeof(float) * 6));
        gl.bindVertexArray(0);

        constexpr unsigned char solidRgba[] = {204, 153, 102, 255};
        constexpr unsigned char alphaRgba[] = {204, 153, 102, 40};
        constexpr unsigned char checkerRgba[] = {
            210, 175, 110, 255, 85,  135, 70,  255,
            85,  135, 70,  255, 210, 175, 110, 255,
        };
        solidTex = RHI::CreateTexture({1, 1}, solidRgba);
        alphaTex = RHI::CreateTexture({1, 1}, alphaRgba);
        checkerTex = RHI::CreateTexture({2, 2}, checkerRgba);
        Require(solidTex.IsValid() && alphaTex.IsValid() && checkerTex.IsValid(), "texture creation failed");
    }

    void Close()
    {
        IR::Destroy();
        if (vbo)
            gl.deleteBuffers(1, &vbo);
        if (vao)
            gl.deleteVertexArrays(1, &vao);
        RHI::DestroyTexture(checkerTex);
        RHI::DestroyTexture(alphaTex);
        RHI::DestroyTexture(solidTex);
        PassthroughShader::Instance().Destroy();
        TerrainShader::Instance().Destroy();
        SceneUBO::Instance().Destroy();
        GlobalUBO::Instance().Destroy();
        RHI::Shutdown();
        if (context)
            SDL_GL_DestroyContext(context);
        if (window)
            SDL_DestroyWindow(window);
        SDL_Quit();
    }
};

void SetupCamera()
{
    float proj[16];
    BuildPerspective(45.0f, 1.0f, 100.0f, 4000.0f, proj);
    constexpr float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    GlobalUBO::Instance().SetProj(proj);
    GlobalUBO::Instance().SetView(identity);
    GlobalUBO::Instance().SetModel(identity);
}

std::array<unsigned char, 3> SampleCenter(const Pixels& pixels)
{
    const int cx = FrameWidth / 2;
    const int cy = FrameHeight / 2;
    const size_t offset = static_cast<size_t>((cy * FrameWidth + cx) * 3);
    return {pixels[offset], pixels[offset + 1], pixels[offset + 2]};
}

Pixels ReadFrame()
{
    Pixels pixels(static_cast<size_t>(FrameWidth * FrameHeight * 3), 0);
    Require(RHI::ReadColorFramebuffer(0, 0, FrameWidth, FrameHeight, pixels.data()), "readback failed");
    Require(glGetError() == GL_NO_ERROR, "GL error during render");
    return pixels;
}

std::array<unsigned char, 3> RenderTerrainQuadAtDepth(TestDevice& dev, float depth, RHI::TextureHandle tex,
                                                      float lightScale, float alphaRef)
{
    SetupCamera();
    DisableAlphaBlend();
    DisableCullFace();
    DisableDepthTest();
    RHI::Clear(true, true, 0.0f, 0.0f, 0.0f, 1.0f);

    const float halfExtent = depth * 0.6f;
    const TerrainVertex verts[6] = {
        {-halfExtent, -halfExtent, -depth, lightScale, lightScale, lightScale, 0.0f},
        {halfExtent, -halfExtent, -depth, lightScale, lightScale, lightScale, 0.0f},
        {halfExtent, halfExtent, -depth, lightScale, lightScale, lightScale, 0.0f},
        {-halfExtent, -halfExtent, -depth, lightScale, lightScale, lightScale, 0.0f},
        {halfExtent, halfExtent, -depth, lightScale, lightScale, lightScale, 0.0f},
        {-halfExtent, halfExtent, -depth, lightScale, lightScale, lightScale, 0.0f},
    };

    g_AlphaRef = alphaRef;
    TerrainShader::Instance().Bind();
    TerrainShader::Instance().SetBaseTexture(tex.id);
    TerrainShader::Instance().SetOverlayTexture(tex.id);
    TerrainShader::Instance().SetUVScale(0.01f, 0.01f, 0.01f, 0.01f);
    TerrainShader::Instance().SetWaterMove(0.0f);
    TerrainShader::Instance().SetWaterFlags(false, false);
    TerrainShader::Instance().SyncAlphaRef();

    dev.gl.bindVertexArray(dev.vao);
    dev.gl.bindBuffer(GL_ARRAY_BUFFER, dev.vbo);
    dev.gl.bufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    dev.gl.bindVertexArray(0);
    TerrainShader::Instance().Unbind();

    return SampleCenter(ReadFrame());
}

std::array<unsigned char, 3> RenderPassthroughQuadAtDepth(TestDevice& dev, float depth, float lightScale)
{
    SetupCamera();
    DisableAlphaBlend();
    DisableCullFace();
    DisableDepthTest();
    RHI::Clear(true, true, 0.0f, 0.0f, 0.0f, 1.0f);

    const float halfExtent = depth * 0.6f;
    g_AlphaRef = -1.0f;
    PassthroughShader::Instance().Bind();
    PassthroughShader::Instance().SetTexture(dev.solidTex.id);
    PassthroughShader::Instance().SetUseTexture(true);
    PassthroughShader::Instance().SetUseFog(true);
    PassthroughShader::Instance().SetTexCombineAdd(false);

    IR::Begin(GL_TRIANGLES);
    IR::Color4f(lightScale, lightScale, lightScale, 1.0f);
    IR::TexCoord2f(0.5f, 0.5f);
    IR::Vertex3f(-halfExtent, -halfExtent, -depth);
    IR::Vertex3f(halfExtent, -halfExtent, -depth);
    IR::Vertex3f(halfExtent, halfExtent, -depth);
    IR::Vertex3f(-halfExtent, -halfExtent, -depth);
    IR::Vertex3f(halfExtent, halfExtent, -depth);
    IR::Vertex3f(-halfExtent, halfExtent, -depth);
    IR::End();
    IR::Flush();
    PassthroughShader::Instance().Unbind();

    return SampleCenter(ReadFrame());
}

void RequireColorNear(const std::array<unsigned char, 3>& actual, const std::array<unsigned char, 3>& expected,
                      int maxDelta, const char* label)
{
    for (int i = 0; i < 3; ++i)
    {
        const int diff = std::abs(static_cast<int>(actual[i]) - static_cast<int>(expected[i]));
        if (diff > maxDelta)
        {
            std::fprintf(stderr, "%s channel %d mismatch: got %u expected %u (maxDelta=%d)\n", label, i, actual[i],
                         expected[i], maxDelta);
            throw std::runtime_error(label);
        }
    }
}

void VerifyFogBehavior(TestDevice& dev)
{
    // 1. Fog disabled: near, mid, and far depths must produce identical un-fogged colors.
    SceneUBO::Instance().SetFog(FogStart, FogEnd, FogColor, false);
    const auto unfoggedNear = RenderTerrainQuadAtDepth(dev, NearDepth, dev.solidTex, 0.8f, -1.0f);
    const auto unfoggedMid = RenderTerrainQuadAtDepth(dev, MidDepth, dev.solidTex, 0.8f, -1.0f);
    const auto unfoggedFar = RenderTerrainQuadAtDepth(dev, FarDepth, dev.solidTex, 0.8f, -1.0f);
    RequireColorNear(unfoggedMid, unfoggedNear, 0, "fog-disabled mid must match near");
    RequireColorNear(unfoggedFar, unfoggedNear, 0, "fog-disabled far must match near");

    // 2. Fog enabled: near stays un-fogged, mid matches PassthroughShader, far reaches FogColor.
    SceneUBO::Instance().SetFog(FogStart, FogEnd, FogColor, true);
    const auto foggedNear = RenderTerrainQuadAtDepth(dev, NearDepth, dev.solidTex, 0.8f, -1.0f);
    const auto foggedMid = RenderTerrainQuadAtDepth(dev, MidDepth, dev.solidTex, 0.8f, -1.0f);
    const auto foggedFar = RenderTerrainQuadAtDepth(dev, FarDepth, dev.solidTex, 0.8f, -1.0f);
    const auto passthroughMid = RenderPassthroughQuadAtDepth(dev, MidDepth, 0.8f);

    const std::array<unsigned char, 3> expectedFogRgb = {
        static_cast<unsigned char>(std::lround(FogColor[0] * 255.0f)),
        static_cast<unsigned char>(std::lround(FogColor[1] * 255.0f)),
        static_cast<unsigned char>(std::lround(FogColor[2] * 255.0f)),
    };
    RequireColorNear(foggedNear, unfoggedNear, 1, "fog-enabled near must stay un-fogged");
    RequireColorNear(foggedMid, passthroughMid, 1, "fog-enabled mid must match PassthroughShader");
    RequireColorNear(foggedFar, expectedFogRgb, 1, "fog-enabled far must reach fog color");
    Require(foggedMid != unfoggedMid && foggedMid != foggedFar, "mid depth must be partially fogged");

    // 3. Degenerate range u_FogStart == u_FogEnd must not produce NaN/black artifacts.
    SceneUBO::Instance().SetFog(2200.0f, 2200.0f, FogColor, true);
    const auto degenerateFar = RenderTerrainQuadAtDepth(dev, FarDepth, dev.solidTex, 0.8f, -1.0f);
    const auto degenerateNear = RenderTerrainQuadAtDepth(dev, NearDepth, dev.solidTex, 0.8f, -1.0f);
    RequireColorNear(degenerateFar, expectedFogRgb, 1, "degenerate fog far must clamp to fog color");
    RequireColorNear(degenerateNear, unfoggedNear, 1, "degenerate fog near must clamp to terrain color");

    // 4. Alpha-test discard must still discard fragments under active fog.
    SceneUBO::Instance().SetFog(FogStart, FogEnd, FogColor, true);
    const auto discarded = RenderTerrainQuadAtDepth(dev, MidDepth, dev.alphaTex, 0.8f, 0.5f);
    RequireColorNear(discarded, {0, 0, 0}, 0, "alpha-tested fragment must still be discarded under fog");
}

Pixels RenderTerrainPlane(TestDevice& dev, bool fogEnabled)
{
    SetupCamera();
    DisableAlphaBlend();
    DisableCullFace();
    DisableDepthTest();
    SceneUBO::Instance().SetFog(FogStart, FogEnd, FogColor, fogEnabled);
    RHI::Clear(true, true, FogColor[0], FogColor[1], FogColor[2], 1.0f);

    const TerrainVertex plane[6] = {
        {-1600.0f, -220.0f, -600.0f, 1.0f, 1.0f, 1.0f, 0.0f},
        {1600.0f, -220.0f, -600.0f, 1.0f, 1.0f, 1.0f, 0.0f},
        {1600.0f, -220.0f, -3400.0f, 1.0f, 1.0f, 1.0f, 0.0f},
        {-1600.0f, -220.0f, -600.0f, 1.0f, 1.0f, 1.0f, 0.0f},
        {1600.0f, -220.0f, -3400.0f, 1.0f, 1.0f, 1.0f, 0.0f},
        {-1600.0f, -220.0f, -3400.0f, 1.0f, 1.0f, 1.0f, 0.0f},
    };

    g_AlphaRef = -1.0f;
    TerrainShader::Instance().Bind();
    TerrainShader::Instance().SetBaseTexture(dev.checkerTex.id);
    TerrainShader::Instance().SetOverlayTexture(dev.checkerTex.id);
    TerrainShader::Instance().SetUVScale(0.005f, 0.005f, 0.005f, 0.005f);
    TerrainShader::Instance().SetWaterMove(0.0f);
    TerrainShader::Instance().SetWaterFlags(false, false);
    TerrainShader::Instance().SyncAlphaRef();

    dev.gl.bindVertexArray(dev.vao);
    dev.gl.bindBuffer(GL_ARRAY_BUFFER, dev.vbo);
    dev.gl.bufferData(GL_ARRAY_BUFFER, sizeof(plane), plane, GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    dev.gl.bindVertexArray(0);
    TerrainShader::Instance().Unbind();

    return ReadFrame();
}

void WriteSideBySidePpm(const std::string& path, const Pixels& left, const Pixels& right)
{
    FILE* file = std::fopen(path.c_str(), "wb");
    Require(file != nullptr, "failed to open PPM capture output");
    const int outWidth = FrameWidth * 2 + 4;
    std::fprintf(file, "P6\n%d %d\n255\n", outWidth, FrameHeight);
    const unsigned char divider[12] = {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255};
    for (int y = FrameHeight - 1; y >= 0; --y)
    {
        const size_t rowOffset = static_cast<size_t>(y * FrameWidth * 3);
        std::fwrite(&left[rowOffset], 1, static_cast<size_t>(FrameWidth * 3), file);
        std::fwrite(divider, 1, sizeof(divider), file);
        std::fwrite(&right[rowOffset], 1, static_cast<size_t>(FrameWidth * 3), file);
    }
    std::fclose(file);
}
} // namespace

int main(int argc, char** argv)
{
    std::string capturePath;
    if (argc == 3 && std::strcmp(argv[1], "--capture") == 0)
        capturePath = argv[2];

    TestDevice dev;
    try
    {
        dev.Create();
        VerifyFogBehavior(dev);
        if (!capturePath.empty())
        {
            const Pixels noFog = RenderTerrainPlane(dev, false);
            const Pixels withFog = RenderTerrainPlane(dev, true);
            WriteSideBySidePpm(capturePath, noFog, withFog);
        }
        dev.Close();
    }
    catch (const std::exception& ex)
    {
        std::fprintf(stderr, "TerrainShaderFogContract failed: %s\n", ex.what());
        dev.Close();
        return 1;
    }

    std::puts("TERRAIN_FOG_OK");
    return 0;
}
