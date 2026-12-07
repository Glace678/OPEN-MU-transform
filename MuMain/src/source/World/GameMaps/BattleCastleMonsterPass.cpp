// Purpose: Siege creature mesh and damage visuals.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Siege map runtime state, models and the active world.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "UI/Legacy/UIWindows.h"
#include "UI/Legacy/UIManager.h"
#include "Audio/DSPlaySound.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/SceneUBO.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Character/CSParts.h"

#include "World/MapInfra/MapManager.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "Render/Models/BoneManager.h"

#include "Guild/GuildCache.h"
#include "Engine/Object/ZzzInterface.h"
#include "Camera/CameraProjection.h"

extern int   WaterTextureNumber;
extern char* NUM_MUSIC;
#include "World/GameMaps/BattleCastleRuntime.h"

namespace battleCastle
{
using namespace detail;

bool RenderBattleCastleMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    vec3_t Position, Light, p;

    switch (o->Type)
    {
        case MODEL_CASTLE_GATE1:
            break;

        case MODEL_GUARDIAN_STATUE:
            if (IsBattleCastleStart())
            {
                Vector(0.3f, 0.2f, 0.f, Light);
                RenderAurora(BITMAP_MAGIC + 1, RENDER_BRIGHT, o->Position[0], o->Position[1], 9.f, 9.f, Light);
            }
            else
            {
                RenderAurora(BITMAP_MAGIC + 1, RENDER_DARK, o->Position[0], o->Position[1], 5.5f, 5.5f, o->Light);
            }
            return true;

        case MODEL_LIFE_STONE:
            if (o->m_byBuildTime >= 5)
            {
                o->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.3 + 0.3f;

                Vector(0.3f, 0.2f, 0.f, Light);
                RenderAurora(BITMAP_MAGIC + 1, RENDER_BRIGHT, o->Position[0], o->Position[1], 9.f, 9.f, Light);
            }
            else
            {
                Vector(0.8f, 0.6f, 0.3f, Light);
                VectorCopy(o->Position, Position);
                Position[2] += 50.f;
                CreateSprite(BITMAP_LIGHT, Position, 4.f, Light, NULL);
                CreateSprite(BITMAP_SHINY + 1, Position, 2.5f, Light, NULL, rand() % 360);
            }
            return true;

        case MODEL_CANON_TOWER:
            if (IsBattleCastleStart())
            {
                c->m_bIsSelected = true;

                Vector(0.f, 0.f, 0.f, p);
                Vector(0.8f, 0.6f, 0.3f, Light);
                b->TransformPosition(o->BoneTransform[1], p, Position, true);

                Position[2] += sinf(WorldTime * 0.001f) * 60.f + 60.f;

                CreateSprite(BITMAP_LIGHT, Position, 3.f, Light, NULL);
                CreateSprite(BITMAP_SHINY + 1, Position, 1.5f, Light, NULL, rand() % 360);

                b->TransformPosition(o->BoneTransform[2], p, Position, true);
                CreateSprite(BITMAP_LIGHT, Position, 4.f, Light, NULL);

                RenderAurora(BITMAP_MAGIC + 1, RENDER_DARK, o->Position[0], o->Position[1], 5.5f, 5.5f, o->Light);
            }
            else
            {
                c->m_bIsSelected = false;
                o->HiddenMesh    = -2;
            }
            return true;

        case MODEL_NPC_CHECK_FLOOR:
            if (IsBattleCastleStart())
            {
                o->Position[2]   = o->Velocity;
                c->m_bIsSelected = true;
            }
            else
            {
                o->Position[2]   = o->Velocity - 100.f;
                c->m_bIsSelected = false;
            }
            o->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.3f + 0.5f;
            return true;
    }

    return false;
}

bool RenderBattleCastleMonsterCloth(CHARACTER* c, OBJECT* o, bool Translate, int Select)
{
    return false;
}

bool RenderBattleCastleMonsterObjectMesh(OBJECT* o, BMD* b)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    bool success = false;

    switch (o->Type)
    {
        case MODEL_NPC_CAPATULT_ATT: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);

            OBB_t  OBB;
            vec3_t Temp, p, Position;
            BMD*   linkBmd          = &Models[MODEL_FLY_BIG_STONE1];
            linkBmd->BodyHeight     = 0.f;
            linkBmd->ContrastEnable = o->ContrastEnable;
            BodyLight(o, linkBmd);
            linkBmd->BodyScale     = 1.3f;
            linkBmd->CurrentAction = 0;

            if (o->CurrentAction == 0 || o->AnimationFrame < 2.f || o->AnimationFrame >= 22.f)
            {
                Vector(0.f, 0.f, 0.f, p);
                b->TransformPosition(o->BoneTransform[12], p, Position, true);
                VectorCopy(Position, linkBmd->BodyOrigin);
                linkBmd->Animation(BoneTransform, 0.f, 0.f, 0, o->Angle, o->Angle, true);
                linkBmd->Transform(BoneTransform, Temp, Temp, &OBB, true);
                linkBmd->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                                    o->BlendMeshTexCoordV, o->HiddenMesh);
            }

            if (o->CurrentAction == 1 && o->AnimationFrame > 13.f && o->AnimationFrame < 22.f)
            {
                Vector(0.f, 0.f, 0.f, p);
                b->TransformPosition(o->BoneTransform[44], p, Position, true);
                VectorCopy(Position, linkBmd->BodyOrigin);
                linkBmd->Animation(BoneTransform, 0.f, 0.f, 0, o->Angle, o->Angle, true);
                linkBmd->Transform(BoneTransform, Temp, Temp, &OBB, true);
                linkBmd->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                                    o->BlendMeshTexCoordV, o->HiddenMesh);
            }
        }
            success = true;
            break;

        case MODEL_NPC_BARRIER:
            Vector(0.3f, 0.3f, 1.f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh,
                          BITMAP_WATER + WaterTextureNumber);
            Vector(0.3f, 1.f, 0.3f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh,
                          BITMAP_WATER + ((int)(WorldTime * 0.01f) % 32));
            success = true;
            break;

        case MODEL_CASTLE_GATE1:
            if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->CurrentAction == MONSTER01_DIE)
                {
                    o->Live = false;
                }
                PlayBuffer(SOUND_HIT_GATE2);
                b->RenderMeshEffect(0, MODEL_GATE_PART1);
            }
            else
            {
                b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
            }
            break;

        case MODEL_GUARDIAN_STATUE:
            if (IsBattleCastleStart())
            {
                if (o->CurrentAction != MONSTER01_DIE)
                    o->HiddenMesh = -1;

                if (o->CurrentAction == MONSTER01_DIE)
                {
                    if (o->CurrentAction == MONSTER01_DIE)
                    {
                        o->Live = false;
                    }

                    PlayBuffer(SOUND_BC_GUARD_STONE_DIS);
                    b->RenderMeshEffect(0, MODEL_STONE_COFFIN);
                }
                else
                {
                    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                                  o->BlendMeshTexCoordV, o->HiddenMesh);
                    Vector(0.3f, 0.3f, 0.3f, b->BodyLight);
                    b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, 0.5f, o->BlendMeshLight,
                                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
                    Vector(0.2f, 0.2f, 0.5f, b->BodyLight);
                    b->RenderBody(RENDER_BRIGHT | RENDER_METAL, o->Alpha, 0.5f, o->BlendMeshLight,
                                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
                    Vector(1.f, 1.f, 1.f, b->BodyLight);
                }
            }
            success = true;
            break;

        case MODEL_LIFE_STONE:
            o->BlendMeshLight = o->m_byBuildTime / 10.f;
            Vector(o->BlendMeshLight, o->BlendMeshLight, o->BlendMeshLight, b->BodyLight);
            if (o->m_byBuildTime >= 2)
            {
                b->RenderMesh(0, RENDER_TEXTURE);
            }
            if (o->m_byBuildTime >= 3)
            {
                b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT);
            }
            if (o->m_byBuildTime >= 4)
            {
                Vector(o->BlendMeshLight * 0.5f, o->BlendMeshLight * 0.5f, o->BlendMeshLight * 0.5f, b->BodyLight);
                b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT);
            }
            if (o->m_byBuildTime >= 5)
            {
                Vector(0.5f, 0.5f, 0.5f, b->BodyLight);
                b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, 1.f, 3, 1.f, WorldTime * 0.0001f);

                Vector(0.2f, 0.2f, 0.2f, b->BodyLight);
                b->RenderMesh(4, RENDER_TEXTURE | RENDER_BRIGHT, 1.f, 3, 1.f, WorldTime * 0.0001f);
            }
            success = true;
            break;
    }

    return success;
}

void RenderMonsterHitEffect(OBJECT* o)
{
    if (gMapManager.InBattleCastle() == false)
        return;

    switch (o->Type)
    {
        case MODEL_CASTLE_GATE1: {
            vec3_t Position;
            VectorCopy(o->Position, Position);

            Position[0] += 60.f;
            Position[1] -= 100.f;
            Position[2] += 150.f;

            if (!g_isCharacterBuff(o, eBuff_CastleGateIsOpen))
            {
                if (!g_isCharacterBuff((&Hero->Object), eBuff_BlessPotion) &&
                    !g_isCharacterBuff((&Hero->Object), eBuff_SoulPotion))
                {
                    CreateEffect(MODEL_WAVES, Position, o->Angle, o->Light, 6, NULL, 0);
                }

                for (int i = 0; i < 5; ++i)
                {
                    Position[0] = o->Position[0];
                    Position[1] = o->Position[1];
                    Position[2] = o->Position[2] + 200 + rand() % 30;

                    CreateEffect(MODEL_GATE_PART1 + rand() % 3, Position, o->Angle, o->Light, rand() % 2 + 1);
                }
            }
        }
        break;

        case MODEL_GUARDIAN_STATUE: {
            vec3_t Position;
            for (int i = 0; i < 5; i++)
            {
                if (rand_fps_check(2))
                {
                    Position[0] = o->Position[0];
                    Position[1] = o->Position[1];
                    Position[2] = o->Position[2] + 200 + rand() % 30;

                    CreateEffect(MODEL_STONE_COFFIN + 1, Position, o->Angle, o->Light);
                }
            }
        }
        break;
    }
}
}
