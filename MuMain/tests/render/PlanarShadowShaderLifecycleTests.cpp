// Synthetic C++20 lifecycle regression tests for CPlanarShadowShader.
// Exercises the production PlanarShadowShader.cpp against a fake GL boundary.
#include "doctest.h"
#include "Render/Core/BindState.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/PlanarShadowShader.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <vector>

#ifndef APIENTRY
#define APIENTRY
#endif

namespace
{
struct FakeGLState
{
    int procLookupCalls         = 0;
    int shadersCreated          = 0;
    int shadersDeleted          = 0;
    int compileCalls            = 0;
    int programsCreated         = 0;
    int programsDeleted         = 0;
    int linkCalls               = 0;
    int vaosCreated             = 0;
    int vaosDeleted             = 0;
    int vbosCreated             = 0;
    int vbosDeleted             = 0;
    int bindProgramCalls        = 0;
    int programCacheInvalidated = 0;
    int vaoCacheInvalidated     = 0;
    int glStateCalls            = 0;
    int drawCalls               = 0;
    int drawIndexedCalls        = 0;

    GLuint lastBoundProgram = 0;
    GLenum lastShaderStage  = 0;

    const char* missingProcName     = nullptr;
    bool        failVertexCompile   = false;
    bool        failFragmentCompile = false;
    bool        failProgramLink     = false;
    int         uniformLocationBase = 100;

    std::vector<GLint> uniformWriteLocations;

    void ResetCounters()
    {
        procLookupCalls         = 0;
        shadersCreated          = 0;
        shadersDeleted          = 0;
        compileCalls            = 0;
        programsCreated         = 0;
        programsDeleted         = 0;
        linkCalls               = 0;
        vaosCreated             = 0;
        vaosDeleted             = 0;
        vbosCreated             = 0;
        vbosDeleted             = 0;
        bindProgramCalls        = 0;
        programCacheInvalidated = 0;
        vaoCacheInvalidated     = 0;
        glStateCalls            = 0;
        drawCalls               = 0;
        drawIndexedCalls        = 0;
        lastBoundProgram        = 0;
        lastShaderStage         = 0;
        uniformWriteLocations.clear();
    }

    void ResetAll()
    {
        ResetCounters();
        missingProcName     = nullptr;
        failVertexCompile   = false;
        failFragmentCompile = false;
        failProgramLink     = false;
        uniformLocationBase = 100;
    }
};

FakeGLState& State()
{
    static FakeGLState s_state;
    return s_state;
}

GLuint APIENTRY FakeCreateShader(GLenum stage)
{
    auto& s           = State();
    s.lastShaderStage = stage;
    return static_cast<GLuint>(++s.shadersCreated);
}

void APIENTRY FakeShaderSource(GLuint, GLsizei, const GLchar* const*, const GLint*) {}

void APIENTRY FakeCompileShader(GLuint)
{
    ++State().compileCalls;
}

void APIENTRY FakeGetShaderiv(GLuint, GLenum pname, GLint* params)
{
    const auto& s = State();
    if (pname != GL_COMPILE_STATUS)
    {
        *params = 1;
        return;
    }
    const bool failed = (s.lastShaderStage == GL_VERTEX_SHADER && s.failVertexCompile) ||
                        (s.lastShaderStage == GL_FRAGMENT_SHADER && s.failFragmentCompile);
    *params = failed ? 0 : 1;
}

GLuint APIENTRY FakeCreateProgram()
{
    return static_cast<GLuint>(++State().programsCreated);
}

void APIENTRY FakeAttachShader(GLuint, GLuint) {}

void APIENTRY FakeLinkProgram(GLuint)
{
    ++State().linkCalls;
}

void APIENTRY FakeGetProgramiv(GLuint, GLenum pname, GLint* params)
{
    if (pname == GL_LINK_STATUS)
    {
        *params = State().failProgramLink ? 0 : 1;
        return;
    }
    *params = 1;
}

void APIENTRY FakeDeleteShader(GLuint)
{
    ++State().shadersDeleted;
}

void APIENTRY FakeDeleteProgram(GLuint)
{
    ++State().programsDeleted;
}

GLint APIENTRY FakeGetUniformLocation(GLuint, const GLchar* name)
{
    static constexpr std::array<const char*, 10> kUniformNames = {
        "u_BodyOrigin", "u_Sx",           "u_Sy",       "u_ShadowAlpha", "u_MVP",
        "u_UseGPUSkin", "u_SkinOrigin",   "u_SkinScale", "u_RestScale",  "u_RotationScale",
    };
    for (size_t i = 0; i < kUniformNames.size(); ++i)
    {
        if (std::strcmp(name, kUniformNames[i]) == 0)
            return State().uniformLocationBase + static_cast<GLint>(i);
    }
    return -1;
}

GLuint APIENTRY FakeGetUniformBlockIndex(GLuint, const GLchar*)
{
    return 0;
}

void APIENTRY FakeUniformBlockBinding(GLuint, GLuint, GLuint) {}

void APIENTRY FakeUniform1i(GLint location, GLint)
{
    State().uniformWriteLocations.push_back(location);
}

void APIENTRY FakeUniform1f(GLint location, GLfloat)
{
    State().uniformWriteLocations.push_back(location);
}

void APIENTRY FakeUniform3fv(GLint location, GLsizei, const GLfloat*)
{
    State().uniformWriteLocations.push_back(location);
}

void APIENTRY FakeUniformMatrix4fv(GLint location, GLsizei, GLboolean, const GLfloat*)
{
    State().uniformWriteLocations.push_back(location);
}

void APIENTRY FakeGenVertexArrays(GLsizei n, GLuint* arrays)
{
    auto& s = State();
    for (GLsizei i = 0; i < n; ++i)
        arrays[i] = static_cast<GLuint>(++s.vaosCreated);
}

void APIENTRY FakeDeleteVertexArrays(GLsizei n, const GLuint*)
{
    State().vaosDeleted += static_cast<int>(n);
}

void APIENTRY FakeVertexAttribPointer(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*) {}
void APIENTRY FakeEnableVertexAttribArray(GLuint) {}

void APIENTRY FakeGenBuffers(GLsizei n, GLuint* buffers)
{
    auto& s = State();
    for (GLsizei i = 0; i < n; ++i)
        buffers[i] = static_cast<GLuint>(++s.vbosCreated);
}

void APIENTRY FakeBindBuffer(GLenum, GLuint) {}
void APIENTRY FakeBufferData(GLenum, GLsizeiptr, const void*, GLenum) {}
void APIENTRY FakeBufferSubData(GLenum, GLintptr, GLsizeiptr, const void*) {}

void APIENTRY FakeDeleteBuffers(GLsizei n, const GLuint*)
{
    State().vbosDeleted += static_cast<int>(n);
}

struct ScopedShaderCleanup
{
    ScopedShaderCleanup()
    {
        CPlanarShadowShader::Instance().Shutdown();
        State().ResetAll();
    }
    ~ScopedShaderCleanup()
    {
        CPlanarShadowShader::Instance().Shutdown();
        State().ResetAll();
    }
};
}  // namespace

void glEnable(GLenum)
{
    ++State().glStateCalls;
}

void glDisable(GLenum)
{
    ++State().glStateCalls;
}

void glBlendFunc(GLenum, GLenum)
{
    ++State().glStateCalls;
}

void glPolygonOffset(GLfloat, GLfloat)
{
    ++State().glStateCalls;
}

void BindVAO(GLuint) {}

void InvalidateVAOCache()
{
    ++State().vaoCacheInvalidated;
}

void BindProgram(GLuint program)
{
    auto& s            = State();
    ++s.bindProgramCalls;
    s.lastBoundProgram = program;
}

void InvalidateProgramCache()
{
    ++State().programCacheInvalidated;
}

namespace RHI
{
void Draw(Topology, int, int)
{
    ++State().drawCalls;
}

void DrawIndexed(Topology, unsigned, unsigned)
{
    ++State().drawIndexedCalls;
}
}  // namespace RHI

SDL_FunctionPointer SDL_GL_GetProcAddress(const char* name)
{
    auto& s = State();
    ++s.procLookupCalls;
    if (s.missingProcName != nullptr && std::strcmp(name, s.missingProcName) == 0)
        return nullptr;

#define ENTRY(glName, fn)                                                      \
    if (std::strcmp(name, glName) == 0)                                        \
        return reinterpret_cast<SDL_FunctionPointer>(fn)
    ENTRY("glCreateShader", FakeCreateShader);
    ENTRY("glShaderSource", FakeShaderSource);
    ENTRY("glCompileShader", FakeCompileShader);
    ENTRY("glGetShaderiv", FakeGetShaderiv);
    ENTRY("glCreateProgram", FakeCreateProgram);
    ENTRY("glAttachShader", FakeAttachShader);
    ENTRY("glLinkProgram", FakeLinkProgram);
    ENTRY("glGetProgramiv", FakeGetProgramiv);
    ENTRY("glDeleteShader", FakeDeleteShader);
    ENTRY("glDeleteProgram", FakeDeleteProgram);
    ENTRY("glGetUniformLocation", FakeGetUniformLocation);
    ENTRY("glGetUniformBlockIndex", FakeGetUniformBlockIndex);
    ENTRY("glUniformBlockBinding", FakeUniformBlockBinding);
    ENTRY("glUniform1i", FakeUniform1i);
    ENTRY("glUniform1f", FakeUniform1f);
    ENTRY("glUniform3fv", FakeUniform3fv);
    ENTRY("glUniformMatrix4fv", FakeUniformMatrix4fv);
    ENTRY("glGenVertexArrays", FakeGenVertexArrays);
    ENTRY("glDeleteVertexArrays", FakeDeleteVertexArrays);
    ENTRY("glVertexAttribPointer", FakeVertexAttribPointer);
    ENTRY("glEnableVertexAttribArray", FakeEnableVertexAttribArray);
    ENTRY("glGenBuffers", FakeGenBuffers);
    ENTRY("glBindBuffer", FakeBindBuffer);
    ENTRY("glBufferData", FakeBufferData);
    ENTRY("glBufferSubData", FakeBufferSubData);
    ENTRY("glDeleteBuffers", FakeDeleteBuffers);
#undef ENTRY
    return nullptr;
}

TEST_CASE("Shutdown before Init is a safe no-op and allows subsequent Init")
{
    ScopedShaderCleanup guard;
    auto&               shader = CPlanarShadowShader::Instance();
    auto&               gl     = State();

    shader.Shutdown();
    shader.Shutdown();

    CHECK_FALSE(shader.IsSupported());
    CHECK_FALSE(shader.IsActive());
    CHECK(gl.programsDeleted == 0);
    CHECK(gl.shadersDeleted == 0);
    CHECK(gl.vaosDeleted == 0);
    CHECK(gl.vbosDeleted == 0);

    CHECK(shader.Init());
    CHECK(shader.IsSupported());
    CHECK(gl.programsCreated == 1);
    CHECK(gl.shadersCreated == 2);
    CHECK(gl.vaosCreated == 1);
    CHECK(gl.vbosCreated == 1);
}

TEST_CASE("Init -> Shutdown -> Init recompiles shaders, recreates buffers, and resets uniform locations")
{
    ScopedShaderCleanup guard;
    auto&               shader = CPlanarShadowShader::Instance();
    auto&               gl     = State();

    const float origin[3] = {10.0f, 20.0f, 30.0f};
    const float mvp[16]   = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                             0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};

    gl.uniformLocationBase = 100;
    REQUIRE(shader.Init());
    CHECK(shader.IsSupported());

    // Enter an active GPU-skinned pass and shut down directly to simulate an abrupt context reset.
    REQUIRE(shader.Begin(origin, mvp));
    CHECK(shader.IsActive());
    shader.DrawGPUSkinned(77u, 0u, 36u, origin, 1.0f, 1.0f, 1.0f);
    CHECK(gl.drawIndexedCalls == 1);

    shader.Shutdown();
    CHECK_FALSE(shader.IsSupported());
    CHECK_FALSE(shader.IsActive());
    CHECK(gl.programsDeleted == 1);
    CHECK(gl.shadersDeleted == 2);
    CHECK(gl.vaosDeleted == 1);
    CHECK(gl.vbosDeleted == 1);
    CHECK(gl.programCacheInvalidated == 1);
    CHECK(gl.vaoCacheInvalidated == 1);

    // Begin/End/Draw/DrawGPUSkinned after Shutdown and before the next Init must not touch GL state.
    const int prevBindCalls        = gl.bindProgramCalls;
    const int prevGLStateCalls     = gl.glStateCalls;
    const int prevDrawCalls        = gl.drawCalls;
    const int prevDrawIndexedCalls = gl.drawIndexedCalls;
    gl.uniformWriteLocations.clear();

    CHECK_FALSE(shader.Begin(origin, mvp));
    shader.Draw(origin, 3);
    shader.DrawGPUSkinned(77u, 0u, 36u, origin, 1.0f, 1.0f, 1.0f);
    shader.End();

    CHECK(gl.bindProgramCalls == prevBindCalls);
    CHECK(gl.glStateCalls == prevGLStateCalls);
    CHECK(gl.drawCalls == prevDrawCalls);
    CHECK(gl.drawIndexedCalls == prevDrawIndexedCalls);
    CHECK(gl.uniformWriteLocations.empty());

    // Second Init after Shutdown must recompile shaders and recreate buffers with new locations.
    gl.uniformLocationBase = 200;
    REQUIRE(shader.Init());
    CHECK(shader.IsSupported());
    CHECK(gl.programsCreated == 2);
    CHECK(gl.shadersCreated == 4);
    CHECK(gl.compileCalls == 4);
    CHECK(gl.vaosCreated == 2);
    CHECK(gl.vbosCreated == 2);

    REQUIRE(shader.Begin(origin, mvp));
    CHECK(gl.lastBoundProgram == 2u);
    shader.DrawGPUSkinned(88u, 0u, 18u, origin, 1.0f, 1.0f, 1.0f);
    CHECK(gl.drawIndexedCalls == prevDrawIndexedCalls + 1);

    // 6 uniforms from BeginGL + 5 pose uniforms from DrawGPUSkinned (proving m_bIndexedPoseActive reset).
    REQUIRE(gl.uniformWriteLocations.size() == 11);
    for (GLint loc : gl.uniformWriteLocations)
    {
        CHECK(loc >= 200);
        CHECK(loc < 210);
    }

    shader.End();
    CHECK_FALSE(shader.IsActive());
}

TEST_CASE("Repeated Shutdown calls are idempotent and do not double-delete GL resources")
{
    ScopedShaderCleanup guard;
    auto&               shader = CPlanarShadowShader::Instance();
    auto&               gl     = State();

    REQUIRE(shader.Init());
    shader.Shutdown();

    const int programsDeleted     = gl.programsDeleted;
    const int shadersDeleted      = gl.shadersDeleted;
    const int vaosDeleted         = gl.vaosDeleted;
    const int vbosDeleted         = gl.vbosDeleted;
    const int programInvalidated  = gl.programCacheInvalidated;
    const int vaoInvalidated      = gl.vaoCacheInvalidated;

    shader.Shutdown();
    shader.Shutdown();

    CHECK(gl.programsDeleted == programsDeleted);
    CHECK(gl.shadersDeleted == shadersDeleted);
    CHECK(gl.vaosDeleted == vaosDeleted);
    CHECK(gl.vbosDeleted == vbosDeleted);
    CHECK(gl.programCacheInvalidated == programInvalidated);
    CHECK(gl.vaoCacheInvalidated == vaoInvalidated);
}

TEST_CASE("Failed Init caches unsupported state until an explicit Shutdown")
{
    ScopedShaderCleanup guard;
    auto&               shader = CPlanarShadowShader::Instance();
    auto&               gl     = State();

    SUBCASE("Missing GL entry point")
    {
        gl.missingProcName = "glCreateShader";
        CHECK_FALSE(shader.Init());
        CHECK_FALSE(shader.IsSupported());

        const int lookupsAfterFirst = gl.procLookupCalls;
        CHECK_FALSE(shader.Init());
        CHECK_FALSE(shader.Init());
        CHECK(gl.procLookupCalls == lookupsAfterFirst);
        CHECK(gl.compileCalls == 0);

        shader.Shutdown();
        gl.missingProcName = nullptr;
        CHECK(shader.Init());
        CHECK(shader.IsSupported());
    }

    SUBCASE("Vertex shader compile failure")
    {
        gl.failVertexCompile = true;
        CHECK_FALSE(shader.Init());
        CHECK_FALSE(shader.IsSupported());
        CHECK(gl.shadersCreated == gl.shadersDeleted);
        CHECK(gl.programsCreated == gl.programsDeleted);

        const int compilesAfterFirst = gl.compileCalls;
        CHECK_FALSE(shader.Init());
        CHECK_FALSE(shader.Init());
        CHECK(gl.compileCalls == compilesAfterFirst);

        shader.Shutdown();
        gl.failVertexCompile = false;
        CHECK(shader.Init());
        CHECK(shader.IsSupported());
        CHECK(gl.compileCalls == compilesAfterFirst + 2);
    }

    SUBCASE("Fragment shader compile failure")
    {
        gl.failFragmentCompile = true;
        CHECK_FALSE(shader.Init());
        CHECK_FALSE(shader.IsSupported());
        CHECK(gl.shadersCreated == gl.shadersDeleted);
        CHECK(gl.programsCreated == gl.programsDeleted);

        const int compilesAfterFirst = gl.compileCalls;
        CHECK_FALSE(shader.Init());
        CHECK(gl.compileCalls == compilesAfterFirst);

        shader.Shutdown();
        gl.failFragmentCompile = false;
        CHECK(shader.Init());
        CHECK(shader.IsSupported());
    }

    SUBCASE("Program link failure")
    {
        gl.failProgramLink = true;
        CHECK_FALSE(shader.Init());
        CHECK_FALSE(shader.IsSupported());
        CHECK(gl.shadersCreated == gl.shadersDeleted);
        CHECK(gl.programsCreated == gl.programsDeleted);

        const int linksAfterFirst = gl.linkCalls;
        CHECK_FALSE(shader.Init());
        CHECK(gl.linkCalls == linksAfterFirst);

        shader.Shutdown();
        gl.failProgramLink = false;
        CHECK(shader.Init());
        CHECK(shader.IsSupported());
        CHECK(gl.linkCalls == linksAfterFirst + 1);
    }
}
