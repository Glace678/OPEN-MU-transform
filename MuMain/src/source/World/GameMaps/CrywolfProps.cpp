// Purpose: Crywolf battlefield prop and environmental mesh hooks.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Crywolf encounter state, visuals and legacy client entry points.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "UI/Legacy/UIWindows.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Engine/Object/ZzzInterface.h"
#include "Audio/DSPlaySound.h"
#include "Render/Models/BoneManager.h"
#include "GameLogic/Events/Cinematic/CMVP1stDirection.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "GameLogic/Skills/SkillManager.h"
#include "I18N/All.h"

extern void MonsterMoveSandSmoke(OBJECT* o);
extern void MonsterDieSandSmoke(OBJECT* o);
#include "UI/Legacy/UIControls.h"
#include "World/GameMaps/CrywolfState.h"

bool M34CryWolf1st::RenderCryWolf1stObjectVisual(OBJECT* o, BMD* b)
{
    if (!IsCyrWolf1st())
        return false;

    vec3_t Light, p;
    float  Scale;  //,Luminosity;
    Vector(0.f, 0.f, 0.f, p);
    switch (o->Type)
    {
        case 41: {
            Vector(1.f, 1.f, 1.f, Light);
            VectorCopy(o->Position, p);
            const float rotation = static_cast<float>(std::fmod(WorldTime / 40.0, 360.0));
            float aaa;
            if (Time_Effect > 20)
                aaa = 40 - Time_Effect;
            else
                aaa = Time_Effect;

            Scale = 1.3f;
            p[2] += (350.f + aaa);

            Vector(1.0f, 1.0f, 1.f, Light);
            CreateSprite(BITMAP_FLARE, p, Scale, Light, o);
            CreateSprite(BITMAP_FLARE, p, Scale, Light, o, rotation);
        }
        break;
        case 37: {
        }
        break;
        case 84:
            if (rand_fps_check(3) && m_OccupationState == CRYWOLF_OCCUPATION_STATE_OCCUPIED)
            {
                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, Light, 21, o->Scale);
            }
            break;
    }

    return true;
}
namespace
{
bool TryEmitCrywolfPropParticles(OBJECT* object)
{
    vec3_t light;
    switch (object->Type)
    {
        case 57:
            if (rand_fps_check(3))
            {
                Vector(1.f, 1.f, 1.f, light);
                CreateParticle(BITMAP_TRUE_FIRE, object->Position, object->Angle, light, 5, object->Scale);
                CreateParticle(BITMAP_SMOKE, object->Position, object->Angle, light, 21, object->Scale);
            }
            return true;

        case 71:
            if (rand_fps_check(3))
            {
                Vector(1.f, 1.f, 1.f, light);
                CreateParticle(BITMAP_TRUE_FIRE, object->Position, object->Angle, light, 5, object->Scale);
            }
            return true;

        case 72:
            if (rand_fps_check(10))
            {
                vec3_t smokePos;
                VectorCopy(object->Position, smokePos);
                smokePos[2] += 50.0f;
                const float luminosity = (float)(rand() % 4 + 3) * 0.1f;
                Vector(luminosity, luminosity * 0.6f, luminosity * 0.2f, light);
                CreateParticle(BITMAP_SMOKE, smokePos, object->Angle, light, 33, object->Scale);
            }
            return true;

        case 73:
            if (weather == 0)
            {
                ashies = true;
            }
            return true;

        case 74:
            if (rand_fps_check(3) && m_OccupationState == CRYWOLF_OCCUPATION_STATE_OCCUPIED)
            {
                Vector(1.f, 1.f, 1.f, light);
                CreateParticle(BITMAP_SMOKE, object->Position, object->Angle, light, 21, object->Scale);
            }
            return true;

        case 77:
            if (rand_fps_check(6))
            {
                Vector(0.02f, 0.03f, 0.02f, light);
                CreateParticle(BITMAP_CLOUD, object->Position, object->Angle, light, 9, object->Scale, object);
            }
            return true;

        case 78:
            if (rand_fps_check(6))
            {
                Vector(0.03f, 0.06f, 0.05f, light);
                CreateParticle(BITMAP_CLOUD, object->Position, object->Angle, light, 9, object->Scale, object);
            }
            return true;

        default:
            return false;
    }
}

void RenderPeaceCrystalProp(OBJECT* object, BMD* model)
{
    model->RenderBody(
        RENDER_TEXTURE, object->Alpha, object->BlendMesh, object->BlendMeshLight,
        object->BlendMeshTexCoordU, object->BlendMeshTexCoordV, object->HiddenMesh);
    if (m_OccupationState == CRYWOLF_OCCUPATION_STATE_PEACE)
    {
        vec3_t      light;
        const float color = (int)rand() % 10000 * 0.0001f;
        Vector(color, color, color, light);
        if (rand_fps_check(3))
        {
            CreateEffect(BITMAP_MAGIC, object->Position, object->Angle, light, 3, object, 4.0f);
        }
    }
}

void RenderWolfStatueShieldProp(OBJECT* object, BMD* model)
{
    if (m_OccupationState != CRYWOLF_OCCUPATION_STATE_WAR)
    {
        return;
    }

    object->Scale    = 1.03f;
    float pulseScale = 0.1f;
    if (m_StatueHP <= 10)
    {
        pulseScale = 1.0f;
    }

    model->BodyLight[0] = (sinf(WorldTime * 0.004f) * 3.0f) * pulseScale + 5.0f - m_StatueHP / 20.0f;
    model->BodyLight[1] = m_StatueHP / 25.0f - 1.0f;
    model->BodyLight[2] = m_StatueHP / 20.0f - 0.5f;

    model->StreamMesh = 0;
    model->RenderMesh(
        0, RENDER_BRIGHT | RENDER_CHROME, object->Alpha, object->BlendMesh,
        object->BlendMeshLight, object->BlendMeshTexCoordU, object->BlendMeshTexCoordV);
    model->StreamMesh = -1;

    model->StreamMesh = 1;
    model->RenderMesh(
        0, RENDER_BRIGHT | RENDER_CHROME2, object->Alpha, object->BlendMesh,
        object->BlendMeshLight, object->BlendMeshTexCoordU, object->BlendMeshTexCoordV);
    model->StreamMesh = -1;
}
}

bool M34CryWolf1st::RenderCryWolf1stObjectMesh(OBJECT* o, BMD* b, int ExtraMon)
{
    if (!IsCyrWolf1st())
    {
        return false;
    }

    if (TryEmitCrywolfPropParticles(o))
    {
        return true;
    }

    switch (o->Type)
    {
        case 36:
            Vector(0.4f, 0.4f, 0.4f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            return true;

        case 56:
            RenderPeaceCrystalProp(o, b);
            return true;

        case 41:
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            return true;

        case 81:
            RenderWolfStatueShieldProp(o, b);
            return true;

        case MODEL_SKILL_FURY_STRIKE:
            Vector(0.0f, 0.0f, 0.9f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            return true;
    }

    return RenderCryWolf1stMonsterObjectMesh(o, b, ExtraMon);
}
