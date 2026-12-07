// Purpose: Kalima creature movement and one-shot armor transitions.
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

constexpr float BigMonInterval = 4000.0f;
static const BYTE ACTION_DESTROY_WIZ_DEF = 33;
static const BYTE ACTION_DESTROY_DEF     = 34;
int CreateBigMon(OBJECT* o)
{
    if (gMapManager.InHellas() == false)
        return 0;

    if (runtime.lastBigMonster < WorldTime - BigMonInterval)
    {
        runtime.lastBigMonster = WorldTime;
        o->Live            = true;
        OpenMonsterModel(MONSTER_MODEL_BAHAMUT);
        o->Type          = MODEL_BAHAMUT;
        o->Scale         = 2.5f + (float)(rand() % 3 + 6) * 0.05f;
        o->Alpha         = 1.f;
        o->AlphaTarget   = o->Alpha;
        o->LightEnable   = false;
        o->Velocity      = (float)(rand() % 10 + 10) * 0.04f;
        o->Gravity       = rand() % 3 - 1.5f;
        o->LightEnable   = true;
        o->AlphaEnable   = false;
        o->SubType       = 0;
        o->HiddenMesh    = 5;
        o->BlendMesh     = -1;
        o->LifeTime      = 200;
        o->CurrentAction = MONSTER01_WALK;
        SetAction(o, o->CurrentAction);
        Vector(0.f, 0.f, 90.f - rand() % 30 - 15, o->Angle);
        Vector(Hero->Object.Position[0] - 1000 - rand() % 200, Hero->Object.Position[1] - 500 + rand() % 200,
               Hero->Object.Position[2] - 800.f, o->Position);
    }
    else
    {
        o->Live = false;
    }
    return 1;
}

void MoveBigMon(OBJECT* o)
{
    o->Angle[2] += o->Gravity * FPS_ANIMATION_FACTOR;

    if (rand_fps_check(5))
    {
        o->Gravity *= -1;
    }

    if (o->LifeTime < 20)
    {
        constexpr double fadePerReferenceFrame = 1.0 / 1.2;
        constexpr double referenceFrameMs = 40.0;
        const double elapsedMs = referenceFrameMs * Core::Time::SanitizeFrameScale(FPS_ANIMATION_FACTOR);
        const double decayPerMs = std::log(fadePerReferenceFrame) / referenceFrameMs;
        o->Alpha *= static_cast<float>(std::exp(decayPerMs * elapsedMs));
        o->Velocity += 0.5f * FPS_ANIMATION_FACTOR;
        o->Angle[0] += 2.f * FPS_ANIMATION_FACTOR;
    }

    if (o->LifeTime < 0)
        o->Live = false;
}
void SetActionDestroy_Def(OBJECT* o)
{
    if (o->Type != MODEL_PLAYER)
    {
        if (g_isCharacterBuff(o, eBuff_WizDefense))
        {
            o->AI = ACTION_DESTROY_WIZ_DEF;
            g_CharacterUnRegisterBuff(o, eBuff_WizDefense);
        }
        else if (g_isCharacterBuff(o, eBuff_Defense))
        {
            o->AI = ACTION_DESTROY_DEF;
            g_CharacterUnRegisterBuff(o, eBuff_Defense);
        }
    }
}

namespace
{
void EmitWarcraftHole(OBJECT& object, BMD& model)
{
    if (!object.BoneTransform || model.NumBones <= 8)
        return;

    vec3_t offset{};
    vec3_t position;
    vec3_t red{1.0f, 0.1f, 0.0f};
    model.TransformPosition(object.BoneTransform[8], offset, position, true);
    CreateParticle(BITMAP_HOLE, position, object.Angle, red, 0, 3.0f);
}

void AdvanceWarcraftHole(OBJECT& object, BMD& model)
{
    if (object.CurrentAction != 1)
    {
        runtime.warcraftSmoke.erase(&object);
        return;
    }

    const int due = runtime.warcraftSmoke[&object].Consume(WorldTime);
    for (int tick = 0; tick < due; ++tick)
    {
        if (static_cast<int>(object.LifeTime) == 0)
            EmitWarcraftHole(object, model);
        object.LifeTime += 1.0f;
        if (object.LifeTime >= 5.0f)
            object.LifeTime = 0.0f;
    }
}

void EmitDefenseMeshDebris(const OBJECT& object, const BMD& model, int style)
{
    constexpr int defenseMesh = 6;
    if (!model.Meshs || model.NumMeshs <= defenseMesh || !object.BoneTransform)
        return;

    const auto& mesh = model.Meshs[defenseMesh];
    if (!mesh.Vertices || !mesh.Triangles)
        return;

    vec3_t angle{};
    vec3_t light{1.0f, 1.0f, 1.0f};
    for (int face = 0; face < mesh.NumTriangles; ++face)
    {
        const auto& triangle = mesh.Triangles[face];
        if (triangle.Polygon < 3 || triangle.Polygon > 4)
            continue;
        for (int corner = 0; corner < triangle.Polygon; ++corner)
        {
            const int vertexIndex = triangle.VertexIndex[corner];
            if (vertexIndex < 0 || vertexIndex >= mesh.NumVertices)
                continue;
            const auto& vertex = mesh.Vertices[vertexIndex];
            if (vertex.Node < 0 || vertex.Node >= model.NumBones || vertex.Node >= MAX_BONES)
                continue;
            vec3_t position;
            VectorTransform(vertex.Position, object.BoneTransform[vertex.Node], position);
            VectorScale(position, object.Scale, position);
            VectorAdd(position, object.Position, position);
            CreateEffect(MODEL_STONE_COFFIN + 1, position, angle, light, style);
        }
    }
}

void ConsumeDefenseBreak(OBJECT& object, const BMD& model)
{
    const bool hasDefenseMesh = object.Type == MODEL_SHRIKER ||
                               (object.Type == MODEL_DEATH_CENTURION && object.SubType == 9);
    const auto action = object.AI;
    if (!hasDefenseMesh || (action != ACTION_DESTROY_WIZ_DEF && action != ACTION_DESTROY_DEF))
        return;

    object.AI = 0;
    EmitDefenseMeshDebris(object, model, action == ACTION_DESTROY_WIZ_DEF ? 2 : 3);
    PlayBuffer(SOUND_HIT_CRISTAL);
}
}
void MonsterMoveWaterSmoke(OBJECT* o)
{
    if (o->CurrentAction == MONSTER01_WALK)
    {
        vec3_t Position;
        Vector(o->Position[0] + rand() % 200 - 100, o->Position[1] + rand() % 200 - 100, o->Position[2], Position);
        CreateParticleFpsChecked(BITMAP_SMOKE + 1, Position, o->Angle, o->Light);
    }
}
void MonsterDieWaterSmoke(OBJECT* o)
{
    if (o->CurrentAction == MONSTER01_DIE && o->AnimationFrame >= 8.f && o->AnimationFrame < 9.f)
    {
        vec3_t Position;
        for (int i = 0; i < 20; i++)
        {
            Vector(1.f, 1.f, 1.f, o->Light);
            Vector(o->Position[0] + (float)(rand() % 64 - 32), o->Position[1] + (float)(rand() % 64 - 32),
                   o->Position[2] + (float)(rand() % 32 - 16), Position);
            CreateParticleFpsChecked(BITMAP_SMOKE + 1, Position, o->Angle, o->Light, 1);
        }
    }
}

bool MoveHellasMonsterVisual(OBJECT* o, BMD* b)
{
    vec3_t Position, p;
    vec3_t Light;

    ConsumeDefenseBreak(*o, *b);

    switch (o->Type)
    {
        case MODEL_WARCRAFT:
            AdvanceWarcraftHole(*o, *b);
            if (o->CurrentAction == 0)
            {
                Position[0] = o->Position[0] + rand() % 200 - 100;
                Position[1] = o->Position[1] + rand() % 100 - 50;
                Position[2] = o->Position[2];

                CreateParticleFpsChecked(BITMAP_SMOKE + 1, Position, o->Angle, o->Light);
                CreateParticleFpsChecked(BITMAP_SMOKE + 1, Position, o->Angle, o->Light);
                CreateEffectFpsChecked(MODEL_STONE1, o->Position, o->Angle, o->Light);
                CreateEffectFpsChecked(MODEL_STONE2, o->Position, o->Angle, o->Light);
            }
            o->BlendMesh      = 1;
            o->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.5f + 0.5f;
            return true;

        case MODEL_DEATH_ANGEL:
            o->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.7f + 0.3f;
            return true;

        case MODEL_ILLUSION_OF_KUNDUN:
            hellas::detail::UpdateKundunDeath(*o, *b);
            if (!o->BoneTransform || b->NumBones <= 6)
                return true;
            if (rand_fps_check(2))
            {
                Vector(2.f, 30.f, 0.f, p);
                b->TransformPosition(o->BoneTransform[6], p, Position, true);
                Vector(1.0f, 0.2f, 0.0f, Light);
                CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, Light, 17);
            }
            return true;

        case MODEL_BLOOD_SOLDIER:
            return true;

        case MODEL_AEGIS:
            return true;

        case MODEL_DEATH_CENTURION:
            return true;

        case MODEL_NECRON:
            o->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.7f + 0.3f;
            return true;

        case MODEL_SHRIKER:
            if (o->CurrentAction != MONSTER01_DIE)
            {
                if (rand_fps_check(2))
                {
                    Vector(2.f, 30.f, 0.f, p);
                    b->TransformPosition(o->BoneTransform[31], p, Position, true);
                    if (o->SubType == 9)
                    {
                        Vector(1.0f, 0.0f, 0.0f, Light);
                    }
                    else
                    {
                        Vector(0.0f, 0.3f, 1.0f, Light);
                    }
                    CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, Light, 17);
                }
            }
            return true;
    }

    return false;
}
