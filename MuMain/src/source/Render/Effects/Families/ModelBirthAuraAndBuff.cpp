// 职责：处理该视觉族的出生或固定步动作。
// 入口：AuraAndBuff。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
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
Outcome ModelBirth::OnModelSwellOfMagicpower()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 45;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSwellOfMagicpowerBuffEff()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 999;
            o->Timer    = WorldTime;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapMagic()
{
    o->LifeTime = 20;
    o->Scale    = 0.5f;
    if (o->SubType == 0)
    {
        o->LifeTime = 15;
    }
    else if (o->SubType == 8)
    {
        o->LifeTime = 30;
        o->Scale    = 1.f;
    }
    else if (o->SubType == 9)
    {
        o->LifeTime = 40;
        o->Scale    = 2.4f;
        Vector(0, 0, 0, o->HeadAngle);
    }
    else if (o->SubType == 10)
    {
        o->LifeTime = 44;
        o->Scale    = 12.f;
        o->Alpha    = 0.0f;
    }
    else if (o->SubType == 11)
    {
        o->LifeTime = 24;
        o->Scale    = 0.8f;
        Vector(0, 0, 0, o->HeadAngle);
    }
    else if (o->SubType == 12)
    {
        o->LifeTime = 20;
        o->Scale    = Scale * 0.1f;
    }
    else if (o->SubType == 13 || o->SubType == 14)
    {
        o->LifeTime = 30;
        o->Scale    = 1.0f;
        VectorCopy(Light, o->Light);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapMagic1()
{
    o->LifeTime = 20;
    if (o->SubType == 4 || o->SubType == 10)
    {
        o->LifeTime = 40;
        o->Scale    = ((rand() % 50) + 50) / 100.f * 4.f;
    }
    else if (o->SubType == 6)
    {
        o->LifeTime = 60;
        o->Scale    = ((rand() % 50) + 50) / 100.f * 4.f;
        VectorCopy(Position, o->StartPosition);
    }
    else if (o->SubType == 7)
    {
        o->LifeTime = 40;
        o->Angle[2] = rand() % 360;
    }
    else if (o->SubType == 8)
    {
        o->LifeTime = 20;
    }
    else if (o->SubType == 9)
    {
        o->LifeTime = 10;
        o->Scale    = 0.1f;
    }
    else if (o->SubType == 11)
    {
        o->LifeTime = 20;
    }
    else if (o->SubType == 12)
    {
        o->LifeTime = 20;
    }
    else if (o->SubType == 13)
    {
        o->LifeTime = 40;
        o->Scale    = Scale;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapOurInfluenceGround()
{
    if (o->SubType == 0)
    {
        o->LifeTime    = 50;
        o->Scale       = 0.6f;
        o->Alpha       = 1.0f;
        o->AlphaTarget = 0.75f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapMagicZin()
{
    switch (o->SubType)
    {
        case 0:
            o->LifeTime = 50;
            break;
        case 1:
            o->LifeTime = 40;
            o->Alpha    = 0.f;
            break;
        case 2:
            o->LifeTime = 30;
            break;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapOrora()
{
    switch (o->SubType)
    {
        case 0:
        case 1:
            o->LifeTime = 100;
            break;
        case 2:
        case 3:
            o->LifeTime = 25;
            break;
    }
    CreateParticle(o->Type, o->Position, o->Angle, o->Light, o->SubType, 1.0f, o->Owner);
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapGathering()
{
    o->LifeTime = 10;

    switch (o->SubType)
    {
        case 0:
            Vector(0.f, -100.f, 0.f, p1);
            AngleMatrix(o->Angle, Matrix);
            VectorRotate(p1, Matrix, p2);
            VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR);

            o->Position[2] += (150.f) * FPS_ANIMATION_FACTOR;
            break;
        case 1:
        case 2:
            VectorCopy(Position, o->StartPosition);
            o->LifeTime = 20;
            break;
        case 3:
            o->LifeTime = 10;
            Vector(-10.f, 10.f, 0.f, p1);
            AngleMatrix(o->Angle, Matrix);
            VectorRotate(p1, Matrix, p2);
            VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR);
            break;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelMagicCircle1()
{
    o->LifeTime  = 30;
    o->Scale     = 0.7f;
    o->BlendMesh = -2;
    if (o->SubType == 2)
    {
        o->LifeTime = 15;
        o->Velocity = 0.3f;
        o->Scale    = 0.7f;
    }
    else if (o->SubType == 1)
    {
        o->LifeTime   = 20;
        o->Velocity   = 0.1f;
        o->HiddenMesh = 0;
    }
    else
    {
        o->Velocity = 0.1f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelChangeUpEff()
{
    o->BlendMesh   = -2;
    o->LifeTime    = 100;
    o->Scale       = 0.7f;
    o->Position[0] = Position[0];
    o->Position[1] = Position[1];
    o->Position[2] = Position[2] + 22.f;
    Vector(0.f, 0.f, 0.f, o->Direction);
    if (o->SubType == 1)
    {
        o->Scale          = 0.4f;
        o->LifeTime       = 10;
        o->BlendMeshLight = 0.7f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelChangeUpNasa()
{
    o->BlendMesh = -2;
    o->LifeTime  = 100;
    o->Scale     = 0.9f;
    if (o->SubType >= 1 && o->SubType <= 3)
        o->LifeTime = 80;

    o->Position[0] = Position[0];
    o->Position[1] = Position[1];
    o->Position[2] = Position[2] + 12.f;
    Vector(0.f, 0.f, 0.f, o->Direction);

    return Outcome::Done;
}

Outcome ModelBirth::OnModelChangeUpCylinder()
{
    o->BlendMesh = -2;
    o->LifeTime  = 100;
    o->Scale     = 0.9f;
    Vector(0.f, 0.f, 1.f, o->Direction);
    if (o->SubType == 1)
    {
        //o->Light
        Vector(0.f, 0.f, 0.f, o->Light);
        o->BlendMesh = -2;
        o->LifeTime  = 10;
        o->Scale     = 0.1f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelMagic2()
{
    o->BlendMesh = 0;
    o->LifeTime  = 20;
    Vector(0.f, -60.f, 0.f, o->Direction);
    if (o->SubType == 2)
    {
        o->Weapon = CharacterMachine->PacketSerial++;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelCircle()
{
    o->LifeTime  = 45;
    o->BlendMesh = 0;
    if (o->SubType == 0)
    {
        if (o->Owner == &Hero->Object)
        {
            o->Weapon = CharacterMachine->PacketSerial++;
            AttackCharacterRange(o->Skill, o->Position, 300.f, o->Weapon, o->PKKey);
        }
    }
    else if (o->SubType == 1 || o->SubType == 4)
    {
        o->LifeTime   = 45;
        o->Scale      = 1.f;
        o->HiddenMesh = -2;
    }
    else if (o->SubType == 2)
    {
        o->LifeTime = 250;
        o->Scale    = 1.f;
    }
    else if (o->SubType == 3)
    {
        o->LifeTime = 30;
        o->Scale    = 1.f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelCircleLight()
{
    o->LifeTime  = 40;
    o->BlendMesh = 0;

    if (SubType == 1)
        o->RenderType = RENDER_DARK;
    else if (o->SubType == 2)
    {
        o->LifeTime = 40;
        o->Scale    = 1.f;
    }
    else if (o->SubType == 3)
    {
        o->LifeTime = 250;
        o->Scale    = 1.f;
    }
    else if (o->SubType == 4)
    {
        o->LifeTime = 20;
        o->Scale    = 1.f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelShine()
{
    if (o->SubType == 0)
    {
        vec3_t Pos;
        o->LifeTime = 50;
        for (int j = 0; j < 10; ++j)
        {
            Pos[0] = o->Position[0] + (j - 5) * 12.f - 30.f;
            Pos[1] = o->Position[1] + (j - 5) * 12.f + 30.f;
            Pos[2] = o->Position[2] - 300.f;

            CreateJoint(BITMAP_FLARE, Pos, o->Position, o->Angle, 16, o->Owner, 120.f);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelAurora()
{
    o->LifeTime       = 100;
    o->Scale          = PKKey / 100.f;
    o->BlendMesh      = 0;
    o->BlendMeshLight = 0.f;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelManaRune()
{
    if (o->SubType == 0)
    {
        o->LifeTime   = 50;
        o->Scale      = 0.f;
        o->Gravity    = 0.1f;
        o->Alpha      = 0.3f;
        o->HiddenMesh = 0;

        o->Position[2] += 300.f;

        Vector(0.f, 0.f, 45.f, o->Angle);
    }
    else if (o->SubType == 1)
    {
        o->LifeTime       = 10;
        o->Scale          = 1.1f;
        o->Gravity        = 0.1f;
        o->HiddenMesh     = -1;
        o->BlendMesh      = -2;
        o->BlendMeshLight = 0.4f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelProtectguild()
{
    {
        o->Alpha    = 0;
        o->Angle[2] = +45.0f;

        BMD*   b = &Models[o->Owner->Type];
        vec3_t tempPosition, p;
        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(o->Owner->BoneTransform[20], p, tempPosition, true);
        o->Position[0] = tempPosition[0];
        o->Position[1] = tempPosition[1];
        o->Position[2] = o->Owner->Position[2] + tempPosition[2] - o->Owner->Position[2] + 60;

        o->LifeTime = 130;
        o->Scale    = 3.2f;
        Vector(1.0f, 1.0f, 1.0f, o->Light);
        VectorCopy(o->Position, o->StartPosition);
        for (int i = 0; i < 10; ++i)
        {
            float fAngle = rand() % 360;
            Vector(o->Position[0] + (rand() % 20 + 15) * sinf(fAngle),
                   o->Position[1] + (rand() % 20 + 15) * cosf(fAngle), o->Position[2] /*- 25 + rand()%50*/, p);
            CreateParticle(BITMAP_SPARK + 1, p, o->Angle, o->Light, 4, 0.6f, o);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelMoveTargetpositionEffect()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime  = 30;
            o->BlendMesh = 0;

            vec3_t vLight, vPos;
            Vector(1.0f, 0.7f, 0.3f, vLight);
            VectorCopy(o->Position, vPos);
            vPos[2] += 85.f;

            DeleteEffect(BITMAP_MAGIC, NULL, 11);
            DeleteEffect(BITMAP_TARGET_POSITION_EFFECT2, NULL, 0);
            DeleteEffect(BITMAP_TARGET_POSITION_EFFECT1, NULL, 0);
            DeleteJoint(MODEL_SPEARSKILL, NULL, 16);

            CreateEffect(BITMAP_MAGIC, o->Position, o->Angle, vLight, 11);
            CreateEffect(BITMAP_TARGET_POSITION_EFFECT2, o->Position, o->Angle, vLight, 0);
            CreateJoint(MODEL_SPEARSKILL, vPos, vPos, Angle, 16, o, 5.0f);
            CreateJoint(MODEL_SPEARSKILL, vPos, vPos, Angle, 16, o, 5.0f);
            CreateJoint(MODEL_SPEARSKILL, vPos, vPos, Angle, 16, o, 5.0f);
            CreateJoint(MODEL_SPEARSKILL, vPos, vPos, Angle, 16, o, 5.0f);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapTargetPositionEffect1()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 20;
            o->Scale    = 1.2f;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapTargetPositionEffect2()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 30;
            o->Scale    = 1.8f;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelStarShine()
{
    {
        switch (o->SubType)
        {
            case 0: {
                o->LifeTime = 30;
                o->Alpha    = 0.2f;
                o->Angle[0] = (float)(rand() % 360);
            }
            break;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelEffectSdAura()
{
    {
        o->LifeTime = 1000;
        o->Scale    = 1.0f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapLightRed()
{
    {
        o->LifeTime = 9999;
        o->Velocity = 0.0f;
        o->Scale    = 1.5f;
        Vector(1.0f, 1.0f, 1.0f, o->Light);
        VectorCopy(Position, o->Position);
        if (o->SubType == 1)
        {
            o->LifeTime = 50;
        }
        else if (o->SubType == 3 || o->SubType == 4)
        {
            o->Scale    = Scale;
            o->LifeTime = 100;
            if (o->SubType == 4)
            {
                o->LifeTime = 50;
            }
            vec3_t Light;
            float  Luminosity = (float)(rand() % 5) * 0.01f;
            Vector(Luminosity + 1.0f, Luminosity + 0.2f, Luminosity + 0.2f, Light);
            int range = 2;
            if (o->SubType == 4)
            {
                range = 4;
            }
            AddTerrainLight(o->Position[0], o->Position[1], Light, range, PrimaryTerrainLight);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelTargetmonEffect()
{
    {
        o->Scale = Scale;
        VectorCopy(Light, o->Light);
        o->LifeTime = 100;
    }
    return Outcome::Done;
}
}
