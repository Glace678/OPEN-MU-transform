// 职责：按真实材质与几何类型组织绘制。
// 入口：Draw 与绘制遍历。
// 上游：只读的模型位姿快照。
// 下游：模型、地形与混合通道。
// 不变量：不推进游戏状态、不再触发一次性发射。
#include "stdafx.h"
#include "Render/Effects/VisualChance.h"
#include "EffectPools.h"
#include "EffectStep.h"
#include "OwnerLease.h"
#include "EffectPresentation.h"
#include "ModelPresentation.h"
#include "TickEmissions.h"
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
#include "EffectPreferences.h"
bool Render::Effects::VisibleForCamera(OBJECT& view)
{
    const bool forced =
        gMapManager.WorldActive == WD_39KANTURU_3RD && (view.Type == MODEL_STORM3 || view.Type == MODEL_MAYASTAR);
    return forced || TestFrustrum(view.Position, 400.f);
}

bool Render::Effects::EligibleForBlend(const OBJECT& view)
{
    if (view.BlendMesh == -1 || view.BlendMesh < -2 || view.Type < 0 || view.Type >= MAX_MODELS)
        return false;
    return Models && Models[view.Type].NumMeshs > view.BlendMesh;
}
namespace
{
void RenderWheelWeapon(OBJECT* o)
{
    if (o->Owner == nullptr || Hero == nullptr)
        return;

    int Type = o->Owner->Weapon + MODEL_SWORD;
    if (Type < 0 || Type >= MAX_MODELS)
        return;

    vec3_t TempPosition, TempAngle;
    VectorCopy(o->Position, TempPosition);
    VectorCopy(o->Angle, TempAngle);

    o->Angle[1] = 90;
    o->Position[2] += 100.f;

    float Alpha = o->Alpha;

    BMD* b           = &Models[Type];
    b->CurrentAction = 0;
    b->Skin          = gCharacterManager.GetBaseClass(Hero->Class);
    b->CurrentAction = o->CurrentAction;
    VectorCopy(o->Position, b->BodyOrigin);

    float TempType = o->Type;
    o->Type        = Type;
    ItemObjectAttribute(o);
    b->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle,
                 false, false);
    vec3_t Light;
    RequestTerrainLight(o->Position[0], o->Position[1], Light);
    VectorAdd(Light, o->Light, Light);
    RenderPartObject(o, Type, NULL, Light, Alpha, o->Owner->WeaponLevel, 0, 0, true, true, true);
    o->Type = (short)TempType;

    VectorCopy(TempPosition, o->Position);
    VectorCopy(TempAngle, o->Angle);
}

void RenderFuryStrike(OBJECT* o)
{
    if (o->LifeTime > 10.f && o->Kind == 0)
    {
        if (o->Owner == nullptr || Hero == nullptr)
            return;

        int Type = o->Owner->Weapon + MODEL_SWORD;
        if (Type < 0 || Type >= MAX_MODELS)
            return;

        vec3_t p, Light, Angle;
        float  Alpha = o->Alpha;

        Vector(0.f, 100.f, 0.f, p);

        BMD* b           = &Models[Type];
        b->CurrentAction = 0;
        b->Skin          = gCharacterManager.GetBaseClass(Hero->Class);
        b->CurrentAction = o->CurrentAction;
        VectorCopy(o->Position, b->BodyOrigin);

        float TempType    = o->Type;
        float tempGravity = o->Gravity;
        o->Type           = Type;
        ItemObjectAttribute(o);
        o->Gravity = tempGravity;

        RequestTerrainLight(o->Position[0], o->Position[1], Light);
        VectorAdd(Light, o->Light, Light);
        VectorCopy(o->Angle, Angle);

        b->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, Angle, o->HeadAngle,
                     false, false);
        RenderPartObject(o, Type, NULL, Light, Alpha, o->Owner->WeaponLevel, 0, 0, true, true, true);

        o->Type = (short)TempType;
    }
}

void RenderSkillSpear(OBJECT* o)
{
    BMD* b = &Models[MODEL_SPEARSKILL];
    b->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle,
                 false, false);
    //o->BlendMeshLight = .5f;
    //RenderPartObject(o,MODEL_SPEARSKILL,NULL,o->Light,( float)( o->LifeTime) * 0.05f,0,0,true,true,true,false,RENDER_BRIGHT|RENDER_TEXTURE);
    o->BlendMeshLight = 1.0f;
    vec3_t Light;
    for (int i = 0; i < 3; ++i)
        Light[i] = o->Light[i] * o->LifeTime * 0.05f;
    RenderPartObject(o, MODEL_SPEARSKILL, NULL, Light, 1.0f, 0, 0, 0, true, true, true, false,
                     RENDER_BRIGHT | RENDER_TEXTURE);
}

struct ModelDraw
{
    OBJECT* o;
    void    Draw();
    void    DrawModelGeometry();
    void    DrawModelStorm();
    void    DrawModelStorm3();
    void    NoGeometry();
    void    DrawModelMoonharvestMoon();
    void    DrawModelCursedtempleHolyitem();
    void    DrawModelCursedtempleRestraintSkill();
    void    DrawModelSpearskill();
    void    DrawModelSummonerEquipHeadSahamutt();
    void    DrawModelSummonerEquipHeadNeil();
    void    DrawModelSummonerSummonLagul();
    void    DrawModelSkillWheel2();
    void    DrawModelSkillFuryStrike();
    void    DrawBitmapBossLaser();
    void    DrawModelPiercing2();
    void    DrawModelPiercing();
    void    DrawModelTowerGatePlane();
    void    DrawModelFenrirFootThunder();
    void    DrawModelTwintailEffect();
    void    DrawModelXmas2008SnowmanHead();
    void    DrawModelPanda();
    void    DrawModelArrowAutoload();
    void    DrawModelInfinityArrow();
    void    DrawModelAliceBuffskillEffect();
    void    DrawModelRaklionBossCrackeffect();
    void    DrawModelRaklionBossMagic();
    void    DrawModelLavagiantFootprintR();
    void    DrawModelSlotLock();
    void    DrawModelMoveTargetpositionEffect();
    void    DrawModelEffectSapitresAttack1();
    void    DrawModelNightwater01();
    void    DrawModelEffectFlameStrike();
    void    DrawModelProjectile();
    void    DrawModelDoorCrushEffectPiece01();
    void    DrawModelSwordleft01EmpireguardianBossGaion();
    void    DrawModelEmpireguardianbossFramestrike();
    void    DrawBitmapWaterfall4();
    void    DrawBitmapEventCloud();
    void    DrawModelShockwave02();
    void    DrawBitmapLightRed();
    void    DrawDefault();
};
void ModelDraw::DrawModelGeometry()
{
    RenderObject(o);
    return;
}

void ModelDraw::DrawModelStorm()
{
    if (o->SubType == 3 || o->SubType == 4 || o->SubType == 5 || o->SubType == 6 || o->SubType == 7)
    {
        vec3_t Light;
        EnableAlphaBlend();
        Vector(0.3f, 0.3f, 0.3f, Light);
        auto Rotation = (float)(WorldTime);
        RenderTerrainAlphaBitmap(BITMAP_POUNDING_BALL, o->Position[0], o->Position[1], 2.f, 2.f, Light, Rotation);
    }
    else
        RenderObject(o);
    return;
}

void ModelDraw::DrawModelStorm3()
{
    o->m_bRenderAfterCharacter = true;
    return;
}

void ModelDraw::NoGeometry()
{
    return;
}

void ModelDraw::DrawModelMoonharvestMoon()
{
    if (o->SubType <= 2)
        RenderObject(o);
    return;
}

void ModelDraw::DrawModelCursedtempleHolyitem()
{
    {
        RenderObject(o);
    }
    return;
}

void ModelDraw::DrawModelCursedtempleRestraintSkill()
{
    {
        RenderObject(o);
    }
    return;
}

void ModelDraw::DrawModelSpearskill()
{
    RenderSkillSpear(o);
    return;
}

void ModelDraw::DrawModelSummonerEquipHeadSahamutt()
{
    if (o->SubType == 0)
    {
        RenderObject(o);
    }
    return;
}

void ModelDraw::DrawModelSummonerEquipHeadNeil()
{
    if (o->SubType == 0)
    {
        RenderObject(o);
    }
    return;
}

void ModelDraw::DrawModelSummonerSummonLagul()
{
    if (o->SubType == 1)
        RenderObject(o);
    return;
}

void ModelDraw::DrawModelSkillWheel2()
{
    RenderWheelWeapon(o);
    return;
}

void ModelDraw::DrawModelSkillFuryStrike()
{
    RenderFuryStrike(o);
    return;
}

void ModelDraw::DrawBitmapBossLaser()
{
    if (o->SubType == 1)
        Render::Effects::DrawCastleSmoke(o);
    return;
}

void ModelDraw::DrawModelPiercing2()
{
    if (o->SubType == 1 || o->SubType == 2)
        return;
    RenderObject(o);
    return;
}

void ModelDraw::DrawModelPiercing()
{
    if (o->SubType == 3)
        return;
    RenderObject(o);
    return;
}

void ModelDraw::DrawModelTowerGatePlane()
{
    RenderObject(o);

    o->Position[2] = o->StartPosition[2] + 400.f - (o->Position[2] - o->StartPosition[2]);
    RenderObject(o);
    return;
}

void ModelDraw::DrawModelFenrirFootThunder()
{
    {
        EnableAlphaBlend();
        RenderTerrainAlphaBitmap(BITMAP_FENRIR_FOOT_THUNDER1 + (o->m_iAnimation % 5), o->Position[0], o->Position[1],
                                 0.6f, 0.6f, o->Light);
        DisableAlphaBlend();
    }
    return;
}

void ModelDraw::DrawModelTwintailEffect()
{
    {
        if (o->SubType == 0)
        {
            EnableAlphaBlend();
            RenderTerrainAlphaBitmap(BITMAP_SPARK + 1, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light,
                                     0.f, o->Alpha);
            DisableAlphaBlend();
        }
        else if (o->SubType == 1 || o->SubType == 2)
        {
            EnableAlphaBlend();
            RenderTerrainAlphaBitmap(BITMAP_CLOUD, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light,
                                     o->Angle[0], o->Alpha);
            DisableAlphaBlend();
        }
    }
    return;
}

void ModelDraw::DrawModelXmas2008SnowmanHead()
{
    RenderObject(o);
    return;
#ifdef PJH_ADD_PANDA_CHANGERING
#endif
    return;
}

void ModelDraw::DrawModelPanda()
{
#ifdef PJH_ADD_PANDA_CHANGERING

    RenderObject(o);
    return;
#endif  //PJH_ADD_PANDA_CHANGERING
    return;
}

void ModelDraw::DrawModelArrowAutoload()
{
    if (o->SubType == 1)
        RenderObject(o);
    return;
}

void ModelDraw::DrawModelInfinityArrow()
{
    if (o->SubType == 1)
        RenderObject(o);
    return;
}

void ModelDraw::DrawModelAliceBuffskillEffect()
{
    {
        if (o->SubType == 0 || o->SubType == 1 || o->SubType == 2)
        {
            RenderObject(o);
        }
    }
    return;
}

void ModelDraw::DrawModelRaklionBossCrackeffect()
{
    {
        RenderObject(o);
    }
    return;
}

void ModelDraw::DrawModelRaklionBossMagic()
{
    {
        RenderObject(o);
    }
    return;
}

void ModelDraw::DrawModelLavagiantFootprintR()
{
    {
        EnableAlphaBlend();
        if (o->Type == MODEL_LAVAGIANT_FOOTPRINT_R)
        {
            RenderTerrainAlphaBitmap(BITMAP_LAVAGIANT_FOOTPRINT_R, o->Position[0], o->Position[1], o->Scale, o->Scale,
                                     o->Light);
        }
        else
        {
            RenderTerrainAlphaBitmap(BITMAP_LAVAGIANT_FOOTPRINT_V, o->Position[0], o->Position[1], o->Scale, o->Scale,
                                     o->Light);
        }
        DisableAlphaBlend();
    }
    return;
#ifdef PBG_ADD_CHARACTERSLOT
#endif
    return;
}

void ModelDraw::DrawModelSlotLock()
{
#ifdef PBG_ADD_CHARACTERSLOT
    {
        RenderObject(o);
    }
    return;
#endif  //PBG_ADD_CHARACTERSLOT
    return;
}

void ModelDraw::DrawModelMoveTargetpositionEffect()
{
    {
        RenderObject(o);
    }
    return;
}

void ModelDraw::DrawModelEffectSapitresAttack1()
{
    {
        RenderObject(o);
    }
    return;
}

void ModelDraw::DrawModelNightwater01()
{
    {
        RenderObject(o);
    }
    return;
}

void ModelDraw::DrawModelEffectFlameStrike()
{
    {
        if (o->SubType == 0)
        {
            OBJECT* pObject = o;
            OBJECT* pOwner  = pObject->Owner;
            if (pOwner == nullptr || pOwner->BoneTransform == nullptr || pOwner->Type < 0 || pOwner->Type >= MAX_MODELS)
            {
                return;
            }
            BMD* pOwnerModel = &Models[pOwner->Type];
            if (pOwnerModel->NumBones <= 33)
            {
                return;
            }
            BMD* pModel = &Models[pObject->Type];

            vec3_t vPos, p;
            Vector(0.0f, 0.0f, 0.0f, p);
            pOwnerModel->RotationPosition(pOwner->BoneTransform[33], p, vPos);
            VectorAdd(pOwner->Position, vPos, pModel->BodyOrigin);
            Vector(0.0f, 0.0f, 0.0f, pObject->Angle);

            OBB_t  OBB;
            vec3_t Temp;
            pModel->Animation(BoneTransform, pObject->AnimationFrame, pObject->PriorAnimationFrame,
                              pObject->PriorAction, pObject->Angle, pObject->Angle, true);
            pModel->Transform(BoneTransform, Temp, Temp, &OBB, true);

            BodyLight(pObject, pModel);
            pModel->BodyScale = pObject->Scale;

            pModel->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, pObject->Alpha, 0, pObject->Alpha,
                               pObject->BlendMeshTexCoordU, pObject->BlendMeshTexCoordV, -1);
            float fV = (((int)(WorldTime * 0.05) % 16) / 4) * 0.25f;
            pModel->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, pObject->Alpha, 1, pObject->Alpha,
                               pObject->BlendMeshTexCoordU, fV);
        }
    }
    return;
}

void ModelDraw::DrawModelProjectile()
{
    {
        RenderObject(o);
    }
    return;
}

void ModelDraw::DrawModelDoorCrushEffectPiece01()
{
    {
        RenderObject(o);
    }
    return;
}

void ModelDraw::DrawModelSwordleft01EmpireguardianBossGaion()
{
    Render::Effects::DrawGaionSword(o);
    return;
}

void ModelDraw::DrawModelEmpireguardianbossFramestrike()
{
    {
        RenderObject(o);
    }
    return;
}

void ModelDraw::DrawBitmapWaterfall4()
{
    {
        //CreateSprite(BITMAP_WATERFALL_4, o->Position, o->Scale, o->Light, o, o->Angle[0]);
    }
    return;
}

void ModelDraw::DrawBitmapEventCloud()
{
    {
        EnableAlphaBlend();
        RenderTerrainAlphaBitmap(BITMAP_EVENT_CLOUD, o->Position[0], o->Position[1], o->Scale, o->Scale, o->Light,
                                 o->Angle[0], o->Alpha);
        DisableAlphaBlend();
    }
    return;
}

void ModelDraw::DrawModelShockwave02()
{
    {
        RenderObject(o);
    }
    return;
}

void ModelDraw::DrawBitmapLightRed()
{
    {
        vec3_t vLight;
        VectorCopy(o->Light, vLight);
        float fScale = 1.0f;
        fScale       = 3.5f;
        Vector(1.0f, 1.0f, 1.0f, vLight);
        float fFadeInOut = (float)(sinf(WorldTime * 0.0005f) + 1.0f) * 0.25f + 0.2f;
        if (o->SubType == 3 || o->SubType == 4)
        {
            fScale     = o->Scale;
            fFadeInOut = o->LifeTime * 0.01f;
        }
        VectorScale(vLight, fFadeInOut, vLight);

        if ((o->SubType == 0 || o->SubType == 3) &&
            (o->Owner == nullptr || o->Owner->Type < 0 || o->Owner->Type >= MAX_MODELS))
        {
            return;
        }

        if (o->SubType == 0)
        {
            EnableAlphaBlend();
            RenderTerrainAlphaBitmap(BITMAP_LIGHT_RED, o->Owner->Position[0], o->Owner->Position[1], fScale, fScale,
                                     vLight, o->Angle[0], o->Alpha);
            RenderTerrainAlphaBitmap(BITMAP_LIGHT_RED, o->Owner->Position[0], o->Owner->Position[1], fScale, fScale,
                                     vLight, o->Angle[0], o->Alpha);
            DisableAlphaBlend();
        }
        else if (o->SubType == 3)
        {
            EnableAlphaBlend();
            RenderTerrainAlphaBitmap(BITMAP_LIGHT_RED, o->Owner->Position[0], o->Owner->Position[1], fScale, fScale,
                                     vLight, o->Angle[0], o->Alpha);
            DisableAlphaBlend();
        }
        else if (o->SubType == 4)
        {
            EnableAlphaBlend();
            RenderTerrainAlphaBitmap(BITMAP_LIGHT_RED, o->Position[0], o->Position[1], fScale, fScale, vLight,
                                     o->Angle[0], o->Alpha);
            RenderTerrainAlphaBitmap(BITMAP_LIGHT_RED, o->Position[0], o->Position[1], fScale, fScale, vLight,
                                     o->Angle[0], o->Alpha);
            DisableAlphaBlend();
        }
    }
    return;
}

void ModelDraw::DrawDefault()
{
    if (o->Type >= MODEL_SKILL_BEGIN && o->Type < MODEL_SKILL_END)
    {
        RenderObject(o);
    }
    return;
}

using Entry                    = std::pair<int, void (ModelDraw::*)()>;
static constexpr Entry rules[] = {
    {MODEL_DRAGON, &ModelDraw::DrawModelGeometry},
    {MODEL_WARP3, &ModelDraw::DrawModelGeometry},
    {MODEL_WARP2, &ModelDraw::DrawModelGeometry},
    {MODEL_WARP, &ModelDraw::DrawModelGeometry},
    {MODEL_WARP6, &ModelDraw::DrawModelGeometry},
    {MODEL_WARP5, &ModelDraw::DrawModelGeometry},
    {MODEL_WARP4, &ModelDraw::DrawModelGeometry},
    {MODEL_GHOST, &ModelDraw::DrawModelGeometry},
    {MODEL_TREE_ATTACK, &ModelDraw::DrawModelGeometry},
    {MODEL_MULTI_SHOT1, &ModelDraw::DrawModelGeometry},
    {MODEL_MULTI_SHOT2, &ModelDraw::DrawModelGeometry},
    {MODEL_MULTI_SHOT3, &ModelDraw::DrawModelGeometry},
    {MODEL_STORM, &ModelDraw::DrawModelStorm},
    {MODEL_STORM3, &ModelDraw::DrawModelStorm3},
    {MODEL_MAYAHANDSKILL, &ModelDraw::DrawModelStorm3},
    {MODEL_SUMMON, &ModelDraw::DrawModelGeometry},
    {MODEL_STORM2, &ModelDraw::DrawModelGeometry},
    {MODEL_MAYASTAR, &ModelDraw::DrawModelGeometry},
    {MODEL_MAYASTONE1, &ModelDraw::DrawModelGeometry},
    {MODEL_MAYASTONE2, &ModelDraw::DrawModelGeometry},
    {MODEL_MAYASTONE3, &ModelDraw::DrawModelGeometry},
    {MODEL_MAYASTONE4, &ModelDraw::DrawModelGeometry},
    {MODEL_MAYASTONE5, &ModelDraw::DrawModelGeometry},
    {MODEL_MAYASTONEFIRE, &ModelDraw::DrawModelGeometry},
    {MODEL_BUTTERFLY01, &ModelDraw::DrawModelGeometry},
    {9, &ModelDraw::DrawModelGeometry},
    {MODEL_HALLOWEEN_CANDY_BLUE, &ModelDraw::DrawModelGeometry},
    {MODEL_HALLOWEEN_CANDY_ORANGE, &ModelDraw::DrawModelGeometry},
    {MODEL_HALLOWEEN_CANDY_YELLOW, &ModelDraw::DrawModelGeometry},
    {MODEL_HALLOWEEN_CANDY_RED, &ModelDraw::DrawModelGeometry},
    {MODEL_HALLOWEEN_CANDY_HOBAK, &ModelDraw::DrawModelGeometry},
    {MODEL_HALLOWEEN_CANDY_STAR, &ModelDraw::DrawModelGeometry},
    {MODEL_HALLOWEEN, &ModelDraw::NoGeometry},
    {MODEL_HALLOWEEN_EX, &ModelDraw::NoGeometry},
    {MODEL_XMAS_EVENT_BOX, &ModelDraw::DrawModelGeometry},
    {MODEL_XMAS_EVENT_CANDY, &ModelDraw::DrawModelGeometry},
    {MODEL_XMAS_EVENT_TREE, &ModelDraw::DrawModelGeometry},
    {MODEL_XMAS_EVENT_SOCKS, &ModelDraw::DrawModelGeometry},
    {MODEL_XMAS_EVENT_ICEHEART, &ModelDraw::DrawModelGeometry},
    {MODEL_NEWYEARSDAY_EVENT_BEKSULKI, &ModelDraw::DrawModelGeometry},
    {MODEL_NEWYEARSDAY_EVENT_CANDY, &ModelDraw::DrawModelGeometry},
    {MODEL_NEWYEARSDAY_EVENT_MONEY, &ModelDraw::DrawModelGeometry},
    {MODEL_NEWYEARSDAY_EVENT_HOTPEPPER_GREEN, &ModelDraw::DrawModelGeometry},
    {MODEL_NEWYEARSDAY_EVENT_HOTPEPPER_RED, &ModelDraw::DrawModelGeometry},
    {MODEL_NEWYEARSDAY_EVENT_PIG, &ModelDraw::DrawModelGeometry},
    {MODEL_NEWYEARSDAY_EVENT_YUT, &ModelDraw::DrawModelGeometry},
    {MODEL_MOONHARVEST_MOON, &ModelDraw::DrawModelMoonharvestMoon},
    {MODEL_MOONHARVEST_GAM, &ModelDraw::DrawModelGeometry},
    {MODEL_MOONHARVEST_SONGPUEN1, &ModelDraw::DrawModelGeometry},
    {MODEL_MOONHARVEST_SONGPUEN2, &ModelDraw::DrawModelGeometry},
    {MODEL_CHANGE_UP_EFF, &ModelDraw::DrawModelGeometry},
    {MODEL_CURSEDTEMPLE_HOLYITEM, &ModelDraw::DrawModelCursedtempleHolyitem},
    {MODEL_CURSEDTEMPLE_PRODECTION_SKILL, &ModelDraw::DrawModelCursedtempleHolyitem},
    {MODEL_CURSEDTEMPLE_RESTRAINT_SKILL, &ModelDraw::DrawModelCursedtempleRestraintSkill},
    {MODEL_SPEARSKILL, &ModelDraw::DrawModelSpearskill},
    {BITMAP_FIRE_CURSEDLICH, &ModelDraw::NoGeometry},
    {MODEL_SUMMONER_WRISTRING_EFFECT, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_EQUIP_HEAD_SAHAMUTT, &ModelDraw::DrawModelSummonerEquipHeadSahamutt},
    {MODEL_SUMMONER_EQUIP_HEAD_NEIL, &ModelDraw::DrawModelSummonerEquipHeadNeil},
    {MODEL_SUMMONER_CASTING_EFFECT1, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_CASTING_EFFECT11, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_CASTING_EFFECT111, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_CASTING_EFFECT2, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_CASTING_EFFECT22, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_CASTING_EFFECT222, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_CASTING_EFFECT4, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_SUMMON_SAHAMUTT, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_SUMMON_NEIL, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_SUMMON_NEIL_NIFE1, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_SUMMON_NEIL_NIFE2, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_SUMMON_NEIL_NIFE3, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_SUMMON_NEIL_GROUND1, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_SUMMON_NEIL_GROUND2, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_SUMMON_NEIL_GROUND3, &ModelDraw::DrawModelGeometry},
    {MODEL_SUMMONER_SUMMON_LAGUL, &ModelDraw::DrawModelSummonerSummonLagul},
    {MODEL_EFFECT_BROKEN_ICE0, &ModelDraw::DrawModelGeometry},
    {MODEL_EFFECT_BROKEN_ICE1, &ModelDraw::DrawModelGeometry},
    {MODEL_EFFECT_BROKEN_ICE2, &ModelDraw::DrawModelGeometry},
    {MODEL_EFFECT_BROKEN_ICE3, &ModelDraw::DrawModelGeometry},
    {MODEL_SKILL_WHEEL1, &ModelDraw::NoGeometry},
    {MODEL_SKILL_WHEEL2, &ModelDraw::DrawModelSkillWheel2},
    {MODEL_SKILL_FURY_STRIKE, &ModelDraw::DrawModelSkillFuryStrike},
    {MODEL_ARROW_HOLY, &ModelDraw::NoGeometry},
    {BITMAP_BOSS_LASER, &ModelDraw::DrawBitmapBossLaser},
    {BITMAP_BOSS_LASER + 1, &ModelDraw::DrawBitmapBossLaser},
    {BITMAP_BOSS_LASER + 2, &ModelDraw::DrawBitmapBossLaser},
    {MODEL_GATE, &ModelDraw::DrawModelGeometry},
    {MODEL_GATE + 1, &ModelDraw::DrawModelGeometry},
    {MODEL_STONE_COFFIN, &ModelDraw::DrawModelGeometry},
    {MODEL_STONE_COFFIN + 1, &ModelDraw::DrawModelGeometry},
    {MODEL_STAFF_OF_DESTRUCTION, &ModelDraw::DrawModelGeometry},
    {MODEL_CLOUD, &ModelDraw::DrawModelGeometry},
    {MODEL_SHINE, &ModelDraw::NoGeometry},
    {MODEL_WAVE_FORCE, &ModelDraw::DrawModelGeometry},
    {MODEL_MAGIC_CAPSULE2, &ModelDraw::DrawModelGeometry},
    {MODEL_AIR_FORCE, &ModelDraw::DrawModelGeometry},
    {MODEL_PIER_PART, &ModelDraw::DrawModelGeometry},
    {MODEL_PIERCING2, &ModelDraw::DrawModelPiercing2},
    {MODEL_PIERCING, &ModelDraw::DrawModelPiercing},
    {MODEL_TOWER_GATE_PLANE, &ModelDraw::DrawModelTowerGatePlane},
    {BATTLE_CASTLE_WALL1, &ModelDraw::DrawModelGeometry},
    {BATTLE_CASTLE_WALL2, &ModelDraw::DrawModelGeometry},
    {BATTLE_CASTLE_WALL3, &ModelDraw::DrawModelGeometry},
    {BATTLE_CASTLE_WALL4, &ModelDraw::DrawModelGeometry},
    {MODEL_FENRIR_THUNDER, &ModelDraw::DrawModelGeometry},
    {MODEL_FALL_STONE_EFFECT, &ModelDraw::DrawModelGeometry},
    {MODEL_FENRIR_FOOT_THUNDER, &ModelDraw::DrawModelFenrirFootThunder},
    {MODEL_TWINTAIL_EFFECT, &ModelDraw::DrawModelTwintailEffect},
    {MODEL_CUNDUN_PART1, &ModelDraw::DrawModelGeometry},
    {MODEL_CUNDUN_PART2, &ModelDraw::DrawModelGeometry},
    {MODEL_CUNDUN_PART3, &ModelDraw::DrawModelGeometry},
    {MODEL_CUNDUN_PART4, &ModelDraw::DrawModelGeometry},
    {MODEL_CUNDUN_PART5, &ModelDraw::DrawModelGeometry},
    {MODEL_CUNDUN_PART6, &ModelDraw::DrawModelGeometry},
    {MODEL_CUNDUN_PART7, &ModelDraw::DrawModelGeometry},
    {MODEL_CUNDUN_PART8, &ModelDraw::DrawModelGeometry},
    {MODEL_ILLUSION_OF_KUNDUN, &ModelDraw::DrawModelGeometry},
    {MODEL_CUNDUN_DRAGON_HEAD, &ModelDraw::DrawModelGeometry},
    {MODEL_CUNDUN_PHOENIX, &ModelDraw::DrawModelGeometry},
    {MODEL_CUNDUN_GHOST, &ModelDraw::DrawModelGeometry},
    {MODEL_CURSEDTEMPLE_STATUE_PART1, &ModelDraw::DrawModelGeometry},
    {MODEL_CURSEDTEMPLE_STATUE_PART2, &ModelDraw::DrawModelGeometry},
    {MODEL_XMAS2008_SNOWMAN_HEAD, &ModelDraw::DrawModelXmas2008SnowmanHead},
    {MODEL_XMAS2008_SNOWMAN_BODY, &ModelDraw::DrawModelXmas2008SnowmanHead},
#ifdef PJH_ADD_PANDA_CHANGERING
    {MODEL_PANDA, &ModelDraw::DrawModelPanda},
#endif
    {MODEL_TOTEMGOLEM_PART1, &ModelDraw::DrawModelGeometry},
    {MODEL_TOTEMGOLEM_PART2, &ModelDraw::DrawModelGeometry},
    {MODEL_TOTEMGOLEM_PART3, &ModelDraw::DrawModelGeometry},
    {MODEL_TOTEMGOLEM_PART4, &ModelDraw::DrawModelGeometry},
    {MODEL_TOTEMGOLEM_PART5, &ModelDraw::DrawModelGeometry},
    {MODEL_TOTEMGOLEM_PART6, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_PAWN_ANKLE_LEFT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_PAWN_ANKLE_RIGHT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_PAWN_BELT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_PAWN_CHEST, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_PAWN_HELMET, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_PAWN_KNEE_LEFT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_PAWN_KNEE_RIGHT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_PAWN_WRIST_LEFT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_PAWN_WRIST_RIGHT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_KNIGHT_ANKLE_LEFT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_KNIGHT_ANKLE_RIGHT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_KNIGHT_BELT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_KNIGHT_CHEST, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_KNIGHT_HELMET, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_KNIGHT_KNEE_LEFT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_KNIGHT_KNEE_RIGHT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_KNIGHT_WRIST_LEFT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_KNIGHT_WRIST_RIGHT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_ROOK_ANKLE_LEFT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_ROOK_ANKLE_RIGHT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_ROOK_BELT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_ROOK_CHEST, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_ROOK_HELMET, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_ROOK_KNEE_LEFT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_ROOK_KNEE_RIGHT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_ROOK_WRIST_LEFT, &ModelDraw::DrawModelGeometry},
    {MODEL_SHADOW_ROOK_WRIST_RIGHT, &ModelDraw::DrawModelGeometry},
    {MODEL_ICE_GIANT_PART1, &ModelDraw::DrawModelGeometry},
    {MODEL_ICE_GIANT_PART2, &ModelDraw::DrawModelGeometry},
    {MODEL_ICE_GIANT_PART3, &ModelDraw::DrawModelGeometry},
    {MODEL_ICE_GIANT_PART4, &ModelDraw::DrawModelGeometry},
    {MODEL_ICE_GIANT_PART5, &ModelDraw::DrawModelGeometry},
    {MODEL_ICE_GIANT_PART6, &ModelDraw::DrawModelGeometry},
    {MODEL_PROTECTGUILD, &ModelDraw::DrawModelGeometry},
    {MODEL_ARROW_AUTOLOAD, &ModelDraw::DrawModelArrowAutoload},
    {MODEL_INFINITY_ARROW, &ModelDraw::DrawModelInfinityArrow},
    {MODEL_INFINITY_ARROW1, &ModelDraw::DrawModelGeometry},
    {MODEL_INFINITY_ARROW2, &ModelDraw::DrawModelGeometry},
    {MODEL_INFINITY_ARROW3, &ModelDraw::DrawModelGeometry},
    {MODEL_INFINITY_ARROW4, &ModelDraw::DrawModelGeometry},
    {MODEL_ARROW_BEST_CROSSBOW, &ModelDraw::DrawModelGeometry},
    {MODEL_ALICE_BUFFSKILL_EFFECT, &ModelDraw::DrawModelAliceBuffskillEffect},
    {MODEL_ALICE_BUFFSKILL_EFFECT2, &ModelDraw::DrawModelAliceBuffskillEffect},
    {MODEL_RAKLION_BOSS_CRACKEFFECT, &ModelDraw::DrawModelRaklionBossCrackeffect},
    {MODEL_RAKLION_BOSS_MAGIC, &ModelDraw::DrawModelRaklionBossMagic},
    {MODEL_LAVAGIANT_FOOTPRINT_R, &ModelDraw::DrawModelLavagiantFootprintR},
    {MODEL_LAVAGIANT_FOOTPRINT_V, &ModelDraw::DrawModelLavagiantFootprintR},
#ifdef PBG_ADD_CHARACTERSLOT
    {MODEL_SLOT_LOCK, &ModelDraw::DrawModelSlotLock},
#endif
    {MODEL_MOVE_TARGETPOSITION_EFFECT, &ModelDraw::DrawModelMoveTargetpositionEffect},
    {MODEL_EFFECT_SAPITRES_ATTACK_1, &ModelDraw::DrawModelEffectSapitresAttack1},
    {MODEL_EFFECT_SAPITRES_ATTACK_2, &ModelDraw::DrawModelEffectSapitresAttack1},
    {MODEL_BLOW_OF_DESTRUCTION, &ModelDraw::NoGeometry},
    {MODEL_NIGHTWATER_01, &ModelDraw::DrawModelNightwater01},
    {MODEL_KNIGHT_PLANCRACK_A, &ModelDraw::DrawModelNightwater01},
    {MODEL_KNIGHT_PLANCRACK_B, &ModelDraw::DrawModelNightwater01},
    {MODEL_EFFECT_FLAME_STRIKE, &ModelDraw::DrawModelEffectFlameStrike},
    {BITMAP_LIGHT_MARKS, &ModelDraw::NoGeometry},
    {MODEL_SWELL_OF_MAGICPOWER_BUFF_EFF, &ModelDraw::NoGeometry},
    {MODEL_PROJECTILE, &ModelDraw::DrawModelProjectile},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE01, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE02, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE03, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE04, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE05, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE06, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE07, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE08, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE09, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE10, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE11, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE12, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE13, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_STATUE_CRUSH_EFFECT_PIECE01, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_STATUE_CRUSH_EFFECT_PIECE02, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_STATUE_CRUSH_EFFECT_PIECE03, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_STATUE_CRUSH_EFFECT_PIECE04, &ModelDraw::DrawModelDoorCrushEffectPiece01},
    {MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_, &ModelDraw::DrawModelSwordleft01EmpireguardianBossGaion},
    {MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_, &ModelDraw::DrawModelSwordleft01EmpireguardianBossGaion},
    {MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_, &ModelDraw::DrawModelSwordleft01EmpireguardianBossGaion},
    {MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_, &ModelDraw::DrawModelSwordleft01EmpireguardianBossGaion},
    {MODEL_SWORDMAIN01_EMPIREGUARDIAN_BOSS_GAION_, &ModelDraw::DrawModelSwordleft01EmpireguardianBossGaion},
    {MODEL_EMPIREGUARDIANBOSS_FRAMESTRIKE, &ModelDraw::DrawModelEmpireguardianbossFramestrike},
    {MODEL_EMPIREGUARDIAN_BLOW_OF_DESTRUCTION, &ModelDraw::NoGeometry},
    {BITMAP_WATERFALL_4, &ModelDraw::DrawBitmapWaterfall4},
    {BITMAP_EVENT_CLOUD, &ModelDraw::DrawBitmapEventCloud},
    {MODEL_SHOCKWAVE02, &ModelDraw::DrawModelShockwave02},
    {MODEL_DRAGON_LOWER_DUMMY, &ModelDraw::DrawModelGeometry},
    {BITMAP_LIGHT_RED, &ModelDraw::DrawBitmapLightRed},
};
static constexpr auto index = [] {
    auto result = std::to_array(rules);
    std::sort(result.begin(), result.end(), [](const Entry& a, const Entry& b) { return a.first < b.first; });
    return result;
}();

void ModelDraw::Draw()
{
    auto it = std::lower_bound(index.begin(), index.end(), o->Type,
                               [](const Entry& item, int value) { return item.first < value; });
    if (it == index.end() || it->first != o->Type)
        return DrawDefault();
    (this->*it->second)();
}
}

void RenderEffects(bool blend)
{
    thread_local OBJECT view;
    for (int i : Render::Effects::Pools::effects.Visit(Effects, g_SkillEffects.GetSize()))
    {
        if (i >= MAX_EFFECTS && IsSkillEffectModelsDisabledDebug())
            continue;
        if (!Render::Effects::SampleEffectDraw(i, WorldTime, view) || !Render::Effects::VisibleForCamera(view))
            continue;
        view.Visible = true;
        if (blend && !Render::Effects::EligibleForBlend(view))
            continue;
        if (const auto* behavior = Render::Effects::Lookup(view.Type); behavior && behavior->render)
            behavior->render(&view);
        else
            ModelDraw{&view}.Draw();
    }
}

void RenderAfterEffects(bool blend)
{
    if (!g_Direction.m_CKanturu.IsMayaScene())
        return;
    thread_local OBJECT view;
    for (int i : Render::Effects::Pools::effects.Visit(Effects, g_SkillEffects.GetSize()))
    {
        if (!Render::Effects::SampleEffectDraw(i, WorldTime, view))
            continue;
        const bool after = view.Type == MODEL_STORM3 || view.Type == MODEL_MAYAHANDSKILL ||
                           (view.Type == MODEL_MAYASTAR && view.m_bRenderAfterCharacter);
        if (!after || !Render::Effects::VisibleForCamera(view))
            continue;
        view.Visible = true;
        if (blend && !Render::Effects::EligibleForBlend(view))
            continue;
        RenderObject_AfterCharacter(&view);
    }
}
