///////////////////////////////////////////////////////////////////////////////
// 3D Vector
///////////////////////////////////////////////////////////////////////////////
#include "Core/Math/ZzzMathLib.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

bool VectorCompare(const vec3_t v1, const vec3_t v2)
{
    for (int i = 0; i < 3; ++i)
    {
        if (!(fabsf(v1[i] - v2[i]) <= EPSILON_V))
        {
            return false;
        }
    }

    return true;
}

bool QuaternionCompare(const vec4_t v1, const vec4_t v2)
{
    for (int32_t i = 0; i < 4; ++i)
    {
        if (!(fabsf(v1[i] - v2[i]) <= EQUAL_EPSILON))
        {
            return false;
        }
    }

    return true;
}

void VectorInterpolation(vec3_t& v_out, const vec3_t& v_1, const vec3_t& v_2, const float fWeight)
{
    LInterpolationF(v_out[0], v_1[0], v_2[0], fWeight);
    LInterpolationF(v_out[1], v_1[1], v_2[1], fWeight);
    LInterpolationF(v_out[2], v_1[2], v_2[2], fWeight);
}

void VectorInterpolation_F(vec3_t& v_out, const vec3_t& v_1, const vec3_t& v_2, const float fArea, const float fCurrent)
{
    if (fArea == 0.0f || !std::isfinite(fArea) || !std::isfinite(fCurrent))
    {
        VectorCopy(v_1, v_out);
        return;
    }

    const float fWeight = fCurrent / fArea;
    if (!std::isfinite(fWeight))
    {
        VectorCopy(v_1, v_out);
        return;
    }

    VectorInterpolation(v_out, v_1, v_2, fWeight);
}

void VectorInterpolation_W(vec3_t& v_out, const vec3_t& v_1, const vec3_t& v_2, const float fWeight)
{
    VectorInterpolation(v_out, v_1, v_2, fWeight);
}

void VectorDistanceInterpolation_F(vec3_t& v_out, const vec3_t& v_Distance, const float fRate)
{
    v_out[0] = v_Distance[0] * fRate;
    v_out[1] = v_Distance[1] * fRate;
    v_out[2] = v_Distance[2] * fRate;
}

float VectorDistance3D(const vec3_t& vPosStart, const vec3_t& vPosEnd)
{
    vec3_t v3Dist;
    VectorSubtract(vPosEnd, vPosStart, v3Dist);
    return sqrtf(v3Dist[0] * v3Dist[0] + v3Dist[1] * v3Dist[1] + v3Dist[2] * v3Dist[2]);
}

void VectorDistance3D_Dir(const vec3_t& vPosStart, const vec3_t& vPosEnd, vec3_t& vDirDist)
{
    VectorSubtract(vPosStart, vPosEnd, vDirDist);
}

float VectorDistance3D_DirDist(const vec3_t& vPosStart, const vec3_t& vPosEnd, vec3_t& vOut)
{
    VectorSubtract(vPosEnd, vPosStart, vOut);
    return sqrtf(vOut[0] * vOut[0] + vOut[1] * vOut[1] + vOut[2] * vOut[2]);
}

vec_t Q_rint(vec_t in)
{
    return floorf(in + 0.5f);
}

void VectorMul(vec3_t va, vec3_t vb, vec3_t vc)
{
    vc[0] = va[0] * vb[0];
    vc[1] = va[1] * vb[1];
    vc[2] = va[2] * vb[2];
}

void VectorMulF(const vec3_t vIn01, const float fIn01, vec3_t vOut)
{
    vOut[0] = vIn01[0] * fIn01;
    vOut[1] = vIn01[1] * fIn01;
    vOut[2] = vIn01[2] * fIn01;
}

void VectorDivF(const vec3_t vIn01, const float fIn01, vec3_t vOut)
{
    if (fIn01 == 0.0f || !std::isfinite(fIn01))
    {
        VectorFill(vOut, 0.0f);
        return;
    }
    vOut[0] = vIn01[0] / fIn01;
    vOut[1] = vIn01[1] / fIn01;
    vOut[2] = vIn01[2] / fIn01;
}

void VectorDivFSelf(vec3_t vInOut, const float fIn01)
{
    if (fIn01 == 0.0f || !std::isfinite(fIn01))
    {
        VectorFill(vInOut, 0.0f);
        return;
    }
    vInOut[0] = vInOut[0] / fIn01;
    vInOut[1] = vInOut[1] / fIn01;
    vInOut[2] = vInOut[2] / fIn01;
}

void VectorDistNormalize(const vec3_t vInFrom, const vec3_t vInTo, vec3_t vOut)
{
    VectorSubtract(vInTo, vInFrom, vOut);
    VectorNormalize(vOut);
}

void VectorMA(vec3_t va, float scale, vec3_t vb, vec3_t vc)
{
    vc[0] = va[0] + scale * vb[0];
    vc[1] = va[1] + scale * vb[1];
    vc[2] = va[2] + scale * vb[2];
}

void CrossProduct(vec3_t v1, vec3_t v2, vec3_t cross)
{
    const float crossX = v1[1] * v2[2] - v1[2] * v2[1];
    const float crossY = v1[2] * v2[0] - v1[0] * v2[2];
    const float crossZ = v1[0] * v2[1] - v1[1] * v2[0];
    cross[0]           = crossX;
    cross[1]           = crossY;
    cross[2]           = crossZ;
}

vec_t VectorNormalize(vec3_t v)
{
    const float lengthSquared = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    if (lengthSquared >= std::numeric_limits<float>::min() && std::isfinite(lengthSquared)) [[likely]]
    {
        const float length = sqrtf(lengthSquared);
        for (int i = 0; i < 3; ++i)
        {
            v[i] /= length;
        }
        return length;
    }

    if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2]))
    {
        VectorFill(v, 0.0f);
        return 0.0f;
    }

    const double dx           = static_cast<double>(v[0]);
    const double dy           = static_cast<double>(v[1]);
    const double dz           = static_cast<double>(v[2]);
    const double lengthDouble = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (lengthDouble == 0.0)
    {
        return 0.0f;
    }

    v[0] = static_cast<float>(dx / lengthDouble);
    v[1] = static_cast<float>(dy / lengthDouble);
    v[2] = static_cast<float>(dz / lengthDouble);
    return static_cast<float>(lengthDouble);
}

void VectorInverse(vec3_t v)
{
    v[0] = -v[0];
    v[1] = -v[1];
    v[2] = -v[2];
}

void ClearBounds(vec3_t mins, vec3_t maxs)
{
    mins[0] = mins[1] = mins[2] = 99999;
    maxs[0] = maxs[1] = maxs[2] = -99999;
}

void AddPointToBounds(vec3_t v, vec3_t mins, vec3_t maxs)
{
    int   i;
    vec_t val;

    for (i = 0; i < 3; i++)
    {
        val = v[i];
        if (val < mins[i])
            mins[i] = val;
        if (val > maxs[i])
            maxs[i] = val;
    }
}

void AngleMatrix(const vec3_t angles, float (*matrix)[4])
{
    float angle;
    float sr, sp, sy, cr, cp, cy;

    angle = angles[2] * (Q_PI * 2 / 360);
    sy    = sinf(angle);
    cy    = cosf(angle);
    angle = angles[1] * (Q_PI * 2 / 360);
    sp    = sinf(angle);
    cp    = cosf(angle);
    angle = angles[0] * (Q_PI * 2 / 360);
    sr    = sinf(angle);
    cr    = cosf(angle);

    // matrix = (Z * Y) * X
    matrix[0][0] = cp * cy;
    matrix[1][0] = cp * sy;
    matrix[2][0] = -sp;
    matrix[0][1] = sr * sp * cy + cr * -sy;
    matrix[1][1] = sr * sp * sy + cr * cy;
    matrix[2][1] = sr * cp;
    matrix[0][2] = (cr * sp * cy + -sr * -sy);
    matrix[1][2] = (cr * sp * sy + -sr * cy);
    matrix[2][2] = cr * cp;
    matrix[0][3] = 0.0;
    matrix[1][3] = 0.0;
    matrix[2][3] = 0.0;
}

void AngleIMatrix(const vec3_t angles, float matrix[3][4])
{
    float angle;
    float sr, sp, sy, cr, cp, cy;

    angle = angles[2] * (Q_PI * 2 / 360);
    sy    = sinf(angle);
    cy    = cosf(angle);
    angle = angles[1] * (Q_PI * 2 / 360);
    sp    = sinf(angle);
    cp    = cosf(angle);
    angle = angles[0] * (Q_PI * 2 / 360);
    sr    = sinf(angle);
    cr    = cosf(angle);

    // matrix = (Z * Y) * X
    matrix[0][0] = cp * cy;
    matrix[0][1] = cp * sy;
    matrix[0][2] = -sp;
    matrix[1][0] = sr * sp * cy + cr * -sy;
    matrix[1][1] = sr * sp * sy + cr * cy;
    matrix[1][2] = sr * cp;
    matrix[2][0] = (cr * sp * cy + -sr * -sy);
    matrix[2][1] = (cr * sp * sy + -sr * cy);
    matrix[2][2] = cr * cp;
    matrix[0][3] = 0.0f;
    matrix[1][3] = 0.0f;
    matrix[2][3] = 0.0f;
}

void R_ConcatTransforms(const float in1[3][4], const float in2[3][4], float out[3][4])
{
    float result[3][4];
    result[0][0] = in1[0][0] * in2[0][0] + in1[0][1] * in2[1][0] + in1[0][2] * in2[2][0];
    result[0][1] = in1[0][0] * in2[0][1] + in1[0][1] * in2[1][1] + in1[0][2] * in2[2][1];
    result[0][2] = in1[0][0] * in2[0][2] + in1[0][1] * in2[1][2] + in1[0][2] * in2[2][2];
    result[0][3] = in1[0][0] * in2[0][3] + in1[0][1] * in2[1][3] + in1[0][2] * in2[2][3] + in1[0][3];
    result[1][0] = in1[1][0] * in2[0][0] + in1[1][1] * in2[1][0] + in1[1][2] * in2[2][0];
    result[1][1] = in1[1][0] * in2[0][1] + in1[1][1] * in2[1][1] + in1[1][2] * in2[2][1];
    result[1][2] = in1[1][0] * in2[0][2] + in1[1][1] * in2[1][2] + in1[1][2] * in2[2][2];
    result[1][3] = in1[1][0] * in2[0][3] + in1[1][1] * in2[1][3] + in1[1][2] * in2[2][3] + in1[1][3];
    result[2][0] = in1[2][0] * in2[0][0] + in1[2][1] * in2[1][0] + in1[2][2] * in2[2][0];
    result[2][1] = in1[2][0] * in2[0][1] + in1[2][1] * in2[1][1] + in1[2][2] * in2[2][1];
    result[2][2] = in1[2][0] * in2[0][2] + in1[2][1] * in2[1][2] + in1[2][2] * in2[2][2];
    result[2][3] = in1[2][0] * in2[0][3] + in1[2][1] * in2[1][3] + in1[2][2] * in2[2][3] + in1[2][3];
    std::memcpy(out, result, sizeof(result));
}

void VectorRotate(const vec3_t in1, const float in2[3][4], vec3_t out)
{
    const float rotatedX = DotProduct(in1, in2[0]);
    const float rotatedY = DotProduct(in1, in2[1]);
    const float rotatedZ = DotProduct(in1, in2[2]);
    out[0]               = rotatedX;
    out[1]               = rotatedY;
    out[2]               = rotatedZ;
}

// rotate by the inverse of the matrix
void VectorIRotate(const vec3_t in1, const float in2[3][4], vec3_t out)
{
    const float rotatedX = in1[0] * in2[0][0] + in1[1] * in2[1][0] + in1[2] * in2[2][0];
    const float rotatedY = in1[0] * in2[0][1] + in1[1] * in2[1][1] + in1[2] * in2[2][1];
    const float rotatedZ = in1[0] * in2[0][2] + in1[1] * in2[1][2] + in1[2] * in2[2][2];
    out[0]               = rotatedX;
    out[1]               = rotatedY;
    out[2]               = rotatedZ;
}

void VectorTranslate(const vec3_t in1, const float in2[3][4], vec3_t out)
{
    out[0] = in1[0] + in2[0][3];
    out[1] = in1[1] + in2[1][3];
    out[2] = in1[2] + in2[2][3];
}

void VectorTransform(const vec3_t in1, const float in2[3][4], vec3_t out)
{
    const float transformedX = DotProduct(in1, in2[0]) + in2[0][3];
    const float transformedY = DotProduct(in1, in2[1]) + in2[1][3];
    const float transformedZ = DotProduct(in1, in2[2]) + in2[2][3];
    out[0]                   = transformedX;
    out[1]                   = transformedY;
    out[2]                   = transformedZ;
}

void AngleQuaternion(const vec3_t angles, vec4_t quaternion)
{
    float angle;
    float sr, sp, sy, cr, cp, cy;

    // FIXME: rescale the inputs to 1/2 angle
    angle = angles[2] * 0.5;
    sy    = sinf(angle);
    cy    = cosf(angle);
    angle = angles[1] * 0.5;
    sp    = sinf(angle);
    cp    = cosf(angle);
    angle = angles[0] * 0.5;
    sr    = sinf(angle);
    cr    = cosf(angle);

    quaternion[0] = sr * cp * cy - cr * sp * sy;  // X
    quaternion[1] = cr * sp * cy + sr * cp * sy;  // Y
    quaternion[2] = cr * cp * sy - sr * sp * cy;  // Z
    quaternion[3] = cr * cp * cy + sr * sp * sy;  // W
}

void QuaternionMatrix(const vec4_t quaternion, float matrix[3][4])
{
    matrix[0][0] = 1.0f - 2.0f * quaternion[1] * quaternion[1] - 2.0f * quaternion[2] * quaternion[2];
    matrix[1][0] = 2.0f * quaternion[0] * quaternion[1] + 2.0f * quaternion[3] * quaternion[2];
    matrix[2][0] = 2.0f * quaternion[0] * quaternion[2] - 2.0f * quaternion[3] * quaternion[1];

    matrix[0][1] = 2.0f * quaternion[0] * quaternion[1] - 2.0f * quaternion[3] * quaternion[2];
    matrix[1][1] = 1.0f - 2.0f * quaternion[0] * quaternion[0] - 2.0f * quaternion[2] * quaternion[2];
    matrix[2][1] = 2.0f * quaternion[1] * quaternion[2] + 2.0f * quaternion[3] * quaternion[0];

    matrix[0][2] = 2.0f * quaternion[0] * quaternion[2] + 2.0f * quaternion[3] * quaternion[1];
    matrix[1][2] = 2.0f * quaternion[1] * quaternion[2] - 2.0f * quaternion[3] * quaternion[0];
    matrix[2][2] = 1.0f - 2.0f * quaternion[0] * quaternion[0] - 2.0f * quaternion[1] * quaternion[1];
}

void QuaternionSlerp(const vec4_t p, vec4_t q, float t, vec4_t qt)
{
    int   i;
    float omega, cosom, sinom, sclp, sclq;

    // Work on a local copy so caller-owned q is never mutated.
    vec4_t targetQ = {q[0], q[1], q[2], q[3]};

    // decide if one of the quaternions is backwards
    float a = 0;
    float b = 0;
    for (i = 0; i < 4; i++)
    {
        a += (p[i] - targetQ[i]) * (p[i] - targetQ[i]);
        b += (p[i] + targetQ[i]) * (p[i] + targetQ[i]);
    }
    if (a > b)
    {
        for (i = 0; i < 4; i++)
        {
            targetQ[i] = -targetQ[i];
        }
    }

    cosom = p[0] * targetQ[0] + p[1] * targetQ[1] + p[2] * targetQ[2] + p[3] * targetQ[3];

    if ((1.0 + cosom) > 0.00000001)
    {
        if ((1.0 - cosom) > 0.00000001)
        {
            omega = acos(cosom);
            sinom = sinf(omega);
            sclp  = sinf((1.0 - t) * omega) / sinom;
            sclq  = sinf(t * omega) / sinom;
        }
        else
        {
            sclp = 1.0f - t;
            sclq = t;
        }
        for (i = 0; i < 4; i++)
        {
            qt[i] = sclp * p[i] + sclq * targetQ[i];
        }
    }
    else
    {
        const vec4_t orthoQ = {-p[1], p[0], -p[3], p[2]};
        sclp                = sinf((1.0 - t) * 0.5 * Q_PI);
        sclq                = sinf(t * 0.5 * Q_PI);
        for (i = 0; i < 4; i++)
        {
            qt[i] = sclp * p[i] + sclq * orthoQ[i];
        }
    }
}

void FaceNormalize(vec3_t v1, vec3_t v2, vec3_t v3, vec3_t Normal)
{
    const double ux = static_cast<double>(v2[0]) - static_cast<double>(v1[0]);
    const double uy = static_cast<double>(v2[1]) - static_cast<double>(v1[1]);
    const double uz = static_cast<double>(v2[2]) - static_cast<double>(v1[2]);

    const double wx = static_cast<double>(v3[0]) - static_cast<double>(v1[0]);
    const double wy = static_cast<double>(v3[1]) - static_cast<double>(v1[1]);
    const double wz = static_cast<double>(v3[2]) - static_cast<double>(v1[2]);

    const double nx = uy * wz - wy * uz;
    const double ny = uz * wx - wz * ux;
    const double nz = ux * wy - wx * uy;

    const double length = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (!(length > 0.0) || !std::isfinite(length))
    {
        Normal[0] = 0.0f;
        Normal[1] = 0.0f;
        Normal[2] = 0.0f;
        return;
    }

    Normal[0] = static_cast<float>(nx / length);
    Normal[1] = static_cast<float>(ny / length);
    Normal[2] = static_cast<float>(nz / length);
}

float VectorDistance2D(vec3_t va, vec3_t vb)
{
    float dx = va[0] - vb[0];
    float dy = va[1] - vb[1];
    return sqrtf(dx * dx + dy * dy);
}

void QuaternionNLERP(const vec4_t p, const vec4_t q, float t, vec4_t qt)
{
    // Ensure shortest path around 4D sphere
    float cosom  = p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3];
    float scaleP = 1.0f - t;
    float scaleQ = (cosom < 0.0f) ? -t : t;

    float rx = scaleP * p[0] + scaleQ * q[0];
    float ry = scaleP * p[1] + scaleQ * q[1];
    float rz = scaleP * p[2] + scaleQ * q[2];
    float rw = scaleP * p[3] + scaleQ * q[3];

    float lenSq = rx * rx + ry * ry + rz * rz + rw * rw;
    if (lenSq > 1e-6f)
    {
        float invLen = 1.0f / sqrtf(lenSq);
        qt[0]        = rx * invLen;
        qt[1]        = ry * invLen;
        qt[2]        = rz * invLen;
        qt[3]        = rw * invLen;
    }
    else
    {
        qt[0] = p[0];
        qt[1] = p[1];
        qt[2] = p[2];
        qt[3] = p[3];
    }
}