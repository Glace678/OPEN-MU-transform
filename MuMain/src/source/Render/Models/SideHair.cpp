// SideHair.cpp: implementation of the CSideHair
//
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Render/Models/ShadowVolume.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "SideHair.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Core/RenderConfig.h"

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CSideHair::CSideHair() = default;

CSideHair::~CSideHair()
{
    Destroy();
}

namespace
{
constexpr int HairMesh = 1;

bool HasVisibleHair(const BMD* model, const OBJECT* object)
{
    return model != nullptr && object != nullptr && model->NumMeshs > HairMesh &&
           model->NumMeshs <= MAX_MESH && object->Alpha >= 0.01f &&
           object->HiddenMesh != -2 && object->BlendMesh != -2 && object->HiddenMesh != HairMesh &&
           object->BlendMesh != HairMesh;
}
}

void CSideHair::Create(vec3_t ppVertexTransformed[MAX_MESH][MAX_VERTICES], BMD* b, OBJECT* o, bool SkipTga)
{
    Clear();
    if (!HasVisibleHair(b, o) || b->IndexTexture == nullptr || b->Meshs == nullptr)
        return;
    const BITMAP_t* pTexture = Bitmaps.GetTexture(b->IndexTexture[HairMesh]);
    const bool      hasAlpha = (pTexture != nullptr && pTexture->Components == 4);
    if (SkipTga && hasAlpha)
        return;

    const vec3_t& refPos = (Hero != nullptr) ? Hero->Object.Position : o->Position;
    VectorSubtract(refPos, g_Camera.Position, m_vLight);
    VectorNormalize(m_vLight);
    const auto& mesh = b->Meshs[HairMesh];
    if (mesh.NumTriangles <= 0 || !mesh.Triangles || mesh.NumVertices <= 0 ||
        mesh.NumVertices > MAX_VERTICES || mesh.NumNormals <= 0 || mesh.NumNormals > MAX_VERTICES)
        return;
    DeterminateSilhouette(HairMesh, ppVertexTransformed, mesh);
}

void CSideHair::Destroy(void)
{
    Clear();
}

void CSideHair::Render(vec3_t ppVertexTransformed[MAX_MESH][MAX_VERTICES],
                       vec3_t ppLightTransformed[MAX_MESH][MAX_VERTICES])
{
    if (!ppVertexTransformed || !ppLightTransformed || m_iNumEdge <= 0)
        return;
    BindTexture(BITMAP_ROBE + 4);
    EnableAlphaBlendMinus();
    PassthroughShader::Instance().SetUseTexture(true);
    IR::Begin(GL_QUADS);
    IR::Color3f(1.f, 1.f, 1.f);
    const int edgeCount = std::min(m_iNumEdge, static_cast<int>(m_Edges.size()));
    for (int i = 0; i < edgeCount; ++i)
    {
        const auto& edge = m_Edges[i];
        if (!IsAddressableEdge(edge))
            continue;
        RenderLine(ppVertexTransformed[edge.m_nMesh][edge.m_nVertexIndex[0]],
                   ppVertexTransformed[edge.m_nMesh][edge.m_nVertexIndex[1]],
                   ppLightTransformed[edge.m_nMesh][edge.m_nNormalIndex[0]],
                   ppLightTransformed[edge.m_nMesh][edge.m_nNormalIndex[1]]);
    }
    IR::End();
}

void CSideHair::RenderLine(vec3_t v1, vec3_t v2, vec3_t c1, vec3_t c2)
{
    (void)c1;
    (void)c2;
    vec3_t p1, p2, d;

    VectorSubtract(v2, v1, d);
    const float fLength      = VectorLength(d);
    const float fTextureMove = (50.0f - fLength) * 0.5f / 50.0f;

    VectorCopy(v1, p1);
    VectorCopy(v2, p2);
    VectorSubtract(p2, p1, d);
    VectorScale(d, 0.1f, d);
    VectorSubtract(p1, d, p1);
    VectorAdd(p2, d, p2);

    const float fTextureV = static_cast<float>(rand() % 100) * 0.01f;
    vec3_t vOrtho;
    CrossProduct(m_vLight, d, vOrtho);
    VectorNormalize(vOrtho);
    VectorScale(vOrtho, 10.f, vOrtho);

    IR::TexCoord2f(0.f, 0.f + fTextureMove + fTextureV);
    IR::Vertex3f(p1[0] - vOrtho[0], p1[1] - vOrtho[1], p1[2] - vOrtho[2]);
    IR::TexCoord2f(0.f, 1.f - fTextureMove + fTextureV);
    IR::Vertex3f(p2[0] - vOrtho[0], p2[1] - vOrtho[1], p2[2] - vOrtho[2]);
    IR::TexCoord2f(1.f, 1.f - fTextureMove + fTextureV);
    IR::Vertex3f(p2[0] + vOrtho[0], p2[1] + vOrtho[1], p2[2] + vOrtho[2]);
    IR::TexCoord2f(1.f, 0.f + fTextureMove + fTextureV);
    IR::Vertex3f(p1[0] + vOrtho[0], p1[1] + vOrtho[1], p1[2] + vOrtho[2]);
}
