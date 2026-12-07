// 职责：用经过验证的挂接对象解析手部位置。
// 入口：SampleHand。
// 上游：粒子的固定步模拟。
// 下游：模型骨骼变换。
// 不变量：无角色、空骨架和越界链接一律使用挂接对象的位置。
#pragma once
#include <algorithm>
#include "OwnerLease.h"

namespace Render::Effects
{
OwnerLease& ParticleLease(int index);
void        SetHandAnchor(int index, const float* point);
bool        ReadHandAnchor(int index, float* point);

template <class Particle, class Object, class Character, class Transform>
void SampleHand(Particle& particle, const Object& owner, const Character* character, int modelBones, int capacity,
                Transform transform)
{
    std::copy_n(owner.Position, 3, particle.Position);
    if (!character || !owner.BoneTransform)
        return;
    const int hand = static_cast<unsigned>(particle.SubType) & 1u;
    const int bone = character->Weapon[hand].LinkBone;
    if (bone < 0 || bone >= modelBones || bone >= capacity)
        return;
    transform(bone);
}
}
