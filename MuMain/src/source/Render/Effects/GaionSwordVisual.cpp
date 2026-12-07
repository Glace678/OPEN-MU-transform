// 职责：计算帝国守护者的剑部位和发光节点。
// 入口：DrawGaionSword 与 EmitGaionSword。
// 上游：模拟步及普通模型绘制。
// 下游：BMD 姿态与纹理提交。
// 不变量：定长暂存区；骨骼及网格必须在真实模型范围内。
#include "stdafx.h"
#include "EffectPools.h"
#include "EffectStep.h"
#include "OwnerLease.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "ZzzEffect.h"
#include "Render/Effects/EffectRegistry.h"
#include "Audio/DSPlaySound.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInterface.h"
#include "Scenes/MainScene.h"

#include "TickEmissions.h"
namespace Render::Effects
{
namespace
{
constexpr int jewels[5][11] = {
    {2, 3, 13, 12, 5, 6, 1, 8, 9, 10, 4}, {9, 10, 13, 6, 1, 7, 2, 4, 3, 11, 8}, {1, 2, 3, 4, 5, 6, 12, 8, 9, 10, 7},
    {3, 10, 4, 12, 2, 9, 5, 7, 6, 8, 1},  {10, 11, 1, 2, 3, 4, 5, 6, 7, 8, 9},
};
constexpr int links[]{4, 2, 8, 10, 6};
bool          SwordPose(OBJECT* o, BMD& model, vec3_t (&out)[MAX_BONES], bool drawVertices)
{
    const int kind = o->Type - MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_;
    if (kind < 0 || kind >= 5 || model.NumBones <= 0 || model.NumBones > MAX_BONES)
        return false;
    if (o->ChromeEnable)
    {
        if (!o->Owner || o->Owner->Type < 0 || o->Owner->Type >= MAX_MODELS)
            return false;
        BMD& parent = Models[o->Owner->Type];
        if (links[kind] >= parent.NumBones || parent.NumBones > MAX_BONES)
            return false;
        vec3_t attachment{};
        model.AnimationTransformWithAttachHighModel_usingGlobalTM(o->Owner, &parent, links[kind], attachment, out,
                                                                  drawVertices);
        return true;
    }
    if (drawVertices)
    {
        model.BodyHeight     = 0.f;
        model.ContrastEnable = o->ContrastEnable;
        BodyLight(o, &model);
        model.BodyScale     = o->Scale;
        model.CurrentAction = o->CurrentAction;
        VectorCopy(o->Position, model.BodyOrigin);
        model.Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                        o->HeadAngle, false, true);
        model.Transform(BoneTransform, o->BoundingBoxMin, o->BoundingBoxMax, &o->OBB, false);
    }
    model.AnimationTransformOnlySelf(out, o);
    return true;
}
}

void EmitGaionSword(OBJECT* o)
{
    if (o->SubType == 20)
        return;
    BMD&   model = Models[o->Type];
    vec3_t positions[MAX_BONES]{};
    if (!SwordPose(o, model, positions, false))
        return;
    const auto& layout = jewels[o->Type - MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_];
    vec3_t      red{1.f, .4f, .1f}, blue{.3f, .3f, 1.f};
    for (int i = 0; i < 11; ++i)
    {
        const int bone = layout[i];
        if (bone < 0 || bone >= model.NumBones)
            continue;
        const float scale = i < 9 ? 1.5f : 1.f;
        if (i < 2)
            CreateSprite(BITMAP_LIGHT_RED, positions[bone], 1.3f, red, o);
        else
            CreateSprite(BITMAP_LIGHT, positions[bone], scale, blue, o);
    }
}

void DrawGaionSword(OBJECT* o)
{
    BMD&   model = Models[o->Type];
    vec3_t positions[MAX_BONES]{};
    if (!SwordPose(o, model, positions, true))
        return;
    model.LightEnable = true;
    const int meshes  = std::min<int>(3, model.NumMeshs);
    for (int i = 0; i < meshes; ++i)
    {
        Vector(1.f, 1.f, 1.f, model.BodyLight);
        if (i == 2)
            Vector(.2f, .2f, 1.f, model.BodyLight);
        const int   flags = i == 0 ? RENDER_TEXTURE : RENDER_TEXTURE | RENDER_BRIGHT;
        const float alpha = i == 2 ? 1.f : o->Alpha;
        model.RenderMesh(i, flags, alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                         o->BlendMeshTexCoordV);
    }
}
}
