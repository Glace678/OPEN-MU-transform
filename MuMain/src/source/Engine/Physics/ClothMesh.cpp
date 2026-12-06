// 职责：建立 BMD 自由网格或程序格点映射与固定点采样。
// 不变量：只操作自身布料或当前模型提交槽；不得覆盖其他实例的模拟状态。
#include "stdafx.h"
#include "PhysicsManager.h"

CPhysicsClothMesh::CPhysicsClothMesh() : m_iMesh(0), m_iBoneForFixed(0), m_iBMDType(0) {}
CPhysicsClothMesh::~CPhysicsClothMesh() = default;
void CPhysicsClothMesh::Clear() { CPhysicsCloth::Destroy(); }

namespace
{
bool ValidMesh(int model, int index)
{
    return Models && model >= 0 && model < MAX_MODELS && index >= 0 && index < MAX_MESH
        && index < Models[model].NumMeshs && Models[model].Meshs;
}

bool ValidTriangles(const Mesh_t& mesh)
{
    if (!mesh.Vertices || !mesh.Triangles || mesh.NumVertices <= 0 || mesh.NumVertices > MAX_VERTICES) return false;
    for (int face = 0; face < mesh.NumTriangles; ++face)
        for (int corner = 0; corner < 3; ++corner)
            if (mesh.Triangles[face].VertexIndex[corner] < 0 ||
                mesh.Triangles[face].VertexIndex[corner] >= mesh.NumVertices) return false;
    return true;
}
}

BOOL CPhysicsClothMesh::Create(OBJECT* owner, int index, int bone, DWORD type, int model)
{
    if (!owner || bone < 0 || bone >= MAX_BONES) return FALSE;
    m_iBMDType = model == -1 ? owner->Type : model;
    if (!ValidMesh(m_iBMDType, index) || owner->Type < 0 || owner->Type >= MAX_MODELS) return FALSE;
    auto& bmd = Models[m_iBMDType];
    auto& mesh = bmd.Meshs[index];
    if (!ValidTriangles(mesh)) return FALSE;
    m_oOwner = owner;
    m_iMesh = index;
    m_iBone = bone;
    m_dwType = type;
    m_iNumHor = m_iNumVer = 0;
    PrepareStorage(mesh.NumVertices, mesh.NumTriangles * 6);
    bmd.EnsureCpuVertices(index);
    for (int i = 0; i < m_iNumVertices; ++i)
    {
        const auto* world = VertexTransform[index][i];
        m_pVertices[i].Init(world[0], world[1], world[2]);
        if (mesh.Vertices[i].Node == bone) RecordPin(i, world);
    }
    BuildMeshLinks(mesh);
    FinishCreation();
    AllocateNormals();
    return TRUE;
}

void CPhysicsClothMesh::BuildMeshLinks(Mesh_t& mesh)
{
    int count = 0;
    for (int triangle = 0; triangle < mesh.NumTriangles; ++triangle)
        for (int corner = 0; corner < 3; ++corner)
            AddMeshEdge(mesh, mesh.Triangles[triangle], corner, count);
    m_iNumLink = count;
    m_pLink.resize(count);
}

void CPhysicsClothMesh::AddMeshEdge(Mesh_t& mesh, const Triangle_t& face, int corner, int& count)
{
    const int a = face.VertexIndex[corner];
    const int b = face.VertexIndex[(corner + 1) % 3];
    const int c = face.VertexIndex[(corner + 2) % 3];
    vec3_t delta;
    const float rest = m_pVertices[a].GetDistance(&m_pVertices[b], &delta);
    const auto style = std::abs(delta[0]) > 10.f ? PLS_LOOSEDISTANCE : PLS_STRICTDISTANCE;
    SetLink(count++, a, b, rest * 0.5f, rest, PLS_SPRING | style);
    const int other = FindMatchVertex(&mesh, a, b, c);
    if (other <= 0) return;
    const float diagonal = m_pVertices[c].GetDistance(&m_pVertices[other], &delta);
    if (diagonal < rest * 1.2f && !FindInLink(count, c, other))
        SetLink(count++, c, other, diagonal * 0.5f, diagonal, PLS_SPRING | style);
}

bool CPhysicsClothMesh::CanMapGrid(const Mesh_t& mesh, int columns, int rows) const
{
    if (columns < 2 || rows < 2 || columns > MAX_VERTICES / rows) return false;
    const int points = columns * rows;
    return mesh.Vertices && mesh.Triangles && mesh.TexCoords && mesh.NumNormals > 0
        && mesh.NumVertices >= points && mesh.NumTexCoords >= points
        && mesh.NumTriangles <= (columns - 1) * (rows - 1) * 2;
}

BOOL CPhysicsClothMesh::Create(OBJECT* o, int index, int bone, float x, float y, float z, int columns, int rows,
                               float width, float height, int front, int back, DWORD type, int model)
{
    if (!o) return FALSE;
    m_iBMDType = model == -1 ? o->Type : model;
    if (!ValidMesh(m_iBMDType, index)) return FALSE;
    auto& mesh = Models[m_iBMDType].Meshs[index];
    if (!CanMapGrid(mesh, columns, rows)) return FALSE;
    m_iMesh = index;
    m_dwType = PCT_OPT_MESHPROG;
    if (!CPhysicsCloth::Create(o, bone, x, y, z, columns, rows, width, height, front, back, type)) return FALSE;

    constexpr int xs[] = {0, 1, 0, 1, 1, 0};
    constexpr int ys[] = {0, 0, 1, 0, 1, 1};
    for (int face = 0; face < mesh.NumTriangles; ++face)
    {
        const int cellX = (face / 2) % (columns - 1);
        const int cellY = (face / 2) / (columns - 1);
        auto& tri = mesh.Triangles[face];
        for (int corner = 0; corner < 3; ++corner)
        {
            const int side = (face % 2) * 3 + corner;
            const int col = xs[side] + cellX;
            const int row = ys[side] + cellY;
            const int point = row * columns + col;
            tri.VertexIndex[corner] = tri.TexCoordIndex[corner] = static_cast<short>(point);
            tri.NormalIndex[corner] = (col * mesh.NumNormals / columns + row * mesh.NumNormals / rows) / 3;
            mesh.TexCoords[point] = {static_cast<float>(col) / (columns - 1), static_cast<float>(row) / (rows - 1)};
        }
    }
    AllocateNormals();
    return TRUE;
}

int CPhysicsClothMesh::FindMatchVertex(Mesh_t* pMesh, int iV1, int iV2, int iV3)
{
    for (int iTri = 0; iTri < pMesh->NumTriangles; iTri++)
    {
        Triangle_t* tp = &pMesh->Triangles[iTri];
        for (int i = 0; i < 3; ++i)
        {
            int iVcompare1 = tp->VertexIndex[i];
            int iVcompare2 = tp->VertexIndex[(i + 1) % 3];
            int iVcompare3 = tp->VertexIndex[(i + 2) % 3];
            if (iV1 == iVcompare2 && iV2 == iVcompare1 && iV3 != iVcompare3)
            {
                return (iVcompare3);
            }
        }
    }

    return (-1);
}

BOOL CPhysicsClothMesh::FindInLink(int iCount, int iV1, int iV2)
{
    for (int iLink = 0; iLink < iCount; ++iLink)
    {
        if (m_pLink[iLink].m_nVertices[0] == iV1 && m_pLink[iLink].m_nVertices[1] == iV2)
        {
            return (TRUE);
        }
    }

    return (FALSE);
}

void CPhysicsClothMesh::SetFixedVertices(float matrix[3][4])
{
    if (m_dwType & PCT_OPT_MESHPROG)
    {
        CPhysicsCloth::SetFixedVertices(matrix);
        return;
    }
    Models[m_iBMDType].EnsureCpuVertices(m_iMesh);
    for (const auto& pin : m_pins) RecordPin(pin.index, VertexTransform[m_iMesh][pin.index]);
}

void CPhysicsClothMesh::NotifyVertexPos(int index, vec3_t local)
{
    if (!(m_dwType & PCT_OPT_MESHPROG)) return;
    auto& vertex = Models[m_iBMDType].Meshs[m_iMesh].Vertices[index];
    Vector(local[2], -local[1], local[0], vertex.Position);
    vertex.Node = m_iBone;
}

void CPhysicsClothMesh::InitForces()
{
    if (m_dwType & PCT_OPT_MESHPROG)
    {
        CPhysicsCloth::InitForces();
        return;
    }
    const auto seed = static_cast<unsigned>((static_cast<std::uint64_t>(m_stepMs / 400.) * 101u) % m_iNumVertices);
    for (auto& vertex : m_pVertices) vertex.UpdateForce(seed % 10u, m_dwType, m_field);
}
