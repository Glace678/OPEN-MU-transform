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

float CPhysicsVertex::SeparationSquared(const CPhysicsVertex& other, float* delta) const
{
    VectorSubtract(m_vPos, other.m_vPos, delta);
    return DotProduct(delta, delta);
}

void CPhysicsVertex::AddToForce(float fXForce, float fYForce, float fZForce)
{
    m_vForce[0] += fXForce;
    m_vForce[1] += fYForce;
    m_vForce[2] += fZForce;
}

void CPhysicsVertex::Move(float fTime)
{
    if (PVS_FIXEDPOS & m_byState)
    {
        return;
    }

    for (int i = 0; i < 3; ++i)
    {
        m_vVel[i] += m_vForce[i] * s_fInvOfMass * fTime;
        m_vPos[i] += m_vVel[i] * fTime;
    }
}

void CPhysicsVertex::GetPosition(vec3_t* pPos)
{
    for (int i = 0; i < 3; ++i)
    {
        (*pPos)[i] = m_vPos[i];
    }
}

float CPhysicsVertex::GetDistance(CPhysicsVertex* other, vec3_t* delta)
{
    return std::sqrt(SeparationSquared(*other, *delta));
}

BOOL CPhysicsVertex::KeepLength(CPhysicsVertex* other, float* bounds)
{
    if (m_byState & PVS_FIXEDPOS) return TRUE;
    vec3_t delta;
    const float squared = SeparationSquared(*other, delta);
    const float safe = bounds[1] * 20.f;
    if (safe < 0.001f || squared > safe * safe) return FALSE;
    if (bounds[1] >= 0.001f && squared >= bounds[0] * bounds[0] && squared <= bounds[1] * bounds[1]) return TRUE;
    const float distance = (std::max)(0.001f, std::sqrt(squared));
    const float target = (std::clamp)(distance, bounds[0], bounds[1]);
    VectorScale(delta, (distance - target) / distance, delta);
    VectorSubtract(m_vPos, delta, m_vPos);
    return TRUE;
}

void CPhysicsVertex::AddOneTimeMoveToKeepLength(CPhysicsVertex* pVertex2, float fLength)
{
    vec3_t vDistance;
    float  fDistance = std::max<float>(0.001f, GetDistance(pVertex2, &vDistance));
    VectorScale(vDistance, (fDistance - fLength) * 0.5f / fDistance, vDistance);
    VectorSubtract(m_vOneTimeMove, vDistance, m_vOneTimeMove);
    VectorAdd(pVertex2->m_vOneTimeMove, vDistance, pVertex2->m_vOneTimeMove);
    m_iCountOneTimeMove++;
    pVertex2->m_iCountOneTimeMove++;
}

void CPhysicsVertex::DoOneTimeMove(void)
{
    if (PVS_FIXEDPOS & m_byState)
    {
        m_iCountOneTimeMove = 0;
        m_vOneTimeMove[0] = m_vOneTimeMove[1] = m_vOneTimeMove[2] = 0.0f;
        return;
    }

    if (m_iCountOneTimeMove > 0)
    {
        for (int i = 0; i < 3; ++i)
        {
            m_vOneTimeMove[i] /= (float)(m_iCountOneTimeMove);
        }
        VectorAdd(m_vPos, m_vOneTimeMove, m_vPos);
        m_vOneTimeMove[0] = m_vOneTimeMove[1] = m_vOneTimeMove[2] = 0.0f;
        m_iCountOneTimeMove                                       = 0;
    }
}

void CPhysicsVertex::AddOneTimeMove(vec3_t vMove)
{
    VectorAdd(m_vOneTimeMove, vMove, m_vOneTimeMove);
    m_iCountOneTimeMove++;
}
