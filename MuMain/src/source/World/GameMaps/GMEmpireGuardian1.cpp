#include "stdafx.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "Audio/DSPlaySound.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Models/BoneManager.h"
#include "Engine/Physics/PhysicsManager.h"
#include "World/MapInfra/MapManager.h"
#include "Engine/AI/GOBoid.h"

GMEmpireGuardian1Ptr GMEmpireGuardian1::Make()
{
    GMEmpireGuardian1Ptr empire(new GMEmpireGuardian1);
    empire->ResetMapRuntimeState();
    return empire;
}

GMEmpireGuardian1::GMEmpireGuardian1()
{
}

GMEmpireGuardian1::~GMEmpireGuardian1()
{
    Destroy();
}

void GMEmpireGuardian1::ResetMapRuntimeState()
{
    m_runtime = {};
}

void GMEmpireGuardian1::Destroy() {}

bool GMEmpireGuardian1::CreateObject(OBJECT* o)
{
    switch (o->Type)
    {
        case 129:
        case 130:
        case 131:
        case 132: {
            o->Angle[2] = (float)((int)o->Angle[2] % 360);
            VectorCopy(o->Angle, o->HeadAngle);
            VectorCopy(o->Position, o->HeadTargetAngle);
        }
            return true;

        case 115:
        case 117: {
            o->SubType = 100;
        }
            return true;
    }

    return false;
}

CHARACTER* GMEmpireGuardian1::CreateMonster(int iType, int PosX, int PosY, int Key)
{
    CHARACTER* pCharacter = NULL;

    switch (iType)
    {
        case MONSTER_RAYMOND: {
            OpenMonsterModel(MONSTER_MODEL_RAYMOND);
            pCharacter = CreateCharacter(Key, MODEL_RAYMOND, PosX, PosY);

            pCharacter->Object.Scale = 1.45f;

            m_runtime.rageRaymond = false;
        }
        break;
        case MONSTER_LUCAS: {
            OpenMonsterModel(MONSTER_MODEL_LUCAS);
            pCharacter = CreateCharacter(Key, MODEL_LUCAS, PosX, PosY);

            pCharacter->Object.Scale = 1.25f;

            m_runtime.rageErcanne = false;
        }
        break;
        case MONSTER_FRED: {
            OpenMonsterModel(MONSTER_MODEL_FRED);
            pCharacter               = CreateCharacter(Key, MODEL_FRED, PosX, PosY);
            pCharacter->Object.Scale = 1.55f;

            BoneManager::RegisterBone(pCharacter, L"node_eyes01", 14);
            BoneManager::RegisterBone(pCharacter, L"node_eyes02", 15);
            BoneManager::RegisterBone(pCharacter, L"node_blade01", 71);
            BoneManager::RegisterBone(pCharacter, L"node_blade05", 72);
            BoneManager::RegisterBone(pCharacter, L"node_blade04", 73);
            BoneManager::RegisterBone(pCharacter, L"node_blade02", 74);
            //			BoneManager::RegisterBone(pCharacter, L"node_blade03" ,75);

            OBJECT* o = &pCharacter->Object;
            BMD*    b = &Models[o->Type];

            MoveEye(o, b, 14, 15, 71, 72, 73, 74);
            vec3_t vColor = {0.7f, 0.7f, 1.0f};
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 24, o, 10.f, -1, 0, 0, -1, vColor);
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 25, o, 10.f, -1, 0, 0, -1, vColor);
            Vector(0.7f, 0.7f, 1.0f, vColor);
            float Sca = 100.f;
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 54, o, Sca, 0, 0, 0, -1, vColor);
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 54, o, Sca, 1, 0, 0, -1, vColor);
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 54, o, Sca, 2, 0, 0, -1, vColor);
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 54, o, Sca, 3, 0, 0, -1, vColor);

            m_runtime.rageDaesuler = false;
        }
        break;
        case MONSTER_DEVIL_LORD: {
            OpenMonsterModel(MONSTER_MODEL_DEVIL_LORD);
            pCharacter               = CreateCharacter(Key, MODEL_DEVIL_LORD, PosX, PosY);
            pCharacter->Object.Scale = 1.35f;

            m_runtime.rageGallia = false;
        }
        break;
        case MONSTER_QUARTER_MASTER: {
            OpenMonsterModel(MONSTER_MODEL_QUARTER_MASTER);
            pCharacter               = CreateCharacter(Key, MODEL_QUARTER_MASTER, PosX, PosY);
            pCharacter->Object.Scale = 1.27f;
        }
        break;
        case MONSTER_COMBAT_INSTRUCTOR: {
            OpenMonsterModel(MONSTER_MODEL_COMBAT_INSTRUCTOR);
            pCharacter               = CreateCharacter(Key, MODEL_COMBAT_INSTRUCTOR, PosX, PosY);
            pCharacter->Object.Scale = 1.25f;
        }
        break;
        case MONSTER_DEFENDER: {
            OpenMonsterModel(MONSTER_MODEL_DEFENDER);
            pCharacter               = CreateCharacter(Key, MODEL_DEFENDER, PosX, PosY);
            pCharacter->Object.Scale = 1.2f;

            Vector(0.0f, 0.0f, 0.0f, pCharacter->Object.EyeRight3);
            Vector(0.0f, 0.0f, 0.0f, pCharacter->Object.EyeLeft3);
        }
        break;
        case MONSTER_FORSAKER: {
            OpenMonsterModel(MONSTER_MODEL_FORSAKER);
            pCharacter               = CreateCharacter(Key, MODEL_FORSAKER, PosX, PosY);
            pCharacter->Object.Scale = 0.9f;
        }
        break;
        case MONSTER_OCELOT_THE_LORD: {
            OpenMonsterModel(MONSTER_MODEL_OCELOT);
            pCharacter               = CreateCharacter(Key, MODEL_OCELOT, PosX, PosY);
            pCharacter->Object.Scale = 1.1f;
        }
        break;
        case MONSTER_ERIC_THE_GUARD: {
            OpenMonsterModel(MONSTER_MODEL_ERIC);
            pCharacter               = CreateCharacter(Key, MODEL_ERIC, PosX, PosY);
            pCharacter->Object.Scale = 1.1f;
        }
        break;
        case MONSTER_EVIL_GATE: {
            OpenMonsterModel(MONSTER_MODEL_EVIL_GATE);
            pCharacter                         = CreateCharacter(Key, MODEL_EVIL_GATE, PosX, PosY);
            pCharacter->Object.m_bRenderShadow = false;
            pCharacter->Object.Scale           = 1.25f;
        }
        break;
        case MONSTER_LION_GATE: {
            OpenMonsterModel(MONSTER_MODEL_LION_GATE);
            pCharacter                         = CreateCharacter(Key, MODEL_LION_GATE, PosX, PosY);
            pCharacter->Object.m_bRenderShadow = false;
            pCharacter->Object.LifeTime        = 100;
            pCharacter->Object.Scale           = 1.25f;
        }
        break;
        case MONSTER_STATUE: {
            OpenMonsterModel(MONSTER_MODEL_STATUE);
            pCharacter                         = CreateCharacter(Key, MODEL_STATUE, PosX, PosY);
            pCharacter->Object.m_bRenderShadow = false;
            pCharacter->Object.Scale           = 0.6f;
            pCharacter->Object.LifeTime        = 100;
        }
        break;

        default:
            return pCharacter;
    }

    return pCharacter;
}

bool GMEmpireGuardian1::MoveObject(OBJECT* o)
{
    if (gMapManager.IsEmpireGuardian1() == false)
        return false;

    Alpha(o);
    if (o->Alpha < 0.01f)
        return false;

    BMD*  b      = &Models[o->Type];
    float fSpeed = o->Velocity;
    switch (o->Type)
    {
        case 20: {
            fSpeed *= 2.0f;
        }
        break;

        case 122:
        case 123:
        case 124: {
            fSpeed *= 3.0f;
        }
        break;

        case 128: {
            fSpeed *= 6.0f;
        }
        break;
    }

    b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, fSpeed, o->Position, o->Angle);

    switch (o->Type)
    {
        case 20: {
            if (m_runtime.animationFrame - o->AnimationFrame > 10 || m_runtime.animationFrame < o->AnimationFrame)
                m_runtime.animationFrame = o->AnimationFrame;
            else
                o->AnimationFrame = m_runtime.animationFrame;
        }
            return true;
        case 64: {
            o->Velocity = 0.64f;
        }
            return true;
        case 79:
        case 80:
        case 82:
        case 83:
        case 84:
        case 85:
        case 86:
        case 129:
        case 130:
        case 131:
        case 132: {
            o->HiddenMesh = -2;
        }
            return true;
        case 81: {
            o->BlendMeshTexCoordV += 0.015f;
        }
            return true;
        case 36: {
            o->Velocity = 0.02f;
        }
            return true;
    }

    return false;
}

bool GMEmpireGuardian1::MoveMonsterVisual(OBJECT* o, BMD* b)
{
    if (gMapManager.IsEmpireGuardian1() == false && gMapManager.IsEmpireGuardian2() == false &&
        gMapManager.IsEmpireGuardian3() == false && gMapManager.IsEmpireGuardian4() == false)
    {
        return false;
    }

    vec3_t vPos, vRelativePos, Light;

    switch (o->Type)
    {
        case MODEL_LION_GATE: {
            if (o->CurrentAction == MONSTER01_DIE)
            {
                if ((int)o->LifeTime == 100)
                {
                    o->LifeTime = 90;

                    Vector(0, 0, 200.0f, vRelativePos);
                    b->TransformPosition(o->BoneTransform[0], vRelativePos, vPos, true);
                    CreateEffect(MODEL_DOOR_CRUSH_EFFECT, vPos, o->Angle, o->Light, 0, o, 0, 0);
                }
            }
        }
            return true;
        case MODEL_STATUE: {
            if (o->CurrentAction == MONSTER01_DIE)
            {
                if ((int)o->LifeTime == 100)
                {
                    o->LifeTime = 90;

                    Vector(0, 0, 0.0f, vRelativePos);
                    b->TransformPosition(o->BoneTransform[1], vRelativePos, vPos, true);
                    CreateEffect(MODEL_STATUE_CRUSH_EFFECT, vPos, o->Angle, o->Light, 0, o, 0, 0);

                    CreateEffect(MODEL_STATUE_CRUSH_EFFECT_PIECE04, o->Position, o->Angle, o->Light, 0);

                    vec3_t Angle;
                    Vector(0.f, 0.f, (float)(rand() % 360), Angle);

                    CreateEffect(MODEL_STONE1 + rand() % 2, vPos, Angle, o->Light, 0);
                    CreateEffect(MODEL_STONE1 + rand() % 2, vPos, Angle, o->Light, 0);
                    CreateEffect(MODEL_STONE1 + rand() % 2, vPos, Angle, o->Light, 0);
                }
            }
            else
            {
                float Luminosity = sinf(WorldTime * 0.003f) * 0.2f + 0.6f;
                Vector(1.0f * Luminosity, 0.8f * Luminosity, 0.2f * Luminosity, Light);

                b->TransformByObjectBone(vPos, o, 3);
                CreateSprite(BITMAP_LIGHT_RED, vPos, 1.0f, Light, o);
                b->TransformByObjectBone(vPos, o, 4);
                CreateSprite(BITMAP_LIGHT_RED, vPos, 1.0f, Light, o);
            }
        }
            return true;
    }

    return false;
}

bool GMEmpireGuardian1::CreateRain(PARTICLE* o)
{
    if (gMapManager.IsEmpireGuardian1() == false && gMapManager.IsEmpireGuardian2() == false &&
        gMapManager.IsEmpireGuardian3() == false && gMapManager.IsEmpireGuardian4() == false)
    {
        return false;
    }

    if (m_runtime.weather == (int)WEATHER_RAIN || m_runtime.weather == (int)WEATHER_STORM)
    {
        {
            o->Type = BITMAP_RAIN;
            Vector(Hero->Object.Position[0] + (float)(rand() % 800 - 300),
                   Hero->Object.Position[1] + (float)(rand() % 800 - 400),
                   Hero->Object.Position[2] + (float)(rand() % 200 + 400), o->Position);
            Vector(-30.f, 0.f, 0.f, o->Angle);
            vec3_t Velocity;
            Vector(0.f, 0.f, -(float)(rand() % 24 + 30), Velocity);
            float Matrix[3][4];
            AngleMatrix(o->Angle, Matrix);
            VectorRotate(Velocity, Matrix, o->Velocity);
        }

        VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
        float Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        if (rand_fps_check(2))
        {
            o->Live        = false;
            o->Position[2] = Height + 10.f;
            if (rand_fps_check(4))
                CreateParticle(BITMAP_RAIN_CIRCLE, o->Position, o->Angle, o->Light);
            else
                CreateParticle(BITMAP_RAIN_CIRCLE + 1, o->Position, o->Angle, o->Light);
        }
    }

    return true;
}

void GMEmpireGuardian1::PlayObjectSound(OBJECT* o)
{
    if (gMapManager.IsEmpireGuardian1() == false && gMapManager.IsEmpireGuardian2() == false &&
        gMapManager.IsEmpireGuardian3() == false && gMapManager.IsEmpireGuardian4() == false)
    {
        return;
    }

    if (gMapManager.IsEmpireGuardian4())
    {
        PlayBuffer(SOUND_EMPIREGUARDIAN_INDOOR_SOUND, NULL, false);
        return;
    }

    switch (m_runtime.weather)
    {
        case WEATHER_SUN:
            break;
        case WEATHER_RAIN:
            PlayBuffer(SOUND_EMPIREGUARDIAN_WEATHER_RAIN, NULL, false);
            break;
        case WEATHER_FOG:
            PlayBuffer(SOUND_EMPIREGUARDIAN_WEATHER_FOG, NULL, false);
            break;
        case WEATHER_STORM:
            PlayBuffer(SOUND_EMPIREGUARDIAN_WEATHER_STORM, NULL, false);
            break;
    }
}

void GMEmpireGuardian1::PlayBGM()
{
    if (gMapManager.IsEmpireGuardian1())
    {
        PlayMp3(MUSIC_EMPIREGUARDIAN1);
    }
    else
    {
        StopMp3(MUSIC_EMPIREGUARDIAN1);
    }
}
