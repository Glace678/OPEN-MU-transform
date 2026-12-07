// 职责：推进同类特效的固定步运动。
// 入口：Move 回调。
// 上游：特效注册表。
// 下游：粒子、技能与场景模拟。
// 不变量：本模块只在固定步内调用。
#include "stdafx.h"
#include <optional>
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
bool Move_MODEL_ARROW_AUTOLOAD(OBJECT* o, int index, float Luminosity)
{
    if (o->Owner == nullptr)
    {
        o->LifeTime = 0;
        o->Live     = false;
        return true;
    }
    {
        if (o->SubType == 0)
        {
            OBJECT* pOwn = o->Owner;
            if ((int)o->LifeTime % 10 == 0)
            {
                CreateEffectFpsChecked(MODEL_ARROW_AUTOLOAD, pOwn->Position, pOwn->Angle, pOwn->Light, 1, pOwn);
            }
        }
        else if (o->SubType == 1)
        {
            vec3_t tmp = {-10.f, 5.f, 10.f};

            if (o->LifeTime < 20)
            {
                float flumi = (float)(o->LifeTime - 20) / 20.f;
                VectorScale(o->Direction, flumi, o->Light);
            }

            OBJECT* pOwner = o->Owner;
            if (pOwner->BoneTransform == nullptr || pOwner->Type < 0 || pOwner->Type >= MAX_MODELS ||
                Models[pOwner->Type].NumBones <= 47)
            {
                o->LifeTime = 0;
                o->Live     = false;
                return true;
            }
            VectorTransform(tmp, pOwner->BoneTransform[47], o->Position);
            VectorScale(o->Position, pOwner->Scale, o->Position);
            VectorAddScaled(o->Position, pOwner->Position, o->Position, FPS_ANIMATION_FACTOR);
            VectorCopy(pOwner->Angle, o->Angle);
            o->Angle[0] += 85.f;
            o->Angle[1] += -17.f;
            o->Angle[2] += (20.f) * FPS_ANIMATION_FACTOR;
        }
    }
    return true;
}

// MODEL_INFINITY_ARROW

bool Move_MODEL_INFINITY_ARROW(OBJECT* o, int index, float Luminosity)
{
    {
        vec3_t  tmp    = {0.f, 0.f, 0.f};
        OBJECT* pOwner = o->Owner;
        if (pOwner == nullptr || pOwner->BoneTransform == nullptr || pOwner->Type < 0 || pOwner->Type >= MAX_MODELS ||
            Models[pOwner->Type].NumBones <= 29)
        {
            o->LifeTime = 0;
            o->Live     = false;
            return true;
        }
        if (o->SubType == 1)
        {
            o->Light[0] *= pow(0.95f, FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(0.95f, FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(0.95f, FPS_ANIMATION_FACTOR);
        }
        VectorTransform(tmp, pOwner->BoneTransform[29], o->Position);
        VectorScale(o->Position, pOwner->Scale, o->Position);
        VectorAddScaled(o->Position, pOwner->Position, o->Position, FPS_ANIMATION_FACTOR);
        VectorCopy(pOwner->Angle, o->Angle);
    }
    return true;
}

// MODEL_INFINITY_ARROW1, MODEL_INFINITY_ARROW2, MODEL_INFINITY_ARROW3

bool Move_MODEL_INFINITY_ARROW1(OBJECT* o, int index, float Luminosity)
{
    if (o->Owner == nullptr)
    {
        o->LifeTime = 0;
        o->Live     = false;
        return true;
    }
    {
        if (o->SubType == 0)
        {
            o->Light[0] *= pow(0.95f, FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(0.95f, FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(0.95f, FPS_ANIMATION_FACTOR);
            VectorCopy(o->Owner->Position, o->Position);
        }
        else if (o->SubType == 1)
        {
            o->Light[0] *= pow(0.98f, FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(0.98f, FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(0.98f, FPS_ANIMATION_FACTOR);
            if ((int)o->LifeTime == 40)
                CreateEffectFpsChecked(MODEL_INFINITY_ARROW3, o->Position, o->Angle, o->Light, 2, o);
            else if ((int)o->LifeTime == 20)
                CreateEffectFpsChecked(MODEL_INFINITY_ARROW3, o->Position, o->Angle, o->Light, 3, o);
            VectorCopy(o->Owner->Position, o->Position);
        }
        else if (o->SubType == 2)
        {
            o->Light[0] *= pow(0.98f, FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(0.98f, FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(0.98f, FPS_ANIMATION_FACTOR);
            VectorCopy(o->Owner->Position, o->Position);
        }
        else if (o->SubType == 3)
        {
            o->Light[0] *= pow(0.98f, FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(0.98f, FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(0.98f, FPS_ANIMATION_FACTOR);
            VectorCopy(o->Owner->Position, o->Position);
        }
    }
    return true;
}

// MODEL_SHIELD_CRASH

bool Move_MODEL_IRON_RIDER_ARROW(OBJECT* o, int index, float Luminosity)
{
    {
        o->Scale *= pow(1.05f, FPS_ANIMATION_FACTOR);
        if (o->LifeTime < 5)
        {
            o->Light[0] *= pow(0.7f, FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(0.7f, FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(0.7f, FPS_ANIMATION_FACTOR);
        }
        vec3_t vPos;
        VectorScale(o->Direction, o->Velocity, vPos);
        VectorAddScaled(o->Position, vPos, o->Position, FPS_ANIMATION_FACTOR);
        CreateSprite(BITMAP_LIGHT + 3, o->Position, 4.0f, o->Light, o);
        CreateSprite(BITMAP_DS_EFFECT, o->Position, 2.5f, o->Light, o);
        CreateParticleFpsChecked(BITMAP_SPARK + 1, o->Position, o->Angle, o->Light, 10, 3.0f);

        VectorCopy(o->Position, o->EyeLeft);
        CreateEffectFpsChecked(MODEL_WAVES, o->Position, o->Angle, o->Light, 3, NULL, 0);
    }
    return true;
}

// MODEL_MULTI_SHOT3

bool Move_MODEL_MULTI_SHOT3(OBJECT* o, int index, float Luminosity)
{
    o->Scale += (0.25f) * FPS_ANIMATION_FACTOR;
    o->BlendMeshLight = (float)o->LifeTime / 18.f;
    o->Alpha          = o->BlendMeshLight;
    return true;
}

// MODEL_MULTI_SHOT1

bool Move_MODEL_MULTI_SHOT1(OBJECT* o, int index, float Luminosity)
{
    o->Scale += (0.2f) * FPS_ANIMATION_FACTOR;
    o->BlendMeshLight = (float)o->LifeTime / 18.f;
    o->Alpha          = o->BlendMeshLight;
    return true;
}

// MODEL_MULTI_SHOT2

bool Move_MODEL_MULTI_SHOT2(OBJECT* o, int index, float Luminosity)
{
    o->Scale += (0.3f) * FPS_ANIMATION_FACTOR;
    o->BlendMeshLight = (float)o->LifeTime / 18.f;
    o->Alpha          = o->BlendMeshLight;
    return true;
}

// MODEL_BLADE_SKILL

bool Move_MODEL_KENTAUROS_ARROW(OBJECT* o, int index, float Luminosity)
{
    {
        if ((int)o->LifeTime == 24)
        {
            vec3_t  vDir;
            vec34_t vMat;
            Vector(0.f, -1.f, 0.f, vDir);
            AngleMatrix(o->Angle, vMat);
            VectorRotate(vDir, vMat, o->Direction);
            CreateJointFpsChecked(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 17, o, 15.f, 40);
        }
        if (o->LifeTime <= 24)
        {
            o->Scale *= pow(1.05f, FPS_ANIMATION_FACTOR);
            vec3_t vLight = {0.3f, 0.5f, 1.f};
            vec3_t vPos;
            VectorScale(o->Direction, o->Velocity, vPos);
            VectorAddScaled(o->Position, vPos, o->Position, FPS_ANIMATION_FACTOR);
            //			CreateParticle(BITMAP_FLAME, o->Position, o->Angle, vLight, 8, 3.5f);
            CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, vLight, 26, 0.2f);
            CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, vLight, 26, 0.2f);
            //			CreateJoint ( BITMAP_FLARE+1, o->Position, o->Position, o->Angle, 9, o, 10.f, 40 );
        }
        //			else
        o->Alpha += (0.001f) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_WARP3, MODEL_WARP2, MODEL_WARP, MODEL_WARP6, MODEL_WARP5, MODEL_WARP4

bool Move_MODEL_ARROW_BEST_CROSSBOW(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    float  Matrix[3][4];
    if (o->LifeTime > 25)
    {
        o->BlendMeshLight = (30 - o->LifeTime) / 40.f;
    }
    else
    {
        o->BlendMeshLight = 1.f;
    }
    o->Angle[1] += (rand() % 60 + 30.f) * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Position, o->EyeLeft);

    VectorCopy(o->Angle, Angle);
    AngleMatrix(Angle, Matrix);
    VectorRotate(o->Direction, Matrix, Position);
    VectorAdd(o->EyeLeft, Position, o->EyeLeft);

    Vector(Luminosity * 1.f, Luminosity * 0.4f, Luminosity * 0.2f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    CheckClientArrow(o);
    return true;
}

// MODEL_ARROW_DOUBLE

bool Move_MODEL_ARROW_DOUBLE(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    o->Angle[1] += (30.f) * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Position, o->EyeLeft);
    Vector(Luminosity * 0.2f, Luminosity * 0.4f, Luminosity * 1.f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    CheckClientArrow(o);
    return true;
}

// MODEL_ARROW_HOLY

bool Move_MODEL_ARROW_HOLY(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    if (o->SubType == 1)
    {
        o->Angle[1] += (60.f) * FPS_ANIMATION_FACTOR;

        if ((int)o->LifeTime == 13)
            CreateEffectFpsChecked(MODEL_PIERCING, o->Position, o->Angle, o->Light, 3, o);
        CheckClientArrow(o);

        Vector(Luminosity * 0.9f, Luminosity * 0.4f, Luminosity * 0.6f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    }
    else
    {
        o->Angle[1] += (30.f) * FPS_ANIMATION_FACTOR;

        Vector(Luminosity * 0.2f, Luminosity * 0.4f, Luminosity * 1.f, Light);
        AddTerrainLight(o->StartPosition[0], o->StartPosition[1], Light, 2, PrimaryTerrainLight);

        if (o->SubType != 0)
        {
            if ((int)o->LifeTime == 13)
            {
                CreateEffectFpsChecked(MODEL_PIERCING, o->Position, o->Angle, o->Light, 0, o);
            }
            else if ((int)o->LifeTime == 30)
            {
                o->AttackPoint[0] = 0;
                o->Kind           = 1;
            }
        }
    }
    return true;
}

// MODEL_ARROW

bool Move_MODEL_ARROW(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    Vector(Luminosity * 0.8f, Luminosity * 0.5f, Luminosity * 0.2f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);

    if (o->SubType == 3 || o->SubType == 4)
    {
        if (o->SubType == 3)
        {
            o->Angle[0] += (o->Gravity) * FPS_ANIMATION_FACTOR;
        }
        if (o->Angle[0] > 50)
        {
            o->Angle[0] = 50.f;
        }

        int PositionX = (int)(o->Position[0] / TERRAIN_SCALE);
        int PositionY = (int)(o->Position[1] / TERRAIN_SCALE);
        int WallIndex = TERRAIN_INDEX_REPEAT(PositionX, PositionY);
        int Wall      = TerrainWall[WallIndex] & TW_NOGROUND;

        if (Wall != TW_NOGROUND)
        {
            float Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
            if (o->Position[2] < Height)
            {
                o->Position[2] = Height + 10;
                Vector(0.f, 0.f, 0.f, o->Direction);
            }
        }
        CreateParticleFpsChecked(BITMAP_FIRE, o->Position, o->Angle, Light, 5);
    }
    else if (o->SubType == 5)
    {
        Vector(Luminosity * 0.1f, Luminosity * 0.6f, Luminosity * 0.3f, Light);
        CreateParticleFpsChecked(BITMAP_FIRE, o->Position, o->Angle, Light);
        CheckClientArrow(o);
    }
    else
    {
        CreateParticleFpsChecked(BITMAP_FIRE, o->Position, o->Angle, Light);
        CheckClientArrow(o);
    }
    return true;
}

// MODEL_ARROW_STEEL, MODEL_ARROW_THUNDER, MODEL_ARROW_LASER, MODEL_ARROW_V, MODEL_ARROW_SAW, MODEL_ARROW_NATURE, MODEL_ARROW_WING, MODEL_LACEARROW

static void React_ArrowSteelWhenSubTypeIs1(auto& Light, auto& Luminosity, auto& Position, auto& o)
{
    Vector(0.1f, 0.4f, 0.1f, Light);
    CreateSprite(BITMAP_LIGHTNING + 1, o->Position, 0.3f, Light, o, (int)WorldTime * 0.1f);
    CreateSprite(BITMAP_LIGHTNING + 1, o->Position, 0.7f, Light, o, -(int)WorldTime * 0.1f);

    Vector(Luminosity * 0.2f, Luminosity * 0.8f, Luminosity * 0.2f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);

    o->Angle[1] += (60.f) * FPS_ANIMATION_FACTOR;

    if (o->LifeTime > 25 && ((int)o->LifeTime % 2) == 0)
    {
        for (int j = 0; j < 2; j++)
        {
            Vector((float)(rand() % 32 - 16), (float)(rand() % 64 - 32), (float)(rand() % 32 - 16), Position);
            VectorAdd(Position, o->Position, Position);

            Vector(0.4f, 1.f, 0.2f, Light);
            CreateParticleFpsChecked(BITMAP_FLARE, Position, o->Angle, Light, 5, 0.2f);
        }
    }
}

bool Move_MODEL_ARROW_STEEL(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Position;
    if (o->Type == MODEL_ARROW_NATURE)
    {
        if (o->SubType == 1)
        {
            React_ArrowSteelWhenSubTypeIs1(Light, Luminosity, Position, o);
        }
        else
        {
            CreateSprite(BITMAP_LIGHTNING + 1, o->Position, 0.5f, o->Light, o, (int)WorldTime * 0.1f);
            CreateSprite(BITMAP_LIGHTNING + 1, o->Position, 1.f, o->Light, o, -(int)WorldTime * 0.1f);
            for (int j = 0; j < 4; j++)
            {
                Vector((float)(rand() % 32 - 16), (float)(rand() % 64 - 32), (float)(rand() % 32 - 16), Position);
                VectorAdd(Position, o->Position, Position);
                CreateParticleFpsChecked(BITMAP_FLOWER01 + rand() % 3, Position, o->Angle, o->Light);
                //CreateParticle(BITMAP_BUBBLE,Position,o->Angle,o->Light);
            }
            o->Angle[1] += (30.f) * FPS_ANIMATION_FACTOR;

            Vector(Luminosity * 0.6f, Luminosity * 0.8f, Luminosity * 0.8f, Light);
            AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
        }
    }
    else if (o->Type == MODEL_LACEARROW)
    {
        o->Angle[1] += (60.f) * FPS_ANIMATION_FACTOR;

        if (((int)o->LifeTime % 2) == 0)
        {
            for (int j = 0; j < 3; j++)
            {
                Vector((float)(rand() % 32 - 16), (float)(rand() % 64 - 32), (float)(rand() % 32 - 16), Position);
                VectorAdd(Position, o->Position, Position);

                Vector(0.4f, 0.2f, 1.f, Light);
                CreateParticleFpsChecked(BITMAP_FLARE, Position, o->Angle, Light, 5, 0.2f);
            }
        }
        VectorCopy(o->Position, o->EyeLeft);
        CreateEffectFpsChecked(MODEL_WAVES, o->Position, o->Angle, o->Light, 3, NULL, 0);

        Vector(Luminosity * 0.6f, Luminosity * 0.2f, Luminosity * 0.8f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    }
    else if (o->Type == MODEL_ARROW_WING)
    {
        CreateSprite(BITMAP_LIGHTNING + 1, o->Position, 0.5f, o->Light, o, (int)WorldTime * 0.1f);
        CreateSprite(BITMAP_LIGHTNING + 1, o->Position, 1.f, o->Light, o, -(int)WorldTime * 0.1f);
        for (int j = 0; j < 4; j++)
        {
            Vector((float)(rand() % 16 - 8), (float)(rand() % 16 - 8), (float)(rand() % 16 - 8), Position);
            VectorAdd(Position, o->Position, Position);
            CreateParticleFpsChecked(BITMAP_BUBBLE, Position, o->Angle, o->Light, 1);
        }
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 0);

        Vector(Luminosity * 0.6f, Luminosity * 0.8f, Luminosity * 0.8f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    }
    CheckClientArrow(o);
    return true;
}

// MODEL_DARK_SCREAM_FIRE, MODEL_DARK_SCREAM

bool Move_MODEL_ARROW_SPARK(OBJECT* o, int index, float Luminosity)
{
    {
        o->Angle[1] += (35.0f) * FPS_ANIMATION_FACTOR;
        CheckClientArrow(o);
    }
    return true;
}

// MODEL_ARROW_RING

bool Move_MODEL_ARROW_RING(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        VectorCopy(o->Position, o->EyeLeft);
        Vector(0.0f, 1.0f, 0.1f, o->Light);
        CreateEffectFpsChecked(MODEL_WAVES, o->Position, o->Angle, o->Light, 4, NULL, 0);

        Vector(Luminosity * 0.6f, Luminosity * 0.2f, Luminosity * 0.8f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);

        CheckClientArrow(o);
    }
    return true;
}

// MODEL_ARROW_TANKER

bool Move_MODEL_ARROW_BOMB(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Position;
    {
        Vector(1.f, 0.6f, 0.4f, Light);
        CreateSprite(BITMAP_LIGHT, o->Position, 1.f, Light, o, (int)WorldTime * 0.1f);
        CreateSprite(BITMAP_LIGHT, o->Position, 2.f, Light, o, -(int)WorldTime * 0.1f);

        for (int j = 0; j < 4; j++)
        {
            Vector((float)(rand() % 16 - 8), (float)(rand() % 16 - 8), (float)(rand() % 16 - 8), Position);
            VectorAdd(Position, o->Position, Position);
            CreateParticleFpsChecked(BITMAP_BUBBLE, Position, o->Angle, o->Light, 1);
        }
        MoveJump(o);
        if ((int)o->LifeTime == 1)
        {
            CreateBomb(o->Position, true);
            if (o->Owner == &Hero->Object && o->SubType != 99)
                AttackCharacterRange(o->Skill, o->Position, 100.f, o->Weapon, o->PKKey);
        }

        Vector(Luminosity * 0.6f, Luminosity * 0.8f, Luminosity * 0.8f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
        CheckClientArrow(o);
    }
    return true;
}

// MODEL_ARROW_DARKSTINGER

bool Move_MODEL_ARROW_DARKSTINGER(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        CheckClientArrow(o);

        BMD* pModel = &Models[o->Type];

        int iNumCreateFeather = rand() % 2;

        vec3_t vPos;

        Vector(0.6f, 0.7f, 0.9f, Light);
        pModel->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                          o->HeadAngle, false, false);
        pModel->TransformByObjectBone(vPos, o, 0);

        float  Matrix[3][4];
        vec3_t Angle;
        vec3_t Position;
        VectorCopy(o->Angle, Angle);
        AngleMatrix(Angle, Matrix);
        VectorRotate(o->Direction, Matrix, Position);
        VectorAdd(vPos, Position, vPos);

        CreateSprite(BITMAP_LIGHT, vPos, 3.0f, Light, o);
        CreateSprite(BITMAP_LIGHT, vPos, 2.0f, Light, o);

        if ((int)o->LifeTime == 30 || (int)o->LifeTime == 28 || (int)o->LifeTime == 26 || (int)o->LifeTime == 24)
        {
            int iNumCreateFeather = rand() % 3;
            Vector(0.6f, 0.7f, 0.9f, Light);
            pModel->TransformByObjectBone(vPos, o, 1);
            for (int i = 0; i < iNumCreateFeather; i++)
            {
                CreateEffectFpsChecked(MODEL_FEATHER, vPos, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 0.6f);
                CreateEffectFpsChecked(MODEL_FEATHER, vPos, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 0.6f);
            }
        }

        if ((int)o->LifeTime == 30)
        {
            pModel->TransformByObjectBone(vPos, o, 1);
            Vector(0.4f, 0.4f, 0.9f, Light);
            CreateJointFpsChecked(BITMAP_FLARE + 1, vPos, vPos, o->Angle, 18, o, 90.f, 40, 0, 0, -1, Light);
        }
    }
    return true;
}

// MODEL_DUNGEON_STONE01

bool Move_BITMAP_SHOTGUN(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    float  Matrix[3][4];
    vec3_t p;
    {
        Vector(Luminosity * 0.5f, Luminosity * 0.5f, Luminosity * 0.8f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);

        Vector(1.f, 1.f, 1.f, Light);
        VectorCopy(o->Angle, Angle);
        Angle[2] += 90.f;

        o->Scale = ((15 - o->LifeTime) / 20.f) * (rand() % 3 + 2);

        AngleMatrix(Angle, Matrix);
        Vector(0.f, 20.f, 0.f, p);
        VectorRotate(p, Matrix, Position);
        VectorAdd(o->Position, Position, o->StartPosition);
        CreateParticleFpsChecked(BITMAP_FIRE + 2, o->StartPosition, o->Angle, Light, 10, o->Scale);

        Vector(0.f, -20.f, 0.f, p);
        VectorRotate(p, Matrix, Position);
        VectorAdd(o->Position, Position, o->StartPosition);
        CreateParticleFpsChecked(BITMAP_FIRE + 2, o->StartPosition, o->Angle, Light, 10, o->Scale);

        if ((int)o->LifeTime == 1)
        {
            CreateBomb2(o->Position, false);
        }
    }
    return true;
}

// MODEL_SHINE

bool Move_MODEL_ARROW_DRILL(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    float  Matrix[3][4];
    if (o->SubType == 0 || o->SubType == 2)
    {
        o->Angle[1] += (30.f) * FPS_ANIMATION_FACTOR;

        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, Light, 13);
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, Light, 13);
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, Light, 13);

        if ((int)o->LifeTime == 1)
        {
            CreateBomb(o->Position, true);
        }

        VectorCopy(o->Position, o->EyeLeft);
        VectorCopy(o->Angle, Angle);
        AngleMatrix(Angle, Matrix);
        VectorRotate(o->Direction, Matrix, Position);
        VectorAdd(o->EyeLeft, Position, o->EyeLeft);

        Vector(Luminosity * 1.f, Luminosity * 0.4f, Luminosity * 0.2f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
        CheckClientArrow(o);
    }
    return true;
}

// MODEL_COMBO

bool Move_MODEL_ARROW_IMPACT(OBJECT* o, int index, float Luminosity)
{
    vec3_t Position;
    o->Angle[0] -= (5.f) * FPS_ANIMATION_FACTOR;
    o->Direction[1] -= (8.f) * FPS_ANIMATION_FACTOR;

    if (o->LifeTime < 2 && o->SubType == 0 && o->Owner != NULL)
    {
        o->Angle[0] = 90.f;
        o->SubType  = 1;

        VectorCopy(o->Owner->Position, Position);
        Position[0] += rand() % 100 - 50.f;
        Position[1] += rand() % 100 - 50.f;
        Position[2] += 1200.f;
        CreateJointFpsChecked(BITMAP_FLASH, Position, Position, o->Angle, 2, o, 50.f);
        CreateJointFpsChecked(BITMAP_FLASH, Position, Position, o->Angle, 3, o, 50.f);
    }
    else if (o->SubType == 1)
    {
        o->Live = false;
    }
    return true;
}

// MODEL_SWORD_FORCE
}
