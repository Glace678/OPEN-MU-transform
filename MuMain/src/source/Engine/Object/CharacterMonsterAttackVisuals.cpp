// Emit model-specific projectiles, beams and impact effects at the original animation ticks.
// Called synchronously by the character pipeline; traversal and random draws retain their original order.
#include "stdafx.h"
#include "Engine/Object/CharacterPipelineInternal.h"
#include "Audio/DSPlaySound.h"
#include "Core/Time/FrameScaling.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Scenes/MainScene.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/w_MapHeaders.h"
#include <array>


void CalcAddPosition(OBJECT* o, float x, float y, float z, vec3_t Position)
{
    float Matrix[3][4];
    AngleMatrix(o->Angle, Matrix);
    vec3_t p;
    Vector(x, y, z, p);
    VectorRotate(p, Matrix, Position);
    VectorAdd(Position, o->Position, Position);
}

vec3_t BossHeadPosition;

namespace
{
struct AttackVisualScratch
{
    CHARACTER* attacker;
    OBJECT* object;
    BMD* model;
    int& boneIndex;
    vec3_t& angle;
    vec3_t& light;
    vec3_t& relative;
    vec3_t& position;
    float& luminosity;
};

bool TryMapAttackVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (gMapManager.InHellas())
    {
        CHARACTER* tc = NULL;
        OBJECT*    to = NULL;

        if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
        {
            tc = &CharactersClient[c->TargetCharacter];
            to = &tc->Object;
        }

        if (AttackEffect_HellasMonster(c, tc, o, to, b) == true)
            return true;
    }
    if (M31HuntingGround::AttackEffectHuntingGroundMonster(c, o, b) == true)
        return true;
    if (battleCastle::AttackEffect_BattleCastleMonster(c, o, b) == true)
        return true;
    if (M33Aida::AttackEffectAidaMonster(c, o, b) == true)
        return true;
    if (M34CryingWolf2nd::AttackEffectCryingWolf2ndMonster(c, o, b) == true)
        return true;
    if (M37Kanturu1st::AttackEffectKanturu1stMonster(c, o, b) == true)
        return true;
    if (M38Kanturu2nd::AttackEffect_Kanturu2nd_Monster(c, o, b) == true)
        return true;
    if (M39Kanturu3rd::AttackEffectKanturu3rdMonster(c, o, b) == true)
        return true;
    if (M34CryWolf1st::AttackEffectCryWolf1stMonster(c, o, b) == true)
        return true;
    if (SEASON3A::CGM3rdChangeUp::Instance().AttackEffectBalgasBarrackMonster(c, o, b))
        return true;
    if (g_CursedTemple->AttackEffectMonster(c, o, b) == true)
        return true;
    if (SEASON3B::GMNewTown::AttackEffectMonster(c, o, b) == true)
        return true;
    if (SEASON3C::GMSwampOfQuiet::AttackEffectMonster(c, o, b) == true)
        return true;

    if (TheMapProcess().AttackEffectMonster(c, o, b) == true)
        return true;
    return false;
}

void RenderMagicSkeleton1MonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (rand_fps_check(2))
        {
            if (c->CheckAttackTime(1))
            {
                CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light, 1);
                c->SetLastAttackEffectTime();
            }
        }
        else
        {
            Vector(o->Position[0] + rand() % 1024 - 512, o->Position[1] + rand() % 1024 - 512, o->Position[2],
                   Position);
            CreateEffect(MODEL_FIRE, Position, o->Angle, o->Light);
            PlayBuffer(SOUND_METEORITE01);
        }
    }
}

void RenderQueenRainerMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(5))
    {
        if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
        {
            CHARACTER* tc = &CharactersClient[c->TargetCharacter];
            OBJECT*    to = &tc->Object;
            for (int i = 0; i < 20; ++i)
            {
                CreateEffect(BITMAP_BLIZZARD, to->Position, to->Angle, Light);
            }
        }

        c->SetLastAttackEffectTime();
    }
}

void RenderOmegaWingMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if (c->Object.CurrentAction == MONSTER01_ATTACK1 || c->Object.CurrentAction == MONSTER01_ATTACK2)
    {
        if (c->CheckAttackTime(5))
        {
            CreateInferno(o->Position);
            CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light);
            c->SetLastAttackEffectTime();
        }
    }
}

void RenderPhantomKnightMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (c->CheckAttackTime(14))
        {
            vec3_t Angle  = {0.0f, 0.0f, 0.0f};
            int    iCount = 36;

            for (int i = 0; i < iCount; ++i)
            {
                //Angle[2] = ( float)i * 10.0f;
                Angle[0] = (float)(rand() % 360);
                Angle[1] = (float)(rand() % 360);
                Angle[2] = (float)(rand() % 360);
                vec3_t Position;
                VectorCopy(o->Position, Position);
                Position[2] += 100.f;
                CreateJoint(BITMAP_JOINT_SPIRIT, Position, Position, Angle, 1, NULL, 60.f, 0, 0);
            }

            c->SetLastAttackEffectTime();
        }
    }
}

void RenderDrakanMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->Object.CurrentAction == MONSTER01_ATTACK1)
    {
        if (c->CheckAttackTime(11))
        {
            CreateInferno(o->Position);
            CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light);

            for (int k = 0; k < 5; ++k)
            {
                Vector(1.f, 0.5f, 0.f, Light);
                VectorCopy(o->Angle, Angle);
                Angle[0] += 45.f;
                VectorCopy(o->Position, Position);
                Position[0] += (float)(rand() % 1001 - 500);
                Position[1] += (float)(rand() % 1001 - 500);
                Position[2] += 500.f;
                VectorCopy(Position, o->StartPosition);
                CreateEffect(MODEL_PIERCING + 1, Position, Angle, Light, 1, o);
            }

            c->SetLastAttackEffectTime();
        }
    }
    else
    {
        if (c->CheckAttackTime(13))
        {
            Vector(1.f, 0.5f, 0.f, Light);
            Vector(-50.f, 100.f, 0.f, p);
            VectorCopy(o->Angle, Angle);
            Angle[0] += 45.f;
            b->TransformPosition(o->BoneTransform[11], p, Position, true);
            VectorCopy(Position, o->StartPosition);
            CreateEffect(MODEL_PIERCING + 1, Position, Angle, Light, 1, o);
            PlayBuffer(SOUND_METEORITE01);
            c->SetLastAttackEffectTime();
        }
        else if (c->CheckAttackTime(9))
        {
            Vector(1.f, 0.5f, 0.f, Light);
            Vector(0.f, 0.f, 0.f, p);
            VectorCopy(o->Angle, Angle);
            Angle[0] += 45.f;
            b->TransformPosition(o->BoneTransform[11], p, Position, true);
            c->SetLastAttackEffectTime();
        }
    }
}

void RenderDarkPhoenixMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (c->CheckAttackTime(2) || c->CheckAttackTime(6))
        {
            vec3_t Angle  = {0.0f, 0.0f, 0.0f};
            int    iCount = 40;
            for (i = 0; i < iCount; ++i)
            {
                //Angle[2] = ( float)i * 10.0f;
                Angle[0] = (float)(rand() % 360);
                Angle[1] = (float)(rand() % 360);
                Angle[2] = (float)(rand() % 360);
                vec3_t Position;
                VectorCopy(o->Position, Position);
                Position[2] += 100.f;
                CreateJoint(BITMAP_JOINT_SPIRIT, Position, Position, Angle, 3, NULL, 50.f, 0, 0);
            }

            c->SetLastAttackEffectTime();
        }
    }
}

void RenderDeathBeamKnightMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if (c->MonsterIndex != MONSTER_DEATH_BEAM_KNIGHT)
    {
        if (c->CheckAttackTime(1))
        {
            //CreateInferno(o->Position);
            CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light);
            c->SetLastAttackEffectTime();
        }

        return;
    }
    if (c->CheckAttackTime(1))
    {
        CreateInferno(o->Position);
        CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light);
        c->SetLastAttackEffectTime();
    }

    if (c->Skill != AT_SKILL_BOSS)
        return;

    if (c->MonsterIndex == MONSTER_DEATH_BEAM_KNIGHT && rand_fps_check(1))
    {
        Vector(o->Position[0] + rand() % 800 - 400, o->Position[1] + rand() % 800 - 400, o->Position[2],
               Position);
        CreateEffect(MODEL_SKILL_BLAST, Position, o->Angle, o->Light);
    }

    if (c->CheckAttackTime(14))
    {
        for (int i = 0; i < 18; i++)
        {
            VectorCopy(o->Angle, Angle);
            Angle[2] += i * 20.f;
            CreateEffect(MODEL_STAFF_OF_DESTRUCTION, o->Position, Angle, o->Light);
        }
        c->SetLastAttackEffectTime();
    }
}

void RenderCursedKingMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (c->CheckAttackTime(1))
        {
            CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light, 1);
            c->SetLastAttackEffectTime();
        }
    }
}

void RenderGoldenSoldierMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        Vector(60.f, -110.f, 0.f, p);
        b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
        CreateEffect(MODEL_ARROW_BOMB, o->Position, o->Angle, o->Light, 0, o);
        if (c->MonsterIndex == MONSTER_IRON_WHEEL)
        {
            vec3_t Angle;
            VectorCopy(o->Angle, Angle);
            Angle[2] += 20.f;
            CreateEffect(MODEL_ARROW_BOMB, o->Position, Angle, o->Light, 0, o);
            Angle[2] -= 40.f;
            CreateEffect(MODEL_ARROW_BOMB, o->Position, Angle, o->Light, 0, o);
        }

        c->SetLastAttackEffectTime();
    }
}

void RenderGoldenTitanMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        CreateInferno(o->Position);
        c->SetLastAttackEffectTime();
    }
    if (!c->CheckAttackTime(14))
        return;
    if (c->MonsterIndex == MONSTER_ZAIKAN && c->Skill == AT_SKILL_BOSS)
    {
        for (i = 0; i < 18; i++)
        {
            VectorCopy(o->Angle, Angle);
            Angle[2] += i * 20.f;
            CreateEffect(MODEL_STAFF_OF_DESTRUCTION, o->Position, Angle, o->Light);
        }
    }
    c->SetLastAttackEffectTime();
}

void RenderHydraMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Luminosity = scratch.luminosity;
    const int attackTime = (int)c->AttackTime;
    if (attackTime % 5 == 1 && c->CheckAttackTime(attackTime))
    {
        Vector(0.f, 0.f, 0.f, p);
        if (63 < b->NumBones)
            b->TransformPosition(o->BoneTransform[63], p, Position, true);
        else
            VectorCopy(o->Position, Position);
        CreateEffect(BITMAP_BOSS_LASER + 1, Position, o->Angle, o->Light);
        c->SetLastAttackEffectTime();
    }

    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (c->CheckAttackTime(1))
        {
            VectorCopy(o->Angle, Angle);
            Angle[2] += 20.f;
            VectorCopy(o->Position, p);
            p[2] += 50.f;
            Luminosity = (15 - c->AttackTime) * 0.1f;
            Vector(Luminosity * 0.3f, Luminosity * 0.6f, Luminosity * 1.f, Light);

            for (int i = 0; i < 9; i++)
            {
                Angle[2] += 40.f;
                CreateEffect(BITMAP_BOSS_LASER, p, Angle, Light);
            }

            c->SetLastAttackEffectTime();
        }
    }
}

void RenderRedDragonMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (c->CheckAttackTime(1))
        {
            Vector(0.f, 0.f, 0.f, p);
            b->TransformPosition(o->BoneTransform[11], p, Position, true);
            Vector(o->Angle[0] - 20.f, o->Angle[1], o->Angle[2] - 30.f, Angle);
            CreateEffect(MODEL_FIRE, Position, Angle, o->Light, 2);
            Vector(o->Angle[0] - 30.f, o->Angle[1], o->Angle[2], Angle);
            CreateEffect(MODEL_FIRE, Position, Angle, o->Light, 2);
            Vector(o->Angle[0] - 20.f, o->Angle[1], o->Angle[2] + 30.f, Angle);
            CreateEffect(MODEL_FIRE, Position, Angle, o->Light, 2);
            PlayBuffer(SOUND_METEORITE01);
            c->SetLastAttackEffectTime();
        }
        if (rand_fps_check(1))
        {
            Vector(o->Position[0] + rand() % 1024 - 512, o->Position[1] + rand() % 1024 - 512, o->Position[2],
                   Position);
            CreateEffect(MODEL_FIRE, Position, o->Angle, o->Light);
            PlayBuffer(SOUND_METEORITE01);
        }
    }
}

void RenderDeathGorgonMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (c->CheckAttackTime(1))
        {
            for (int i = 0; i < 18; i++)
            {
                Vector(0.f, 0.f, i * 20.f, Angle);
                CreateEffect(MODEL_FIRE, o->Position, Angle, o->Light, 1, o);
            }
            PlayBuffer(SOUND_METEORITE01);
            c->SetLastAttackEffectTime();
        }
    }
}

void RenderBalrogMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS)
    {
        if (c->CheckAttackTime(1))
        {
            CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, o->Light);
            CreateEffect(MODEL_CIRCLE_LIGHT, o->Position, o->Angle, o->Light);
            PlayBuffer(SOUND_HELLFIRE);
            c->SetLastAttackEffectTime();
        }

        if (rand_fps_check(1))
        {
            Vector(o->Position[0] + rand() % 1024 - 512, o->Position[1] + rand() % 1024 - 512, o->Position[2],
                   Position);
            CreateEffect(MODEL_FIRE, Position, o->Angle, o->Light);
            PlayBuffer(SOUND_METEORITE01);
        }
    }
}

void RenderMeteoriteTrapMonsterAttack(AttackVisualScratch& scratch)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if ((c->Skill) == AT_SKILL_BOSS && rand_fps_check(1))
    {
        Vector(o->Position[0] + rand() % 1024 - 512, o->Position[1] + rand() % 1024 - 512, o->Position[2],
               Position);
        CreateEffect(MODEL_FIRE, Position, o->Angle, o->Light);
        PlayBuffer(SOUND_METEORITE01);
    }
}

void RenderBahamutMonsterAttack(AttackVisualScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (rand_fps_check(1))
    {
        for (int i = 0; i < 4; i++)
        {
            Vector((float)(rand() % 32 - 16), (float)(rand() % 32 - 16), (float)(rand() % 32 - 16), p);
            b->TransformPosition(o->BoneTransform[2], p, Position, true);
            CreateParticle(BITMAP_BUBBLE, Position, o->Angle, Light);
            CreateParticle(BITMAP_BLOOD + 1, Position, o->Angle, Light);
        }
    }
}

void RenderChaosCastle2EnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& Position = scratch.position;
    if (c->Weapon[0].Type == MODEL_GREAT_REIGN_CROSSBOW)
    {
        if (c->CheckAttackTime(8))
        {
            CreateArrows(c, o, o, 0, 0, 0);
            c->SetLastAttackEffectTime();
        }
    }
    else if (c->Object.CurrentAction == MONSTER01_ATTACK1)
    {
        if (c->CheckAttackTime(15))
        {
            CalcAddPosition(o, -20.f, -90.f, 100.f, Position);
            CreateEffect(BITMAP_BOSS_LASER, Position, o->Angle, Light, 0, o);
            c->SetLastAttackEffectTime();
        }
    }
    else if (c->Object.CurrentAction == MONSTER01_ATTACK2)
    {
        if (c->CheckAttackTime(8))
        {
            if (rand_fps_check(2))
            {
                CreateEffect(MODEL_SKILL_BLAST, to->Position, o->Angle, o->Light, 0, o);
                CreateEffect(MODEL_SKILL_BLAST, to->Position, o->Angle, o->Light, 0, o);
            }
            else
            {
                Vector(0.8f, 0.5f, 0.1f, Light);
                CreateEffect(MODEL_FIRE, to->Position, o->Angle, Light, 6);
                CreateEffect(MODEL_FIRE, to->Position, o->Angle, Light, 6);
            }
            c->SetLastAttackEffectTime();
        }
    }
}

void RenderMagicSkeleton1EnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(14))
    {
        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(o->BoneTransform[33], p, Position, true);
        VectorCopy(o->Angle, Angle);
        CreateEffect(MODEL_PIERCING + 1, Position, Angle, Light, 1);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, Position, Angle, 2, to, 50.f);
        c->SetLastAttackEffectTime();
    }
}

void RenderGiantOgre1EnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(13))
    {
        Vector(1.0f, 1.0f, 1.0f, Light);
        Vector(60.f, 30.f, 0.f, p);
        b->TransformPosition(o->BoneTransform[6], p, Position, true);

        Vector(o->Angle[0], o->Angle[1], o->Angle[2], Angle);
        CreateEffect(MODEL_FIRE, Position, Angle, o->Light, 5);
        c->SetLastAttackEffectTime();
    }
}

void RenderDarkPhoenixEnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(14))
    {
        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(g_fBoneSave[2], p, Position, true);
        /*for ( int i = 0; i < 10; ++i)
    {
        CreateEffect(MODEL_FIRE,Position,o->Angle,o->Light,3,to);
    }*/
        VectorCopy(o->Angle, Angle);
        CreateEffect(MODEL_PIERCING + 1, Position, Angle, Light, 1);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, Position, Angle, 2, to, 50.f);
        c->SetLastAttackEffectTime();
    }
}

void RenderDrakanEnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->Object.CurrentAction == MONSTER01_ATTACK2)
    {
        if (c->CheckAttackTime(13))
        {
            Vector(1.f, 0.5f, 0.f, Light);
            Vector(-50.f, 100.f, 0.f, p);
            VectorCopy(o->Angle, Angle);
            Angle[0] += 45.f;
            b->TransformPosition(o->BoneTransform[11], p, Position, true);
            CreateEffect(MODEL_PIERCING + 1, Position, Angle, Light, 1);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 2, to, 50.f);
            c->SetLastAttackEffectTime();
        }
    }
}

void RenderAlquamosEnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        for (int i = 0; i < 4; ++i)
        {
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, Angle, 7, to, 50.f);
            // CreateJoint(BITMAP_FLARE, Position, Position, Angle, 7, to, 50.f);
        }

        c->SetLastAttackEffectTime();
    }
}

void RenderBeamKnightEnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        for (int i = 0; i < 6; i++)
        {
            int Hand = 0;
            if (i >= 3)
                Hand = 1;
            if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 2, to, 50.f);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 2, to, 10.f);
        }

        for (int i = 0; i < 4; i++)
        {
            int Hand = 0;
            if (i >= 2)
                Hand = 1;
            if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            CreateJoint(BITMAP_JOINT_LASER + 1, Position, to->Position, Angle, 0, to, 50.f);
            CreateParticle(BITMAP_FIRE, Position, o->Angle, o->Light);
        }
    }

    if (c->CheckAttackTime(1))
    {
        PlayBuffer(SOUND_EVIL);
        c->SetLastAttackEffectTime();
    }
}

void RenderVeparEnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        PlayBuffer(SOUND_EVIL);
        c->SetLastAttackEffectTime();
    }

    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        for (int i = 0; i < 4; i++)
        {
            int Hand = 0;
            if (i >= 2)
                Hand = 1;
            Vector(0.f, 0.f, 0.f, Angle);
            if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            CreateJoint(BITMAP_BLUR + 1, Position, to->Position, Angle, 1, to, 50.f);
            CreateJoint(BITMAP_BLUR + 1, Position, to->Position, Angle, 1, to, 10.f);
        }
    }
}

void RenderDevilEnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        PlayBuffer(SOUND_EVIL);
        c->SetLastAttackEffectTime();
    }

    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        for (int i = 0; i < 4; i++)
        {
            int Hand = 0;
            if (i >= 2)
                Hand = 1;
            if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            CreateJoint(BITMAP_JOINT_LASER + 1, Position, to->Position, Angle, 0, to, 50.f);
            CreateParticle(BITMAP_FIRE, Position, o->Angle, o->Light);
        }
    }
}

void RenderCursedKingEnergyBall(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        PlayBuffer(SOUND_THUNDER01);
        c->SetLastAttackEffectTime();
    }

    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        float fAngle = (float)((int)(45.f - (c->AttackTime * 3 + (int)WorldTime / 10)) % 90) + 180.f;

        for (int i = 0; i < 4; i++)
        {
            const int boneIdx = c->Weapon[i % 2].LinkBone;
            if (boneIdx >= 0 && boneIdx < b->NumBones)
                b->TransformPosition(o->BoneTransform[boneIdx], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, fAngle, Angle);
            CreateJoint(BITMAP_JOINT_LASER + 1, Position, to->Position, Angle, 1, to, 50.f);
            CreateParticle(BITMAP_FIRE, Position, o->Angle, o->Light);
            fAngle += 270.f;
        }
    }
}

void RenderMagicSkeleton1Lightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        PlayBuffer(SOUND_THUNDER01);
        c->SetLastAttackEffectTime();
    }
    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        float fAngle = (float)(45.f - (int)(c->AttackTime * 3 + (int)WorldTime / 10) % 90) + 180.f;
        for (int i = 0; i < 4; i++)
        {
            const int boneIdx = c->Weapon[i % 2].LinkBone;
            if (boneIdx >= 0 && boneIdx < b->NumBones)
                b->TransformPosition(o->BoneTransform[boneIdx], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, fAngle, Angle);
            CreateJoint(BITMAP_JOINT_LASER + 1, Position, to->Position, Angle, 1, to, 50.f);
            CreateParticle(BITMAP_FIRE, Position, o->Angle, o->Light);
            fAngle += 270.f;
        }
    }
}

void RenderDarkPhoenixLightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (8 <= c->AttackTime && rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(g_fBoneSave[0], p, Position, true);
        for (int i = 0; i < 4; ++i)
        {
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 0, to, 80.f);
        }
    }
}

void RenderDevilLightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (c->CheckAttackTime(1))
    {
        PlayBuffer(SOUND_EVIL);
        c->SetLastAttackEffectTime();
    }

    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        for (int i = 0; i < 4; i++)
        {
            int Hand = 0;
            if (i >= 2)
                Hand = 1;
            if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            CreateJoint(BITMAP_JOINT_LASER + 1, Position, to->Position, Angle, 0, to, 50.f);
            CreateParticle(BITMAP_FIRE, Position, o->Angle, o->Light);
        }
    }
}

void RenderCursedWizardLightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        for (int i = 0; i < 4; i++)
        {
            int Hand = 0;
            if (i >= 2)
                Hand = 1;
            if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 0, to, 50.f);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 0, to, 10.f);
            CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);
        }
    }
}

void RenderLizardKingLightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& i = scratch.boneIndex;
    auto& Angle = scratch.angle;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        for (int i = 0; i < 6; i++)
        {
            int Hand = 0;
            if (i >= 3)
                Hand = 1;
            if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 2, to, 50.f);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 2, to, 10.f);
        }
    }
}

void RenderPoisonShadowLightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (rand_fps_check(1))
    {
        if (o->Type == MODEL_PLAYER)
        {
            Vector(0.f, 0.f, 0.f, p);
        }
        else
        {
            Vector(0.f, -130.f, 0.f, p);
        }
        if (c->Weapon[0].LinkBone >= 0 && c->Weapon[0].LinkBone < b->NumBones)
            b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
        else
            VectorCopy(o->Position, Position);
        Vector(-60.f, 0.f, o->Angle[2], Angle);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 0, to, 50.f);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 0, to, 10.f);
        CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);
    }
}

void RenderIllusionSorcererSpirit1LightningLightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (rand_fps_check(1))
    {
        Vector(0.f, 0.f, 0.f, p);
        Vector(8.f, 0.f, 0.f, Light);
        if (17 < b->NumBones)
            b->TransformPosition(o->BoneTransform[17], p, Position, true);
        else
            VectorCopy(o->Position, Position);
        Vector(-60.f, 0.f, o->Angle[2], Angle);
        //CreateJoint(BITMAP_JOINT_THUNDER,Position,to->Position,Angle,0,to,50.f);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 21, to, 50.f);
        CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);

        if (41 < b->NumBones)
            b->TransformPosition(o->BoneTransform[41], p, Position, true);
        else
            VectorCopy(o->Position, Position);
        Vector(-60.f, 0.f, o->Angle[2], Angle);
        //CreateJoint(BITMAP_JOINT_THUNDER,Position,to->Position,Angle,0,to,50.f);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 21, to, 50.f);
        CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);
    }
}

void RenderDefaultLightning(AttackVisualScratch& scratch, OBJECT* victim)
{
    auto* c = scratch.attacker;
    auto* o = scratch.object;
    auto* to = victim;
    auto* b = scratch.model;
    auto& Angle = scratch.angle;
    auto& Light = scratch.light;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (rand_fps_check(1))
    {
        if (c->Weapon[0].LinkBone < 0 || c->Weapon[0].LinkBone >= b->NumBones)
            return;

        if (o->Type == MODEL_PLAYER)
        {
            Vector(0.f, 0.f, 0.f, p);
        }
        else
        {
            Vector(0.f, -130.f, 0.f, p);
        }
        b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
        Vector(-60.f, 0.f, o->Angle[2], Angle);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 0, to, 50.f);
        CreateJoint(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 0, to, 10.f);
        CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);
    }
}


template<typename Handler>
struct AttackVisualRoute
{
    int monsterType;
    Handler draw;
};

template<typename Handler, std::size_t Count>
constexpr auto BuildAttackVisualIndex(const AttackVisualRoute<Handler> (&routes)[Count])
{
    std::array<Handler, MAX_MONSTER> index{};
    for (const auto& route : routes)
        index.at(route.monsterType) = route.draw;
    return index;
}

template<typename Handler>
Handler FindAttackVisual(const std::array<Handler, MAX_MONSTER>& index, int monsterType)
{
    if (monsterType < 0 || monsterType >= MAX_MONSTER)
        return nullptr;
    return index[monsterType];
}

using SourceVisualHandler = void (*)(AttackVisualScratch&);
using TargetVisualHandler = void (*)(AttackVisualScratch&, OBJECT*);
constexpr AttackVisualRoute<SourceVisualHandler> kMonsterAttackVisualRoutes[] = {
    {MONSTER_MAGIC_SKELETON_1, RenderMagicSkeleton1MonsterAttack},
    {MONSTER_MAGIC_SKELETON_2, RenderMagicSkeleton1MonsterAttack},
    {MONSTER_MAGIC_SKELETON_3, RenderMagicSkeleton1MonsterAttack},
    {MONSTER_MAGIC_SKELETON_4, RenderMagicSkeleton1MonsterAttack},
    {MONSTER_MAGIC_SKELETON_5, RenderMagicSkeleton1MonsterAttack},
    {MONSTER_MAGIC_SKELETON_6, RenderMagicSkeleton1MonsterAttack},
    {MONSTER_MAGIC_SKELETON_7, RenderMagicSkeleton1MonsterAttack},
    {MONSTER_QUEEN_RAINER, RenderQueenRainerMonsterAttack},
    {MONSTER_OMEGA_WING, RenderOmegaWingMonsterAttack},
    {MONSTER_MEGA_CRUST, RenderOmegaWingMonsterAttack},
    {MONSTER_ALPHA_CRUST, RenderOmegaWingMonsterAttack},
    {MONSTER_PHANTOM_KNIGHT, RenderPhantomKnightMonsterAttack},
    {MONSTER_DRAKAN, RenderDrakanMonsterAttack},
    {MONSTER_GREAT_DRAKAN, RenderDrakanMonsterAttack},
    {MONSTER_DARK_PHOENIX, RenderDarkPhoenixMonsterAttack},
    {MONSTER_DEATH_BEAM_KNIGHT, RenderDeathBeamKnightMonsterAttack},
    {MONSTER_BEAM_KNIGHT, RenderDeathBeamKnightMonsterAttack},
    {MONSTER_CURSED_KING, RenderCursedKingMonsterAttack},
    {MONSTER_GOLDEN_SOLDIER, RenderGoldenSoldierMonsterAttack},
    {MONSTER_IRON_WHEEL, RenderGoldenSoldierMonsterAttack},
    {MONSTER_SOLDIER, RenderGoldenSoldierMonsterAttack},
    {MONSTER_GOLDEN_TITAN, RenderGoldenTitanMonsterAttack},
    {MONSTER_TANTALLOS, RenderGoldenTitanMonsterAttack},
    {MONSTER_ZAIKAN, RenderGoldenTitanMonsterAttack},
    {MONSTER_HYDRA, RenderHydraMonsterAttack},
    {MONSTER_RED_DRAGON, RenderRedDragonMonsterAttack},
    {MONSTER_DEATH_GORGON, RenderDeathGorgonMonsterAttack},
    {MONSTER_BALROG, RenderBalrogMonsterAttack},
    {MONSTER_METAL_BALROG, RenderBalrogMonsterAttack},
    {MONSTER_METEORITE_TRAP, RenderMeteoriteTrapMonsterAttack},
    {MONSTER_BAHAMUT, RenderBahamutMonsterAttack},
};
constexpr auto kMonsterAttackVisualIndex = BuildAttackVisualIndex(kMonsterAttackVisualRoutes);

constexpr AttackVisualRoute<TargetVisualHandler> kEnergyBallVisualRoutes[] = {
    {MONSTER_CHAOS_CASTLE_2, RenderChaosCastle2EnergyBall},
    {MONSTER_CHAOS_CASTLE_4, RenderChaosCastle2EnergyBall},
    {MONSTER_CHAOS_CASTLE_6, RenderChaosCastle2EnergyBall},
    {MONSTER_CHAOS_CASTLE_8, RenderChaosCastle2EnergyBall},
    {MONSTER_CHAOS_CASTLE_10, RenderChaosCastle2EnergyBall},
    {MONSTER_CHAOS_CASTLE_12, RenderChaosCastle2EnergyBall},
    {MONSTER_CHAOS_CASTLE_14, RenderChaosCastle2EnergyBall},
    {MONSTER_MAGIC_SKELETON_1, RenderMagicSkeleton1EnergyBall},
    {MONSTER_MAGIC_SKELETON_2, RenderMagicSkeleton1EnergyBall},
    {MONSTER_MAGIC_SKELETON_3, RenderMagicSkeleton1EnergyBall},
    {MONSTER_MAGIC_SKELETON_4, RenderMagicSkeleton1EnergyBall},
    {MONSTER_MAGIC_SKELETON_5, RenderMagicSkeleton1EnergyBall},
    {MONSTER_MAGIC_SKELETON_6, RenderMagicSkeleton1EnergyBall},
    {MONSTER_MAGIC_SKELETON_7, RenderMagicSkeleton1EnergyBall},
    {MONSTER_GIANT_OGRE_1, RenderGiantOgre1EnergyBall},
    {MONSTER_GIANT_OGRE_2, RenderGiantOgre1EnergyBall},
    {MONSTER_GIANT_OGRE_3, RenderGiantOgre1EnergyBall},
    {MONSTER_GIANT_OGRE_4, RenderGiantOgre1EnergyBall},
    {MONSTER_GIANT_OGRE_5, RenderGiantOgre1EnergyBall},
    {MONSTER_GIANT_OGRE_6, RenderGiantOgre1EnergyBall},
    {MONSTER_GIANT_OGRE_7, RenderGiantOgre1EnergyBall},
    {MONSTER_DARK_PHOENIX, RenderDarkPhoenixEnergyBall},
    {MONSTER_DRAKAN, RenderDrakanEnergyBall},
    {MONSTER_GREAT_DRAKAN, RenderDrakanEnergyBall},
    {MONSTER_ALQUAMOS, RenderAlquamosEnergyBall},
    {MONSTER_BEAM_KNIGHT, RenderBeamKnightEnergyBall},
    {MONSTER_VEPAR, RenderVeparEnergyBall},
    {MONSTER_DEVIL, RenderDevilEnergyBall},
    {MONSTER_CURSED_KING, RenderCursedKingEnergyBall},
};
constexpr auto kEnergyBallVisualIndex = BuildAttackVisualIndex(kEnergyBallVisualRoutes);

constexpr AttackVisualRoute<TargetVisualHandler> kLightningVisualRoutes[] = {
    {MONSTER_MAGIC_SKELETON_1, RenderMagicSkeleton1Lightning},
    {MONSTER_MAGIC_SKELETON_2, RenderMagicSkeleton1Lightning},
    {MONSTER_MAGIC_SKELETON_3, RenderMagicSkeleton1Lightning},
    {MONSTER_MAGIC_SKELETON_4, RenderMagicSkeleton1Lightning},
    {MONSTER_MAGIC_SKELETON_5, RenderMagicSkeleton1Lightning},
    {MONSTER_MAGIC_SKELETON_6, RenderMagicSkeleton1Lightning},
    {MONSTER_MAGIC_SKELETON_7, RenderMagicSkeleton1Lightning},
    {MONSTER_DARK_PHOENIX, RenderDarkPhoenixLightning},
    {MONSTER_DEVIL, RenderDevilLightning},
    {MONSTER_CURSED_WIZARD, RenderCursedWizardLightning},
    {MONSTER_LIZARD_KING, RenderLizardKingLightning},
    {MONSTER_POISON_SHADOW, RenderPoisonShadowLightning},
    {MONSTER_ILLUSION_SORCERER_SPIRIT1_LIGHTNING, RenderIllusionSorcererSpirit1LightningLightning},
    {MONSTER_ILLUSION_SORCERER_SPIRIT2_LIGHTNING, RenderIllusionSorcererSpirit1LightningLightning},
    {MONSTER_ILLUSION_SORCERER_SPIRIT3_LIGHTNING, RenderIllusionSorcererSpirit1LightningLightning},
    {MONSTER_ILLUSION_SORCERER_SPIRIT4_LIGHTNING, RenderIllusionSorcererSpirit1LightningLightning},
    {MONSTER_ILLUSION_SORCERER_SPIRIT5_LIGHTNING, RenderIllusionSorcererSpirit1LightningLightning},
    {MONSTER_ILLUSION_SORCERER_SPIRIT6_LIGHTNING, RenderIllusionSorcererSpirit1LightningLightning},
};
constexpr auto kLightningVisualIndex = BuildAttackVisualIndex(kLightningVisualRoutes);

void RenderTargetedAttackVisual(AttackVisualScratch& scratch, OBJECT* target)
{
    auto* c = scratch.attacker;
    if (c->Skill == AT_SKILL_ENERGYBALL)
    {
        if (const auto handler = FindAttackVisual(kEnergyBallVisualIndex, c->MonsterIndex))
            handler(scratch, target);
    }
    else if ((c->Skill) == AT_SKILL_LIGHTNING || c->Skill == AT_SKILL_LIGHTNING_STR ||
             c->Skill == AT_SKILL_LIGHTNING_STR_MG)
    {
        if (const auto handler = FindAttackVisual(kLightningVisualIndex, c->MonsterIndex))
            handler(scratch, target);
        else
            RenderDefaultLightning(scratch, target);
    }
}
}

void AttackEffect(CHARACTER* c)
{
    if (c == nullptr)
        return;
    OBJECT* o = &c->Object;
    if (o->Type < 0 || o->Type >= MAX_MODELS)
        return;
    BMD*    b = &Models[o->Type];
    int     i;
    vec3_t  Angle, Light;
    vec3_t  p, Position;
    float   Luminosity = (float)(rand() % 6 + 2) * 0.1f;
    Vector(0.f, 0.f, 0.f, p);
    Vector(1.f, 1.f, 1.f, Light);

    if (TryMapAttackVisual(c, o, b))
        return;

    AttackVisualScratch scratch{c, o, b, i, Angle, Light, p, Position, Luminosity};
    if (const auto handler = FindAttackVisual(kMonsterAttackVisualIndex, c->MonsterIndex))
        handler(scratch);

    if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
        RenderTargetedAttackVisual(scratch, &CharactersClient[c->TargetCharacter].Object);
}
