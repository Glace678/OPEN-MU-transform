// Responsibility: C++20 doctest unit tests for OrbitalCamera frustum caching, trig reuse,
// build2DHull skipping, and mountDelta Z ordering.
// Entry point: doctest TEST_CASE entries registered in MuMain/tests/camera/CMakeLists.txt.
// Collaborators: Camera/Frustum.h, Camera/Frustum.cpp, and Camera/OrbitalFrustumMath.h.
// Invariants: build2DHull=false preserves all 6 planes/8 vertices and resets 2D hull count;
// cache marks NaN or delta > epsilon dirty; reused trig rotation matrix matches BeginOpengl bit-exact.

#include "doctest.h"

#include "stdafx.h"
#include "Camera/Frustum.h"
#include "Camera/OrbitalFrustumMath.h"

#include <cfloat>
#include <cmath>
#include <cstring>
#include <limits>

namespace
{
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
}  // namespace

TEST_CASE("Frustum::BuildFromCamera skips and clears 2D hull when disabled")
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

    CHECK(fullFrustum.Get2DCount() >= 3);
    CHECK(skippedHullFrustum.Get2DCount() == 0);

    for (int i = 0; i < 6; ++i)
    {
        const Frustum::Plane& expected = fullFrustum.GetPlanes()[i];
        const Frustum::Plane& actual   = skippedHullFrustum.GetPlanes()[i];
        CHECK(FloatBitsEqual(expected.normal[0], actual.normal[0]));
        CHECK(FloatBitsEqual(expected.normal[1], actual.normal[1]));
        CHECK(FloatBitsEqual(expected.normal[2], actual.normal[2]));
        CHECK(FloatBitsEqual(expected.distance, actual.distance));
    }

    for (int i = 0; i < 8; ++i)
    {
        const vec3_t& expected = fullFrustum.GetVertices()[i];
        const vec3_t& actual   = skippedHullFrustum.GetVertices()[i];
        CHECK(FloatBitsEqual(expected[0], actual[0]));
        CHECK(FloatBitsEqual(expected[1], actual[1]));
        CHECK(FloatBitsEqual(expected[2], actual[2]));
    }

    const float customX[4] = {100.0f, 140.0f, 140.0f, 100.0f};
    const float customY[4] = {120.0f, 120.0f, 160.0f, 160.0f};
    skippedHullFrustum.SetCustom2DHull(customX, customY, 4);
    CHECK(skippedHullFrustum.Get2DCount() == 4);
    CHECK(skippedHullFrustum.TestPoint2D(120.0f, 140.0f, 0.0f));

    // Rebuilding with build2DHull=false clears stale 2D hull count.
    skippedHullFrustum.BuildFromCamera(position, forward, up, verticalFovDeg, aspectRatio, nearDistUnits, farDistUnits,
                                       terrainCullUnits, /*build2DHull=*/false);
    CHECK(skippedHullFrustum.Get2DCount() == 0);
}

TEST_CASE("OrbitalFrustumMath trig reuse matches legacy BeginOpengl rotation matrix bit-exact")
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

        const auto trig               = OrbitalFrustumMath::ComputeOrbitalAngleTrig(angleDeg);
        float      reusedMatrix[3][4] = {};
        OrbitalFrustumMath::BuildOrbitalRotationMatrix(trig, reusedMatrix);

        for (int row = 0; row < 3; ++row)
        {
            for (int col = 0; col < 4; ++col)
            {
#if defined(FLT_EVAL_METHOD) && FLT_EVAL_METHOD != 0
                // x87 80-bit intermediates (i686) round differently when trig terms
                // are spilled into 32-bit OrbitalAngleTrig fields vs kept in registers.
                CHECK(fabsf(legacyMatrix[row][col] - reusedMatrix[row][col]) <= 1e-6f);
#else
                CHECK(FloatBitsEqual(legacyMatrix[row][col], reusedMatrix[row][col]));
#endif
            }
        }
    }
}

TEST_CASE("OrbitalFrustumCache tracks dirty, clean, NaN, and invalidated states")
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

    CHECK(cache.IsDirty(base));
    cache.Store(base);
    CHECK_FALSE(cache.IsDirty(base));

    auto subEpsilon = base;
    subEpsilon.position[0] += 0.005f;
    subEpsilon.angleDeg[2] -= 0.005f;
    subEpsilon.viewFarUnits += 0.005f;
    CHECK_FALSE(cache.IsDirty(subEpsilon));

    auto checkDirtyOn = [&](const auto& mutate)
    {
        auto modified = base;
        mutate(modified);
        CHECK(cache.IsDirty(modified));
    };

    checkDirtyOn([](auto& s) { s.position[0] += 0.02f; });
    checkDirtyOn([](auto& s) { s.position[2] += 30.0f; });
    checkDirtyOn([](auto& s) { s.angleDeg[0] += 0.02f; });
    checkDirtyOn([](auto& s) { s.angleDeg[2] -= 0.02f; });
    checkDirtyOn([](auto& s) { s.viewFarUnits += 0.02f; });
    checkDirtyOn([](auto& s) { s.verticalFovDeg += 0.02f; });
    checkDirtyOn([](auto& s) { s.aspectRatio += 0.02f; });
    checkDirtyOn([](auto& s) { s.nearPlaneUnits += 0.02f; });
    checkDirtyOn([](auto& s) { s.terrainCullUnits += 0.02f; });
    checkDirtyOn([](auto& s) { s.aspectRatio = std::numeric_limits<float>::quiet_NaN(); });

    cache.Invalidate();
    CHECK(cache.IsDirty(base));
}

TEST_CASE("Mount Z translation before UpdateFrustum shifts plane distances consistently")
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

    for (int i = 0; i < 6; ++i)
    {
        const Frustum::Plane& basePlane    = baseFrustum.GetPlanes()[i];
        const Frustum::Plane& mountedPlane = mountedFrustum.GetPlanes()[i];

        CHECK(fabsf(basePlane.normal[0] - mountedPlane.normal[0]) < 1e-5f);
        CHECK(fabsf(basePlane.normal[1] - mountedPlane.normal[1]) < 1e-5f);
        CHECK(fabsf(basePlane.normal[2] - mountedPlane.normal[2]) < 1e-5f);

        const float expectedDistDelta = -mountDeltaUnits * basePlane.normal[2];
        const float actualDistDelta   = mountedPlane.distance - basePlane.distance;
        CHECK(fabsf(actualDistDelta - expectedDistDelta) < 1e-3f);
    }
}
