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
bool M34CryWolf1st::RenderCryWolf1stObjectMesh(OBJECT* o, BMD* b, int ExtraMon)
{
    if (!IsCyrWolf1st())
    {
        return false;
    }

    float  Luminosity;
    vec3_t Light;

    switch (o->Type)
    {
        case 36: {
            if (m_OccupationState == CRYWOLF_OCCUPATION_STATE_PEACE)
            {
                Vector(0.4f, 0.4f, 0.4f, b->BodyLight);
                b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
            }
            else
            {
                Vector(0.4f, 0.4f, 0.4f, b->BodyLight);
                b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
            }
        }
            return true;
        case 56: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            if (m_OccupationState == CRYWOLF_OCCUPATION_STATE_PEACE)
            {
                float Color = (int)rand() % 10000 * 0.0001f;

                Vector(Color, Color, Color, Light);

                if (rand_fps_check(3))
                    CreateEffect(BITMAP_MAGIC, o->Position, o->Angle, Light, 3, o, 4.0f);
            }
        }
            return true;
        case 41:
            Vector(0.2f, 0.7f, 0.f, Light);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            return true;
        case 57: {
            if (rand_fps_check(3))
            {
                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_TRUE_FIRE, o->Position, o->Angle, Light, 5, o->Scale);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, Light, 21, o->Scale);
            }
        }
            return true;
        case 71: {
            if (rand_fps_check(3))
            {
                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_TRUE_FIRE, o->Position, o->Angle, Light, 5, o->Scale);
            }
        }
            return true;
        case 72: {
            if (rand_fps_check(10))
            {
                vec3_t Position;
                VectorCopy(o->Position, Position);
                Position[2] += 50.0f;
                Luminosity = (float)(rand() % 4 + 3) * 0.1f;
                Vector(Luminosity, Luminosity * 0.6f, Luminosity * 0.2f, Light);
                CreateParticle(BITMAP_SMOKE, Position, o->Angle, Light, 33, o->Scale);
            }
        }
            return true;
        case 73: {
            if (weather == 0)
                ashies = true;
        }
            return true;
        case 74: {
            if (rand_fps_check(3) && m_OccupationState == CRYWOLF_OCCUPATION_STATE_OCCUPIED)
            {
                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, Light, 21, o->Scale);
            }
        }
            return true;
        case 77: {
            if (rand_fps_check(6))
            {
                //	Vector(0.02f,0.02f,0.03f,Light);
                Vector(0.02f, 0.03f, 0.02f, Light);
                CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, Light, 9, o->Scale, o);
            }
        }
            return true;
        case 78: {
            if (rand_fps_check(6))
            {
                Vector(0.03f, 0.06f, 0.05f, Light);
                CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, Light, 9, o->Scale, o);
            }
        }
            return true;
        case 81: {
            if (m_OccupationState == CRYWOLF_OCCUPATION_STATE_WAR)
            {
                o->Scale = 1.03f;

                float fTemp = 0.1f;

                if (m_StatueHP <= 10)
                    fTemp = 1.0f;
                b->BodyLight[0] = (sinf(WorldTime * 0.004f) * 3.0f) * fTemp + 5.0f - m_StatueHP / 20.0f;
                b->BodyLight[1] = m_StatueHP / 25.0f - 1.0f;
                b->BodyLight[2] = m_StatueHP / 20.0f - 0.5f;

                b->StreamMesh = 0;
                b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
                b->StreamMesh = -1;

                b->StreamMesh = 1;
                b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME2, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
                b->StreamMesh = -1;
            }
        }
            return true;
        case MODEL_SKILL_FURY_STRIKE: {
            Vector(0.0f, 0.0f, 0.9f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
            return true;
    }

    return RenderCryWolf1stMonsterObjectMesh(o, b, ExtraMon);
}
