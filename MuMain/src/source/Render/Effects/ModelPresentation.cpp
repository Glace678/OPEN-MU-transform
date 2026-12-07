// 职责：构造不拥有引擎堆资源的绘制视图。
// 入口：CopyModelForDraw。
// 上游：绘制调度与特效插值。
// 下游：模型渲染与材质辅助函数。
// 不变量：辅助函数只能改绘制副本；不复制模拟插值容器。
#include "stdafx.h"
#include "ModelPresentation.h"
#include <cstring>

namespace Render::Effects
{
namespace
{
void CopyIdentityAndFlags(OBJECT& draw, const OBJECT& source)
{
    draw.Live                    = source.Live;
    draw.bBillBoard              = source.bBillBoard;
    draw.m_bCollisionCheck       = source.m_bCollisionCheck;
    draw.m_bRenderShadow         = source.m_bRenderShadow;
    draw.EnableShadow            = source.EnableShadow;
    draw.LightEnable             = source.LightEnable;
    draw.m_bActionStart          = source.m_bActionStart;
    draw.m_bRenderAfterCharacter = source.m_bRenderAfterCharacter;
    draw.Visible                 = source.Visible;
    draw.AlphaEnable             = source.AlphaEnable;
    draw.EnableBoneMatrix        = source.EnableBoneMatrix;
    draw.ContrastEnable          = source.ContrastEnable;
    draw.ChromeEnable            = source.ChromeEnable;
    draw.AI                      = source.AI;
    draw.CurrentAction           = source.CurrentAction;
    draw.PriorAction             = source.PriorAction;
    draw.ExtState                = source.ExtState;
    draw.Teleport                = source.Teleport;
    draw.Kind                    = source.Kind;
    draw.Skill                   = source.Skill;
    draw.m_byNumCloth            = source.m_byNumCloth;
    draw.m_byHurtByDeathstab     = source.m_byHurtByDeathstab;
    draw.WeaponLevel             = source.WeaponLevel;
    draw.DamageTime              = source.DamageTime;
    draw.m_byBuildTime           = source.m_byBuildTime;
    draw.m_bySkillCount          = source.m_bySkillCount;
    draw.m_bySkillSerialNum      = source.m_bySkillSerialNum;
    draw.Block                   = source.Block;
    draw.m_pCloth                = source.m_pCloth;
    draw.ScreenX                 = source.ScreenX;
    draw.ScreenY                 = source.ScreenY;
    draw.Weapon                  = source.Weapon;
    draw.Type                    = source.Type;
    draw.SubType                 = source.SubType;
    draw.m_iAnimation            = source.m_iAnimation;
    draw.HiddenMesh              = source.HiddenMesh;
    draw.LifeTime                = source.LifeTime;
    draw.BlendMesh               = source.BlendMesh;
    draw.RenderType              = source.RenderType;
    draw.InitialSceneTime        = source.InitialSceneTime;
    draw.LinkBone                = source.LinkBone;
    draw.m_dwTime                = source.m_dwTime;
}

void CopyDrawState(OBJECT& draw, const OBJECT& source)
{
    draw.Scale               = source.Scale;
    draw.BlendMeshLight      = source.BlendMeshLight;
    draw.BlendMeshTexCoordU  = source.BlendMeshTexCoordU;
    draw.BlendMeshTexCoordV  = source.BlendMeshTexCoordV;
    draw.Timer               = source.Timer;
    draw.m_fEdgeScale        = source.m_fEdgeScale;
    draw.Velocity            = source.Velocity;
    draw.CollisionRange      = source.CollisionRange;
    draw.ShadowScale         = source.ShadowScale;
    draw.Gravity             = source.Gravity;
    draw.Distance            = source.Distance;
    draw.AnimationFrame      = source.AnimationFrame;
    draw.PriorAnimationFrame = source.PriorAnimationFrame;
    draw.AlphaTarget         = source.AlphaTarget;
    draw.Alpha               = source.Alpha;
    draw.LastHorseWaveEffect = source.LastHorseWaveEffect;
    draw.PKKey               = source.PKKey;
    draw.BoneTransform       = source.BoneTransform;
    draw.OBB                 = source.OBB;
    draw.Owner               = source.Owner;
    draw.Prior               = source.Prior;
    draw.Next                = source.Next;
    draw.m_sTargetIndex      = source.m_sTargetIndex;
    draw.m_bpcroom           = source.m_bpcroom;
}

void CopyVectors(OBJECT& draw, const OBJECT& source)
{
    std::memcpy(draw.AttackPoint, source.AttackPoint, sizeof(draw.AttackPoint));
    std::memcpy(draw.Light, source.Light, sizeof(draw.Light));
    std::memcpy(draw.Direction, source.Direction, sizeof(draw.Direction));
    std::memcpy(draw.m_vPosSword, source.m_vPosSword, sizeof(draw.m_vPosSword));
    std::memcpy(draw.StartPosition, source.StartPosition, sizeof(draw.StartPosition));
    std::memcpy(draw.BoundingBoxMin, source.BoundingBoxMin, sizeof(draw.BoundingBoxMin));
    std::memcpy(draw.BoundingBoxMax, source.BoundingBoxMax, sizeof(draw.BoundingBoxMax));
    std::memcpy(draw.m_vDownAngle, source.m_vDownAngle, sizeof(draw.m_vDownAngle));
    std::memcpy(draw.m_vDeadPosition, source.m_vDeadPosition, sizeof(draw.m_vDeadPosition));
    std::memcpy(draw.Position, source.Position, sizeof(draw.Position));
    std::memcpy(draw.Angle, source.Angle, sizeof(draw.Angle));
    std::memcpy(draw.HeadAngle, source.HeadAngle, sizeof(draw.HeadAngle));
    std::memcpy(draw.HeadTargetAngle, source.HeadTargetAngle, sizeof(draw.HeadTargetAngle));
    std::memcpy(draw.EyeLeft, source.EyeLeft, sizeof(draw.EyeLeft));
    std::memcpy(draw.EyeRight, source.EyeRight, sizeof(draw.EyeRight));
    std::memcpy(draw.EyeLeft2, source.EyeLeft2, sizeof(draw.EyeLeft2));
    std::memcpy(draw.EyeRight2, source.EyeRight2, sizeof(draw.EyeRight2));
    std::memcpy(draw.EyeLeft3, source.EyeLeft3, sizeof(draw.EyeLeft3));
    std::memcpy(draw.EyeRight3, source.EyeRight3, sizeof(draw.EyeRight3));
    std::memcpy(draw.Matrix, source.Matrix, sizeof(draw.Matrix));
    std::memcpy(draw.m_v3PrePos1, source.m_v3PrePos1, sizeof(draw.m_v3PrePos1));
    std::memcpy(draw.m_v3PrePos2, source.m_v3PrePos2, sizeof(draw.m_v3PrePos2));
}

}
void CopyModelForDraw(OBJECT& draw, const OBJECT& source)
{
    CopyIdentityAndFlags(draw, source);
    CopyDrawState(draw, source);
    CopyVectors(draw, source);
    if (draw.m_BuffMap.m_Buff != source.m_BuffMap.m_Buff)
        draw.m_BuffMap = source.m_BuffMap;
}
}
