// 职责：建立规则披风的格点、拓扑与骨骼固定行。
// 不变量：纵、横、两组斜边的顺序沿用原版，保持逐边投影结果。
#include "stdafx.h"
#include "PhysicsManager.h"

namespace
{
constexpr float shoulderRatio = 0.6f;

float Bow(int column, int columns)
{
    const float fraction = static_cast<float>(column) / (columns - 1);
    const float side = 2.f * std::abs(fraction - 0.5f);
    return 10.f * side * side;
}
}

CPhysicsCloth::CPhysicsCloth() { Clear(); }
CPhysicsCloth::~CPhysicsCloth() = default;

void CPhysicsCloth::Clear()
{
    m_oOwner = nullptr;
    m_iBone = m_iTexFront = m_iTexBack = 0;
    m_dwType = 0;
    m_fxPos = m_fyPos = m_fzPos = 0.f;
    m_fWidth = m_fHeight = m_fUnitWidth = m_fUnitHeight = 1.f;
    m_iNumHor = m_iNumVer = m_iNumVertices = m_iNumLink = 0;
    m_byWindMax = m_byWindMin = 1;
    m_pVertices.clear();
    m_pLink.clear();
    m_spheres.clear();
    m_pins.clear();
    m_renderPositions.reset();
    m_clock.reset();
}

void CPhysicsCloth::Destroy() { Clear(); }

void CPhysicsCloth::PrepareStorage(int vertices, int links)
{
    m_iNumVertices = vertices;
    m_iNumLink = links;
    m_pins.clear();
    m_pins.reserve(m_iNumHor > 0 ? m_iNumHor : vertices);
    m_pVertices.clear();
    m_pVertices.resize(vertices);
    m_pLink.resize(links);
    m_renderPositions = std::make_unique<vec3_t[]>(vertices);
    m_buildPins = true;
    m_pinCursor = 0;
}

BOOL CPhysicsCloth::Create(OBJECT* o, int bone, float x, float y, float z, int columns, int rows,
                           float width, float height, int front, int back, DWORD type)
{
    constexpr int maxIndex = std::numeric_limits<short>::max();
    if (!o || !Models || o->Type < 0 || o->Type >= MAX_MODELS || bone < 0 || bone >= MAX_BONES) return FALSE;
    if (columns < 2 || rows < 2 || columns > maxIndex / rows) return FALSE;
    m_oOwner = o;
    m_iBone = bone;
    m_iTexFront = front;
    m_iTexBack = back;
    m_dwType |= type;
    m_fxPos = x;
    m_fyPos = y;
    m_fzPos = z;
    m_fWidth = width;
    m_fHeight = height;
    m_iNumHor = columns;
    m_iNumVer = rows;
    m_fUnitWidth = width / (columns - 1);
    m_fUnitHeight = height / (rows - 1);
    PrepareStorage(rows * columns, 2 * ((columns - 1) * rows + (rows - 1) * columns));

    float matrix[3][4];
    AngleMatrix(o->Angle, matrix);
    if (o->BoneTransform)
        for (int axis = 0; axis < 3; ++axis) matrix[axis][3] = o->BoneTransform[bone][axis][3];
    SeedGrid(matrix);
    BuildGridLinks();
    SetFixedVertices(matrix);
    FinishCreation();
    return TRUE;
}

void CPhysicsCloth::GridPoint(int column, int row, float* local) const
{
    float width = m_fWidth;
    if ((m_dwType & PCT_MASK_SHAPE_EXT) == PCT_SHORT_SHOULDER)
        width *= shoulderRatio + (1.f - shoulderRatio) * row / (m_iNumVer - 1);
    const float unit = width / (m_iNumHor - 1);
    if ((m_dwType & PCT_MASK_SHAPE_EXT) == PCT_CYLINDER)
    {
        const float angle = static_cast<float>(column) / (m_iNumHor - 1) * Q_PI;
        Vector(unit * column, sinf(angle) * 100.f - 30.f, m_fUnitHeight * row, local);
    }
    else
    {
        Vector(unit * column - width * 0.5f, 20.f, -m_fUnitHeight * row, local);
    }
    if ((m_dwType & PCT_MASK_SHAPE) == PCT_CURVED) local[1] -= Bow(column, m_iNumHor);
    if ((m_dwType & PCT_MASK_SHAPE) == PCT_STICKED) local[1] = 0.f;
}

void CPhysicsCloth::SeedGrid(float matrix[3][4])
{
    for (int index = 0; index < m_iNumVertices; ++index)
    {
        vec3_t local, world;
        GridPoint(index % m_iNumHor, index / m_iNumHor, local);
        NotifyVertexPos(index, local);
        if (m_oOwner->BoneTransform) Models[m_oOwner->Type].TransformPosition(matrix, local, world, true);
        else { VectorCopy(local, world); }
        m_pVertices[index].Init(world[0], world[1], world[2]);
    }
}

void CPhysicsCloth::AddGridLink(int& index, int from, int to, BYTE style)
{
    vec3_t delta;
    const float rest = m_pVertices[from].GetDistance(&m_pVertices[to], &delta);
    SetLink(index++, from, to, rest * 0.8f, rest, style);
}

void CPhysicsCloth::BuildGridLinks()
{
    const bool rubber = (m_dwType & PCT_MASK_ELASTIC) == PCT_RUBBER;
    const BYTE vertical = rubber ? PLS_SPRING : PLS_SPRING | PLS_STRICTDISTANCE;
    const BYTE cross = rubber ? PLS_NORMAL : PLS_LOOSEDISTANCE;
    int count = 0;
    for (int vertex = 0; vertex < m_iNumVertices; ++vertex)
    {
        const int row = vertex / m_iNumHor;
        if (row + 1 < m_iNumVer) AddGridLink(count, vertex, vertex + m_iNumHor, vertical);
        if (vertex % m_iNumHor == m_iNumHor - 1) continue;
        AddGridLink(count, vertex, vertex + 1, PLS_SPRING | PLS_LOOSEDISTANCE);
        if (row + 1 < m_iNumVer) AddGridLink(count, vertex, vertex + m_iNumHor + 1, cross);
        if (row > 1) AddGridLink(count, vertex, vertex - m_iNumHor + 1, cross);
    }
    m_iNumLink = count;
    m_pLink.resize(count);
}

void CPhysicsCloth::SetFixedVertices(float matrix[3][4])
{
    const auto shape = m_dwType & PCT_MASK_SHAPE_EXT;
    const float width = shape == PCT_SHORT_SHOULDER ? m_fWidth * shoulderRatio : m_fWidth;
    const float unit = width / (m_iNumHor - 1);
    for (int index = 0; index < m_iNumHor; ++index)
    {
        vec3_t local{unit * index - 0.5f * width + m_fxPos, m_fyPos, m_fzPos};
        if (shape == PCT_CYLINDER)
            local[1] = sinf(static_cast<float>(index) / (m_iNumHor - 1) * Q_PI) * 130.f - 110.f;
        if ((m_dwType & PCT_MASK_SHAPE_EXT2) == PCT_SHAPE_HALLOWEEN)
        {
            local[0] += 5.f;
            local[1] += 10.f;
        }
        if ((m_dwType & PCT_MASK_SHAPE) == PCT_CURVED) local[1] -= Bow(index, m_iNumHor);
        vec3_t swizzled{local[2], -local[1], local[0]}, world;
        Models[m_oOwner->Type].TransformPosition(matrix, swizzled, world, true);
        RecordPin(index, world);
    }
}

void CPhysicsCloth::SetLink(int index, int a, int b, float minLength, float maxLength, BYTE style)
{
    m_pLink[index] = {{static_cast<short>(a), static_cast<short>(b)}, {minLength, maxLength}, style};
}
