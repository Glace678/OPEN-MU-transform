// Standalone C++20 synthetic BMD regression tests for OMU-13:
// dummy, unkeyed, and null-track bones inherit their parent or placement matrix
// while out-of-range and empty-model slots remain identity.

#include "Render/Models/BMDPoseMath.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace Pose = Render::Skeletal::Pose;

namespace
{
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTolerance = 1e-4f;
constexpr int kMaxBones = 200;

struct SyntheticTrack
{
    std::vector<std::array<float, 3>> position;
    std::vector<std::array<float, 4>> quaternion;
};

struct SyntheticBone
{
    short parent = -1;
    bool dummy = false;
    bool hasTrack = true;
    std::vector<SyntheticTrack> actions;
};

struct SyntheticAction
{
    short numAnimationKeys = 0;
};

struct SyntheticModel
{
    std::vector<SyntheticBone> bones;
    std::vector<SyntheticAction> actions;
};

void BuildPlacement(const float anglesDeg[3], float scale, const float origin[3], Pose::Matrix& placement)
{
    const float yaw = anglesDeg[2] * (kPi / 180.f);
    const float pitch = anglesDeg[1] * (kPi / 180.f);
    const float roll = anglesDeg[0] * (kPi / 180.f);
    const float sy = std::sin(yaw), cy = std::cos(yaw);
    const float sp = std::sin(pitch), cp = std::cos(pitch);
    const float sr = std::sin(roll), cr = std::cos(roll);

    placement[0][0] = (cp * cy) * scale;
    placement[1][0] = (cp * sy) * scale;
    placement[2][0] = (-sp) * scale;
    placement[0][1] = (sr * sp * cy - cr * sy) * scale;
    placement[1][1] = (sr * sp * sy + cr * cy) * scale;
    placement[2][1] = (sr * cp) * scale;
    placement[0][2] = (cr * sp * cy + sr * sy) * scale;
    placement[1][2] = (cr * sp * sy - sr * cy) * scale;
    placement[2][2] = (cr * cp) * scale;
    placement[0][3] = origin[0];
    placement[1][3] = origin[1];
    placement[2][3] = origin[2];
}

void QuaternionToMatrix(const float q[4], Pose::Matrix& out)
{
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    out[0][0] = 1.f - 2.f * (y * y + z * z);
    out[0][1] = 2.f * (x * y - w * z);
    out[0][2] = 2.f * (x * z + w * y);
    out[0][3] = 0.f;
    out[1][0] = 2.f * (x * y + w * z);
    out[1][1] = 1.f - 2.f * (x * x + z * z);
    out[1][2] = 2.f * (y * z - w * x);
    out[1][3] = 0.f;
    out[2][0] = 2.f * (x * z - w * y);
    out[2][1] = 2.f * (y * z + w * x);
    out[2][2] = 1.f - 2.f * (x * x + y * y);
    out[2][3] = 0.f;
}

void BuildLocal(const SyntheticBone& bone, unsigned int action, Pose::KeySample key, Pose::Matrix& local)
{
    const auto& track = bone.actions[action];
    if (track.position.empty())
    {
        Pose::SetIdentity(local);
        return;
    }
    const int idx = std::min(key.index, static_cast<int>(track.position.size()) - 1);
    const float* quat = track.quaternion.empty() ? Pose::IdentityQuaternion : track.quaternion[idx].data();
    QuaternionToMatrix(quat, local);
    for (int axis = 0; axis < 3; ++axis)
        local[axis][3] = track.position[idx][axis];
}

// Mirrors EvaluateBones in MuMain/src/source/Render/Models/ZzzBMD.cpp.
void EvaluateSyntheticBones(const SyntheticModel& model, Pose::Matrix* output, int capacity,
                            const Pose::Matrix& placement, unsigned int action, float frame)
{
    if (!output || capacity <= 0)
        return;
    const int limit = std::clamp<int>(static_cast<int>(model.bones.size()), 0, std::min(capacity, kMaxBones));
    if (model.actions.empty())
    {
        for (int i = 0; i < capacity; ++i)
            Pose::SetIdentity(output[i]);
        return;
    }

    const unsigned int resolvedAction = action < model.actions.size() ? action : 0u;
    const int keyCount = model.actions[resolvedAction].numAnimationKeys;
    const auto sample = Pose::SampleKey(frame, keyCount);
    const bool hasKeys = keyCount > 0;

    for (int i = 0; i < limit; ++i)
    {
        const auto& bone = model.bones[i];
        const auto& parent = (bone.parent >= 0 && bone.parent < i) ? output[bone.parent] : placement;
        if (!hasKeys || bone.dummy || !bone.hasTrack || bone.actions.empty())
        {
            std::memcpy(output[i], parent, sizeof(Pose::Matrix));
            continue;
        }

        Pose::Matrix local;
        BuildLocal(bone, resolvedAction, sample, local);
        Pose::Compose(parent, local, output[i]);
    }
    for (int i = limit; i < capacity; ++i)
        Pose::SetIdentity(output[i]);
}

float PositionL2Error(const Pose::Matrix& matrix, float expectedX, float expectedY, float expectedZ)
{
    const float dx = matrix[0][3] - expectedX;
    const float dy = matrix[1][3] - expectedY;
    const float dz = matrix[2][3] - expectedZ;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

bool MatricesEqual(const Pose::Matrix& a, const Pose::Matrix& b)
{
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 4; ++col)
            if (std::abs(a[row][col] - b[row][col]) > kTolerance)
                return false;
    return true;
}

SyntheticBone MakeKeyedBone(short parent, float x, float y, float z)
{
    SyntheticBone bone;
    bone.parent = parent;
    bone.dummy = false;
    bone.hasTrack = true;
    SyntheticTrack track;
    track.position.push_back({x, y, z});
    track.quaternion.push_back({0.f, 0.f, 0.f, 1.f});
    bone.actions.push_back(track);
    return bone;
}

bool TestDummyRootWithRotatedTranslation()
{
    SyntheticModel model;
    model.actions.push_back({1});
    SyntheticBone dummyRoot;
    dummyRoot.parent = -1;
    dummyRoot.dummy = true;
    dummyRoot.hasTrack = false;
    model.bones.push_back(dummyRoot);
    model.bones.push_back(MakeKeyedBone(0, 10.f, 0.f, 0.f));

    const float angles[3] = {0.f, 0.f, 90.f};
    const float origin[3] = {100.f, 200.f, 300.f};
    Pose::Matrix placement;
    BuildPlacement(angles, 1.f, origin, placement);

    std::array<Pose::Matrix, 4> out{};
    EvaluateSyntheticBones(model, out.data(), static_cast<int>(out.size()), placement, 0, 0.f);

    const float childError = PositionL2Error(out[1], 100.f, 210.f, 300.f);
    std::printf("DummyRootWithRotatedTranslation child L2_err=%.6f\n", childError);
    return MatricesEqual(out[0], placement) && childError <= kTolerance &&
           MatricesEqual(out[2], Pose::Identity) && MatricesEqual(out[3], Pose::Identity);
}

bool TestScaledDummyRootAndMultiLevelChain()
{
    SyntheticModel model;
    model.actions.push_back({1});
    SyntheticBone dummyRoot{-1, true, false, {}};
    SyntheticBone dummyMid{0, true, false, {}};
    SyntheticBone keyedChild = MakeKeyedBone(1, 10.f, 0.f, 0.f);
    SyntheticBone dummyLeaf{2, true, false, {}};
    SyntheticBone keyedGrandchild = MakeKeyedBone(3, 0.f, 5.f, 2.f);
    model.bones = {dummyRoot, dummyMid, keyedChild, dummyLeaf, keyedGrandchild};

    const float angles[3] = {0.f, 0.f, 90.f};
    const float origin[3] = {100.f, 200.f, 300.f};
    Pose::Matrix placement;
    BuildPlacement(angles, 2.f, origin, placement);

    std::array<Pose::Matrix, 6> out{};
    EvaluateSyntheticBones(model, out.data(), static_cast<int>(out.size()), placement, 0, 0.f);

    // Local (10,0,0) rotated +90 deg Z and scaled 2x => (0, 20, 0) + (100,200,300) = (100, 220, 300).
    const float childError = PositionL2Error(out[2], 100.f, 220.f, 300.f);
    // Grandchild local (0,5,2) rotated +90 deg Z and scaled 2x => (-10, 0, 4) + (100,220,300) = (90, 220, 304).
    const float grandError = PositionL2Error(out[4], 90.f, 220.f, 304.f);
    std::printf("ScaledMultiLevelDummyChain child L2_err=%.6f grandchild L2_err=%.6f\n", childError, grandError);
    return MatricesEqual(out[0], placement) && MatricesEqual(out[1], placement) &&
           childError <= kTolerance && MatricesEqual(out[3], out[2]) &&
           grandError <= kTolerance && MatricesEqual(out[5], Pose::Identity);
}

bool TestUnkeyedAnimationInheritsPlacement()
{
    SyntheticModel model;
    model.actions.push_back({0});  // !hasKeys
    model.bones.push_back(MakeKeyedBone(-1, 5.f, 0.f, 0.f));
    model.bones.push_back(MakeKeyedBone(0, 7.f, 0.f, 0.f));

    const float angles[3] = {0.f, 0.f, 90.f};
    const float origin[3] = {50.f, 60.f, 70.f};
    Pose::Matrix placement;
    BuildPlacement(angles, 1.5f, origin, placement);

    std::array<Pose::Matrix, 4> out{};
    EvaluateSyntheticBones(model, out.data(), static_cast<int>(out.size()), placement, 0, 0.f);
    return MatricesEqual(out[0], placement) && MatricesEqual(out[1], placement) &&
           MatricesEqual(out[2], Pose::Identity) && MatricesEqual(out[3], Pose::Identity);
}

bool TestNullTrackAndInvalidParentsAndEmptyModel()
{
    SyntheticModel model;
    model.actions.push_back({1});
    model.bones.push_back(MakeKeyedBone(-1, 10.f, 0.f, 0.f));
    SyntheticBone nullTrack{0, false, false, {}};
    SyntheticBone selfParent{2, true, false, {}};
    SyntheticBone outOfOrderParent{99, true, false, {}};
    model.bones.push_back(nullTrack);
    model.bones.push_back(selfParent);
    model.bones.push_back(outOfOrderParent);

    const float angles[3] = {0.f, 0.f, 0.f};
    const float origin[3] = {10.f, 20.f, 30.f};
    Pose::Matrix placement;
    BuildPlacement(angles, 1.f, origin, placement);

    std::array<Pose::Matrix, 5> out{};
    EvaluateSyntheticBones(model, out.data(), static_cast<int>(out.size()), placement, 0, 0.f);
    if (!MatricesEqual(out[1], out[0]) || !MatricesEqual(out[2], placement) ||
        !MatricesEqual(out[3], placement) || !MatricesEqual(out[4], Pose::Identity))
        return false;

    SyntheticModel emptyModel;
    emptyModel.bones.push_back(MakeKeyedBone(-1, 1.f, 2.f, 3.f));
    EvaluateSyntheticBones(emptyModel, out.data(), static_cast<int>(out.size()), placement, 0, 0.f);
    for (const auto& matrix : out)
        if (!MatricesEqual(matrix, Pose::Identity))
            return false;
    return true;
}
}

int main()
{
    if (!TestDummyRootWithRotatedTranslation() || !TestScaledDummyRootAndMultiLevelChain() ||
        !TestUnkeyedAnimationInheritsPlacement() || !TestNullTrackAndInvalidParentsAndEmptyModel())
    {
        std::fputs("BMD dummy bone inheritance contract failed\n", stderr);
        return 1;
    }
    return 0;
}
