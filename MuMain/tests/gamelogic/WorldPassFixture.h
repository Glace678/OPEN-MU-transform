// Purpose: place live, hidden and animated props in all 256 synthetic blocks.
// Entry points: ResetGrid, LinkIds and EvaluatePasses.
// Collaborators: Production frame and traversal, and the independent reference checks.
// Invariant: Storage addresses stay stable throughout each simulation.

#pragma once

#include "Engine/Object/WorldObjectPassClient.h"
#include "Engine/Object/WorldObjectFrameState.h"
#include <array>
#include <cstdlib>
#include <tuple>
#include <vector>

namespace WorldTest
{
constexpr int PerBlock = 6;
inline OBJECT props[256 * PerBlock];
inline constexpr int kinds[] = {0, 5, 16, 17, 19, 20, 21, 30, 31, 37, 56, 57, 66, 67, 68, 72, 76, 87, 88, 89,
                                 98, 100, 122, 126, 129, 159,
                                 MODEL_STORM2, MODEL_STORM3};
inline void (*actionHook)(OBJECT*) = nullptr;
inline void ResetGrid(int map, int camera, bool overhead = false)
{
    actionHook = nullptr;
    clearActionObjectCalls = 0;
    terrainAttributeCalls.clear();
    gMapManager.WorldActive = map;
    g_Camera = {{float(camera), float(camera + 400), 30.f}, overhead};
    g_iActionTime = 20;
    WorldObject::actionTicks.Reset();
    WorldObject::visibleObjects = 0;
    WorldTime = Time_Effect = 0;
    for (int id = 0; id < 256 * PerBlock; ++id)
    {
        OBJECT& o = props[id];
        o = OBJECT{};
        o.id = id;
        const int block = id / PerBlock, index = id % PerBlock;
        o.Type = kinds[id % std::size(kinds)];
        o.Next = index + 1 < PerBlock ? &props[id + 1] : nullptr;
        o.Prior = index > 0 ? &props[id - 1] : nullptr;
        o.Live = id % 17 != 0;
        o.m_bRenderAfterCharacter = id % 3 != 0;
        o.EnableBoneMatrix = id % 2 == 0;
        o.BoneTransform = o.localBone;
        o.CollisionRange = float(id % 9) * 0.25f;
        o.Position[0] = float((block / 16 * 16 + index * 2) * 100);
        o.Position[1] = float((block % 16 * 16 + index) * 100);
        o.Position[2] = float(id % 32);
        for (int k = 0; k < 3; ++k)
        {
            o.localBone[k] = o.Position[k] + float(k + 1) * 1.5f;
            o.BoundingBoxMin[k] = -float((id % 5 + k) * 2);
            o.BoundingBoxMax[k] = float(id % 33 + k);
        }
        ObjectBlock[block] = {&props[block * PerBlock], &props[block * PerBlock + PerBlock - 1], false};
    }
    recorded.clear();
}
inline std::vector<std::tuple<int, int, int>> LinkIds()
{
    std::vector<std::tuple<int, int, int>> links;
    for (const auto& block : ObjectBlock)
        for (auto* o = block.Head; o; o = o->Next)
            links.emplace_back(o->id, o->Prior ? o->Prior->id : -1, o->Next ? o->Next->id : -1);
    return links;
}
inline void EvaluatePasses()
{
    recorded.clear();
    RenderObjects();
    RenderObjects_AfterCharacter();
}
}
