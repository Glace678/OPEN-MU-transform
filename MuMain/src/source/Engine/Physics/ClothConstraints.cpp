// 职责：球体采样、平方距离初筛与有序弹簧解算。
// 不变量：使用原版 25 Hz 的求解顺序；渲染采样不得改变模拟状态。
#include "stdafx.h"
#include "PhysicsManager.h"

CPhysicsCollision::CPhysicsCollision()
{
    Clear();
}

CPhysicsCollision::~CPhysicsCollision() {}

void CPhysicsCollision::Clear(void)
{
    Vector(0.0f, 0.0f, 0.0f, m_vCenterBeforeTransform);
    m_iBone = 0;
    Vector(0.0f, 0.0f, 0.0f, m_vCenter);
}

void CPhysicsCollision::SetPosition(float fXPos, float fYPos, float fZPos)
{
    m_vCenter[0] = fXPos;
    m_vCenter[1] = fYPos;
    m_vCenter[2] = fZPos;
}

void CPhysicsCollision::GetCenter(vec3_t vCenter)
{
    memcpy(vCenter, m_vCenter, sizeof(vec3_t));
}

void CPhysicsCollision::GetCenterBeforeTransform(vec3_t vCenter)
{
    memcpy(vCenter, m_vCenterBeforeTransform, sizeof(vec3_t));
}

void CPhysicsCollision::ProcessCollision(CPhysicsVertex* pVertex) {}

CPhysicsColSphere::CPhysicsColSphere()
{
    Clear();
}

CPhysicsColSphere::~CPhysicsColSphere() {}

void CPhysicsColSphere::Clear(void)
{
    CPhysicsCollision::Clear();
    m_fRadius = 0.0f;
}

void CPhysicsColSphere::Init(float fXPos, float fYPos, float fZPos, float fRadius, int iBone)
{
    m_vCenterBeforeTransform[0] = fXPos;
    m_vCenterBeforeTransform[1] = fYPos;
    m_vCenterBeforeTransform[2] = fZPos;
    m_fRadius                   = fRadius;
    m_iBone                     = iBone;
}

void CPhysicsColSphere::ProcessCollision(CPhysicsVertex* vertex)
{
    if (!(m_fRadius > 0.01f)) return;
    vec3_t delta;
    vertex->GetPosition(&delta);
    VectorSubtract(delta, m_vCenter, delta);
    const float squared = DotProduct(delta, delta);
    if (squared >= m_fRadius * m_fRadius) return;
    float distance = std::sqrt(squared);
    if (distance < 0.01f)
    {
        distance = 0.01f;
        Vector(distance, 0.f, 0.f, delta);
    }
    VectorScale(delta, (m_fRadius - distance) / distance, delta);
    vertex->AddOneTimeMove(delta);
}

void CPhysicsColSphere::SampleCenter(const float* world)
{
    m_priorSample = m_currentSample;
    std::copy_n(world, 3, m_currentSample.begin());
}

void CPhysicsColSphere::SnapSample()
{
    m_priorSample = m_currentSample;
    UseSample(1.f);
}

void CPhysicsColSphere::UseSample(float phase)
{
    for (int axis = 0; axis < 3; ++axis)
        m_vCenter[axis] = m_priorSample[axis] + (m_currentSample[axis] - m_priorSample[axis]) * phase;
}

void CPhysicsCloth::AddCollisionSphere(float x, float y, float z, float radius, int bone)
{
    if (!(radius > 0.f) || bone < 0 || bone >= MAX_BONES) return;
    auto& sphere = m_spheres.emplace_back();
    sphere.Init(x, y, z, radius, bone);
    if (!m_oOwner || !m_oOwner->BoneTransform || !Models) return;
    vec3_t local{z, -y, x};
    vec3_t world;
    Models[m_oOwner->Type].TransformPosition(m_oOwner->BoneTransform[bone], local, world, true);
    sphere.SampleCenter(world);
    sphere.SnapSample();
}

void CPhysicsCloth::SampleSpheres()
{
    if (!m_oOwner->BoneTransform || !Models) return;
    for (auto& sphere : m_spheres)
    {
        vec3_t original, world;
        sphere.GetCenterBeforeTransform(original);
        vec3_t local{original[2], -original[1], original[0]};
        Models[m_oOwner->Type].TransformPosition(m_oOwner->BoneTransform[sphere.GetBone()], local, world, true);
        sphere.SampleCenter(world);
    }
}

void CPhysicsCloth::ProcessCollision()
{
    if (m_spheres.empty()) return;
    for (auto& sphere : m_spheres)
        for (auto& vertex : m_pVertices)
            sphere.ProcessCollision(&vertex);
    for (auto& vertex : m_pVertices) vertex.DoOneTimeMove();
}

void CPhysicsCloth::ApplySpring(const St_PhysicsLink& link)
{
    if (!(link.m_byStyle & PLS_SPRING)) return;
    auto& first = m_pVertices[link.m_nVertices[0]];
    auto& second = m_pVertices[link.m_nVertices[1]];
    vec3_t force;
    const float squared = first.SeparationSquared(second, force);
    const float rest = link.m_fDistance[1];
    const float threshold = rest + 0.01f;
    if (squared <= threshold * threshold) return;
    const float distance = std::sqrt(squared);
    for (float& component : force)
    {
        component = (distance - rest) * component / distance;
        if (m_dwType & PCT_OPT_CORRECTEDFORCE) component *= rest / 32.f;
        if ((m_dwType & PCT_MASK_ELASTIC) == PCT_RUBBER) component *= 3.f;
        if ((m_dwType & PCT_MASK_ELASTIC_EXT) == PCT_ELASTIC_HALLOWEEN) component *= 2.f;
    }
    first.AddToForce(-force[0], -force[1], -force[2]);
    second.AddToForce(force[0], force[1], force[2]);
}

BOOL CPhysicsCloth::PreventFromStretching()
{
    ProcessCollision();
    for (const auto& link : m_pLink)
    {
        if (!(link.m_byStyle & PLS_LOOSEDISTANCE)) continue;
        auto& first = m_pVertices[link.m_nVertices[0]];
        first.AddOneTimeMoveToKeepLength(&m_pVertices[link.m_nVertices[1]], link.m_fDistance[1]);
    }
    // 老式自由网格没有网格行列；旧解算仅在规则格点执行此遍，保持相同约束次序。
    for (int index = 0; index < m_iNumHor * m_iNumVer; ++index) m_pVertices[index].DoOneTimeMove();
    for (auto& link : m_pLink)
    {
        const int second = link.m_nVertices[1];
        if (second < m_iNumHor || !(link.m_byStyle & PLS_STRICTDISTANCE)) continue;
        if (!m_pVertices[second].KeepLength(&m_pVertices[link.m_nVertices[0]], link.m_fDistance)) return FALSE;
    }
    return TRUE;
}
