// Standalone C++20 unit tests for OrbitalCamera frustum caching, trig reuse,
// build2DHull skipping, and mountDelta Z ordering.
//
// Build & run without OpenGL headers:
//   g++ -std=c++20 -O2 -Wall -Wextra -Werror -IMuMain/tests/camera/shims -IMuMain/src/source
//       MuMain/tests/camera/test_orbital_frustum_cache.cpp MuMain/src/source/Camera/Frustum.cpp
//       -o /tmp/test_orbital_frustum_cache && /tmp/test_orbital_frustum_cache

#include "stdafx.h"
#include "Camera/Frustum.h"
#include "Camera/OrbitalFrustumMath.h"

#include <cmath>
#include <cstring>
#include <iostream>

namespace
{
int g_failures = 0;

void ExpectTrue(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << "[FAIL] " << message << "\n";
        ++g_failures;
    }
}

bool FloatBitsEqual(float lhs, float rhs)
{
    return std::memcmp(&lhs, &rhs, sizeof(float)) == 0;
}

void BuildLegacyRotationMatrix(const float angleDeg[3], float outMatrix[3][4])
{
    const float a0 = angleDeg[0] * (Q_PI / 180.0f);
    const float a1 = angleDeg[1] * (Q_PI / 180.0f);
    const float a2 = angleDeg[2] * (Q_PI / 180.0f);
    const float s0 = sinf(a0), c0 = cosf(a0);
    const float s1 = sinf(a1), c1 = cosf(a1);
    const float s2 = sinf(a2), c2 = cosf(a2);

    outMatrix[0][0] = c1 * c2 + s1 * s0 * s2;
    outMatrix[0][1] = -c1 * s2 + s1 * s0 * c2;
    outMatrix[0][2] = s1 * c0;
    outMatrix[1][0] = c0 * s2;
    outMatrix[1][1] = c0 * c2;
    outMatrix[1][2] = -s0;
    outMatrix[2][0] = -s1 * c2 + c1 * s0 * s2;
    outMatrix[2][1] = s1 * s2 + c1 * s0 * c2;
    outMatrix[2][2] = c1 * c0;
    outMatrix[0][3] = outMatrix[1][3] = outMatrix[2][3] = 0.0f;
}

void TestBuildFromCameraSkips2DHullWhenDisabled()
{
    const float angleDeg[3] = {-48.5f, 0.0f, -45.0f};
    const auto  trig        = OrbitalFrustumMath::ComputeOrbitalAngleTrig(angleDeg);
    vec3_t      forward     = {};
    vec3_t      up          = {};
    OrbitalFrustumMath::ComputeOrbitalViewBasis(trig, forward, up);

    const vec3_t position         = {12000.0f, 14000.0f, 1150.0f};
    const float  verticalFovDeg   = 35.4f;
    const float  aspectRatio      = 16.0f / 9.0f;
    const float  nearDistUnits    = 20.0f;
    const float  farDistUnits     = 3800.0f;
    const float  terrainCullUnits = 5320.0f;

    Frustum fullFrustum;
    fullFrustum.BuildFromCamera(position, forward, up, verticalFovDeg, aspectRatio, nearDistUnits, farDistUnits,
                                terrainCullUnits, /*build2DHull=*/true);

    Frustum skippedHullFrustum;
    skippedHullFrustum.BuildFromCamera(position, forward, up, verticalFovDeg, aspectRatio, nearDistUnits, farDistUnits,
                                       terrainCullUnits, /*build2DHull=*/false);

    ExpectTrue(fullFrustum.Get2DCount() >= 3, "build2DHull=true should populate 2D hull");
    ExpectTrue(skippedHullFrustum.Get2DCount() == 0, "build2DHull=false should skip 2D hull work");

    for (int i = 0; i < 6; ++i)
    {
        const Frustum::Plane& expected = fullFrustum.GetPlanes()[i];
        const Frustum::Plane& actual   = skippedHullFrustum.GetPlanes()[i];
        ExpectTrue(FloatBitsEqual(expected.normal[0], actual.normal[0]) &&
                       FloatBitsEqual(expected.normal[1], actual.normal[1]) &&
                       FloatBitsEqual(expected.normal[2], actual.normal[2]) &&
                       FloatBitsEqual(expected.distance, actual.distance),
                   "build2DHull=false must produce identical 6 frustum planes");
    }

    for (int i = 0; i < 8; ++i)
    {
        const vec3_t& expected = fullFrustum.GetVertices()[i];
        const vec3_t& actual   = skippedHullFrustum.GetVertices()[i];
        ExpectTrue(FloatBitsEqual(expected[0], actual[0]) && FloatBitsEqual(expected[1], actual[1]) &&
                       FloatBitsEqual(expected[2], actual[2]),
                   "build2DHull=false must produce identical 8 frustum vertices");
    }

    const float customX[4] = {100.0f, 140.0f, 140.0f, 100.0f};
    const float customY[4] = {120.0f, 120.0f, 160.0f, 160.0f};
    skippedHullFrustum.SetCustom2DHull(customX, customY, 4);
    ExpectTrue(skippedHullFrustum.Get2DCount() == 4, "SetCustom2DHull should populate 2D hull after skipping");
    ExpectTrue(skippedHullFrustum.TestPoint2D(120.0f, 140.0f, 0.0f),
               "Point inside custom 2D hull should be visible");
}

void TestTrigReuseMatchesLegacyRotationMatrixBitExact()
{
    const float angleCases[][3] = {
        {-48.5f, 0.0f, -45.0f},
        {-84.5f, 12.25f, -75.0f},
        {23.75f, -18.5f, 137.25f},
        {-15.0f, 0.0f, 0.0f},
    };

    for (const auto& angleDeg : angleCases)
    {
        float legacyMatrix[3][4] = {};
        BuildLegacyRotationMatrix(angleDeg, legacyMatrix);

        const auto trig          = OrbitalFrustumMath::ComputeOrbitalAngleTrig(angleDeg);
        float      reusedMatrix[3][4] = {};
        OrbitalFrustumMath::BuildOrbitalRotationMatrix(trig, reusedMatrix);

        for (int row = 0; row < 3; ++row)
        {
            for (int col = 0; col < 4; ++col)
            {
                ExpectTrue(FloatBitsEqual(legacyMatrix[row][col], reusedMatrix[row][col]),
                           "Reused trig rotation matrix must be bit-exact with legacy formula");
            }
        }
    }
}

void TestOrbitalFrustumCacheDirtyAndCleanContracts()
{
    OrbitalFrustumMath::OrbitalFrustumCache      cache;
    OrbitalFrustumMath::OrbitalFrustumCacheInput base;
    base.position[0]      = 12000.0f;
    base.position[1]      = 14000.0f;
    base.position[2]      = 1150.0f;
    base.angleDeg[0]      = -48.5f;
    base.angleDeg[1]      = 0.0f;
    base.angleDeg[2]      = -45.0f;
    base.viewFarUnits     = 3800.0f;
    base.verticalFovDeg   = 35.4f;
    base.aspectRatio      = 1.7777778f;
    base.nearPlaneUnits   = 20.0f;
    base.terrainCullUnits = 5320.0f;

    ExpectTrue(cache.IsDirty(base), "Fresh cache must report dirty");
    cache.Store(base);
    ExpectTrue(!cache.IsDirty(base), "Identical inputs must report clean");

    // Sub-epsilon deltas stay clean.
    auto subEpsilon = base;
    subEpsilon.position[0] += 0.005f;
    subEpsilon.angleDeg[2] -= 0.005f;
    subEpsilon.viewFarUnits += 0.005f;
    ExpectTrue(!cache.IsDirty(subEpsilon), "Sub-epsilon changes must stay clean");

    // Changes above 0.01f on every tracked input must mark dirty.
    auto checkDirtyOn = [&](const auto& mutate, const char* label)
    {
        auto modified = base;
        mutate(modified);
        ExpectTrue(cache.IsDirty(modified), label);
    };

    checkDirtyOn([](auto& s) { s.position[0] += 0.02f; }, "Position X > 0.01 must mark dirty");
    checkDirtyOn([](auto& s) { s.position[2] += 30.0f; }, "mountDelta Z shift must mark dirty");
    checkDirtyOn([](auto& s) { s.angleDeg[0] += 0.02f; }, "Angle pitch > 0.01 must mark dirty");
    checkDirtyOn([](auto& s) { s.angleDeg[2] -= 0.02f; }, "Angle yaw > 0.01 must mark dirty");
    checkDirtyOn([](auto& s) { s.viewFarUnits += 0.02f; }, "ViewFar > 0.01 must mark dirty");
    checkDirtyOn([](auto& s) { s.verticalFovDeg += 0.02f; }, "FOV > 0.01 must mark dirty");
    checkDirtyOn([](auto& s) { s.aspectRatio += 0.02f; }, "AspectRatio > 0.01 must mark dirty");
    checkDirtyOn([](auto& s) { s.nearPlaneUnits += 0.02f; }, "NearPlane > 0.01 must mark dirty");
    checkDirtyOn([](auto& s) { s.terrainCullUnits += 0.02f; }, "TerrainCullRange > 0.01 must mark dirty");

    cache.Invalidate();
    ExpectTrue(cache.IsDirty(base), "Invalidated cache must report dirty on identical inputs");
}

void TestMountDeltaBeforeUpdateFrustumShiftsPlaneDistances()
{
    const float angleDeg[3] = {-48.5f, 0.0f, -45.0f};
    const auto  trig        = OrbitalFrustumMath::ComputeOrbitalAngleTrig(angleDeg);
    vec3_t      forward     = {};
    vec3_t      up          = {};
    OrbitalFrustumMath::ComputeOrbitalViewBasis(trig, forward, up);

    const float  mountDeltaUnits = 30.0f;
    const vec3_t basePos         = {12000.0f, 14000.0f, 1150.0f};
    const vec3_t mountedPos      = {basePos[0], basePos[1], basePos[2] + mountDeltaUnits};

    Frustum baseFrustum;
    baseFrustum.BuildFromCamera(basePos, forward, up, 35.4f, 16.0f / 9.0f, 20.0f, 3800.0f, 5320.0f, false);

    Frustum mountedFrustum;
    mountedFrustum.BuildFromCamera(mountedPos, forward, up, 35.4f, 16.0f / 9.0f, 20.0f, 3800.0f, 5320.0f, false);

    // Translating camera position by (0, 0, mountDelta) preserves all 6 plane normals
    // and shifts each plane's distance D by exactly -mountDelta * normal.z.
    for (int i = 0; i < 6; ++i)
    {
        const Frustum::Plane& basePlane    = baseFrustum.GetPlanes()[i];
        const Frustum::Plane& mountedPlane = mountedFrustum.GetPlanes()[i];

        ExpectTrue(fabsf(basePlane.normal[0] - mountedPlane.normal[0]) < 1e-5f &&
                       fabsf(basePlane.normal[1] - mountedPlane.normal[1]) < 1e-5f &&
                       fabsf(basePlane.normal[2] - mountedPlane.normal[2]) < 1e-5f,
                   "Mount Z translation must preserve plane normals");

        const float expectedDistDelta = -mountDeltaUnits * basePlane.normal[2];
        const float actualDistDelta   = mountedPlane.distance - basePlane.distance;
        ExpectTrue(fabsf(actualDistDelta - expectedDistDelta) < 1e-3f,
                   "Mount Z translation must shift frustum plane distance by exact -mountDelta * normal.z");
    }
}
}  // namespace

int main()
{
    TestBuildFromCameraSkips2DHullWhenDisabled();
    TestTrigReuseMatchesLegacyRotationMatrixBitExact();
    TestOrbitalFrustumCacheDirtyAndCleanContracts();
    TestMountDeltaBeforeUpdateFrustumShiftsPlaneDistances();

    if (g_failures == 0)
    {
        std::cout << "[PASS] All orbital frustum cache and mount-ordering contracts passed.\n";
        return 0;
    }

    std::cerr << "[FAIL] " << g_failures << " assertion(s) failed.\n";
    return 1;
}
