// 职责：接收世界时间和骨骼样本，在 40 ms 边界执行整组传统求解子步。
// 不变量：每个刻只拍摄一次历史；阴影/重复绘制不走时，瞬移或倒带不混合旧位置。
#include "stdafx.h"
#include "PhysicsManager.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "World/MapInfra/MapManager.h"

namespace
{
unsigned Draw(unsigned& state, unsigned range)
{
    state = state * 1664525u + 1013904223u;
    return (state >> 8) % (std::max)(range, 1u);
}

float SquaredOffset(const float* a, const float* b)
{
    vec3_t delta;
    VectorSubtract(a, b, delta);
    return DotProduct(delta, delta);
}
}

void CPhysicsCloth::FinishCreation()
{
    m_buildPins = false;
    m_frameMs = WorldTime;
    m_clock.align(WorldTime * 0.001);
    m_lastMap = gMapManager.WorldActive;
    m_teleport = m_oOwner->Teleport;
    m_lastYaw = m_frameYaw = m_oOwner->Angle[2];
    std::copy_n(m_oOwner->Position, 3, m_lastOwner.begin());
    m_random = 1u + static_cast<unsigned>(m_oOwner->Type) * 31u + static_cast<unsigned>(m_iBone);
    m_random ^= static_cast<unsigned>(m_clock.tick()) + static_cast<unsigned>(m_iTexFront) * 131u;
    for (auto& vertex : m_pVertices) vertex.Snapshot();
}

void CPhysicsCloth::RecordPin(int index, const float* world)
{
    Point position{world[0], world[1], world[2]};
    if (m_buildPins)
    {
        m_pins.push_back({index, position, position});
        m_pVertices[index].Init(world[0], world[1], world[2], TRUE);
        return;
    }
    if (m_pinCursor >= m_pins.size()) return;
    auto& pin = m_pins[m_pinCursor++];
    pin.previous = pin.current;
    pin.current = position;
}

void CPhysicsCloth::CaptureFrame()
{
    m_pinCursor = 0;
    m_lastYaw = m_frameYaw;
    m_frameYaw = m_oOwner->Angle[2];
    if (m_oOwner->BoneTransform) SetFixedVertices(m_oOwner->BoneTransform[m_iBone]);
    SampleSpheres();
}

void CPhysicsCloth::ApplyPins(float phase)
{
    for (auto& pin : m_pins)
    {
        vec3_t position;
        for (int axis = 0; axis < 3; ++axis)
            position[axis] = pin.previous[axis] + (pin.current[axis] - pin.previous[axis]) * phase;
        m_pVertices[pin.index].Init(position[0], position[1], position[2], TRUE);
    }
}

void CPhysicsCloth::ResetPose()
{
    vec3_t delta;
    VectorSubtract(m_oOwner->Position, m_lastOwner.data(), delta);
    if (!m_pins.empty() && m_oOwner->BoneTransform)
    {
        const auto& first = m_pins.front();
        VectorSubtract(first.current.data(), first.previous.data(), delta);
    }
    for (auto& vertex : m_pVertices) vertex.Rebase(delta);
    for (auto& pin : m_pins) pin.previous = pin.current;
    for (auto& sphere : m_spheres) sphere.SnapSample();
    ApplyPins(1.f);
    for (auto& vertex : m_pVertices) vertex.Snapshot();
    m_clock.align(WorldTime * 0.001);
    ComputeNormals();
    SnapNormals();
}

void CPhysicsCloth::SampleWind(mu::physics::FixedStep::Tick tick, float yaw)
{
    m_fWind = CPhysicsManager::WindAt(tick);
    if ((m_dwType & PCT_MASK_ELASTIC) == PCT_RUBBER2)
        m_fWind = (Draw(m_random, m_byWindMax) + m_byWindMin) / 100.f;
    else if (m_lastMap == 55)
        m_fWind = (Draw(m_random, 40) + 10) / 50.f;
    if ((m_dwType & PCT_MASK_SHAPE_EXT) == PCT_CYLINDER) m_fWind = (Draw(m_random, 10) + 25) / 50.f;
    const float angle = (180.f + yaw) * Q_PI / 180.f;
    m_field.wind[0] = m_fWind * sinf(angle);
    m_field.wind[1] = -m_fWind * cosf(angle);
    m_field.wind[2] = CPhysicsManager::s_vWind[2];
    m_field.strength = m_fWind;
}

BOOL CPhysicsCloth::Move2(float stepSeconds, int substeps)
{
    if (!m_oOwner || m_pVertices.empty()) return FALSE;
    if (!std::isfinite(WorldTime) || WorldTime < 0.) return TRUE;
    const double delta = WorldTime - m_frameMs;
    constexpr float teleportDistance = 300.f;
    const bool snapped = m_lastMap != gMapManager.WorldActive || delta < 0.
        || (m_oOwner->Teleport && !m_teleport)
        || SquaredOffset(m_oOwner->Position, m_lastOwner.data()) > teleportDistance * teleportDistance;
    if (!snapped && delta == 0.) return TRUE;
    CaptureFrame();
    m_lastMap = gMapManager.WorldActive;
    m_teleport = m_oOwner->Teleport;
    if (snapped) ResetPose();
    bool valid = true;
    if (!snapped)
    {
        m_clock.advance(delta * 0.001, [&](auto tick) {
            if (!valid) return;
            m_stepMs = mu::physics::FixedStep::milliseconds(tick);
            m_pinPhase = static_cast<float>((std::clamp)((m_stepMs - m_frameMs) / delta, 0., 1.));
            for (auto& sphere : m_spheres) sphere.UseSample(m_pinPhase);
            const float yaw = m_lastYaw + std::remainder(m_frameYaw - m_lastYaw, 360.f) * m_pinPhase;
            m_field.wave = sinf(static_cast<float>(m_stepMs * 0.003f));
            for (auto& vertex : m_pVertices) vertex.Snapshot();
            SnapshotNormals();
            // 五个 5 ms 子步是客户端 25 Hz 原版参数，并非把 40 ms 等分。
            for (int sub = 0; sub < substeps && valid; ++sub)
            {
                SampleWind(tick, yaw);
                MoveVertices(stepSeconds);
                valid = PreventFromStretching() != FALSE;
            }
            ComputeNormals();
        });
    }
    m_frameMs = WorldTime;
    std::copy_n(m_oOwner->Position, 3, m_lastOwner.begin());
    return valid;
}

BOOL CPhysicsCloth::Move(float seconds) { return Move2(seconds, 1); }

void CPhysicsCloth::MoveVertices(float seconds)
{
    InitForces();
    for (const auto& link : m_pLink) ApplySpring(link);
    ApplyPins(m_pinPhase);
    for (auto& vertex : m_pVertices) vertex.Move(seconds);
}

void CPhysicsCloth::InitForces()
{
    const auto seed = static_cast<int>((static_cast<std::uint64_t>(m_stepMs / 400.) * 101u) % m_iNumVertices);
    const int row = seed / m_iNumHor;
    const int column = seed % m_iNumHor;
    for (int index = 0; index < m_iNumVertices; ++index)
    {
        const int distance = std::abs(column - index % m_iNumHor) + std::abs(row - index / m_iNumHor);
        m_pVertices[index].UpdateForce(distance, m_dwType, m_field);
    }
}

void CPhysicsCloth::GetPosition(int index, vec3_t* position)
{
    m_pVertices[index].ReadInterpolated(m_clock.alpha(), *position);
}

void CPhysicsCloth::GetSimulationState(int index, vec3_t& position, vec3_t& velocity)
{
    m_pVertices[index].GetPosition(&position);
    m_pVertices[index].ReadVelocity(velocity);
}
