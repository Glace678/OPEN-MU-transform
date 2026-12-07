// 职责：推进同类特效的固定步运动。
// 入口：Move 回调。
// 上游：特效注册表。
// 下游：粒子、技能与场景模拟。
// 不变量：本模块只在固定步内调用。
#include "stdafx.h"
#include "Render/Effects/OwnerLease.h"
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
static void React_FlameWhenSubTypeIs0(auto& Light, auto& Luminosity, auto& Position, auto& o)
{
    for (int j = 0; j < 6; j++)
    {
        Vector((float)(rand() % 50 - 25), (float)(rand() % 50 - 25), 0.f, Position);
        VectorAdd(Position, o->Position, Position);
        CreateParticleFpsChecked(BITMAP_FLAME, Position, o->Angle, Light);
    }
    if (Render::Effects::VisualChance(8))
    {
        CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, o->Light);
    }

    Vector(Luminosity * 1.f, Luminosity * 0.4f, Luminosity * 0.f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
    if (o->Owner == &Hero->Object && (int)o->LifeTime % 20 == 0)
    {
        o->LifeTime = ((int)o->LifeTime / 20) * 19.9f;
        AttackCharacterRange(o->Skill, o->Position, 150.f, o->Weapon, o->PKKey);
    }
}

static void React_FlameWhenSubTypeIs3(auto& Light, auto& Luminosity, auto& Position, auto& o)
{
    for (int j = 0; j < 3; j++)
    {
        if (Render::Effects::VisualChance(1))
        {
            CreateParticleFpsChecked(BITMAP_FLAME, o->Position, o->Angle, Light, 6);
            Vector((float)(rand() % 10 - 5), (float)(rand() % 10 - 5), 40.f, Position);
            VectorAdd(Position, o->Position, Position);
            CreateParticleFpsChecked(BITMAP_TRUE_FIRE, Position, o->Angle, Light, 0, 2.8f);
        }
    }
    Vector((float)(rand() % 10 - 5), (float)(rand() % 10 - 5), -40.f, Position);
    VectorAdd(Position, o->Position, Position);
    CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, Light, 21, 0.8f);

    CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, o->Light, 12);

    Vector(Luminosity * 1.f, Luminosity * 0.4f, Luminosity * 0.f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
}

static void React_FlameWhenSubTypeIs4(auto& Angle, auto& Light, auto& Matrix, auto& Position, auto& o, auto& p)
{
    o->Scale += (20.f) * FPS_ANIMATION_FACTOR;
    for (int j = 0; j < 18; j++)
    {
        if (Render::Effects::VisualChance(1))
        {
            Vector(0.f, 150.f - o->Scale, 0.f, p);
            Vector(0.f, 0.f, j * 20.f, Angle);
            AngleMatrix(Angle, Matrix);
            VectorRotate(p, Matrix, Position);
            VectorAdd(Position, o->Position, Position);
            Position[0] += rand() % 64 - 32;
            Position[1] += rand() % 64 - 32;
            CreateParticleFpsChecked(BITMAP_FLAME, Position, o->Angle, Light, 0, 1.2f);
        }
    }
    CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, o->Light, 12);
}

static void React_FlameWhenSubTypeIs6(auto& Position, auto& o)
{
    Vector((float)(rand() % 32 - 16), (float)(rand() % 32 - 16), 0.f, Position);
    VectorAdd(Position, o->Position, Position);
    CreateParticleFpsChecked(BITMAP_FLAME, Position, o->Angle, o->Light, 12, o->Scale);
}

static void React_FlameWhenSubTypeIs5(auto& Light, auto& Position, auto& o)
{
    Vector((float)(rand() % 32 - 16), (float)(rand() % 32 - 16), 0.f, Position);
    VectorAdd(Position, o->Position, Position);
    CreateParticleFpsChecked(BITMAP_FLAME, Position, o->Angle, Light, 0, o->Scale);
}

static void React_FlameWhenRenderEffectsVisualChance1(auto& Angle, auto& Light, auto& Matrix, auto& Position, auto& j,
                                                      auto& o, auto& p)
{
    Vector(0.f, 250.f, 0.f, p);
    Vector(0.f, 0.f, j * 20.f, Angle);
    AngleMatrix(Angle, Matrix);
    VectorRotate(p, Matrix, Position);
    VectorAdd(Position, o->Position, Position);
    Position[0] += rand() % 64 - 32;
    Position[1] += rand() % 64 - 32;
    if (o->SubType == 1)
        CreateParticleFpsChecked(BITMAP_FLAME, Position, o->Angle, Light, 0, 1.2f);
    else if (o->SubType == 2)
        CreateParticleFpsChecked(BITMAP_FIRE + 3, Position, o->Angle, Light, 13, 2.5f);
}

bool Move_BITMAP_FLAME(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    float  Matrix[3][4];
    vec3_t p;
    if (o->SubType == 0)
    {
        React_FlameWhenSubTypeIs0(Light, Luminosity, Position, o);
    }
    else if (o->SubType == 1 || o->SubType == 2)
    {
        for (int j = 0; j < 18; j++)
        {
            if (Render::Effects::VisualChance(1))
            {
                React_FlameWhenRenderEffectsVisualChance1(Angle, Light, Matrix, Position, j, o, p);
            }
        }
    }
    else if (o->SubType == 3)
    {
        React_FlameWhenSubTypeIs3(Light, Luminosity, Position, o);
    }
    else if (o->SubType == 4)
    {
        React_FlameWhenSubTypeIs4(Angle, Light, Matrix, Position, o, p);
    }
    else if (o->SubType == 5)
    {
        React_FlameWhenSubTypeIs5(Light, Position, o);
    }
    else if (o->SubType == 6)
    {
        React_FlameWhenSubTypeIs6(Position, o);
    }
    return true;
}

// MODEL_RAKLION_BOSS_CRACKEFFECT

bool Move_MODEL_RAKLION_BOSS_CRACKEFFECT(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        o->Alpha -= (0.03f) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_RAKLION_BOSS_MAGIC

bool Move_MODEL_RAKLION_BOSS_MAGIC(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        o->Alpha -= (0.03f) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// BITMAP_FIRE_HIK2_MONO

bool Move_BITMAP_FIRE_HIK2_MONO(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    float  Matrix[3][4];
    vec3_t p;
    if (o->SubType == 0)
    {
        for (int i = 0; i < 2; ++i)
        {
            Vector((float)(rand() % 30 - 15), (float)(rand() % 30 - 15), 0.f, p);
            VectorAdd(p, o->Position, Position);
            if (rand() % 3 != 0)
            {
                CreateParticleFpsChecked(BITMAP_FLAME, Position, o->Angle, o->Light, 11, 1.4f);
            }

            if (Render::Effects::VisualChance(8))
            {
                CreateEffectFpsChecked(MODEL_ICE_SMALL, Position, o->Angle, o->Light, 0);
            }
        }
    }
    else if (o->SubType == 1)
    {
        for (int j = 0; j < 9; j++)
        {
            if (Render::Effects::VisualChance(1))
            {
                Vector(0.f, 250.f, 0.f, p);
                Vector(0.f, 0.f, j * 40.f, Angle);
                AngleMatrix(Angle, Matrix);
                VectorRotate(p, Matrix, Position);
                VectorAdd(Position, o->Position, Position);
                Position[0] += rand() % 64 - 32;
                Position[1] += rand() % 64 - 32;
                CreateParticleFpsChecked(BITMAP_FIRE + 3, Position, o->Angle, Light, 13, 2.5f);
            }
        }
    }
    return true;
}

// BITMAP_CLOUD

bool Move_BITMAP_CLOUD(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        o->Light[0] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Scale += (0.03f) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_CHAIN_LIGHTNING

static void React_SkillInfernoWhenSubTypeIs8(auto& o)
{
    o->Scale += (0.04f) * FPS_ANIMATION_FACTOR;
    if (o->LifeTime < 10)
    {
        o->Light[0] *= pow(0.8f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= pow(0.8f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= pow(0.8f, FPS_ANIMATION_FACTOR);
    }
}

bool Move_MODEL_SKILL_INFERNO(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    if (o->SubType == 2)
    {
        o->Scale += (0.04f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 8)
    {
        React_SkillInfernoWhenSubTypeIs8(o);
    }
    else if (o->SubType == 3)
    {
        const auto* anchor = Render::Effects::LinkedEffectOwner(o);
        if (!anchor)
        {
            o->Live = false;
            return true;
        }
        VectorCopy(o->Owner->Position, o->Position);
        o->Position[0] = anchor->Position[0] + 150.f;
    }
    else if (o->SubType == 4)
    {
        VectorCopy(o->Owner->Position, o->Position);

        o->Scale += (0.003f) * FPS_ANIMATION_FACTOR;
        o->Gravity += (0.8f * o->Scale * 30.f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 5)
    {
        o->Position[2] += (2.f) * FPS_ANIMATION_FACTOR;
        o->Angle[2] += (20.f) * FPS_ANIMATION_FACTOR;
        o->BlendMeshLight = o->LifeTime / 20.f;
        Vector(Luminosity * 0.1f, Luminosity * 0.3f, Luminosity * 0.8f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 5, PrimaryTerrainLight);
    }
    else if (o->SubType == 6)
    {
        o->Scale += (0.01f) * FPS_ANIMATION_FACTOR;
        o->BlendMeshLight = o->LifeTime / 5.f * 0.1f;
        Vector(Luminosity * 0.8f, Luminosity * 0.3f, Luminosity * 0.1f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    }

    if (o->SubType < 4)
    {
        o->BlendMeshLight = o->LifeTime / 20.f;
        if (o->SubType != 2)
        {
            Vector(-Luminosity * 0.5f, -Luminosity * 0.5f, -Luminosity * 0.5f, Light);
            AddTerrainLight(o->Position[0], o->Position[1], Light, 5, PrimaryTerrainLight);
        }
    }
    else if (o->SubType == 8)
    {
        o->BlendMeshLight = o->LifeTime / 20.f;
    }
    else if (o->SubType == 9)
    {
        o->BlendMeshLight = o->LifeTime / 80.f;
        o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Light[0] *= pow(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= pow(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
        o->Alpha -= (0.01f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 10)
    {
        o->Scale += (0.04f) * FPS_ANIMATION_FACTOR;
        BMD* b = &Models[o->Type];
        VectorCopy(o->Light, b->BodyLight);
    }
    return true;
}

// MODEL_MAGIC_CIRCLE1

bool Move_MODEL_ICE_SMALL(OBJECT* o, int index, float Luminosity)
{
    vec3_t Position;
    float  Matrix[3][4];
    float  Height;
    if (o->SubType == 0 || o->SubType == 10 || o->SubType == 12)
    {
        VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
    }
    else if (o->Type == MODEL_EFFECT_SAPITRES_ATTACK_2 && o->SubType == 14)
    {
        auto fMoveSpeed = (float)(rand() % 5 + 25);
        o->Position[0] -= ((o->Direction[0] * fMoveSpeed)) * FPS_ANIMATION_FACTOR;
        o->Position[1] -= ((o->Direction[1] * fMoveSpeed)) * FPS_ANIMATION_FACTOR;
        o->Position[2] -= ((o->Direction[2] * fMoveSpeed)) * FPS_ANIMATION_FACTOR;

        if (o->LifeTime <= 10)
        {
            o->BlendMeshLight -= (0.1f) * FPS_ANIMATION_FACTOR;
        }
    }
    else
    {
        AngleMatrix(o->Angle, Matrix);
        VectorRotate(o->Direction, Matrix, Position);
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
    }
    VectorScale(o->Direction, 0.9f, o->Direction);
    o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
    if (o->SubType == 0 || o->SubType == 10 || o->SubType == 12 || o->SubType == 13)
    {
        o->Gravity -= (3.f) * FPS_ANIMATION_FACTOR;
        Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        if (o->Position[2] < Height)
        {
            o->Position[2] = Height;
            o->Gravity     = -o->Gravity * 0.5f;
            o->LifeTime -= (4) * FPS_ANIMATION_FACTOR;
            o->Angle[0] -= (o->Scale * 128.f) * FPS_ANIMATION_FACTOR;
        }
        else
            o->Angle[0] -= (o->Scale * 32.f) * FPS_ANIMATION_FACTOR;

        if ((o->SubType == 0 || o->SubType == 12 || o->SubType == 13) && Render::Effects::VisualChance(10))
        {
            if (o->Type == MODEL_ICE_SMALL || o->Type == MODEL_METEO1 || o->Type == MODEL_METEO2)
                CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light);
            else if (o->Type == MODEL_STONE1 || o->Type == MODEL_STONE2)
            {
                CreateParticleFpsChecked(BITMAP_FIRE, o->Position, o->Angle, o->Light, 1 + rand() % 3);
            }
        }
    }
    else if (o->SubType == 1)
        o->Gravity += (0.5f) * FPS_ANIMATION_FACTOR;
    else if (o->Type != MODEL_EFFECT_SAPITRES_ATTACK_2)
    {
        o->Angle[2] += (20.f) * FPS_ANIMATION_FACTOR;
        o->Gravity += (0.5f) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_SKULL

bool Move_MODEL_WATER_WAVE(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    o->Scale += (0.02f) * FPS_ANIMATION_FACTOR;
    o->Position[2] = o->StartPosition[2] + o->Gravity;

    o->Velocity -= (10.f) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (20.f) * FPS_ANIMATION_FACTOR;
    if (o->Gravity < 60)
        o->Gravity = 60;

    Vector(0.f, o->Velocity, 0.f, o->Direction);
    Vector(Luminosity * 0.1f, Luminosity * 0.3f, Luminosity * 0.6f, Light);

    for (int j = 0; j < 4; j++)
    {
        CreateParticleFpsChecked(BITMAP_WATERFALL_5, o->Position, o->Angle, Light, 1);
    }

    AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
    return true;
}

// MODEL_STAFF_OF_DESTRUCTION

bool Move_MODEL_DARK_SCREAM_FIRE(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->Type == MODEL_DARK_SCREAM_FIRE)
        {
            o->Scale -= (0.14f) * FPS_ANIMATION_FACTOR;
        }
        if (o->Type == MODEL_DARK_SCREAM)
        {
            o->Scale -= (0.04f) * FPS_ANIMATION_FACTOR;
        }
        if (o->Scale < 0.1f)
        {
            o->Scale = 0.f;
        }

        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 3.f;

        CreateParticleFpsChecked(BITMAP_FLAME, o->Position, o->Angle, o->Light, 8, (o->Scale - 0.4f) * 3.5f);
        if (o->Type == MODEL_DARK_SCREAM)
        {
            CheckClientArrow(o);
        }
    }
    return true;
}

// MODEL_CURSEDTEMPLE_HOLYITEM

static void React_BlizzardWhenSubTypeIs1(auto& Height, auto& Light, auto& Position, auto& o)
{
    o->Position[0] = o->StartPosition[0];
    o->Position[1] = o->StartPosition[1];
    o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (2.f) * FPS_ANIMATION_FACTOR;

    o->StartPosition[0] -= (10.f) * FPS_ANIMATION_FACTOR;

    CreateParticleFpsChecked(BITMAP_FIRE + 2, o->Position, o->Angle, Light, 11, o->Scale);

    o->Light[0] += (0.1f) * FPS_ANIMATION_FACTOR;
    o->Light[1] = o->Light[0];
    o->Light[2] = o->Light[0];
    CreateSprite(BITMAP_SHINY + 1, o->Position, (float)(rand() % 4 + 4) * 0.2f, o->Light, o, (float)(rand() % 360));
    CreateSprite(BITMAP_LIGHT, o->Position, 1.f, o->Light, o, (float)(rand() % 360));

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        Vector(0.24f, 0.28f, 0.8f, Light);
        VectorCopy(o->Position, Position);
        Position[2] += 50.f;
        CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, Light, 11, (float)(rand() % 32 + 80) * 0.025f);

        if (Render::Effects::VisualChance(5))
            CreateEffectFpsChecked(MODEL_ICE_SMALL, Position, o->Angle, o->Light);
    }
}

bool Move_BITMAP_BLIZZARD(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Position;
    float  Height;
    if (o->LifeTime <= 15)
    {
        if (o->SubType == 0)
        {
            o->Position[0] = o->StartPosition[0] + sinf((rand() % 1000) * 0.01f) * 10.f;
            o->Position[1] = o->StartPosition[1] + sinf((rand() % 1000) * 0.01f) * 10.f;
            o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
            o->Gravity -= (2.f) * FPS_ANIMATION_FACTOR;

            o->StartPosition[0] -= (10.f) * FPS_ANIMATION_FACTOR;

            CreateParticleFpsChecked(BITMAP_FIRE + 2, o->Position, o->Angle, Light, 7, o->Scale);

            o->Light[0] += (0.1f) * FPS_ANIMATION_FACTOR;
            o->Light[1] = o->Light[0];
            o->Light[2] = o->Light[0];
            CreateSprite(BITMAP_SHINY + 1, o->Position, (float)(rand() % 4 + 4) * 0.2f, o->Light, o,
                         (float)(rand() % 360));
            CreateSprite(BITMAP_LIGHT, o->Position, 1.f, o->Light, o, (float)(rand() % 360));
        }
        else if (o->SubType == 1)
        {
            React_BlizzardWhenSubTypeIs1(Height, Light, Position, o);
        }
    }
    return true;
}

// BITMAP_SHOTGUN

static void React_BlizzardWhenSubTypeIs0(auto& Height, auto& Light, auto& Position, auto& o)
{
    o->Position[0] = o->StartPosition[0] + sinf((rand() % 1000) * 0.01f) * 10.f;
    o->Position[1] = o->StartPosition[1] + sinf((rand() % 1000) * 0.01f) * 10.f;
    o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (rand() % 5) * FPS_ANIMATION_FACTOR;

    o->StartPosition[0] -= (10.f) * FPS_ANIMATION_FACTOR;

    CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, Light, 0, 1.5f);
    if (Render::Effects::VisualChance(2))
    {
        CreateParticleFpsChecked(BITMAP_ENERGY, o->Position, o->Angle, Light, 1, 0.5f);
    }
    else
    {
        CreateParticleFpsChecked(BITMAP_FIRE + 2, o->Position, o->Angle, Light, 7, o->Scale);
    }

    o->Light[0] += (0.1f) * FPS_ANIMATION_FACTOR;
    o->Light[1] = o->Light[0];
    o->Light[2] = o->Light[0];
    CreateSprite(BITMAP_SHINY + 1, o->Position, (float)(rand() % 4 + 4) * 0.2f, o->Light, o, (float)(rand() % 360));
    CreateSprite(BITMAP_LIGHT, o->Position, 1.f, o->Light, o, (float)(rand() % 360));

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        Vector(0.24f, 0.28f, 0.8f, Light);
        VectorCopy(o->Position, Position);
        Position[2] += 50.f;
        CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, Light, 11, (float)(rand() % 32 + 80) * 0.025f);

        if (Render::Effects::VisualChance(5))
        {
            CreateEffectFpsChecked(MODEL_ICE_SMALL, Position, o->Angle, o->Light);
        }

        CreateEffectFpsChecked(MODEL_BLIZZARD, Position, o->Angle, o->Light, 1, NULL, o->PKKey);

        o->Live = false;
    }
}

bool Move_MODEL_BLIZZARD(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Position;
    float  Height;
    if (o->SubType == 0)
    {
        React_BlizzardWhenSubTypeIs0(Height, Light, Position, o);
    }
    else if (o->SubType == 1)
    {
        o->BlendMeshLight *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);

        if ((int)o->LifeTime == 18 && o->PKKey == 1)
            PlayBuffer(SOUND_SUDDEN_ICE2);
    }
    else if (o->SubType == 2)
    {
        o->Position[0] = o->StartPosition[0] + sinf((rand() % 1000) * 0.01f) * 50.f;
        o->Position[1] = o->StartPosition[1] + sinf((rand() % 1000) * 0.01f) * 50.f;
        o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Gravity -= (rand() % 5) * FPS_ANIMATION_FACTOR;

        o->StartPosition[0] -= (10.f) * FPS_ANIMATION_FACTOR;

        Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        if (o->Position[2] > Height)
        {
            if (Render::Effects::VisualChance(2))
            {
                CreateParticleFpsChecked(BITMAP_FIRE + 2, o->Position, o->Angle, Light, 7, o->Scale);
            }

            o->Light[0] += (0.1f) * FPS_ANIMATION_FACTOR;
            o->Light[1] = o->Light[0];
            o->Light[2] = o->Light[0];
            CreateSprite(BITMAP_SHINY + 1, o->Position, (float)(rand() % 4 + 4) * 0.2f, o->Light, o,
                         (float)(rand() % 360));
            CreateSprite(BITMAP_LIGHT, o->Position, 1.f, o->Light, o, (float)(rand() % 360));
        }
    }
    return true;
}

// MODEL_ARROW_DRILL

bool Move_MODEL_NIGHTWATER_01(OBJECT* o, int index, float Luminosity)
{
    {
        o->Alpha -= (0.04f) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_KNIGHT_PLANCRACK_A

static std::optional<bool> React_Effectflamestrikewhensubtypeis0WhenLifeTimeBefore20AndAlphaBefo(auto& o)
{
    EffectDestructor(o);
    return true;

    return {};
}

static void PrepareFlameStrikePose(auto& pObject, auto& pOwner, auto& pModel, auto& pOwnerModel)
{
    pObject->AnimationFrame = pOwner->AnimationFrame;

    pOwnerModel->BodyScale     = pOwner->Scale;
    pOwnerModel->CurrentAction = pOwner->CurrentAction;
    VectorCopy(pOwner->Angle, pOwnerModel->BodyAngle);
    VectorCopy(pOwner->Position, pOwnerModel->BodyOrigin);

    pModel->BodyScale     = pObject->Scale;
    pModel->CurrentAction = pObject->CurrentAction;
    VectorCopy(pObject->Angle, pModel->BodyAngle);
    VectorCopy(pObject->Position, pModel->BodyOrigin);
    pModel->CurrentAnimation      = pObject->AnimationFrame;
    pModel->CurrentAnimationFrame = (int)pObject->AnimationFrame;
}

static std::optional<bool> React_EffectFlameStrikeWhenSubTypeIs0(auto& o, auto& p)
{
    if ((o->LifeTime < 20 && o->Alpha < 0.1f) || o->Owner == NULL)
    {
        if (const auto result = React_Effectflamestrikewhensubtypeis0WhenLifeTimeBefore20AndAlphaBefo(o))
            return result;
    }
    if (o->LifeTime < 20)
        o->Alpha -= 0.1f * FPS_ANIMATION_FACTOR;
    else if (o->Alpha < 1.0f)
        o->Alpha += 0.1f * FPS_ANIMATION_FACTOR;

    OBJECT* pObject     = o;
    BMD*    pModel      = &Models[pObject->Type];
    OBJECT* pOwner      = pObject->Owner;
    BMD*    pOwnerModel = &Models[pOwner->Type];

    // blur
    float Start_Frame = 5.0f;
    float End_Frame   = 13.0f;

    if (pOwner->AnimationFrame > End_Frame || pObject->AI == 1)
    {
        pObject->AI = 1;
    }
    else if (pOwner->CurrentAction == PLAYER_SKILL_FLAMESTRIKE)
    {
        PrepareFlameStrikePose(pObject, pOwner, pModel, pOwnerModel);

        vec3_t vLight;
        Vector(1.0f, 1.0f, 1.0f, vLight);

        vec3_t StartPos, StartRelative;
        vec3_t EndPos, EndRelative;

        float fOwnerActionSpeed    = pOwnerModel->Actions[pOwnerModel->CurrentAction].PlaySpeed * FPS_ANIMATION_FACTOR;
        float fOwnerSpeedPerFrame  = fOwnerActionSpeed / 10.f;
        float fOwnerAnimationFrame = pOwner->AnimationFrame - fOwnerActionSpeed;

        float fActionSpeed    = pObject->Velocity * FPS_ANIMATION_FACTOR;
        float fSpeedPerFrame  = fActionSpeed / 10.f;
        float fAnimationFrame = pObject->AnimationFrame - fActionSpeed;

        for (int i = 0; i < 10; i++)
        {
            pOwnerModel->Animation(BoneTransform, fOwnerAnimationFrame, (int)fOwnerAnimationFrame - 1,
                                   pOwner->PriorAction, pOwner->Angle, pOwner->HeadAngle, false, false);
            pOwnerModel->RotationPosition(BoneTransform[33], p, p);  // ParentMatrix

            pModel->Animation(BoneTransform, fAnimationFrame, (int)fAnimationFrame - 1, pObject->PriorAction,
                              pObject->Angle, pObject->HeadAngle, true, true);  // BoneTransform

            if (fOwnerAnimationFrame >= Start_Frame && fOwnerAnimationFrame <= End_Frame)
            {
                Vector(0.f, 0.f, 0.f, StartRelative);
                Vector(0.f, 0.f, 0.f, EndRelative);
                pModel->TransformPosition(BoneTransform[9], StartRelative, StartPos, true);
                pModel->TransformPosition(BoneTransform[6], EndRelative, EndPos, true);
                CreateObjectBlur(pObject, StartPos, EndPos, vLight, 2, false, o->m_iAnimation + 1);
                CreateObjectBlur(pObject, StartPos, EndPos, vLight, 2, false, o->m_iAnimation + 2);

                pModel->TransformPosition(BoneTransform[8], StartRelative, StartPos, true);
                pModel->TransformPosition(BoneTransform[5], EndRelative, EndPos, true);
                CreateObjectBlur(pObject, StartPos, EndPos, vLight, 5, false, o->m_iAnimation + 3);
            }

            fOwnerAnimationFrame += fOwnerSpeedPerFrame;
            fAnimationFrame += fSpeedPerFrame;
        }
    }

    return {};
}

bool Move_MODEL_EFFECT_FLAME_STRIKE(OBJECT* o, int index, float Luminosity)
{
    vec3_t p;
    {
        if (o->SubType == 0)
        {
            if (const auto result = React_EffectFlameStrikeWhenSubTypeIs0(o, p))
                return *result;
        }
    }
    return true;
}

// MODEL_1_STREAMBREATHFIRE

bool Move_MODEL_1_STREAMBREATHFIRE(OBJECT* o, int index, float Luminosity)
{
    {
        vec3_t v3Pos;
        VectorCopy(o->Position, v3Pos);

        CreateParticleFpsChecked(BITMAP_WATERFALL_3, v3Pos, o->Angle, o->Light, 11, 0.6f);
        // 연기
        CreateParticleFpsChecked(BITMAP_SMOKE, v3Pos, o->Angle, o->Light, 52, 0.6f);

        if (15 == o->LifeTime)
        {
            const float fForce = 20.0f;

            float  matRotation[3][4];
            vec3_t vPos;
            vec3_t vDir, vDir_;

            Vector(0.0f, -fForce, 0.0f, vDir);
            AngleMatrix(o->Angle, matRotation);

            VectorRotate(vDir, matRotation, vDir_);

            VectorCopy(o->Position, vPos);
            //vPos[2] += 100.f;

            CreateEffectFpsChecked(MODEL_MOONHARVEST_MOON, vPos, vDir_, o->Light, 1, NULL, -1, 0, 0, 0, 0.3f);
        }
    }
    return true;
}

// MODEL_PKFIELD_ASSASSIN_EFFECT_GREEN_HEAD, MODEL_PKFIELD_ASSASSIN_EFFECT_RED_HEAD

bool Move_MODEL_LAVAGIANT_FOOTPRINT_R(OBJECT* o, int index, float Luminosity)
{
    {
        o->Angle[0] += (0.1f) * FPS_ANIMATION_FACTOR;

        o->Alpha -= (0.01f) * FPS_ANIMATION_FACTOR;
        if (o->Alpha <= 0.0f)
            o->Live = false;

        o->Light[0] *= pow(0.93f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= pow(0.93f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= pow(0.93f, FPS_ANIMATION_FACTOR);
    }
    return true;
}

// MODEL_PROJECTILE

bool Move_BITMAP_WATERFALL_4(OBJECT* o, int index, float Luminosity)
{
    {
        vec3_t Temp_Pos;
        BMD*   b = &Models[o->Owner->Type];
        b->TransformByObjectBone(Temp_Pos, o->Owner, o->PKKey);

        o->Timer += (0.1f) * FPS_ANIMATION_FACTOR;
        o->Distance += (2.1f) * FPS_ANIMATION_FACTOR;
        o->Angle[0] += (0.7f) * FPS_ANIMATION_FACTOR;

        o->Light[0] *= pow(0.95f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= pow(0.95f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= pow(0.95f, FPS_ANIMATION_FACTOR);
        //o->Alpha *= pow(0.92f, FPS_ANIMATION_FACTOR);

        vec3_t vPos;
        for (int i = 0; i < 3; i++)
        {
            switch (i)
            {
                case 0:
                    vPos[0] = cosf(o->Timer) * o->Distance + Temp_Pos[0];
                    vPos[1] = Temp_Pos[1];
                    vPos[2] = sinf(o->Timer) * o->Distance + Temp_Pos[2];
                    break;
                case 1:
                    vPos[0] = sinf(o->Timer) * o->Distance + Temp_Pos[0];
                    vPos[1] = cosf(o->Timer) * o->Distance + Temp_Pos[1];
                    vPos[2] = Temp_Pos[2];
                    break;
                case 2:
                    vPos[0] = Temp_Pos[0];
                    vPos[1] = sinf(o->Timer) * o->Distance + Temp_Pos[1];
                    vPos[2] = cosf(o->Timer) * o->Distance + Temp_Pos[2];
                    break;
            }

            CreateSprite(BITMAP_WATERFALL_4, vPos, o->Scale, o->Light, o, o->Angle[0]);
        }
    }
    return true;
}

// MODEL_WOLF_HEAD_EFFECT

static void React_LavaWhenOwnerAfterAnimationFrameAfte(auto& o, auto& vLight, auto& vPos)
{
    Vector(1.0f, 1.0f, 1.0f, vLight);
    float fScale = o->Scale * (rand() % 5 + 18) * 0.1f;
    VectorCopy(o->Position, vPos);
    vPos[2] += (80 - o->LifeTime) * 1.0f * 10.0f - (80 - o->LifeTime) * 3.0f;

    switch (rand() % 3)
    {
        case 0:
            CreateParticleFpsChecked(BITMAP_FIRE_HIK1, vPos, o->Angle, vLight, 0, fScale);
            break;
        case 1:
            CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, vPos, o->Angle, vLight, 4, fScale);
            break;
        case 2:
            CreateParticleFpsChecked(BITMAP_FIRE_HIK3, vPos, o->Angle, vLight, 0, fScale);
            break;
    }

    vec3_t PosL, Angle, outPos, tempPos;
    VectorCopy(vPos, tempPos);
    VectorScale(vLight, 0.5f, vLight);
    for (int i = 0; i < 8; ++i)
    {
        if (i % 2 == 0)
            continue;

        float Matrix[3][4];
        Vector(rand() % 100 - 50, rand() % 100 - 50, 0.0f, PosL);
        Vector((float)(rand() % 90), 0.0f, 45.0f * i, Angle);
        AngleMatrix(Angle, Matrix);
        VectorRotate(PosL, Matrix, outPos);
        VectorAdd(vPos, outPos, vPos);
        vPos[2] = tempPos[2];
        CreateParticleFpsChecked(BITMAP_FIRE_HIK1, vPos, o->Angle, vLight, 5, fScale);

        vec3_t TempPos;
        VectorCopy(vPos, TempPos);
        TempPos[2] = 250.0f;
        CreateParticleFpsChecked(BITMAP_SPARK, TempPos, o->Angle, o->Light, 12, 1.5f);
    }
}

bool Move_BITMAP_LAVA(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->Owner->AnimationFrame > Models[o->Owner->Type].Actions[PLAYER_SKILL_DRAGONLORE].NumAnimationKeys ||
            o->Owner->CurrentAction != PLAYER_SKILL_DRAGONLORE)
        {
            o->Live     = false;
            o->LifeTime = 0;
            return true;
        }
        if (o->Owner->AnimationFrame > 2 && o->Owner->AnimationFrame < 8 && Render::Effects::VisualChance(1))
        {
            BMD*   pModel = &Models[o->Owner->Type];
            vec3_t _StartPos, _EndPos;

            float fDelay          = o->Velocity * 10.0f * FPS_ANIMATION_FACTOR;
            float fActionSpeed    = pModel->Actions[o->Owner->CurrentAction].PlaySpeed;
            float fSpeedPerFrame  = fActionSpeed / fDelay;
            float fAnimationFrame = o->Owner->AnimationFrame - fActionSpeed;

            for (int i = 0; i < fDelay; i++)
            {
                pModel->Animation(BoneTransform, fAnimationFrame, o->Owner->PriorAnimationFrame, o->Owner->PriorAction,
                                  o->Owner->Angle, o->Owner->HeadAngle, false, false);

                pModel->TransformByObjectBone(_StartPos, o->Owner, 36);
                pModel->TransformByObjectBone(_EndPos, o->Owner, 28);

                CreateJointFpsChecked(BITMAP_LAVA, _StartPos, _StartPos, o->Owner->Angle, i, o->Owner, 20.0f);
                CreateJointFpsChecked(BITMAP_LAVA, _EndPos, _EndPos, o->Owner->Angle, 7 + i, o->Owner, 20.0f);
                fAnimationFrame += fSpeedPerFrame;
            }
        }
        vec3_t vLight, vAngle, vPos;
        Vector(1.0f, 1.0f, 1.0f, vLight);
        VectorCopy(o->Owner->Angle, vAngle);

        if (o->Owner->AnimationFrame > 5 && o->LifeTime > 100)
        {
            Vector(1.0f, 0.12f, 0.0f, vLight);
            CreateEffectFpsChecked(MODEL_SHOCKWAVE01, o->Owner->Position, vAngle, vLight, 1, o->Owner, -1, 0, 0, 0,
                                   1.0f);
            o->LifeTime = 95;
        }

        if (o->Owner->AnimationFrame > 5 && o->LifeTime > 80)
        {
            Vector(1.0f, 0.1f, 0.0f, vLight);
            CreateEffectFpsChecked(MODEL_SHOCKWAVE_GROUND01, o->Position, o->Angle, vLight, 1, o, -1, 0, 0, 0, 1.0f);
            o->LifeTime = 80;
        }

        if (o->Owner->AnimationFrame > 5)
        {
            React_LavaWhenOwnerAfterAnimationFrameAfte(o, vLight, vPos);
        }
    }
    return true;
}

// MODEL_DRAGON_LOWER_DUMMY

static std::optional<bool> React_VolcanoOfMonkWhenSubTypeIs1(auto& o)
{
    vec3_t vLight, vPos;
    Vector(1.0f, 1.0f, 1.0f, vLight);
    VectorCopy(o->Position, vPos);
    vPos[2] += (80 - o->LifeTime) * (0.9f + rand() % 5 * 0.1f);
    vPos[2] += o->SubType * 20.0f;
    if (vPos[2] > 400.0f)
    {
        return true;
    }
    float fScale = o->Scale * (rand() % 5 + 8) * 0.19f;
    switch (rand() % 3)
    {
        case 0:
            CreateParticleFpsChecked(BITMAP_FIRE_HIK1, vPos, o->Angle, vLight, 6, fScale);
            break;
        case 1:
            CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, vPos, o->Angle, vLight, 9, fScale);
            break;
        case 2:
            CreateParticleFpsChecked(BITMAP_FIRE_HIK3, vPos, o->Angle, vLight, 6, fScale);
            break;
    }

    if ((int)o->LifeTime == 10)
    {
        for (int i = 0; i < 4; ++i)
        {
            CreateEffectFpsChecked(MODEL_VOLCANO_STONE, o->Position, o->Angle, vLight, 0, o, -1, 0, 0, 0, 1.0f);
        }

        VectorCopy(o->Position, vPos);
        Vector(1.0f, 0.1f, 0.0f, vLight);
        CreateEffectFpsChecked(MODEL_SHOCKWAVE_GROUND01, vPos, o->Angle, vLight, 2, o, -1, 0, 0, 0, 1.0f);
        Vector(1.0f, 1.0f, 1.0f, vLight);
    }
    if (o->LifeTime < 20)
    {
        o->Alpha = o->LifeTime * 0.1f;
    }
    if (o->LifeTime < 30)
    {
        o->BlendMeshLight = o->LifeTime * 0.03f;
    }

    vec3_t Light;
    float  Luminosity = (float)(rand() % 5) * 0.01f;
    Vector(Luminosity + 1.0f, Luminosity + 0.4f, Luminosity + 0.4f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 1, PrimaryTerrainLight);

    return {};
}

bool Move_MODEL_VOLCANO_OF_MONK(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        if (o->SubType == 1)
        {
            if (const auto result = React_VolcanoOfMonkWhenSubTypeIs1(o))
                return *result;
        }
        else if (o->SubType == 2 || o->SubType == 3)
        {
            if (o->Owner == NULL || o->Owner->Live == false)
            {
                o->Live     = 0;
                o->LifeTime = 0;
                return true;
            }

            if ((int)o->LifeTime == 2)
            {
                CreateEffectFpsChecked(MODEL_VOLCANO_OF_MONK, o->Position, o->Angle, o->Light, 1, o, -1, 0, 0, 0, 1.0f);
                o->LifeTime = 0;
                o->Live     = false;
            }
            o->Position[2] = -100.0f;
        }
    }
    return true;
}

// MODEL_VOLCANO_STONE
}
