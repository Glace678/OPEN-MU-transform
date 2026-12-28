// Purpose: manage the terrain VAO and stream dirty vertex-light rows.
// Entry points: CreateTerrainVBO, DestroyTerrainVBO and UploadTerrainLightVBO.
// Collaborators: TerrainLighting and the client GL binding cache.
// Invariant: GPU buffers remain valid only during their owning terrain lifetime.
#include "stdafx.h"
#include "ZzzLodTerrain.h"
#include "TerrainPipelineParts.h"
#include "TerrainVisibilityRuntime.h"
#include "TerrainLighting.h"
#include "TerrainLightUpload.h"
#include "Render/Core/BindState.h"
#include "Render/Core/GLProcAddress.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Shaders/TerrainShader.h"
#include <GL/gl.h>
#include <array>
#include <cstring>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

GLuint g_VBO_TerrainPosition = 0;
GLuint g_EBO_Terrain         = 0;
GLuint g_VAO_Terrain         = 0;
GLuint g_VBO_TerrainLight[2] = {0, 0};
GLuint g_VBO_TerrainAlpha    = 0;
int    g_TerrainLightBufIdx  = 0;

#ifndef APIENTRY
#define APIENTRY
#endif

typedef void(APIENTRY* PFNGLGENBUFFERSPROC)(GLsizei, GLuint*);
typedef void(APIENTRY* PFNGLDELETEBUFFERSPROC)(GLsizei, const GLuint*);
typedef void(APIENTRY* PFNGLBINDBUFFERPROC)(GLenum, GLuint);
typedef void(APIENTRY* PFNGLBUFFERDATAPROC)(GLenum, GLsizeiptr, const void*, GLenum);
typedef void(APIENTRY* PFNGLBUFFERSUBDATAPROC)(GLenum, GLintptr, GLsizeiptr, const void*);
typedef void*(APIENTRY* PFNGLMAPBUFFERRANGEPROC)(GLenum, GLintptr, GLsizeiptr, GLbitfield);
typedef GLboolean(APIENTRY* PFNGLUNMAPBUFFERPROC)(GLenum);
typedef void(APIENTRY* PFNGLGENVERTEXARRAYSPROC)(GLsizei, GLuint*);
typedef void(APIENTRY* PFNGLDELETEVERTEXARRAYSPROC)(GLsizei, const GLuint*);
typedef void(APIENTRY* PFNGLBINDVERTEXARRAYPROC)(GLuint);
typedef void(APIENTRY* PFNGLVERTEXATTRIBPOINTERPROC)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
typedef void(APIENTRY* PFNGLENABLEVERTEXATTRIBARRAYPROC)(GLuint);
typedef void(APIENTRY* PFNGLPUSHDEBUGGROUPPROC)(GLenum, GLuint, GLsizei, const GLchar*);
typedef void(APIENTRY* PFNGLPOPDEBUGGROUPPROC)(void);

static PFNGLGENBUFFERSPROC              fn_glGenBuffers              = nullptr;
static PFNGLDELETEBUFFERSPROC           fn_glDeleteBuffers           = nullptr;
static PFNGLBINDBUFFERPROC              fn_glBindBuffer              = nullptr;
static PFNGLBUFFERDATAPROC              fn_glBufferData              = nullptr;
static PFNGLBUFFERSUBDATAPROC           fn_glBufferSubData           = nullptr;
// Optional fast path: missing glMapBufferRange/glUnmapBuffer falls back to glBufferSubData.
static PFNGLMAPBUFFERRANGEPROC          fn_glMapBufferRange          = nullptr;
static PFNGLUNMAPBUFFERPROC             fn_glUnmapBuffer             = nullptr;
static PFNGLGENVERTEXARRAYSPROC         fn_glGenVertexArrays         = nullptr;
static PFNGLDELETEVERTEXARRAYSPROC      fn_glDeleteVertexArrays      = nullptr;
static PFNGLVERTEXATTRIBPOINTERPROC     fn_glVertexAttribPointer     = nullptr;
static PFNGLENABLEVERTEXATTRIBARRAYPROC fn_glEnableVertexAttribArray = nullptr;
// GLP-16 GPU-ms investigation: profiler-only annotation, not load-bearing for anything else in
// this file -- deliberately excluded from LoadTerrainGLFunctions()'s `loaded` gate below, so an
// old driver/GL version missing KHR_debug still renders terrain fine, just without named groups.
static PFNGLPUSHDEBUGGROUPPROC fn_glPushDebugGroup = nullptr;
static PFNGLPOPDEBUGGROUPPROC  fn_glPopDebugGroup  = nullptr;

static bool LoadTerrainGLFunctions()
{
    static bool loaded = false;
    if (loaded)
        return true;

    fn_glGenBuffers              = (PFNGLGENBUFFERSPROC)MuGL::GetProcAddress("glGenBuffers");
    fn_glDeleteBuffers           = (PFNGLDELETEBUFFERSPROC)MuGL::GetProcAddress("glDeleteBuffers");
    fn_glBindBuffer              = (PFNGLBINDBUFFERPROC)MuGL::GetProcAddress("glBindBuffer");
    fn_glBufferData              = (PFNGLBUFFERDATAPROC)MuGL::GetProcAddress("glBufferData");
    fn_glBufferSubData           = (PFNGLBUFFERSUBDATAPROC)MuGL::GetProcAddress("glBufferSubData");
    fn_glMapBufferRange          = (PFNGLMAPBUFFERRANGEPROC)MuGL::GetProcAddress("glMapBufferRange");
    fn_glUnmapBuffer             = (PFNGLUNMAPBUFFERPROC)MuGL::GetProcAddress("glUnmapBuffer");
    fn_glGenVertexArrays         = (PFNGLGENVERTEXARRAYSPROC)MuGL::GetProcAddress("glGenVertexArrays");
    fn_glDeleteVertexArrays      = (PFNGLDELETEVERTEXARRAYSPROC)MuGL::GetProcAddress("glDeleteVertexArrays");
    fn_glVertexAttribPointer     = (PFNGLVERTEXATTRIBPOINTERPROC)MuGL::GetProcAddress("glVertexAttribPointer");
    fn_glEnableVertexAttribArray = (PFNGLENABLEVERTEXATTRIBARRAYPROC)MuGL::GetProcAddress("glEnableVertexAttribArray");
    fn_glPushDebugGroup          = (PFNGLPUSHDEBUGGROUPPROC)MuGL::GetProcAddress("glPushDebugGroup");
    fn_glPopDebugGroup           = (PFNGLPOPDEBUGGROUPPROC)MuGL::GetProcAddress("glPopDebugGroup");

    loaded = (fn_glGenBuffers && fn_glDeleteBuffers && fn_glBindBuffer && fn_glBufferData && fn_glBufferSubData &&
              fn_glGenVertexArrays && fn_glDeleteVertexArrays && fn_glVertexAttribPointer &&
              fn_glEnableVertexAttribArray);
    return loaded;
}

// Wraps a block of terrain draws with a named group so a GPU capture tool (RenderDoc/Nsight)
// shows it as one filterable, labeled entry instead of requiring a manual hunt through hundreds
// of unlabeled draw calls -- see GLP-16's task file for why this got added (three fix attempts
// in, still couldn't cleanly isolate the terrain draws in a capture). No-ops safely if
// glPushDebugGroup/glPopDebugGroup didn't resolve (pre-KHR_debug driver).
void Render::Terrain::PushTerrainDebugGroup(const char* label)
{
    if (fn_glPushDebugGroup)
        fn_glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, label);
}

void Render::Terrain::PopTerrainDebugGroup()
{
    if (fn_glPopDebugGroup)
        fn_glPopDebugGroup();
}

void DestroyTerrainVBO()
{
    if (!LoadTerrainGLFunctions())
        return;
    if (g_VAO_Terrain)
    {
        fn_glDeleteVertexArrays(1, &g_VAO_Terrain);
        g_VAO_Terrain = 0;
        InvalidateVAOCache();
    }
    if (g_VBO_TerrainPosition)
    {
        fn_glDeleteBuffers(1, &g_VBO_TerrainPosition);
        g_VBO_TerrainPosition = 0;
    }
    if (g_EBO_Terrain)
    {
        fn_glDeleteBuffers(1, &g_EBO_Terrain);
        g_EBO_Terrain = 0;
    }
    if (g_VBO_TerrainLight[0])
    {
        fn_glDeleteBuffers(2, g_VBO_TerrainLight);
        g_VBO_TerrainLight[0] = 0;
        g_VBO_TerrainLight[1] = 0;
    }
    if (g_VBO_TerrainAlpha)
    {
        fn_glDeleteBuffers(1, &g_VBO_TerrainAlpha);
        g_VBO_TerrainAlpha = 0;
    }
    g_TerrainLightBufIdx = 0;

    Render::Terrain::ReleaseTerrainBuckets();
}

namespace
{
std::vector<float> BuildTerrainPositions()
{
    std::vector<float> positions(TERRAIN_SIZE * TERRAIN_SIZE * 3);
    for (int y = 0; y < TERRAIN_SIZE; ++y)
    {
        for (int x = 0; x < TERRAIN_SIZE; ++x)
        {
            int idx                = TERRAIN_INDEX(x, y);
            positions[idx * 3 + 0] = (float)x * TERRAIN_SCALE;
            positions[idx * 3 + 1] = (float)y * TERRAIN_SCALE;
            positions[idx * 3 + 2] = BackTerrainHeight[idx];
        }
    }

    return positions;
}

std::vector<GLuint> BuildTerrainIndices()
{
    std::vector<GLuint> indices;
    indices.reserve((TERRAIN_SIZE - 1) * (TERRAIN_SIZE - 1) * 6);
    for (int y = 0; y < TERRAIN_SIZE - 1; ++y)
    {
        for (int x = 0; x < TERRAIN_SIZE - 1; ++x)
        {
            GLuint idx0 = TERRAIN_INDEX(x, y);
            GLuint idx1 = TERRAIN_INDEX(x + 1, y);
            GLuint idx2 = TERRAIN_INDEX(x + 1, y + 1);
            GLuint idx3 = TERRAIN_INDEX(x, y + 1);

            // Triangle 1
            indices.push_back(idx0);
            indices.push_back(idx1);
            indices.push_back(idx2);

            // Triangle 2
            indices.push_back(idx0);
            indices.push_back(idx2);
            indices.push_back(idx3);
        }
    }

    return indices;
}
} // namespace

void CreateTerrainVBO()
{
    DestroyTerrainVBO();

    const auto positions = BuildTerrainPositions();
    const auto indices = BuildTerrainIndices();

    if (!LoadTerrainGLFunctions())
        return;

    fn_glGenVertexArrays(1, &g_VAO_Terrain);
    BindVAO(g_VAO_Terrain);

    // Preserve the height snapshot used by the shader while CPU-side terrain
    // marks/deforms heights separately (editor and local skill effects).
    Render::Terrain::VisibilityRuntime::SnapshotUploadedHeights();

    // Attribute 0: Position
    fn_glGenBuffers(1, &g_VBO_TerrainPosition);
    fn_glBindBuffer(GL_ARRAY_BUFFER, g_VBO_TerrainPosition);
    fn_glBufferData(GL_ARRAY_BUFFER, positions.size() * sizeof(float), positions.data(), GL_STATIC_DRAW);
    fn_glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    fn_glEnableVertexAttribArray(0);

    // Attribute 2: Static Multi-texture Blend Alpha
    fn_glGenBuffers(1, &g_VBO_TerrainAlpha);
    fn_glBindBuffer(GL_ARRAY_BUFFER, g_VBO_TerrainAlpha);
    fn_glBufferData(GL_ARRAY_BUFFER, sizeof(TerrainMappingAlpha), TerrainMappingAlpha, GL_STATIC_DRAW);
    fn_glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(float), (void*)0);
    fn_glEnableVertexAttribArray(2);

    // Double-buffered Dynamic Light VBO
    fn_glGenBuffers(2, g_VBO_TerrainLight);
    fn_glBindBuffer(GL_ARRAY_BUFFER, g_VBO_TerrainLight[0]);
    fn_glBufferData(GL_ARRAY_BUFFER, sizeof(PrimaryTerrainLight), PrimaryTerrainLight, GL_STREAM_DRAW);
    fn_glBindBuffer(GL_ARRAY_BUFFER, g_VBO_TerrainLight[1]);
    fn_glBufferData(GL_ARRAY_BUFFER, sizeof(PrimaryTerrainLight), PrimaryTerrainLight, GL_STREAM_DRAW);

    // Seed both stores once, including off-screen heights subsequently exposed by a camera cut.
    Render::Terrain::Lighting::ResetPending();

    // Element Index Buffer
    fn_glGenBuffers(1, &g_EBO_Terrain);
    fn_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_EBO_Terrain);
    fn_glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(GLuint), indices.data(), GL_STATIC_DRAW);

    BindVAO(0);
    fn_glBindBuffer(GL_ARRAY_BUFFER, 0);
    fn_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

void UploadTerrainLightVBO()
{
    if (g_VBO_TerrainLight[0] == 0 || !LoadTerrainGLFunctions())
        return;

    constexpr int maxUploadGapVertices = 8;
    const int index = g_TerrainLightBufIdx;
    g_TerrainLightBufIdx ^= 1;

    static std::vector<Render::Terrain::Lighting::LightVertexSpan> pendingSpans;
    pendingSpans.clear();
    Render::Terrain::Lighting::PendingLight(index).Consume(
        TerrainLightChunkMayDraw,
        [](int first, int count) { pendingSpans.push_back({first, count}); },
        maxUploadGapVertices);
    if (pendingSpans.empty())
        return;

    fn_glBindBuffer(GL_ARRAY_BUFFER, g_VBO_TerrainLight[index]);
    // Do not set GL_MAP_INVALIDATE_RANGE_BIT: clean vertices between dirty rows must persist.
    constexpr GLbitfield mapAccess = GL_MAP_WRITE_BIT | GL_MAP_UNSYNCHRONIZED_BIT;
    Render::Terrain::Lighting::StreamLightSpans(
        pendingSpans, PrimaryTerrainLight, sizeof(vec3_t),
        [](std::size_t offsetBytes, std::size_t lengthBytes) -> void* {
            if (!fn_glMapBufferRange || !fn_glUnmapBuffer)
                return nullptr;
            return fn_glMapBufferRange(GL_ARRAY_BUFFER, static_cast<GLintptr>(offsetBytes),
                                       static_cast<GLsizeiptr>(lengthBytes), mapAccess);
        },
        []() -> bool { return fn_glUnmapBuffer(GL_ARRAY_BUFFER) != GL_FALSE; },
        []() {
            fn_glBufferData(GL_ARRAY_BUFFER, sizeof(PrimaryTerrainLight), PrimaryTerrainLight, GL_STREAM_DRAW);
        },
        [](std::size_t offsetBytes, std::size_t copyBytes, const void* src) {
            fn_glBufferSubData(GL_ARRAY_BUFFER, static_cast<GLintptr>(offsetBytes),
                               static_cast<GLsizeiptr>(copyBytes), src);
        });
    fn_glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Render::Terrain::BindCurrentTerrainLightBuffer()
{
    fn_glBindBuffer(GL_ARRAY_BUFFER, g_VBO_TerrainLight[g_TerrainLightBufIdx ^ 1]);
    fn_glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    fn_glEnableVertexAttribArray(1);
}
