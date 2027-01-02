// 职责：用合成 OpenGL 桩验证 CPlanarShadowShader 的 uniform 缓存、混合状态同步与生命周期失效。
// 入口：doctest TEST_CASE。
// 上游：直接编译 PlanarShadowShader.cpp 生产实现。
// 下游：记录 GL uniform 写入、IR 刷新与 AlphaBlendType 转换。
// 不变量：零/负/NaN 初值不跳过首次上传；Shutdown 后重初始化必须清空缓存；混合态与 AlphaBlendType 保持一致。
#include "doctest.h"
#include "Render/Shaders/PlanarShadowShader.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Core/BindState.h"
#include "Render/Core/GLProcAddress.h"
#include "Render/RHI/RHI.h"
#include "Core/Utilities/FrameProfiler.h"

#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
struct SyntheticGLState
{
    GLuint nextHandle       = 1;
    GLuint boundProgram     = 0;
    GLuint boundVAO         = 0;
    int    alphaBlendType   = 0;
    bool   blendEnabled     = false;
    GLenum blendSrc         = 0;
    GLenum blendDst         = 0;
    bool   polygonOffsetOn  = false;
    int    polygonEnableCnt = 0;
    int    polygonDisableCnt = 0;
    int    irBlendFlushes   = 0;
    int    glEnableBlendCnt = 0;
    int    glDisableBlendCnt = 0;
    int    glBlendFuncCnt   = 0;
    int    profilerUniformWrites = 0;
    int    drawCalls        = 0;
    int    drawIndexedCalls = 0;

    std::vector<std::string> events;
    std::unordered_map<GLint, int> uniformWriteCounts;
    std::unordered_map<GLint, int> lastIntUniforms;
    std::unordered_map<GLint, float> lastFloatUniforms;
    std::unordered_map<GLint, std::array<float, 3>> lastVec3Uniforms;
    std::unordered_map<GLint, std::array<float, 16>> lastMat4Uniforms;

    int totalUniformWrites() const
    {
        int total = 0;
        for (const auto& entry : uniformWriteCounts)
            total += entry.second;
        return total;
    }

    void resetCounters()
    {
        polygonEnableCnt      = 0;
        polygonDisableCnt     = 0;
        irBlendFlushes        = 0;
        glEnableBlendCnt      = 0;
        glDisableBlendCnt     = 0;
        glBlendFuncCnt        = 0;
        profilerUniformWrites = 0;
        drawCalls             = 0;
        drawIndexedCalls      = 0;
        events.clear();
        uniformWriteCounts.clear();
    }

    void resetAll()
    {
        *this = SyntheticGLState{};
    }
};

SyntheticGLState g_GL;

constexpr GLint kLocBodyOrigin    = 1;
constexpr GLint kLocSx            = 2;
constexpr GLint kLocSy            = 3;
constexpr GLint kLocShadowAlpha   = 4;
constexpr GLint kLocMVP           = 5;
constexpr GLint kLocUseGPUSkin    = 6;
constexpr GLint kLocSkinOrigin    = 7;
constexpr GLint kLocSkinScale     = 8;
constexpr GLint kLocRestScale     = 9;
constexpr GLint kLocRotationScale = 10;

GLuint stubCreateShader(GLenum) { return g_GL.nextHandle++; }
void stubShaderSource(GLuint, GLsizei, const GLchar* const*, const GLint*) {}
void stubCompileShader(GLuint) {}
void stubGetShaderiv(GLuint, GLenum, GLint* params) { *params = 1; }
GLuint stubCreateProgram() { return g_GL.nextHandle++; }
void stubAttachShader(GLuint, GLuint) {}
void stubLinkProgram(GLuint) {}
void stubGetProgramiv(GLuint, GLenum, GLint* params) { *params = 1; }
void stubDeleteShader(GLuint) {}
void stubDeleteProgram(GLuint) {}

GLint stubGetUniformLocation(GLuint, const GLchar* name)
{
    if (std::strcmp(name, "u_BodyOrigin") == 0) return kLocBodyOrigin;
    if (std::strcmp(name, "u_Sx") == 0) return kLocSx;
    if (std::strcmp(name, "u_Sy") == 0) return kLocSy;
    if (std::strcmp(name, "u_ShadowAlpha") == 0) return kLocShadowAlpha;
    if (std::strcmp(name, "u_MVP") == 0) return kLocMVP;
    if (std::strcmp(name, "u_UseGPUSkin") == 0) return kLocUseGPUSkin;
    if (std::strcmp(name, "u_SkinOrigin") == 0) return kLocSkinOrigin;
    if (std::strcmp(name, "u_SkinScale") == 0) return kLocSkinScale;
    if (std::strcmp(name, "u_RestScale") == 0) return kLocRestScale;
    if (std::strcmp(name, "u_RotationScale") == 0) return kLocRotationScale;
    return -1;
}

GLuint stubGetUniformBlockIndex(GLuint, const GLchar*) { return 0; }
void stubUniformBlockBinding(GLuint, GLuint, GLuint) {}

void stubUniform1i(GLint location, GLint value)
{
    g_GL.uniformWriteCounts[location]++;
    g_GL.lastIntUniforms[location] = value;
}

void stubUniform1f(GLint location, GLfloat value)
{
    g_GL.uniformWriteCounts[location]++;
    g_GL.lastFloatUniforms[location] = value;
}

void stubUniform3fv(GLint location, GLsizei, const GLfloat* value)
{
    g_GL.uniformWriteCounts[location]++;
    std::array<float, 3> copy{};
    std::memcpy(copy.data(), value, sizeof(copy));
    g_GL.lastVec3Uniforms[location] = copy;
}

void stubUniformMatrix4fv(GLint location, GLsizei, GLboolean, const GLfloat* value)
{
    g_GL.uniformWriteCounts[location]++;
    std::array<float, 16> copy{};
    std::memcpy(copy.data(), value, sizeof(copy));
    g_GL.lastMat4Uniforms[location] = copy;
}

void stubGenVertexArrays(GLsizei, GLuint* arrays) { *arrays = g_GL.nextHandle++; }
void stubDeleteVertexArrays(GLsizei, const GLuint*) {}
void stubVertexAttribPointer(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*) {}
void stubEnableVertexAttribArray(GLuint) {}
void stubGenBuffers(GLsizei, GLuint* buffers) { *buffers = g_GL.nextHandle++; }
void stubBindBuffer(GLenum, GLuint) {}
void stubBufferData(GLenum, GLsizeiptr, const void*, GLenum) {}
void stubBufferSubData(GLenum, GLintptr, GLsizeiptr, const void*) {}
void stubDeleteBuffers(GLsizei, const GLuint*) {}

std::array<float, 16> MakeIdentityMVP()
{
    return {1.f, 0.f, 0.f, 0.f,
            0.f, 1.f, 0.f, 0.f,
            0.f, 0.f, 1.f, 0.f,
            0.f, 0.f, 0.f, 1.f};
}

struct ShaderFixture
{
    ShaderFixture()
    {
        CPlanarShadowShader::Instance().Shutdown();
        g_GL.resetAll();
        REQUIRE(CPlanarShadowShader::Instance().Init());
        g_GL.resetCounters();
    }

    ~ShaderFixture()
    {
        CPlanarShadowShader::Instance().Shutdown();
    }
};
}  // namespace

void glEnable(GLenum cap)
{
    if (cap == GL_BLEND)
    {
        g_GL.blendEnabled = true;
        g_GL.glEnableBlendCnt++;
        g_GL.events.push_back("glEnable(GL_BLEND)");
    }
    else if (cap == GL_POLYGON_OFFSET_FILL)
    {
        g_GL.polygonOffsetOn = true;
        g_GL.polygonEnableCnt++;
    }
}

void glDisable(GLenum cap)
{
    if (cap == GL_BLEND)
    {
        g_GL.blendEnabled = false;
        g_GL.glDisableBlendCnt++;
        g_GL.events.push_back("glDisable(GL_BLEND)");
    }
    else if (cap == GL_POLYGON_OFFSET_FILL)
    {
        g_GL.polygonOffsetOn = false;
        g_GL.polygonDisableCnt++;
    }
}

void glPolygonOffset(GLfloat, GLfloat) {}

void glBlendFunc(GLenum sfactor, GLenum dfactor)
{
    g_GL.blendSrc = sfactor;
    g_GL.blendDst = dfactor;
    g_GL.glBlendFuncCnt++;
    g_GL.events.push_back("glBlendFunc");
}

void BindVAO(GLuint vao) { g_GL.boundVAO = vao; }
void InvalidateVAOCache() { g_GL.boundVAO = 0; }
void BindProgram(GLuint program) { g_GL.boundProgram = program; }
void InvalidateProgramCache() { g_GL.boundProgram = 0; }

namespace RHI
{
void Draw(Topology, uint32_t, uint32_t) { g_GL.drawCalls++; }
void DrawIndexed(Topology, uint32_t, uint32_t) { g_GL.drawIndexedCalls++; }
}  // namespace RHI

namespace FrameProfiler
{
void CountGLCall(Counter counter)
{
    if (counter == Counter::UniformWrites)
        g_GL.profilerUniformWrites++;
}
void TagBufferOrphan() {}
}  // namespace FrameProfiler

namespace MuGL
{
void* GetProcAddress(const char* name)
{
    if (std::strcmp(name, "glCreateShader") == 0) return reinterpret_cast<void*>(&stubCreateShader);
    if (std::strcmp(name, "glShaderSource") == 0) return reinterpret_cast<void*>(&stubShaderSource);
    if (std::strcmp(name, "glCompileShader") == 0) return reinterpret_cast<void*>(&stubCompileShader);
    if (std::strcmp(name, "glGetShaderiv") == 0) return reinterpret_cast<void*>(&stubGetShaderiv);
    if (std::strcmp(name, "glCreateProgram") == 0) return reinterpret_cast<void*>(&stubCreateProgram);
    if (std::strcmp(name, "glAttachShader") == 0) return reinterpret_cast<void*>(&stubAttachShader);
    if (std::strcmp(name, "glLinkProgram") == 0) return reinterpret_cast<void*>(&stubLinkProgram);
    if (std::strcmp(name, "glGetProgramiv") == 0) return reinterpret_cast<void*>(&stubGetProgramiv);
    if (std::strcmp(name, "glDeleteShader") == 0) return reinterpret_cast<void*>(&stubDeleteShader);
    if (std::strcmp(name, "glDeleteProgram") == 0) return reinterpret_cast<void*>(&stubDeleteProgram);
    if (std::strcmp(name, "glGetUniformLocation") == 0) return reinterpret_cast<void*>(&stubGetUniformLocation);
    if (std::strcmp(name, "glUniform1i") == 0) return reinterpret_cast<void*>(&stubUniform1i);
    if (std::strcmp(name, "glUniform1f") == 0) return reinterpret_cast<void*>(&stubUniform1f);
    if (std::strcmp(name, "glUniform3fv") == 0) return reinterpret_cast<void*>(&stubUniform3fv);
    if (std::strcmp(name, "glUniformMatrix4fv") == 0) return reinterpret_cast<void*>(&stubUniformMatrix4fv);
    if (std::strcmp(name, "glGenVertexArrays") == 0) return reinterpret_cast<void*>(&stubGenVertexArrays);
    if (std::strcmp(name, "glDeleteVertexArrays") == 0) return reinterpret_cast<void*>(&stubDeleteVertexArrays);
    if (std::strcmp(name, "glVertexAttribPointer") == 0) return reinterpret_cast<void*>(&stubVertexAttribPointer);
    if (std::strcmp(name, "glEnableVertexAttribArray") == 0)
        return reinterpret_cast<void*>(&stubEnableVertexAttribArray);
    if (std::strcmp(name, "glGenBuffers") == 0) return reinterpret_cast<void*>(&stubGenBuffers);
    if (std::strcmp(name, "glBindBuffer") == 0) return reinterpret_cast<void*>(&stubBindBuffer);
    if (std::strcmp(name, "glBufferData") == 0) return reinterpret_cast<void*>(&stubBufferData);
    if (std::strcmp(name, "glBufferSubData") == 0) return reinterpret_cast<void*>(&stubBufferSubData);
    if (std::strcmp(name, "glDeleteBuffers") == 0) return reinterpret_cast<void*>(&stubDeleteBuffers);
    return nullptr;
}

void* GetNativeProcAddress(const char* name)
{
    if (std::strcmp(name, "glGetUniformBlockIndex") == 0)
        return reinterpret_cast<void*>(&stubGetUniformBlockIndex);
    if (std::strcmp(name, "glUniformBlockBinding") == 0)
        return reinterpret_cast<void*>(&stubUniformBlockBinding);
    return GetProcAddress(name);
}
}  // namespace MuGL

// Mirrors ZzzOpenglUtil.cpp's AlphaBlendType state machine and IR::Flush ordering.
void DisableAlphaBlend()
{
    if (g_GL.alphaBlendType != 0)
    {
        g_GL.irBlendFlushes++;
        g_GL.events.push_back("IR::Flush(Blend)");
        g_GL.alphaBlendType = 0;
        glDisable(GL_BLEND);
    }
}

void EnableAlphaTest(bool)
{
    if (g_GL.alphaBlendType != 2)
    {
        g_GL.irBlendFlushes++;
        g_GL.events.push_back("IR::Flush(Blend)");
        g_GL.alphaBlendType = 2;
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
}

void EnableAlphaBlend()
{
    if (g_GL.alphaBlendType != 3)
    {
        g_GL.irBlendFlushes++;
        g_GL.events.push_back("IR::Flush(Blend)");
        g_GL.alphaBlendType = 3;
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
    }
}

void EnableAlphaBlend3()
{
    if (g_GL.alphaBlendType != 6)
    {
        g_GL.irBlendFlushes++;
        g_GL.events.push_back("IR::Flush(Blend)");
        g_GL.alphaBlendType = 6;
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
}

void EnableStandardAlphaBlend()
{
    if (g_GL.alphaBlendType == 2 || g_GL.alphaBlendType == 6)
        return;
    g_GL.irBlendFlushes++;
    g_GL.events.push_back("IR::Flush(Blend)");
    g_GL.alphaBlendType = 2;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

TEST_CASE("PlanarShadowShader defers u_UseGPUSkin and handles mixed Draw and DrawGPUSkinned in one Begin/End pair")
{
    ShaderFixture fixture;
    auto&         shader = CPlanarShadowShader::Instance();
    const auto    mvp    = MakeIdentityMVP();
    const float   origin[3] = {10.f, 20.f, 30.f};
    const float   verts[9]  = {0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f, 0.f};

    REQUIRE(shader.Begin(origin, mvp.data(), 2000.f, 4000.f, 0.45f));
    CHECK(g_GL.uniformWriteCounts[kLocUseGPUSkin] == 0);
    CHECK(g_GL.totalUniformWrites() == 5);

    shader.Draw(verts, 3);
    CHECK(g_GL.uniformWriteCounts[kLocUseGPUSkin] == 1);
    CHECK(g_GL.lastIntUniforms[kLocUseGPUSkin] == 0);

    shader.Draw(verts, 3);
    CHECK(g_GL.uniformWriteCounts[kLocUseGPUSkin] == 1);

    shader.DrawGPUSkinned(77, 0, 18, nullptr, 1.0f, 1.0f, 1.0f);
    CHECK(g_GL.uniformWriteCounts[kLocUseGPUSkin] == 2);
    CHECK(g_GL.lastIntUniforms[kLocUseGPUSkin] == 1);
    CHECK(g_GL.uniformWriteCounts[kLocSkinOrigin] == 1);
    CHECK(g_GL.uniformWriteCounts[kLocSkinScale] == 1);
    CHECK(g_GL.uniformWriteCounts[kLocRestScale] == 1);
    CHECK(g_GL.uniformWriteCounts[kLocRotationScale] == 1);

    shader.DrawGPUSkinned(77, 18, 12, nullptr, 1.0f, 1.0f, 1.0f);
    CHECK(g_GL.uniformWriteCounts[kLocUseGPUSkin] == 2);
    CHECK(g_GL.uniformWriteCounts[kLocSkinScale] == 1);

    shader.Draw(verts, 3);
    CHECK(g_GL.uniformWriteCounts[kLocUseGPUSkin] == 3);
    CHECK(g_GL.lastIntUniforms[kLocUseGPUSkin] == 0);

    shader.DrawGPUSkinned(77, 30, 6, nullptr, 1.0f, 1.0f, 1.0f);
    CHECK(g_GL.uniformWriteCounts[kLocUseGPUSkin] == 4);
    CHECK(g_GL.lastIntUniforms[kLocUseGPUSkin] == 1);
    CHECK(g_GL.uniformWriteCounts[kLocSkinScale] == 1);

    shader.End();
    CHECK_FALSE(g_GL.polygonOffsetOn);
    CHECK(g_GL.polygonEnableCnt == 1);
    CHECK(g_GL.polygonDisableCnt == 1);
    CHECK(g_GL.profilerUniformWrites == g_GL.totalUniformWrites());
}

TEST_CASE("PlanarShadowShader explicit validity flags never skip zero, negative, or NaN first uploads")
{
    ShaderFixture fixture;
    auto&         shader = CPlanarShadowShader::Instance();
    const auto    mvp    = MakeIdentityMVP();
    const float   zeroOrigin[3] = {0.f, 0.f, 0.f};
    const float   nanVal = std::numeric_limits<float>::quiet_NaN();

    REQUIRE(shader.Begin(zeroOrigin, mvp.data(), 0.0f, -1.0f, nanVal));
    CHECK(g_GL.uniformWriteCounts[kLocBodyOrigin] == 1);
    CHECK(g_GL.uniformWriteCounts[kLocSx] == 1);
    CHECK(g_GL.uniformWriteCounts[kLocSy] == 1);
    CHECK(g_GL.uniformWriteCounts[kLocShadowAlpha] == 1);
    CHECK(g_GL.uniformWriteCounts[kLocMVP] == 1);

    shader.DrawGPUSkinned(42, 0, 6, zeroOrigin, 0.0f, -2.0f, nanVal);
    CHECK(g_GL.uniformWriteCounts[kLocUseGPUSkin] == 1);
    CHECK(g_GL.uniformWriteCounts[kLocSkinOrigin] == 1);
    CHECK(g_GL.uniformWriteCounts[kLocSkinScale] == 1);
    CHECK(g_GL.uniformWriteCounts[kLocRestScale] == 1);
    CHECK(g_GL.uniformWriteCounts[kLocRotationScale] == 1);
    shader.End();
}

TEST_CASE("PlanarShadowShader invalidates uniform cache on Shutdown and re-uploads after re-Init")
{
    ShaderFixture fixture;
    auto&         shader    = CPlanarShadowShader::Instance();
    const auto    mvp       = MakeIdentityMVP();
    const float   origin[3] = {100.f, 200.f, 0.f};

    REQUIRE(shader.Begin(origin, mvp.data(), 2000.f, 4000.f, 0.45f));
    shader.DrawGPUSkinned(55, 0, 12, nullptr, 1.0f, 1.0f, 1.0f);
    shader.End();
    CHECK(g_GL.totalUniformWrites() == 10);

    shader.Shutdown();
    REQUIRE(shader.Init());
    g_GL.resetCounters();

    REQUIRE(shader.Begin(origin, mvp.data(), 2000.f, 4000.f, 0.45f));
    shader.DrawGPUSkinned(55, 0, 12, nullptr, 1.0f, 1.0f, 1.0f);
    shader.End();
    CHECK(g_GL.totalUniformWrites() == 10);
    CHECK(g_GL.profilerUniformWrites == 10);
}

TEST_CASE("PlanarShadowShader synchronizes AlphaBlendType before DisableAlphaBlend and EnableAlphaTest")
{
    ShaderFixture fixture;
    auto&         shader    = CPlanarShadowShader::Instance();
    const auto    mvp       = MakeIdentityMVP();
    const float   origin[3] = {5.f, 10.f, 0.f};

    // Start from opaque state (AlphaBlendType == 0).
    CHECK(g_GL.alphaBlendType == 0);
    CHECK_FALSE(g_GL.blendEnabled);

    REQUIRE(shader.Begin(origin, mvp.data(), 2000.f, 4000.f, 0.45f));
    CHECK(g_GL.alphaBlendType == 2);
    CHECK(g_GL.blendEnabled);
    CHECK(g_GL.blendSrc == GL_SRC_ALPHA);
    CHECK(g_GL.blendDst == GL_ONE_MINUS_SRC_ALPHA);
    REQUIRE(g_GL.events.size() == 3);
    CHECK(g_GL.events[0] == "IR::Flush(Blend)");
    CHECK(g_GL.events[1] == "glEnable(GL_BLEND)");
    CHECK(g_GL.events[2] == "glBlendFunc");
    shader.End();

    // Subsequent EnableAlphaTest must see AlphaBlendType == 2 and avoid redundant GL blend calls.
    g_GL.resetCounters();
    EnableAlphaTest(false);
    CHECK(g_GL.irBlendFlushes == 0);
    CHECK(g_GL.glEnableBlendCnt == 0);
    CHECK(g_GL.glBlendFuncCnt == 0);

    // Subsequent DisableAlphaBlend must see AlphaBlendType != 0 and disable GL_BLEND.
    DisableAlphaBlend();
    CHECK(g_GL.alphaBlendType == 0);
    CHECK_FALSE(g_GL.blendEnabled);
    CHECK(g_GL.irBlendFlushes == 1);
    CHECK(g_GL.glDisableBlendCnt == 1);

    // Calling Begin when AlphaBlendType is already 6 (EnableAlphaBlend3) must be a no-op for blend state.
    EnableAlphaBlend3();
    g_GL.resetCounters();
    REQUIRE(shader.Begin(origin, mvp.data(), 2000.f, 4000.f, 0.45f));
    CHECK(g_GL.alphaBlendType == 6);
    CHECK(g_GL.irBlendFlushes == 0);
    CHECK(g_GL.glEnableBlendCnt == 0);
    CHECK(g_GL.glBlendFuncCnt == 0);
    shader.End();
}

TEST_CASE("PlanarShadowShader 160-entity shadow pass matches 169 constant-scale and 328 varying-scale uniform writes")
{
    constexpr int kEntityCount = 160;
    const auto    mvp          = MakeIdentityMVP();

    SUBCASE("constant-scale 160-entity pass writes 169 uniforms")
    {
        ShaderFixture fixture;
        auto&         shader = CPlanarShadowShader::Instance();
        for (int i = 0; i < kEntityCount; ++i)
        {
            const float origin[3] = {static_cast<float>(i) * 10.f, 50.f, 0.f};
            REQUIRE(shader.Begin(origin, mvp.data(), 2000.f, 4000.f, 0.45f));
            shader.DrawGPUSkinned(101, 0, 24, nullptr, 1.0f, 1.0f, 1.0f);
            shader.End();
        }
        CHECK(g_GL.totalUniformWrites() == 169);
        CHECK(g_GL.profilerUniformWrites == 169);
        CHECK(g_GL.polygonEnableCnt == kEntityCount);
        CHECK(g_GL.polygonDisableCnt == kEntityCount);
    }

    SUBCASE("varying-scale 160-entity pass writes 328 uniforms")
    {
        ShaderFixture fixture;
        auto&         shader = CPlanarShadowShader::Instance();
        for (int i = 0; i < kEntityCount; ++i)
        {
            const float origin[3] = {static_cast<float>(i) * 10.f, 50.f, 0.f};
            const float scale     = 0.8f + static_cast<float>(i) * 0.01f;
            REQUIRE(shader.Begin(origin, mvp.data(), 2000.f, 4000.f, 0.45f));
            shader.DrawGPUSkinned(101, 0, 24, nullptr, scale, 1.0f, 1.0f);
            shader.End();
        }
        CHECK(g_GL.totalUniformWrites() == 328);
        CHECK(g_GL.profilerUniformWrites == 328);
        CHECK(g_GL.polygonEnableCnt == kEntityCount);
        CHECK(g_GL.polygonDisableCnt == kEntityCount);
    }
}
