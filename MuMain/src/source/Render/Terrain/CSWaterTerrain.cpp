//////////////////////////////////////////////////////////////////////////
//  CSWaterTerrain.cpp
//////////////////////////////////////////////////////////////////////////

#include "stdafx.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <type_traits>

#include <SDL3/SDL.h>

#include "Core/Utilities/FrameProfiler.h"
#include "Core/Utilities/Random.h"
#include "Render/Core/BindState.h"
#include "Render/Core/GLProcAddress.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Scenes/SceneCore.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "CSWaterTerrain.h"
#include "World/MapInfra/MapManager.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Core/RenderConfig.h"

extern double WorldTime;

#ifndef APIENTRY
#define APIENTRY
#endif

namespace
{
constexpr double kAutoWaveIntervalMs = (40.0 / 25.0) * 1000.0;  // 1600 ms
constexpr float  kDefaultWaterHeight = 350.0f;
constexpr float  kTileHeightOffset   = 400.0f;

static_assert(std::is_same_v<GLuint, unsigned int>);

using PFNGLGENBUFFERSPROC              = void(APIENTRY*)(GLsizei, GLuint*);
using PFNGLDELETEBUFFERSPROC           = void(APIENTRY*)(GLsizei, const GLuint*);
using PFNGLBINDBUFFERPROC              = void(APIENTRY*)(GLenum, GLuint);
using PFNGLBUFFERDATAPROC              = void(APIENTRY*)(GLenum, GLsizeiptr, const void*, GLenum);
using PFNGLBUFFERSUBDATAPROC           = void(APIENTRY*)(GLenum, GLintptr, GLsizeiptr, const void*);
using PFNGLGETBUFFERPARAMETERIVPROC    = void(APIENTRY*)(GLenum, GLenum, GLint*);
using PFNGLGENVERTEXARRAYSPROC         = void(APIENTRY*)(GLsizei, GLuint*);
using PFNGLDELETEVERTEXARRAYSPROC      = void(APIENTRY*)(GLsizei, const GLuint*);
using PFNGLVERTEXATTRIBPOINTERPROC     = void(APIENTRY*)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
using PFNGLENABLEVERTEXATTRIBARRAYPROC = void(APIENTRY*)(GLuint);
using PFNGLDISABLEVERTEXATTRIBARRAYPROC = void(APIENTRY*)(GLuint);
using PFNGLVERTEXATTRIB4FPROC          = void(APIENTRY*)(GLuint, GLfloat, GLfloat, GLfloat, GLfloat);

struct WaterGLFunctions
{
    PFNGLGENBUFFERSPROC               genBuffers               = nullptr;
    PFNGLDELETEBUFFERSPROC            deleteBuffers            = nullptr;
    PFNGLBINDBUFFERPROC               bindBuffer               = nullptr;
    PFNGLBUFFERDATAPROC               bufferData               = nullptr;
    PFNGLBUFFERSUBDATAPROC            bufferSubData            = nullptr;
    PFNGLGETBUFFERPARAMETERIVPROC     getBufferParameteriv     = nullptr;
    PFNGLGENVERTEXARRAYSPROC          genVertexArrays          = nullptr;
    PFNGLDELETEVERTEXARRAYSPROC       deleteVertexArrays       = nullptr;
    PFNGLVERTEXATTRIBPOINTERPROC      vertexAttribPointer      = nullptr;
    PFNGLENABLEVERTEXATTRIBARRAYPROC  enableVertexAttribArray  = nullptr;
    PFNGLDISABLEVERTEXATTRIBARRAYPROC disableVertexAttribArray = nullptr;
    PFNGLVERTEXATTRIB4FPROC           vertexAttrib4f           = nullptr;
    bool                              loaded                   = false;

    bool Load()
    {
        if (loaded)
            return true;

        genBuffers = reinterpret_cast<PFNGLGENBUFFERSPROC>(MuGL::GetProcAddress("glGenBuffers"));
        deleteBuffers = reinterpret_cast<PFNGLDELETEBUFFERSPROC>(MuGL::GetProcAddress("glDeleteBuffers"));
        bindBuffer = reinterpret_cast<PFNGLBINDBUFFERPROC>(MuGL::GetProcAddress("glBindBuffer"));
        bufferData = reinterpret_cast<PFNGLBUFFERDATAPROC>(MuGL::GetProcAddress("glBufferData"));
        bufferSubData = reinterpret_cast<PFNGLBUFFERSUBDATAPROC>(MuGL::GetProcAddress("glBufferSubData"));
        getBufferParameteriv =
            reinterpret_cast<PFNGLGETBUFFERPARAMETERIVPROC>(MuGL::GetProcAddress("glGetBufferParameteriv"));
        genVertexArrays = reinterpret_cast<PFNGLGENVERTEXARRAYSPROC>(MuGL::GetProcAddress("glGenVertexArrays"));
        deleteVertexArrays =
            reinterpret_cast<PFNGLDELETEVERTEXARRAYSPROC>(MuGL::GetProcAddress("glDeleteVertexArrays"));
        vertexAttribPointer =
            reinterpret_cast<PFNGLVERTEXATTRIBPOINTERPROC>(MuGL::GetProcAddress("glVertexAttribPointer"));
        enableVertexAttribArray =
            reinterpret_cast<PFNGLENABLEVERTEXATTRIBARRAYPROC>(MuGL::GetProcAddress("glEnableVertexAttribArray"));
        disableVertexAttribArray =
            reinterpret_cast<PFNGLDISABLEVERTEXATTRIBARRAYPROC>(MuGL::GetProcAddress("glDisableVertexAttribArray"));
        vertexAttrib4f = reinterpret_cast<PFNGLVERTEXATTRIB4FPROC>(MuGL::GetProcAddress("glVertexAttrib4f"));

        loaded = genBuffers && deleteBuffers && bindBuffer && bufferData && bufferSubData && getBufferParameteriv &&
                 genVertexArrays && deleteVertexArrays && vertexAttribPointer && enableVertexAttribArray &&
                 disableVertexAttribArray && vertexAttrib4f;
        return loaded;
    }
};

WaterGLFunctions& WaterGL()
{
    static WaterGLFunctions functions;
    return functions;
}

bool VerifyBufferSize(const WaterGLFunctions& gl, GLenum target, std::size_t expectedBytes)
{
    GLint residentBytes = -1;
    gl.getBufferParameteriv(target, GL_BUFFER_SIZE, &residentBytes);
    return residentBytes >= 0 && static_cast<std::size_t>(residentBytes) == expectedBytes;
}
}  // namespace

CSWaterTerrain::~CSWaterTerrain()
{
    ReleaseGpuResources();
}

void CSWaterTerrain::ReleaseGpuResources() const
{
    const bool hasHandles = m_gpu.vao != 0 || m_gpu.vbo != 0 || m_gpu.ebo != 0;
    if (hasHandles)
    {
        void* currentContext = SDL_GL_GetCurrentContext();
        auto& gl             = WaterGL();
        // Only delete GL objects on the owning context; after context teardown their names are gone.
        if (currentContext != nullptr && currentContext == m_gpu.glContext && gl.Load())
        {
            if (m_gpu.vao != 0)
            {
                gl.deleteVertexArrays(1, &m_gpu.vao);
                InvalidateVAOCache();
            }
            if (m_gpu.vbo != 0)
                gl.deleteBuffers(1, &m_gpu.vbo);
            if (m_gpu.ebo != 0)
                gl.deleteBuffers(1, &m_gpu.ebo);
        }
    }

    m_gpu.vao           = 0;
    m_gpu.vbo           = 0;
    m_gpu.ebo           = 0;
    m_gpu.shaderProgram = 0;
    m_gpu.glContext     = nullptr;
    m_gpu.uploadedKey.reset();
}

void CSWaterTerrain::Update()
{
    if (!gMapManager.InHellas(m_iMapIndex) || !Hero)
        return;

    const WaterMesh::Origin origin{Hero->PositionX * 2, Hero->PositionY * 2};
    double tick = std::min(m_baseWaveTime.value_or(WorldTime), WorldTime);
    m_rippleClock.Advance(WorldTime, [this, &tick](double tickMs) {
        SpawnAmbientWave(tickMs);
        m_iWaterPage ^= 1;
        Render::Terrain::StepRipple<WATER_TERRAIN_SIZE>(m_iWaveHeight[m_iWaterPage].data(),
                                                        m_iWaveHeight[m_iWaterPage ^ 1].data());
        ++m_heightGeneration;
        tick = tickMs;
    });
    if (m_baseWaveOrigin != origin || m_baseWaveTime != tick)
    {
        CalcBaseWave(origin, tick);
        ++m_heightGeneration;
        m_baseWaveOrigin = origin;
        m_baseWaveTime = tick;
    }
    m_mesh.Prepare(origin, m_heightGeneration, {m_iWaveHeight[m_iWaterPage], m_iWaveHeight[2], m_iWaveHeight[3]});
    m_meshKey = GpuSyncKey{origin, m_heightGeneration};
}

bool CSWaterTerrain::CreateGpuBuffers(void* currentContext, unsigned int currentProgram) const
{
    auto& gl = WaterGL();
    constexpr std::size_t vertexBytes = WaterMesh::VertexCount * sizeof(GpuVertex);
    constexpr std::size_t indexBytes  = WaterMesh::IndexCount * sizeof(std::uint16_t);

    IR::Flush(IR::FlushCause::Draw);
    gl.genVertexArrays(1, &m_gpu.vao);
    gl.genBuffers(1, &m_gpu.vbo);
    gl.genBuffers(1, &m_gpu.ebo);
    m_gpu.glContext     = currentContext;
    m_gpu.shaderProgram = currentProgram;

    if (m_gpu.vao == 0 || m_gpu.vbo == 0 || m_gpu.ebo == 0)
    {
        ReleaseGpuResources();
        return false;
    }

    BindVAO(m_gpu.vao);
    gl.bindBuffer(GL_ARRAY_BUFFER, m_gpu.vbo);
    gl.bufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertexBytes), nullptr, GL_DYNAMIC_DRAW);
    const bool vboReady = VerifyBufferSize(gl, GL_ARRAY_BUFFER, vertexBytes);

    constexpr auto stride = static_cast<GLsizei>(sizeof(GpuVertex));
    gl.vertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(GpuVertex, x)));
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(GpuVertex, u)));
    gl.enableVertexAttribArray(1);
    gl.vertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(GpuVertex, r)));
    gl.enableVertexAttribArray(2);

    const auto& indices = WaterMesh::Indices();
    gl.bindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_gpu.ebo);
    gl.bufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indexBytes), indices.data(), GL_STATIC_DRAW);
    const bool eboReady = VerifyBufferSize(gl, GL_ELEMENT_ARRAY_BUFFER, indexBytes);

    BindVAO(0);
    gl.bindBuffer(GL_ARRAY_BUFFER, 0);
    gl.bindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

    if (!vboReady || !eboReady)
    {
        ReleaseGpuResources();
        return false;
    }
    return true;
}

bool CSWaterTerrain::EnsureGpuBuffers() const
{
    auto& shader = PassthroughShader::Instance();
    if (!shader.IsCreated() || !m_meshKey.has_value())
        return false;

    void* currentContext = SDL_GL_GetCurrentContext();
    auto& gl             = WaterGL();
    if (currentContext == nullptr || !gl.Load())
        return false;

    const GLuint currentProgram = shader.GetProgram();
    if (m_gpu.glContext != currentContext || m_gpu.shaderProgram != currentProgram)
        ReleaseGpuResources();

    if (m_gpu.vao == 0 && !CreateGpuBuffers(currentContext, currentProgram))
        return false;

    if (NeedsGpuUpload(m_gpu.uploadedKey, m_meshKey))
    {
        constexpr std::size_t vertexBytes = WaterMesh::VertexCount * sizeof(GpuVertex);
        PackGpuVertices(m_mesh.Vertices(), m_gpu.stagingVertices);
        gl.bindBuffer(GL_ARRAY_BUFFER, m_gpu.vbo);
        gl.bufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(vertexBytes), m_gpu.stagingVertices.data());
        gl.bindBuffer(GL_ARRAY_BUFFER, 0);
        m_gpu.uploadedKey = m_meshKey;
    }

    return true;
}

bool CSWaterTerrain::RenderIndexed() const
{
    if (!EnsureGpuBuffers())
        return false;

    auto& gl     = WaterGL();
    auto& shader = PassthroughShader::Instance();
    constexpr auto indexCount = static_cast<GLsizei>(WaterMesh::IndexCount);

    EnableAlphaTest();
    BindTexture(BITMAP_MAPTILE);
    shader.SetUseTexture(true);
    IR::Flush(IR::FlushCause::Draw);
    BindVAO(m_gpu.vao);
    gl.disableVertexAttribArray(2);
    gl.vertexAttrib4f(2, kBaseWaterTint[0], kBaseWaterTint[1], kBaseWaterTint[2], kBaseWaterTint[3]);
    glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_SHORT, nullptr);
    FrameProfiler::CountGLCall(FrameProfiler::Counter::DrawCalls);

    EnableAlphaBlend();
    BindTexture(BITMAP_MAPTILE + 1);
    shader.SetUseTexture(true);
    IR::Flush(IR::FlushCause::Draw);
    BindVAO(m_gpu.vao);
    gl.enableVertexAttribArray(2);
    glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_SHORT, nullptr);
    FrameProfiler::CountGLCall(FrameProfiler::Counter::DrawCalls);

    BindVAO(0);
    gl.bindBuffer(GL_ARRAY_BUFFER, 0);
    gl.bindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    return true;
}

void CSWaterTerrain::RenderFallback() const
{
    EnableAlphaTest();
    BindTexture(BITMAP_MAPTILE);
    DrawSurface(false);

    EnableAlphaBlend();
    BindTexture(BITMAP_MAPTILE + 1);
    DrawSurface(true);
}

void CSWaterTerrain::Render() const
{
    if (!gMapManager.InHellas(m_iMapIndex) || !m_mesh.Ready())
        return;

    if (!RenderIndexed())
        RenderFallback();
}

void CSWaterTerrain::DrawSurface(bool lit) const
{
    const auto& vertices = m_mesh.Vertices();
    IR::Begin(GL_TRIANGLES);
    PassthroughShader::Instance().SetUseTexture(true);
    if (!lit)
        IR::Color3f(0.2f, 0.5f, 0.65f);
    for (const auto index : WaterMesh::Indices())
    {
        const auto& vertex = vertices[index];
        if (lit)
            IR::Color3f(vertex.light, vertex.light * 2.5f, vertex.light * 3.0f);
        IR::TexCoord2f(vertex.u, vertex.v);
        IR::Vertex3fv(vertex.position.data());
    }
    IR::End();
}

void CSWaterTerrain::SpawnAmbientWave(double currentTimeMs)
{
    if ((currentTimeMs - m_lastAutoWaveTime) < kAutoWaveIntervalMs)
    {
        return;
    }

    if (!Hero)
        return;

    const int heroWaveX = static_cast<int>(Hero->PositionX * 2.0f);
    const int waveX     = heroWaveX + Random::RangeInt(-15, 14);
    const int waveY     = static_cast<int>((Hero->PositionY) * 2) + 25;
    addSineWave(waveX, waveY, 20, 2, 2000);
    m_lastAutoWaveTime = currentTimeMs;
}

void CSWaterTerrain::addSineWave(int x, int y, int radiusX, int radiusY, int height)
{
    if (radiusX <= 0 || radiusY <= 0 || height == 0)
    {
        return;
    }

    int* waveBuffer = m_iWaveHeight[m_iWaterPage].data();

    const float length = (1024.f / static_cast<float>(radiusX)) * (1024.f / static_cast<float>(radiusX));

    if (x < 0)
    {
        const int minX = 1 + radiusX;
        const int maxX = WATER_TERRAIN_SIZE - radiusX - 1;
        x              = Random::RangeInt(minX, std::max<int>(minX, maxX));
    }
    if (y < 0)
    {
        const int minY = 1 + radiusY;
        const int maxY = WATER_TERRAIN_SIZE - radiusY - 1;
        y              = Random::RangeInt(minY, std::max<int>(minY, maxY));
    }

    const int radsquare = (radiusX * radiusY);

    int left   = -radiusX;
    int right  = radiusX;
    int top    = -radiusY;
    int bottom = radiusY;

    // Perform edge clipping...
    if ((x - radiusX) < 1)
        left -= (x - radiusX - 1);
    if ((y - radiusY) < 1)
        top -= (y - radiusY - 1);
    if ((x + radiusX) > WATER_TERRAIN_SIZE - 1)
        right -= (x + radiusX - WATER_TERRAIN_SIZE + 1);
    if ((y + radiusY) > WATER_TERRAIN_SIZE - 1)
        bottom -= (y + radiusY - WATER_TERRAIN_SIZE + 1);

    bool changed = false;
    for (int cy = top; cy < bottom; ++cy)
    {
        for (int cx = left; cx < right; ++cx)
        {
            const int square = cy * cy + cx * cx;
            if (square >= radsquare)
                continue;
            const float dist = std::sqrt(static_cast<float>(square) * length);
            const int sine = static_cast<int>((std::cos(dist) + 0xffff) * height) >> 19;
            waveBuffer[WATER_TERRAIN_SIZE * (cy + y) + cx + x] += sine;
            changed |= sine != 0;
        }
    }
    if (changed)
        ++m_heightGeneration;
}

void CSWaterTerrain::CalcBaseWave(WaterMesh::Origin origin, double tickMs)
{
    const int startX = std::max(0, origin.x - (VIEW_WATER_GRID / 2));
    const int startY = std::max(0, origin.y - (VIEW_WATER_GRID / 2));
    const int endX = std::min(WATER_TERRAIN_SIZE, origin.x + (VIEW_WATER_GRID / 2));
    const int endY = std::min(WATER_TERRAIN_SIZE, origin.y + (VIEW_WATER_GRID / 2));
    for (int y = startY; y < endY; ++y)
    {
        for (int x = startX; x < endX; ++x)
        {
            const int offset = x + y * WATER_TERRAIN_SIZE;
            const int primaryHeight = static_cast<int>(std::sin(tickMs * 0.005f + y * 0.1f + x * 0.1f) * 50);
            m_iWaveHeight[2][offset] =
                static_cast<int>(primaryHeight - std::sin(tickMs * 0.003f + x * 0.1f + y * 0.5f) * 50);
            const int secondaryHeight = static_cast<int>(std::sin(tickMs * 0.001f + y * 0.5f + x * 0.5f) * 25);
            m_iWaveHeight[3][offset] =
                static_cast<int>(secondaryHeight - std::sin(tickMs * 0.002f + x * 1.0f + y * 0.3f) * 25);
        }
    }
}

float CSWaterTerrain::GetWaterTerrain(float xf, float yf)
{
    int x = static_cast<int>(xf / TERRAIN_SCALE * 2);
    int y = static_cast<int>(yf / TERRAIN_SCALE * 2);

    x = std::clamp(x, 0, WATER_TERRAIN_SIZE - 1);
    y = std::clamp(y, 0, WATER_TERRAIN_SIZE - 1);

    float fHeight;
    if (m_iWaterPage)
    {
        fHeight = m_iWaveHeight[1][x + (y * WATER_TERRAIN_SIZE)] + kDefaultWaterHeight;
    }
    else
    {
        fHeight = m_iWaveHeight[0][x + (y * WATER_TERRAIN_SIZE)] + kDefaultWaterHeight;
    }

    float fHeight1 = m_iWaveHeight[2][x + (y * WATER_TERRAIN_SIZE)] + kDefaultWaterHeight;
    fHeight1 += m_iWaveHeight[3][x + (y * WATER_TERRAIN_SIZE)] + kDefaultWaterHeight;
    fHeight = (fHeight + fHeight1 / 2.f) * 0.25f;

    return fHeight;
}

void CSWaterTerrain::RenderWaterAlphaBitmap(int Texture, float xf, float yf, float SizeX, float SizeY, vec3_t Light,
                                            float Rotation, float Alpha, float Height)
{
    if (Alpha == 1.f)
        glColor3fv(Light);
    else
        glColor4f(Light[0], Light[1], Light[2], Alpha);

    vec3_t Angle;
    Vector(0.f, 0.f, Rotation, Angle);
    float Matrix[3][4];
    AngleMatrix(Angle, Matrix);

    BindTexture(Texture);
    float mxf = (xf / TERRAIN_SCALE * 2);
    float myf = (yf / TERRAIN_SCALE * 2);
    int   mxi = (int)(mxf);
    int   myi = (int)(myf);

    float sizeMax   = std::max<float>(SizeX, SizeY);
    float TexU      = (((float)mxi - mxf) + 0.5f * sizeMax);
    float TexV      = (((float)myi - myf) + 0.5f * sizeMax);
    float TexScaleU = 1.f / sizeMax;
    float TexScaleV = 1.f / sizeMax;
    sizeMax         = static_cast<float>(static_cast<int>(sizeMax) + 1);
    float Aspect    = SizeX / SizeY;
    for (float y = -sizeMax; y <= sizeMax; y += 1.f)
    {
        for (float x = -sizeMax; x <= sizeMax; x += 1.f)
        {
            vec3_t p1[4], p2[4];
            Vector((TexU + x) * TexScaleU, (TexV + y) * TexScaleV, 0.f, p1[0]);
            Vector((TexU + x + 1.f) * TexScaleU, (TexV + y) * TexScaleV, 0.f, p1[1]);
            Vector((TexU + x + 1.f) * TexScaleU, (TexV + y + 1.f) * TexScaleV, 0.f, p1[2]);
            Vector((TexU + x) * TexScaleU, (TexV + y + 1.f) * TexScaleV, 0.f, p1[3]);
            //bool Clip = false;
            for (int i = 0; i < 4; i++)
            {
                p1[i][0] -= 0.5f;
                p1[i][1] -= 0.5f;
                VectorRotate(p1[i], Matrix, p2[i]);
                p2[i][0] *= Aspect;
                p2[i][0] += 0.5f;
                p2[i][1] += 0.5f;
                //if((p2[i][0]>=0.f && p2[i][0]<=1.f) || (p2[i][1]>=0.f && p2[i][1]<=1.f)) Clip = true;
            }
            //if(Clip==true)
            RenderWaterBitmapTile((float)mxi + x, (float)myi + y, 1.f, 1, p2, false, Alpha, Height);
        }
    }
}

void CSWaterTerrain::RenderWaterBitmapTile(float xf, float yf, float lodf, int lodi, vec3_t c[4], bool LightEnable,
                                           float Alpha, float Height)
{
    vec3_t TerrainVertex[4];
    int    xi = (int)xf;
    int    yi = (int)yf;
    if (xi < 0 || yi < 0 || xi >= TERRAIN_SIZE_MASK || yi >= TERRAIN_SIZE_MASK)
        return;
    float TileScale     = WAVE_SCALE;
    float sx            = xf * WAVE_SCALE;
    float sy            = yf * WAVE_SCALE;
    int   TerrainIndex1 = xi + (yi * WATER_TERRAIN_SIZE);
    int   TerrainIndex2 = xi + lodi + (yi * WATER_TERRAIN_SIZE);
    int   TerrainIndex3 = xi + lodi + ((yi + lodi) * WATER_TERRAIN_SIZE);
    int   TerrainIndex4 = xi + ((yi + lodi) * WATER_TERRAIN_SIZE);
    Vector(sx, sy, m_iWaveHeight[0][TerrainIndex1] + kTileHeightOffset + Height, TerrainVertex[0]);
    Vector(sx + TileScale, sy, m_iWaveHeight[0][TerrainIndex2] + kTileHeightOffset + Height, TerrainVertex[1]);
    Vector(sx + TileScale, sy + TileScale, m_iWaveHeight[0][TerrainIndex3] + kTileHeightOffset + Height,
           TerrainVertex[2]);
    Vector(sx, sy + TileScale, m_iWaveHeight[0][TerrainIndex4] + kTileHeightOffset + Height, TerrainVertex[3]);

    vec3_t Light[4];
    if (LightEnable)
    {
        VectorCopy(PrimaryTerrainLight[TerrainIndex1], Light[0]);
        VectorCopy(PrimaryTerrainLight[TerrainIndex2], Light[1]);
        VectorCopy(PrimaryTerrainLight[TerrainIndex3], Light[2]);
        VectorCopy(PrimaryTerrainLight[TerrainIndex4], Light[3]);
    }

    IR::Begin(GL_TRIANGLE_FAN);
    PassthroughShader::Instance().SetUseTexture(true);
    for (int i = 0; i < 4; i++)
    {
        if (LightEnable)
        {
            if (Alpha == 1.f)
                IR::Color3fv(Light[i]);
            else
                IR::Color4f(Light[i][0], Light[i][1], Light[i][2], Alpha);
        }
        IR::TexCoord2f(c[i][0], c[i][1]);
        IR::Vertex3fv(TerrainVertex[i]);
    }
    IR::End();
}