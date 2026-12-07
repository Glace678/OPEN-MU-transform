// 职责：推进同类特效的固定步运动。
// 入口：Move 回调。
// 上游：特效注册表。
// 下游：粒子、技能与场景模拟。
// 不变量：本模块只在固定步内调用。
#include "stdafx.h"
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
namespace
{
void MoveHomingSkillTrail(OBJECT* effect, int trailType, int trailSubtype, bool createMagic)
{
    if (effect->Owner == nullptr)
        return;
    vec3_t target;
    VectorAdd(effect->Owner->Position, effect->StartPosition, target);
    for (int step = 1; step < effect->Gravity; ++step)
    {
        if (Render::Effects::VisualChance(2))
            effect->Angle[0] += (effect->Angle[0] < -90.f ? 20.f : -20.f) * FPS_ANIMATION_FACTOR;
        MoveHumming(effect->Position, effect->Angle, target, effect->Velocity);
        effect->Velocity += 0.4f * FPS_ANIMATION_FACTOR;
        if (effect->LifeTime < 10)
        {
            effect->Velocity += 0.1f * FPS_ANIMATION_FACTOR;
            if (createMagic)
                CreateEffectFpsChecked(BITMAP_MAGIC + 1, effect->Position, effect->Angle, effect->Light, 1, effect);
        }
        float  matrix[3][4];
        vec3_t offset;
        AngleMatrix(effect->Angle, matrix);
        VectorRotate(effect->Direction, matrix, offset);
        VectorAddScaled(effect->Position, offset, effect->Position, FPS_ANIMATION_FACTOR);
        CreateEffectFpsChecked(trailType, effect->Position, effect->Angle, effect->Light, trailSubtype, effect);
    }
    effect->Gravity += 0.1f * FPS_ANIMATION_FACTOR;
    PlayBuffer(SOUND_ATTACK_FIRE_BUST_EXP);
}
}

// MODEL_DRAGON
static void React_DragonOtherwiseFTempAtMost8000fAndFTem(auto& o)
{
    if (o->CollisionRange)
    {
        o->Timer          = o->Angle[2];
        o->Gravity        = o->Gravity * -1.0f;
        o->CollisionRange = false;
    }
    if (o->Timer >= o->Angle[2] - 60.0f)
    {
        o->Angle[2] += (0.5f * o->Gravity * 3.0f) * FPS_ANIMATION_FACTOR;
        o->Kind = 1;
    }
    else if (o->Timer <= o->Angle[2] + 60.0f)
    {
        o->Angle[2] += (0.5f * o->Gravity * 3.0f) * FPS_ANIMATION_FACTOR;
        o->Kind = 0;
    }
    else
    {
        o->CollisionRange = true;
        o->Kind           = 2;
    }
}

bool Move_MODEL_DRAGON(OBJECT* o, int index, float Luminosity)
{
    {
        vec3_t vTemp;
        VectorSubtract(o->Position, o->StartPosition, vTemp);
        float fTemp = VectorLength(vTemp);

        if (o->Angle[2] >= 360.0f)
            o->Angle[2] = 0.0f;
        if (o->Angle[2] <= -360.0f)
            o->Angle[2] = 0.0f;
        if (o->Angle[1] >= 360.0f)
            o->Angle[1] = 0.0f;
        if (o->Angle[1] <= -360.0f)
            o->Angle[1] = 0.0f;

        switch (o->Kind)
        {
            case 0:
                o->Timer = 30.0f;
                break;
            case 1:
                o->Timer = -30.0f;
                break;
            default:
                o->Timer = 0.0f;
                break;
        }
        if (o->Timer > o->Angle[1])
            o->Angle[1] += 0.5f;
        if (o->Timer < o->Angle[1])
            o->Angle[1] -= 0.5f;

        if (fTemp <= 800.0f && fTemp >= -800.0f)
        {
            o->Kind     = 2;
            o->Distance = 0.0f;
            o->Angle[2] += (0.5f * o->Distance / 2.0f) * FPS_ANIMATION_FACTOR;
            o->CollisionRange = true;
        }
        else
        {
            React_DragonOtherwiseFTempAtMost8000fAndFTem(o);
        }

        if (o->LifeTime <= 10)
            o->LifeTime = 1000;
        if (o->AnimationFrame >= 40.0f)
        {
            o->AnimationFrame      = 0.0f;
            o->PriorAnimationFrame = 0.0f;
            o->CurrentAction       = 0;
        }
    }
    return true;
}

// MODEL_ARROW_AUTOLOAD

bool Move_MODEL__SPEAR(OBJECT* o, int index, float Luminosity)
{
    {
        vec3_t Angle, p, Position;
        Vector(0.f, 0.f, 0.f, Position);
        float Matrix[3][4];
        Vector(0.f, -100.f, 0.f, p);
        for (int j = 0; j < 3; j++)
        {
            Vector((float)(rand() % 90), 0.f, (float)(rand() % 360), Angle);
            AngleMatrix(Angle, Matrix);
            VectorRotate(p, Matrix, Position);
            VectorSubtract(o->Position, Position, Position);
            //Position[2] += 30.f;
            CreateJointFpsChecked(BITMAP_JOINT_HEALING, Position, o->Position, Angle, 6, NULL, 5.f);
        }
    }
    return true;
}

// MODEL_HALLOWEEN_CANDY_BLUE, MODEL_HALLOWEEN_CANDY_ORANGE, MODEL_HALLOWEEN_CANDY_YELLOW, MODEL_HALLOWEEN_CANDY_RED, MODEL_HALLOWEEN_CANDY_HOBAK, MODEL_HALLOWEEN_CANDY_STAR

bool Move_MODEL_SPEARSKILL(OBJECT* o, int index, float Luminosity)
{
    return true;
}

// BITMAP_FIRE_CURSEDLICH

bool Move_MODEL_TAIL(OBJECT* o, int index, float Luminosity)
{
    o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->Gravity += (60.f) * FPS_ANIMATION_FACTOR;
    o->BlendMeshLight = o->LifeTime / 20.f;
    return true;
}

// MODEL_WAVE_FORCE

bool Move_MODEL_PIERCING(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    if (o->Owner == nullptr || o->Owner->Live == false)
    {
        o->LifeTime = -1;
        return true;
    }
    /*
                    Vector(Luminosity*0.9f,Luminosity*0.4f,Luminosity*0.6f,Light);
            AddTerrainLight(o->StartPosition[0],o->StartPosition[1],Light,2,PrimaryTerrainLight);
        */
    o->Gravity += (90.f) * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Owner->Angle, o->Angle);
    VectorCopy(o->Owner->Angle, o->HeadAngle);
    VectorCopy(o->Position, o->StartPosition);
    VectorCopy(o->Owner->Position, o->Position);
    if (o->SubType == 1)
    {
        Vector(1.f, 1.f, 1.f, Light);

        CreateJointFpsChecked(BITMAP_JOINT_THUNDER, o->Position, o->Position, o->Angle, 3, NULL, 20.f, 7);  //  전기
        CreateSprite(BITMAP_SHINY + 1, o->Position, (float)(rand() % 8 + 8) * 0.2f, Light, o, (float)(rand() % 360));
    }

    if (gMapManager.InHellas())
    {
        if (o->Owner != NULL && o->Owner->Owner != NULL && Hero != nullptr && o->Owner->Owner == (&Hero->Object))
        {
            int PositionX = (int)(o->Position[0] / TERRAIN_SCALE);
            int PositionY = (int)(o->Position[1] / TERRAIN_SCALE);
            AddWaterWave(PositionX, PositionY, 2, -200);
        }
    }

    o->HeadAngle[1] = o->Gravity;
    return true;
}

// MODEL_ARROW_BEST_CROSSBOW

bool Move_MODEL_ARROW_TANKER(OBJECT* o, int index, float Luminosity)
{
    {
        Vector(1.0f, 0.0f, 0.0f, o->Light);
        AddTerrainLight(o->Position[0], o->Position[1], o->Light, 2, PrimaryTerrainLight);
    }
    return true;
}

// MODEL_ARROW_BOMB

bool Move_MODEL_PIERCING2(OBJECT* o, int index, float Luminosity)
{
    vec3_t Position;
    float  Matrix[3][4];
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(o->Direction, Matrix, Position);
    //		VectorAdd(o->Position,Position,o->Position);

    o->Direction[1] += (12.f) * FPS_ANIMATION_FACTOR;
    if (o->Direction[1] >= 0)
    {
        o->Direction[1] = 0;
    }

    if (o->SubType == 1)
    {
        if (o->LifeTime > 1)
        {
            o->BlendMeshLight *= pow(1.0f / (1.6f), FPS_ANIMATION_FACTOR);
            CreateEffectFpsChecked(MODEL_WAVES, o->Position, o->Angle, o->Light, 2, NULL, o->LifeTime);
        }
    }
    else if (o->SubType == 2)
    {
        //			o->Direction[1] -= 10.f;
        if (o->LifeTime > 1)
        {
            o->BlendMeshLight *= pow(1.0f / (1.6f), FPS_ANIMATION_FACTOR);
            CreateEffectFpsChecked(MODEL_WAVES, o->Position, o->Angle, o->Light, 2, NULL, o->LifeTime);
        }
    }
    else
    {
        if (o->LifeTime > 5)
        {
            o->BlendMeshLight *= pow(1.0f / (1.6f), FPS_ANIMATION_FACTOR);
            CreateEffectFpsChecked(MODEL_WAVES, o->Position, o->Angle, o->Light, 2, NULL, o->LifeTime);
        }
    }
    return true;
}

// MODEL_DEASULER

bool Move_MODEL_PIER_PART(OBJECT* o, int index, float Luminosity)
{
    vec3_t Angle;
    vec3_t Position;
    float  Matrix[3][4];
    vec3_t p;
    if (o->SubType == 0)
    {
        MoveHomingSkillTrail(o, MODEL_PIER_PART, 1, false);
    }
    else if (o->SubType == 2)
    {
        if (o->Owner != NULL)
        {
            VectorCopy(o->Owner->Position, p);

            MoveHumming(o->Position, o->Angle, p, o->Velocity);
            o->Velocity += (2.4f) * FPS_ANIMATION_FACTOR;

            AngleMatrix(o->Angle, Matrix);
            VectorRotate(o->Direction, Matrix, Position);
            VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);

            if ((int)o->LifeTime % 3 == 0)
            {
                Vector(-90.f, 0.f, o->Angle[2], Angle);
                CreateJointFpsChecked(BITMAP_JOINT_FORCE, o->Position, o->Position, Angle, 2, NULL, 150.f);
            }
        }
    }
    else if (o->SubType == 1)
    {
        if (o->LifeTime < 5)
        {
            o->Alpha *= pow(1.0f / (1.3f), FPS_ANIMATION_FACTOR);
        }
    }
    return true;
}

// BITMAP_FLARE_FORCE

bool Move_MODEL_ARROW_TANKER_HIT(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        float Height = RequestTerrainHeight(o->Position[0], o->Position[1]);

        if (o->Position[2] < Height + 80.0f)
        {
            if (o->Alpha <= 0.1f)
                o->LifeTime = 0;
            o->Alpha *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);

            Vector(0.0f, 0.0f, -30.0f, o->Direction);
            Vector(1.f, 0.6f, 0.2f, Light);
            CreateParticleFpsChecked(BITMAP_ADV_SMOKE + 1, o->Position, o->Angle, Light);

            if (o->HiddenMesh != 99)
            {
                CreateInferno(o->Position, 1);
                VectorCopy(o->Position, o->StartPosition);
                CreateEffectFpsChecked(BITMAP_CRATER, o->Position, o->Angle, o->Light);
            }

            EarthQuake = (float)(rand() % 8 - 8) * 0.1f;
            EarthQuake *= pow(1.0f / (2.f), FPS_ANIMATION_FACTOR);

            o->HiddenMesh = 99;
        }

        if (o->HiddenMesh == 99)
        {
            o->Position[0] += ((float)(rand() % 100 - 50)) * FPS_ANIMATION_FACTOR;
            o->Position[1] += ((float)(rand() % 100 - 50)) * FPS_ANIMATION_FACTOR;
            o->Position[2] += ((float)(rand() % 100 - 50)) * FPS_ANIMATION_FACTOR;
            o->Scale = 2.2f;
        }

        if (o->Visible)
        {
            vec3_t p1, p2;
            BMD*   b = &Models[o->Type];

            Vector(1.0f, 1.0f, 1.0f, o->Light);
            Vector(0.0f, 1.5f, 0.0f, p1);
            b->TransformPosition(BoneTransform[2], p1, p2);
            CreateParticleFpsChecked(BITMAP_FIRE + 1, o->Position, o->Angle, o->Light, 8, o->Scale - 0.4f, o);
            CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 38, o->Scale, o);
            Vector(1.0f, 0.4f, 0.0f, o->Light);
            CreateParticleFpsChecked(BITMAP_FIRE + 1, o->Position, o->Angle, o->Light, 9, o->Scale - 0.4f, o);
        }

        if (o->HiddenMesh == 99)
        {
            o->Scale = 1.0f;
            VectorCopy(o->StartPosition, o->Position);
        }

        Vector(1.0f, 0.0f, 0.0f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 4, PrimaryTerrainLight);
    }
    return true;
}

// MODEL_FLY_BIG_STONE1

static void React_SkillJavelinWhenLifeTimeBefore25(auto& Matrix, auto& Position, auto& o)
{
    float Distance;
    if (o->LifeTime < 20)
    {
        Distance = MoveHumming(o->Position, o->HeadAngle, o->StartPosition, o->Velocity);
        if (Distance < 100.f)
        {
            VectorCopy(o->StartPosition, o->Position);
            o->Scale += (0.04f) * FPS_ANIMATION_FACTOR;

            if ((int)o->LifeTime % 3 == 0)
            {
                CreateParticleFpsChecked(BITMAP_POUNDING_BALL, o->Position, o->Angle, o->Light, 1);
            }
        }
        else
        {
            CreateParticleFpsChecked(BITMAP_POUNDING_BALL, o->Position, o->Angle, o->Light, 1);
        }
    }
    o->Velocity += (1.5f) * FPS_ANIMATION_FACTOR;

    AngleMatrix(o->HeadAngle, Matrix);
    VectorRotate(o->Direction, Matrix, Position);
    VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);

    o->Gravity = rand() % 30 + 30.f;

    if (o->Direction[1] > -50.f)
    {
        o->Direction[1] -= (8.f) * FPS_ANIMATION_FACTOR;
    }
}

bool Move_MODEL_SKILL_JAVELIN(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Position;
    float  Matrix[3][4];
    float  Height;
    if (o->Owner != NULL)
    {
        VectorCopy(o->Owner->Position, o->StartPosition);
        o->StartPosition[2] += (150.f) * FPS_ANIMATION_FACTOR;
    }

    o->Scale += (0.015f) * FPS_ANIMATION_FACTOR;
    if (o->LifeTime < 25)
    {
        React_SkillJavelinWhenLifeTimeBefore25(Matrix, Position, o);
    }
    else
    {
        o->Gravity += (10.f) * FPS_ANIMATION_FACTOR;
        AngleMatrix(o->HeadAngle, Matrix);
        VectorRotate(o->Direction, Matrix, Position);
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
    }
    o->Angle[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->BlendMeshLight = o->LifeTime / 10.f;
    o->Alpha          = o->BlendMeshLight;

    Height = sinf(o->LifeTime * 0.1f) * 30.f;
    if (o->SubType == 1)
    {
        o->Position[2] = o->StartPosition[2] + Height;
    }
    else if (o->SubType == 2)
    {
        o->Position[2] = o->StartPosition[2] - Height;
    }

    Vector(1.f, 0.6f, 0.3f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    return true;
}

// MODEL_ARROW_IMPACT

bool Move_MODEL_PROJECTILE(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->LifeTime > 38)
        {
            if (o->Owner == nullptr || o->Owner->Type < 0 || o->Owner->Type >= MAX_MODELS ||
                Models[o->Owner->Type].NumBones <= 9)
            {
                o->Live = false;
                return true;
            }
            BMD* b = &Models[o->Owner->Type];
            b->Animation(BoneTransform, o->Owner->AnimationFrame, o->Owner->PriorAnimationFrame, o->Owner->PriorAction,
                         o->Owner->Angle, o->Owner->HeadAngle, false, false);
            vec3_t vRelativePos, vWorldPos;
            Vector(0, 0, 0, vRelativePos);
            b->TransformPosition(BoneTransform[9], vRelativePos, vWorldPos, false);

            o->Position[0] = vWorldPos[0] + o->Owner->Position[0];
            o->Position[1] = vWorldPos[1] + o->Owner->Position[1];
            o->Position[2] = vWorldPos[2] + o->Owner->Position[2];
        }
        else
        {
            if (o->Gravity == 0.0f)
            {
                o->Gravity = 0.1f;

                o->Direction[0] = o->Position[0] - o->StartPosition[0];
                o->Direction[1] = o->Position[1] - o->StartPosition[1];
                o->Direction[2] = o->Position[2] - o->StartPosition[2];
                VectorNormalize(o->Direction);
            }
            o->Angle[0] += (0.5f) * FPS_ANIMATION_FACTOR;
            o->Velocity += (0.2f) * FPS_ANIMATION_FACTOR;

            o->Position[0] += (o->Direction[0] * o->Velocity) * FPS_ANIMATION_FACTOR;
            o->Position[1] += (o->Direction[1] * o->Velocity) * FPS_ANIMATION_FACTOR;
            o->Position[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
        }
    }
    return true;
}

// MODEL_DOOR_CRUSH_EFFECT_PIECE01, MODEL_DOOR_CRUSH_EFFECT_PIECE02, MODEL_DOOR_CRUSH_EFFECT_PIECE03, MODEL_DOOR_CRUSH_EFFECT_PIECE04, MODEL_DOOR_CRUSH_EFFECT_PIECE05, MODEL_DOOR_CRUSH_EFFECT_PIECE06, MODEL_DOOR_CRUSH_EFFECT_PIECE07, MODEL_DOOR_CRUSH_EFFECT_PIECE08, MODEL_DOOR_CRUSH_EFFECT_PIECE09, MODEL_DOOR_CRUSH_EFFECT_PIECE11, MODEL_DOOR_CRUSH_EFFECT_PIECE12, MODEL_DOOR_CRUSH_EFFECT_PIECE13, MODEL_STATUE_CRUSH_EFFECT_PIECE01, MODEL_STATUE_CRUSH_EFFECT_PIECE02, MODEL_STATUE_CRUSH_EFFECT_PIECE03
bool Move_MODEL_DEATH_SPI_SKILL(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0)
        {
            MoveHomingSkillTrail(o, MODEL_TAIL, 0, true);
        }
        else if (o->SubType == 1)
        {
            if (o->LifeTime < 5)
            {
                o->Alpha *= pow(1.0f / (1.3f), FPS_ANIMATION_FACTOR);
            }
        }
    }
    return true;
}

// MODEL_PIER_PART

}
