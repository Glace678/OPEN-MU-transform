#include "Render/Models/BMDPoseDispatch.h"
#include "Render/Models/BMDPoseMath.h"
#include "Render/Models/BMDScalarSkin.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>

namespace Pose = Render::Skeletal::Pose;

namespace
{
constexpr float tolerance = 1e-5f;

bool Near(float a, float b)
{
    return std::abs(a - b) <= tolerance;
}

bool MatricesEqual(const Pose::Matrix& a, const Pose::Matrix& b)
{
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 4; ++column)
            if (!Near(a[row][column], b[row][column]))
                return false;
    return true;
}

bool ScalarSkinBinary32Contract()
{
    // (1+2^-23)*(1-2^-23) rounds to one in binary32; retaining a fused
    // product yields -2^-46 when subtracting one. Both dot orders are tested
    // with runtime inputs so that the optimizer cannot fold the witness away.
    volatile float epsilon = 0x1p-23f;
    const float hi = 1.f + epsilon, lo = 1.f - epsilon;
    const float lhs[3] = {hi, -1.f, 0.f}, rhs[3] = {lo, 1.f, 0.f};
    const float revLhs[3] = {-1.f, hi, 0.f}, revRhs[3] = {1.f, lo, 0.f};
    namespace Skin = Render::Skeletal::ScalarSkin;
    return Skin::Dot3(lhs, rhs) == 0.f && Skin::Dot3(revLhs, revRhs) == 0.f;
}

bool MatrixContract()
{
    // Rotation + nontrivial root placement, i.e. a linked sword under a scaled owner.
    Pose::Matrix parent{{0.f, -2.f, 0.f, 17.f}, {2.f, 0.f, 0.f, -8.f}, {0.f, 0.f, 2.f, 3.f}};
    Pose::Matrix child{{0.f, 0.f, 1.f, 5.f}, {1.f, 0.f, 0.f, 4.f}, {0.f, 1.f, 0.f, -2.f}};
    const Pose::Matrix expected{{-2.f, 0.f, 0.f, 9.f}, {0.f, 0.f, 2.f, 2.f}, {0.f, 2.f, 0.f, -1.f}};

    Pose::Matrix actual;
    Pose::Compose(parent, child, actual);
    if (!MatricesEqual(actual, expected))
        return false;
    Pose::Compose(parent, child, parent);
    if (!MatricesEqual(parent, expected))
        return false;

    Pose::Compose(Pose::Identity, child, child);
    Pose::ComposeScalar(Pose::Identity, child, actual);
    return MatricesEqual(child, actual);
}

bool AffineStressContract()
{
    std::uint32_t seed = 0x32d98c14u;
    const auto fill = [&seed](Pose::Matrix& matrix)
    {
        for (auto& row : matrix)
            for (float& value : row)
            {
                seed = seed * 1664525u + 1013904223u;
                value = static_cast<float>(static_cast<int>((seed >> 16) % 2049u) - 1024) / 128.f;
            }
    };

    for (int i = 0; i < 4096; ++i)
    {
        Pose::Matrix a, b, expected;
        fill(a);
        fill(b);
        Pose::ComposeScalar(a, b, expected);
        if (i % 2)
        {
            Pose::Compose(a, b, a);
            if (!MatricesEqual(a, expected))
                return false;
        }
        else
        {
            Pose::Compose(a, b, b);
            if (!MatricesEqual(b, expected))
                return false;
        }
    }
    return true;
}

bool KeyContract()
{
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    const auto infinity = std::numeric_limits<float>::infinity();
    const auto huge = std::numeric_limits<float>::max();
    const auto nearEnd = Pose::SampleKey(4.75f, 5);
    return Pose::SampleKey(nan, 5).index == 0 && Pose::SampleKey(infinity, 5).index == 0 &&
           Pose::SampleKey(-0.75f, 5).weight == 0.f && Pose::SampleKey(-3.f, 5).index == 0 &&
           Pose::SampleKey(huge, 5).index == 4 && Pose::SampleKey(5.5f, 5).index == 4 &&
           Pose::SampleKey(4.5f, 0).index == 0 && Pose::SampleKey(0.5f, 1).weight == 0.f &&
           nearEnd.index == 4 && nearEnd.weight == 0.75f &&
           Pose::RootCoordinate(1.f, 21.f, 0.f, 12.f, false, true) == 1.f &&
           Pose::RootCoordinate(1.f, 21.f, 1.f, 12.f, false, true) == 33.f &&
           Pose::RootCoordinate(1.f, 21.f, 0.5f, 12.f, false, true) == 17.f;
}

bool QuaternionContract()
{
    const float halfTurn[4] = {0.f, 0.f, 1.f, 0.f};
    const float opposite[4] = {0.f, 0.f, -1.f, 0.f};
    const float negatedIdentity[4] = {0.f, 0.f, 0.f, -1.f};
    constexpr float pi = 3.14159265358979323846f;

    float quaternion[4];
    Pose::Interpolate(Pose::IdentityQuaternion, halfTurn, 0.25f, quaternion);
    if (!Near(quaternion[2], std::sin(pi / 8.f)) || !Near(quaternion[3], std::cos(pi / 8.f)))
        return false;
    Pose::Interpolate(halfTurn, opposite, 0.47f, quaternion);
    if (!Near(quaternion[2], 1.f) || !Near(quaternion[3], 0.f))
        return false;
    Pose::Interpolate(Pose::IdentityQuaternion, negatedIdentity, 0.7f, quaternion);
    if (!Near(quaternion[2], 0.f) || !Near(quaternion[3], 1.f))
        return false;
    const float malformed[4] = {std::numeric_limits<float>::quiet_NaN(), 0.f, 0.f, 0.f};
    Pose::Interpolate(malformed, malformed, 0.f, quaternion);
    return Near(quaternion[0], 0.f) && Near(quaternion[3], 1.f);
}

bool SlerpPrecisionContract()
{
    // Exact interpolation from identity to a Z rotation reduces to sin/cos
    // of the angle times t. Compare matrix elements (not just quaternion
    // components) on both sides of both the current and old branch thresholds.
    constexpr std::array cosines{0.9499f, 0.95f, 0.9501f, 0.998f, 0.9994f, 0.9995f, 0.9996f, 0.9999f};
    constexpr float matrixTolerance = 1e-4f;
    float largestError = 0.f;
    for (const float cosine : cosines)
    {
        const float angle = std::acos(cosine);
        for (const float direction : {-1.f, 1.f})
        {
            const float target[4] = {0.f, 0.f, direction * std::sin(angle), direction * cosine};
            for (int sample = 0; sample < 64; ++sample)
            {
                const float t = static_cast<float>(sample) / 64.f;
                float q[4];
                Pose::Interpolate(Pose::IdentityQuaternion, target, t, q);
                const float cosineError = std::abs((1.f - 2.f * q[2] * q[2]) - std::cos(2.f * angle * t));
                const float sineError = std::abs(2.f * q[2] * q[3] - std::sin(2.f * angle * t));
                largestError = std::max(largestError, std::max(cosineError, sineError));
            }
        }
    }
    std::printf("Maximum adaptive rotation-matrix error at the Slerp/Nlerp boundary: %.9g\n", largestError);
    return largestError < matrixTolerance;
}

struct JobSlot
{
    Pose::Matrix product{};
    unsigned calls = 0;
};

constexpr std::size_t kCharacters = 160;
constexpr std::size_t kBones = 200;

void PoseJob(void* context, std::size_t index)
{
    auto& job = static_cast<JobSlot*>(context)[index];
    Pose::SetIdentity(job.product);
    const Pose::Matrix offset{{1.f, 0.f, 0.f, static_cast<float>(index)}, {0.f, 1.f, 0.f, 1.f}, {0.f, 0.f, 1.f, -1.f}};
    for (std::size_t bone = 0; bone < kBones; ++bone)
        Pose::Compose(job.product, offset, job.product);
    ++job.calls;
}

bool DispatchContract()
{
    Pose::Dispatch dispatch;
    std::array<JobSlot, kCharacters> slots{};
    constexpr unsigned frames = 64;
    unsigned parallelFrames = 0;
    for (unsigned frame = 0; frame < frames; ++frame)
    {
        if (dispatch.Run(slots.data(), slots.size(), PoseJob))
            ++parallelFrames;
        else
            for (std::size_t i = 0; i < slots.size(); ++i)
                PoseJob(slots.data(), i);
    }

    for (std::size_t i = 0; i < slots.size(); ++i)
    {
        if (slots[i].calls != frames || slots[i].product[0][3] != static_cast<float>(i * kBones) ||
            slots[i].product[1][3] != static_cast<float>(kBones))
            return false;
    }
    std::printf("%u/%u parallel frames, %zu character poses/frame, %zu bone products/frame\n",
                parallelFrames, frames, kCharacters, kCharacters * kBones);
    return true;
}
}

int main()
{
    if (!ScalarSkinBinary32Contract() || !MatrixContract() || !AffineStressContract() || !KeyContract() || !QuaternionContract() ||
        !SlerpPrecisionContract() || !DispatchContract())
    {
        std::fputs("BMD pose contract failed\n", stderr);
        return 1;
    }
    return 0;
}
