#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>

#if defined(__AVX2__)
#include <immintrin.h>
#elif defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <emmintrin.h>
#elif defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#endif

namespace Render::Skeletal::Pose
{
using Matrix = float[3][4];

inline constexpr Matrix Identity{{1.f, 0.f, 0.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {0.f, 0.f, 1.f, 0.f}};

inline void SetIdentity(Matrix& destination)
{
    std::memcpy(destination, Identity, sizeof(Matrix));
}

inline void ComposeScalar(const Matrix& parent, const Matrix& local, Matrix& output)
{
    // A temporary permits a root placement or linked transform to be updated in place.
    Matrix result;
    for (int row = 0; row < 3; ++row)
    {
        for (int component = 0; component < 4; ++component)
        {
            result[row][component] =
                parent[row][0] * local[0][component] + parent[row][1] * local[1][component] +
                parent[row][2] * local[2][component];
        }
        result[row][3] += parent[row][3];
    }
    std::memcpy(output, result, sizeof(result));
}

inline void Compose(const Matrix& parent, const Matrix& local, Matrix& output)
{
#if defined(__AVX2__)
    const auto xl = _mm_loadu_ps(local[0]);
    const auto yl = _mm_loadu_ps(local[1]);
    const auto zl = _mm_loadu_ps(local[2]);
    const auto x = _mm256_set_m128(xl, xl);
    const auto y = _mm256_set_m128(yl, yl);
    const auto z = _mm256_set_m128(zl, zl);
    const auto repeat = [&parent](int component)
    {
        return _mm256_set_m128(_mm_set1_ps(parent[1][component]), _mm_set1_ps(parent[0][component]));
    };
    const auto xy = _mm256_add_ps(_mm256_mul_ps(repeat(0), x), _mm256_mul_ps(repeat(1), y));
    const auto xyz = _mm256_add_ps(xy, _mm256_mul_ps(repeat(2), z));
    const auto translation = _mm256_set_m128(_mm_set_ps(parent[1][3], 0.f, 0.f, 0.f),
                                            _mm_set_ps(parent[0][3], 0.f, 0.f, 0.f));
    _mm256_storeu_ps(output[0], _mm256_add_ps(xyz, translation));

    const auto lastXY = _mm_add_ps(_mm_mul_ps(_mm_set1_ps(parent[2][0]), xl),
                                  _mm_mul_ps(_mm_set1_ps(parent[2][1]), yl));
    const auto lastXYZ = _mm_add_ps(lastXY, _mm_mul_ps(_mm_set1_ps(parent[2][2]), zl));
    _mm_storeu_ps(output[2], _mm_add_ps(lastXYZ, _mm_set_ps(parent[2][3], 0.f, 0.f, 0.f)));
#elif defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
    const auto x = _mm_loadu_ps(local[0]);
    const auto y = _mm_loadu_ps(local[1]);
    const auto z = _mm_loadu_ps(local[2]);
    for (int row = 0; row < 3; ++row)
    {
        const auto xy = _mm_add_ps(_mm_mul_ps(_mm_set1_ps(parent[row][0]), x),
                                   _mm_mul_ps(_mm_set1_ps(parent[row][1]), y));
        const auto xyz = _mm_add_ps(xy, _mm_mul_ps(_mm_set1_ps(parent[row][2]), z));
        _mm_storeu_ps(output[row], _mm_add_ps(xyz, _mm_set_ps(parent[row][3], 0.f, 0.f, 0.f)));
    }
#elif defined(__ARM_NEON) || defined(__ARM_NEON__)
    const auto x = vld1q_f32(local[0]);
    const auto y = vld1q_f32(local[1]);
    const auto z = vld1q_f32(local[2]);
    for (int row = 0; row < 3; ++row)
    {
        const auto xy = vaddq_f32(vmulq_n_f32(x, parent[row][0]), vmulq_n_f32(y, parent[row][1]));
        const auto xyz = vaddq_f32(xy, vmulq_n_f32(z, parent[row][2]));
        vst1q_f32(output[row], vaddq_f32(xyz, vsetq_lane_f32(parent[row][3], vdupq_n_f32(0.f), 3)));
    }
#else
    ComposeScalar(parent, local, output);
#endif
}

struct KeySample
{
    int index;
    float weight;
};

inline KeySample SampleKey(float frame, int keyCount)
{
    if (keyCount <= 1 || !std::isfinite(frame) || frame < 0.f)
        return {0, 0.f};

    // Floor only a known representable (short-sized) key position. Large and stale
    // frames at action changes cannot reach an unchecked float-to-int cast or array index.
    if (frame >= static_cast<float>(keyCount))
        return {keyCount - 1, 0.f};

    const auto index = static_cast<int>(frame);
    return {index, frame - static_cast<float>(index)};
}

inline float RootCoordinate(float from, float to, float weight, float bodyHeight, bool priorLock, bool currentLock)
{
    const float priorWeight = 1.f - weight;
    const float lockWeight = (priorLock ? priorWeight : 0.f) + (currentLock ? weight : 0.f);
    return from * priorWeight + to * weight + bodyHeight * lockWeight;
}

inline constexpr float IdentityQuaternion[4] = {0.f, 0.f, 0.f, 1.f};

inline void Interpolate(const float* from, const float* to, float t, float (&out)[4])
{
    if (t == 0.f || from == to ||
        (from[0] == to[0] && from[1] == to[1] && from[2] == to[2] && from[3] == to[3]))
    {
        const bool finite = std::isfinite(from[0]) && std::isfinite(from[1]) &&
                            std::isfinite(from[2]) && std::isfinite(from[3]);
        std::memcpy(out, finite ? from : IdentityQuaternion, sizeof(out));
        return;
    }

    float cosine = from[0] * to[0] + from[1] * to[1] + from[2] * to[2] + from[3] * to[3];
    const float sign = cosine < 0.f ? -1.f : 1.f;
    cosine = std::abs(cosine);
    float source = 1.f - t;
    float target = t;
    // Keep the inexpensive approximation within the 1e-4 rotation-matrix
    // contract even near the boundary of the Slerp branch.
    constexpr float kNlerpDotThreshold = 0.9995f;
    if (cosine < kNlerpDotThreshold)
    {
        const float angle = std::acos(cosine);
        const float inverseSin = 1.f / std::sin(angle);
        source = std::sin(source * angle) * inverseSin;
        target = std::sin(target * angle) * inverseSin;
    }

    float lengthSquared = 0.f;
    for (int i = 0; i < 4; ++i)
    {
        out[i] = source * from[i] + target * sign * to[i];
        lengthSquared += out[i] * out[i];
    }

    constexpr float kMinQuaternionLengthSquared = 1e-6f;
    if (!std::isfinite(lengthSquared) || lengthSquared < kMinQuaternionLengthSquared)
    {
        std::memcpy(out, IdentityQuaternion, sizeof(out));
        return;
    }

    const float inverseLength = 1.f / std::sqrt(lengthSquared);
    for (float& component : out)
        component *= inverseLength;
}
}
