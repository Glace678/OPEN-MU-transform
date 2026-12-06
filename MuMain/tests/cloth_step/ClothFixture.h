// 职责：提供相同骨骼、材质、风场和碰撞球给当前解算器与归档原版。
// 不变量：旧、新两端实例化同一模板；不在夹具内重写积分或约束。
#pragma once

#include "stdafx.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "World/MapInfra/MapManager.h"

namespace ClothFixture
{
constexpr int columns = 8, rows = 8, count = columns * rows;
constexpr double periodMs = 40.;
constexpr float timeStep = 0.005f;
constexpr int substeps = 5;

struct Scene
{
    OBJECT owner;
    vec34_t bone[1]{};
    BMD model;
    Scene()
    {
        WorldTime = 0.;
        FPS_ANIMATION_FACTOR = 1.f;
        gMapManager.WorldActive = 0;
        Models = &model;
        owner.Type = 0;
        owner.BoneTransform = bone;
        owner.Teleport = 0;
        Vector(0.f, 0.f, 0.f, owner.Angle);
        Vector(0.f, 0.f, 0.f, owner.Position);
        bone[0][0][2] = 1.f;
        bone[0][1][1] = -1.f;
        bone[0][2][0] = 1.f;
    }
    ~Scene() { Models = nullptr; }
};

template<class Cloth>
bool Attach(Cloth& cloth, OBJECT& owner, DWORD type)
{
    if (!cloth.Create(&owner, 0, 0.f, 20.f, 0.f, columns, rows, 52.f, 84.f, 1, 1, type)) return false;
    // 橡胶二型保留原随机分支，但范围为一，给新旧端完全相同的风输入。
    cloth.SetWindMinMax(45, 1);
    cloth.AddCollisionSphere(0.f, 20.f, -30.f, 14.f, 0);
    cloth.AddCollisionSphere(-6.f, 20.f, -56.f, 12.f, 0);
    return true;
}
}
