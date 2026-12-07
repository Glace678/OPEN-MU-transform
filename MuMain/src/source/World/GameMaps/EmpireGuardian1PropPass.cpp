// Purpose: First Empire Guardian stage props and weather visuals.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Empire Guardian map handlers and the active encounter.
// Invariant: map behavior stays scoped to its owning world.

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

namespace
{
bool IsAnyEmpireGuardianMap()
{
    return gMapManager.IsEmpireGuardian1() || gMapManager.IsEmpireGuardian2() ||
           gMapManager.IsEmpireGuardian3() || gMapManager.IsEmpireGuardian4();
}

bool IsCrushDebrisOrProjectileModel(int modelType)
{
    switch (modelType)
    {
        case MODEL_PROJECTILE:
        case MODEL_DOOR_CRUSH_EFFECT_PIECE01:
        case MODEL_DOOR_CRUSH_EFFECT_PIECE02:
        case MODEL_DOOR_CRUSH_EFFECT_PIECE03:
        case MODEL_DOOR_CRUSH_EFFECT_PIECE04:
        case MODEL_DOOR_CRUSH_EFFECT_PIECE05:
        case MODEL_DOOR_CRUSH_EFFECT_PIECE06:
        case MODEL_DOOR_CRUSH_EFFECT_PIECE07:
        case MODEL_DOOR_CRUSH_EFFECT_PIECE08:
        case MODEL_DOOR_CRUSH_EFFECT_PIECE09:
        case MODEL_DOOR_CRUSH_EFFECT_PIECE10:
        case MODEL_DOOR_CRUSH_EFFECT_PIECE11:
        case MODEL_DOOR_CRUSH_EFFECT_PIECE12:
        case MODEL_DOOR_CRUSH_EFFECT_PIECE13:
        case MODEL_STATUE_CRUSH_EFFECT_PIECE01:
        case MODEL_STATUE_CRUSH_EFFECT_PIECE02:
        case MODEL_STATUE_CRUSH_EFFECT_PIECE03:
        case MODEL_STATUE_CRUSH_EFFECT_PIECE04:
            return true;
    }
    return false;
}

bool IsDelegatedMonsterModel(int modelType)
{
    switch (modelType)
    {
        case MODEL_RAYMOND:
        case MODEL_LUCAS:
        case MODEL_EVIL_GATE:
        case MODEL_LION_GATE:
        case MODEL_STATUE:
        case MODEL_DEVIL_LORD:
        case MODEL_QUARTER_MASTER:
        case MODEL_DEFENDER:
            return true;
    }
    return false;
}

bool TryRenderTorchAndFountainPropMesh(OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case 37:
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            return true;
        case 41: {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            float luminosity = sinf(WorldTime * 0.002f) * 0.5f + 0.6f;
            Vector(luminosity * b->BodyLight[0], luminosity * b->BodyLight[1], luminosity * b->BodyLight[2],
                   b->BodyLight);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            return true;
        }
        case 49:
        case 70:
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            return true;
    }
    return false;
}

bool TryRenderFlagAndMechanismPropMesh(OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case 47:
            for (int meshIndex = 0; meshIndex <= 2; ++meshIndex)
            {
                b->RenderMesh(meshIndex, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                              o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            }
            Vector(1.2f, 1.2f, 1.2f, b->BodyLight);
            b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            return true;
        case 48:
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            Vector(1.1f, 1.1f, 1.1f, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            return true;
        case 55:
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            return true;
        case 64:
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            Vector(1.0f, 0.0f, 0.0f, b->BodyLight);
            b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            return true;
    }
    return false;
}

void UpdateProjectileTrapTrigger(OBJECT* o, BMD* b)
{
    vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
    vec3_t worldPos;
    vec3_t whiteLight = {1.0f, 1.0f, 1.0f};
    vec3_t zeroAngle = {0.0f, 0.0f, 0.0f};
    b->TransformPosition(BoneTransform[9], zeroOffset, worldPos, false);

    if (0.0f < o->AnimationFrame && o->AnimationFrame < 0.4f && o->SubType == 100)
    {
        CreateEffect(MODEL_PROJECTILE, worldPos, zeroAngle, whiteLight, 0, o);
        o->SubType = 101;
    }
    else if (7.0f < o->AnimationFrame && o->AnimationFrame < 7.5f && o->SubType == 101)
    {
        o->SubType = 100;
    }
}

void RenderProjectileTrapMesh(OBJECT* o, BMD* b, bool hasExtraBaseMesh, int reverseStreamMesh)
{
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    if (hasExtraBaseMesh)
    {
        b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
    }

    o->BlendMeshTexCoordV = static_cast<int>(WorldTime) % 25000 * 0.0004f;
    b->StreamMesh = 1;
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);

    o->BlendMeshTexCoordV = static_cast<int>(WorldTime) % 25000 * -0.0004f;
    b->StreamMesh = reverseStreamMesh;
    b->RenderMesh(reverseStreamMesh, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->StreamMesh = -1;

    UpdateProjectileTrapTrigger(o, b);
}

void RenderEyeStatuePropVisual(OBJECT* o, BMD* b)
{
    vec3_t worldPos = {0.0f, 0.0f, 0.0f};
    vec3_t relativePos;
    vec3_t pulseLight;
    vec3_t coreLight = {0.9f, 0.1f, 0.1f};
    float lumi = absf(sinf(WorldTime * 0.0008)) * 0.9f + 0.1f;
    float scale = o->Scale * 0.3f * lumi;
    Vector(lumi, lumi, lumi, pulseLight);

    Vector(8.0f, -3.0f, -3.0f, relativePos);
    b->TransformPosition(BoneTransform[2], relativePos, worldPos);
    CreateSprite(BITMAP_SHINY + 5, worldPos, 0.5f, coreLight, o);
    CreateSprite(BITMAP_SHINY + 5, worldPos, scale, pulseLight, o);

    Vector(3.0f, -3.0f, -3.5f, relativePos);
    b->TransformPosition(BoneTransform[3], relativePos, worldPos);
    CreateSprite(BITMAP_SHINY + 5, worldPos, 0.5f, coreLight, o);
    CreateSprite(BITMAP_SHINY + 5, worldPos, scale, pulseLight, o);
}

void RenderSparkBurstPropVisual(OBJECT* o, bool checkSecondWindow)
{
    if (!checkSecondWindow)
    {
        if (o->AnimationFrame > 5.4f && o->AnimationFrame < 6.5f)
        {
            vec3_t sparkAngle;
            for (int i = 0; i < 4; ++i)
            {
                Vector(static_cast<float>(rand() % 60 + 60 + 90), 0.0f, o->Angle[2] + 180, sparkAngle);
                CreateJointFpsChecked(BITMAP_JOINT_SPARK, o->Position, o->Position, sparkAngle, 5, o);
            }
            CreateParticleFpsChecked(BITMAP_SPARK, o->Position, sparkAngle, o->Light, 11);
        }
        return;
    }

    if (o->AnimationFrame > 5.4f && o->AnimationFrame < 6.5f && rand_fps_check(1))
    {
        vec3_t sparkAngle;
        for (int i = 0; i < 4; ++i)
        {
            Vector(static_cast<float>(rand() % 60 + 60 + 90), 0.0f, o->Angle[2] + 180, sparkAngle);
            CreateJoint(BITMAP_JOINT_SPARK, o->Position, o->Position, sparkAngle, 5, o);
        }
        CreateParticle(BITMAP_SPARK, o->Position, sparkAngle, o->Light, 11);
    }
    else if (o->AnimationFrame > 15.4f && o->AnimationFrame < 16.5f && rand_fps_check(1))
    {
        vec3_t sparkAngle;
        for (int i = 0; i < 4; ++i)
        {
            Vector(static_cast<float>(rand() % 60 + 60 + 90), 0.0f, o->Angle[2], sparkAngle);
            CreateJoint(BITMAP_JOINT_SPARK, o->Position, o->Position, sparkAngle, 5, o);
        }
        CreateParticle(BITMAP_SPARK, o->Position, sparkAngle, o->Light, 11);
    }
}

void RenderTorchAndBrazierPropVisual(OBJECT* o, BMD* b)
{
    if (o->Type == 37)
    {
        vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
        vec3_t worldPos;
        b->TransformPosition(BoneTransform[1], zeroOffset, worldPos);
        float lumi = (sinf(WorldTime * 0.039f) + 1.0f) * 0.2f + 0.6f;
        vec3_t fireLight = {lumi * 0.7f, lumi * 0.7f, lumi * 0.7f};
        CreateSprite(BITMAP_FLARE, worldPos, 4.0f * o->Scale, fireLight, o);
    }
    else if (o->Type == 50)
    {
        vec3_t worldPos = {0.0f, 0.0f, 0.0f};
        vec3_t relativePos = {0.0f, 0.0f, 5.0f};
        vec3_t angle = {0.0f, -1.0f, 0.0f};
        vec3_t outerLight = {0.05f, 0.1f, 0.3f};
        vec3_t coreLight = {1.0f, 1.0f, 1.0f};
        for (int boneIndex = 2; boneIndex <= 7; ++boneIndex)
        {
            b->TransformPosition(BoneTransform[boneIndex], relativePos, worldPos);
            CreateParticleFpsChecked(BITMAP_FIRE_HIK3_MONO, worldPos, angle, outerLight, 4, o->Scale * 0.6f);
            CreateParticleFpsChecked(BITMAP_FIRE_HIK3_MONO, worldPos, angle, coreLight, 4, o->Scale * 0.3f);
        }
    }
    else if (o->Type == 80)
    {
        float lumi = (sinf(WorldTime * 0.04f) + 1.0f) * 0.3f + 0.4f;
        vec3_t beaconLight = {lumi * 0.1f, lumi * 0.1f, lumi * 0.5f};
        CreateSprite(BITMAP_LIGHT, o->Position, 8.0f * o->Scale, beaconLight, o);
    }
}

void RenderMechanismSteamPropVisual(OBJECT* o)
{
    bool inFirstWindow = o->AnimationFrame > 9.5f && o->AnimationFrame < 11.5f;
    bool inSecondWindow = o->AnimationFrame > 23.5f && o->AnimationFrame < 25.5f;
    if (!inFirstWindow && !inSecondWindow)
    {
        return;
    }

    float rotationMatrix[3][4];
    vec3_t angle = {0.0f, 0.0f, o->Angle[2] + 90};
    vec3_t direction = {0.0f, 30.0f, 0.0f};
    vec3_t rotatedOffset;
    vec3_t emitPos;
    vec3_t steamLight = {0.04f, 0.03f, 0.02f};

    AngleMatrix(angle, rotationMatrix);
    VectorRotate(direction, rotationMatrix, rotatedOffset);
    VectorAdd(rotatedOffset, o->Position, emitPos);
    for (int i = 0; i < 3; ++i)
    {
        CreateParticleFpsChecked(BITMAP_CLOUD, emitPos, o->Angle, steamLight, 22, o->Scale, o);
    }
}

void RenderFirePitPropVisual(OBJECT* o)
{
    vec3_t fireGlow = {1.0f, 0.2f, 0.0f};
    CreateSprite(BITMAP_LIGHT, o->Position, 2.0f * o->Scale, fireGlow, o);

    vec3_t whiteLight = {1.0f, 1.0f, 1.0f};
    switch (rand() % 3)
    {
        case 0:
            CreateParticleFpsChecked(BITMAP_FIRE_HIK1, o->Position, o->Angle, whiteLight, 0, o->Scale);
            break;
        case 1:
            CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, o->Position, o->Angle, whiteLight, 4, o->Scale);
            break;
        case 2:
            CreateParticleFpsChecked(BITMAP_FIRE_HIK3, o->Position, o->Angle, whiteLight, 0, o->Scale);
            break;
    }
}

void RenderWaterfallAndFlameBurstVisual(OBJECT* o)
{
    vec3_t whiteLight = {1.0f, 1.0f, 1.0f};
    if (o->Type == 82)
    {
        CreateParticleFpsChecked(BITMAP_WATERFALL_5, o->Position, o->Angle, whiteLight, 9, o->Scale);
    }
    else if (o->Type == 83)
    {
        CreateParticleFpsChecked(BITMAP_WATERFALL_3, o->Position, o->Angle, whiteLight, 14, o->Scale);
    }
    else if (o->Type == 84)
    {
        if (rand_fps_check(8))
        {
            CreateParticleFpsChecked(BITMAP_WATERFALL_2, o->Position, o->Angle, whiteLight, 4, o->Scale);
        }
    }
    else if (o->Type == 85)
    {
        vec3_t flameLight = {0.5f, 0.5f, 0.5f};
        int remainder = static_cast<int>(WorldTime) % 200;
        if (remainder >= 0 && remainder <= 1)
        {
            int burstCount = rand() % 4 + 4;
            for (int i = 0; i < burstCount; ++i)
            {
                CreateEffectFpsChecked(BITMAP_FLAME, o->Position, o->Angle, flameLight, 6, NULL, -1, 0, o->Scale);
            }
        }
    }
}

bool TryRenderAmbientCloudAndSmokeVisual(OBJECT* o)
{
    vec3_t light;
    switch (o->Type)
    {
        case 86:
            if (rand_fps_check(6))
            {
                Vector(0.05f, 0.02f, 0.01f, light);
                CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, light, 21, o->Scale, o);
            }
            return true;
        case 129:
            if (rand_fps_check(6))
            {
                Vector(0.01f, 0.02f, 0.05f, light);
                CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, light, 21, o->Scale, o);
            }
            return true;
        case 130:
            if (rand_fps_check(6))
            {
                Vector(0.01f, 0.05f, 0.02f, light);
                CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, light, 21, o->Scale, o);
            }
            return true;
        case 131:
            if (rand_fps_check(3))
            {
                Vector(1.0f, 1.0f, 1.0f, light);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, light, 22, o->Scale);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, light, 21, o->Scale * 2.0f, o);
            }
            return true;
        case 132:
            if (rand_fps_check(3))
            {
                Vector(1.0f, 1.0f, 1.0f, light);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, light, 60, o->Scale, o);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, light, 60, o->Scale, o);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, light, 21, o->Scale * 2.0f, o);
            }
            return true;
    }
    return false;
}
}  // namespace

bool GMEmpireGuardian1::RenderObjectMesh(OBJECT* o, BMD* b, bool ExtraMon)
{
    if (!IsAnyEmpireGuardianMap())
    {
        return false;
    }

    if (o->Type == 0 || o->Type == 1 || o->Type == 3 || o->Type == 44 || o->Type == 81)
    {
        o->m_bRenderAfterCharacter = true;
        return true;
    }
    if (TryRenderTorchAndFountainPropMesh(o, b) || TryRenderFlagAndMechanismPropMesh(o, b))
    {
        return true;
    }
    if (o->Type == 115)
    {
        RenderProjectileTrapMesh(o, b, false, 3);
        return true;
    }
    if (o->Type == 117)
    {
        RenderProjectileTrapMesh(o, b, true, 4);
        return true;
    }
    if (IsCrushDebrisOrProjectileModel(o->Type))
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }
    if (IsDelegatedMonsterModel(o->Type))
    {
        RenderMonster(o, b, ExtraMon);
        return true;
    }

    return false;
}

bool GMEmpireGuardian1::RenderObjectVisual(OBJECT* o, BMD* b)
{
    if (gMapManager.IsEmpireGuardian1() == false)
    {
        return false;
    }

    switch (o->Type)
    {
        case 12:
            RenderEyeStatuePropVisual(o, b);
            return true;
        case 20:
            RenderSparkBurstPropVisual(o, true);
            return true;
        case 37:
        case 50:
        case 80:
            RenderTorchAndBrazierPropVisual(o, b);
            return true;
        case 51:
            RenderSparkBurstPropVisual(o, false);
            return true;
        case 64:
            RenderMechanismSteamPropVisual(o);
            return true;
        case 79:
            RenderFirePitPropVisual(o);
            return true;
        case 82:
        case 83:
        case 84:
        case 85:
            RenderWaterfallAndFlameBurstVisual(o);
            return true;
    }

    return TryRenderAmbientCloudAndSmokeVisual(o);
}

void GMEmpireGuardian1::RenderAfterObjectMesh(OBJECT* o, BMD* b, bool ExtraMon)
{
    if (gMapManager.IsEmpireGuardian1() == false)
        return;

    switch (o->Type)
    {
        case 0:
        case 1:
        case 3:
        case 44: {
            float fLumi;
            fLumi = (sinf(WorldTime * 0.0015f) + 1.0f) * 0.4f + 0.2f;

            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 2, fLumi, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        break;

        case 81: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        break;
    }
}

void GMEmpireGuardian1::RenderFrontSideVisual()
{
    switch (m_runtime.weather)
    {
        case WEATHER_FOG: {
            EnableAlphaBlend();
            glColor3f(0.6f, 0.6f, 0.9f);
            float WindX2 = (float)((int)WorldTime % 100000) * 0.00005f;
            float WindY2 = (float)((int)WorldTime % 100000) * 0.00008f;
            RenderBitmapUV(BITMAP_CHROME + 2, 0.f, 0.f, (float)REFERENCE_WIDTH, (float)REFERENCE_HEIGHT - 45.f, WindX2,
                           WindY2, 2.0f, 2.0f);
            float WindX = -(float)((int)WorldTime % 100000) * 0.00005f;
            RenderBitmapUV(BITMAP_CHROME + 2, 0.f, 0.f, (float)REFERENCE_WIDTH, (float)REFERENCE_HEIGHT - 45.f, WindX,
                           0.f, 0.3f, 0.3f);
        }
        break;
        case WEATHER_STORM: {
            if (rand_fps_check(20))
            {
                EnableAlphaBlend();
                glColor3f(0.7f, 0.7f, 0.9f);
                float WindX2 = (float)((int)WorldTime % 100000) * 0.0006f;
                float WindY2 = -(float)((int)WorldTime % 100000) * 0.0006f;
                RenderBitmapUV(BITMAP_CHROME + 2, 0.f, 0.f, (float)REFERENCE_WIDTH, (float)REFERENCE_HEIGHT - 45.f,
                               WindX2, WindY2, 3.0f, 2.0f);
                WindX2 = -(float)((int)WorldTime % 100000) * 0.0006f;
                WindY2 = (float)((int)WorldTime % 100000) * 0.0006f;
                RenderBitmapUV(BITMAP_CHROME + 2, 0.f, 0.f, (float)REFERENCE_WIDTH, (float)REFERENCE_HEIGHT - 45.f,
                               WindX2, WindY2, 3.0f, 2.0f);
            }
        }
        break;
    }
}
