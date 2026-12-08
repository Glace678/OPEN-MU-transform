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

namespace
{
void RenderLifeStoneVisual(OBJECT* object)
{
    vec3_t light;
    if (object->m_byBuildTime >= 5)
    {
        object->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.3 + 0.3f;
        Vector(0.3f, 0.2f, 0.f, light);
        RenderAurora(BITMAP_MAGIC + 1, RENDER_BRIGHT, object->Position[0], object->Position[1], 9.f, 9.f, light);
        return;
    }

    vec3_t spritePosition;
    Vector(0.8f, 0.6f, 0.3f, light);
    VectorCopy(object->Position, spritePosition);
    spritePosition[2] += 50.f;
    CreateSprite(BITMAP_LIGHT, spritePosition, 4.f, light, NULL);
    CreateSprite(BITMAP_SHINY + 1, spritePosition, 2.5f, light, NULL, rand() % 360);
}

void RenderCanonTowerVisual(CHARACTER* character, OBJECT* object, BMD* model)
{
    if (!IsBattleCastleStart())
    {
        character->m_bIsSelected = false;
        object->HiddenMesh       = -2;
        return;
    }

    character->m_bIsSelected = true;

    vec3_t origin;
    vec3_t light;
    vec3_t bonePosition;
    Vector(0.f, 0.f, 0.f, origin);
    Vector(0.8f, 0.6f, 0.3f, light);
    model->TransformPosition(object->BoneTransform[1], origin, bonePosition, true);
    bonePosition[2] += sinf(WorldTime * 0.001f) * 60.f + 60.f;

    CreateSprite(BITMAP_LIGHT, bonePosition, 3.f, light, NULL);
    CreateSprite(BITMAP_SHINY + 1, bonePosition, 1.5f, light, NULL, rand() % 360);

    model->TransformPosition(object->BoneTransform[2], origin, bonePosition, true);
    CreateSprite(BITMAP_LIGHT, bonePosition, 4.f, light, NULL);
    RenderAurora(BITMAP_MAGIC + 1, RENDER_DARK, object->Position[0], object->Position[1], 5.5f, 5.5f, object->Light);
}

void RenderCatapultProjectileAtBone(OBJECT* catapult, BMD* catapultModel, BMD* stoneModel, int boneIndex)
{
    OBB_t  obb;
    vec3_t temp;
    vec3_t origin;
    vec3_t worldPosition;
    Vector(0.f, 0.f, 0.f, origin);
    catapultModel->TransformPosition(catapult->BoneTransform[boneIndex], origin, worldPosition, true);
    VectorCopy(worldPosition, stoneModel->BodyOrigin);
    stoneModel->Animation(BoneTransform, 0.f, 0.f, 0, catapult->Angle, catapult->Angle, true);
    stoneModel->Transform(BoneTransform, temp, temp, &obb, true);
    stoneModel->RenderBody(
        RENDER_TEXTURE, catapult->Alpha, catapult->BlendMesh, catapult->BlendMeshLight,
        catapult->BlendMeshTexCoordU, catapult->BlendMeshTexCoordV, catapult->HiddenMesh);
}

void RenderAttackCatapultMesh(OBJECT* object, BMD* model)
{
    model->RenderBody(
        RENDER_TEXTURE, object->Alpha, object->BlendMesh, object->BlendMeshLight,
        object->BlendMeshTexCoordU, object->BlendMeshTexCoordV, object->HiddenMesh);

    BMD* stoneModel            = &Models[MODEL_FLY_BIG_STONE1];
    stoneModel->BodyHeight     = 0.f;
    stoneModel->ContrastEnable = object->ContrastEnable;
    BodyLight(object, stoneModel);
    stoneModel->BodyScale     = 1.3f;
    stoneModel->CurrentAction = 0;

    if (object->CurrentAction == 0 || object->AnimationFrame < 2.f || object->AnimationFrame >= 22.f)
    {
        RenderCatapultProjectileAtBone(object, model, stoneModel, 12);
    }

    if (object->CurrentAction == 1 && object->AnimationFrame > 13.f && object->AnimationFrame < 22.f)
    {
        RenderCatapultProjectileAtBone(object, model, stoneModel, 44);
    }
}

void RenderGuardianStatueMesh(OBJECT* object, BMD* model)
{
    if (!IsBattleCastleStart())
    {
        return;
    }

    if (object->CurrentAction == MONSTER01_DIE)
    {
        RetireCharacterObject(object);
        PlayBuffer(SOUND_BC_GUARD_STONE_DIS);
        model->RenderMeshEffect(0, MODEL_STONE_COFFIN);
        return;
    }

    object->HiddenMesh = -1;
    model->RenderBody(
        RENDER_TEXTURE, object->Alpha, object->BlendMesh, object->BlendMeshLight,
        object->BlendMeshTexCoordU, object->BlendMeshTexCoordV, object->HiddenMesh);
    Vector(0.3f, 0.3f, 0.3f, model->BodyLight);
    model->RenderBody(
        RENDER_BRIGHT | RENDER_CHROME, object->Alpha, 0.5f, object->BlendMeshLight,
        object->BlendMeshTexCoordU, object->BlendMeshTexCoordV, object->HiddenMesh, BITMAP_CHROME);
    Vector(0.2f, 0.2f, 0.5f, model->BodyLight);
    model->RenderBody(
        RENDER_BRIGHT | RENDER_METAL, object->Alpha, 0.5f, object->BlendMeshLight,
        object->BlendMeshTexCoordU, object->BlendMeshTexCoordV, object->HiddenMesh, BITMAP_CHROME);
    Vector(1.f, 1.f, 1.f, model->BodyLight);
}

void RenderLifeStoneMesh(OBJECT* object, BMD* model)
{
    object->BlendMeshLight = object->m_byBuildTime / 10.f;
    Vector(object->BlendMeshLight, object->BlendMeshLight, object->BlendMeshLight, model->BodyLight);
    if (object->m_byBuildTime >= 2)
    {
        model->RenderMesh(0, RENDER_TEXTURE);
    }
    if (object->m_byBuildTime >= 3)
    {
        model->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT);
    }
    if (object->m_byBuildTime >= 4)
    {
        const float halfLight = object->BlendMeshLight * 0.5f;
        Vector(halfLight, halfLight, halfLight, model->BodyLight);
        model->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT);
    }
    if (object->m_byBuildTime >= 5)
    {
        const float scrollV = WorldTime * 0.0001f;
        Vector(0.5f, 0.5f, 0.5f, model->BodyLight);
        model->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, 1.f, 3, 1.f, scrollV);

        Vector(0.2f, 0.2f, 0.2f, model->BodyLight);
        model->RenderMesh(4, RENDER_TEXTURE | RENDER_BRIGHT, 1.f, 3, 1.f, scrollV);
    }
}
}

bool RenderBattleCastleMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    vec3_t Light;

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
            RenderLifeStoneVisual(o);
            return true;

        case MODEL_CANON_TOWER:
            RenderCanonTowerVisual(c, o, b);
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

    switch (o->Type)
    {
        case MODEL_NPC_CAPATULT_ATT:
            RenderAttackCatapultMesh(o, b);
            return true;

        case MODEL_NPC_BARRIER:
            Vector(0.3f, 0.3f, 1.f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh,
                          BITMAP_WATER + WaterTextureNumber);
            Vector(0.3f, 1.f, 0.3f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh,
                          BITMAP_WATER + ((int)(WorldTime * 0.01f) % 32));
            return true;

        case MODEL_CASTLE_GATE1:
            if (o->CurrentAction == MONSTER01_DIE)
            {
                RetireCharacterObject(o);
                PlayBuffer(SOUND_HIT_GATE2);
                b->RenderMeshEffect(0, MODEL_GATE_PART1);
            }
            else
            {
                b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
            }
            return false;

        case MODEL_GUARDIAN_STATUE:
            RenderGuardianStatueMesh(o, b);
            return true;

        case MODEL_LIFE_STONE:
            RenderLifeStoneMesh(o, b);
            return true;
    }

    return false;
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
