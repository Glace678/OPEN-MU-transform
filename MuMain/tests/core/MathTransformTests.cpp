// Purpose: Regression tests verifying aliasing safety in Core/Math transform helpers.
// Entry points: doctest TEST_CASE entries registered via CMake core_math_tests.
// Collaborators: Core/Math/ZzzMathLib.h and Core/Math/ZzzMathLib.cpp.
// Invariant: Aliased in-place outputs match separate-buffer outputs bit-for-bit.
#include <doctest.h>

#include "Core/Math/ZzzMathLib.h"
#include <cstring>

namespace
{
bool Vec3BitEqual(const vec3_t lhs, const vec3_t rhs)
{
    return std::memcmp(lhs, rhs, sizeof(vec3_t)) == 0;
}

bool Matrix34BitEqual(const float lhs[3][4], const float rhs[3][4])
{
    return std::memcmp(lhs, rhs, sizeof(vec34_t)) == 0;
}

void CopyMatrix34(const float src[3][4], float dst[3][4])
{
    std::memcpy(dst, src, sizeof(vec34_t));
}
}  // namespace

TEST_CASE("VectorRotate matches bit-for-bit when input and output alias")
{
    // 90-degree yaw case matching DSPlaySound.cpp:492 (in-place VectorRotate).
    vec3_t yaw90Angles;
    Vector(0.0f, 0.0f, 90.0f, yaw90Angles);
    float yaw90Matrix[3][4];
    AngleMatrix(yaw90Angles, yaw90Matrix);

    vec3_t sourceVec;
    Vector(100.0f, 200.0f, 50.0f, sourceVec);
    vec3_t separateOut;
    VectorRotate(sourceVec, yaw90Matrix, separateOut);

    vec3_t aliasedVec;
    VectorCopy(sourceVec, aliasedVec);
    VectorRotate(aliasedVec, yaw90Matrix, aliasedVec);

    CHECK(Vec3BitEqual(aliasedVec, separateOut));
    CHECK(aliasedVec[0] == doctest::Approx(-200.0f).epsilon(0.001f));
    CHECK(aliasedVec[1] == doctest::Approx(100.0f).epsilon(0.001f));
    CHECK(aliasedVec[2] == doctest::Approx(50.0f).epsilon(0.001f));

    // -45-degree yaw case matching WorldObjectGradeLights.cpp:110.
    vec3_t yawNeg45Angles;
    Vector(0.0f, 0.0f, -45.0f, yawNeg45Angles);
    float yawNeg45Matrix[3][4];
    AngleMatrix(yawNeg45Angles, yawNeg45Matrix);

    vec3_t gradeDelta;
    Vector(120.0f, -80.0f, 0.0f, gradeDelta);
    VectorRotate(gradeDelta, yawNeg45Matrix, separateOut);
    VectorCopy(gradeDelta, aliasedVec);
    VectorRotate(aliasedVec, yawNeg45Matrix, aliasedVec);
    CHECK(Vec3BitEqual(aliasedVec, separateOut));

    // General 3-axis Euler rotation.
    vec3_t generalAngles;
    Vector(30.0f, -45.0f, 72.0f, generalAngles);
    float generalMatrix[3][4];
    AngleMatrix(generalAngles, generalMatrix);

    vec3_t generalVec;
    Vector(-37.5f, 84.25f, 19.75f, generalVec);
    VectorRotate(generalVec, generalMatrix, separateOut);
    VectorCopy(generalVec, aliasedVec);
    VectorRotate(aliasedVec, generalMatrix, aliasedVec);
    CHECK(Vec3BitEqual(aliasedVec, separateOut));
}

TEST_CASE("VectorIRotate matches bit-for-bit when input and output alias")
{
    vec3_t angles;
    Vector(25.0f, -60.0f, 90.0f, angles);
    float matrix[3][4];
    AngleMatrix(angles, matrix);

    vec3_t sourceVec;
    Vector(100.0f, 200.0f, 50.0f, sourceVec);
    vec3_t separateOut;
    VectorIRotate(sourceVec, matrix, separateOut);

    vec3_t aliasedVec;
    VectorCopy(sourceVec, aliasedVec);
    VectorIRotate(aliasedVec, matrix, aliasedVec);

    CHECK(Vec3BitEqual(aliasedVec, separateOut));

    // Round-trip: VectorRotate followed by VectorIRotate recovers the input.
    vec3_t roundTrip;
    VectorCopy(sourceVec, roundTrip);
    VectorRotate(roundTrip, matrix, roundTrip);
    VectorIRotate(roundTrip, matrix, roundTrip);
    CHECK(roundTrip[0] == doctest::Approx(sourceVec[0]).epsilon(0.001f));
    CHECK(roundTrip[1] == doctest::Approx(sourceVec[1]).epsilon(0.001f));
    CHECK(roundTrip[2] == doctest::Approx(sourceVec[2]).epsilon(0.001f));
}

TEST_CASE("VectorTransform matches bit-for-bit when input and output alias")
{
    vec3_t angles;
    Vector(-15.0f, 40.0f, 90.0f, angles);
    float matrix[3][4];
    AngleMatrix(angles, matrix);
    matrix[0][3] = 12.5f;
    matrix[1][3] = -42.25f;
    matrix[2][3] = 99.0f;

    vec3_t sourceVec;
    Vector(100.0f, 200.0f, 50.0f, sourceVec);
    vec3_t separateOut;
    VectorTransform(sourceVec, matrix, separateOut);

    vec3_t aliasedVec;
    VectorCopy(sourceVec, aliasedVec);
    VectorTransform(aliasedVec, matrix, aliasedVec);

    CHECK(Vec3BitEqual(aliasedVec, separateOut));
}

TEST_CASE("CrossProduct matches bit-for-bit for all aliased operand combinations")
{
    vec3_t lhs;
    vec3_t rhs;
    Vector(3.5f, -7.25f, 11.0f, lhs);
    Vector(-2.0f, 5.5f, 4.75f, rhs);

    vec3_t expected;
    CrossProduct(lhs, rhs, expected);

    // Alias cross == v1.
    vec3_t aliasFirst;
    VectorCopy(lhs, aliasFirst);
    CrossProduct(aliasFirst, rhs, aliasFirst);
    CHECK(Vec3BitEqual(aliasFirst, expected));

    // Alias cross == v2.
    vec3_t aliasSecond;
    VectorCopy(rhs, aliasSecond);
    CrossProduct(lhs, aliasSecond, aliasSecond);
    CHECK(Vec3BitEqual(aliasSecond, expected));

    // Alias cross == v1 == v2 (self cross product is zero).
    vec3_t aliasBoth;
    VectorCopy(lhs, aliasBoth);
    vec3_t expectedSelf;
    CrossProduct(lhs, lhs, expectedSelf);
    CrossProduct(aliasBoth, aliasBoth, aliasBoth);
    CHECK(Vec3BitEqual(aliasBoth, expectedSelf));
    CHECK(aliasBoth[0] == 0.0f);
    CHECK(aliasBoth[1] == 0.0f);
    CHECK(aliasBoth[2] == 0.0f);
}

TEST_CASE("R_ConcatTransforms matches bit-for-bit for all aliased matrix combinations")
{
    vec3_t anglesA;
    vec3_t anglesB;
    Vector(20.0f, -35.0f, 50.0f, anglesA);
    Vector(-40.0f, 15.0f, 110.0f, anglesB);

    float matA[3][4];
    float matB[3][4];
    AngleMatrix(anglesA, matA);
    AngleMatrix(anglesB, matB);
    matA[0][3] = 10.0f;
    matA[1][3] = -25.5f;
    matA[2][3] = 7.25f;
    matB[0][3] = -4.5f;
    matB[1][3] = 18.0f;
    matB[2][3] = 31.75f;

    float expected[3][4];
    R_ConcatTransforms(matA, matB, expected);

    // Alias out == in1.
    float aliasFirst[3][4];
    CopyMatrix34(matA, aliasFirst);
    R_ConcatTransforms(aliasFirst, matB, aliasFirst);
    CHECK(Matrix34BitEqual(aliasFirst, expected));

    // Alias out == in2.
    float aliasSecond[3][4];
    CopyMatrix34(matB, aliasSecond);
    R_ConcatTransforms(matA, aliasSecond, aliasSecond);
    CHECK(Matrix34BitEqual(aliasSecond, expected));

    // Alias out == in1 == in2.
    float expectedSelf[3][4];
    R_ConcatTransforms(matA, matA, expectedSelf);
    float aliasBoth[3][4];
    CopyMatrix34(matA, aliasBoth);
    R_ConcatTransforms(aliasBoth, aliasBoth, aliasBoth);
    CHECK(Matrix34BitEqual(aliasBoth, expectedSelf));
}
