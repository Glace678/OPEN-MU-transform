// Exercises the production shader lifecycle with a controlled GL entry-point boundary, not a real driver.
#include "stdafx.h"
#include "Render/Shaders/BMDMeshShader.h"

#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#ifndef APIENTRY
#define APIENTRY
#endif

namespace
{
int failureStage = 1;
int shadersCreated = 0;
int shadersDeleted = 0;
int programsCreated = 0;
int programsDeleted = 0;
int compileCalls = 0;
int lastShaderStage = 0;
std::string loggedError;

GLuint APIENTRY CreateShader(GLenum stage)
{
    lastShaderStage = stage == GL_VERTEX_SHADER ? 1 : 2;
    return static_cast<GLuint>(++shadersCreated);
}
void APIENTRY ShaderSource(GLuint, GLsizei, const GLchar* const*, const GLint*) {}
void APIENTRY CompileShader(GLuint) { ++compileCalls; }
void APIENTRY GetShader(GLuint, GLenum, GLint* status) { *status = failureStage != lastShaderStage; }
GLuint APIENTRY CreateProgram() { return static_cast<GLuint>(++programsCreated); }
void APIENTRY AttachShader(GLuint, GLuint) {}
void APIENTRY LinkProgram(GLuint) {}
void APIENTRY GetProgram(GLuint, GLenum, GLint* status) { *status = failureStage != 3; }
void APIENTRY DeleteShader(GLuint) { ++shadersDeleted; }
void APIENTRY DeleteProgram(GLuint) { ++programsDeleted; }
GLint APIENTRY UniformLocation(GLuint, const GLchar*) { return -1; }
GLuint APIENTRY UniformBlockIndex(GLuint, const GLchar*) { return GL_INVALID_INDEX; }
void APIENTRY UniformBlockBinding(GLuint, GLuint, GLuint) {}
void APIENTRY UniformInt(GLint, GLint) {}
void APIENTRY UniformFloat(GLint, GLfloat) {}

void SDLCALL Log(void*, int, SDL_LogPriority, const char* message)
{
    if (message)
        loggedError = message;
}

bool Check(bool condition, const char* message)
{
    if (!condition)
        std::fprintf(stderr, "BMD shader failure: %s\n", message);
    return condition;
}
}

extern "C" SDL_FunctionPointer __wrap_SDL_GL_GetProcAddress(const char* name)
{
#define ENTRY(glName, function) \
    if (std::strcmp(name, glName) == 0) return reinterpret_cast<SDL_FunctionPointer>(function)
    ENTRY("glCreateShader", CreateShader);
    ENTRY("glShaderSource", ShaderSource);
    ENTRY("glCompileShader", CompileShader);
    ENTRY("glGetShaderiv", GetShader);
    ENTRY("glCreateProgram", CreateProgram);
    ENTRY("glAttachShader", AttachShader);
    ENTRY("glLinkProgram", LinkProgram);
    ENTRY("glGetProgramiv", GetProgram);
    ENTRY("glDeleteShader", DeleteShader);
    ENTRY("glDeleteProgram", DeleteProgram);
    ENTRY("glGetUniformLocation", UniformLocation);
    ENTRY("glGetUniformBlockIndex", UniformBlockIndex);
    ENTRY("glUniformBlockBinding", UniformBlockBinding);
    ENTRY("glUniform1i", UniformInt);
    ENTRY("glUniform1f", UniformFloat);
#undef ENTRY
    // Both optional info-log entry points are absent, as on a partial GL loader.
    return nullptr;
}

int main(int argc, char** argv)
{
    failureStage = argc > 1 ? std::atoi(argv[1]) : 1;
    SDL_SetLogOutputFunction(Log, nullptr);
    auto& shader = BMDMeshShader::Instance();
    shader.Destroy();
    shader.Create();
    const int firstAttemptCalls = compileCalls;
    for (int attempt = 0; attempt < 16; ++attempt)
    {
        shader.Create();
        shader.Bind();
    }
    const bool cached = Check(!shader.IsCreated() && compileCalls == firstAttemptCalls,
                              "a failed program was compiled again during drawing");
    const bool clean = Check(shadersCreated == shadersDeleted && programsCreated == programsDeleted,
                             "failed compile/link leaked GL names");
    const bool boundedLog = Check(!loggedError.empty() && loggedError.ends_with(": "),
                                  "an absent optional info-log function read uninitialized storage");
    shader.Destroy();
    shader.Create();
    const bool retried = Check(compileCalls == firstAttemptCalls * 2, "explicit reset did not allow retry");
    shader.Destroy();
    SDL_SetLogOutputFunction(nullptr, nullptr);
    return cached && clean && boundedLog && retried ? 0 : 1;
}
