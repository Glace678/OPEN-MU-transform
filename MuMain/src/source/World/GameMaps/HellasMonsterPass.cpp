// Purpose: Kalima creature mesh and visual passes.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Kalima map hooks, creature models and water state.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "UI/Legacy/UIWindows.h"
#include "Core/Time/FrameScaling.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Render/Terrain/CSWaterTerrain.h"
#include "Audio/DSPlaySound.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Camera/CameraProjection.h"
#include "I18N/All.h"
#include "World/GameMaps/HellasRuntime.h"

using hellas::detail::runtime;

bool RenderHellasMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    vec3_t Position, Light, p;
    float  Luminosity;
    int    i;

    switch (o->Type)
    {
        case MODEL_WARCRAFT:
            return true;

        case MODEL_DEATH_ANGEL:
            Vector(0.f, 0.f, 0.f, p);

            if (o->CurrentAction != MONSTER01_DIE)
            {
                Luminosity = 0.f;
                for (i = 0; i < 5; ++i)
                {
                    Luminosity += 1 / 4.f;
                    Vector(Luminosity * 0.1f, Luminosity * 0.4f, Luminosity, Light);

                    b->TransformPosition(o->BoneTransform[i + 74], p, Position, true);
                    CreateSprite(BITMAP_LIGHT, Position, 1.5f - (0.2f * i), Light, o, WorldTime);
                    CreateSprite(BITMAP_LIGHT, Position, 1.5f - (0.2f * i), Light, o, WorldTime);
                    if (rand_fps_check(2))
                    {
                        CreateParticle(BITMAP_BUBBLE, Position, o->Angle, Light, 1);
                    }

                    b->TransformPosition(o->BoneTransform[i + 62], p, Position, true);
                    CreateSprite(BITMAP_LIGHT, Position, 1.5f - (0.2f * i), Light, o, WorldTime);
                    CreateSprite(BITMAP_LIGHT, Position, 1.5f - (0.2f * i), Light, o, WorldTime);
                    if (rand_fps_check(2))
                    {
                        CreateParticle(BITMAP_BUBBLE, Position, o->Angle, Light, 1);
                    }
                }

                Vector(2.f, 2.f, 0.f, p);
                Vector(o->BlendMeshLight, o->BlendMeshLight, o->BlendMeshLight, Light);
                b->TransformPosition(o->BoneTransform[8], p, Position, true);
                CreateSprite(BITMAP_ENERGY, Position, 0.2f, Light, o, 0.f);
                Vector(o->BlendMeshLight * 0.1f, o->BlendMeshLight * 0.1f, o->BlendMeshLight, Light);
                CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, 0.f);

                Vector(0.f, 0.f, 0.f, p);
                b->TransformPosition(o->BoneTransform[22], p, Position, true);
                CreateSprite(BITMAP_ENERGY, Position, 0.2f, Light, o, 0.f);
                Vector(o->BlendMeshLight * 0.1f, o->BlendMeshLight * 0.1f, o->BlendMeshLight, Light);
                CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, 0.f);

                b->TransformPosition(o->BoneTransform[15], p, Position, true);
                CreateSprite(BITMAP_ENERGY, Position, 0.2f, Light, o, 0.f);
                Vector(o->BlendMeshLight * 0.1f, o->BlendMeshLight * 0.1f, o->BlendMeshLight, Light);
                CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, 0.f);
            }

            Luminosity = sinf(WorldTime * 0.001f) * 0.2f + 0.4f;
            for (i = 0; i < 5; ++i)
            {
                Vector(Luminosity * 0.1f, Luminosity * 0.4f, Luminosity, Light);

                b->TransformPosition(o->BoneTransform[i + 51], p, Position, true);
                CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o, WorldTime);

                b->TransformPosition(o->BoneTransform[i + 29], p, Position, true);
                CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o, WorldTime);
            }
            return true;

        case MODEL_ILLUSION_OF_KUNDUN:

            if (o->CurrentAction == MONSTER01_DIE)
            {
                c->Weapon[1].Type  = -1;
                c->Weapon[1].Level = -1;
            }
            else
            {
                // Eyes
                Luminosity = (float)sin(WorldTime * 0.003f) * 0.2f + 0.8f;
                Vector(0, 0, 0, p);
                Vector(Luminosity * 1.0f, Luminosity * 0.0f, Luminosity * 0.0f, Light);
                b->TransformPosition(o->BoneTransform[8], p, Position, true);
                CreateSprite(BITMAP_ENERGY, Position, 0.4f, Light, o, 0.f);

                Vector(0, 0, 0, p);
                Vector(Luminosity * 1.0f, Luminosity * 0.0f, Luminosity * 0.0f, Light);
                b->TransformPosition(o->BoneTransform[9], p, Position, true);
                CreateSprite(BITMAP_ENERGY, Position, 0.4f, Light, o, 0.f);

                Vector(0, 0, 0, p);
                {
                    Vector(1.f, 1.f, 1.f, Light);
                    b->TransformPosition(o->BoneTransform[100], p, Position, true);
                    float fRoar = 1.0f;
                    if (o->CurrentAction == MONSTER01_SHOCK)
                    {
                        if (o->AnimationFrame > 10.0f && o->PKKey > 10)
                            o->PKKey -= 1;
                        else if (o->AnimationFrame > 4.0f)
                            o->PKKey += 1;
                        else
                            o->PKKey = 10;

                        fRoar = o->PKKey * 0.15f;
                        if (o->AnimationFrame > 4.0f && o->AnimationFrame < 6.0f)
                        {
                            if (o->AnimationFrame < 5.0f)
                                o->Skill += 3;
                            else if (o->Skill > 3)
                                o->Skill -= 3;
                            fRoar += o->Skill * 0.15f;
                        }
                        else if (o->AnimationFrame > 8.0f && o->AnimationFrame < 10.0f)
                        {
                            if (o->AnimationFrame < 9.0f)
                                o->Skill += 3;
                            else if (o->Skill > 3)
                                o->Skill -= 3;
                            fRoar += o->Skill * 0.15f;
                        }
                        else
                        {
                            o->Skill = 0;
                        }
                        CreateSprite(BITMAP_FLARE_BLUE, Position, (1.2f + (sinf(WorldTime * 0.001f) * 0.3f)), Light, o,
                                     0.f);
                        CreateSprite(BITMAP_FLARE_RED, Position, (1.2f + (sinf(WorldTime * 0.001f) * 0.3f)) * fRoar,
                                     Light, o, 0.f);
                    }
                    else
                    {
                        o->PKKey = 0;
                        fRoar    = 1.0f;
                        CreateSprite(BITMAP_FLARE_BLUE, Position, (1.2f + (sinf(WorldTime * 0.001f) * 0.3f)), Light, o,
                                     0.f);
                    }
                    if (rand_fps_check(2))
                    {
                        CreateParticle(BITMAP_SMOKE, Position, o->Angle, Light, 13, fRoar);
                    }
                }

                if (o->CurrentAction == MONSTER01_SHOCK)
                {
                    if (o->AnimationFrame < 2.0f)
                    {
                        if ((int)o->LifeTime != 100)
                        {
                            o->LifeTime = 100;

                            PlayBuffer(SOUND_KUNDUN_ROAR);
                        }
                    }
                    if ((int)o->LifeTime == 100 && o->AnimationFrame > 4.0f)
                    {
                        o->LifeTime = 101;
                        if (gMapManager.InHellas())
                        {
                            AddWaterWave((c->PositionX), (c->PositionY), 2, 2000);
                        }
                    }
                    if (o->AnimationFrame > 3.0f)
                    {
                        EarthQuake = (float)(rand() % 8 - 8) * 0.2f;
                    }
                    if (gMapManager.InHellas() && o->AnimationFrame > 3.0f && o->AnimationFrame < 14.0f)
                    {
                        vec3_t Position, Light;
                        Vector(0.3f, 0.8f, 1.f, Light);
                        vec3_t Angle = {0.f, 0.f, 0.f};
                        for (int i = 0; i < 2; ++i)
                        {
                            auto fAngle    = float(rand() % 360);
                            auto fDistance = float(rand() % 600 + 200);
                            Position[0]    = o->Position[0] + sinf(fAngle) * fDistance;
                            Position[1]    = o->Position[1] + cosf(fAngle) * fDistance;
                            Position[2]    = o->Position[2] + 800.f;
                            CreateEffectFpsChecked(9, Position, Angle, Light);
                        }
                    }
                }
                if (o->CurrentAction == MONSTER01_ATTACK1)
                {
                    if (o->AnimationFrame < 2.0f)
                    {
                        o->LifeTime = 100;
                    }
                    if ((int)o->LifeTime == 100 && o->AnimationFrame > 3.0f)
                    {
                        o->LifeTime = 101;
                        vec3_t Position;
                        b->TransformPosition(o->BoneTransform[49], p, Position, true);
                        float fHeight = Position[2];
                        Vector(o->Position[0], o->Position[1], fHeight, Position);
                        CreateEffectFpsChecked(MODEL_CUNDUN_SKILL, Position, o->Angle, o->Light, 0);
                    }
                }
                if (o->CurrentAction == MONSTER01_ATTACK2)
                {
                    if (o->AnimationFrame < 2.0f)
                    {
                        o->LifeTime = 100;
                    }
                    if ((int)o->LifeTime == 100 && o->AnimationFrame > 5.0f)
                    {
                        o->LifeTime = 101;

                        vec3_t Position;
                        Vector(0.f, 0.f, 0.f, p);
                        b->TransformPosition(o->BoneTransform[49], p, Position, true);
                        Position[2] = 400;
                        CreateEffectFpsChecked(MODEL_CUNDUN_SKILL, Position, o->Angle, o->Light, 1);
                    }
                    if ((int)o->LifeTime == 101 && o->AnimationFrame > 6.0f)
                    {
                        o->LifeTime = 102;

                        vec3_t Position, Angle;
                        Vector(0.f, 0.f, 0.f, p);
                        b->TransformPosition(o->BoneTransform[49], p, Position, true);
                        Position[2] = 400;
                        Angle[0]    = 0;
                        Angle[1]    = 0;

                        for (i = 0; i < 24; ++i)
                        {
                            Angle[2] = (float)(i * 30);
                            CreateJointFpsChecked(BITMAP_JOINT_SPIRIT2, Position, Position, Angle, 14, NULL, 100.f, 0,
                                                  0);
                        }
                        if (gMapManager.InHellas())
                        {
                            AddWaterWave((c->PositionX), (c->PositionY), 2, 2000);
                        }
                    }
                    if ((int)o->LifeTime == 102 && o->AnimationFrame > 9.0f)
                    {
                        o->LifeTime = 103;
                        if (gMapManager.InHellas())
                        {
                            AddWaterWave((c->PositionX), (c->PositionY), 2, 2000);
                        }
                    }
                    if (o->AnimationFrame > 6.0f)
                    {
                        EarthQuake = (float)(rand() % 16 - 16) * 0.1f;
                    }
                }
            }
            return true;

        case MODEL_BLOOD_SOLDIER:
            if (o->CurrentAction != MONSTER01_DIE)
            {
                Luminosity = (float)sin(WorldTime * 0.003f) * 0.2f + 0.8f;
                Vector(20.f, 30.f, -7.f, p);
                Vector(Luminosity * 1.0f, Luminosity * 0.9f, Luminosity * 0.9f, Light);
                b->TransformPosition(o->BoneTransform[6], p, Position, true);
                CreateSprite(BITMAP_ENERGY, Position, 0.2f, Light, o, 0.f);
                Vector(Luminosity * 1.0f, Luminosity * 0.3f, Luminosity * 0.1f, Light);
                CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, 0.f);

                Vector(20.f, 30.f, 7.f, p);
                Vector(Luminosity * 1.0f, Luminosity * 0.9f, Luminosity * 0.9f, Light);
                b->TransformPosition(o->BoneTransform[6], p, Position, true);
                CreateSprite(BITMAP_ENERGY, Position, 0.2f, Light, o, 0.f);
                Vector(Luminosity * 1.0f, Luminosity * 0.3f, Luminosity * 0.1f, Light);
                CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, 0.f);

                Vector(0.f, 0.f, 7.f, p);
                Vector(Luminosity * 1.0f, Luminosity * 0.9f, Luminosity * 0.9f, Light);
                b->TransformPosition(o->BoneTransform[13], p, Position, true);
                CreateSprite(BITMAP_ENERGY, Position, 0.1f, Light, o, 0.f);
                Vector(Luminosity * 1.0f, Luminosity * 0.5f, Luminosity * 0.1f, Light);
                CreateSprite(BITMAP_SHINY + 1, Position, 0.7f, Light, o, 0.f);

                Vector(0.f, 0.f, -7.f, p);
                Vector(Luminosity * 1.0f, Luminosity * 0.9f, Luminosity * 0.9f, Light);
                b->TransformPosition(o->BoneTransform[19], p, Position, true);
                CreateSprite(BITMAP_ENERGY, Position, 0.1f, Light, o, 0.f);
                Vector(Luminosity * 1.0f, Luminosity * 0.5f, Luminosity * 0.1f, Light);
                CreateSprite(BITMAP_SHINY + 1, Position, 0.7f, Light, o, 0.f);

                Vector(Luminosity * 1.0f, Luminosity * 0.8f, Luminosity * 0.8f, Light);
                Vector(0, 0, 0, p);
                b->TransformPosition(o->BoneTransform[23], p, Position, true);
                CreateSprite(BITMAP_LIGHT, Position, 3, Light, o, 0.f);
                Vector(-30, -25, 0, p);
                b->TransformPosition(o->BoneTransform[25], p, Position, true);
                CreateSprite(BITMAP_LIGHT, Position, 2.5f, Light, o, 0.f);
                Vector(0, 0, 0, p);
                b->TransformPosition(o->BoneTransform[31], p, Position, true);
                CreateSprite(BITMAP_LIGHT, Position, 3, Light, o, 0.f);
                Vector(30, 25, 0, p);
                b->TransformPosition(o->BoneTransform[33], p, Position, true);
                CreateSprite(BITMAP_LIGHT, Position, 2.5f, Light, o, 0.f);
            }
            return true;

        case MODEL_AEGIS:
            if (o->CurrentAction != MONSTER01_DIE)
            {
                Luminosity = (float)sin(WorldTime * 0.005f) * 0.15f + 0.85f;
                Vector(4.f, 0.f, 5.f, p);
                Vector(Luminosity * 1.0f, Luminosity * 1.0f, Luminosity * 1.0f, Light);
                b->TransformPosition(o->BoneTransform[9], p, Position, true);
                CreateSprite(BITMAP_ENERGY, Position, 0.1f, Light, o, 0.f);
                Vector(Luminosity * 0.3f, Luminosity * 0.6f, Luminosity * 1.f, Light);
                CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, 0.f);

                Vector(4.f, 0.f, 5.f, p);
                Vector(Luminosity * 1.0f, Luminosity * 1.0f, Luminosity * 1.0f, Light);
                b->TransformPosition(o->BoneTransform[10], p, Position, true);
                CreateSprite(BITMAP_ENERGY, Position, 0.1f, Light, o, 0.f);
                Vector(Luminosity * 0.3f, Luminosity * 0.6f, Luminosity * 1.f, Light);
                CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, 0.f);

                Vector(0, 0, 0, p);
                Vector(0.7f, 0.6f, 1, Light);
                b->TransformPosition(o->BoneTransform[3], p, Position, true);
                CreateSprite(BITMAP_LIGHT, Position, 1.7f, Light, o, 0.f);
                CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, (float)(rand() % 360));
                b->TransformPosition(o->BoneTransform[4], p, Position, true);
                CreateSprite(BITMAP_LIGHT, Position, 1.7f, Light, o, 0.f);
                CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, (float)(rand() % 360));

                vec3_t pos1, pos2;
                Vector(0, 0, 0, p);
                if (o->CurrentAction == MONSTER01_ATTACK1)
                {
                    for (i = 10; i < 16; ++i)
                    {
                        b->TransformPosition(o->BoneTransform[i], p, pos1, true);
                        b->TransformPosition(o->BoneTransform[i + 1], p, pos2, true);
                        CreateJointFpsChecked(BITMAP_JOINT_THUNDER, pos1, pos2, o->Angle, 7, NULL, 30.f);
                    }
                    for (i = 31; i < 37; ++i)
                    {
                        b->TransformPosition(o->BoneTransform[i], p, pos1, true);
                        b->TransformPosition(o->BoneTransform[i + 1], p, pos2, true);
                        CreateJointFpsChecked(BITMAP_JOINT_THUNDER, pos1, pos2, o->Angle, 7, NULL, 30.f);
                    }
                }
            }
            return true;

        case MODEL_DEATH_CENTURION:
            if (o->CurrentAction != MONSTER01_DIE)
            {
                Vector(0.f, 0.f, 30.f, p);

                if (c->MonsterIndex == MONSTER_DEATH_CENTURION_1)
                {
                    Vector(1.f, 0.f, 0.f, Light);
                    b->TransformPosition(o->BoneTransform[0], p, Position, true);
                    CreateSprite(BITMAP_FLARE_BLUE, Position, 2.f + (sinf(WorldTime * 0.001f) * 0.3f), Light, o, 0.f);

                    if (rand_fps_check(2))
                    {
                        CreateParticle(BITMAP_SMOKE, Position, o->Angle, Light, 13);
                    }
                }
                else
                {
                    Vector(1.f, 1.f, 1.f, Light);
                    b->TransformPosition(o->BoneTransform[0], p, Position, true);
                    CreateSprite(BITMAP_FLARE_BLUE, Position, 1.2f + (sinf(WorldTime * 0.001f) * 0.3f), Light, o, 0.f);
                }

                Vector(5.f, 0.f, 0.f, p);
                Vector(1.f, 1.f, 1.f, Light);
                b->TransformPosition(o->BoneTransform[28], p, Position, true);
                CreateSprite(BITMAP_LIGHT, Position, 0.3f + (sinf(WorldTime * 0.001f) * 0.2f), Light, o, 0.f);
                b->TransformPosition(o->BoneTransform[29], p, Position, true);
                CreateSprite(BITMAP_LIGHT, Position, 0.3f + (sinf(WorldTime * 0.001f) * 0.2f), Light, o, 0.f);
            }
            else
            {
                c->Weapon[0].Type = -1;
                c->Weapon[1].Type = -1;
            }
            return true;

        case MODEL_NECRON:
            if (o->CurrentAction != MONSTER01_DIE)
            {
                vec3_t pos;
                vec3_t Angle;

                Vector(5.f, 0.f, 0.f, p);
                Vector(1.f, 1.f, 1.f, Light);
                VectorCopy(o->Angle, Angle);
                b->TransformPosition(o->BoneTransform[9], p, Position, true);
                CreateSprite(BITMAP_LIGHT, Position, 0.3f + (sinf(WorldTime * 0.001f) * 0.2f), Light, o, 0.f);
                b->TransformPosition(o->BoneTransform[10], p, Position, true);
                CreateSprite(BITMAP_LIGHT, Position, 0.3f + (sinf(WorldTime * 0.001f) * 0.2f), Light, o, 0.f);

                Vector(0.f, 0.f, 0.f, p);
                Luminosity = (float)sin(WorldTime * 0.002f) * 0.3f + 0.6f;

                if (o->CurrentAction == MONSTER01_ATTACK2)
                {
                    Vector(Luminosity * 0.1f, Luminosity, Luminosity * 0.1f, Light);
                }
                else
                {
                    Vector(Luminosity, Luminosity, Luminosity, Light);
                }
                b->TransformPosition(o->BoneTransform[60], p, pos, true);
                CreateSprite(BITMAP_ENERGY, pos, 0.5f + (Luminosity * 0.2f), Light, o, WorldTime * 0.1f);
                CreateSprite(BITMAP_ENERGY, pos, 0.5f + (Luminosity * 0.2f), Light, o, -WorldTime * 0.1f);
                CreateParticleFpsChecked(BITMAP_LIGHT, pos, o->Angle, Light, 0, 1.1f);

                Vector(0.1f, 0.4f, 1.f, Light);
                CreateSprite(BITMAP_LIGHT, Position, 1.f, Light, o, 0.f);

                Vector(0.1f, 0.3f, 1.f, Light);
                for (i = 0; i < 5; ++i)
                {
                    b->TransformPosition(o->BoneTransform[63 + i], p, Position, true);
                    CreateSprite(BITMAP_LIGHT, Position, 0.5f + (sinf(WorldTime * 0.001f) * 0.2f), Light, o, 0.f);

                    if ((o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2) &&
                        rand_fps_check(50))
                    {
                        Angle[0] = (float)(rand() % 360);
                        Angle[2] = (float)(rand() % 360);
                        CreateJoint(BITMAP_FLARE + 1, Position, pos, Angle, 5, NULL, 20.f);
                    }
                }
            }
            return true;

        case MODEL_SHRIKER:
            if (o->CurrentAction != MONSTER01_DIE)
            {
                vec3_t Pos1, Pos2;
                Luminosity = (float)sin(WorldTime * 0.003f) * 0.2f + 0.8f;
                Vector(0, 0, 0, p);
                b->TransformPosition(o->BoneTransform[33], p, Pos1, true);
                b->TransformPosition(o->BoneTransform[34], p, Pos2, true);
                if (o->SubType == 9)
                {
                    Vector(Luminosity * 1.0f, Luminosity * 0.9f, Luminosity * 0.9f, Light);
                }
                else
                {
                    Vector(Luminosity * 0.0f, Luminosity * 0.9f, Luminosity * 1.f, Light);
                }
                CreateSprite(BITMAP_ENERGY, Pos1, 0.1f, Light, o, 0.f);
                CreateSprite(BITMAP_ENERGY, Pos2, 0.1f, Light, o, 0.f);
                if (o->SubType == 9)
                {
                    Vector(Luminosity * 1.0f, Luminosity * 0.3f, Luminosity * 0.1f, Light);
                }
                else
                {
                    Vector(Luminosity * 0.1f, Luminosity * 0.3f, Luminosity * 1.f, Light);
                }
                CreateSprite(BITMAP_SHINY + 1, Pos1, 0.7f, Light, o, 0.f);
                CreateSprite(BITMAP_SHINY + 1, Pos2, 0.7f, Light, o, 0.f);

                if (o->SubType == 9)
                {
                    Vector(Luminosity * 1.0f, Luminosity * 0.9f, Luminosity * 0.9f, Light);
                }
                else
                {
                    Vector(Luminosity * 0.9f, Luminosity * 0.9f, Luminosity * 1.f, Light);
                }
                for (i = 0; i < 6; ++i)
                {
                    Vector(0.f, -40.f - i * 24.f, 0.f, p);
                    b->TransformPosition(o->BoneTransform[41], p, Pos1, true);
                    b->TransformPosition(o->BoneTransform[51], p, Pos2, true);
                    if (o->SubType == 9)
                    {
                        CreateParticleFpsChecked(BITMAP_FIRE + 1, Pos1, o->Angle, Light, 1, 7.2f / (i / 2 + 6));
                        CreateParticleFpsChecked(BITMAP_FIRE + 1, Pos2, o->Angle, Light, 1, 7.2f / (i / 2 + 6));
                    }
                    else
                    {
                        CreateParticleFpsChecked(BITMAP_FIRE + 3, Pos1, o->Angle, Light, 12, 7.2f / (i / 2 + 6) * 0.5f);
                        CreateParticleFpsChecked(BITMAP_FIRE + 3, Pos2, o->Angle, Light, 12, 7.2f / (i / 2 + 6) * 0.5f);
                    }
                }
            }
            else
            {
                c->Weapon[0].Type = -1;
                c->Weapon[1].Type = -1;
            }
            return true;
    }
    return false;
}

bool RenderHellasMonsterCloth(CHARACTER* c, OBJECT* o, bool Translate, int Select)
{
    return false;
}

namespace
{
void DrawKundunMesh(const OBJECT& object, BMD& model)
{
    const float u = object.BlendMeshTexCoordU;
    const float v = object.BlendMeshTexCoordV;
    if (hellas::detail::KundunShudderVisible(object, WorldTime))
    {
        model.RenderMesh(0, RENDER_TEXTURE, object.Alpha, object.BlendMesh, object.BlendMeshLight, u, v,
                         object.HiddenMesh);
        return;
    }
    if (object.LifeTime < 90.0f)
        return;

    constexpr float alpha = 1.0f;
    model.RenderBody(RENDER_TEXTURE, alpha, object.BlendMesh, object.BlendMeshLight, u, v, object.HiddenMesh);
    vec3_t oldLight;
    VectorCopy(model.BodyLight, oldLight);
    Vector(0.4f, 0.4f, 0.3f, model.BodyLight);
    for (int mesh = 1; mesh <= 6; ++mesh)
    {
        model.RenderMesh(mesh, RENDER_CHROME | RENDER_BRIGHT, alpha, object.BlendMesh, object.BlendMeshLight,
                         u, v, object.HiddenMesh);
    }

    const auto frame = object.AnimationFrame;
    const bool hitFlash = (frame > 3.5f && frame < 6.0f) || (frame > 8.0f && frame < 11.0f);
    if (object.CurrentAction == MONSTER01_SHOCK && hitFlash)
    {
        for (const int mesh : {1, 2, 3, 5})
        {
            model.RenderMesh(mesh, RENDER_TEXTURE | RENDER_BRIGHT, alpha, object.BlendMesh, object.BlendMeshLight,
                             u, v, object.HiddenMesh);
        }
    }
    VectorCopy(oldLight, model.BodyLight);
}
}

bool RenderHellasMonsterObjectMesh(OBJECT* o, BMD* b)
{
    bool success = false;
    if (o->Type == MODEL_DEATH_ANGEL)
    {
        if (o->CurrentAction == MONSTER01_DIE)
        {
            if (o->Alpha < 0.5f)
            {
                b->RenderMeshEffect(0, BITMAP_BUBBLE);
            }
        }
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_METAL | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_CHROME);
        success = true;
    }
    else if (o->Type == MODEL_ILLUSION_OF_KUNDUN)
    {
        DrawKundunMesh(*o, *b);
        success = true;
    }
    else if (o->Type == MODEL_CUNDUN_PART1 || o->Type == MODEL_CUNDUN_PART2 || o->Type == MODEL_CUNDUN_PART3 ||
             o->Type == MODEL_CUNDUN_PART4 || o->Type == MODEL_CUNDUN_PART5 || o->Type == MODEL_CUNDUN_PART8)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        Vector(0.4f, 0.4f, 0.3f, b->BodyLight);
        b->RenderBody(RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        success = true;
    }
    else if (o->Type == MODEL_BLOOD_SOLDIER)
    {
        if (o->CurrentAction == MONSTER01_DIE)
        {
            if (o->Alpha < 0.5f)
            {
                b->RenderMeshEffect(0, BITMAP_BUBBLE);
            }
        }
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        Vector(0.5f, 0.1f, 0.0f, b->BodyLight);
        b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        success = true;
    }
    else if (o->Type == MODEL_AEGIS)
    {
        if (o->CurrentAction == MONSTER01_DIE)
        {
            if (o->Alpha < 0.5f)
            {
                b->RenderMeshEffect(0, BITMAP_BUBBLE);
            }
        }
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        Vector(0.25f, 0.2f, 0.1f, b->BodyLight);
        b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(2, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        success = true;
    }
    else if (o->Type == MODEL_DEATH_CENTURION)
    {
        if (o->CurrentAction == MONSTER01_DIE)
        {
            if (o->Alpha < 0.5f)
            {
                b->RenderMeshEffect(0, BITMAP_BUBBLE);
            }
        }
        if (o->SubType == 9)
        {
            Vector(0.3f, 0.1f, 0.1f, b->BodyLight);
        }
        else
        {
        }
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        if (o->SubType == 9)
        {
            Vector(1.f, 0.6f, 0.3f, b->BodyLight);
            b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, 0.5f, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderMesh(1, RENDER_CHROME2 | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
            Vector(1.f, 0.6f, 0.1f, b->BodyLight);
        }
        else
        {
            Vector(0.1f, 0.6f, 1.f, b->BodyLight);
        }
        b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(2, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);

        success = true;
    }
    else if (o->Type == MODEL_NECRON)
    {
        if (o->CurrentAction == MONSTER01_DIE)
        {
            if (o->Alpha < 0.5f)
            {
                b->RenderMeshEffect(0, BITMAP_BUBBLE);
            }
        }
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);

        float Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.7f;
        Vector(0.5f, Luminosity, 0.5f, b->BodyLight);
        b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, 0.8f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        success = true;
    }
    else if (o->Type == MODEL_SHRIKER)
    {
        if (o->CurrentAction == MONSTER01_DIE)
        {
            if (o->Alpha < 0.5f)
            {
                b->RenderMeshEffect(0, BITMAP_BUBBLE);
            }
        }
        b->BeginRender(1.f);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        b->RenderMesh(5, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);

        float Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.7f;
        if (o->SubType == 9)
        {
            o->BlendMeshLight = 0.5f;

            Vector(Luminosity, Luminosity * 0.4f, Luminosity * 0.4f, b->BodyLight);
        }
        else
        {
            o->BlendMeshLight = 1.f;
            Vector(Luminosity * 0.3f, Luminosity * 0.6f, Luminosity * 1.f, b->BodyLight);
        }
        b->RenderMesh(2, RENDER_WAVE | RENDER_BRIGHT, o->Alpha, 2, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(4, RENDER_WAVE | RENDER_BRIGHT, o->Alpha, 4, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);

        if (o->SubType == 9)
        {
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderMesh(0, RENDER_METAL | RENDER_BRIGHT, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            b->RenderMesh(1, RENDER_METAL | RENDER_BRIGHT, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            b->RenderMesh(3, RENDER_METAL | RENDER_BRIGHT, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        else
        {
            float Light = sinf(WorldTime * 0.002f) * 0.3f + 0.7f;
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, 2, Light, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                          o->HiddenMesh);
            b->RenderMesh(4, RENDER_TEXTURE, o->Alpha, 4, Light, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                          o->HiddenMesh);
        }

        o->BlendMeshLight = sinf(WorldTime * 0.002f) * 0.1f + 0.05f;
        b->RenderMesh(6, RENDER_TEXTURE, o->Alpha, 6, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        b->EndRender();

        success = true;
    }
    if (success)
    {
        if (g_isCharacterBuff(o, eBuff_WizDefense) || g_isCharacterBuff(o, eBuff_Defense))
        {
            float Luminosity = sinf(WorldTime * 0.001f) * 0.2f + 0.5f;

            if (g_isCharacterBuff(o, eBuff_WizDefense))
            {
                Vector(Luminosity * 0.1f, Luminosity * 0.3f, Luminosity * 0.6f, b->BodyLight);
            }
            else if (g_isCharacterBuff(o, eBuff_Defense))
            {
                Vector(Luminosity * 0.1f, Luminosity * 0.6f, Luminosity * 0.3f, b->BodyLight);
            }

            RenderPartObjectEdge(b, o, RENDER_CHROME | RENDER_BRIGHT, true, 1.3f);
        }
    }

    return success;
}
