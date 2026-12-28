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
static void React_Bladeskillwhensubtypeis1EachIBefore3(auto& Light, auto& o, auto& p)
{
    VectorCopy(o->Position, p);
    Vector(0.2f, 0.3f, 1.f, Light);

    p[1] += rand() % 200 - 100;
    p[2] += rand() % 200 - 100;
    CreateSprite(BITMAP_SHINY + 1, p, (float)(rand() % 8 + 8) * 0.2f, Light, o->Owner, (float)(rand() % 360));
    Vector(1.f, 1.f, 1.f, Light);
    CreateSprite(BITMAP_SHINY + 1, p, (float)(rand() % 8 + 8) * 0.07f, Light, o->Owner, (float)(rand() % 360));
    VectorCopy(o->Owner->Position, p);
    p[2] += ((rand() % 80 - 40) + 200);
    CreateJointFpsChecked(BITMAP_SPARK + 1, p, p, o->Owner->Angle, 1, o->Owner, 18.7f);
}

static std::optional<bool> React_Bladeskillwhensubtypeis1WhenLifeTimeAtLeast3AndIntLifeTi(auto& Angle, auto& Light,
                                                                                          auto& o, auto& p, auto& to)
{
    if (o->Owner == nullptr)
    {
        o->LifeTime = 0;
        o->Live     = false;
        return true;
    }
    const int pkIndex = static_cast<int>(o->PKKey);
    if (pkIndex < 0 || pkIndex >= MAX_CHARACTERS_CLIENT)
    {
        return true;
    }
    VectorCopy(o->Owner->Angle, Angle);
    int        Ran = -1;
    CHARACTER* c   = &CharactersClient[pkIndex];

    Ran = rand() % 6;
    if (o->m_sTargetIndex > -1)
    {
        while (true)
        {
            Ran = rand() % 6;
            if (Ran != o->m_sTargetIndex)
            {
                break;
            }
        }
    }
    o->m_sTargetIndex = Ran;

    switch (Ran)
    {
        case 0:
            o->Owner->Angle[2] = Angle[2] + 7.f;
            break;
        case 1:
            o->Owner->Angle[2] = Angle[2] + 21.f;
            break;
        case 2:
            o->Owner->Angle[2] = Angle[2] + 35.f;
            break;
        case 3:
            o->Owner->Angle[2] = Angle[2] - 7.f;
            break;
        case 4:
            o->Owner->Angle[2] = Angle[2] - 21.f;
            break;
        case 5:
            o->Owner->Angle[2] = Angle[2] - 35.f;
            break;
    }

    if (Ran < 0)
        Ran = Ran;
    for (int i = 0; i < 3; i++)
    {
        React_Bladeskillwhensubtypeis1EachIBefore3(Light, o, p);
    }
    CreateArrow(c, o->Owner, to, FindHotKey((o->Skill)), 1, 0);
    o->Owner->Angle[2] = Angle[2];

    return {};
}

static std::optional<bool> React_BladeSkillWhenSubTypeIs1(auto& o)
{
    o->BlendMesh      = -2;
    o->BlendMeshLight = (float)o->LifeTime / 14.f;
    o->Alpha          = o->BlendMeshLight;

    vec3_t p, Angle, Light;

    OBJECT* to = NULL;

    if (o->LifeTime >= 3 && (int)o->LifeTime % 2 == 0)
    {
        if (const auto result = React_Bladeskillwhensubtypeis1WhenLifeTimeAtLeast3AndIntLifeTi(Angle, Light, o, p, to))
            return result;
    }

    return {};
}

bool Move_MODEL_BLADE_SKILL(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        if (o->SubType == 0)
        {
            o->Scale -= (0.1f) * FPS_ANIMATION_FACTOR;
            if (o->Scale < 0.8f)
                o->Scale = 0.8f;
        }
        else if (o->SubType == 1)
        {
            if (const auto result = React_BladeSkillWhenSubTypeIs1(o))
                return *result;
        }
    }
    return true;
}

// MODEL_KENTAUROS_ARROW

static void React_SkillFuryStrikeOtherwiseIntLifeTimeIs10(auto& Angle, auto& Matrix, auto& Position, auto& o, auto& p)
{
    auto  count    = (float)o->LifeTime;
    float addAngle = 15.f;
    if (o->LifeTime > 9 && o->LifeTime < 16)
    {
        count    = 12.5;
        addAngle = 18.f;
        if ((int)o->LifeTime == 15)
            o->Gravity = -o->Gravity;
    }

    if (o->Kind == 0)
    {
        if ((int)o->LifeTime == 13 && o->Owner != nullptr)
        {
            vec3_t pos;
            Vector(0.f, 0.f, 0.f, Angle);
            Vector(-25.f, -40.f, 0.f, p);
            AngleMatrix(o->Owner->Angle, Matrix);
            VectorRotate(p, Matrix, Position);
            VectorAdd(Position, o->Position, pos);

            vec3_t position;
            //                            pos[2] -= 50.f;
            for (int i = 0; i < 4; ++i)
            {
                position[0] = pos[0];
                position[1] = pos[1];
                position[2] = pos[2] - (i * 50);
                CreateEffectFpsChecked(MODEL_TAIL, position, Angle, o->Light);
            }
            pos[0] += rand() % 30 + 20;
            pos[2] += rand() % 500 - 250;

            for (int i = 0; i < 4; ++i)
            {
                position[0] = pos[0];
                position[1] = pos[1];
                position[2] = pos[2] - (i * 30);
                CreateEffectFpsChecked(MODEL_TAIL, position, Angle, o->Light);
            }
            PlayBuffer(SOUND_FURY_STRIKE2);
        }
    }

    float angle = (20 - count) * addAngle;

    o->Angle[0] += (80) * FPS_ANIMATION_FACTOR;
    o->Direction[1] = sinf((float)((angle * Q_PI) / 180.f)) * 260;
    VectorCopy(o->StartPosition, o->Position);
    if (count < 12.5 || count > 12.5)
    {
        o->Gravity += (8.f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->Gravity -= (8.f) * FPS_ANIMATION_FACTOR;
    }

    AngleMatrix(o->HeadAngle, Matrix);
    VectorRotate(o->Direction, Matrix, Position);
    VectorAdd(Position, o->StartPosition, o->Position);

    o->Position[2] += o->Gravity;
    o->Position[2] += 200;
}

static void React_SkillFuryStrikeWhenKindIs0OrKindIs2(auto& o)
{
    int PositionX = (int)(o->StartPosition[0] / TERRAIN_SCALE);
    int PositionY = (int)(o->StartPosition[1] / TERRAIN_SCALE);
    AddWaterWave(PositionX, PositionY, 2, -1000);
}

static void React_SkillFuryStrikeWhenRenderEffectsVisualChance1(auto& Angle, auto& Light, auto& Position, auto& o)
{
    Vector((float)(rand() % 60 - 60.f), 0.f, (float)(rand() % 30 + 90), Angle);
    VectorAdd(Angle, o->Angle, Angle);
    VectorCopy(o->StartPosition, Position);
    Position[0] += rand() % 20 - 10;
    Position[1] += rand() % 20 - 10;
    CreateJointFpsChecked(BITMAP_JOINT_SPARK, Position, Position, Angle);
    if (Render::Effects::VisualChance(8))
        CreateParticleFpsChecked(BITMAP_SPARK, Position, Angle, Light);
}

static void React_SkillFuryStrikeWhenWallTWNOMOVENotTWNOMOVEOrWal(auto& Angle, auto& Pos, auto& i, auto& o)
{
    if (gMapManager.InHellas() == true)
        Pos[i][2] = RequestTerrainHeight(Pos[i][0], Pos[i][1]) + 100.f;
    else
        Pos[i][2] = RequestTerrainHeight(Pos[i][0], Pos[i][1]) + 3;
    Angle[2] += 270.f;

    CreateEffectFpsChecked(MODEL_SKILL_FURY_STRIKE + 7, Pos[i], Angle, o->Light, 0, o->Owner, 100);
    CreateEffectFpsChecked(MODEL_SKILL_FURY_STRIKE + 8, Pos[i], Angle, o->Light, 0, o->Owner, 100);
}

static void React_SkillFuryStrikeWhenOwnerAfterTypeNotMODELWEREWO(auto& Angle, auto& o, auto& scale)
{
    CreateEffectFpsChecked(MODEL_SKILL_FURY_STRIKE + 3, o->StartPosition, Angle, o->Light, 0, o, scale);
    CreateEffectFpsChecked(MODEL_SKILL_FURY_STRIKE + 1, o->StartPosition, Angle, o->Light, 0, o, scale);
    CreateEffectFpsChecked(MODEL_SKILL_FURY_STRIKE + 2, o->StartPosition, Angle, o->Light, 0, o, scale);
}

static void React_SkillFuryStrikeWhenWallTWNOMOVENotTWNOMOVEAndWa(auto& AddHeight, auto& Angle, auto& Position, auto& o,
                                                                  auto& scale)
{
    if (gMapManager.InHellas() == true)
    {
        AddHeight = 100.f;
    }
    Position[2] = RequestTerrainHeight(Position[0], Position[1]) + AddHeight;

    CreateEffectFpsChecked(MODEL_SKILL_FURY_STRIKE + 4, Position, Angle, o->Light, 0, o->Owner, scale);
    CreateEffectFpsChecked(MODEL_SKILL_FURY_STRIKE + 5, Position, Angle, o->Light, 0, o->Owner, scale);
}

static void React_SkillFuryStrikeWhenKindNot3AndOwnerNotNullptr(auto& Matrix, auto& Position, auto& o, auto& p)
{
    Vector(-25.f, -80.f, 0.f, p);
    AngleMatrix(o->Owner->Angle, Matrix);
    VectorRotate(p, Matrix, Position);
    VectorAdd(Position, o->Position, o->StartPosition);
}

static void React_SkillFuryStrikeEachJBefore5(auto& Pos, auto& ang, auto& j, auto& o)
{
    VectorCopy(o->StartPosition, Pos[j]);
    ang[j] = 0.f;
}

static void React_SkillFuryStrikeWhenGMapManagerInHellasIsTrue(auto& AddHeight, auto& o)
{
    if (o->Kind == 0 || o->Kind == 2)
    {
        React_SkillFuryStrikeWhenKindIs0OrKindIs2(o);
    }
    else
    {
        AddHeight = 100.f;
    }
}

static void React_SkillFuryStrikeWhenKindIs0(auto& Angle, auto& Light, auto& Position, auto& o)
{
    for (int j = 0; j < 8; j++)
    {
        if (Render::Effects::VisualChance(1))
        {
            React_SkillFuryStrikeWhenRenderEffectsVisualChance1(Angle, Light, Position, o);
        }
    }
}

static void React_SkillFuryStrikeWhenOwnerNotNULL(auto& Angle, auto& o, auto& scale)
{
    if (o->Owner->Type != MODEL_WEREWOLF_HERO)
    {
        React_SkillFuryStrikeWhenOwnerAfterTypeNotMODELWEREWO(Angle, o, scale);
    }
}

static void EmitFuryImpactRing(auto& o, auto& AddHeight, auto& Angle, auto& Matrix, auto& p, auto& Position,
                               auto& scale, auto& TargetX, auto& TargetY)
{
    for (int i = 0; i < 5; ++i)
    {
        Vector(0.f, (float)(rand() % 150 + 100), 0.f, p);
        Vector(0.f, 0.f, (float)(o->SubType + (i * 72.f)), Angle);
        AngleMatrix(Angle, Matrix);
        VectorRotate(p, Matrix, Position);
        VectorAdd(Position, o->StartPosition, Position);

        Position[2] += 3;
        scale = rand() % 50 + 40;

        Vector(0.f, 0.f, 45 + (float)(rand() % 30 - 15), Angle);

        TargetX = (int)(Position[0] / TERRAIN_SCALE);
        TargetY = (int)(Position[1] / TERRAIN_SCALE);
        if (TargetX < 0 || TargetX >= TERRAIN_SIZE || TargetY < 0 || TargetY >= TERRAIN_SIZE)
        {
            continue;
        }

        WORD wall = TerrainWall[TERRAIN_INDEX(TargetX, TargetY)];

        if ((wall & TW_NOMOVE) != TW_NOMOVE && (wall & TW_NOGROUND) != TW_NOGROUND && (wall & TW_WATER) != TW_WATER)
        {
            React_SkillFuryStrikeWhenWallTWNOMOVENotTWNOMOVEAndWa(AddHeight, Angle, Position, o, scale);
        }
    }
}

static void AdvanceFuryDebris(auto& o, auto& Pos, auto& ang, auto& p, auto& Angle, auto& Matrix, auto& Position,
                              auto& TargetX, auto& TargetY)
{
    for (int j = 0; j < 5; ++j)
    {
        React_SkillFuryStrikeEachJBefore5(Pos, ang, j, o);
    }

    int count = 0;
    int random;

    for (int j = 0; j < 4; ++j)
    {
        Vector(0.f, rand() % 15 + 85.f, 0.f, p);

        if (j >= 3)
            count = rand();

        for (int i = 0; i < 5; ++i)
        {
            if ((count % 2) == 0)
                random = rand() % 30 + 50;
            else
                random = -(rand() % 30 + 50);

            ang[i] += random;
            Angle[2] = ang[i] + (i * (rand() % 10 + 62));

            AngleMatrix(Angle, Matrix);
            VectorRotate(p, Matrix, Position);
            VectorAdd(Position, Pos[i], Pos[i]);

            TargetX = (int)(Pos[i][0] / TERRAIN_SCALE);
            TargetY = (int)(Pos[i][1] / TERRAIN_SCALE);
            if (TargetX < 0 || TargetX >= TERRAIN_SIZE || TargetY < 0 || TargetY >= TERRAIN_SIZE)
            {
                continue;
            }

            WORD wall = TerrainWall[TERRAIN_INDEX(TargetX, TargetY)];

            if ((wall & TW_NOMOVE) != TW_NOMOVE || (wall & TW_NOGROUND) != TW_NOGROUND || (wall & TW_WATER) != TW_WATER)
            {
                React_SkillFuryStrikeWhenWallTWNOMOVENotTWNOMOVEOrWal(Angle, Pos, i, o);
            }
        }

        count++;
    }
    o->LifeTime = 0;
}

bool Move_MODEL_SKILL_FURY_STRIKE(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        vec3_t p, Position, Pos[5];
        vec3_t Angle;
        short  scale = 150;
        float  Matrix[3][4], ang[5];
        int    TargetX, TargetY;

        Vector(0.f, 0.f, 0.f, Angle);
        Vector(0.f, 0.f, 0.f, p);

        if ((int)o->LifeTime == 11)
        {
            vec3_t light;
            Vector(1.f, 1.f, 1.f, light);
            Vector(0.f, 0.f, 0.f, Angle);

            if (o->Kind != 3 && o->Owner != nullptr)
            {
                React_SkillFuryStrikeWhenKindNot3AndOwnerNotNullptr(Matrix, Position, o, p);
            }

            float AddHeight = 25.f;

            if (gMapManager.InHellas() == true)
            {
                React_SkillFuryStrikeWhenGMapManagerInHellasIsTrue(AddHeight, o);
            }

            o->StartPosition[2] = RequestTerrainHeight(o->StartPosition[0], o->StartPosition[1]) + AddHeight;
            AddHeight           = 3.f;

            CreateParticleFpsChecked(BITMAP_EXPLOTION, o->StartPosition, Angle, light, 0, 0.5f);

            if (o->Kind == 0)
            {
                React_SkillFuryStrikeWhenKindIs0(Angle, Light, Position, o);
            }
            Vector(0.f, 0.f, 0.f, Angle);

            if (o->Kind == 0)
                CreateEffectFpsChecked(MODEL_WAVE, o->StartPosition, Angle, o->Light);

            o->StartPosition[2] -= 27;  //* FPS_ANIMATION_FACTOR;

            if (o->Owner != NULL)
            {
                React_SkillFuryStrikeWhenOwnerNotNULL(Angle, o, scale);
            }

            EmitFuryImpactRing(o, AddHeight, Angle, Matrix, p, Position, scale, TargetX, TargetY);
        }
        else if ((int)o->LifeTime == 10)
        {
            AdvanceFuryDebris(o, Pos, ang, p, Angle, Matrix, Position, TargetX, TargetY);
            PlayBuffer(SOUND_FURY_STRIKE3);
        }
        else
        {
            React_SkillFuryStrikeOtherwiseIntLifeTimeIs10(Angle, Matrix, Position, o, p);
        }
    }
    return true;
}

// MODEL_BALGAS_SKILL

bool Move_MODEL_BALGAS_SKILL(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    o->BlendMeshLight = o->LifeTime * 0.1f;
    //        o->BlendMeshTexCoordU = -(float)o->LifeTime*0.2f;
    Vector(Luminosity * 0.3f, Luminosity * 0.6f, Luminosity, Light);
    {
        BMD* b           = &Models[o->Type];
        b->CurrentAction = o->CurrentAction;
        b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, o->Velocity * 2.0f, o->Position,
                         o->Angle);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
    }
    return true;
}

// MODEL_CHANGE_UP_EFF

bool Move_MODEL_DARK_ELF_SKILL(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Position;
    float  Matrix[3][4];
    {
        vec3_t Go;
        if (o->Scale < 0.8f)
            o->Scale += (0.2f) * FPS_ANIMATION_FACTOR;
        else
            o->Scale -= (0.4f) * FPS_ANIMATION_FACTOR;
        o->BlendMeshLight     = o->LifeTime * 0.1f;
        o->BlendMeshTexCoordU = -(float)o->LifeTime * 0.2f;
        Vector(0.0f, -500.f, 0.0f, Go);
        vec3_t Angle;
        VectorCopy(o->Angle, Angle);
        Angle[2] += 7;

        AngleMatrix(Angle, Matrix);
        VectorRotate(Go, Matrix, Position);
        VectorAdd(Position, o->Position, Position);

        for (int j = 0; j < 6; j++)
        {
            if (Render::Effects::VisualChance(1))
                CreateParticleFpsChecked(BITMAP_SMOKE, Position, Angle, o->Light, 25);
        }
        Vector(Luminosity * 0.3f, Luminosity * 0.6f, Luminosity, Light);
        AddTerrainLight(Position[0], Position[1], Light, 3, PrimaryTerrainLight);
    }
    return true;
}

// MODEL_MAGIC2

bool Move_MODEL_MAYAHANDSKILL(OBJECT* o, int index, float Luminosity)
{
    vec3_t Position;
    float  Matrix[3][4];
    {
        if (o->SubType == 0)
        {
            o->Light[0] *= pow(1.0f / (1.17f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(1.0f / (1.17f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(1.0f / (1.17f), FPS_ANIMATION_FACTOR);

            vec3_t vPos;
            VectorCopy(o->Position, vPos);
            vPos[2] += 100.f;
            CreateParticleFpsChecked(BITMAP_SMOKE, vPos, o->Angle, o->StartPosition, 17, 10.0f);

            vec3_t Direction;
            Vector(0.0f, (-80.0f - rand() % 30) * o->Scale, 0.0f, Direction);
            AngleMatrix(o->Angle, Matrix);
            VectorRotate(Direction, Matrix, Position);
            VectorAdd(Position, o->Position, o->Position);
            CreateEffectFpsChecked(MODEL_MAYAHANDSKILL, o->Position, o->Angle, o->StartPosition, 1, NULL, -1, 0, 0, 0,
                                   o->Scale + 0.2f);

            if (o->Light[0] <= 0.05f)
                o->Live = false;
        }
        else if (o->SubType == 1)
        {
            o->Light[0] *= pow(1.0f / (1.17f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(1.0f / (1.17f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(1.0f / (1.17f), FPS_ANIMATION_FACTOR);

            vec3_t vPos;
            VectorCopy(o->Position, vPos);
            vPos[2] += 100.f;
            CreateParticleFpsChecked(BITMAP_SMOKE, vPos, o->Angle, o->StartPosition, 17, 10.0f);
        }
    }
    return true;
}

// MODEL_CIRCLE

static void React_Cundunpart1OtherwisePosition2After350(auto& Light, auto& Position, auto& o)
{
    BOOL bUseEarthQuake = FALSE;
    if (o->Direction[2] != -3.0f)
        bUseEarthQuake = TRUE;

    if (bUseEarthQuake == TRUE)
    {
        int PositionX = (int)(o->Position[0] / TERRAIN_SCALE);
        int PositionY = (int)(o->Position[1] / TERRAIN_SCALE);
        AddWaterWave(PositionX, PositionY, 2, -1000);

        vec3_t Light = {0.3f, 0.3f, 0.3f};
        vec3_t Angle;
        for (int i = 0; i < 100; ++i)
        {
            VectorCopy(o->Position, Position);
            auto fAngle  = (float)(rand() % 360);
            auto fLength = (float)(rand() % 30 + 30);
            Position[0] += sinf(fAngle) * fLength;
            Position[1] += cosf(fAngle) * fLength;
            Position[2] -= 30.f;
            VectorCopy(o->Angle, Angle);
            Angle[2] += rand() % 180;
            CreateParticleFpsChecked(BITMAP_WATERFALL_5, Position, Angle, Light, 2);
        }
    }
    VectorCopy(o->Position, Position);
    Position[0] += rand() % 40 - 20;
    Position[1] += rand() % 40 - 20;
    Position[2] -= 50.f;
    CreateParticleFpsChecked(BITMAP_BUBBLE, Position, o->Angle, o->Light, 4);

    o->Direction[0] = 0;
    o->Direction[1] = 0;
    o->Direction[2] = -3.0f;

    if (o->HeadAngle[0] == 0)
    {
        if (o->Angle[0] > -30)
        {
            Vector(o->Angle[0] - (rand() % 3 + 1), o->Angle[1] - 0.0f, o->Angle[2] - 0.0f, o->Angle);
        }
        else
        {
            o->HeadAngle[0] = 1;
        }
    }
    else
    {
        if (o->Angle[0] < 30)
        {
            Vector(o->Angle[0] + (rand() % 3 + 1), o->Angle[1] - 0.0f, o->Angle[2] - 0.0f, o->Angle);
        }
        else
        {
            o->HeadAngle[0] = 0;
        }
    }
    if (o->LifeTime < 100)
    {
        o->Alpha -= (0.1f) * FPS_ANIMATION_FACTOR;
    }
}

static void React_CundunPart1WhenLifeTimeBefore2505034Skill5(auto& Light, auto& Position, auto& o)
{
    //RenderMeshEffect
    if (o->Position[2] > 350)  //o->StartPosition[2])
    {
        if (o->Direction[0] == 0 && o->Direction[1] == 0 && o->Direction[2] == 0)
        {
            o->Direction[0] = (float)((-1 + (rand() % 2)) * 2);
            o->Direction[1] = (float)((-1 + (rand() % 2)) * 2);
            o->Direction[2] = 0;
        }
        o->Direction[2] -= (6.0f) * FPS_ANIMATION_FACTOR;
    }
    else  // if (o->Direction[2] != o->StartPosition[2])
    {
        React_Cundunpart1OtherwisePosition2After350(Light, Position, o);
    }
}

static void React_CundunPart1WhenSubTypeNot2AndLifeTimeAfter2(auto& Light, auto& Position, auto& o)
{
    vec3_t Angle = {0.0f, 0.0f, 0.0f};
    if (Render::Effects::VisualChance(2))
    {
        //Angle[2] = ( float)i * 10.0f;
        Angle[0] = 0;  //( float)( rand() % 360);
        Angle[1] = 0;  //( float)( rand() % 360);
        Angle[2] = (float)(rand() % 360);
        vec3_t Position;
        VectorCopy(o->Position, Position);
        //Position[2] += 100.f;
        if (Render::Effects::VisualChance(2))
            CreateJointFpsChecked(BITMAP_JOINT_SPIRIT2, Position, Position, Angle, 8, NULL, 50.f, 0, 0);
    }

    if (Render::Effects::VisualChance(3))
    {
        vec3_t Light;
        Vector(0.5f, 0.5f, 0.5f, Light);
        CreateParticleFpsChecked(BITMAP_SMOKE + 3, o->Position, o->Angle, Light, 2, (float)(rand() % 32 + 48) * 0.02f);
    }
}

bool Move_MODEL_CUNDUN_PART1(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Position;
    switch (o->SubType)
    {
        case 1:
            o->Alpha -= (0.01f) * FPS_ANIMATION_FACTOR;
            break;
        case 2:
        case 3:
            if (o->LifeTime < 250 + 50 + (34 - o->Skill) * 5)
            {
                React_CundunPart1WhenLifeTimeBefore2505034Skill5(Light, Position, o);
            }
            else
            {
                if (o->SubType != 2 && o->LifeTime > 200 + 50 + 135)
                {
                    React_CundunPart1WhenSubTypeNot2AndLifeTimeAfter2(Light, Position, o);
                }
            }
            break;
        case 4:
            if (o->LifeTime < 140)
            {
                o->Alpha -= (0.01f) * FPS_ANIMATION_FACTOR;
                if (o->Position[2] > o->StartPosition[2])
                {
                    o->Direction[2] -= (3.5f) * FPS_ANIMATION_FACTOR;
                }
                else
                {
                    //o->Position[2] = 550;
                    o->Direction[0] = 0;
                    o->Direction[1] = 0;
                    o->Direction[2] = 0;
                }
            }
            else
            {
                o->AnimationFrame = 0;
            }
            break;
        case 5:
            if (o->LifeTime < 150)
            {
                o->Alpha -= (0.01f) * FPS_ANIMATION_FACTOR;
            }
            else
            {
                o->AnimationFrame = 0;
            }
            break;
    }
    return true;
}

// MODEL_CURSEDTEMPLE_STATUE_PART1, MODEL_CURSEDTEMPLE_STATUE_PART2

static void React_DeasulerwhenfcurrentrateafterfraWhenRenderEffectsVisualChance10(auto& arrEachBonePos, auto& o)
{
    vec3_t  vAngle, vRandomDir, vRandomDirPosition, vResultRandomPosition;
    vec34_t matRandomRotation;
    vec3_t  vPosition;

    VectorCopy(arrEachBonePos[1], vPosition);

    float fRandDistance = (float)(rand() % 100) + 100;
    Vector(0.0f, fRandDistance, 0.0f, vRandomDir);

    CreateParticleFpsChecked(BITMAP_FIRE + 2, vPosition, o->Angle, o->Light, 17, 1.35f);

    Vector((float)(rand() % 360), 0.f, (float)(rand() % 360), vAngle);
    AngleMatrix(vAngle, matRandomRotation);
    VectorRotate(vRandomDir, matRandomRotation, vRandomDirPosition);
    VectorAdd(vPosition, vRandomDirPosition, vResultRandomPosition);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, vResultRandomPosition, vPosition, vAngle, 3, NULL, 10.f, 10, 10);
}

static void React_DeasulerwhenfcurrentrateafterfraEachLoopBkBefore2(auto& Loop_bk, auto& b, auto& extDenom, auto& o,
                                                                    auto& vLightBlur)
{
    float fStartRate, fEndRate;

    fStartRate = 1.0f - (float)((o->LifeTime) + 2) / extDenom;
    fEndRate   = 1.0f - (float)((o->LifeTime) + 1) / extDenom;

    SETLIMITS(fStartRate, 1.0f, 0.0f);
    SETLIMITS(fEndRate, 1.0f, 0.0f);

    if (b->NumBones <= 5 || b->NumBones > MAX_BONES)
        return;
    vec3_t arrEachBonePos[MAX_BONES];

    vec3_t v3CurBlurAngle, v3CurBlurPos;
    int    iAccess = 20;
    int    iBone01 = 0, iBone02 = 0;
    int    iBlurIdentity = 0, iTypeBlur = 0;
    float  fUnit;
    float  fCurrentRateUnit = fStartRate;
    float  fScale           = o->Scale;

    if (Loop_bk == 0)
    {
        iBone01       = 4;
        iBone02       = 2;
        iBlurIdentity = 113;
    }
    else
    {
        iBone01       = 5;
        iBone02       = 1;
        iBlurIdentity = 114;
    }
    iTypeBlur = 10;

    fUnit = (fEndRate - fStartRate) / (float)iAccess;

    for (int i = 0; i < iAccess; i++)
    {
        fCurrentRateUnit += fUnit;

        o->m_Interpolates.GetAngleCurrent(v3CurBlurAngle, fCurrentRateUnit);
        o->m_Interpolates.GetPosCurrent(v3CurBlurPos, fCurrentRateUnit);

        VectorAdd(v3CurBlurAngle, o->HeadAngle, v3CurBlurAngle);

        b->AnimationTransformOnlySelf(arrEachBonePos, v3CurBlurAngle, v3CurBlurPos, fScale);

        CreateObjectBlur(o, arrEachBonePos[iBone01], arrEachBonePos[iBone02], vLightBlur, iTypeBlur, false,
                         iBlurIdentity, 20);

        if (Render::Effects::VisualChance(10))
        {
            React_DeasulerwhenfcurrentrateafterfraWhenRenderEffectsVisualChance10(arrEachBonePos, o);
        }
    }
}

static std::optional<bool> React_DeasulerWhenFCurrentRateAfterFRateBlurSt(auto& extDenom, auto& fCurrentRate, auto& o)
{
    BMD* b = &Models[o->Type];
    if (b->NumBones <= 5)
    {
        return true;
    }
    vec3_t vLightBlur;
    Vector(1.0f, 1.0f, 1.0f, vLightBlur);
    float fPreRate = 1.0f - (float)((o->LifeTime) + 1) / extDenom;
    SETLIMITS(fPreRate, 1.0f, 0.0f);
    if (fPreRate < fCurrentRate)
    {
        for (int Loop_bk = 0; Loop_bk < 2; Loop_bk++)
        {
            React_DeasulerwhenfcurrentrateafterfraEachLoopBkBefore2(Loop_bk, b, extDenom, o, vLightBlur);
        }
    }  // if( fPreRate < fCurrentRate )

    return {};
}

bool Move_MODEL_DEASULER(OBJECT* o, int index, float Luminosity)
{
    {
        vec3_t v3RotateAngleRelative;
        o->Visible = true;

        const float extDenom     = (o->ExtState > 0) ? (float)o->ExtState : 1.0f;
        float       fCurrentRate = 1.0f - ((float)o->LifeTime / extDenom);

        if (o->m_Interpolates.m_vecInterpolatesAngle.size() > 0)
        {
            o->m_Interpolates.GetAngleCurrent(v3RotateAngleRelative, fCurrentRate);

            o->Angle[0] = v3RotateAngleRelative[0] + o->HeadAngle[0];
            o->Angle[1] = v3RotateAngleRelative[1] + o->HeadAngle[1];
            o->Angle[2] = v3RotateAngleRelative[2] + o->HeadAngle[2];
        }

        if (o->m_Interpolates.m_vecInterpolatesPos.size() > 0)
        {
            o->m_Interpolates.GetPosCurrent(o->Position, fCurrentRate);
        }

        if (o->m_Interpolates.m_vecInterpolatesScale.size() > 0)
        {
            o->m_Interpolates.GetScaleCurrent(o->Scale, fCurrentRate);
        }

        if (o->m_Interpolates.m_vecInterpolatesAlpha.size() > 0)
        {
            o->m_Interpolates.GetAlphaCurrent(o->Alpha, fCurrentRate);
        }

        float fRateBlurStart, fRateBlurEnd, fRateShadowStart, fRateShadowEnd, fRateJointStart, fRateJointEnd;
        fRateBlurStart = fRateBlurEnd = 0.0f;
        fRateShadowStart = fRateShadowEnd = 0.0f;
        fRateJointStart = fRateJointEnd = 0.0f;
        fRateBlurStart                  = 0.0f;
        fRateBlurEnd                    = 0.90f;

        int iTYPESWORDFORCE  = 0;  // 1: FORCE OF SWORD
        int iTYPESWORDSHADOW = 0;  // 1: SHADOW SWORD

        iTYPESWORDFORCE  = 1;
        iTYPESWORDSHADOW = 0;

        if (iTYPESWORDFORCE == 1)
        {
            if (fCurrentRate > fRateBlurStart && fCurrentRate < fRateBlurEnd && o->Type >= 0 && o->Type < MAX_MODELS)
            {
                if (const auto result = React_DeasulerWhenFCurrentRateAfterFRateBlurSt(extDenom, fCurrentRate, o))
                    return *result;
            }
        }
    }
    return true;
}

// MODEL_DEATH_SPI_SKILL

bool Move_MODEL_CUNDUN_DRAGON_HEAD(OBJECT* o, int index, float Luminosity)
{
    vec3_t Position;
    o->Angle[2] += (10 + rand() % 10) * FPS_ANIMATION_FACTOR;

    if (o->Position[2] > 300 && o->Position[2] < 600)
    {
        vec3_t Angle;
        Angle[0] = Angle[1] = 0;
        Position[0]         = o->Position[0];
        Position[1]         = o->Position[1];
        Position[2]         = 350;
        if (Render::Effects::VisualChance(2))
        {
            Angle[2] = (float)(rand() % 24 * 30);
            CreateJointFpsChecked(BITMAP_JOINT_SPIRIT2, Position, Position, Angle, 14, NULL, 100.f, 0, 0);
        }
    }
    return true;
}

// MODEL_CUNDUN_PHOENIX

bool Move_MODEL_CUNDUN_PHOENIX(OBJECT* o, int index, float Luminosity)
{
    if (o->LifeTime < 5)
    {
        o->Alpha = o->LifeTime * 0.2f;
    }
    return true;
}

// MODEL_CUNDUN_GHOST

bool Move_MODEL_CUNDUN_GHOST(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Position;
    if (o->Owner != NULL)
    {
        if (o->Owner->PKKey == 0)
        {
            o->AnimationFrame = 0;
        }
        else
        {
            BindEffectOwner(o, nullptr);
        }
    }
    else if (o->AnimationFrame > 6.0f)
    {
        o->PKKey += (1) * FPS_ANIMATION_FACTOR;
        o->Position[2] += ((o->PKKey * 0.8f)) * FPS_ANIMATION_FACTOR;

        VectorCopy(o->Position, Position);
        Position[0] += rand() % 120 - 60;
        Position[1] += rand() % 120 - 60;
        Position[2] += rand() % 60;
        Vector(1, 1, 1, Light);
        for (int i = 0; i < 3; ++i)
            CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, Light, 20, 10.f);
    }
    else
    {
        o->Skill += (1) * FPS_ANIMATION_FACTOR;
        if (o->Angle[2] < 45.0f)
            o->Angle[2] += o->Skill * 0.3f;
        if (o->Angle[2] > 45.0f)
            o->Angle[2] -= o->Skill * 0.3f;

        if (o->Position[0] < Hero->Object.Position[0] + 300.0f)
            o->Position[0] += o->Skill * 0.2f;
        if (o->Position[0] > Hero->Object.Position[0] + 300.0f)
            o->Position[0] -= o->Skill * 0.2f;
        if (o->Position[1] < Hero->Object.Position[1] - 300.0f)
            o->Position[1] += o->Skill * 0.2f;
        if (o->Position[1] > Hero->Object.Position[1] - 300.0f)
            o->Position[1] -= o->Skill * 0.2f;

        Vector(1, 1, 1, Light);
        VectorCopy(o->Position, Position);
        Position[0] += rand() % 1200 - 600;
        Position[1] += rand() % 1200 - 600;
        vec3_t Angle;
        Vector(0.f, 0.f, rand() % 10 * 20.f, Angle);
        CreateEffectFpsChecked(MODEL_FIRE, Position, Angle, Light, 0, NULL, 0);

        o->Scale += (0.02f) * FPS_ANIMATION_FACTOR;
        //				o->Position[2] -= 0.5f;
        EarthQuake = (float)(rand() % 8 - 8) * 0.1f;
    }
    return true;
}

// MODEL_CUNDUN_SKILL

bool Move_MODEL_CUNDUN_SKILL(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        if ((int)o->LifeTime == 30)
        {
            for (int i = 0; i < 10; ++i)
            {
                vec3_t Angle;
                Vector(0, 0, o->Angle[2] + 320 + i * 8, Angle);
                CreateEffectFpsChecked(MODEL_CUNDUN_PHOENIX, o->Position, Angle, o->Light, 0);
            }
        }
    }
    else if (o->SubType == 1)
    {
        vec3_t Angle;
        Angle[0] = 0;
        Angle[1] = 0;
        if ((int)o->LifeTime == 30)
        {
            for (int i = 0; i < 20; ++i)
            {
                Angle[2] = (float)(o->PKKey * 30);
                CreateEffectFpsChecked(MODEL_CUNDUN_DRAGON_HEAD, o->Position, Angle, o->Light);
            }
        }
        if (o->PKKey > 5 && o->PKKey < 10)
        {
            Angle[2] = (float)(o->PKKey * 30);
            CreateEffectFpsChecked(MODEL_CUNDUN_DRAGON_HEAD, o->Position, Angle, o->Light);
        }
        ++o->PKKey;
    }
    else if (o->SubType == 2)
    {
        if (o->PKKey == 0 && o->LifeTime < 10)
        {
            o->PKKey = 1;
        }
    }
    return true;
}

// MODEL_BATTLE_GUARD2

bool Move_MODEL_EFFECT_SAPITRES_ATTACK(OBJECT* o, int index, float Luminosity)
{
    {
        if ((int)o->LifeTime % 6 == 0)
        {
            o->Position[0] += ((float)((rand() % 120) - 60)) * FPS_ANIMATION_FACTOR;
            o->Position[1] += ((float)((rand() % 120) - 60)) * FPS_ANIMATION_FACTOR;

            CreateEffectFpsChecked(MODEL_EFFECT_SAPITRES_ATTACK_1, o->Position, o->Angle, o->Light, 0, o->Owner);
        }
    }
    return true;
}

// MODEL_EFFECT_THUNDER_NAPIN_ATTACK_1

static void React_EffectskuraitemwhenownernotnullpWhenIntLifeTimeIs30OrIntLifeTime(auto& o, auto& vLight1,
                                                                                   auto& vLight2, auto& vRelativePos,
                                                                                   auto& vtaWorldPos)
{
    vec3_t vAngle;

    BMD* characterBMD = &Models[o->Owner->Type];
    VectorCopy(o->Position, characterBMD->BodyOrigin);

    characterBMD->Animation(o->Owner->BoneTransform, o->Owner->AnimationFrame, o->Owner->PriorAnimationFrame,
                            o->Owner->PriorAction, o->Owner->Angle, o->Owner->HeadAngle);
    characterBMD->TransformPosition(o->Owner->BoneTransform[20], vRelativePos, vtaWorldPos, false);

    if (Render::Effects::VisualChance(2))
    {
        vtaWorldPos[0] += rand() % 40 + 10;
    }
    else
    {
        vtaWorldPos[0] -= rand() % 30 + 10;
    }

    vtaWorldPos[2] += rand() % 110 + 50;

    Vector(0.7f, 0.71f, 1.0f, vLight1);
    Vector(0.8f, 0.85f, 1.0f, vLight2);

    for (int k = 0; k < 70; ++k)
    {
        if (Render::Effects::VisualChance(3))
        {
            CreateParticleFpsChecked(BITMAP_CHERRYBLOSSOM_EVENT_PETAL, vtaWorldPos, o->Angle,
                                     rand() % 7 == 3 ? vLight2 : vLight1, 0, 0.4f);
        }
        CreateParticleFpsChecked(BITMAP_CHERRYBLOSSOM_EVENT_FLOWER, vtaWorldPos, o->Angle,
                                 rand() % 4 == 3 ? vLight2 : vLight1, 0, 0.4f);
    }

    Vector(0.f, 1.f, 0.f, vAngle);
    Vector(1.f, 0.6f, 0.8f, vLight2);
    CreateParticleFpsChecked(BITMAP_SHOCK_WAVE, vtaWorldPos, vAngle, vLight2, 4, 0.005f);

    characterBMD->Animation(o->Owner->BoneTransform, o->Owner->AnimationFrame, o->Owner->PriorAnimationFrame,
                            o->Owner->PriorAction, o->Owner->Angle, o->Owner->HeadAngle);
    characterBMD->TransformPosition(o->Owner->BoneTransform[20], vRelativePos, vtaWorldPos, false);

    vtaWorldPos[2] += 70;
    Vector(1.f, 0.3f, 0.6f, vLight2);
    CreateSprite(BITMAP_SHINY + 1, vtaWorldPos, 1.8f, o->Light, o, -WorldTime * 0.08f);

    StopBuffer(SOUND_CHERRYBLOSSOM_EFFECT1, true);
    PlayBuffer(SOUND_CHERRYBLOSSOM_EFFECT1, o->Owner);
}

static void React_EffectSkuraItemWhenOwnerNotNullptrAndOwnerAfter(auto& o)
{
    vec3_t vRelativePos, vtaWorldPos, vLight1, vLight2;
    BMD*   b = &Models[MODEL_EFFECT_SKURA_ITEM];

    VectorCopy(o->Owner->Position, o->Position);
    VectorCopy(o->Position, b->BodyOrigin);
    Vector(0.f, 0.f, 0.f, vRelativePos);
    Vector(1.f, 0.6f, 0.8f, o->Light);
    Vector(0.3f, 0.3f, 0.3f, vLight1);
    Vector(1.f, 0.6f, 0.8f, vLight2);

    b->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle);

    b->TransformPosition(BoneTransform[1], vRelativePos, vtaWorldPos, false);
    CreateSprite(BITMAP_SHINY + 1, vtaWorldPos, 1.8f, o->Light, o, +WorldTime * 0.08f);
    for (int i = 0; i < 7; ++i)
    {
        CreateParticleFpsChecked(BITMAP_SHINY + 1, vtaWorldPos, o->Angle, o->Light, 5, 0.8f, o);
        CreateParticleFpsChecked(BITMAP_CHERRYBLOSSOM_EVENT_PETAL, vtaWorldPos, o->Angle,
                                 rand() % 7 == 3 ? vLight2 : vLight1, 0, 0.5f);
    }

    b->TransformPosition(BoneTransform[2], vRelativePos, vtaWorldPos, false);
    CreateSprite(BITMAP_SHINY + 1, vtaWorldPos, 1.8f, o->Light, o, -WorldTime * 0.08f);

    for (int i = 0; i < 7; ++i)
    {
        CreateParticleFpsChecked(BITMAP_SHINY + 1, vtaWorldPos, o->Angle, o->Light, 5, 0.8f, o);
        CreateParticleFpsChecked(BITMAP_CHERRYBLOSSOM_EVENT_PETAL, vtaWorldPos, o->Angle,
                                 rand() % 7 == 3 ? vLight2 : vLight1, 0, 0.5f);
    }

    if (((int)o->LifeTime == 30 || (int)o->LifeTime == 15 || (int)o->LifeTime == 4) && o->Owner->Type >= 0 &&
        o->Owner->Type < MAX_MODELS && o->Owner->BoneTransform != nullptr && Models[o->Owner->Type].NumBones > 20)
    {
        React_EffectskuraitemwhenownernotnullpWhenIntLifeTimeIs30OrIntLifeTime(o, vLight1, vLight2, vRelativePos,
                                                                               vtaWorldPos);
    }

    b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, o->Velocity / 3.f, o->Position,
                     o->Angle);
}

bool Move_MODEL_EFFECT_SKURA_ITEM(OBJECT* o, int index, float Luminosity)
{
    {
        if ((o->SubType == 0) || (o->SubType == 1))
        {
            if (o->Owner != nullptr && o->Owner->Live && o->Live)
            {
                React_EffectSkuraItemWhenOwnerNotNullptrAndOwnerAfter(o);
            }
        }
    }
    return true;
}

// MODEL_BLOW_OF_DESTRUCTION

static void React_BlowOfDestructionWhenLifeTimeAtMost24(auto& index, auto& o)
{
    if (o->LifeTime >= 15)
    {
        vec3_t vPos, vLight;
        for (int i = 0; i < 15; ++i)
        {
            VectorCopy(o->Position, vPos);
            vPos[0] += rand() % 300 - 150;
            vPos[1] += rand() % 300 - 150;
            vPos[2] += rand() % 300 - 150;
            float fScale = 1.6f + rand() % 10 * 0.1f;
            Vector(0.5f, 0.5f, 1.0f, vLight);
            int index = (Render::Effects::VisualChance(2)) ? BITMAP_WATERFALL_5 : BITMAP_WATERFALL_3;
            CreateParticleFpsChecked(index, vPos, o->Angle, vLight, 8, fScale);
            Vector(1.0f, 1.0f, 1.0f, vLight);
            if (Render::Effects::VisualChance(2))
            {
                CreateParticleFpsChecked(BITMAP_SMOKE, vPos, o->Angle, vLight, 55, 1.f);
            }
        }
    }

    if ((int)o->LifeTime == 23)
    {
        vec3_t vLight;
        Vector(0.5f, 0.5f, 1.f, vLight);

        Vector(0.3f, 0.3f, 1.0f, vLight);
        CreateEffectFpsChecked(MODEL_NIGHTWATER_01, o->Position, o->Angle, vLight, 0, o, -1, 0, 0, 0, 2.f);
        CreateEffectFpsChecked(MODEL_NIGHTWATER_01, o->Position, o->Angle, vLight, 0, o, -1, 0, 0, 0, 1.f);
        CreateEffectFpsChecked(MODEL_RAKLION_BOSS_CRACKEFFECT, o->Position, o->Angle, vLight, 0, o, -1, 0, 0, 0, 0.2f);

        vec3_t vPos, vResult;
        vec3_t vAngle;
        float  Matrix[3][4];
        for (int i = 0; i < (5 + rand() % 3); ++i)
        {
            Vector(0.f, (float)(rand() % 150), 0.f, vPos);
            Vector(0.f, 0.f, (float)(rand() % 360), vAngle);
            AngleMatrix(vAngle, Matrix);
            VectorRotate(vPos, Matrix, vResult);
            VectorAdd(vResult, o->Position, vResult);

            CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, vResult, o->Angle, o->Light, 13);
        }
    }

    o->Light[0] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
}

static void React_Blowofdestructionwhensubtypeis0WhenLifeTimeAtMost24(auto& o, auto& vLight)
{
    if (o->LifeTime >= 15.f)
    {
        EarthQuake = (float)(rand() % 8 - 4) * 0.1f;
    }
    else
    {
        EarthQuake = 0.f;
    }

    if ((int)o->LifeTime == 23)
    {
        Vector(0.3f, 0.3f, 1.0f, vLight);
        CreateEffectFpsChecked(MODEL_NIGHTWATER_01, o->Position, o->Angle, vLight, 0, o);
        CreateEffectFpsChecked(MODEL_NIGHTWATER_01, o->Position, o->Angle, vLight, 0, o);
        CreateEffectFpsChecked(MODEL_KNIGHT_PLANCRACK_A, o->Position, o->Angle, vLight, 0, o, 0, 0, 0, 0, 1.2f);

        vec3_t vDir, vPos, vAngle;
        VectorSubtract(o->StartPosition, o->Position, vDir);
        float fLength = VectorLength(vDir);
        VectorNormalize(vDir);
        int iNum = (int)(fLength / 100) + 1;
        for (int i = 0; i < iNum; ++i)
        {
            VectorScale(vDir, 55.f * i, vPos);
            VectorAdd(o->Position, vPos, vPos);
            VectorCopy(o->Owner->Angle, vAngle);
            if (i % 2 == 0)
            {
                vAngle[2] += (rand() % 20 + 10);
            }
            else
            {
                vAngle[2] -= (rand() % 20 + 10);
            }
            CreateEffectFpsChecked(MODEL_KNIGHT_PLANCRACK_B, vPos, vAngle, vLight, 0, o, 0, 0, 0, 0, 1.0f);
        }
    }

    o->Light[0] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
}

static void React_BlowOfDestructionWhenSubTypeIs0(auto& o)
{
    vec3_t vLight;
    if (o->LifeTime <= 24)
    {
        React_Blowofdestructionwhensubtypeis0WhenLifeTimeAtMost24(o, vLight);
    }
}

bool Move_MODEL_BLOW_OF_DESTRUCTION(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0)
        {
            React_BlowOfDestructionWhenSubTypeIs0(o);
        }
        else if (o->SubType == 1)
        {
            if (o->LifeTime <= 24)
            {
                React_BlowOfDestructionWhenLifeTimeAtMost24(index, o);
            }
        }
        else if (o->SubType == 2)
        {
            vec3_t vLight;
            if (o->LifeTime <= 35.0f && o->LifeTime >= 15.0f)
            {
                EarthQuake = (float)(rand() % 8 - 4) * 0.1f;
            }
            else
            {
                EarthQuake = 0.f;
            }

            if ((int)o->LifeTime == 30)
            {
                Vector(1.0f, 1.0f, 1.0f, vLight);
                vec3_t vDir, vPos, vAngle;
                VectorSubtract(o->StartPosition, o->Position, vDir);
                VectorLength(vDir);
                VectorNormalize(vDir);
                VectorScale(vDir, 55.f, vPos);
                VectorAdd(o->Position, vPos, vPos);
                VectorCopy(o->Owner->Angle, vAngle);
                vAngle[2] += (rand() % 40 + 140);
                CreateEffectFpsChecked(MODEL_DRAGON_LOWER_DUMMY, vPos, vAngle, vLight, 0, o, 0, 0, 0, 0, 0.8f);

                Vector(1.0f, 1.0f, 1.0f, vLight);
                CreateEffectFpsChecked(BITMAP_LIGHT_RED, vPos, vAngle, vLight, 4, o, -1, 0, 0, 0, 3.0f);
            }
        }
    }
    return true;
}

// MODEL_NIGHTWATER_01
}
