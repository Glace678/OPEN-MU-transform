// 职责：处理该视觉族的出生或固定步动作。
// 入口：Fortifications。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "Render/Effects/VisualChance.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/OwnerLease.h"
#include "Render/Effects/EffectPresentation.h"
#include "Render/Effects/ModelPresentation.h"
#include "Render/Effects/TickEmissions.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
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
#include "ModelBirth.h"
void MoveCharacter(CHARACTER*, OBJECT*);

namespace EffectFamilies
{
Outcome ModelBirth::OnModelShieldCrash()
{
    {
        o->LifeTime = 24;
        o->Scale    = 1.1f;
        o->Gravity  = o->Velocity;
        Vector(0.5f, 0.5f, 1.f, o->Light);
        VectorCopy(o->Light, o->Direction);

        if (o->SubType == 0)
        {
            CreateEffect(MODEL_SHIELD_CRASH2, Owner->Position, Owner->Angle, o->Light, 0, o->Owner);
        }
        else
        {
            if (o->SubType == 2)
            {
                o->Scale = 0.7;
            }
            o->HiddenMesh = 0;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelShieldCrash2()
{
    {
        o->LifeTime = 24;
        o->Scale    = 1.1f;
        o->Gravity  = o->Velocity;
        Vector(0.5f, 0.5f, 1.f, o->Light);
        VectorCopy(o->Light, o->Direction);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelMayastone1()
{
    {
        o->LifeTime = 40;
        o->Scale    = 6.0f + (float)(rand() % 8 + 15) * 0.1f;
        Vector(0.f, 0.f, -60.f, o->Direction);
        Vector(0.f, 30.f, 0.f, o->HeadAngle);

        CreateJoint(BITMAP_SMOKE, o->Position, o->Position, o->HeadAngle, 2, o, 100.f);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelMayastonefire()
{
    {
        if (o->SubType == MODEL_MAYASTONE1)
            o->Scale = Scale * 0.8f;
        else if (o->SubType == MODEL_MAYASTONE2)
            o->Scale = Scale * 0.6f;
        else if (o->SubType == MODEL_MAYASTONE3)
            o->Scale = Scale * 0.5f;
        o->LifeTime = 40;
        Vector(0.f, 0.f, -60.f, o->Direction);
        Vector(0.f, 30.f, 0.f, o->HeadAngle);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelWoosistone()
{
    if (o->SubType == 1)
    {
        o->Direction[0] = 0;
        o->Direction[1] = 0;
        o->Direction[2] = 0;

        o->LifeTime = rand() % 16 + 20;
        o->Scale    = (float)(rand() % 13 + 3) * 0.04f;
        o->Gravity  = (float)(rand() % 3 + 3);

        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        Vector(0.f, (float)(rand() % 128 + 64) * 0.1f, 0.f, p1);
        VectorRotate(p1, Matrix, o->HeadAngle);
        o->HeadAngle[2] += (15.0f) * FPS_ANIMATION_FACTOR;
        return Outcome::Done;
    }
    else
    {
        AngleMatrix(o->Angle, Matrix);
        Vector(0.f, -60.f, 150.f, p1);
        VectorRotate(p1, Matrix, p2);
        VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR);
        o->Direction[1] = -40.f;
        o->Direction[2] = 10.f;
        o->LifeTime     = 20;
        o->Scale        = 1.0f;
        return Outcome::Done;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelCursedtempleStatuePart1()
{
    o->LifeTime     = 180 + (rand() % 40);
    o->Scale        = 0.1f + (rand() % 6) * 0.1f;
    o->Velocity     = 0.f;
    o->PKKey        = -1;
    o->Owner        = Owner;
    o->Gravity      = 2.5f;
    o->Direction[0] = (float)((-15 + (rand() % 30)));
    o->Direction[1] = (float)((-15 + (rand() % 30)));
    o->Direction[2] = 0;
    o->Angle[0]     = 0;  //( float)( rand() % 360);
    o->Angle[1]     = 0;  //( float)( rand() % 360);
    o->Angle[2]     = (float)(rand() % 360);
    o->Light[0] = o->Light[1] = o->Light[2] = 0.5 + (rand() % 6) * 0.1f;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelDungeonStone01()
{
    o->LifeTime = rand() % 16 + 24;
    o->Scale    = (float)(rand() % 8 + 6) * 0.1f;
    o->Gravity  = -(float)(rand() % 4);
    Vector((float)(rand() % 64 - 32), -(float)(rand() % 32 + 50), (float)(rand() % 128 + 200), p1);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(p1, Matrix, p2);
    VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelWarcraft()
{
    o->LifeTime = 50;
    o->Scale    = 0.7f;
    if (SubType == 0)
        o->BlendMesh = -3;
    else
        o->BlendMesh = -4;
    Vector(0.f, 0.f, 45.f, o->Angle);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelGate()
{
    Vector(0.f, (float)(rand() % 128 + 64) * 0.1f, 0.f, p1);
    o->Position[2] += (50.f) * FPS_ANIMATION_FACTOR;
    o->LifeTime = rand() % 16 + 32;
    o->Scale    = (float)(rand() % 4 + 8) * 0.1f;
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(p1, Matrix, o->Direction);
    o->Gravity = (float)(rand() % 5 + 2);
    if (o->Type == MODEL_GATE && o->SubType == 0)
    {
        o->SubType = 1;
        o->Gravity += ((float)(rand() % 5)) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 2)
    {
        o->Scale *= 0.6f;
    }

    o->Angle[0] = (float)(rand() % 360);
    o->Angle[1] = (float)(rand() % 360);
    o->Angle[2] = (float)(rand() % 360);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelStoneCoffin()
{
    Vector(0.f, (float)(rand() % 128 + 32) * 0.1f, 0.f, p1);
    o->Position[2] += (50.f) * FPS_ANIMATION_FACTOR;
    o->LifeTime = rand() % 16 + 32;
    o->Scale    = (float)(rand() % 4 + 8) * 0.1f;
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(p1, Matrix, o->Direction);
    o->Gravity = (float)(rand() % 5 + 2);
    if (o->Type == MODEL_STONE_COFFIN + 1 && o->SubType == 0)
    {
        o->SubType = 1;
        o->Gravity += ((float)(rand() % 5)) * FPS_ANIMATION_FACTOR;
    }

    o->Angle[0] = (float)(rand() % 360);
    o->Angle[1] = (float)(rand() % 360);
    o->Angle[2] = (float)(rand() % 360);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelGroundStone()
{
    {
        int TargetX = (int)(o->Position[0] / TERRAIN_SCALE);
        int TargetY = (int)(o->Position[1] / TERRAIN_SCALE);

        if (TargetX >= 0 && TargetX < TERRAIN_SIZE && TargetY >= 0 && TargetY < TERRAIN_SIZE)
        {
            WORD wall = TerrainWall[TERRAIN_INDEX(TargetX, TargetY)];

            if ((wall & TW_NOMOVE) != TW_NOMOVE && (wall & TW_NOGROUND) != TW_NOGROUND && (wall & TW_WATER) != TW_WATER)
            {
                o->LifeTime = 40;
                o->Scale    = 1.2f + rand() % 30 / 100.f;
                o->Velocity = 0.3f;
                o->Angle[2] = (float)(rand() % 360);
                SetAction(o, 0);
            }
            else
            {
                o->Live = false;
            }
        }
        else
        {
            o->Live = false;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelGroundStone2()
{
    {
        int TargetX = (int)(o->Position[0] / TERRAIN_SCALE);
        int TargetY = (int)(o->Position[1] / TERRAIN_SCALE);

        if (TargetX >= 0 && TargetX < TERRAIN_SIZE && TargetY >= 0 && TargetY < TERRAIN_SIZE)
        {
            WORD wall = TerrainWall[TERRAIN_INDEX(TargetX, TargetY)];

            if ((wall & TW_NOMOVE) != TW_NOMOVE && (wall & TW_NOGROUND) != TW_NOGROUND && (wall & TW_WATER) != TW_WATER)
            {
                o->LifeTime = 40;
                o->Scale    = 1.f + rand() % 30 / 100.f;
                o->Velocity = 0.3f;
                o->Angle[2] = (float)(rand() % 360);
                SetAction(o, 0);
            }
            else
            {
                o->Live = false;
            }
        }
        else
        {
            o->Live = false;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelFlyBigStone1()
{
    if (o->SubType <= 1)
    {
        o->LifeTime = 300;
        o->Velocity = rand() % 200 / 100.f + 28.f;
        o->Gravity  = 2.f;
        o->Scale    = 2.f;
        o->PKKey    = PKKey;
        o->Kind     = Skill;
        o->Skill    = SkillIndex;

        switch ((int)o->PKKey)
        {
            case 1:
                o->Velocity = 29.f;
                VectorCopy(Angle, o->m_vDeadPosition);
                break;

            default:
                o->m_vDeadPosition[0] = Hero->Object.Position[0] + (rand() % 16 - 8) * TERRAIN_SCALE;
                if (Render::Effects::VisualChance(5))
                    o->m_vDeadPosition[1] = 114 * TERRAIN_SCALE;
                else
                    o->m_vDeadPosition[1] = (rand() % 33 + 98) * TERRAIN_SCALE;
                o->m_vDeadPosition[2] = 100.f;
                break;
        }
        Vector(0.f, 0.f, 0.f, o->Angle);
        Vector(1.f, 1.f, 1.f, o->Light);
        VectorCopy(Position, o->StartPosition);

        VectorSubtract(o->m_vDeadPosition, o->StartPosition, o->Direction);
        VectorScale(o->Direction, 0.001f, o->Direction);
        o->Direction[2] = 5.f;
    }
    else if (o->SubType == 2)
    {
        o->LifeTime = 50;
        o->Scale    = rand() % 8 / 20.f + 0.7f;
        o->Gravity  = 10.f;
        o->Angle[0] = (float)(rand() % 360);

        Vector(0.f, 0.f, 0.f, o->Direction);
        Vector(0.f, 0.f, (float)(rand() % 360), o->HeadAngle);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelFlyBigStone2()
{
    if (o->SubType <= 1)
    {
        o->LifeTime = 300;
        o->Velocity = rand() % 200 / 100.f + 28.f;
        o->Gravity  = 2.f;
        o->Scale    = 2.f;
        o->PKKey    = PKKey;
        o->Kind     = Skill;
        o->Skill    = SkillIndex;

        switch ((int)o->PKKey)
        {
            case 1:
                o->Velocity = 29.f;
                VectorCopy(Angle, o->m_vDeadPosition);
                break;

            default:
                o->m_vDeadPosition[0] = Hero->Object.Position[0] + (rand() % 16 - 8) * TERRAIN_SCALE;
                o->m_vDeadPosition[1] = (rand() % 30 + 80) * TERRAIN_SCALE;
                o->m_vDeadPosition[2] = 100.f;
                break;
        }
        Vector(0.f, 0.f, 0.f, o->Angle);
        Vector(1.f, 1.f, 1.f, o->Light);
        VectorCopy(Position, o->StartPosition);

        VectorSubtract(o->m_vDeadPosition, o->StartPosition, o->Direction);
        VectorScale(o->Direction, 0.001f, o->Direction);
        o->Direction[2] = 5.f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelBigStonePart1()
{
    if (o->Type >= MODEL_WALL_PART1 && o->Type <= MODEL_WALL_PART2)
    {
        Vector(0.f, (float)(rand() % 256 + 128) * 0.1f, 0.f, p1);
        o->Scale   = (float)(rand() % 2 + 7) * 0.1f;
        o->Gravity = (float)(rand() % 5 + 6);
    }
    else if (o->Type == MODEL_GOLEM_STONE)
    {
        Vector(0.f, (float)(rand() % 128 + 32) * 0.1f, 0.f, p1);
        o->Scale   = (float)(rand() % 2 + 10) * 0.25f;
        o->Gravity = (float)(rand() % 5 + 2);
    }
    else if ((o->Type == MODEL_BIG_STONE_PART1 || o->Type == MODEL_BIG_STONE_PART2) && o->SubType == 2)
    {
        Vector(0.f, (float)(rand() % 128 + 32) * 0.1f, 0.f, p1);
        o->Scale   = 0.6F + (float)(rand() % 2 + 4) * 0.12f;
        o->Gravity = (float)(rand() % 5 + 2);
    }
    else if (o->Type == MODEL_BIG_STONE_PART2 && o->SubType == 3)
    {
        o->LifeTime     = rand() % 16 + 32;
        o->Scale        = 1.2f + (float)(rand() % 3 + 2) * 0.12f;
        o->Direction[2] = -(rand() % 5 + 20);
        o->Velocity     = 1.8f;
        return Outcome::Done;
    }
    else
    {
        Vector(0.f, (float)(rand() % 128 + 128) * 0.1f, 0.f, p1);
        o->Scale   = (float)(rand() % 7 + 10) * 0.1f;
        o->Gravity = (float)(rand() % 5 + 2);
    }
    o->LifeTime = rand() % 16 + 32;
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(p1, Matrix, o->Direction);

    o->Angle[0] = (float)(rand() % 360);
    o->Angle[1] = (float)(rand() % 360);
    o->Angle[2] = (float)(rand() % 360);

    o->Position[2] += (50.f) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelGatePart1()
{
    Vector(0.f, (float)(rand() % 128 + 64) * 0.1f, 0.f, p1);
    o->Position[2] += (50.f) * FPS_ANIMATION_FACTOR;
    o->LifeTime = rand() % 16 + 32;
    o->Scale    = (float)(rand() % 2 + 7) * 0.1f;
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(p1, Matrix, o->Direction);
    o->Gravity = (float)(rand() % 5 + 2);
    if (o->Type == MODEL_GATE_PART1 && o->SubType == 0)
    {
        o->SubType = 1;
        o->Gravity += ((float)(rand() % 5)) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 2)
    {
        o->Scale *= 0.6f;
    }

    o->Angle[0] = (float)(rand() % 360);
    o->Angle[1] = (float)(rand() % 360);
    o->Angle[2] = (float)(rand() % 360);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelTowerGatePlane()
{
    o->LifeTime       = 100;
    o->BlendMeshLight = 0.3f;
    VectorCopy(o->Position, o->StartPosition);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelStunStone()
{
    if (o->SubType == 0)
    {
        Vector(rand() % 256 / 64.f - 2.f, -(float)(rand() % 200 + 64) * 0.1f, 0.f, p1);

        o->LifeTime = 40;
        o->Scale    = 1.1f + rand() % 100 / 100.f;
        o->Gravity  = -(float)(rand() % 16 + 10);

        o->ExtState = 0;
        o->Position[2] += (600.f) * FPS_ANIMATION_FACTOR;

        AngleMatrix(Angle, Matrix);
        VectorRotate(p1, Matrix, o->StartPosition);

        Vector(1.f, 1.f, 1.f, o->Light);
        Vector(-20.f, 0.f, rand() % 360, o->Angle);
        Vector(0.f, 0.f, Angle[2], o->HeadAngle);
    }
    else if (o->SubType == 1)
    {
        o->LifeTime   = 22;
        o->HiddenMesh = -2;

        Vector(0.f, -25.f, 0.f, o->Direction);
        Vector(-1.f, -1.f, -1.f, o->Light);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkinShell()
{
    Vector(0.f, (float)(rand() % 128 + 32) * 0.1f, 0.f, p1);
    o->Position[2] += (50.f) * FPS_ANIMATION_FACTOR;
    o->LifeTime = rand() % 16 + 32;
    o->Scale    = (float)(rand() % 3 + 3) * 0.1f;
    o->Alpha    = 0.5f;
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(p1, Matrix, o->Direction);
    o->Gravity = (float)(rand() % 5 + 2);
    o->Gravity += ((float)(rand() % 5)) * FPS_ANIMATION_FACTOR;

    o->Angle[0] = (float)(rand() % 360);
    o->Angle[1] = (float)(rand() % 360);
    o->Angle[2] = (float)(rand() % 360);

    if (o->SubType == 0)
    {
        Vector(0.5f, 0.5f, 0.5f, o->Light);
    }
    else if (o->SubType == 1)
    {
        Vector(0.1f, 0.6f, 1.f, o->Light);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelFallStoneEffect()
{
    {
        if (o->SubType == 0 || o->SubType == 1)
        {
            o->LifeTime = rand() % 5 + 100;

            if (o->SubType == 0)
                o->Scale = (float)(rand() % 20 + 5) * 0.005f + o->Scale * 0.05f;
            else
                o->Scale = (float)(rand() % 10 + 5) * 0.02f + o->Scale * 0.05f;

            o->Angle[0] = (float)(rand() % 360);
            o->Angle[1] = (float)(rand() % 360);
            o->Angle[2] = (float)(rand() % 360);

            o->Position[0] += ((float)(rand() % 100 - 50)) * FPS_ANIMATION_FACTOR;
            o->Position[1] += ((float)(rand() % 100 - 50)) * FPS_ANIMATION_FACTOR;

            o->Gravity = (float)(rand() % 10 + 10) * 0.5f;
        }
        else if (o->SubType == 2)
        {
            o->LifeTime = 100;
            o->Scale    = o->Scale + (float)(rand() % 20 + 5) * 0.05f;

            o->Angle[0] = (float)(rand() % 360);
            o->Angle[1] = (float)(rand() % 360);
            o->Angle[2] = (float)(rand() % 360);

            o->Gravity = (float)(rand() % 20 + 40) * 0.5f + o->Scale * 2.f;
        }
        else if (o->SubType == 3)
        {
            o->LifeTime = rand() % 5 + 15;
            o->Scale    = Scale;
            o->Gravity  = (float)(rand() % 3 + 3);

            o->Angle[2] = (float)(rand() % 360);
            AngleMatrix(o->Angle, Matrix);
            Vector(0.f, (float)(rand() % 60 + 30) * 0.1f, 0.f, p1);
            VectorRotate(p1, Matrix, o->HeadAngle);
            o->HeadAngle[2] += (25.0f) * FPS_ANIMATION_FACTOR;

            Vector(0, 0, 0, o->Direction);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelKnightPlancrackA()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 25;
        o->Alpha    = 1.f;
        o->Angle[2] = rand() % 360;
        o->Scale    = Scale + rand() % 10 * 0.05f;
        o->Position[2] += (10.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 20;
        o->Alpha    = 1.f;
        o->Angle[2] = rand() % 360;
        o->Scale    = Scale + rand() % 10 * 0.05f;
        o->Position[2] += (10.f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelKnightPlancrackB()
{
    {
        o->LifeTime = 25;
        o->Alpha    = 1.f;
        o->Position[2] += (15.f) * FPS_ANIMATION_FACTOR;
        o->Angle[2] += (90.f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelDoorCrushEffectPiece01()
{
    {
        o->LifeTime = 30 + (rand() % 30);
        o->Velocity = 0.f;
        o->PKKey    = -1;
        o->Owner    = Owner;
        o->Gravity  = 2.3f;

        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        Vector(0.f, (float)(rand() % 64 + 48) * 0.1f, 0.f, p1);
        VectorRotate(p1, Matrix, o->HeadAngle);
        o->HeadAngle[2] = 15;

        o->SubType = rand() % 2;

        o->Light[0] = o->Light[1] = o->Light[2] = 0.5 + (rand() % 6) * 0.1f;
        o->Direction[0]                         = 0;
        o->Direction[1]                         = 0;
        o->Direction[2]                         = 0;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelStatueCrushEffectPiece04()
{
    {
        o->LifeTime = 100;
        o->Scale    = Scale;

        o->PKKey = -1;
        o->Owner = Owner;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelDoorCrushEffect()
{
    {
        switch (o->SubType)

        {
            case 0: {
                vec3_t vPos;
                for (int i = 0; i < 9; i++)
                {
                    Vector(o->Position[0] + (rand() % 200 - 100), o->Position[1] + (rand() % 200 - 100),
                           o->Position[2] + (rand() % 200 - 100), vPos);
                    CreateEffect(MODEL_DOOR_CRUSH_EFFECT_PIECE01 + i, vPos, o->Angle, o->Light, 0, o->Owner, 0, 0);
                }
            }
            break;
            case 1: {
                vec3_t vPos;
                for (int i = 0; i < 9; i++)
                {
                    Vector(o->Position[0] + (rand() % 200 - 100), o->Position[1] + (rand() % 200 - 100),
                           o->Position[2] + (rand() % 200 - 100), vPos);
                    CreateEffect(MODEL_DOOR_CRUSH_EFFECT_PIECE11 + (i % 3), vPos, o->Angle, o->Light, 0, o->Owner, 0,
                                 0);
                }
            }
            break;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelStatueCrushEffect()
{
    {
        for (int i = 0; i < 6; i++)
        {
            CreateEffect(MODEL_STATUE_CRUSH_EFFECT_PIECE01 + (i % 3), o->Position, o->Angle, o->Light, 0, o->Owner, 0,
                         0);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelVolcanoStone()
{
    {
        o->Scale = Scale + (float)(rand() % 20 + 5) * 0.06f;
        VectorCopy(Light, o->Light);
        VectorCopy(Position, o->Position);
        Vector(0.0f, 0.0f, 0.0f, o->Direction);
        o->LifeTime = rand() % 10 + 30;
        o->Gravity  = (float)(rand() % 2 + 2);
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        Vector(0.f, (float)(rand() % 128 + 64) * 0.1f, 0.f, p1);
        VectorRotate(p1, Matrix, o->HeadAngle);
        o->HeadAngle[2] += (25.0f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}
}
