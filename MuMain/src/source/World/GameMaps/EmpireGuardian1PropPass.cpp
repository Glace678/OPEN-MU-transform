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

bool GMEmpireGuardian1::RenderObjectMesh(OBJECT* o, BMD* b, bool ExtraMon)
{
    if (gMapManager.IsEmpireGuardian1() == false && gMapManager.IsEmpireGuardian2() == false &&
        gMapManager.IsEmpireGuardian3() == false && gMapManager.IsEmpireGuardian4() == false)
    {
        return false;
    }

    switch (o->Type)
    {
        case 0:
        case 1:
        case 3:
        case 44:
        case 81:
            o->m_bRenderAfterCharacter = true;
            return true;

        case 37: {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        }
            return true;

        case 41:  // sos_bobpu
        {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            float Luminosity = sinf(WorldTime * 0.002f) * 0.5f + 0.6f;
            Vector(Luminosity * b->BodyLight[0], Luminosity * b->BodyLight[1], Luminosity * b->BodyLight[2],
                   b->BodyLight);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        }
            return true;

        case 47:  // Gateflag
        {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            Vector(1.2f, 1.2f, 1.2f, b->BodyLight);
            b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
            return true;

        case 48:  // Gateflag2
        {
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            Vector(1.1f, 1.1f, 1.1f, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
            return true;

        case 49: {
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        }
            return true;

        case 55: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
            return true;

        case 64: {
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
        }
            return true;

        case 70: {
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        }
            return true;

        case 115: {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);

            o->BlendMeshTexCoordV = (int)WorldTime % 25000 * 0.0004f;
            b->StreamMesh         = 1;
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);

            o->BlendMeshTexCoordV = (int)WorldTime % 25000 * -0.0004f;
            b->StreamMesh         = 3;
            b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->StreamMesh = -1;

            vec3_t vRelativePos, vWorldPos, Light, Angle;
            Vector(0, 0, 0, vRelativePos);
            Vector(1.f, 1.f, 1.f, Light);
            Vector(0.f, 0.f, 0.f, Angle);
            b->TransformPosition(BoneTransform[9], vRelativePos, vWorldPos, false);

            if (0.0f < o->AnimationFrame && o->AnimationFrame < 0.4f)
            {
                if (o->SubType == 100)
                {
                    CreateEffect(MODEL_PROJECTILE, vWorldPos, Angle, Light, 0, o);
                    o->SubType = 101;
                }
            }
            else if (7.0f < o->AnimationFrame && o->AnimationFrame < 7.5f)
            {
                if (o->SubType == 101)
                {
                    o->SubType = 100;
                }
            }
        }
            return true;

        case 117: {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);

            o->BlendMeshTexCoordV = (int)WorldTime % 25000 * 0.0004f;
            b->StreamMesh         = 1;
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);

            o->BlendMeshTexCoordV = (int)WorldTime % 25000 * -0.0004f;
            b->StreamMesh         = 4;
            b->RenderMesh(4, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->StreamMesh = -1;

            vec3_t vRelativePos, vWorldPos, Light, Angle;
            Vector(0, 0, 0, vRelativePos);
            Vector(1.f, 1.f, 1.f, Light);
            Vector(0.f, 0.f, 0.f, Angle);
            b->TransformPosition(BoneTransform[9], vRelativePos, vWorldPos, false);

            if (0.0f < o->AnimationFrame && o->AnimationFrame < 0.4f)
            {
                if (o->SubType == 100)
                {
                    CreateEffect(MODEL_PROJECTILE, vWorldPos, Angle, Light, 0, o);
                    o->SubType = 101;
                }
            }
            else if (7.0f < o->AnimationFrame && o->AnimationFrame < 7.5f)
            {
                if (o->SubType == 101)
                {
                    o->SubType = 100;
                }
            }
        }
            return true;

        case MODEL_PROJECTILE: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
            return true;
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
        case MODEL_STATUE_CRUSH_EFFECT_PIECE04: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
            return true;

        case MODEL_RAYMOND:
        case MODEL_LUCAS:
        case MODEL_EVIL_GATE:
        case MODEL_LION_GATE:
        case MODEL_STATUE:
        case MODEL_DEVIL_LORD:
        case MODEL_QUARTER_MASTER:
        case MODEL_DEFENDER: {
            RenderMonster(o, b, ExtraMon);
        }
            return true;
    }

    return false;
}

bool GMEmpireGuardian1::RenderObjectVisual(OBJECT* o, BMD* b)
{
    if (gMapManager.IsEmpireGuardian1() == false)
        return false;

    vec3_t p, Position, Light;
    Vector(0.f, 30.f, 0.f, Position);
    Vector(0.f, 0.f, 0.f, p);

    switch (o->Type)
    {
        case 12: {
            vec3_t vPos, vRelativePos, vLight1, vLight2;
            float  flumi  = absf(sinf(WorldTime * 0.0008)) * 0.9f + 0.1f;
            float  fScale = o->Scale * 0.3f * flumi;
            Vector(0.f, 0.f, 0.f, vPos);
            Vector(8.f, -3.f, -3.f, vRelativePos);
            Vector(flumi, flumi, flumi, vLight1);
            Vector(0.9f, 0.1f, 0.1f, vLight2);
            b->TransformPosition(BoneTransform[2], vRelativePos, vPos);
            CreateSprite(BITMAP_SHINY + 5, vPos, 0.5f, vLight2, o);
            CreateSprite(BITMAP_SHINY + 5, vPos, fScale, vLight1, o);
            Vector(3.f, -3.f, -3.5f, vRelativePos);
            b->TransformPosition(BoneTransform[3], vRelativePos, vPos);
            CreateSprite(BITMAP_SHINY + 5, vPos, 0.5f, vLight2, o);
            CreateSprite(BITMAP_SHINY + 5, vPos, fScale, vLight1, o);
        }
            return true;

        case 20: {
            if (o->AnimationFrame > 5.4f && o->AnimationFrame < 6.5f && rand_fps_check(1))
            {
                vec3_t Angle;
                for (int i = 0; i < 4; ++i)
                {
                    Vector((float)(rand() % 60 + 60 + 90), 0.f, o->Angle[2] + 180, Angle);
                    CreateJoint(BITMAP_JOINT_SPARK, o->Position, o->Position, Angle, 5, o);
                }
                CreateParticle(BITMAP_SPARK, o->Position, Angle, o->Light, 11);
            }
            else if (o->AnimationFrame > 15.4f && o->AnimationFrame < 16.5f && rand_fps_check(1))
            {
                vec3_t Angle;
                for (int i = 0; i < 4; ++i)
                {
                    Vector((float)(rand() % 60 + 60 + 90), 0.f, o->Angle[2], Angle);
                    CreateJoint(BITMAP_JOINT_SPARK, o->Position, o->Position, Angle, 5, o);
                }
                CreateParticle(BITMAP_SPARK, o->Position, Angle, o->Light, 11);
            }
        }
            return true;

        case 37: {
            Vector(0.f, 0.f, 0.f, p);
            b->TransformPosition(BoneTransform[1], p, Position);

            float fLumi;
            fLumi = (sinf(WorldTime * 0.039f) + 1.0f) * 0.2f + 0.6f;
            vec3_t vLightFire;
            Vector(fLumi * 0.7f, fLumi * 0.7f, fLumi * 0.7f, vLightFire);
            CreateSprite(BITMAP_FLARE, Position, 4.0f * o->Scale, vLightFire, o);
        }
            return true;

        case 50: {
            vec3_t vPos, vRelativePos, vLight1, vLight2, vAngle;
            Vector(0.f, 0.f, 0.f, vPos);
            Vector(0.f, 0.f, 5.f, vRelativePos);
            Vector(0.0f, -1.0f, 0.0f, vAngle);
            Vector(0.05f, 0.1f, 0.3f, vLight1);
            Vector(1.f, 1.f, 1.f, vLight2);

            for (int i = 2; i <= 7; i++)
            {
                b->TransformPosition(BoneTransform[i], vRelativePos, vPos);
                CreateParticleFpsChecked(BITMAP_FIRE_HIK3_MONO, vPos, vAngle, vLight1, 4, o->Scale * 0.6f);
                CreateParticleFpsChecked(BITMAP_FIRE_HIK3_MONO, vPos, vAngle, vLight2, 4, o->Scale * 0.3f);
            }
        }
            return true;

        case 51: {
            if (o->AnimationFrame > 5.4f && o->AnimationFrame < 6.5f)
            {
                vec3_t Angle;
                for (int i = 0; i < 4; ++i)
                {
                    Vector((float)(rand() % 60 + 60 + 90), 0.f, o->Angle[2] + 180, Angle);
                    CreateJointFpsChecked(BITMAP_JOINT_SPARK, o->Position, o->Position, Angle, 5, o);
                }
                CreateParticleFpsChecked(BITMAP_SPARK, o->Position, Angle, o->Light, 11);
            }
        }
            return true;

        case 64: {
            if ((o->AnimationFrame > 9.5f && o->AnimationFrame < 11.5f) ||
                (o->AnimationFrame > 23.5f && o->AnimationFrame < 25.5f))
            {
                float  Matrix[3][4];
                vec3_t vAngle, vDirection, vPosition;
                Vector(0.f, 0.f, o->Angle[2] + 90, vAngle);
                AngleMatrix(vAngle, Matrix);
                Vector(0.f, 30.0f, 0.f, vDirection);
                VectorRotate(vDirection, Matrix, vPosition);
                VectorAdd(vPosition, o->Position, Position);

                Vector(0.04f, 0.03f, 0.02f, Light);
                for (int i = 0; i < 3; ++i)
                {
                    CreateParticleFpsChecked(BITMAP_CLOUD, Position, o->Angle, Light, 22, o->Scale, o);
                }
            }
        }
            return true;

        case 79: {
            vec3_t vLightFire;
            Vector(1.0f, 0.2f, 0.0f, vLightFire);
            CreateSprite(BITMAP_LIGHT, o->Position, 2.0f * o->Scale, vLightFire, o);

            vec3_t vLight;
            Vector(1.0f, 1.0f, 1.0f, vLight);

            switch (rand() % 3)
            {
                case 0:
                    CreateParticleFpsChecked(BITMAP_FIRE_HIK1, o->Position, o->Angle, vLight, 0, o->Scale);
                    break;
                case 1:
                    CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, o->Position, o->Angle, vLight, 4, o->Scale);
                    break;
                case 2:
                    CreateParticleFpsChecked(BITMAP_FIRE_HIK3, o->Position, o->Angle, vLight, 0, o->Scale);
                    break;
            }
        }
            return true;

        case 80: {
            float fLumi;
            fLumi = (sinf(WorldTime * 0.04f) + 1.0f) * 0.3f + 0.4f;
            vec3_t vLightFire;
            Vector(fLumi * 0.1f, fLumi * 0.1f, fLumi * 0.5f, vLightFire);
            CreateSprite(BITMAP_LIGHT, o->Position, 8.0f * o->Scale, vLightFire, o);
        }
            return true;

        case 82: {
            CreateParticleFpsChecked(BITMAP_WATERFALL_5, o->Position, o->Angle, Light, 9, o->Scale);
        }
            return true;

        case 83: {
            Vector(1.f, 1.f, 1.f, Light);
            CreateParticleFpsChecked(BITMAP_WATERFALL_3, o->Position, o->Angle, Light, 14, o->Scale);
        }
            return true;

        case 84: {
            Vector(1.f, 1.f, 1.f, Light);
            if (rand_fps_check(8))
            {
                CreateParticleFpsChecked(BITMAP_WATERFALL_2, o->Position, o->Angle, Light, 4, o->Scale);
            }
        }
            return true;

        case 85: {
            vec3_t vLight;
            Vector(0.5f, 0.5f, 0.5f, vLight);
            int iWorldTime = (int)WorldTime;
            int iRemainder = iWorldTime % 200;

            if (iRemainder >= 0 && iRemainder <= 1)
            {
                int iRand = rand() % 4 + 4;
                for (int i = 0; i < iRand; ++i)
                {
                    CreateEffectFpsChecked(BITMAP_FLAME, o->Position, o->Angle, vLight, 6, NULL, -1, 0, o->Scale);
                }
            }
        }
            return true;

        case 86: {
            if (rand_fps_check(6))
            {
                Vector(0.05f, 0.02f, 0.01f, Light);
                CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, Light, 21, o->Scale, o);
            }
        }
            return true;

        case 129: {
            if (rand_fps_check(6))
            {
                Vector(0.01f, 0.02f, 0.05f, Light);
                CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, Light, 21, o->Scale, o);
            }
        }
            return true;

        case 130: {
            if (rand_fps_check(6))
            {
                Vector(0.01f, 0.05f, 0.02f, Light);
                CreateParticle(BITMAP_CLOUD, o->Position, o->Angle, Light, 21, o->Scale, o);
            }
        }
            return true;

        case 131: {
            if (rand_fps_check(3))
            {
                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, Light, 22, o->Scale);

                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, Light, 21, o->Scale * 2.0f, o);
            }
        }
            return true;

        case 132: {
            if (rand_fps_check(3))
            {
                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, Light, 60, o->Scale, o);

                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, Light, 60, o->Scale, o);

                Vector(1.f, 1.f, 1.f, Light);
                CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, Light, 21, o->Scale * 2.0f, o);
            }
        }
            return true;
    }

    return false;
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
