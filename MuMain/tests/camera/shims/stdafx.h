#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

// Minimal standalone stdafx.h shim providing the ZzzMathLib primitives used by Frustum.cpp.
// Avoids OpenGL, SDL, and Windows SDK headers so unit tests run on headless Linux hosts.

#include "Core/Globals/_types.h"
#include "Core/Globals/_define.h"
#include <cmath>

#ifndef Q_PI
#define Q_PI 3.1415926535897932384626433832795029f
#endif

#define Vector(a, b, c, d) \
    do                     \
    {                      \
        (d)[0] = (a);      \
        (d)[1] = (b);      \
        (d)[2] = (c);      \
    } while (0)

#define VectorCopy(a, b) \
    do                   \
    {                    \
        (b)[0] = (a)[0]; \
        (b)[1] = (a)[1]; \
        (b)[2] = (a)[2]; \
    } while (0)

#define VectorAdd(a, b, c)      \
    do                          \
    {                           \
        (c)[0] = (a)[0] + (b)[0]; \
        (c)[1] = (a)[1] + (b)[1]; \
        (c)[2] = (a)[2] + (b)[2]; \
    } while (0)

#define VectorScale(a, b, c)    \
    do                          \
    {                           \
        (c)[0] = (b) * (a)[0];  \
        (c)[1] = (b) * (a)[1];  \
        (c)[2] = (b) * (a)[2];  \
    } while (0)

#define DotProduct(x, y) ((x)[0] * (y)[0] + (x)[1] * (y)[1] + (x)[2] * (y)[2])

inline void VectorMA(vec3_t va, float scale, vec3_t vb, vec3_t vc)
{
    vc[0] = va[0] + scale * vb[0];
    vc[1] = va[1] + scale * vb[1];
    vc[2] = va[2] + scale * vb[2];
}

inline void CrossProduct(vec3_t v1, vec3_t v2, vec3_t cross)
{
    cross[0] = v1[1] * v2[2] - v1[2] * v2[1];
    cross[1] = v1[2] * v2[0] - v1[0] * v2[2];
    cross[2] = v1[0] * v2[1] - v1[1] * v2[0];
}

inline vec_t VectorNormalize(vec3_t v)
{
    const float lengthSquared = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    const float length        = sqrtf(lengthSquared);
    if (length != 0.0f)
    {
        v[0] /= length;
        v[1] /= length;
        v[2] /= length;
    }
    return length;
}

inline void VectorIRotate(const vec3_t in1, const float in2[3][4], vec3_t out)
{
    out[0] = in1[0] * in2[0][0] + in1[1] * in2[1][0] + in1[2] * in2[2][0];
    out[1] = in1[0] * in2[0][1] + in1[1] * in2[1][1] + in1[2] * in2[2][1];
    out[2] = in1[0] * in2[0][2] + in1[1] * in2[1][2] + in1[2] * in2[2][2];
}

inline void FaceNormalize(vec3_t v1, vec3_t v2, vec3_t v3, vec3_t normal)
{
    const float  nx  = (v2[1] - v1[1]) * (v3[2] - v1[2]) - (v3[1] - v1[1]) * (v2[2] - v1[2]);
    const float  ny  = (v2[2] - v1[2]) * (v3[0] - v1[0]) - (v3[2] - v1[2]) * (v2[0] - v1[0]);
    const float  nz  = (v2[0] - v1[0]) * (v3[1] - v1[1]) - (v3[0] - v1[0]) * (v2[1] - v1[1]);
    const double dot = sqrt(static_cast<double>(nx) * nx + static_cast<double>(ny) * ny +
                            static_cast<double>(nz) * nz);
    if (dot == 0.0)
        return;
    normal[0] = static_cast<float>(nx / dot);
    normal[1] = static_cast<float>(ny / dot);
    normal[2] = static_cast<float>(nz / dot);
}
