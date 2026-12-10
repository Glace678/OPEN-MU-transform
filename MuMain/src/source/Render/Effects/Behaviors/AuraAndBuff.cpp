// 职责：推进同类特效的固定步运动。
// 入口：Move 回调。
// 上游：特效注册表。
// 下游：粒子、技能与场景模拟。
// 不变量：本模块只在固定步内调用。
#include "stdafx.h"
#include <cmath>
#include <optional>
#include "Render/Effects/VisualChance.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Audio/DSPlaySound.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInterface.h"
#include "MoveHandlers.h"

namespace Render::Effects::Behaviors
{
static void React_MagicWhenSubTypeIs12(auto& o)
{
    if (o->Alpha > 0.0f)
    {
        o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->Alpha = 0.0f;
    }

    o->Scale += (o->Alpha * 1.0f) * FPS_ANIMATION_FACTOR;
    if (o->Scale > 5.0f)
    {
        //o->Scale = 5.0f;
        o->Light[0] *= pow(0.5f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= pow(0.5f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= pow(0.5f, FPS_ANIMATION_FACTOR);
    }
}

static void React_MagicWhenSubTypeIs11(auto& o)
{
    o->HeadAngle[0] += (2.0f) * FPS_ANIMATION_FACTOR;
    o->HeadAngle[1] -= (2.0f) * FPS_ANIMATION_FACTOR;
    o->HeadAngle[2] += (2.0f) * FPS_ANIMATION_FACTOR;

    if (o->LifeTime <= 10)
    {
        o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;
        o->Light[0] *= pow(o->Alpha, FPS_ANIMATION_FACTOR);
        o->Light[1] *= pow(o->Alpha, FPS_ANIMATION_FACTOR);
        o->Light[2] *= pow(o->Alpha, FPS_ANIMATION_FACTOR);
    }
}

static void React_MagicWhenSubTypeIs13(auto& o)
{
    o->Scale *= pow(1.1f, FPS_ANIMATION_FACTOR);
    VectorScale(o->Light, 0.95f, o->Light);
    if (o->Scale > 8)
    {
        o->Live = false;
    }
    if (o->Scale > 4)
    {
        VectorScale(o->Light, 0.5f, o->Light);
    }
}

static void AdvanceMagicTrail(OBJECT& effect)
{
    constexpr float LightRetentionPerTick = 1.f / 1.1f;
    constexpr float ScaleGrowthPerTick = 0.05f;
    const float lightRetention = std::pow(LightRetentionPerTick, FPS_ANIMATION_FACTOR);
    VectorScale(effect.Light, lightRetention, effect.Light);
    effect.Scale += ScaleGrowthPerTick * FPS_ANIMATION_FACTOR;
}

bool Move_BITMAP_MAGIC(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        CreateEffectFpsChecked(BITMAP_MAGIC, o->Position, o->Angle, o->Light, 1);
        if (o->LifeTime > 5 && o->LifeTime < 10)
        {
            CreateParticleFpsChecked(BITMAP_FLARE, o->Position, o->Angle, o->Light, 0, 0.19f, o);
        }
    }
    else if (o->SubType == 1)
    {
        AdvanceMagicTrail(*o);
    }
    else if (o->SubType == 2 || o->SubType == 3 || o->SubType == 7)
    {
        if (o->LifeTime > 5 && o->LifeTime < 10)
        {
            if (o->SubType == 3)
                CreateParticleFpsChecked(BITMAP_FLARE, o->Position, o->Angle, o->Light, 10, 0.19f, o);
            else
                CreateParticleFpsChecked(BITMAP_FLARE, o->Position, o->Angle, o->Light, 0, 0.19f, o);
        }
    }
    else if (o->SubType == 4)
    {
        CreateParticleFpsChecked(BITMAP_FLARE, o->Position, o->Angle, o->Light, 12, 0.19f, o);
    }
    else if (o->SubType == 8)
    {
        o->Scale += (1.8f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 9)
    {
        if (o->LifeTime < 20)
            o->Alpha -= 0.05f * FPS_ANIMATION_FACTOR;
        else if (o->Alpha < 1.0f)
            o->Alpha += 0.05f * FPS_ANIMATION_FACTOR;

        o->HeadAngle[0] += (4.0f) * FPS_ANIMATION_FACTOR;
        o->HeadAngle[1] -= (8.0f) * FPS_ANIMATION_FACTOR;
        o->HeadAngle[2] += (4.0f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 10)
    {
        if (o->LifeTime < 20)
            o->Alpha -= 0.03f * FPS_ANIMATION_FACTOR;
        else if (o->Alpha < 1.0f)
            o->Alpha += 0.05f * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 11)
    {
        React_MagicWhenSubTypeIs11(o);
    }
    else if (o->SubType == 12)
    {
        React_MagicWhenSubTypeIs12(o);
    }
    else if (o->SubType == 13)
    {
        React_MagicWhenSubTypeIs13(o);
    }
    else if (o->SubType == 14)
    {
        o->Scale *= pow(1.1f, FPS_ANIMATION_FACTOR);
        VectorScale(o->Light, 0.95f, o->Light);
        if (o->Scale > 8)
        {
            o->Live = false;
        }
        if (o->Scale > 4)
        {
            VectorScale(o->Light, 0.5f, o->Light);
        }
    }
    return true;
}

// BITMAP_OUR_INFLUENCE_GROUND, BITMAP_ENEMY_INFLUENCE_GROUND

bool Move_BITMAP_OUR_INFLUENCE_GROUND(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        if (o->Owner == NULL)
        {
            o->Live = false;
            return true;
        }
        if (o->Owner->Live == false)
            o->Live = false;

        VectorCopy(o->Owner->Position, o->Position);

        o->Alpha -= (0.02f) * FPS_ANIMATION_FACTOR;
        o->Scale += (0.01f) * FPS_ANIMATION_FACTOR;

        if (o->Alpha < 0.f)
        {
            o->Alpha = 1.0f;
            o->Scale = 0.6f;
        }

        if (o->LifeTime < 25)
            o->AlphaTarget -= (0.02f) * FPS_ANIMATION_FACTOR;
        else if (o->AlphaTarget < 1.0f)
            o->AlphaTarget += (0.02f) * FPS_ANIMATION_FACTOR;

        if (1 <= o->LifeTime)
            o->LifeTime = 50;
    }
    return true;
}

// BITMAP_MAGIC_ZIN

bool Move_BITMAP_MAGIC_ZIN(OBJECT* o, int index, float Luminosity)
{
    switch (o->SubType)
    {
        case 0:
            if (o->LifeTime < 20)
                o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;
            else if (o->Alpha < 1.0f)
                o->Alpha += (0.05f) * FPS_ANIMATION_FACTOR;
            break;
        case 1:
            if (o->LifeTime < 20)
                o->Alpha -= (0.03f) * FPS_ANIMATION_FACTOR;
            else if (o->Alpha < 0.7f)
                o->Alpha += (0.06f) * FPS_ANIMATION_FACTOR;
            break;
        case 2:
            if (o->Scale < 3.5f)
                o->Scale += (0.1f) * FPS_ANIMATION_FACTOR;
            if (o->LifeTime < 20)
                o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;
            else if (o->Alpha < 1.0f)
                o->Alpha += (0.05f) * FPS_ANIMATION_FACTOR;
            break;
    }
    return true;
}

// BITMAP_PIN_LIGHT

bool Move_BITMAP_ORORA(OBJECT* o, int index, float Luminosity)
{
    if (o->Owner == NULL || o->Owner->Live == false)
        o->Live = false;
    else
    {
        if (o->LifeTime <= 5)
        {
            o->Live = false;
            CreateEffectFpsChecked(o->Type, o->Position, o->Angle, o->Light, o->SubType, o->Owner);
        }
    }
    return true;
}

// BITMAP_GATHERING

static std::optional<bool> React_GatheringWhenSubTypeIs1OrSubTypeIs2(auto& o, auto& p)
{
    if (o->Owner == nullptr || o->Owner->Type < 0 || o->Owner->Type >= MAX_MODELS ||
        o->Owner->BoneTransform == nullptr || Models[o->Owner->Type].NumBones <= 33)
    {
        o->Live = false;
        return true;
    }
    BMD* b = &Models[o->Owner->Type];
    Vector(0.f, 0.f, 10.f * FPS_ANIMATION_FACTOR, p);
    VectorCopy(o->StartPosition, b->BodyOrigin);
    b->TransformPosition(o->Owner->BoneTransform[33], p, o->Position, true);

    return {};
}

bool Move_BITMAP_GATHERING(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    float  Matrix[3][4];
    vec3_t p;
    if (o->SubType == 1 || o->SubType == 2)
    {
        if (const auto result = React_GatheringWhenSubTypeIs1OrSubTypeIs2(o, p))
            return *result;
    }

    for (int j = 0; j < 3; ++j)
    {
        Vector(0.f, 120.f, 0.f, p);

        if (o->SubType == 3)
        {
            Vector(0.f, 25.f, 0.f, p);
        }

        Vector((float)(rand() % 360), 0.f, (float)(rand() % 360), Angle);
        AngleMatrix(Angle, Matrix);
        VectorRotate(p, Matrix, Position);
        VectorAdd(o->Position, Position, Position);

        if (!Render::Effects::VisualChance(1))
        {
            break;
        }

        if (o->SubType == 1)
        {
            if (((int)o->LifeTime % 2) == 0)
            {
                CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Position, o->Position, Angle, 3, NULL, 10.f, 10, 10);
            }
            else
            {
                CreateParticleFpsChecked(BITMAP_SPARK + 1, Position, Angle, Light, 2, (rand() % 50 + 10) / 100.f, o);
            }
            CreateSprite(BITMAP_SHINY + 1, o->Position, (float)(rand() % 8 + 8) * 0.2f, o->Light, o,
                         (float)(rand() % 360));
        }
        else if (o->SubType == 2)
        {
            if (((int)o->LifeTime % 2) == 0)
            {
                CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Position, o->Position, Angle, 3, NULL, 10.f, 10, 10);
            }
            CreateSprite(BITMAP_SHINY + 1, o->Position, (float)(rand() % 8 + 8) * 0.2f, o->Light, o,
                         (float)(rand() % 360));
        }
        else if (o->SubType == 3)
        {
            CreateParticleFpsChecked(BITMAP_SPARK + 1, Position, Angle, o->Light, 26, (rand() % 10 + 5) / 25.f, o);
        }
        else
        {
            CreateSprite(BITMAP_SHINY + 1, o->Position, (float)(rand() % 8 + 8) * 0.3f, o->Light, o,
                         (float)(rand() % 360));
            CreateParticleFpsChecked(BITMAP_SPARK + 1, Position, Angle, Light, 2, (rand() % 50 + 10) / 100.f, o);
        }
    }
    return true;
}

// BITMAP_JOINT_THUNDER

bool Move_MODEL_MAGIC_CIRCLE1(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    if (o->SubType == 2)
    {
        o->Scale += (0.015f) * FPS_ANIMATION_FACTOR;
        VectorCopy(o->Owner->Position, o->Position);
        Vector(0.1f, 0.0f, 0.0f, o->Light);
    }
    else if (o->SubType == 1)
    {
        o->Scale += (0.01f) * FPS_ANIMATION_FACTOR;
        Vector(Luminosity * 1.0f, Luminosity * 0.0f, Luminosity * 0.0f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
    }
    else
    {
        VectorCopy(o->Owner->Position, o->Position);
        o->Scale += (0.01f) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_PROTECT

bool Move_MODEL_PROTECT(OBJECT* o, int index, float Luminosity)
{
    o->BlendMeshLight = 1.3f;

    VectorCopy(o->Owner->Position, o->Position);
    o->Angle[2] += (10.f) * FPS_ANIMATION_FACTOR;
    if (!o->Owner->Live || !o->Owner->Visible)
        o->Live = false;
    return true;
}

// MODEL_POISON

bool Move_MODEL_CHANGE_UP_EFF(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        vec3_t Loc;
        int    STwo = 2;
        if (Render::Effects::VisualChance(STwo))
        {
            //               Vector(0.f,0.f,(float)(rand()%360),o->Angle);

            if (o->SubType == 2)
            {
                VectorCopy(o->Owner->Position, o->Position);
                o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 22.0f;
            }

            Loc[0] = o->Position[0] + rand() % 200 - 100;
            Loc[1] = o->Position[1] + rand() % 200 - 100;
            Loc[2] = o->Position[2] - 200;
            if (o->SubType == 0 || o->SubType == 2)
            {
                CreateJointFpsChecked(BITMAP_FLARE, Loc, Loc, o->Angle, 50, NULL, 40);
            }
            //				else
            //				if(o->SubType == 1)
            //					CreateJoint(BITMAP_FLARE,Loc,Loc,o->Angle,25,o,50.f);
            //CreateJoint(BITMAP_FLARE,Loc,Loc,o->Angle,51,NULL,30);

            if (o->LifeTime > 40)
                CreateEffectFpsChecked(BITMAP_MAGIC, o->Position, o->Angle, Light, 4, o, 4.0f);
        }
        if (o->LifeTime <= 1 && o->SubType == 0)
            SetPlayerStop(Hero);

        if (o->SubType == 0)
        {
            BMD* b = &Models[o->Type];
            b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, o->Velocity / 3.f,
                             o->Position, o->Angle);
        }
        else if (o->SubType == 2)
        {
            BMD* b = &Models[o->Type];
            b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, o->Velocity / 3.f,
                             o->Position, o->Angle);
        }
    }
    return true;
}

// MODEL_CHANGE_UP_NASA

bool Move_MODEL_CHANGE_UP_NASA(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0)
        {
            if ((int)o->LifeTime == 100)
            {
                CreateEffectFpsChecked(MODEL_CHANGE_UP_NASA, o->Position, o->Angle, o->Light, 1, o);
            }
            else if ((int)o->LifeTime == 70)
            {
                CreateEffectFpsChecked(MODEL_CHANGE_UP_NASA, o->Position, o->Angle, o->Light, 2, o);
            }
            if ((int)o->LifeTime == 40)
            {
                CreateEffectFpsChecked(MODEL_CHANGE_UP_NASA, o->Position, o->Angle, o->Light, 3, o);
            }
        }
        if (o->SubType >= 1 && o->SubType <= 3)
        {
            o->Scale += (0.02f) * FPS_ANIMATION_FACTOR;
            o->BlendMeshLight = o->LifeTime * 0.005f;
        }
        else if (o->SubType == 0)
            o->BlendMeshLight = o->LifeTime * 0.01f;
    }
    return true;
}

// MODEL_CHANGE_UP_CYLINDER

bool Move_MODEL_CHANGE_UP_CYLINDER(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    float  Matrix[3][4];
    {
        if (o->SubType == 2)
        {
            VectorCopy(o->Owner->Position, o->Position);
            o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
        }

        vec3_t Go;
        AngleMatrix(Angle, Matrix);
        VectorRotate(Go, Matrix, Position);
        VectorAdd(Position, o->Position, Position);

        if (o->SubType == 1)
        {
            o->BlendMeshLight = o->LifeTime * 0.015f;
            o->Scale += (0.08f) * FPS_ANIMATION_FACTOR;
        }
        //			Vector(Luminosity*0.3f,Luminosity*0.6f,Luminosity,Light);
        //			AddTerrainLight(Position[0],Position[1],Light,3,PrimaryTerrainLight);
    }
    return true;
}

// MODEL_DARK_ELF_SKILL

bool Move_MODEL_MAGIC2(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    o->BlendMeshLight     = o->LifeTime * 0.1f;
    o->BlendMeshTexCoordU = -(float)o->LifeTime * 0.2f;
    //VectorAdd(o->Position,o->Direction,o->Position);

    for (int j = 0; j < 4; j++)
        if (Render::Effects::VisualChance(1))
            CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 3);

    Vector(Luminosity * 0.3f, Luminosity * 0.6f, Luminosity, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);

    if (o->SubType == 2)
    {
        o->HiddenMesh = 0;
        vec3_t Light2;
        VectorCopy(o->Angle, Angle);
        VectorCopy(o->Position, Position);
        Angle[2] += rand() % 10 - 5;
        if (Render::Effects::VisualChance(1))
            CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, Light, 11,
                                     (float)(rand() % 32 + 80) * 0.015f);

        Vector(1.f, 1.f, 1.f, Light2);
        Position[2] += 50.f;
        CreateSprite(BITMAP_SHINY + 1, Position, 1.5f, Light2, NULL, (float)(rand() % 360));
        CreateSprite(BITMAP_SHINY + 1, Position, 1.5f, Light2, NULL, (float)(rand() % 360));

        CreateSprite(BITMAP_LIGHT, Position, 3.5f, Light, NULL, (float)(rand() % 360));
    }
    return true;
}

// MODEL_STORM

static void React_CircleWhenOwnerNotNullptrAndLifeTimeAf(auto& o)
{
    vec3_t Angle  = {0.0f, 0.0f, 0.0f};
    int    iCount = 36;
    for (int i = 0; i < iCount; ++i)
    {
        Angle[0] = -10.f;
        Angle[1] = 0.f;
        Angle[2] = i * (10.f + rand() % 10);
        vec3_t Position;
        VectorCopy(o->Position, Position);
        Position[2] += 100.f;
        CreateJointFpsChecked(BITMAP_JOINT_SPIRIT, Position, Position, Angle, 6, o, 60.f, 0, 0);

        if ((int)o->LifeTime == (44 - o->Owner->m_bySkillCount + 1))
        {
            Angle[2] = i * 10.f;
            CreateJointFpsChecked(BITMAP_JOINT_SPIRIT, Position, Position, Angle, 7, o, 60.f, 0, 0);
        }
    }
}

bool Move_MODEL_CIRCLE(OBJECT* o, int index, float Luminosity)
{
    o->BlendMeshLight = o->LifeTime * 0.1f;
    if (o->SubType == 1)
    {
        if (o->Owner != nullptr && o->LifeTime > (44 - o->Owner->m_bySkillCount))
        {
            React_CircleWhenOwnerNotNullptrAndLifeTimeAf(o);
        }
    }
    else if (o->SubType == 2)
    {
        if (o->LifeTime > 240)
        {
            o->BlendMeshLight = (250 - o->LifeTime) * 0.1f;
        }
        else
        {
            o->BlendMeshLight = o->LifeTime * 0.1f;
        }
    }
    else if (o->SubType == 3)
    {
        if (o->LifeTime > 10)
        {
            o->BlendMeshLight = (30 - o->LifeTime) * 0.1f;
        }
        else
        {
            o->BlendMeshLight = o->LifeTime * 0.1f;
        }
    }
    else if (o->SubType == 4)
    {
        if (o->Owner != nullptr && o->LifeTime > (44 - o->Owner->m_bySkillCount))
        {
            vec3_t Angle, Position;
            for (int i = 0; i < 36; ++i)
            {
                Angle[0] = -10.f;
                Angle[1] = 0.f;
                Angle[2] = i * 10.f;

                VectorCopy(o->Position, Position);
                Position[2] += 100.f;
                CreateJointFpsChecked(BITMAP_JOINT_SPIRIT, Position, Position, Angle, 22, o, 2.0f, 0, 0);
                CreateJointFpsChecked(BITMAP_JOINT_SPIRIT, Position, Position, Angle, 23, o, 1.75f, 0, 0);
            }
        }
    }
    return true;
}

// MODEL_CIRCLE_LIGHT

static void React_CircleLightWhenSubTypeIs3(auto& Light, auto& o)
{
    int value = 2;

    if (o->LifeTime >= 240)
        o->BlendMeshLight = (250 - o->LifeTime) * 0.1f;
    else
        o->BlendMeshLight = o->LifeTime * 0.1f;

    o->BlendMeshLight     = std::min<float>(0.5f, o->BlendMeshLight);
    o->BlendMeshTexCoordU = -(float)o->LifeTime * 0.01f;
    if (o->LifeTime > 30 && Render::Effects::VisualChance(value))
    {
        vec3_t p, Position;
        vec3_t Angle;
        float  Matrix[3][4];
        Vector(0.f, (float)(rand() % 200), 0.f, p);
        Vector(0.f, 0.f, (float)(rand() % 360), Angle);
        AngleMatrix(Angle, Matrix);
        VectorRotate(p, Matrix, Position);
        VectorAdd(Position, o->Position, Position);

        CreateParticleFpsChecked(BITMAP_FLARE_BLUE, Position, o->Angle, o->Light, 0);
        if (o->LifeTime > 40)
        {
            Position[2] += 600.f;
            Angle[2] = 45.f;
            CreateJointFpsChecked(BITMAP_FLARE_BLUE, Position, Position, Angle, 19, NULL, 40);
        }
    }
    Vector(o->BlendMeshLight, o->BlendMeshLight, o->BlendMeshLight, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 4, PrimaryTerrainLight);
}

bool Move_MODEL_CIRCLE_LIGHT(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    if (o->SubType != 3 && o->SubType != 4)
    {
        int value = 4;

        if (o->LifeTime >= 30)
            o->BlendMeshLight = (40 - o->LifeTime) * 0.1f;
        else
            o->BlendMeshLight = o->LifeTime * 0.1f;
        o->BlendMeshTexCoordU = -(float)o->LifeTime * 0.01f;
        EarthQuake            = (float)(rand() % 6 - 6) * 0.1f;

        if (Render::Effects::VisualChance(value))
        {
            vec3_t p, Position;
            vec3_t Angle;
            float  Matrix[3][4];
            Vector(0.f, (float)(rand() % 300), 0.f, p);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            AngleMatrix(Angle, Matrix);
            VectorRotate(p, Matrix, Position);
            VectorAdd(Position, o->Position, Position);
            CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, Position, o->Angle, o->Light, 1);
        }
        Vector(Luminosity * 1.f, Luminosity * 0.8f, Luminosity * 0.2f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 4, PrimaryTerrainLight);
    }
    else if (o->SubType == 3)
    {
        React_CircleLightWhenSubTypeIs3(Light, o);
    }
    else if (o->SubType == 4)
    {
        int value = 5;

        if (o->LifeTime >= 10)
            o->BlendMeshLight = (20 - o->LifeTime) * 0.1f;
        else
            o->BlendMeshLight = o->LifeTime * 0.1f;

        o->BlendMeshLight     = std::min<float>(0.5f, o->BlendMeshLight);
        o->BlendMeshTexCoordU = -(float)o->LifeTime * 0.01f;
        if (Render::Effects::VisualChance(value) && o->LifeTime > 5)
        {
            vec3_t p, Position;
            vec3_t Angle;
            float  Matrix[3][4];
            Vector(0.f, (float)(rand() % 100), 0.f, p);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            AngleMatrix(Angle, Matrix);
            VectorRotate(p, Matrix, Position);
            VectorAdd(Position, o->Position, Position);

            CreateParticleFpsChecked(BITMAP_FLARE_BLUE, Position, o->Angle, o->Light, 0);
            Position[2] += 600.f;
            Angle[2] = 45.f;
            CreateJointFpsChecked(BITMAP_FLARE_BLUE, Position, Position, Angle, 19, NULL, 40);
        }
        Vector(o->BlendMeshLight, o->BlendMeshLight, o->BlendMeshLight, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 4, PrimaryTerrainLight);
    }
    return true;
}

// MODEL_ICE_SMALL, MODEL_METEO1, MODEL_METEO2, MODEL_BOSS_ATTACK, MODEL_EFFECT_SAPITRES_ATTACK_2

bool Move_MODEL_SHINE(OBJECT* o, int index, float Luminosity)
{
    vec3_t Position;
    if (o->SubType == 0 && o->Owner != NULL && o->LifeTime > 10)
    {
        Position[0] = (float)(rand() % 128 - 64) - 50.f;
        Position[1] = Position[0] + 100.f;
        Position[2] = 0.f;
        VectorAdd(Position, o->Owner->Position, Position);
        Position[2] += 360.f;

        float Scale = (rand() % 30 + 50) / 100.f;
        CreateParticleFpsChecked(BITMAP_SHINY, Position, o->Angle, o->Light, 2, Scale);
    }
    return true;
}

// MODEL_BLIZZARD

bool Move_MODEL_AURORA(OBJECT* o, int index, float Luminosity)
{
    if (o->Owner != NULL && o->Owner->Live == true)
    {
        if (battleCastle::IsBattleCastleStart() == false)
        {
            o->HiddenMesh = -2;
        }
        else
        {
            o->HiddenMesh = -1;
        }
        o->LifeTime       = 2;
        o->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.1f + 0.2f;
    }
    else
    {
        o->Live = false;
    }
    o->BlendMeshTexCoordU = WorldTime * 0.0005f;
    return true;
}

// MODEL_FENRIR_THUNDER

bool Move_MODEL_MANA_RUNE(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        if (o->LifeTime > 43)
        {
            o->HiddenMesh = -2;
        }
        else if (o->LifeTime > 40)
        {
            o->HiddenMesh = 0;
        }
        else if (o->LifeTime > 30)
        {
            o->Scale += (o->Gravity) * FPS_ANIMATION_FACTOR;
            o->Gravity += (0.15f) * FPS_ANIMATION_FACTOR;
            if (o->Scale > 1.f)
            {
                o->Scale   = 1.f;
                o->Gravity = 0.01f;

                CreateEffectFpsChecked(MODEL_MANA_RUNE, o->Position, o->Angle, o->Light, 1);
            }
        }
        else if (o->LifeTime < 15)
        {
            o->Scale -= (o->Gravity) * FPS_ANIMATION_FACTOR;
            o->Gravity += (0.2f) * FPS_ANIMATION_FACTOR;
            if (o->Scale < 0.f)
            {
                o->Scale = 0.f;
            }
            o->Alpha = (o->LifeTime / 20.f);
            o->Position[2] -= (10.f) * FPS_ANIMATION_FACTOR;
        }
    }
    else if (o->SubType == 1)
    {
        o->Scale -= (0.02f) * FPS_ANIMATION_FACTOR;
        if (o->Scale < 1.f)
        {
            o->Scale = 1.f;
        }
        o->Alpha = (o->LifeTime / 20.f);
    }
    return true;
}

// MODEL_SKILL_JAVELIN

bool Move_MODEL_PROTECTGUILD(OBJECT* o, int index, float Luminosity)
{
    vec3_t p;
    {
        if (o->Owner == NULL /* || o->Owner->Alpha < 1.0f*/)
        {
            o->LifeTime = 0;
            return true;
        }
        if (o->Alpha >= 1.0f)
            o->Angle[2] += 5.0f;
        //				o->Alpha = sin((o->LifeTime/130.0f)*3.14f) - 0.1f;
        if (o->LifeTime > 120)
        {
            if (o->LifeTime < 125 && o->LifeTime > 120)
            {
                for (int i = 0; i < 5; ++i)
                    CreateParticleFpsChecked(BITMAP_SPARK, o->Position, o->Angle, o->Light, 6, 1.5f, o);
            }
        }
        else if (o->LifeTime > 95)
        {
            if (o->Alpha > 1.0f)
                o->Alpha = 1.0f;
            else
                o->Alpha += 0.4f * FPS_ANIMATION_FACTOR;
        }
        else if (o->LifeTime < 50)
        {
            if (o->Alpha < 0)
                o->Alpha = 0;
            else
                o->Alpha -= 0.1f * FPS_ANIMATION_FACTOR;
        }

        BMD*   b = &Models[o->Owner->Type];
        vec3_t tempPosition;
        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(o->Owner->BoneTransform[20], p, tempPosition, true);
        o->Position[0] = tempPosition[0] + (o->Owner->Position[0] - Hero->Object.Position[0]);
        o->Position[1] = tempPosition[1] + (o->Owner->Position[1] - Hero->Object.Position[1]);

        float fHeight = o->Owner->Position[2] + tempPosition[2] - o->Owner->Position[2] + 60;
        if (fHeight < o->Position[2])
            o->Position[2] += ((fHeight - o->Position[2]) * 0.1f) * FPS_ANIMATION_FACTOR;
        else
            o->Position[2] += ((fHeight - o->Position[2]) * 0.5f) * FPS_ANIMATION_FACTOR;

        if (o->LifeTime < 60 && o->LifeTime > 39)
        {
            vec3_t p;
            for (int i = 0; i < 1; ++i)
            {
                float fAngle = rand() % 360;
                Vector(o->Position[0] + (rand() % 26 - 13) * sinf(fAngle),
                       o->Position[1] + (rand() % 26 - 13) * cosf(fAngle),
                       //o->Position[2] + 45+(10-o->LifeTime)*1.5f+rand()%5, p);
                       o->Position[2] + 48 - o->LifeTime + (rand() % 5), p);
                CreateParticleFpsChecked(BITMAP_SPARK, p, o->Angle, o->Light, 5, 2.0f, o);
            }
        }
    }
    return true;
}

// MODEL_MOVE_TARGETPOSITION_EFFECT

bool Move_MODEL_MOVE_TARGETPOSITION_EFFECT(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0)
        {
            //float fScale = 0.f;
            vec3_t vLight, vPos, vAngle, vRelativePos;
            Vector(1.0f, 0.7f, 0.3f, vLight);
            Vector(0.0f, 0.0f, 0.0f, vAngle);
            Vector(0.0f, 0.0f, 0.0f, vRelativePos);
            VectorCopy(o->Position, vPos);
            vPos[2] += 110.f;

            {
                CreateParticleFpsChecked(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 24, 1.0f, o);
            }

            if ((int)o->LifeTime % 15 == 0)
            {
                CreateEffectFpsChecked(BITMAP_TARGET_POSITION_EFFECT1, o->Position, vAngle, vLight,
                                       0);  //, NULL, -1, 0, 0, 0, fScale );
            }

            if (o->LifeTime <= 10)
            {
                o->BlendMeshLight -= (0.05f) * FPS_ANIMATION_FACTOR;
                o->Light[0] *= pow(o->BlendMeshLight, FPS_ANIMATION_FACTOR);
                o->Light[1] *= pow(o->BlendMeshLight, FPS_ANIMATION_FACTOR);
                o->Light[2] *= pow(o->BlendMeshLight, FPS_ANIMATION_FACTOR);
            }
        }
    }
    return true;
}

// BITMAP_TARGET_POSITION_EFFECT1

bool Move_BITMAP_TARGET_POSITION_EFFECT1(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0)
        {
            o->Scale -= (0.04f) * FPS_ANIMATION_FACTOR;
            if (o->Scale <= 0.2f)
            {
                o->Live = false;
            }
            if (o->LifeTime <= 10)
            {
                o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;
                o->Light[0] *= pow(o->Alpha, FPS_ANIMATION_FACTOR);
                o->Light[1] *= pow(o->Alpha, FPS_ANIMATION_FACTOR);
                o->Light[2] *= pow(o->Alpha, FPS_ANIMATION_FACTOR);
            }
        }
    }
    return true;
}

// BITMAP_TARGET_POSITION_EFFECT2

bool Move_BITMAP_TARGET_POSITION_EFFECT2(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0)
        {
            if (o->Scale >= 1.8f)
            {
                o->m_iAnimation = 0;
            }
            else if (o->Scale <= 0.8f)
            {
                o->m_iAnimation = 1;
            }

            if (o->m_iAnimation == 0)
            {
                o->Scale -= (0.15f) * FPS_ANIMATION_FACTOR;
            }
            else if (o->m_iAnimation == 1)
            {
                o->Scale += (0.15f) * FPS_ANIMATION_FACTOR;
            }

            if (o->LifeTime <= 10)
            {
                o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;
                o->Light[0] *= pow(o->Alpha, FPS_ANIMATION_FACTOR);
                o->Light[1] *= pow(o->Alpha, FPS_ANIMATION_FACTOR);
                o->Light[2] *= pow(o->Alpha, FPS_ANIMATION_FACTOR);
            }
        }
    }
    return true;
}

// MODEL_EFFECT_SAPITRES_ATTACK

bool Move_MODEL_EFFECT_SD_AURA(OBJECT* o, int index, float Luminosity)
{
    {
        vec3_t Temp_Pos;
        BMD*   b = &Models[o->Owner->Type];
        b->TransformByObjectBone(Temp_Pos, o->Owner, 18);
        Temp_Pos[2] -= 30.0f;
        VectorCopy(Temp_Pos, o->Position);
        o->LifeTime = 100;
    }
    return true;
}

// BITMAP_WATERFALL_4

static void React_LightRedWhenOwnerNotNULLAndOwnerAfterLiv(auto& o)
{
    o->LifeTime = 10;

    if (g_isCharacterBuff(o->Owner, eBuff_Def_up_Ourforces))
    {
        if (rand() % 70 == 7)
        {
            if (!SearchEffect(MODEL_WINDFOCE_MIRROR, o->Owner))
            {
                vec3_t vLight;
                Vector(0.6f, 0.6f, 1.0f, vLight);
                CreateEffectFpsChecked(MODEL_WINDFOCE_MIRROR, o->Owner->Position, o->Angle, vLight, 0, o->Owner, -1, 0,
                                       0, 0, 1.0f);
            }
        }
    }
}

bool Move_BITMAP_LIGHT_RED(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        if (o->Owner != NULL && o->Owner->Live == true &&
            (g_isCharacterBuff(o->Owner, eBuff_Hp_up_Ourforces) ||
             g_isCharacterBuff(o->Owner, eBuff_Att_up_Ourforces) ||
             g_isCharacterBuff(o->Owner, eBuff_Def_up_Ourforces)))
        {
            React_LightRedWhenOwnerNotNULLAndOwnerAfterLiv(o);
        }
        else if (o->SubType == 3 || o->SubType == 4)
        {
            vec3_t Light;
            float  Luminosity = (float)(rand() % 5) * 0.1f;
            Vector(Luminosity + 0.4f, Luminosity + 0.0f, Luminosity + 0.0f, Light);
            int range = 2;
            if (o->SubType == 4)
            {
                range = 3;
            }
            AddTerrainLight(o->Position[0], o->Position[1], Light, range, PrimaryTerrainLight);
        }
        else
        {
            o->LifeTime = 0;
        }

        // Subtypes 3/4 are independent terrain lights and may have no owner.
        if (o->Owner == nullptr)
            return true;
        if (g_isCharacterBuff(o->Owner, eBuff_Cloaking) && (o->SubType != 3))
            return true;

        if (g_isCharacterBuff(o->Owner, eBuff_Att_up_Ourforces) || o->SubType == 1)
        {
            vec3_t Light, Angle;
            Vector(0.f, 0.f, 0.f, Angle);
            BMD*   b = &Models[o->Owner->Type];
            vec3_t Position;

            if (g_isCharacterBuff(o->Owner, eBuff_Att_up_Ourforces))
            {
                if ((int)o->LifeTime % 2 == 0)
                {
                    VectorCopy(o->Position, Position);
                    Vector(1.0f, 0.12f, 0.0f, Light);
                    b->TransformByObjectBone(Position, o->Owner, (Render::Effects::VisualChance(2)) ? 26 : 35);
                    CreateParticleFpsChecked(BITMAP_SMOKELINE1, Position, o->Angle, Light, 5, 0.005f, o->Owner);
                }
            }
        }
    }
    return true;
}

// MODEL_WINDFOCE_MIRROR

bool Move_MODEL_TARGETMON_EFFECT(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->Owner == NULL || o->Owner->Live == false)
        {
            o->Live     = 0;
            o->LifeTime = 0;
            return true;
        }

        if (o->SubType == 1 && o->Owner->m_sTargetIndex < 0)
            return true;

        if (o->Owner->Type < 0 || o->Owner->Type >= MAX_MODELS)
            return true;

        BMD*   pModel = &Models[o->Owner->Type];
        vec3_t MonRanPos;
        VectorCopy(o->Owner->Position, MonRanPos);
        if (pModel->NumBones > 1)
        {
            int BoneIndex = rand() % (pModel->NumBones - 1);
            pModel->TransformByObjectBone(MonRanPos, o->Owner, BoneIndex);
        }
        else if (pModel->NumBones == 1)
        {
            pModel->TransformByObjectBone(MonRanPos, o->Owner, 0);
        }

        vec3_t vLight;
        Vector(1.0f, 1.0f, 1.0f, vLight);
        float fScale = o->Scale * (rand() % 5 + 5) * 0.1f;
        VectorCopy(MonRanPos, o->Position);
        for (int i = 0; i < 3; ++i)
        {
            switch (rand() % 3)
            {
                case 0:
                    CreateParticleFpsChecked(BITMAP_FIRE_HIK1, o->Position, o->Angle, vLight, 0, fScale);
                    break;
                case 1:
                    CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, o->Position, o->Angle, vLight, 4, fScale);
                    break;
                case 2:
                    CreateParticleFpsChecked(BITMAP_FIRE_HIK3, o->Position, o->Angle, vLight, 0, fScale);
                    break;
            }
        }
    }
    return true;
}

// MODEL_VOLCANO_OF_MONK
}
