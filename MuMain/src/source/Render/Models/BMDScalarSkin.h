#pragma once

#include <algorithm>
#include <cfloat>

namespace Render::Skeletal::ScalarSkin
{
// Our tested GL3/GLES3 software driver evaluates these expressions without
// contraction. An x86-64-v3 C++ build may silently use a different sequence of
// fused operations in the CPU reference/cloth path. At a color threshold that
// becomes an observable one-code-point error after raster interpolation.
// Limit the FP contract to these small rendering kernels, not the whole client.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#elif defined(_MSC_VER) && !defined(__clang__)
#pragma float_control(precise, on, push)
#pragma fp_contract(off)
#endif

inline float Binary32(float value)
{
#if defined(FLT_EVAL_METHOD) && FLT_EVAL_METHOD != 0
    // On an x87 implementation an expression can remain in 80-bit registers
    // even after a source-level float cast. Only those targets need a store.
    volatile float rounded = value;
    return rounded;
#else
    return value;
#endif
}

inline float Dot3(const float* a, const float* b)
{
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const float firstTwo = Binary32(Binary32(a[0] * b[0]) + Binary32(a[1] * b[1]));
    return Binary32(firstTwo + Binary32(a[2] * b[2]));
}

inline void RotateNormal(const float* normal, const float matrix[3][4], float* result)
{
    for (int row = 0; row < 3; ++row)
        result[row] = Dot3(matrix[row], normal);
}

inline float Intensity(const float* normal, const float* lightDirection)
{
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    return std::max(Binary32(Binary32(Dot3(normal, lightDirection) * 0.8f) + 0.4f), 0.2f);
}

inline void Position(const float* rest, const float matrix[3][4], float restScale, float boneScale,
                     float bodyScale, const float* origin, float* out)
{
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const float point[3] = {Binary32(rest[0] * restScale), Binary32(rest[1] * restScale), Binary32(rest[2] * restScale)};
    for (int row = 0; row < 3; ++row)
    {
        const float bone = Binary32(Binary32(Dot3(matrix[row], point) * boneScale) + matrix[row][3]);
        const float translated = Binary32(bodyScale * bone);
        out[row] = origin ? Binary32(origin[row] + translated) : translated;
    }
}

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#elif defined(_MSC_VER) && !defined(__clang__)
#pragma float_control(pop)
#endif
}
