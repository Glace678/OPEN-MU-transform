// Purpose: Regression tests for FaceNormalize degenerate handling and double-precision normalization.
// Entry points: doctest TEST_CASE entries registered via CMake core_math_tests.
// Collaborators: Core/Math/ZzzMathLib.cpp via direct header include.
// Invariant: Degenerate or non-finite triangles always produce finite (0, 0, 0); valid triangles keep unit handedness.
#include <doctest.h>

#include "Core/Math/ZzzMathLib.h"
#include <cmath>
#include <limits>

namespace
{
void FillSentinel(vec3_t normal)
{
    normal[0] = 123.5f;
    normal[1] = -456.25f;
    normal[2] = 789.75f;
}

void CheckZeroNormal(const vec3_t normal)
{
    CHECK(std::isfinite(normal[0]));
    CHECK(std::isfinite(normal[1]));
    CHECK(std::isfinite(normal[2]));
    CHECK(normal[0] == 0.0f);
    CHECK(normal[1] == 0.0f);
    CHECK(normal[2] == 0.0f);
}
}  // namespace

TEST_CASE("FaceNormalize zero-initializes output on degenerate triangles")
{
    vec3_t normal;

    // Identical vertices
    vec3_t sameA = {5.0f, -2.0f, 3.0f};
    vec3_t sameB = {5.0f, -2.0f, 3.0f};
    vec3_t sameC = {5.0f, -2.0f, 3.0f};
    FillSentinel(normal);
    FaceNormalize(sameA, sameB, sameC, normal);
    CheckZeroNormal(normal);

    // Collinear vertices
    vec3_t colA = {1.0f, 2.0f, 3.0f};
    vec3_t colB = {3.0f, 6.0f, 9.0f};
    vec3_t colC = {5.0f, 10.0f, 15.0f};
    FillSentinel(normal);
    FaceNormalize(colA, colB, colC, normal);
    CheckZeroNormal(normal);
}

TEST_CASE("FaceNormalize computes expected unit normals and preserves handedness")
{
    vec3_t v1     = {0.0f, 0.0f, 0.0f};
    vec3_t v2     = {1.0f, 0.0f, 0.0f};
    vec3_t v3     = {0.0f, 1.0f, 0.0f};
    vec3_t normal = {0.0f, 0.0f, 0.0f};

    FaceNormalize(v1, v2, v3, normal);
    CHECK(normal[0] == doctest::Approx(0.0f));
    CHECK(normal[1] == doctest::Approx(0.0f));
    CHECK(normal[2] == doctest::Approx(1.0f));

    // Reversed winding negates the normal
    FaceNormalize(v1, v3, v2, normal);
    CHECK(normal[0] == doctest::Approx(0.0f));
    CHECK(normal[1] == doctest::Approx(0.0f));
    CHECK(normal[2] == doctest::Approx(-1.0f));

    // Oblique triangle in all three axes
    vec3_t ob1 = {1.0f, 2.0f, 3.0f};
    vec3_t ob2 = {4.0f, 2.0f, 3.0f};
    vec3_t ob3 = {1.0f, 6.0f, 7.0f};
    FaceNormalize(ob1, ob2, ob3, normal);
    const float invSqrt2 = static_cast<float>(1.0 / std::sqrt(2.0));
    CHECK(normal[0] == doctest::Approx(0.0f));
    CHECK(normal[1] == doctest::Approx(-invSqrt2).epsilon(1e-6));
    CHECK(normal[2] == doctest::Approx(invSqrt2).epsilon(1e-6));
    const float magnitude = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
    CHECK(magnitude == doctest::Approx(1.0f).epsilon(1e-6));
}

TEST_CASE("FaceNormalize avoids float overflow on large-coordinate triangles")
{
    vec3_t v1 = {0.0f, 0.0f, 0.0f};
    vec3_t v2 = {1e11f, 0.0f, 0.0f};
    vec3_t v3 = {0.0f, 1e11f, 0.0f};
    vec3_t normal;
    FillSentinel(normal);

    FaceNormalize(v1, v2, v3, normal);
    CHECK(normal[0] == doctest::Approx(0.0f));
    CHECK(normal[1] == doctest::Approx(0.0f));
    CHECK(normal[2] == doctest::Approx(1.0f));
}

TEST_CASE("FaceNormalize outputs finite zero normal on NaN and Inf vertices")
{
    const float quietNan = std::numeric_limits<float>::quiet_NaN();
    const float posInf   = std::numeric_limits<float>::infinity();
    const float negInf   = -std::numeric_limits<float>::infinity();

    vec3_t normal;

    vec3_t nanV1 = {quietNan, 0.0f, 0.0f};
    vec3_t nanV2 = {1.0f, 0.0f, 0.0f};
    vec3_t nanV3 = {0.0f, 1.0f, 0.0f};
    FillSentinel(normal);
    FaceNormalize(nanV1, nanV2, nanV3, normal);
    CheckZeroNormal(normal);

    vec3_t infV1 = {0.0f, 0.0f, 0.0f};
    vec3_t infV2 = {posInf, 0.0f, 0.0f};
    vec3_t infV3 = {0.0f, 1.0f, 0.0f};
    FillSentinel(normal);
    FaceNormalize(infV1, infV2, infV3, normal);
    CheckZeroNormal(normal);

    vec3_t negInfV1 = {0.0f, 0.0f, 0.0f};
    vec3_t negInfV2 = {1.0f, 0.0f, 0.0f};
    vec3_t negInfV3 = {0.0f, negInf, 0.0f};
    FillSentinel(normal);
    FaceNormalize(negInfV1, negInfV2, negInfV3, normal);
    CheckZeroNormal(normal);
}
