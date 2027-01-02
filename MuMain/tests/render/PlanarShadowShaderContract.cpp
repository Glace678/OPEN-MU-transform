// Synthetic C++20 regression contract for CPlanarShadowShader uniform caching and blend-state sync.
#include "Render/Shaders/PlanarShadowShader.h"
#include "Render/Core/BindState.h"
#include "Render/Core/GLProcAddress.h"
#include "Render/RHI/RHI.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Core/Utilities/Log/ErrorReport.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string_view>

ErrorReportStub g_ErrorReport;

namespace
{
enum UniformLoc : GLint
{
    kLocBodyOrigin    = 1,
    kLocSx            = 2,
    kLocSy            = 3,
    kLocShadowAlpha   = 4,
    kLocMVP           = 5,
    kLocUseGPUSkin    = 6,
    kLocSkinOrigin    = 7,
    kLocSkinScale     = 8,
    kLocRestScale     = 9,
    kLocRotationScale = 10,
};

struct MockGLState
{
    GLuint nextHandle           = 1;
    int    uniformWriteCalls    = 0;
    int    profilerUniformCalls = 0;
    int    drawCalls            = 0;
    int    drawIndexedCalls     = 0;

    int   lastUseGPUSkin     = -1;
    int   useGPUSkinWrites   = 0;
    int   bodyOriginWrites   = 0;
    int   skinOriginWrites   = 0;
    int   skinScaleWrites    = 0;
    int   mvpWrites          = 0;
    float lastBodyOrigin[3]{};
    float lastSkinOrigin[3]{};
    float lastSkinScale      = 0.0f;
    float lastRestScale      = 0.0f;
    float lastRotationScale  = 0.0f;
    float lastSx             = 0.0f;
    float lastSy             = 0.0f;
    float lastShadowAlpha    = 0.0f;

    // Blend and polygon offset tracking mirroring ZzzOpenglUtil.cpp.
    int    alphaBlendType         = 0;
    int    irBlendFlushes         = 0;
    int    glEnableBlendCalls     = 0;
    int    glDisableBlendCalls    = 0;
    int    glBlendFuncCalls       = 0;
    int    rawBlendCallsOutside   = 0;
    bool   inBlendHelper          = false;
    bool   blendEnabled           = false;
    GLenum blendSrc               = 0;
    GLenum blendDst               = 0;
    bool   polygonOffsetEnabled   = false;
    int    polygonOffsetEnables   = 0;
    int    polygonOffsetDisables  = 0;

    void ResetCounters()
    {
        uniformWriteCalls    = 0;
        profilerUniformCalls = 0;
        drawCalls            = 0;
        drawIndexedCalls     = 0;
        useGPUSkinWrites     = 0;
        bodyOriginWrites     = 0;
        skinOriginWrites     = 0;
        skinScaleWrites      = 0;
        mvpWrites            = 0;
        irBlendFlushes       = 0;
        glEnableBlendCalls   = 0;
        glDisableBlendCalls  = 0;
        glBlendFuncCalls     = 0;
        rawBlendCallsOutside = 0;
        polygonOffsetEnables = 0;
        polygonOffsetDisables = 0;
    }
};

MockGLState g_GL;

GLuint MockCreateShader(GLenum) { return g_GL.nextHandle++; }
void   MockShaderSource(GLuint, GLsizei, const GLchar* const*, const GLint*) {}
void   MockCompileShader(GLuint) {}
void   MockGetShaderiv(GLuint, GLenum, GLint* params) { *params = 1; }
GLuint MockCreateProgram(void) { return g_GL.nextHandle++; }
void   MockAttachShader(GLuint, GLuint) {}
void   MockLinkProgram(GLuint) {}
void   MockGetProgramiv(GLuint, GLenum, GLint* params) { *params = 1; }
void   MockDeleteShader(GLuint) {}
void   MockDeleteProgram(GLuint) {}

GLint MockGetUniformLocation(GLuint, const GLchar* name)
{
    const std::string_view key(name);
    if (key == "u_BodyOrigin") return kLocBodyOrigin;
    if (key == "u_Sx") return kLocSx;
    if (key == "u_Sy") return kLocSy;
    if (key == "u_ShadowAlpha") return kLocShadowAlpha;
    if (key == "u_MVP") return kLocMVP;
    if (key == "u_UseGPUSkin") return kLocUseGPUSkin;
    if (key == "u_SkinOrigin") return kLocSkinOrigin;
    if (key == "u_SkinScale") return kLocSkinScale;
    if (key == "u_RestScale") return kLocRestScale;
    if (key == "u_RotationScale") return kLocRotationScale;
    return -1;
}

GLuint MockGetUniformBlockIndex(GLuint, const GLchar*) { return 0; }
void   MockUniformBlockBinding(GLuint, GLuint, GLuint) {}

void MockUniform1i(GLint location, GLint value)
{
    ++g_GL.uniformWriteCalls;
    if (location == kLocUseGPUSkin)
    {
        ++g_GL.useGPUSkinWrites;
        g_GL.lastUseGPUSkin = value;
    }
}

void MockUniform1f(GLint location, GLfloat value)
{
    ++g_GL.uniformWriteCalls;
    if (location == kLocSx) g_GL.lastSx = value;
    else if (location == kLocSy) g_GL.lastSy = value;
    else if (location == kLocShadowAlpha) g_GL.lastShadowAlpha = value;
    else if (location == kLocSkinScale)
    {
        ++g_GL.skinScaleWrites;
        g_GL.lastSkinScale = value;
    }
    else if (location == kLocRestScale) g_GL.lastRestScale = value;
    else if (location == kLocRotationScale) g_GL.lastRotationScale = value;
}

void MockUniform3fv(GLint location, GLsizei, const GLfloat* value)
{
    ++g_GL.uniformWriteCalls;
    if (location == kLocBodyOrigin)
    {
        ++g_GL.bodyOriginWrites;
        std::memcpy(g_GL.lastBodyOrigin, value, sizeof(float) * 3);
    }
    else if (location == kLocSkinOrigin)
    {
        ++g_GL.skinOriginWrites;
        std::memcpy(g_GL.lastSkinOrigin, value, sizeof(float) * 3);
    }
}

void MockUniformMatrix4fv(GLint location, GLsizei, GLboolean, const GLfloat*)
{
    ++g_GL.uniformWriteCalls;
    if (location == kLocMVP)
        ++g_GL.mvpWrites;
}

void MockGenVertexArrays(GLsizei n, GLuint* arrays)
{
    for (GLsizei i = 0; i < n; ++i)
        arrays[i] = g_GL.nextHandle++;
}
void MockDeleteVertexArrays(GLsizei, const GLuint*) {}
void MockVertexAttribPointer(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*) {}
void MockEnableVertexAttribArray(GLuint) {}
void MockGenBuffers(GLsizei n, GLuint* buffers)
{
    for (GLsizei i = 0; i < n; ++i)
        buffers[i] = g_GL.nextHandle++;
}
void MockBindBuffer(GLenum, GLuint) {}
void MockBufferData(GLenum, GLsizeiptr, const void*, GLenum) {}
void MockBufferSubData(GLenum, GLintptr, GLsizeiptr, const void*) {}
void MockDeleteBuffers(GLsizei, const GLuint*) {}

bool Check(bool condition, const char* message)
{
    if (!condition)
        std::fprintf(stderr, "PlanarShadowShaderContract FAIL: %s\n", message);
    return condition;
}

std::array<float, 16> IdentityMVP()
{
    return {1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f};
}
}  // namespace

void glEnable(GLenum cap)
{
    if (cap == GL_BLEND)
    {
        ++g_GL.glEnableBlendCalls;
        if (!g_GL.inBlendHelper)
            ++g_GL.rawBlendCallsOutside;
        g_GL.blendEnabled = true;
    }
    else if (cap == GL_POLYGON_OFFSET_FILL)
    {
        ++g_GL.polygonOffsetEnables;
        g_GL.polygonOffsetEnabled = true;
    }
}

void glDisable(GLenum cap)
{
    if (cap == GL_BLEND)
    {
        ++g_GL.glDisableBlendCalls;
        if (!g_GL.inBlendHelper)
            ++g_GL.rawBlendCallsOutside;
        g_GL.blendEnabled = false;
    }
    else if (cap == GL_POLYGON_OFFSET_FILL)
    {
        ++g_GL.polygonOffsetDisables;
        g_GL.polygonOffsetEnabled = false;
    }
}

void glBlendFunc(GLenum sfactor, GLenum dfactor)
{
    ++g_GL.glBlendFuncCalls;
    if (!g_GL.inBlendHelper)
        ++g_GL.rawBlendCallsOutside;
    g_GL.blendSrc = sfactor;
    g_GL.blendDst = dfactor;
}

void glPolygonOffset(GLfloat, GLfloat) {}

void BindProgram(GLuint) {}
void BindVAO(GLuint) {}
void InvalidateProgramCache() {}
void InvalidateVAOCache() {}

void RHI::Draw(Topology, int, int) { ++g_GL.drawCalls; }
void RHI::DrawIndexed(Topology, unsigned, unsigned) { ++g_GL.drawIndexedCalls; }

void FrameProfiler::CountGLCall(Counter counter)
{
    if (counter == Counter::UniformWrites)
        ++g_GL.profilerUniformCalls;
}
void FrameProfiler::TagBufferOrphan() {}

// Mirrors ZzzOpenglUtil.cpp's AlphaBlendType state machine.
void EnableStandardAlphaBlend()
{
    if (g_GL.alphaBlendType == 2)
        return;
    g_GL.inBlendHelper = true;
    ++g_GL.irBlendFlushes;
    g_GL.alphaBlendType = 2;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    g_GL.inBlendHelper = false;
}

void DisableAlphaBlend()
{
    if (g_GL.alphaBlendType != 0)
    {
        g_GL.inBlendHelper = true;
        ++g_GL.irBlendFlushes;
        g_GL.alphaBlendType = 0;
        glDisable(GL_BLEND);
        g_GL.inBlendHelper = false;
    }
}

void EnableAlphaTest(bool)
{
    EnableStandardAlphaBlend();
}

void* MuGL::GetProcAddress(const char* name)
{
    const std::string_view key(name);
    if (key == "glCreateShader") return reinterpret_cast<void*>(&MockCreateShader);
    if (key == "glShaderSource") return reinterpret_cast<void*>(&MockShaderSource);
    if (key == "glCompileShader") return reinterpret_cast<void*>(&MockCompileShader);
    if (key == "glGetShaderiv") return reinterpret_cast<void*>(&MockGetShaderiv);
    if (key == "glCreateProgram") return reinterpret_cast<void*>(&MockCreateProgram);
    if (key == "glAttachShader") return reinterpret_cast<void*>(&MockAttachShader);
    if (key == "glLinkProgram") return reinterpret_cast<void*>(&MockLinkProgram);
    if (key == "glGetProgramiv") return reinterpret_cast<void*>(&MockGetProgramiv);
    if (key == "glDeleteShader") return reinterpret_cast<void*>(&MockDeleteShader);
    if (key == "glDeleteProgram") return reinterpret_cast<void*>(&MockDeleteProgram);
    if (key == "glGetUniformLocation") return reinterpret_cast<void*>(&MockGetUniformLocation);
    if (key == "glUniform1i") return reinterpret_cast<void*>(&MockUniform1i);
    if (key == "glUniform1f") return reinterpret_cast<void*>(&MockUniform1f);
    if (key == "glUniform3fv") return reinterpret_cast<void*>(&MockUniform3fv);
    if (key == "glUniformMatrix4fv") return reinterpret_cast<void*>(&MockUniformMatrix4fv);
    if (key == "glGenVertexArrays") return reinterpret_cast<void*>(&MockGenVertexArrays);
    if (key == "glDeleteVertexArrays") return reinterpret_cast<void*>(&MockDeleteVertexArrays);
    if (key == "glVertexAttribPointer") return reinterpret_cast<void*>(&MockVertexAttribPointer);
    if (key == "glEnableVertexAttribArray") return reinterpret_cast<void*>(&MockEnableVertexAttribArray);
    if (key == "glGenBuffers") return reinterpret_cast<void*>(&MockGenBuffers);
    if (key == "glBindBuffer") return reinterpret_cast<void*>(&MockBindBuffer);
    if (key == "glBufferData") return reinterpret_cast<void*>(&MockBufferData);
    if (key == "glBufferSubData") return reinterpret_cast<void*>(&MockBufferSubData);
    if (key == "glDeleteBuffers") return reinterpret_cast<void*>(&MockDeleteBuffers);
    return nullptr;
}

void* MuGL::GetNativeProcAddress(const char* name)
{
    const std::string_view key(name);
    if (key == "glGetUniformBlockIndex") return reinterpret_cast<void*>(&MockGetUniformBlockIndex);
    if (key == "glUniformBlockBinding") return reinterpret_cast<void*>(&MockUniformBlockBinding);
    return GetProcAddress(name);
}

namespace
{
bool TestZeroNegativeAndNaNFirstUpload()
{
    auto& shader = CPlanarShadowShader::Instance();
    shader.Shutdown();
    if (!Check(shader.Init(), "Init failed in TestZeroNegativeAndNaNFirstUpload"))
        return false;

    g_GL.ResetCounters();
    const float zeroOrigin[3] = {0.f, 0.f, 0.f};
    const float mvp[16]{};  // all zeros
    const float nanVal = std::numeric_limits<float>::quiet_NaN();

    if (!Check(shader.Begin(zeroOrigin, mvp, 0.0f, -1.0f, nanVal), "Begin failed"))
        return false;
    // All 5 Begin uniforms must upload on first call despite zero/negative/NaN; u_UseGPUSkin deferred.
    if (!Check(g_GL.uniformWriteCalls == 5 && g_GL.profilerUniformCalls == 5 && g_GL.useGPUSkinWrites == 0,
               "First Begin must upload 5 uniforms and defer u_UseGPUSkin"))
        return false;
    shader.End();

    // Repeat identical call: only NaN alpha must re-upload (NaN != NaN).
    g_GL.ResetCounters();
    if (!Check(shader.Begin(zeroOrigin, mvp, 0.0f, -1.0f, nanVal), "Second Begin failed"))
        return false;
    if (!Check(g_GL.uniformWriteCalls == 1 && std::isnan(g_GL.lastShadowAlpha),
               "Second Begin with identical zeros/negatives and NaN alpha should upload only NaN alpha"))
        return false;
    shader.End();
    return true;
}

bool TestMixedDrawAndDrawGPUSkinnedInOneBeginEnd()
{
    auto& shader = CPlanarShadowShader::Instance();
    shader.Shutdown();
    if (!Check(shader.Init(), "Init failed in TestMixedDrawAndDrawGPUSkinnedInOneBeginEnd"))
        return false;

    g_GL.ResetCounters();
    const auto  mvp = IdentityMVP();
    const float origin[3] = {100.f, 200.f, 10.f};
    const float skinOrigin[3] = {10.f, 20.f, 30.f};
    const float cpuVerts[9] = {0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f, 0.f};

    if (!Check(shader.Begin(origin, mvp.data(), 2000.f, 4000.f, 0.45f), "Begin failed"))
        return false;
    if (!Check(g_GL.uniformWriteCalls == 5 && g_GL.useGPUSkinWrites == 0,
               "Begin must not eagerly write u_UseGPUSkin"))
        return false;

    // 1) GPU-skinned draw: uploads u_UseGPUSkin=1 + 4 skin uniforms (5 writes).
    shader.DrawGPUSkinned(42, 0, 36, skinOrigin, 1.0f, 1.0f, 1.0f);
    if (!Check(g_GL.uniformWriteCalls == 10 && g_GL.useGPUSkinWrites == 1 && g_GL.lastUseGPUSkin == 1,
               "First DrawGPUSkinned must upload u_UseGPUSkin=1 and 4 skin uniforms"))
        return false;

    // 2) Second GPU-skinned draw with identical params: 0 uniform writes.
    shader.DrawGPUSkinned(42, 36, 36, skinOrigin, 1.0f, 1.0f, 1.0f);
    if (!Check(g_GL.uniformWriteCalls == 10, "Unchanged DrawGPUSkinned must skip all uniform writes"))
        return false;

    // 3) Mixed CPU Draw in same Begin/End: switches u_UseGPUSkin -> 0 (1 write).
    shader.Draw(cpuVerts, 3);
    if (!Check(g_GL.uniformWriteCalls == 11 && g_GL.useGPUSkinWrites == 2 && g_GL.lastUseGPUSkin == 0,
               "Mixed Draw after DrawGPUSkinned must switch u_UseGPUSkin to 0"))
        return false;

    // 4) Second CPU Draw in same Begin/End: 0 uniform writes.
    shader.Draw(cpuVerts, 3);
    if (!Check(g_GL.uniformWriteCalls == 11, "Repeated Draw must skip u_UseGPUSkin write"))
        return false;

    // 5) Back to DrawGPUSkinned with unchanged skin params: only u_UseGPUSkin=1 writes (1 write).
    shader.DrawGPUSkinned(42, 72, 36, skinOrigin, 1.0f, 1.0f, 1.0f);
    if (!Check(g_GL.uniformWriteCalls == 12 && g_GL.useGPUSkinWrites == 3 && g_GL.lastUseGPUSkin == 1,
               "Returning to DrawGPUSkinned with same skin params must only flip u_UseGPUSkin to 1"))
        return false;

    // 6) DrawGPUSkinned with changed skinScale only: 1 write.
    shader.DrawGPUSkinned(42, 108, 36, skinOrigin, 1.25f, 1.0f, 1.0f);
    if (!Check(g_GL.uniformWriteCalls == 13 && g_GL.skinScaleWrites == 2 && g_GL.lastSkinScale == 1.25f,
               "Changed skinScale must upload only u_SkinScale"))
        return false;

    shader.End();
    return Check(g_GL.uniformWriteCalls == g_GL.profilerUniformCalls,
                 "FrameProfiler uniform count must match actual GL uniform writes");
}

bool TestShutdownInvalidatesCache()
{
    auto& shader = CPlanarShadowShader::Instance();
    shader.Shutdown();
    if (!Check(shader.Init(), "Init #1 failed"))
        return false;

    const auto  mvp = IdentityMVP();
    const float origin[3] = {5.f, 6.f, 7.f};
    shader.Begin(origin, mvp.data(), 2000.f, 4000.f, 0.45f);
    shader.DrawGPUSkinned(7, 0, 12, nullptr, 1.0f, 1.0f, 1.0f);
    shader.End();

    // Shutdown and re-Init with identical inputs must re-upload all 10 uniforms.
    shader.Shutdown();
    if (!Check(!shader.IsSupported(), "IsSupported must be false after Shutdown"))
        return false;
    if (!Check(shader.Init(), "Init #2 after Shutdown failed"))
        return false;

    g_GL.ResetCounters();
    shader.Begin(origin, mvp.data(), 2000.f, 4000.f, 0.45f);
    shader.DrawGPUSkinned(7, 0, 12, nullptr, 1.0f, 1.0f, 1.0f);
    shader.End();

    return Check(g_GL.uniformWriteCalls == 10 && g_GL.profilerUniformCalls == 10,
                 "All 10 uniforms must re-upload after Shutdown + Init");
}

bool TestAlphaBlendTypeParityAndPolygonOffset()
{
    auto& shader = CPlanarShadowShader::Instance();
    shader.Shutdown();
    if (!Check(shader.Init(), "Init failed in TestAlphaBlendTypeParityAndPolygonOffset"))
        return false;

    const auto  mvp = IdentityMVP();
    const float origin[3] = {1.f, 2.f, 3.f};

    // Start from opaque state (AlphaBlendType == 0).
    g_GL.alphaBlendType = 0;
    g_GL.blendEnabled   = false;
    g_GL.blendSrc       = 0;
    g_GL.blendDst       = 0;
    g_GL.ResetCounters();

    if (!Check(shader.Begin(origin, mvp.data()), "Begin from opaque failed"))
        return false;
    if (!Check(g_GL.rawBlendCallsOutside == 0, "BeginGL must not call raw glEnable(GL_BLEND)/glBlendFunc"))
        return false;
    if (!Check(g_GL.alphaBlendType == 2 && g_GL.irBlendFlushes == 1 && g_GL.blendEnabled &&
                   g_GL.blendSrc == GL_SRC_ALPHA && g_GL.blendDst == GL_ONE_MINUS_SRC_ALPHA,
               "Begin from opaque must flush IR and switch AlphaBlendType to 2"))
        return false;
    if (!Check(g_GL.polygonOffsetEnabled && g_GL.polygonOffsetEnables == 1,
               "Begin must enable GL_POLYGON_OFFSET_FILL"))
        return false;

    shader.End();
    if (!Check(!g_GL.polygonOffsetEnabled && g_GL.polygonOffsetDisables == 1,
               "End must disable GL_POLYGON_OFFSET_FILL"))
        return false;

    // DisableAlphaBlend after Begin/End must see AlphaBlendType == 2 and actually disable GL_BLEND.
    DisableAlphaBlend();
    if (!Check(g_GL.alphaBlendType == 0 && !g_GL.blendEnabled && g_GL.glDisableBlendCalls == 1 &&
                   g_GL.irBlendFlushes == 2,
               "DisableAlphaBlend must disable GL_BLEND after planar shadow pass"))
        return false;

    // Begin again from opaque -> AlphaBlendType == 2 -> EnableAlphaTest must be a blend no-op.
    g_GL.ResetCounters();
    shader.Begin(origin, mvp.data());
    shader.End();
    EnableAlphaTest(false);
    if (!Check(g_GL.alphaBlendType == 2 && g_GL.irBlendFlushes == 1 && g_GL.glBlendFuncCalls == 1,
               "EnableAlphaTest after Begin/End must not emit redundant blend transition"))
        return false;

    // Calling Begin while already in AlphaBlendType == 2 must emit 0 blend transitions.
    g_GL.ResetCounters();
    shader.Begin(origin, mvp.data());
    shader.End();
    return Check(g_GL.irBlendFlushes == 0 && g_GL.glEnableBlendCalls == 0 && g_GL.glBlendFuncCalls == 0 &&
                     g_GL.polygonOffsetEnables == 1 && g_GL.polygonOffsetDisables == 1 &&
                     !g_GL.polygonOffsetEnabled,
                 "Begin with AlphaBlendType already 2 must skip blend calls and keep polygon offset balanced");
}

bool Test160EntityUniformWriteTargets()
{
    auto& shader = CPlanarShadowShader::Instance();
    const auto mvp = IdentityMVP();

    // Case 1: 160 GPU-skinned entities with constant scale -> 10 + 159 = 169 uniform writes.
    shader.Shutdown();
    if (!Check(shader.Init(), "Init failed for 160-entity constant-scale test"))
        return false;
    g_GL.ResetCounters();
    for (int i = 0; i < 160; ++i)
    {
        const float origin[3] = {static_cast<float>(i) * 10.f, 50.f, 0.f};
        shader.Begin(origin, mvp.data(), 2000.f, 4000.f, 0.45f);
        shader.DrawGPUSkinned(100 + static_cast<GLuint>(i), 0, 120, nullptr, 1.0f, 1.0f, 1.0f);
        shader.End();
    }
    if (!Check(g_GL.uniformWriteCalls == 169 && g_GL.profilerUniformCalls == 169,
               "160-entity constant-scale shadow pass must emit exactly 169 uniform writes"))
        return false;

    // Case 2: 160 GPU-skinned entities with varying scale -> 10 + 159 * 2 = 328 uniform writes.
    shader.Shutdown();
    if (!Check(shader.Init(), "Init failed for 160-entity varying-scale test"))
        return false;
    g_GL.ResetCounters();
    for (int i = 0; i < 160; ++i)
    {
        const float origin[3] = {static_cast<float>(i) * 10.f, 50.f, 0.f};
        const float skinScale = 1.0f + static_cast<float>(i) * 0.01f;
        shader.Begin(origin, mvp.data(), 2000.f, 4000.f, 0.45f);
        shader.DrawGPUSkinned(100 + static_cast<GLuint>(i), 0, 120, nullptr, skinScale, 1.0f, 1.0f);
        shader.End();
    }
    return Check(g_GL.uniformWriteCalls == 328 && g_GL.profilerUniformCalls == 328,
                 "160-entity varying-scale shadow pass must emit exactly 328 uniform writes");
}
}  // namespace

int main()
{
    if (!TestZeroNegativeAndNaNFirstUpload()) return 1;
    if (!TestMixedDrawAndDrawGPUSkinnedInOneBeginEnd()) return 1;
    if (!TestShutdownInvalidatesCache()) return 1;
    if (!TestAlphaBlendTypeParityAndPolygonOffset()) return 1;
    if (!Test160EntityUniformWriteTargets()) return 1;

    std::printf("PlanarShadowShaderContract: PASS (all 5 contract suites verified)\n");
    return 0;
}
