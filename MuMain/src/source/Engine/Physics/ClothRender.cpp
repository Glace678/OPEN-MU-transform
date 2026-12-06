// 职责：绘制无光照格点，或向 BMD 提交插值顶点及平滑法线。
// 不变量：只操作自身布料或当前模型提交槽；不得覆盖其他实例的模拟状态。
#include "stdafx.h"
#include "PhysicsManager.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/BMDScalarSkin.h"

void CPhysicsCloth::SetGridMaterial()
{
    switch (m_dwType & PCT_MASK_DRAW)
    {
    case PCT_MASK_BLIT: DisableAlphaBlend(); break;
    case PCT_MASK_ALPHA: EnableAlphaTest(); break;
    case PCT_MASK_BLEND: EnableAlphaBlend(); break;
    }
}

void CPhysicsCloth::EmitClothLights(vec3_t* positions, vec3_t color)
{
    const float lum = sinf(static_cast<float>(WorldTime * 0.001f)) * 0.1f + 0.4f;
    int index = 0;
    for (int column = 0; column < m_iNumHor; ++column)
    {
        const float strength = lum * (m_iNumHor - column) / 5.f;
        vec3_t light{strength, strength, strength};
        for (int row = 0; row < m_iNumVer; ++row)
            CreateSprite(BITMAP_LIGHT, positions[index++], column * 0.2f + 0.4f, light, nullptr);
    }
    Vector(lum, lum, lum, color);
    glColor3f(lum, lum, lum);
    EnableAlphaBlend();
}

void CPhysicsCloth::Render(vec3_t* tint, int)
{
    if (!m_renderPositions) return;
    auto* positions = m_renderPositions.get();
    for (int index = 0; index < m_iNumVertices; ++index) GetPosition(index, &positions[index]);
    SetGridMaterial();
    vec3_t color{1.f, 1.f, 1.f};
    if (tint) { VectorCopy(*tint, color); }
    glColor3fv(color);
    if (m_dwType & PCT_MASK_LIGHT) EmitClothLights(positions, color);
    RenderFace(TRUE, m_iTexFront, positions, color);
    if ((m_dwType & PCT_MASK_DRAW) != PCT_MASK_BLEND || !(m_dwType & PCT_MASK_LIGHT))
        RenderFace(FALSE, m_iTexBack, positions, color);
}

void CPhysicsCloth::RenderFace(BOOL bFront, int iTexture, vec3_t* pvRenderPos, const float* color)
{
    BindTexture(iTexture);  //BITMAP_ROBE

    // 此立即绘制路径无光照法线属性；维持原材质，不引入假的逐点光照。
    auto EmitVertex = [&](int xVertex, int yVertex) {
        int     iVertex = m_iNumHor * yVertex + xVertex;
        vec3_t* pvPos   = &pvRenderPos[iVertex];
        IR::TexCoord2f((float)xVertex / (float)(m_iNumHor - 1),
                       std::min<float>(0.99f, (float)yVertex / (float)(m_iNumVer - 1)));
        IR::Vertex3f((*pvPos)[0], (*pvPos)[1], (*pvPos)[2]);
    };

    IR::Begin(GL_QUADS);
    IR::Color3fv(color);

    if (bFront)
    {
        for (int j = 0; j < m_iNumVer - 1; ++j)
        {
            for (int i = 0; i < m_iNumHor - 1; ++i)
            {
                EmitVertex(i, j);
                EmitVertex(i + 1, j);
                EmitVertex(i + 1, j + 1);
                EmitVertex(i, j + 1);
            }
        }
    }
    else
    {
        for (int j = 0; j < m_iNumVer - 1; ++j)
        {
            for (int i = 0; i < m_iNumHor - 1; ++i)
            {
                EmitVertex(i, j);
                EmitVertex(i, j + 1);
                EmitVertex(i + 1, j + 1);
                EmitVertex(i + 1, j);
            }
        }
    }

    IR::End();
}

void CPhysicsClothMesh::AllocateNormals()
{
    const auto& mesh = Models[m_iBMDType].Meshs[m_iMesh];
    const int count = (std::clamp)(static_cast<int>(mesh.NumNormals), 0, MAX_VERTICES);
    m_currentNormals.assign(count, {});
    m_previousNormals.resize(count);
    ComputeNormals();
    SnapNormals();
}

void CPhysicsClothMesh::SnapshotNormals() { SnapNormals(); }

void CPhysicsClothMesh::SnapNormals()
{
    std::copy(m_currentNormals.begin(), m_currentNormals.end(), m_previousNormals.begin());
}

void CPhysicsClothMesh::ComputeNormals()
{
    if (m_currentNormals.empty()) return;
    std::fill(m_currentNormals.begin(), m_currentNormals.end(), Point{});
    const auto& mesh = Models[m_iBMDType].Meshs[m_iMesh];
    for (int face = 0; face < mesh.NumTriangles; ++face)
    {
        const auto& tri = mesh.Triangles[face];
        vec3_t a, b, normal;
        const auto& first = m_pVertices[tri.VertexIndex[0]];
        m_pVertices[tri.VertexIndex[1]].SeparationSquared(first, a);
        m_pVertices[tri.VertexIndex[2]].SeparationSquared(first, b);
        CrossProduct(a, b, normal);
        for (int corner = 0; corner < 3; ++corner)
        {
            const int index = tri.NormalIndex[corner];
            if (index < 0 || static_cast<std::size_t>(index) >= m_currentNormals.size()) continue;
            auto& result = m_currentNormals[index];
            VectorAdd(result.data(), normal, result.data());
        }
    }
    for (auto& normal : m_currentNormals) VectorNormalize(normal.data());
}

void CPhysicsClothMesh::WriteNormals()
{
    auto& model = Models[m_iBMDType];
    model.EnsureCpuNormals(m_iMesh);
    const float alpha = m_clock.alpha();
    for (std::size_t index = 0; index < m_currentNormals.size(); ++index)
    {
        const auto& a = m_previousNormals[index];
        const auto& b = m_currentNormals[index];
        vec3_t blend;
        for (int axis = 0; axis < 3; ++axis)
            blend[axis] = a[axis] + (b[axis] - a[axis]) * alpha;
        if (VectorNormalize(blend) < 1.e-5f) continue;
        VectorCopy(blend, NormalTransform[m_iMesh][index]);
        IntensityTransform[m_iMesh][index] = model.m_LastLightEnable
            ? Render::Skeletal::ScalarSkin::Intensity(blend, model.m_LastLightPosition) : 1.f;
    }
}

void CPhysicsClothMesh::Render(vec3_t*, int)
{
    if (m_pVertices.empty()) return;
    for (int index = 0; index < m_iNumVertices; ++index)
        GetPosition(index, &VertexTransform[m_iMesh][index]);
    WriteNormals();
    Models[m_iBMDType].MarkCpuVerticesExternallyWritten(m_iMesh);
}
