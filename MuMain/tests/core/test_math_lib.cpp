// Unit tests for Core/Math/ZzzMathLib.{h,cpp} boundary guards, slerp, and swaps.
// Entry points: doctest TEST_CASE suite registered as core_math_tests via CTest.
// Collaborators: Core/Math/ZzzMathLib.h and Core/Math/ZzzMathLib.cpp.
// Invariants: normal-range operations remain numerically faithful while zero,
// non-finite, extreme-magnitude, and aliasing edge cases stay deterministic.
#include <doctest.h>

#include "Core/Math/ZzzMathLib.h"

#include <cmath>
#include <limits>

namespace
{
constexpr float kQuietNaN  = std::numeric_limits<float>::quiet_NaN();
constexpr float kPosInf    = std::numeric_limits<float>::infinity();
constexpr float kNegInf    = -std::numeric_limits<float>::infinity();

bool IsFiniteVec3(const vec3_t v)
{
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}
}  // namespace

TEST_CASE("core_math: swaps exchanges distinct values and preserves aliased variables")
{
    int a = 17;
    int b = 42;
    swaps(a, b);
    CHECK(a == 42);
    CHECK(b == 17);

    // Self-aliasing previously zeroed the variable under XOR-swap UB.
    int aliased = 99;
    swaps(aliased, aliased);
    CHECK(aliased == 99);

    float x = 1.5f;
    float y = -2.25f;
    swaps(x, y);
    CHECK(x == doctest::Approx(-2.25f));
    CHECK(y == doctest::Approx(1.5f));
}

TEST_CASE("core_math: VectorCompare and QuaternionCompare reject NaN and non-finite operands")
{
    const vec3_t vBase  = {1.0f, 2.0f, 3.0f};
    const vec3_t vClose = {1.0f + 0.5f * EPSILON_V, 2.0f, 3.0f};
    const vec3_t vFar   = {1.0f + 2.0f * EPSILON_V, 2.0f, 3.0f};
    const vec3_t vNaN   = {1.0f, kQuietNaN, 3.0f};
    const vec3_t vInf   = {kPosInf, 2.0f, 3.0f};

    CHECK(VectorCompare(vBase, vClose));
    CHECK_FALSE(VectorCompare(vBase, vFar));
    CHECK_FALSE(VectorCompare(vBase, vNaN));
    CHECK_FALSE(VectorCompare(vNaN, vBase));
    CHECK_FALSE(VectorCompare(vNaN, vNaN));
    CHECK_FALSE(VectorCompare(vInf, vInf));
    CHECK_FALSE(VectorCompare(vBase, vInf));

    const vec4_t qBase  = {0.0f, 0.0f, 0.0f, 1.0f};
    const vec4_t qClose = {0.0f, 0.0f, 0.0f, 1.0f + 0.5f * EQUAL_EPSILON};
    const vec4_t qFar   = {0.0f, 0.0f, 0.0f, 1.0f + 2.0f * EQUAL_EPSILON};
    const vec4_t qNaN   = {0.0f, 0.0f, kQuietNaN, 1.0f};
    const vec4_t qInf   = {0.0f, 0.0f, 0.0f, kPosInf};

    CHECK(QuaternionCompare(qBase, qClose));
    CHECK_FALSE(QuaternionCompare(qBase, qFar));
    CHECK_FALSE(QuaternionCompare(qBase, qNaN));
    CHECK_FALSE(QuaternionCompare(qNaN, qBase));
    CHECK_FALSE(QuaternionCompare(qNaN, qNaN));
    CHECK_FALSE(QuaternionCompare(qInf, qInf));
}

TEST_CASE("core_math: VectorInterpolation_F handles normal range and guards zero or non-finite inputs")
{
    const vec3_t v1 = {2.0f, 4.0f, 6.0f};
    const vec3_t v2 = {12.0f, 24.0f, 36.0f};
    vec3_t       out{};

    VectorInterpolation_F(out, v1, v2, 10.0f, 2.5f);
    CHECK(out[0] == doctest::Approx(4.5f));
    CHECK(out[1] == doctest::Approx(9.0f));
    CHECK(out[2] == doctest::Approx(13.5f));

    for (const float badArea : {0.0f, -0.0f, kQuietNaN, kPosInf, kNegInf})
    {
        VectorInterpolation_F(out, v1, v2, badArea, 1.0f);
        CHECK(IsFiniteVec3(out));
        CHECK(out[0] == doctest::Approx(v1[0]));
        CHECK(out[1] == doctest::Approx(v1[1]));
        CHECK(out[2] == doctest::Approx(v1[2]));
    }

    for (const float badCurrent : {kQuietNaN, kPosInf, kNegInf})
    {
        VectorInterpolation_F(out, v1, v2, 10.0f, badCurrent);
        CHECK(IsFiniteVec3(out));
        CHECK(out[0] == doctest::Approx(v1[0]));
        CHECK(out[1] == doctest::Approx(v1[1]));
        CHECK(out[2] == doctest::Approx(v1[2]));
    }

    // Overflowing ratio (finite numerator / tiny finite denominator -> +inf weight).
    VectorInterpolation_F(out, v1, v2, 1e-38f, 1e38f);
    CHECK(IsFiniteVec3(out));
    CHECK(out[0] == doctest::Approx(v1[0]));
}

TEST_CASE("core_math: VectorDivF and VectorDivFSelf handle normal divisors and guard zero or non-finite divisors")
{
    const vec3_t input = {6.0f, -9.0f, 12.0f};
    vec3_t       out{};

    VectorDivF(input, 3.0f, out);
    CHECK(out[0] == doctest::Approx(2.0f));
    CHECK(out[1] == doctest::Approx(-3.0f));
    CHECK(out[2] == doctest::Approx(4.0f));

    vec3_t self = {6.0f, -9.0f, 12.0f};
    VectorDivFSelf(self, 3.0f);
    CHECK(self[0] == doctest::Approx(2.0f));
    CHECK(self[1] == doctest::Approx(-3.0f));
    CHECK(self[2] == doctest::Approx(4.0f));

    for (const float badDivisor : {0.0f, -0.0f, kQuietNaN, kPosInf, kNegInf})
    {
        Vector(1.0f, 2.0f, 3.0f, out);
        VectorDivF(input, badDivisor, out);
        CHECK(IsFiniteVec3(out));
        CHECK(out[0] == 0.0f);
        CHECK(out[1] == 0.0f);
        CHECK(out[2] == 0.0f);

        Vector(6.0f, -9.0f, 12.0f, self);
        VectorDivFSelf(self, badDivisor);
        CHECK(IsFiniteVec3(self));
        CHECK(self[0] == 0.0f);
        CHECK(self[1] == 0.0f);
        CHECK(self[2] == 0.0f);
    }
}

TEST_CASE("core_math: VectorNormalize preserves normal vectors and handles zero, non-finite, overflow, and underflow")
{
    vec3_t normal = {3.0f, 4.0f, 0.0f};
    const float lenNormal = VectorNormalize(normal);
    CHECK(lenNormal == doctest::Approx(5.0f));
    CHECK(normal[0] == doctest::Approx(0.6f));
    CHECK(normal[1] == doctest::Approx(0.8f));
    CHECK(normal[2] == doctest::Approx(0.0f));

    vec3_t zero = {0.0f, 0.0f, 0.0f};
    CHECK(VectorNormalize(zero) == 0.0f);
    CHECK(zero[0] == 0.0f);
    CHECK(zero[1] == 0.0f);
    CHECK(zero[2] == 0.0f);

    vec3_t withNaN = {1.0f, kQuietNaN, 2.0f};
    CHECK(VectorNormalize(withNaN) == 0.0f);
    CHECK(IsFiniteVec3(withNaN));
    CHECK(withNaN[0] == 0.0f);
    CHECK(withNaN[1] == 0.0f);
    CHECK(withNaN[2] == 0.0f);

    vec3_t withInf = {kPosInf, 1.0f, 0.0f};
    CHECK(VectorNormalize(withInf) == 0.0f);
    CHECK(IsFiniteVec3(withInf));
    CHECK(withInf[0] == 0.0f);

    // Magnitude >= 1e20 overflows float lengthSquared; double fallback normalizes accurately.
    vec3_t huge = {3.0e20f, 4.0e20f, 0.0f};
    const float lenHuge = VectorNormalize(huge);
    CHECK(lenHuge == doctest::Approx(5.0e20f));
    CHECK(huge[0] == doctest::Approx(0.6f));
    CHECK(huge[1] == doctest::Approx(0.8f));
    CHECK(huge[2] == doctest::Approx(0.0f));

    // Magnitude <= 1e-25 underflows float lengthSquared; double fallback normalizes accurately.
    vec3_t tiny = {3.0e-25f, 4.0e-25f, 0.0f};
    const float lenTiny = VectorNormalize(tiny);
    CHECK(lenTiny == doctest::Approx(5.0e-25f));
    CHECK(tiny[0] == doctest::Approx(0.6f));
    CHECK(tiny[1] == doctest::Approx(0.8f));
    CHECK(tiny[2] == doctest::Approx(0.0f));
}

TEST_CASE("core_math: QuaternionSlerp does not mutate caller q and interpolates all four components")
{
    const vec4_t p = {0.0f, 0.0f, 0.0f, 1.0f};
    // Opposite hemisphere representation of a 90-degree Z rotation so a > b triggers sign flip.
    vec4_t       q = {0.0f, 0.0f, -std::sqrt(0.5f), -std::sqrt(0.5f)};
    const vec4_t qOriginal = {q[0], q[1], q[2], q[3]};
    vec4_t       qt{};

    QuaternionSlerp(p, q, 0.5f, qt);

    // Caller q must be untouched.
    CHECK(q[0] == qOriginal[0]);
    CHECK(q[1] == qOriginal[1]);
    CHECK(q[2] == qOriginal[2]);
    CHECK(q[3] == qOriginal[3]);

    // Midpoint between 0 and 90 degrees around Z is 45 degrees (half-angle = 22.5 deg).
    const float expectedSin = std::sin(Q_PI / 8.0f);
    const float expectedCos = std::cos(Q_PI / 8.0f);
    CHECK(qt[0] == doctest::Approx(0.0f));
    CHECK(qt[1] == doctest::Approx(0.0f));
    CHECK(qt[2] == doctest::Approx(expectedSin).epsilon(1e-5));
    CHECK(qt[3] == doctest::Approx(expectedCos).epsilon(1e-5));

    // Near-identical quaternions take the linear branch cleanly.
    vec4_t qSame = {0.0f, 0.0f, 0.0f, 1.0f};
    QuaternionSlerp(p, qSame, 0.5f, qt);
    CHECK(qt[3] == doctest::Approx(1.0f));

    // Antipodal fallback branch: force a == b (+inf) with every dot-product term <= 0 so
    // cosom == -inf deterministically under both scalar and FMA/SIMD evaluation.
    // All 4 components (including qt[3]) must be interpolated using sclp * p[i] + sclq * orthoQ[i].
    const vec4_t pBranch = {3.0e19f, 2.0e19f, 1.0e19f, 0.5e19f};
    vec4_t       qBranch = {-3.0e19f, 0.0f, 0.0f, 0.0f};
    QuaternionSlerp(pBranch, qBranch, 0.5f, qt);

    const float scl = std::sin(0.25f * Q_PI);
    CHECK(qt[0] == doctest::Approx(scl * (pBranch[0] - pBranch[1])));
    CHECK(qt[1] == doctest::Approx(scl * (pBranch[1] + pBranch[0])));
    CHECK(qt[2] == doctest::Approx(scl * (pBranch[2] - pBranch[3])));
    CHECK(qt[3] == doctest::Approx(scl * (pBranch[3] + pBranch[2])));
}
