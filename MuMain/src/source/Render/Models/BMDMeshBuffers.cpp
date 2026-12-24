// 职责：管理 BMD 在渲染线程的常驻索引网格与 CPU 后备流式缓冲。
// 入口：UploadStaticVBOs、DrawPreparedMesh、UploadSkinPalette。
// 上游：ZzzBMD 绘制分派与阴影提交。
// 下游：OpenGL VAO/VBO/IBO、BoneUBO 与渲染计数器。
// 不变量：骨骼范围、版本选择、顶点布局和 GL 调用顺序保持一致。
#include "stdafx.h"

#include "BMDShadowProjection.h"
#include "SkeletalMeshGeometry.h"
#include "ZzzBMD.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Render/Core/BindState.h"
#include "Render/Core/BoneUBO.h"
#include "Render/Core/GLProcAddress.h"
#include "Render/Textures/ZzzOpenglUtil.h"

#include <SDL3/SDL.h>
#include <array>
#include <cstdlib>

#ifndef APIENTRY
#define APIENTRY
#endif

typedef void(APIENTRY* PFNGLGENVERTEXARRAYSPROC)(GLsizei n, GLuint* arrays);
typedef void(APIENTRY* PFNGLDELETEVERTEXARRAYSPROC)(GLsizei n, const GLuint* arrays);
typedef void(APIENTRY* PFNGLVERTEXATTRIBPOINTERPROC)(GLuint index, GLint size, GLenum type, GLboolean normalized,
                                                    GLsizei stride, const void* pointer);
typedef void(APIENTRY* PFNGLENABLEVERTEXATTRIBARRAYPROC)(GLuint index);
typedef void(APIENTRY* PFNGLGENBUFFERSPROC)(GLsizei n, GLuint* buffers);
typedef void(APIENTRY* PFNGLBINDBUFFERPROC)(GLenum target, GLuint buffer);
typedef void(APIENTRY* PFNGLBUFFERDATAPROC)(GLenum target, GLsizeiptr size, const void* data, GLenum usage);
typedef void(APIENTRY* PFNGLDELETEBUFFERSPROC)(GLsizei n, const GLuint* buffers);
typedef void(APIENTRY* PFNGLVERTEXATTRIBIPOINTERPROC)(GLuint index, GLint size, GLenum type, GLsizei stride,
                                                      const void* pointer);

static PFNGLGENVERTEXARRAYSPROC         fn_glGenVertexArrays         = nullptr;
static PFNGLDELETEVERTEXARRAYSPROC      fn_glDeleteVertexArrays      = nullptr;
static PFNGLVERTEXATTRIBPOINTERPROC     fn_glVertexAttribPointer     = nullptr;
static PFNGLENABLEVERTEXATTRIBARRAYPROC fn_glEnableVertexAttribArray = nullptr;
static PFNGLGENBUFFERSPROC              fn_glGenBuffers              = nullptr;
static PFNGLBINDBUFFERPROC              fn_glBindBuffer              = nullptr;
static PFNGLBUFFERDATAPROC              fn_glBufferData              = nullptr;
static PFNGLDELETEBUFFERSPROC           fn_glDeleteBuffers           = nullptr;
static PFNGLVERTEXATTRIBIPOINTERPROC    fn_glVertexAttribIPointer    = nullptr;

static bool LoadBMDGLFunctions()
{
    static bool loaded = false;
    if (loaded)
        return true;

    fn_glGenVertexArrays         = (PFNGLGENVERTEXARRAYSPROC)MuGL::GetProcAddress("glGenVertexArrays");
    fn_glDeleteVertexArrays      = (PFNGLDELETEVERTEXARRAYSPROC)MuGL::GetProcAddress("glDeleteVertexArrays");
    fn_glVertexAttribPointer     = (PFNGLVERTEXATTRIBPOINTERPROC)MuGL::GetProcAddress("glVertexAttribPointer");
    fn_glEnableVertexAttribArray = (PFNGLENABLEVERTEXATTRIBARRAYPROC)MuGL::GetProcAddress("glEnableVertexAttribArray");
    fn_glGenBuffers              = (PFNGLGENBUFFERSPROC)MuGL::GetProcAddress("glGenBuffers");
    fn_glBindBuffer              = (PFNGLBINDBUFFERPROC)MuGL::GetProcAddress("glBindBuffer");
    fn_glBufferData              = (PFNGLBUFFERDATAPROC)MuGL::GetProcAddress("glBufferData");
    fn_glDeleteBuffers           = (PFNGLDELETEBUFFERSPROC)MuGL::GetProcAddress("glDeleteBuffers");
    fn_glVertexAttribIPointer    = (PFNGLVERTEXATTRIBIPOINTERPROC)MuGL::GetProcAddress("glVertexAttribIPointer");

    loaded =
        (fn_glGenVertexArrays != nullptr && fn_glDeleteVertexArrays != nullptr && fn_glVertexAttribPointer != nullptr &&
         fn_glEnableVertexAttribArray != nullptr && fn_glGenBuffers != nullptr && fn_glBindBuffer != nullptr &&
         fn_glBufferData != nullptr && fn_glDeleteBuffers != nullptr);
    return loaded;
}

namespace
{
bool UseReferenceCpuSkinning()
{
    // Read once; allows A/B playback through the native material shaders.
    static const bool forceCpu = [] {
        const char* value = std::getenv("OPENMU_BMD_CPU_SKINNING");
        return value && value[0] == '1' && value[1] == '\0';
    }();
    return forceCpu;
}
}

namespace
{
using Render::Skeletal::SkeletalMesh::PreparedVertex;
using Render::Skeletal::SkeletalMesh::StaticVertex;

template <typename Vertex>
void SetMeshVertexAttributes()
{
    constexpr GLsizei stride = sizeof(Vertex);
    fn_glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride,
                             reinterpret_cast<const void*>(offsetof(Vertex, position)));
    fn_glEnableVertexAttribArray(0);
    fn_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                             reinterpret_cast<const void*>(offsetof(Vertex, uv)));
    fn_glEnableVertexAttribArray(1);
    fn_glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride,
                             reinterpret_cast<const void*>(offsetof(Vertex, normal)));
    fn_glEnableVertexAttribArray(3);
}

PreparedVertex PrepareMeshCorner(const BMD& model, int meshIndex, const Triangle_t& face, int corner, int flags,
                                 const float* tint, float alpha, bool lightEnabled)
{
    const auto& mesh = model.Meshs[meshIndex];
    const int positionIndex = face.VertexIndex[corner];
    const auto* point = VertexTransform[meshIndex][positionIndex];
    const int normalIndex = face.NormalIndex[corner];
    const auto* normal = NormalTransform[meshIndex][normalIndex];
    const auto& uv = mesh.TexCoords[face.TexCoordIndex[corner]];
    const float intensity = lightEnabled ? IntensityTransform[meshIndex][normalIndex] : 1.f;
    PreparedVertex vertex{{point[0], point[1], point[2]}, {uv.TexCoordU, uv.TexCoordV},
                          {normal[0], normal[1], normal[2]},
                          {tint[0] * intensity, tint[1] * intensity, tint[2] * intensity, alpha}};

    if (flags & RENDER_SHADOWMAP)
    {
        const float* origin = model.m_LastTranslate ? model.m_LastBodyOrigin : model.BodyOrigin;
        constexpr float shadowSlopeX = 2000.f;
        constexpr float shadowSlopeY = 4000.f;
        const float relativeX = point[0] - origin[0];
        const float relativeHeight = point[2] - origin[2];
        const float projected = origin[0]
                              + Render::Skeletal::ProjectShadowX(relativeX, relativeHeight, shadowSlopeX, shadowSlopeY);
        vertex.position[0] = std::isfinite(projected) ? projected : origin[0];
        vertex.position[1] = std::isfinite(vertex.position[1]) ? vertex.position[1] : origin[1];
        vertex.position[2] = origin[2] + 5.f;
    }
    else if (flags & RENDER_WAVE)
    {
        const float displacement = sinf(static_cast<float>(static_cast<int>(WorldTime) + positionIndex * 931) *
                                       0.007f) * 28.f;
        for (int axis = 0; axis < 3; ++axis)
            vertex.position[axis] += vertex.normal[axis] * displacement;
    }
    return vertex;
}
}

void BMD::UploadStaticVBOs()
{
    if (!Meshs || NumMeshs <= 0 || m_StaticUploadAttempted || !SDL_GL_GetCurrentContext())
        return;
    if (!LoadBMDGLFunctions())
        return;

    m_StaticUploadAttempted = true;
    if (!fn_glVertexAttribIPointer || UseReferenceCpuSkinning())
        return;

    std::vector<StaticVertex> vertices;
    std::vector<std::uint32_t> indices;
    const int meshCount = std::min<int>(NumMeshs, MAX_MESH);
    m_SkeletalIndexRanges.reserve(meshCount);
    for (int i = 0; i < meshCount; ++i)
        m_SkeletalIndexRanges.push_back(
            Render::Skeletal::SkeletalMesh::AppendIndexedMesh(Meshs[i], MAX_VERTICES, MAX_BONES, vertices, indices));

    if (indices.empty())
        return;
    fn_glGenVertexArrays(1, &m_VAO_StaticGPU);
    fn_glGenBuffers(1, &m_VBO_StaticGeom);
    fn_glGenBuffers(1, &m_EBO);
    if (!m_VAO_StaticGPU || !m_VBO_StaticGeom || !m_EBO)
        return;

    BindVAO(m_VAO_StaticGPU);
    fn_glBindBuffer(GL_ARRAY_BUFFER, m_VBO_StaticGeom);
    fn_glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(StaticVertex), vertices.data(), GL_STATIC_DRAW);
    fn_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_EBO);
    fn_glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(indices[0]), indices.data(), GL_STATIC_DRAW);

    SetMeshVertexAttributes<StaticVertex>();
    constexpr GLsizei stride = sizeof(StaticVertex);
    fn_glVertexAttribIPointer(4, 1, GL_INT, stride,
                              reinterpret_cast<const void*>(offsetof(StaticVertex, positionBone)));
    fn_glEnableVertexAttribArray(4);
    fn_glVertexAttribIPointer(5, 1, GL_INT, stride,
                              reinterpret_cast<const void*>(offsetof(StaticVertex, normalBone)));
    fn_glEnableVertexAttribArray(5);
    BindVAO(0);
    fn_glBindBuffer(GL_ARRAY_BUFFER, 0);
}

bool BMD::CanDrawIndexed(int meshIndex) const
{
    return m_VAO_StaticGPU && m_VBO_StaticGeom && m_EBO && BoneUBO::Instance().IsCreated() && meshIndex >= 0 &&
           static_cast<std::size_t>(meshIndex) < m_SkeletalIndexRanges.size() &&
           m_SkeletalIndexRanges[meshIndex].count != 0 && !HasExternalVertices(meshIndex);
}

bool BMD::InitPreparedMeshBuffer()
{
    if (m_VAO_Static && m_VBO_Dynamic)
        return true;
    if (!LoadBMDGLFunctions())
        return false;

    if (!m_VAO_Static)
        fn_glGenVertexArrays(1, &m_VAO_Static);
    if (!m_VBO_Dynamic)
        fn_glGenBuffers(1, &m_VBO_Dynamic);
    if (!m_VAO_Static || !m_VBO_Dynamic)
        return false;

    BindVAO(m_VAO_Static);
    fn_glBindBuffer(GL_ARRAY_BUFFER, m_VBO_Dynamic);
    SetMeshVertexAttributes<PreparedVertex>();
    fn_glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(PreparedVertex),
                             reinterpret_cast<const void*>(offsetof(PreparedVertex, color)));
    fn_glEnableVertexAttribArray(2);
    fn_glBindBuffer(GL_ARRAY_BUFFER, 0);
    return true;
}

void BMD::DrawPreparedMesh(int meshIndex, int renderFlags, const float* tint, float alpha, bool lightEnabled) const
{
    {
        FRAME_PROFILE(Skinning);
        EnsureCpuVertices(meshIndex);
        EnsureCpuNormals(meshIndex);
    }

    // CPU fallback runs on the render thread. Stream mesh-by-mesh in fixed batches
    // instead of permanently allocating a fully expanded staging copy per model.
    static std::array<PreparedVertex, MAX_VERTICES * 3> staging;
    std::size_t used = 0;
    auto draw = [&] {
        if (used == 0)
            return;
        BindVAO(m_VAO_Static);
        fn_glBindBuffer(GL_ARRAY_BUFFER, m_VBO_Dynamic);
        fn_glBufferData(GL_ARRAY_BUFFER, used * sizeof(PreparedVertex), staging.data(), GL_STREAM_DRAW);
        fn_glBindBuffer(GL_ARRAY_BUFFER, 0);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::BufferUpdates);
        RHI::Draw(RHI::Topology::TriangleList, static_cast<std::uint32_t>(used), 0);
        used = 0;
    };
    Render::Skeletal::SkeletalMesh::VisitTriangles(Meshs[meshIndex], MAX_VERTICES,
        [&](const Triangle_t& face, const int* corners, int count) {
            if (used + count > staging.size())
                draw();
            for (int i = 0; i < count; ++i)
            {
                staging[used++] =
                    PrepareMeshCorner(*this, meshIndex, face, corners[i], renderFlags, tint, alpha, lightEnabled);
            }
        });
    draw();
}

void BMD::ReleaseDynamicVBOs()
{
    if (m_VBO_Dynamic && fn_glDeleteBuffers)
        fn_glDeleteBuffers(1, &m_VBO_Dynamic);
    if (m_VAO_Static && fn_glDeleteVertexArrays)
    {
        fn_glDeleteVertexArrays(1, &m_VAO_Static);
        InvalidateVAOCache();
    }
    m_VBO_Dynamic = 0;
    m_VAO_Static = 0;
}

void BMD::ReleaseStaticVBOs()
{
    ReleaseDynamicVBOs();
    if (m_EBO && fn_glDeleteBuffers)
        fn_glDeleteBuffers(1, &m_EBO);
    if (m_VBO_StaticGeom && fn_glDeleteBuffers)
        fn_glDeleteBuffers(1, &m_VBO_StaticGeom);
    if (m_VAO_StaticGPU && fn_glDeleteVertexArrays)
    {
        fn_glDeleteVertexArrays(1, &m_VAO_StaticGPU);
        InvalidateVAOCache();
    }
    m_EBO = 0;
    m_VBO_StaticGeom = 0;
    m_VAO_StaticGPU = 0;
    m_StaticUploadAttempted = false;
    m_SkeletalIndexRanges.clear();
}

void BMD::UploadSkinPalette() const
{
    const bool sourcePoseLive = m_SourcePose.sourcePalette &&
                                m_SourcePose.sourcePalette == g_pActiveBoneTransform &&
                                m_SourcePose.version == g_BoneTransformVersion;
    if (sourcePoseLive)
    {
        BoneUBO::Instance().UploadBones(m_SourcePose.sourcePalette, MAX_BONES, m_SourcePose.version);
        return;
    }
    if (m_pCurrentBoneTransform)
    {
        BoneUBO::Instance().UploadBones(m_pCurrentBoneTransform, MAX_BONES, m_SourcePose.version);
        return;
    }
    const auto* fallbackPalette = g_pActiveBoneTransform ? g_pActiveBoneTransform : BoneTransform;
    BoneUBO::Instance().UploadBones(fallbackPalette, MAX_BONES, g_BoneTransformVersion);
}
