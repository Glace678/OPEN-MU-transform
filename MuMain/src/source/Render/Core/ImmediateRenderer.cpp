#include "stdafx.h"
#include "ImmediateRenderer.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Textures/ZzzOpenglUtil.h"  // GLP-19 -- GetRenderStateSnapshot()
#include "Render/RHI/RHI.h"
#include "Core/Utilities/Log/ErrorReport.h"
#include "Core/Utilities/FrameProfiler.h"
#include <vector>
#include <cstddef>
#include <cstring>
#include <algorithm>

// Stream ordered immediate primitives. Pure quad runs use a device-lifetime triangle index pattern;
// other runs use direct draws. A flush must never consume the unfinished portion of a Begin/End pair.
struct IRAttributes
{
    float u, v;
    float r, g, b, a;
};

struct IRVertex
{
    float x, y, z;
    IRAttributes attributes;
};

static_assert(sizeof(IRVertex) == 36 && offsetof(IRVertex, attributes) == 3 * sizeof(float));
constexpr size_t kStreamVertices = 65536;
constexpr size_t kQuadCorners = 4;
constexpr size_t kQuadIndices = 6;
// On GLES 3 the maximum unsigned-short value is reserved for fixed-index primitive restart.
constexpr size_t kIndexedChunkVertices = (std::min)(kStreamVertices, size_t(UINT16_MAX) / kQuadCorners * kQuadCorners);
static RHI::BufferHandle g_VBO;
static RHI::BufferHandle g_QuadIBO;
static std::vector<IRVertex> g_QuadStream;
static size_t g_QuadSize = 0;
static size_t g_Committed = 0;
static bool g_Indexed = false;

static IRVertex              g_CurrentVertex = {0.f, 0.f, 0.f, {0.f, 0.f, 1.f, 1.f, 1.f, 1.f}};
static GLenum                g_CurrentMode   = 0;
static std::vector<IRVertex> g_VertexBuffer;

// Four-corner staging belongs only to the non-indexed fallback.
static IRVertex g_QuadTemp[4];
static int      g_QuadCount = 0;

// GL_TRIANGLE_FAN state (DXP-09 9.2): D3D11 has no fan topology, so fans are decomposed to a
// triangle list here exactly like GL_QUADS is above. Fan vertex i>=2 emits [first, prev, current].
static IRVertex g_FanFirst;
static IRVertex g_FanPrev;
static int      g_FanCount = 0;

// ---- GLP-19: cross-Begin/End batching ----
// DXP-26 removed the redundant GL calls *around* each per-quad draw but left the draw count alone:
// one AppendBuffer + one RHI::Draw per Begin/End pair. On the dev box that was 2,901 draws in a
// single skill-cast frame, against a frame where TexBind moved by 22 and ProgBind by 3 -- i.e. the
// state was already near-constant across the burst and only the draw boundary was artificial.
// (Measured on RTX 5070 Ti, not Intel HD 530 -- an earlier revision of this comment mis-attributed
// it. Target-hardware verification for the whole GLP series is still outstanding.)
//
// So: End() defers, and Begin() merges into the pending batch when nothing that affects the pixels
// has changed. Compatibility is decided by reading the CURRENT cached render state, not by
// intercepting every writer of it -- the wrapper family in ZzzOpenglUtil.cpp mutates four or five
// independently-cached sub-states per call and is invoked per particle, so hooking its entry points
// would flush on every quad and win nothing.
namespace
{
struct IRBatchKey
{
    GLRenderStateSnapshot            gl{};
    PassthroughShader::StateSnapshot ps{};

    bool operator==(const IRBatchKey& o) const
    {
        return gl == o.gl && ps.useTexture == o.ps.useTexture && ps.useFog == o.ps.useFog &&
               ps.texCombineAdd == o.ps.texCombineAdd;
    }
    bool operator!=(const IRBatchKey& o) const { return !(*this == o); }
};

// Field-wise, never hashed: a hash collision here draws a quad with the wrong texture or blend
// mode, scene-dependent and near-impossible to reproduce. The struct is small; compare it.
IRBatchKey CaptureKey()
{
    IRBatchKey k;
    k.gl = GetRenderStateSnapshot();
    k.ps = PassthroughShader::Instance().GetStateSnapshot();
    return k;
}

RHI::Topology TopologyFor(GLenum mode)
{
    if (mode == GL_LINES)
        return RHI::Topology::LineList;
    if (mode == GL_LINE_STRIP)
        return RHI::Topology::LineStrip;
    return RHI::Topology::TriangleList;
}
}

static IRBatchKey    g_PendingKey;
static RHI::Topology g_PendingTopology = RHI::Topology::TriangleList;

namespace IR
{

namespace
{
RHI::BufferHandle CreateQuadIndices()
{
    const size_t count = kIndexedChunkVertices / kQuadCorners;
    std::vector<uint16_t> indices(count * kQuadIndices);
    constexpr uint16_t corners[] = {0, 1, 2, 0, 2, 3};
    for (size_t quad = 0; quad < count; ++quad)
        for (size_t corner = 0; corner < kQuadIndices; ++corner)
            indices[quad * kQuadIndices + corner] = static_cast<uint16_t>(quad * kQuadCorners + corners[corner]);
    return RHI::CreateIndexBuffer(indices.data(), indices.size() * sizeof(uint16_t), RHI::BufferUsage::Static);
}
}

void Create(QuadPath path)
{
    if (g_VBO.IsValid())
        return;
    g_VBO = RHI::CreateVertexBuffer(nullptr, kStreamVertices * sizeof(IRVertex), RHI::BufferUsage::Dynamic);
    if (!g_VBO.IsValid())
        return;
    if (path == QuadPath::Indexed)
        g_QuadIBO = CreateQuadIndices();
    if (g_QuadIBO.IsValid())
        g_QuadStream.resize(kStreamVertices);
    g_VertexBuffer.reserve(kStreamVertices);
}

void Destroy()
{
    g_Committed = 0;
    g_QuadSize = 0;
    g_Indexed = false;
    g_VertexBuffer.clear();
    g_QuadStream.clear();
    RHI::DestroyBuffer(g_QuadIBO);
    RHI::DestroyBuffer(g_VBO);
    g_QuadIBO = {};
    g_VBO = {};
}

namespace
{
// A compatible triangle/fan must not turn alternating UI primitives into one draw per Begin.
// Only pay the expansion cost when the previously pure run actually becomes mixed.
void ExpandPendingQuadPrefix()
{
    const size_t quads = g_Committed / kQuadCorners;
    g_VertexBuffer.resize(quads * kQuadIndices);
    for (size_t quad = 0; quad < quads; ++quad)
    {
        const auto* src = g_QuadStream.data() + quad * kQuadCorners;
        auto* dst = g_VertexBuffer.data() + quad * kQuadIndices;
        dst[0] = src[0];
        dst[1] = src[1];
        dst[2] = src[2];
        dst[3] = src[0];
        dst[4] = src[2];
        dst[5] = src[3];
    }
    g_Committed = g_VertexBuffer.size();
    g_QuadSize = 0;
}
}

void Begin(GLenum mode)
{
    // A pending IR run cannot outlive a program/texture/VAO change (BindState flushes first).
    // If all cached state still matches, neither rebinding nor recapturing the same key in End
    // changes anything. A uniform override inside Begin flushes the committed prefix normally.
    if (mode == GL_QUADS && g_Indexed && g_Committed && g_PendingKey.ps.useTexture == 1 &&
        MatchesRenderState(g_PendingKey.gl))
    {
        g_CurrentMode = mode;
        return;
    }

    // SetUseTexture also binds the shader and flushes dirty uniforms. Seventeen legacy sites
    // override texture use after Begin, so snapshot the final state in End, not here.
    PassthroughShader::Instance().SetUseTexture(true);

    bool indexed = mode == GL_QUADS && g_QuadIBO.IsValid();
    const auto topology = TopologyFor(mode);
    if (g_Committed)
    {
        // Strips must never acquire an extra connecting segment between separate Begin/End pairs.
        if (topology != g_PendingTopology || topology == RHI::Topology::LineStrip || CaptureKey() != g_PendingKey)
            Flush();
        else if (indexed != g_Indexed)
        {
            if (g_Indexed)
                ExpandPendingQuadPrefix();
            indexed = false;
        }
    }

    g_Indexed = indexed;
    g_CurrentMode = mode;
    g_QuadCount   = 0;  // GLP-29 2a
    g_FanCount    = 0;
    // g_CurrentVertex is deliberately NOT reset, unchanged from before: RenderJoints() sets colors
    // BEFORE Begin() and relies on them surviving (ZzzEffectJoint.cpp:7025-7061 -> :7066).
}

void Color4f(float r, float g, float b, float a)
{
    g_CurrentVertex.attributes.r = r;
    g_CurrentVertex.attributes.g = g;
    g_CurrentVertex.attributes.b = b;
    g_CurrentVertex.attributes.a = a;
}

void Color4ub(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    g_CurrentVertex.attributes.r = r / 255.0f;
    g_CurrentVertex.attributes.g = g / 255.0f;
    g_CurrentVertex.attributes.b = b / 255.0f;
    g_CurrentVertex.attributes.a = a / 255.0f;
}

void Color3f(float r, float g, float b)
{
    g_CurrentVertex.attributes.r = r;
    g_CurrentVertex.attributes.g = g;
    g_CurrentVertex.attributes.b = b;
    g_CurrentVertex.attributes.a = 1.0f;
}

void Color3fv(const float* c)
{
    if (!c)
        return;
    g_CurrentVertex.attributes.r = c[0];
    g_CurrentVertex.attributes.g = c[1];
    g_CurrentVertex.attributes.b = c[2];
    g_CurrentVertex.attributes.a = 1.0f;
}

void TexCoord2f(float u, float v)
{
    g_CurrentVertex.attributes.u = u;
    g_CurrentVertex.attributes.v = v;
}

void Vertex3f(float x, float y, float z)
{
    if (g_Indexed)
    {
        if (g_QuadSize == g_QuadStream.size())
            g_QuadStream.resize(g_QuadStream.size() * 2);
        auto& vertex = g_QuadStream[g_QuadSize++];
        vertex.x = x;
        vertex.y = y;
        vertex.z = z;
        vertex.attributes = g_CurrentVertex.attributes;
        return;
    }
    g_CurrentVertex.x = x;
    g_CurrentVertex.y = y;
    g_CurrentVertex.z = z;
    if (g_CurrentMode == GL_QUADS)
    {
        g_QuadTemp[g_QuadCount++] = g_CurrentVertex;
        if (g_QuadCount == 4)
        {
            // Decompose quad to 2 triangles: 0,1,2 and 0,2,3
            g_VertexBuffer.push_back(g_QuadTemp[0]);
            g_VertexBuffer.push_back(g_QuadTemp[1]);
            g_VertexBuffer.push_back(g_QuadTemp[2]);

            g_VertexBuffer.push_back(g_QuadTemp[0]);
            g_VertexBuffer.push_back(g_QuadTemp[2]);
            g_VertexBuffer.push_back(g_QuadTemp[3]);

            g_QuadCount = 0;  // GLP-29 2a -- index reset, was g_QuadTemp.clear()
        }
    }
    else if (g_CurrentMode == GL_TRIANGLE_FAN)
    {
        // Decompose fan to a triangle list: vertex i>=2 emits [first, prev, current] -- the
        // same winding a real GL_TRIANGLE_FAN produces.
        if (g_FanCount == 0)
        {
            g_FanFirst = g_CurrentVertex;
        }
        else if (g_FanCount == 1)
        {
            g_FanPrev = g_CurrentVertex;
        }
        else
        {
            g_VertexBuffer.push_back(g_FanFirst);
            g_VertexBuffer.push_back(g_FanPrev);
            g_VertexBuffer.push_back(g_CurrentVertex);
            g_FanPrev = g_CurrentVertex;
        }
        g_FanCount++;
    }
    else
    {
        g_VertexBuffer.push_back(g_CurrentVertex);
    }
}

void Vertex3fv(const float* p)
{
    if (!p)
        return;
    Vertex3f(p[0], p[1], p[2]);
}

void Vertex2f(float x, float y)
{
    Vertex3f(x, y, 0.0f);
}

void End()
{
    if (!g_VBO.IsValid())
    {
        g_VertexBuffer.clear();
        return;
    }
    const bool keepQuadKey = g_Indexed && g_Committed != 0;
    g_PendingTopology = TopologyFor(g_CurrentMode);
    if (g_Indexed)
    {
        g_QuadSize -= g_QuadSize % kQuadCorners;
        g_Committed = g_QuadSize;
    }
    else
    {
        // Trailing vertices of an incomplete primitive never join the next Begin.
        const size_t unit = g_PendingTopology == RHI::Topology::LineList ? 2 : 3;
        if (g_PendingTopology != RHI::Topology::LineStrip)
            g_VertexBuffer.resize(g_VertexBuffer.size() - g_VertexBuffer.size() % unit);
        else if (g_VertexBuffer.size() < 2)
            g_VertexBuffer.clear();
        g_Committed = g_VertexBuffer.size();
    }
    if (g_Committed && !keepQuadKey)
        g_PendingKey = CaptureKey();
}

namespace
{
FrameProfiler::Counter FlushCauseCounter(FlushCause cause)
{
    switch (cause)
    {
        case FlushCause::Texture:
            return FrameProfiler::Counter::IRBreakTexture;
        case FlushCause::Blend:
            return FrameProfiler::Counter::IRBreakBlend;
        case FlushCause::Depth:
            return FrameProfiler::Counter::IRBreakDepth;
        case FlushCause::Program:
            return FrameProfiler::Counter::IRBreakProgram;
        case FlushCause::Uniform:
            return FrameProfiler::Counter::IRBreakUniform;
        case FlushCause::Matrix:
            return FrameProfiler::Counter::IRBreakMatrix;
        case FlushCause::Draw:
            return FrameProfiler::Counter::IRBreakDraw;
        default:
            return FrameProfiler::Counter::IRBreakOther;
    }
}
}

namespace
{
void Submit(const IRVertex* vertices, size_t count, bool indexed)
{
    const size_t byteOffset = RHI::AppendBuffer(g_VBO, vertices, count * sizeof(IRVertex));
    if (indexed)
    {
        const bool useBaseVertex =
            RHI::GetCaps().drawElementsBaseVertex && (byteOffset % sizeof(IRVertex)) == 0 &&
            (byteOffset / sizeof(IRVertex)) <= static_cast<size_t>(INT32_MAX);
        RHI::BindVertexBuffer(g_VBO, RHI::VertexLayout::PosUvColor, useBaseVertex ? 0 : byteOffset);
        RHI::BindIndexBuffer(g_QuadIBO);
        const auto elements = static_cast<uint32_t>(count / kQuadCorners * kQuadIndices);
        if (useBaseVertex)
        {
            const auto baseVertex = static_cast<int32_t>(byteOffset / sizeof(IRVertex));
            RHI::DrawIndexedBaseVertex(RHI::Topology::TriangleList, elements, 0, baseVertex,
                                       RHI::IndexFormat::UInt16);
        }
        else
        {
            RHI::DrawIndexed(RHI::Topology::TriangleList, elements, 0, RHI::IndexFormat::UInt16);
        }
    }
    else
    {
        RHI::BindVertexBuffer(g_VBO, RHI::VertexLayout::PosUvColor, 0);
        const auto firstVertex = static_cast<uint32_t>(byteOffset / sizeof(IRVertex));
        RHI::Draw(g_PendingTopology, static_cast<uint32_t>(count), firstVertex);
    }
    FrameProfiler::CountSkip(FrameProfiler::Counter::IRDraws);
    FrameProfiler::CountSkip(FrameProfiler::Counter::IRVertices, static_cast<uint32_t>(count));
}
}

void Flush(FlushCause cause)
{
    const size_t count = g_Committed;
    if (!count)
        return;
    g_Committed = 0;  // The RHI calls back into Flush before a draw.
    FrameProfiler::CountSkip(FlushCauseCounter(cause));
    if (!g_Indexed)
    {
        Submit(g_VertexBuffer.data(), count, false);
        g_VertexBuffer.erase(g_VertexBuffer.begin(), g_VertexBuffer.begin() + count);
        return;
    }

    // Offsets are relative to this chunk's vertex attributes, not to vertex zero of the ring.
    for (size_t first = 0; first < count; first += kIndexedChunkVertices)
        Submit(g_QuadStream.data() + first, (std::min)(count - first, kIndexedChunkVertices), true);
    g_QuadSize -= count;
    if (g_QuadSize)
        std::memmove(g_QuadStream.data(), g_QuadStream.data() + count, g_QuadSize * sizeof(IRVertex));
}

}  // namespace IR
