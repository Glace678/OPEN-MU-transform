#pragma once

// Responsibility: Pure math and dirty-cache helpers for OrbitalCamera frustum builds.
// Entry points: ComputeOrbitalAngleTrig, ComputeOrbitalViewBasis, BuildOrbitalRotationMatrix,
//               and OrbitalFrustumCache (IsDirty / Store / Invalidate).
// Collaborators: Included by OrbitalCamera.{h,cpp} and standalone C++20 unit tests under
//                MuMain/tests/camera/ (kept free of OpenGL/Windows/stdafx dependencies).
// Invariants: Angle convention matches BeginOpengl() rotation order Ry(Angle[1]) * Rx(Angle[0]) * Rz(Angle[2]);
//             cache comparisons use a strict > epsilon threshold matching DefaultCamera::NeedsFrustumUpdate.

#include <cmath>

namespace OrbitalFrustumMath
{
constexpr float kPi                = 3.1415926535897932384626433832795029f;
constexpr float kDefaultCacheEps   = 0.01f;

struct OrbitalAngleTrig
{
    float sinPitch = 0.0f;
    float cosPitch = 1.0f;
    float sinRoll  = 0.0f;
    float cosRoll  = 1.0f;
    float sinYaw   = 0.0f;
    float cosYaw   = 1.0f;
};

struct OrbitalFrustumCacheInput
{
    float position[3]      = {0.0f, 0.0f, 0.0f};
    float angleDeg[3]      = {0.0f, 0.0f, 0.0f};
    float viewFarUnits     = 0.0f;
    float verticalFovDeg   = 0.0f;
    float aspectRatio      = 0.0f;
    float nearPlaneUnits   = 0.0f;
    float terrainCullUnits = 0.0f;
};

inline OrbitalAngleTrig ComputeOrbitalAngleTrig(const float angleDeg[3])
{
    const float pitchRad = angleDeg[0] * (kPi / 180.0f);
    const float rollRad  = angleDeg[1] * (kPi / 180.0f);
    const float yawRad   = angleDeg[2] * (kPi / 180.0f);

    OrbitalAngleTrig trig;
    trig.sinPitch = sinf(pitchRad);
    trig.cosPitch = cosf(pitchRad);
    trig.sinRoll  = sinf(rollRad);
    trig.cosRoll  = cosf(rollRad);
    trig.sinYaw   = sinf(yawRad);
    trig.cosYaw   = cosf(yawRad);
    return trig;
}

// Forward (view -Z) = -R[2][*], Up (view +Y) = R[1][*], where R = Ry(A1) * Rx(A0) * Rz(A2).
inline void ComputeOrbitalViewBasis(const OrbitalAngleTrig& trig, float outForward[3], float outUp[3])
{
    outForward[0] = trig.sinRoll * trig.cosYaw - trig.cosRoll * trig.sinPitch * trig.sinYaw;
    outForward[1] = -(trig.sinRoll * trig.sinYaw + trig.cosRoll * trig.sinPitch * trig.cosYaw);
    outForward[2] = -(trig.cosRoll * trig.cosPitch);

    outUp[0] = trig.cosPitch * trig.sinYaw;
    outUp[1] = trig.cosPitch * trig.cosYaw;
    outUp[2] = -trig.sinPitch;
}

// Builds the 3x4 rotation matrix R = Ry(A1) * Rx(A0) * Rz(A2) matching BeginOpengl().
inline void BuildOrbitalRotationMatrix(const OrbitalAngleTrig& trig, float outMatrix[3][4])
{
    outMatrix[0][0] = trig.cosRoll * trig.cosYaw + trig.sinRoll * trig.sinPitch * trig.sinYaw;
    outMatrix[0][1] = -trig.cosRoll * trig.sinYaw + trig.sinRoll * trig.sinPitch * trig.cosYaw;
    outMatrix[0][2] = trig.sinRoll * trig.cosPitch;
    outMatrix[0][3] = 0.0f;

    outMatrix[1][0] = trig.cosPitch * trig.sinYaw;
    outMatrix[1][1] = trig.cosPitch * trig.cosYaw;
    outMatrix[1][2] = -trig.sinPitch;
    outMatrix[1][3] = 0.0f;

    outMatrix[2][0] = -trig.sinRoll * trig.cosYaw + trig.cosRoll * trig.sinPitch * trig.sinYaw;
    outMatrix[2][1] = trig.sinRoll * trig.sinYaw + trig.cosRoll * trig.sinPitch * trig.cosYaw;
    outMatrix[2][2] = trig.cosRoll * trig.cosPitch;
    outMatrix[2][3] = 0.0f;
}

class OrbitalFrustumCache
{
public:
    bool IsDirty(const OrbitalFrustumCacheInput& current, float epsilon = kDefaultCacheEps) const
    {
        if (!m_bValid)
            return true;

        for (int axis = 0; axis < 3; ++axis)
        {
            if (!(fabsf(current.position[axis] - m_Last.position[axis]) <= epsilon))
                return true;
            if (!(fabsf(current.angleDeg[axis] - m_Last.angleDeg[axis]) <= epsilon))
                return true;
        }

        const bool projectionChanged = !(fabsf(current.viewFarUnits - m_Last.viewFarUnits) <= epsilon) ||
                                       !(fabsf(current.verticalFovDeg - m_Last.verticalFovDeg) <= epsilon) ||
                                       !(fabsf(current.aspectRatio - m_Last.aspectRatio) <= epsilon) ||
                                       !(fabsf(current.nearPlaneUnits - m_Last.nearPlaneUnits) <= epsilon) ||
                                       !(fabsf(current.terrainCullUnits - m_Last.terrainCullUnits) <= epsilon);
        return projectionChanged;
    }

    void Store(const OrbitalFrustumCacheInput& current)
    {
        m_Last   = current;
        m_bValid = true;
    }

    void Invalidate() { m_bValid = false; }

    bool IsValid() const { return m_bValid; }

private:
    OrbitalFrustumCacheInput m_Last{};
    bool                     m_bValid = false;
};
}  // namespace OrbitalFrustumMath
