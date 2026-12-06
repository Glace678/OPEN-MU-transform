// 职责：由坐骑动作发出烟尘、波纹和战斗特效。
// 不变量：模拟与显示位姿分开；物种规则和调用顺序保持 25 Hz 基准。
#include "stdafx.h"
#include "GOBoidInternal.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzOpenData.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Audio/DSPlaySound.h"
#include "World/MapInfra/MapManager.h"

namespace mu::boid
{
void EmitFenrirHeavenWave(OBJECT* o, BMD* b, vec3_t Light)
{
    vec3_t Position;
    bool bWave = false;
    vec3_t p     = {120.f, 0.f, 32.f};

    if (o->AnimationFrame > 1.f && o->AnimationFrame < 1.2f)
    {
        b->TransformPosition(BoneTransform[22], p, Position);  // R Hand
        Position[0] += 40.f;
        bWave = true;
    }
    else if (o->AnimationFrame > 4.8f && o->AnimationFrame <= 5.0f)
    {
        b->TransformPosition(BoneTransform[44], p, Position);  // R Foot
        Position[0] += 40.f;
        Position[2] += 700.f;
        bWave = true;
    }

    if (bWave && SimChance(1))
    {
        Vector(Position[0], Position[1], Position[2], p);
        CreateEffect(BITMAP_SHOCK_WAVE, p, o->Angle, Light, 1);

        for (int i = 0; i < SimRandom() % 5 + 5; ++i)
        {
            Vector(Position[0] + (float)(SimRandom() % 50 - 25), Position[1] + (float)(SimRandom() % 50 - 25),
                   Position[2] + (float)(SimRandom() % 16 - 8) - 10, p);
            CreateParticle(BITMAP_SMOKE, p, o->Angle, Light);
        }
    }
}

void EmitHorseHeavenWave(OBJECT* o, BMD* b, vec3_t Light)
{
    vec3_t Position;
    bool bWave = false;
    vec3_t p     = {120.f, 0.f, SimRandom() % 64 - 32.f};

    if (o->AnimationFrame > 1.f && o->AnimationFrame < 1.2f)
    {
        b->TransformPosition(BoneTransform[19], p, Position);
        bWave = true;
    }
    else if (o->AnimationFrame > 1.1f && o->AnimationFrame < 1.4f)
    {
        b->TransformPosition(BoneTransform[25], p, Position);
        bWave = true;
    }
    else if (o->AnimationFrame > 1.3f && o->AnimationFrame < 1.6f)
    {
        b->TransformPosition(BoneTransform[32], p, Position);
        bWave = true;
    }
    else if (o->AnimationFrame > 1.5f && o->AnimationFrame <= 1.8f)
    {
        b->TransformPosition(BoneTransform[38], p, Position);
        bWave = true;
    }

    if (bWave)
    {
        Vector(Position[0] + (float)(SimRandom() % 16 - 8), Position[1] + (float)(SimRandom() % 16 - 8),
               Position[2], p);
        CreateEffect(BITMAP_SHOCK_WAVE, p, o->Angle, Light, 1);

        for (int i = 0; i < SimRandom() % 5 + 5; ++i)
        {
            Vector(Position[0] + (float)(SimRandom() % 50 - 25), Position[1] + (float)(SimRandom() % 50 - 25),
                   Position[2] + (float)(SimRandom() % 16 - 8) - 10, p);
            CreateParticle(BITMAP_SMOKE, p, o->Angle, Light);
        }
    }
}


void EmitMountDust(OBJECT* o, OBJECT* owner, DustSource source)
{
    vec3_t light = {1.f, 1.f, 1.f};
    vec3_t position;
    const auto world = gMapManager.WorldActive;
    if (source == DustSource::Pegasus)
    {
        if (!SimChance(2) || world == WD_10HEAVEN || g_Direction.m_CKanturu.IsMayaScene())
            return;
    }
    else if (!SimChance(source == DustSource::Fenrir ? 3 : 2) || gMapManager.InHellas())
        return;
    if (g_isCharacterBuff(owner, eBuff_Cloaking))
        return;

    Vector(o->Position[0] + static_cast<float>(SimRandom() % 64 - 32),
           o->Position[1] + static_cast<float>(SimRandom() % 64 - 32),
           o->Position[2] + static_cast<float>(SimRandom() % 32 - 16), position);
    if (world == WD_2DEVIAS)
        CreateParticle(BITMAP_SMOKE, position, o->Angle, light);
    else if (world != WD_10HEAVEN && !g_Direction.m_CKanturu.IsMayaScene())
        CreateParticle(BITMAP_SMOKE + 1, position, o->Angle, light);
}

void EmitFenrirFeet(OBJECT* o, OBJECT* owner, BMD* b)
{
    vec3_t light = {1.f, 1.f, 1.f};
    if (gMapManager.WorldActive == WD_10HEAVEN)
        EmitFenrirHeavenWave(o, b, light);
    else
        EmitMountDust(o, owner, DustSource::Fenrir);
}

void EmitHorseFeet(OBJECT* o, OBJECT* owner, BMD* b)
{
    vec3_t light = {1.f, 1.f, 1.f};
    if (gMapManager.WorldActive == WD_10HEAVEN || g_Direction.m_CKanturu.IsMayaScene())
        EmitHorseHeavenWave(o, b, light);
    else
        EmitMountDust(o, owner, DustSource::Horse);
}

void EmitHorseBreath(OBJECT* o, OBJECT* owner, BMD* b)
{
    if (g_isCharacterBuff(owner, eBuff_Cloaking) || !SimChance(3))
        return;

    vec3_t offset = {50.f, -4.f, 0.f};
    vec3_t position;
    b->TransformPosition(BoneTransform[27], offset, position);
    const int world = gMapManager.WorldActive;
    const int particle = world == WD_7ATLANSE || world == WD_67DOPPLEGANGER3 ? BITMAP_BUBBLE : BITMAP_SMOKE;
    CreateParticle(particle, position, o->Angle, o->Light);
}

void EmitHorseAttack(OBJECT* o, BMD* b)
{
    if (o->CurrentAction != 3)
        return;

    vec3_t first = {60.f, 0.f, 0.f};
    vec3_t second = {};
    vec3_t light = {1.f, 1.f, 1.f};
    vec3_t p1, p2;
    b->TransformPosition(BoneTransform[9], first, p1);
    b->TransformPosition(BoneTransform[9], second, p2);
    CreateBlur(Hero, p1, p2, light, 0);
    RenderDarkHorseSkill(o, b);
}

void EmitHorseExtState(OBJECT* o, OBJECT* owner)
{
    if (owner->ExtState != 1)
    {
        owner->ExtState = 0;
        return;
    }

    vec3_t offset = {0.f, 50.f, 0.f};
    vec3_t angle = {};
    float matrix[3][4];
    for (int slot = 0; slot < 4; ++slot)
    {
        vec3_t position;
        angle[2] += 90.f;
        AngleMatrix(angle, matrix);
        VectorRotate(offset, matrix, position);
        VectorAdd(position, o->Position, position);
        for (int flare = 0; flare < 3; ++flare)
            CreateJoint(BITMAP_FLARE, position, position, angle, 0, o, 40, 2);
    }
    owner->ExtState = 0;
}

void EmitHelperSparks(OBJECT* o, OBJECT* owner)
{
    if (g_isCharacterBuff(owner, eBuff_Cloaking) || !SimChance(1))
        return;

    vec3_t light = {0.4f, 0.4f, 0.4f};
    for (int spark = 0; spark < 4; ++spark)
    {
        vec3_t position;
        Vector(static_cast<float>(SimRandom() % 16 - 8), static_cast<float>(SimRandom() % 16 - 8),
               static_cast<float>(SimRandom() % 16 - 8), position);
        VectorAdd(position, o->Position, position);
        CreateParticle(BITMAP_SPARK, position, o->Angle, light, 1);
    }
}
}

constexpr float HorseEffectInterval = 10 * (1000.f / 25.f);  // every 10 frames on a 25fps basis (400 ms)

void RenderDarkHorseSkill(OBJECT* o, BMD* b)
{
    if (o == NULL)
        return;
    if (b == NULL)
        return;

    // The weapon level is misused here to count how many frames have been rendered
    // for this effect...
    o->WeaponLevel++;

    if (o->LastHorseWaveEffect < WorldTime - HorseEffectInterval)
    {
        CreateEffect(BITMAP_SHOCK_WAVE, o->Position, o->Angle, o->Light);
        o->LastHorseWaveEffect = WorldTime;
    }

    if (o->AnimationFrame >= 8.f && o->AnimationFrame <= 9.5f)
    {
        if (mu::boid::SimChance(2))
        {
            float  Matrix[3][4];
            vec3_t Angle, p, Position;
            Vector(0.f, 150.f * (o->WeaponLevel / 2) * FPS_ANIMATION_FACTOR, 0.f, p);
            Vector(0.f, 0.f, (float)(mu::boid::SimRandom() % 360), Angle);
            for (int i = 0; i < 6; ++i)
            {
                Angle[2] += 60.f;
                AngleMatrix(Angle, Matrix);
                VectorRotate(p, Matrix, Position);
                VectorAdd(o->Position, Position, Position);

                CreateEffect(MODEL_GROUND_STONE + mu::boid::SimRandom() % 2, Position, o->Angle, o->Light);
            }
        }
        EarthQuake = (mu::boid::SimRandom() % 3 - 3) * 0.7f;
    }
    else if (o->WeaponLevel == (BYTE)(19.f / FPS_ANIMATION_FACTOR))
    {
        CreateEffect(MODEL_SKILL_FURY_STRIKE, o->Position, o->Angle, o->Light, 0, o, -1, 0, 2);
        o->WeaponLevel = -3;
    }
}

void RenderSkillEarthQuake(CHARACTER* c, OBJECT* o, BMD* b, int iMaxSkill)
{
    if (c == NULL)
        return;
    if (o == NULL)
        return;
    if (b == NULL)
        return;
    if (c->TargetCharacter < 0 || c->TargetCharacter >= MAX_CHARACTERS_CLIENT)
        return;

    float   Matrix[3][4];
    vec3_t  Angle, p, Position;
    OBJECT& TargetO = CharactersClient[c->TargetCharacter].Object;

    o->WeaponLevel++;

    //if ( o->WeaponLevel >= 6 && o->WeaponLevel <= 8 )
    if (o->WeaponLevel == iMaxSkill - 2 || o->WeaponLevel == iMaxSkill - 1 || o->WeaponLevel == iMaxSkill - 0)
    {
        Vector(0.f, 40.f * (o->WeaponLevel / 2) * FPS_ANIMATION_FACTOR, 0.f, p);
        Vector(0.f, 0.f, (float)(mu::boid::SimRandom() % 360), Angle);
        for (int i = 0; i < 6; ++i)
        {
            Angle[2] += 60.f;
            AngleMatrix(Angle, Matrix);
            VectorRotate(p, Matrix, Position);
            VectorAdd(TargetO.Position, Position, Position);

            int iCurrentStone = MODEL_GROUND_STONE;

            CreateEffect(iCurrentStone + 1, Position, TargetO.Angle, TargetO.Light);
        }
    }

    if (o->WeaponLevel == iMaxSkill - 1)
    {
        EarthQuake = (mu::boid::SimRandom() % 3 - 3) * 0.7f;
        CreateEffect(MODEL_SKILL_FURY_STRIKE, TargetO.Position, TargetO.Angle, TargetO.Light, 0, o, -1, 0, 2);
    }

    if (o->WeaponLevel > iMaxSkill)
    {
        o->WeaponLevel = 0;
    }
}

