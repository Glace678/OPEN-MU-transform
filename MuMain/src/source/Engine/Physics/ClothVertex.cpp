// 职责：点力、积分、投影和历史采样。
// 不变量：使用原版 25 Hz 的求解顺序；渲染采样不得改变模拟状态。
#include "stdafx.h"
#include "PhysicsManager.h"
#include "Render/Textures/ZzzOpenglUtil.h"

float CPhysicsVertex::s_Gravity    = 9.8f;
float CPhysicsVertex::s_fMass      = 0.0025f;
float CPhysicsVertex::s_fInvOfMass = 400.0f;

CPhysicsVertex::CPhysicsVertex()
{
    Clear();
}

CPhysicsVertex::~CPhysicsVertex() {}

void CPhysicsVertex::Clear(void)
{
    m_iCountOneTimeMove = 0;
    for (int i = 0; i < 3; ++i)
    {
        m_vForce[i] = m_vVel[i] = m_vPos[i] = m_vOneTimeMove[i] = 0.0f;
    }
    m_byState = PVS_NORMAL;
}

void CPhysicsVertex::Init(float fXPos, float fYPos, float fZPos, BOOL bFixed)
{
    m_vPos[0] = fXPos;
    m_vPos[1] = fYPos;
    m_vPos[2] = fZPos;
    if (bFixed)
    {
        m_byState |= PVS_FIXEDPOS;
    }
}

void CPhysicsVertex::UpdateForce(unsigned key, DWORD type, float wind)
{
    ClothField field{};
    VectorCopy(CPhysicsManager::s_vWind, field.wind);
    field.strength = wind;
    field.wave = sinf(static_cast<float>(WorldTime * 0.003f));
    UpdateForce(key, type, field);
}

void CPhysicsVertex::UpdateForce(unsigned key, DWORD type, const ClothField& field)
{
    if (m_byState & PVS_FIXEDPOS)
    {
        Vector(0.f, 0.f, 0.f, m_vForce);
        return;
    }
    const float gust = key < 5 ? static_cast<float>((std::min)(4U, 5U - key) + 2) : 0.f;
    for (int axis = 0; axis < 3; ++axis)
    {
#ifdef DISABLE_WIND
        m_vForce[axis] = -m_vVel[axis] * 0.01f;
#else
        m_vForce[axis] = gust * field.wind[axis] - m_vVel[axis] * 0.01f;
#endif
    }
    const float wind = field.strength;
    if ((type & PCT_MASK_ELASTIC) == PCT_RUBBER) m_vForce[2] += gust * (wind + 0.1f);
    if ((type & PCT_MASK_ELASTIC) == PCT_RUBBER2) m_vForce[2] += gust * wind;
    switch (type & PCT_MASK_ELASTIC_EXT)
    {
    case PCT_ELASTIC_HALLOWEEN:
        m_vForce[0] -= gust * wind * 0.5f;
        m_vForce[2] += gust * (wind + 0.1f) * 0.5f * field.wave * 5.f;
        m_vForce[2] -= s_Gravity * s_fMass * 50.f;
        break;
    case PCT_ELASTIC_RAGE_L: m_vForce[0] -= gust * wind * 0.8f; break;
    case PCT_ELASTIC_RAGE_R: m_vForce[0] += gust * wind * 0.8f; break;
    }
    const float weight = (type & PCT_MASK_WEIGHT) == PCT_HEAVY ? 180.f : 100.f;
    m_vForce[2] -= s_Gravity * s_fMass * weight;
}

void CPhysicsVertex::Snapshot()
{
    VectorCopy(m_vPos, m_previous);
}

void CPhysicsVertex::Rebase(const float* offset)
{
    VectorAdd(m_vPos, offset, m_vPos);
    Vector(0.f, 0.f, 0.f, m_vVel);
    Vector(0.f, 0.f, 0.f, m_vOneTimeMove);
    m_iCountOneTimeMove = 0;
    Snapshot();
}

void CPhysicsVertex::ReadInterpolated(float alpha, float* out) const
{
    for (int i = 0; i < 3; ++i)
        out[i] = m_previous[i] + (m_vPos[i] - m_previous[i]) * alpha;
}

void CPhysicsVertex::ReadVelocity(float* out) const
{
    VectorCopy(m_vVel, out);
}

void CPhysicsCloth::InitForces()
{
    const auto seed = static_cast<int>((static_cast<std::uint64_t>(m_stepMs / 400.) * 101u) % m_iNumVertices);
    const int row = seed / m_iNumHor;
    const int column = seed % m_iNumHor;
    int index = 0;
    for (int y = 0; y < m_iNumVer; ++y)
    {
        const int rowDistance = std::abs(row - y);
        for (int x = 0; x < m_iNumHor; ++x)
            m_pVertices[index++].UpdateForce(rowDistance + std::abs(column - x), m_dwType, m_field);
    }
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
