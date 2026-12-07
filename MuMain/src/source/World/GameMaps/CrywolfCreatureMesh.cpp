// Purpose: Crywolf creature mesh pass.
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

namespace
{
void DrawCrywolfDeathSpirit(const OBJECT& object, BMD& model)
{
    const auto originalStream = model.StreamMesh;
    const float scrollU = static_cast<float>(std::fmod(WorldTime, 10000.0)) * 0.0005f;
    float alpha = object.Alpha;

    model.BeginRender(alpha);
    for (int mesh = 0; mesh < model.NumMeshs; ++mesh)
    {
        const bool stream = mesh == 2;
        if (stream)
        {
            model.EndRender();
            alpha = std::min(alpha, 0.3f);
            model.BeginRender(alpha);
            model.StreamMesh = mesh;
        }
        model.RenderMesh(mesh, RENDER_TEXTURE, alpha, stream ? -2 : -1, object.BlendMeshLight,
                         scrollU, object.BlendMeshTexCoordV);
    }
    model.EndRender();
    model.StreamMesh = originalStream;
}
}

bool M34CryWolf1st::RenderCryWolf1stMonsterObjectMesh(OBJECT* o, BMD* b, int ExtraMon)
{
    switch (o->Type)
    {
        case MODEL_SORAM: {
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->BeginRender(o->Alpha);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, 5);
            b->EndRender();
            return true;
        }
        break;
        case MODEL_BALGASS: {
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->BeginRender(o->Alpha);
            for (int i = 0; i < Models[o->Type].NumMeshs; i++)
            {
                b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(i, RENDER_CHROME2 | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME3);
            }
            b->EndRender();
            return true;
        }
        break;
        case MODEL_BALRAM: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, 5);
            return true;
        }
        break;
        case MODEL_DEATH_SPIRIT:
            DrawCrywolfDeathSpirit(*o, *b);
            return true;
        case MODEL_SCOUT: {
            if (ExtraMon)
            {
                Vector(0.5f, 0.5f, 0.6f, b->BodyLight);
                b->BeginRender(o->Alpha);
                for (int i = 0; i < Models[o->Type].NumMeshs; i++)
                {
                    b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                                  o->BlendMeshTexCoordV);
                    b->RenderMesh(i, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
                }
                b->EndRender();
            }
            else
                b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, 5);
            return true;
        }
        break;
        case MODEL_WEREWOLF_HERO: {
            if (ExtraMon)
            {
                Vector(0.5f, 0.5f, 0.8f, b->BodyLight);
                b->BeginRender(o->Alpha);
                for (int i = 0; i < Models[o->Type].NumMeshs; i++)
                {
                    b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                                  o->BlendMeshTexCoordV);
                    b->RenderMesh(i, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
                }
                b->EndRender();
            }
            else
                b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, 5);
            return true;
        }
        break;
        case MODEL_TANTALLOS: {
            Vector(0.6f, 0.8f, 0.6f, b->BodyLight);
            b->BeginRender(o->Alpha);
            for (int i = 0; i < Models[o->Type].NumMeshs; i++)
            {
                b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(i, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
            }
            b->EndRender();
            return true;
        }
        break;
        case MODEL_BLOODY_WOLF: {
            Vector(0.6f, 0.8f, 0.6f, b->BodyLight);
            b->BeginRender(o->Alpha);
            for (int i = 0; i < Models[o->Type].NumMeshs; i++)
            {
                b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(i, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
            }
            b->EndRender();
            return true;
        }
        break;
        case MODEL_BEAM_KNIGHT:  //318
        {
            Vector(0.6f, 0.8f, 0.6f, b->BodyLight);
            b->BeginRender(o->Alpha);
            for (int i = 0; i < Models[o->Type].NumMeshs; i++)
            {
                b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(i, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
            }
            b->EndRender();
            return true;
        }
        break;
        case MODEL_DRAGON_:  //319
        {
            Vector(0.6f, 0.8f, 0.6f, b->BodyLight);
            b->BeginRender(o->Alpha);
            for (int i = 0; i < Models[o->Type].NumMeshs; i++)
            {
                b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
                b->RenderMesh(i, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
            }
            b->EndRender();
            return true;
        }
        break;
    }
    return false;
}
