// Place and render linked weapons, guild insignia and equipment shadows in submission order.
// Called synchronously by the character pipeline; traversal and random draws retain their original order.
#include "stdafx.h"
#include "Engine/Object/CharacterPipelineInternal.h"
#include "Engine/Object/PlayerActionState.h"
#include "Render/Models/BMDPoseMath.h"
#include "Scenes/MainScene.h"
#include "Audio/DSPlaySound.h"
#include "Core/Time/FrameScaling.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "GameLogic/Social/MonkSystem.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/ScopedLinkedPose.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "World/MapInfra/w_MapHeaders.h"
#include <array>
#include <cstring>


void RenderGuild(OBJECT* o, int Type, vec3_t vPos)
{
    EnableAlphaTest();
    EnableCullFace();
    glColor3f(1.f, 1.f, 1.f);
    BindTexture(BITMAP_GUILD);
    GlobalUBO::Instance().PushModel();
    GlobalUBO::Instance().SetModel(o->Position, 1.0f);

    float  Matrix[3][4];
    vec3_t Angle;
    VectorCopy(o->Angle, Angle);
    Angle[2] += 90.f + 45.f;
    Angle[1] += 45.f;
    Angle[0] += 80.f;
    AngleMatrix(Angle, Matrix);
    Matrix[0][3] = 20.f;
    Matrix[1][3] = -5.f;
    if (Type == MODEL_THUNDER_HAWK_ARMOR && Type != -1)
    {
        Matrix[2][3] = -18.f;  //-5
    }
    else
    {
        Matrix[2][3] = -10.f;  //-5
    }

    if (vPos != NULL)
    {
        Matrix[0][3] = vPos[0];
        Matrix[1][3] = vPos[1];
        Matrix[2][3] = vPos[2];
    }

    R_ConcatTransforms(o->BoneTransform[26], Matrix, ParentMatrix);
    RenderPlane3D(5.f, 7.f, ParentMatrix);

    GlobalUBO::Instance().PopModel();
    DisableCullFace();
}

void RenderBrightEffect(BMD* b, int Bitmap, int Link, float Scale, vec3_t Light, OBJECT* o)
{
    vec3_t p, Position;
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[Link], p, Position, true);
    CreateSprite(Bitmap, Position, Scale, Light, o);
}

OBJECT g_ItemObject[ITEM_ETC + MAX_ITEM_INDEX];

namespace
{
void SetStatueWeaponTransform(int type, vec3_t angle, float matrix[3][4])
{
    vec3_t offset;
    if (type == MODEL_DIVINE_STAFF_OF_ARCHANGEL || type == MODEL_DIVINE_SWORD_OF_ARCHANGEL)
    {
        Vector(90.f, 0.f, 90.f, angle);
        Vector(0.f, 80.f, 120.f, offset);
    }
    else if (type == MODEL_DIVINE_CB_OF_ARCHANGEL)
    {
        Vector(10.f, 0.f, 0.f, angle);
        Vector(0.f, 110.f, 80.f, offset);
    }
    else
    {
        return;
    }
    AngleMatrix(angle, matrix);
    for (int axis = 0; axis < 3; ++axis)
        matrix[axis][3] = offset[axis];
}
}

namespace
{
struct LinkedWeaponEffectScratch
{
    CHARACTER* character;
    OBJECT* owner;
    OBJECT* item;
    BMD* model;
    int modelType;
    vec3_t& relative;
    vec3_t& worldPosition;
    vec3_t& light;
    float luminosity;
};

void RenderTigerBowAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& Light = scratch.light;
    const int Type = scratch.modelType;
    auto& Luminosity = scratch.luminosity;
    if (Type == MODEL_CHAOS_NATURE_BOW)
    {
        Vector(Luminosity * 0.6f, Luminosity * 1.f, Luminosity * 0.8f, Light);

        for (int i = 13; i <= 18; i++)
            RenderBrightEffect(b, BITMAP_SHINY + 1, i, 1.f, Light, o);
    }
    else if (Type == MODEL_CELESTIAL_BOW)
    {
        Vector(Luminosity * 0.5f, Luminosity * 0.5f, Luminosity * 0.8f, Light);

        for (int i = 13; i <= 18; i++)
            RenderBrightEffect(b, BITMAP_SHINY + 1, i, 1.f, Light, o);

        for (int i = 5; i <= 8; i++)
            RenderBrightEffect(b, BITMAP_SHINY + 1, i, 1.f, Light, o);
    }
    else
    {
        Vector(Luminosity * 1.f, Luminosity * 0.6f, Luminosity * 0.2f, Light);
        RenderBrightEffect(b, BITMAP_SHINY + 1, 2, 1.f, Light, o);
        RenderBrightEffect(b, BITMAP_SHINY + 1, 6, 1.f, Light, o);
    }
}

void RenderDivineStaffOfArchangelAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 1.f, Luminosity * 0.3f, Luminosity * 0.1f, Light);

    for (int i = 0; i < 10; ++i)
    {
        vec3_t Light2;
        Vector(0.4f, 0.4f, 0.4f, Light2);
        Vector(i * 30.f - 180.f, -40.f, 0.f, p);
        b->TransformPosition(BoneTransform[0], p, Position, true);

        if (rand_fps_check(3))
        {
            CreateSprite(BITMAP_SHINY + 1, Position, 0.6f, Light2, o, (float)(rand() % 360));
        }
        CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);
    }
}

void RenderSylphWindBowAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.8f, 0.8f, 0.2f, Light);
    Vector(0.f, 0.f, 0.f, p);
    if (rand_fps_check(2))
    {
        b->TransformPosition(BoneTransform[4], p, Position, true);
        CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 11, 0.8f);

        b->TransformPosition(BoneTransform[12], p, Position, true);
        CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 11, 0.8f);
    }
    Vector(0.5f, 0.5f, 0.1f, Light);
    b->TransformPosition(BoneTransform[7], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);

    b->TransformPosition(BoneTransform[15], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);

    Vector(20.f, 0.f, 0.f, p);
    Vector(1.0f, 1.0f, 0.4f, Light);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 0.8f, Light, o);
    CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);
}

void RenderSoleilScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(1.0f, 0.3f, 0.0f, Light);

    float fRendomPos   = (float)(rand() % 60) / 20.0f - 1.5f;
    float fRendomScale = (float)(rand() % 10) / 20.0f + 1.4f;
    Vector(0.f, -100.f + fRendomPos, fRendomPos, p);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale, Light, o);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale - 0.3f, Light, o, 20.0f);

    fRendomPos   = (float)(rand() % 60) / 20.0f - 1.5f;
    fRendomScale = (float)(rand() % 10) / 20.0f + 1.0f;
    Vector(0.f, -100.f + fRendomPos, fRendomPos, p);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, fRendomScale + 0.3f, Light, o);

    fRendomPos   = (float)(rand() % 40) / 20.0f - 1.0f;
    fRendomScale = (float)(rand() % 8) / 20.0f + 0.4f;
    Vector(0.f, 100.f + fRendomPos, fRendomPos, p);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale, Light, o);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale - 0.2f, Light, o, 90.0f);
}

void RenderBoneBladeAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    float fLight = (float)sinf((WorldTime) * 0.4f) * 0.25f + 0.7f;
    Vector(fLight, fLight - 0.5f, fLight - 0.5f, Light);

    Vector(5.f, -22.f, -10.f, p);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    CreateSprite(BITMAP_LIGHT + 1, Position, 0.75f, Light, o);

    Vector(-5.f, -22.f, -10.f, p);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    CreateSprite(BITMAP_LIGHT + 1, Position, 0.75f, Light, o);
}

void RenderExplosionBladeAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    float fRendomPos   = (float)(rand() % 60) / 20.0f - 1.5f;
    float fRendomScale = (float)(rand() % 30) / 20.0f + 1.5f;
    float fLight       = (float)sinf((WorldTime) * 0.7f) * 0.2f + 0.5f;

    float fRotation  = (WorldTime * 0.0006f) * 360.0f;
    float fRotation2 = (WorldTime * 0.0006f) * 360.0f;

    Vector(0.2f, 0.2f, fLight, Light);

    Vector(0.f, fRendomPos, fRendomPos, p);
    b->TransformPosition(BoneTransform[4], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale, Light, o, fRotation);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale - 0.4f, Light, o, 90.f + fRotation2);
    Vector(0.0f, 0.0f, 0.0f, p);
    CreateSprite(BITMAP_LIGHT, Position, 2.3f, Light, o);

    Vector(30.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[4], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);

    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[6], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);

    b->TransformPosition(BoneTransform[7], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);

    b->TransformPosition(BoneTransform[8], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.0f, Light, o);
}

void RenderGrandViperStaffAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.4f, 0.4f, 0.4f, Light);
    float fRendomPos   = (float)(rand() % 60) / 20.0f - 1.5f;
    float fRendomScale = (float)(rand() % 15) / 20.0f + 1.8f;
    Vector(0.f, -170.f + fRendomPos, 0.f + fRendomPos, p);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    CreateSprite(BITMAP_SPARK + 1, Position, fRendomScale, Light, o);

    VectorCopy(Position, o->EyeLeft);

    if (rand_fps_check(1))
    {
        CreateJoint(BITMAP_JOINT_ENERGY, Position, Position, o->Angle, 17, o, 30.f);
    }

    fRendomPos   = (float)(rand() % 60) / 20.0f - 1.5f;
    fRendomScale = (float)(rand() % 15) / 20.0f + 1.0f;
    Vector(0.f, -170.f + fRendomPos, 0.f + fRendomPos, p);
    Vector(1.0f, 0.4f, 1.0f, Light);
    CreateSprite(BITMAP_LIGHT, Position, fRendomScale, Light, o);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale, Light, o);
    CreateSprite(BITMAP_SHINY + 1, Position, fRendomScale - 0.3f, Light, o, 90.0f);
    if (rand_fps_check(1))
    {
        CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 11, 2.0f);
    }

    float fLight    = (float)sinf((WorldTime) * 0.7f) * 0.2f + 0.5f;
    float fRotation = (WorldTime * 0.0006f) * 360.0f;

    Vector(fLight - 0.1f, 0.1f, fLight - 0.1f, Light);
    Vector(0.f, 10.0f, 0.0f, p);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.5f, Light, o, fRotation);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.2f, Light, o, 90.0f + fRotation);

    Vector(-40.f, -10.0f, 0.0f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.0f, Light, o, fRotation);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.7f, Light, o, 90.0f + fRotation);

    Vector(-160.f, -5.0f, 0.0f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.2f, Light, o, fRotation);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.0f, Light, o, 90.0f + fRotation);
}

void RenderDaybreakAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    // Light
    Vector(0.6f, 0.6f, 0.6f, Light);

    Vector(0.f, 0.f, 3.f, p);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT + 1, Position, 0.45f, Light, o);

    Vector(0.f, 0.f, -3.f, p);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT + 1, Position, 0.45f, Light, o);

    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.7f, Light, o);

    float fScale    = 0.5f + (float)(rand() % 100) / 180;
    float fRotation = (WorldTime * 0.0006f) * 360.0f;
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, fScale, Light, o, fRotation);

    // Flare01.jpg
    float fLight = (float)sinf((WorldTime) * 0.4f) * 0.25f + 0.6f;
    Vector(fLight, fLight, fLight, Light);
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 3.f, Light, o, 0.f);
}

void RenderSwordDancerAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    float        fLight, fScale, fRotation;
    static float fPosition = 0.0f;
    static int   iRandom   = 2;

    Vector(1.0f, 0.1f, 0.0f, Light);
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.0f, Light, o);  // flare01.jpg

    fScale    = (float)(rand() % 30) / 60.0f + 0.2f;
    fLight    = (float)sinf((WorldTime) * 0.7f) * 0.2f + 0.3f;
    fRotation = (WorldTime * 0.0006f) * 360.0f;
    Vector(0.1f + fLight, 0.2f, 0.0f, Light);
    CreateSprite(BITMAP_LIGHT + 3, Position, fScale, Light, o, fRotation);  // impact01.jpg

    Vector(1.0f - fLight, 0.0f, 0.0f, Light);
    if (fPosition >= 20.0f)
    {
        iRandom   = rand() % 5 + 2;  // 2 ~ 6
        fPosition = 0.0f;
        //Vector(1.0f, 0.0f, 0.0f, Light);
    }
    else
        fPosition += 1.5f;
    Vector(0.f, fPosition, 0.f, p);
    b->TransformPosition(BoneTransform[iRandom], p, Position, true);
    CreateSprite(BITMAP_WATERFALL_4, Position, 0.7f, Light, o);
    Vector(0.1f, 0.1f, 0.1f, Light);
    CreateSprite(BITMAP_WATERFALL_2, Position, 0.3f, Light, o);

    // Flare01
    fLight = (float)sinf((WorldTime) * 0.4f) * 0.25f + 0.2f;
    Vector(0.8f + fLight, 0.1f, 0.f, Light);
    Vector(0.f, 0.f, 0.f, p);
    for (int i = 0; i < 5; ++i)
    {
        b->TransformPosition(BoneTransform[2 + i], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, 1.1f, Light, o);
    }

    if (o->CurrentAction == PLAYER_RUN_TWO_HAND_SWORD_TWO && gMapManager.WorldActive != WD_10HEAVEN &&
        rand_fps_check(2))
    {
        if (!g_Direction.m_CKanturu.IsMayaScene())
        {
            Vector(1.f, 1.f, 1.f, Light);
            Vector(0.f, 0.f, 0.f, p);
            b->TransformPosition(BoneTransform[6], p, Position, true);
            Position[0] += rand() % 30 - 15.f;
            Position[1] += rand() % 30 - 15.f;
            Position[2] += 20.f;

            vec3_t Angle;
            for (int i = 0; i < 4; i++)
            {
                Vector((float)(rand() % 60 + 60 + 90), 0.f, o->Angle[2], Angle);  //(float)(rand()%30),Angle);
                CreateJoint(BITMAP_JOINT_SPARK, Position, Position, Angle);
                CreateParticle(BITMAP_SPARK, Position, Angle, Light);
            }
        }
    }
}

void RenderShiningScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    float fScale;
    Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.3f + 0.1f;
    fScale     = (float)(rand() % 10) / 30.0f + 1.7f;

    Vector(0.f, 0.f, 0.f, p);

    Vector(0.8f + Luminosity, 0.5f + Luminosity, 0.1f + Luminosity, Light);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, fScale, Light, o);

    Vector(0.7f, 0.5f, 0.3f, Light);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 3.f, Light, o);

    Vector(0.8f, 0.6f, 0.4f, Light);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);

    Vector(0.8f, 0.6f, 0.4f, Light);
    b->TransformPosition(BoneTransform[3], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.2f, Light, o);
}

void RenderAlbatrossBowAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    float fLight;
    fLight = (float)sinf((WorldTime) * 0.4f) * 0.25f;
    Vector(0.0f, 0.7f, 0.0f, Light);
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[10], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.2f, Light, o);

    b->TransformPosition(BoneTransform[28], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.2f, Light, o);

    b->TransformPosition(BoneTransform[34], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.2f, Light, o);

    b->TransformPosition(BoneTransform[16], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.2f, Light, o);

    Vector(0.f, 0.f, 0.f, p);
    Vector(0.3f, 0.9f, 0.2f, Light);
    if (rand_fps_check(2))
    {
        b->TransformPosition(BoneTransform[10], p, Position, true);
        CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 14, 0.05f);
        b->TransformPosition(BoneTransform[28], p, Position, true);
        CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 14, 0.05f);
        b->TransformPosition(BoneTransform[34], p, Position, true);
        CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 14, 0.05f);
        b->TransformPosition(BoneTransform[16], p, Position, true);
        CreateParticle(BITMAP_SPARK + 1, Position, o->Angle, Light, 14, 0.05f);
    }
}

void RenderPlatinaStaffAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    float fLight, fScale, fRotation;
    fLight = (float)sinf((WorldTime) * 0.7f) * 0.2f + 0.3f;
    Vector(0.f, 0.f, 0.f, p);

    // flare01
    Vector(0.7f, 0.7f, 0.7f, Light);
    fScale = (float)(rand() % 10) / 500.0f;
    b->TransformPosition(BoneTransform[9], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 0.3f + fScale, Light, o);
    //			Vector(0.1f, 0.5f, 0.1f, Light);
    //			CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);

    Vector(0.2f, 0.6f + fLight, 0.2f, Light);
    fScale = (float)(rand() % 10) / 500.0f;
    b->TransformPosition(BoneTransform[9], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 4.0f + fScale, Light, o);

    // shiny02
    Vector(0.4f, 0.5f + fLight, 0.4f, Light);
    fScale    = (float)(rand() % 30) / 60.0f;
    fRotation = (WorldTime * 0.0004f) * 360.0f;
    b->TransformPosition(BoneTransform[9], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.2f + fScale, Light, o, -fRotation);

    // magic_ground1
    Vector(0.6f, 1.f, 0.6f, Light);
    fScale    = (float)(rand() % 10) / 500.0f;
    fRotation = (WorldTime * 0.0006f) * 360.0f;
    b->TransformPosition(BoneTransform[9], p, Position, true);
    CreateSprite(BITMAP_MAGIC, Position, 0.25f + fScale, Light, o, fRotation);

    // 5, 6, 7, 8 flare01 , 10, 11, 12, 13
    Vector(0.f, 0.f, 0.f, p);

    for (int i = 0; i < 4; ++i)
    {
        Vector(0.1f, 0.8f, 0.1f, Light);
        b->TransformPosition(BoneTransform[5 + i], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, 0.2f, Light, o);
        Vector(0.5f, 0.5f, 0.5f, Light);
        b->TransformPosition(BoneTransform[10 + i], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
    }

    Vector(0.1f, 0.8f, 0.1f, Light);
    b->TransformPosition(BoneTransform[4], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.6f + fScale, Light, o, fRotation);

    Vector(0.6f, 1.f, 0.6f, Light);
    fScale    = (float)(rand() % 10) / 500.0f;
    fRotation = (WorldTime * 0.0006f) * 360.0f;
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_MAGIC, Position, 0.15f + fScale, Light, o, fRotation);
    Vector(0.8f, 0.8f, 0.8f, Light);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 0.7f + fScale, Light, o, -fRotation);
    Vector(0.1f, 1.0f, 0.1f, Light);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.5f + fScale, Light, o, fRotation);

    Vector(0.2f, 0.6f + fLight, 0.2f, Light);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f + fScale, Light, o);
}

void RenderStaffOfKundunAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.3f + 0.7f;

    Vector(0.f, 0.f, 0.f, p);
    Vector(Luminosity * 0.f, Luminosity * 0.5f, Luminosity * 1.f, Light);

    auto Rotation = (float)(rand() % 360);
    b->TransformPosition(BoneTransform[5], p, Position, true);
    Vector(Luminosity * 0.f, Luminosity * 0.5f, Luminosity * 1.f, Light);
    CreateSprite(BITMAP_LIGHT, Position, 1.f, Light, o);
    Vector(0.5f, 0.5f, 0.5f, Light);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.5f, Light, o, Rotation);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.5f, Light, o, 360.f - Rotation);

    b->TransformPosition(BoneTransform[6], p, Position, true);
    Vector(Luminosity * 0.f, Luminosity * 0.5f, Luminosity * 1.f, Light);
    CreateSprite(BITMAP_LIGHT, Position, 1.f, Light, o);
    Vector(0.5f, 0.5f, 0.5f, Light);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.5f, Light, o, Rotation);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.5f, Light, o, 360.f - Rotation);

    b->TransformPosition(BoneTransform[8], p, Position, true);
    Vector(Luminosity * 0.f, Luminosity * 0.5f, Luminosity * 1.f, Light);
    CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);
    Vector(0.5f, 0.5f, 0.5f, Light);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, Rotation);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, 360.f - Rotation);
}

void RenderGreatLordScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    auto Rotation = (float)(rand() % 360);
    Luminosity    = (float)sinf((WorldTime) * 0.002f) * 0.3f + 0.7f;

    Vector(0.f, 0.f, 0.f, p);

    b->TransformPosition(BoneTransform[1], p, Position, true);
    Vector(Luminosity * 0.f, Luminosity * 0.5f, Luminosity * 1.f, Light);
    CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);
    Vector(0.5f, 0.5f, 0.5f, Light);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, Rotation);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o, 360.f - Rotation);
}

void RenderDivineSwordOfArchangelAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 1.f, Luminosity * 0.3f, Luminosity * 0.1f, Light);

    Vector(0.f, 0.f, 0.f, p);

    for (int i = 0; i < 7; ++i)
    {
        vec3_t Light2;
        Vector(0.4f, 0.4f, 0.4f, Light2);
        b->TransformPosition(BoneTransform[i + 2], p, Position, true);

        if (rand_fps_check(3))
        {
            CreateSprite(BITMAP_SHINY + 1, Position, 0.6f, Light2, o, (float)(rand() % 360));
        }
        CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);
    }

    if (((o->CurrentAction < PLAYER_WALK_MALE || o->CurrentAction > PLAYER_RUN_RIDE_WEAPON) &&
         (o->CurrentAction < PLAYER_ATTACK_SKILL_SWORD1 || o->CurrentAction > PLAYER_ATTACK_SKILL_SWORD5)))
    {
        vec3_t pos, delta, angle;

        Vector(0.f, 0.f, 0.f, p);
        Vector(-90.f, (float)(rand() % 360), o->Angle[2] - 45, angle);
        b->TransformPosition(BoneTransform[3], p, pos, true);
        b->TransformPosition(BoneTransform[2], p, Position, true);

        VectorSubtract(pos, Position, delta);
    }
}

void RenderDivineCbOfArchangelAura(LinkedWeaponEffectScratch& scratch)
{
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
        Vector(Luminosity * 1.f, Luminosity * 0.3f, Luminosity * 0.1f, Light);
        /*
            for ( i=0; i<4; ++i )
            {
                vec3_t Light2;
                Vector ( 0.4f, 0.4f, 0.4f, Light2 );
                Vector(0.f,i*30.f-10.f,0.f,p);
                b->TransformPosition(BoneTransform[0],p,Position,true);

                if ( rand_fps_check(3) )
                {
                    CreateSprite(BITMAP_SHINY+1,Position,0.6f,Light2, o, ( float)( rand()%360));
                }
                CreateSprite(BITMAP_LIGHT,Position,1.f,Light,o);
            }
    */
}

void RenderGreatReignCrossbowAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(0.f, 0.f, 10.f, p);

    for (int i = 1; i < 6; ++i)
    {
        Vector(Luminosity * 0.5f, Luminosity * 0.5f, Luminosity * 0.8f, Light);
        b->TransformPosition(BoneTransform[i], p, Position, true);

        CreateSprite(BITMAP_SHINY + 1, Position, 1.f, Light, o);

        if (i == 5)
        {
            Vector(1.f, 1.f, 1.f, Light);
            CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);
        }
        else
            CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);
    }
}

void RenderGrandSoulShieldAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 0.6f, Luminosity * 0.6f, Luminosity * 2.f, Light);

    Vector(15.f, -15.f, 0.f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_SHINY + 1, Position, 1.5f, Light, o);
    CreateSprite(BITMAP_LIGHT, Position, Luminosity + 1.5f, Light, o);
}

void RenderElementalMaceAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 1.f, Luminosity * 0.9f, Luminosity * 0.f, Light);

    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);

    Vector(0.5f, 0.5f, 0.5f, Light);
    CreateSprite(BITMAP_LIGHT, Position, sinf(WorldTime * 0.002f) + 0.5f, Light, o);
}

void RenderBattleScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    float Scale = sinf(WorldTime * 0.001f) + 1.f;
    Vector(Luminosity * 0.2f, Luminosity * 0.1f, Luminosity * 3.f, Light);
    Vector(-15.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, Scale, Light, o);
    Vector(10.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, Scale, Light, o);

    Scale      = sinf(WorldTime * 0.01f) * 360;
    Luminosity = sinf(WorldTime * 0.001f) * 0.5f + 0.5f;
    Vector(Luminosity, Luminosity, Luminosity, Light);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.6f, Light, o, 360 - Scale);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.6f, Light, o, Scale);
}

void RenderMasterScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    for (int i = 1; i < 5; i++)
    {
        Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.35f + 0.65f;
        Vector(Luminosity * 0.6f, Luminosity * 0.8f, Luminosity * 1.f, Light);
        Vector(-10.f, 0.f, 0.f, p);
        b->TransformPosition(BoneTransform[i + 1], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, /*Luminosity**/ 1.f, Light, o);

        if (i == 3)
        {
            Vector(0.5f, 0.5f, 0.5f, Light);
            CreateSprite(BITMAP_SHINY + 1, Position, 0.6f, Light, o, rand() % 360);
        }
    }
}

void RenderGreatScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Luminosity = sinf(WorldTime * 0.001f) * 0.5f + 0.7f;
    Vector(Luminosity * 1.f, Luminosity * 0.8f, Luminosity * 0.6f, Light);
    Vector(0.f, 0.f, 0.f, p);

    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
    CreateSprite(BITMAP_SHINY + 1, Position, Luminosity * 0.5f, Light, o);

    Vector(Luminosity * -10.f, 0.f, 0.f, p);
    Vector(0.6f, 0.8f, 1.f, Light);
    Luminosity = rand() % 360;
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 0.7f, Light, o);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.5f, Light, o, Luminosity);
    CreateSprite(BITMAP_SHINY + 1, Position, 0.4f, Light, o, 360 - Luminosity);
}

void RenderLordScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(1.f, 0.6f, 0.3f, Light);
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[1], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);

    for (int i = 0; i < 3; ++i)
    {
        Vector(i * 15.f - 10.f, 0.f, 0.f, p);
        b->TransformPosition(BoneTransform[2], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);
        CreateSprite(BITMAP_SHINY + 1, Position, 0.4f, Light, o, rand() % 360);
    }
}

void RenderDivineScepterOfArchangelAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 1.f, Luminosity * 0.3f, Luminosity * 0.1f, Light);
    Vector(0.f, 0.f, 0.f, p);
    vec3_t Light2;
    Vector(0.4f, 0.4f, 0.4f, Light2);
    b->TransformPosition(BoneTransform[0], p, Position, true);
    if (rand_fps_check(3))
    {
        CreateSprite(BITMAP_SHINY + 1, Position, 0.6f, Light2, o, (float)(rand() % 360));
    }
    CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);
}

void RenderKnightBladeAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    for (int i = 0; i < 2; i++)
    {
        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(BoneTransform[i + 1], p, Position, true);
        Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.35f + 0.65f;
        Vector(Luminosity * 0.43f, Luminosity * 0.14f, Luminosity * 0.6f, Light);
        CreateSprite(BITMAP_LIGHT, Position, Luminosity * 0.9f, Light, o);
        Vector(0.3f, 0.3f, 0.3f, Light);
        CreateSprite(BITMAP_LIGHT, Position, float(sinf(WorldTime * 0.002f) * 0.5f) + 0.4f, Light, o);
    }
}

void RenderArrowViperBowAura(LinkedWeaponEffectScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    float Scale = sinf(WorldTime * 0.001f) + 1.f;
    Vector(Luminosity * 3.f, Luminosity, Luminosity, Light);
    Vector(0.f, 0.f, 0.f, p);
    b->TransformPosition(BoneTransform[6], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, Scale * 0.8f, Light, o);
    b->TransformPosition(BoneTransform[2], p, Position, true);
    CreateSprite(BITMAP_LIGHT, Position, Scale * 0.8f, Light, o);

    float Rotation = sinf(WorldTime * 0.01f) * 360;
    Luminosity     = sinf(WorldTime * 0.001f) * 0.3 + 0.3f;
    Vector(Luminosity, Luminosity, Luminosity, Light);
    if (!c->SafeZone)
    {
        Vector(10.f, 0.f, 0.f, p);
        b->TransformPosition(BoneTransform[9], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, Scale * 0.8f, Light, o);
        Vector(Luminosity * 3.0f, Luminosity, Luminosity, Light);
        CreateSprite(BITMAP_SHINY + 1, Position, 0.8f, Light, o, 360 - Rotation);
        CreateSprite(BITMAP_SHINY + 1, Position, 0.8f, Light, o, Rotation);
    }
}

void RenderDarkReignBladeAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    if (o->CurrentAction == PLAYER_RUN_TWO_HAND_SWORD_TWO && gMapManager.WorldActive != WD_10HEAVEN &&
        rand_fps_check(2))
    {
        if (!g_Direction.m_CKanturu.IsMayaScene())
        {
            Vector(1.f, 1.f, 1.f, Light);
            Vector(0.f, 0.f, 0.f, p);
            b->TransformPosition(BoneTransform[1], p, Position, true);
            Position[0] += rand() % 30 - 15.f;
            Position[1] += rand() % 30 - 15.f;
            Position[2] += 20.f;

            vec3_t Angle;
            for (int i = 0; i < 4; i++)
            {
                Vector((float)(rand() % 60 + 60 + 90), 0.f, o->Angle[2], Angle);  //(float)(rand()%30),Angle);
                CreateJoint(BITMAP_JOINT_SPARK, Position, Position, Angle);
                CreateParticle(BITMAP_SPARK, Position, Angle, Light);
            }
        }
    }
}

void RenderDragonSpearAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 0.2f, Luminosity * 0.1f, Luminosity * 0.8f, Light);
    Vector(0.f, 0.f, 0.f, p);

    for (int i = 1; i < 9; i++)
    {
        b->TransformPosition(BoneTransform[i], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);
    }
}

void RenderFlambergeAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.8f, 0.6f, 0.2f, Light);
    b->TransformByObjectBone(Position, Object, 11);  // Gold01
    CreateSprite(BITMAP_LIGHT, Position, 0.6f, Light, o);
    CreateSprite(BITMAP_LIGHT, Position, 0.6f, Light, o);

    Vector(0.3f, 0.8f, 0.7f, Light);
    b->TransformByObjectBone(Position, Object, 12);  // b01
    CreateSprite(BITMAP_LIGHT, Position, 0.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 13);  // n02
    CreateSprite(BITMAP_LIGHT, Position, 0.5f, Light, o);

    b->TransformByObjectBone(Position, Object, 12);  // n04
    CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);
    b->TransformByObjectBone(Position, Object, 13);  // b03
    CreateSprite(BITMAP_LIGHT, Position, 0.3f, Light, o);

    Vector(0.9f, 0.1f, 0.1f, Light);
    b->TransformByObjectBone(Position, Object, 1);  // Zx01
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.8f, Light, o);
    b->TransformByObjectBone(Position, Object, 2);  // Zx02
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.7f, Light, o);
    b->TransformByObjectBone(Position, Object, 3);  // Zx03
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.7f, Light, o);
    b->TransformByObjectBone(Position, Object, 4);  // Zx04
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.7f, Light, o);
    b->TransformByObjectBone(Position, Object, 5);  // Zx05
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.6f, Light, o);
    b->TransformByObjectBone(Position, Object, 6);  // Zx06
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 7);  // Zx07
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.5f, Light, o);
}

void RenderSwordBreakerAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.1f, 0.9f, 0.1f, Light);

    b->TransformByObjectBone(Position, Object, 1);  // Zx01
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.6f, Light, o);
    b->TransformByObjectBone(Position, Object, 2);  // Zx02
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 3);  // Zx03
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 4);  // Zx04
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 5);  // Zx05
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.4f, Light, o);
    b->TransformByObjectBone(Position, Object, 6);  // Zx06
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.3f, Light, o);
    b->TransformByObjectBone(Position, Object, 7);  // Zx07
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.3f, Light, o);

    for (int i = 1; i <= 7; i++)
    {
        if (!rand_fps_check(4))
        {
            continue;
        }

        Vector(0.f, 0.f, 0.f, Position);
        b->TransformByObjectBone(Position, Object, i);
        CreateParticle(BITMAP_WATERFALL_4, Position, Object->Angle, Light, 12, 0.5f, Object);
    }
}

void RenderImperialSwordAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    float fRendomScale = (float)((rand() % 15) / 30.0f) + 0.5f;
    Vector(0.f, 0.f, 0.f, Position);
    Vector(0.1f, 0.4f, 0.9f, Light);
    b->TransformPosition(BoneTransform[8], Position, p, true);  // Zx01
    CreateSprite(BITMAP_FLARE_BLUE, p, 0.4f, o->Light, o);
    CreateSprite(BITMAP_SHINY + 6, p, fRendomScale, Light, o);

    // 잔상 Zx01
    vec3_t vColor;
    VectorCopy(p, o->EyeLeft);
    Vector(0.f, 0.f, 0.9f, vColor);
    if (rand_fps_check(1))
    {
        CreateJoint(BITMAP_JOINT_ENERGY, p, p, o->Angle, 17, o, 25.f);
        //CreateEffect(MODEL_EFFECT_TRACE, p, o->Angle, vColor, 0, NULL, -1, 0, 0, 0, 25.f);
    }

    b->TransformPosition(BoneTransform[9], Position, p, true);  // Zx02
    CreateSprite(BITMAP_FLARE_BLUE, p, 0.4f, o->Light, o);
    CreateSprite(BITMAP_SHINY + 6, p, fRendomScale, Light, o);
    b->TransformPosition(BoneTransform[10], Position, p, true);  // Zx03
    CreateSprite(BITMAP_FLARE_BLUE, p, 0.4f, o->Light, o);
    CreateSprite(BITMAP_SHINY + 6, p, 0.4f, Light, o);
    b->TransformPosition(BoneTransform[11], Position, p, true);  // Zx04
    CreateSprite(BITMAP_FLARE_BLUE, p, 0.4f, o->Light, o);
    CreateSprite(BITMAP_SHINY + 6, p, 0.4f, Light, o);

    // 칼주변
    Vector(0.0f, 0.3f, 0.7f, Light);
    b->TransformPosition(BoneTransform[2], Position, p, true);  // rx01
    CreateSprite(BITMAP_LIGHTMARKS, p, 1.0f, Light, o);
    b->TransformPosition(BoneTransform[3], Position, p, true);  // rx02
    CreateSprite(BITMAP_LIGHTMARKS, p, 0.8f, Light, o);
    b->TransformPosition(BoneTransform[4], Position, p, true);  // rx03
    CreateSprite(BITMAP_LIGHTMARKS, p, 0.6f, Light, o);
    b->TransformPosition(BoneTransform[5], Position, p, true);  // rx04
    CreateSprite(BITMAP_LIGHTMARKS, p, 0.4f, Light, o);
    b->TransformPosition(BoneTransform[6], Position, p, true);  // Zx05
    CreateSprite(BITMAP_LIGHTMARKS, p, 0.2f, Light, o);
    b->TransformPosition(BoneTransform[7], Position, p, true);  // Zx06
    CreateSprite(BITMAP_LIGHTMARKS, p, 0.1f, Light, o);
}

void RenderFrostMaceAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    vec3_t vDPos;
    Vector(0.5f, 0.8f, 0.5f, Light);
    // Zx04
    b->TransformByObjectBone(Position, Object, 11);
    CreateSprite(BITMAP_SHINY + 6, Position, 0.2f, Light, o);
    // Zx05
    b->TransformByObjectBone(Position, Object, 10);
    CreateSprite(BITMAP_SHINY + 6, Position, 0.2f, Light, o);

    Vector(0.9f, 0.1f, 0.3f, Light);
    // Zx02
    b->TransformByObjectBone(Position, Object, 9);
    CreateSprite(BITMAP_SHINY + 6, Position, 0.2f, Light, o);
    // Zx03
    b->TransformByObjectBone(Position, Object, 8);
    CreateSprite(BITMAP_SHINY + 6, Position, 0.2f, Light, o);
    // Zx01
    b->TransformByObjectBone(Position, Object, 1);
    CreateSprite(BITMAP_SHINY + 6, Position, 0.2f, Light, o);
    CreateSprite(BITMAP_LIGHT, Position, 0.8f, Light, o);

    Vector(0.5f, 0.8f, 0.6f, Light);
    // Zx001
    b->TransformByObjectBone(Position, Object, 24);
    CreateSprite(BITMAP_SHINY + 6, Position, 0.3f, Light, o);
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);
    CreateSprite(BITMAP_PIN_LIGHT, Position, 0.5f, Light, o, ((int)(WorldTime * 0.04f) % 360));
    CreateSprite(BITMAP_PIN_LIGHT, Position, 0.7f, Light, o, -((int)(WorldTime * 0.03f) % 360));
    CreateSprite(BITMAP_PIN_LIGHT, Position, 0.9f, Light, o, ((int)(WorldTime * 0.02f) % 360));

    if (rand_fps_check(3))
    {
        float fTemp = Position[2];
        Position[2] -= 15.f;
        Vector(0.5f, 0.8f, 0.8f, Light);
        CreateParticle(BITMAP_CLUD64, Position, o->Angle, Light, 9, 0.4f);
        Position[2] = fTemp;
    }

    Vector(0.5f, 0.8f, 0.6f, Light);
    vDPos[0] = Position[0] + ((float)(rand() % 20 - 10) * 3.f);
    vDPos[1] = Position[1] + ((float)(rand() % 20 - 10) * 3.f);
    vDPos[2] = Position[2] + ((float)(rand() % 20 - 10) * 3.f);

    if (rand_fps_check(10))
    {
        CreateEffect(MODEL_STAR_SHINE, vDPos, o->Angle, Light, 0, Object, -1, 0, 0, 0, 0.22f);
    }

    // Zx06 through Zx17, in ascending bone order.
    for (int bone = 12; bone <= 23; ++bone)
    {
        float scale = 0.3f;
        if (bone <= 15)
            scale = 0.2f;
        else if (bone >= 21)
            scale = 0.4f;
        b->TransformByObjectBone(Position, Object, bone);
        CreateSprite(BITMAP_LIGHT, Position, scale, Light, o);
    }
}

void RenderAbsoluteScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    float  fRandomScale;
    vec3_t vPosZx01, vPosZx02, vLight1, vLight2, vDLight;

    float fLumi = absf((sinf(WorldTime * 0.0008f))) * 0.8 + 0.2f;
    Vector(fLumi * 0.6f, fLumi * 0.5f, fLumi * 0.8f, vDLight);

    Vector(0.6f, 0.5f, 0.8f, vLight1);
    Vector(0.8f, 0.8f, 0.8f, vLight2);
    b->TransformByObjectBone(vPosZx01, Object, 3);  // Zx01
    b->TransformByObjectBone(vPosZx02, Object, 4);  // Zx02

    if (((int)WorldTime / 100) % 10 == 0)
    {
        Object->m_iAnimation = rand() % 100;
        Object->EyeRight[0]  = (rand() % 10 - 5);
        Object->EyeRight[1]  = (rand() % 10 - 5);
        Object->EyeRight[2]  = (rand() % 10 - 5);
        Object->EyeRight2[0] = (rand() % 10 - 5) * 1.2f;
        Object->EyeRight2[1] = (rand() % 10 - 5) * 1.2f;
        Object->EyeRight2[2] = (rand() % 10 - 5) * 1.2f;
    }
    // Object->m_iAnimation Random Texture
    int iRandomTexure1, iRandomTexure2;
    iRandomTexure1 = (Object->m_iAnimation / 10) % 3;  // 3개
    iRandomTexure2 = (Object->m_iAnimation) % 3;       // 3개

    // Zx01
    fRandomScale = (float)(rand() % 10) / 10.0f + 1.0f;  //(1.0~2.0)
    CreateSprite(BITMAP_LIGHT, vPosZx01, fRandomScale, vLight1, o);
    CreateSprite(BITMAP_SHINY + 1, vPosZx01, 0.5f, vDLight, o);
    VectorAdd(vPosZx01, Object->EyeRight, vPosZx01);
    CreateSprite(BITMAP_LIGHTNING_MEGA1 + iRandomTexure1, vPosZx01, (((rand() % 11) - 20) / 100.f) + 0.5f,
                 vLight2, o, rand() % 380);

    // Zx02
    fRandomScale = (float)((rand() % 10) / 5.0f) + 1.5f;  //(2.0~3.25)
    CreateSprite(BITMAP_LIGHT, vPosZx02, fRandomScale, vLight1, o);
    CreateSprite(BITMAP_SHINY + 1, vPosZx02, 1.0f, vDLight, o);
    VectorAdd(vPosZx02, Object->EyeRight2, vPosZx02);
    CreateSprite(BITMAP_LIGHTNING_MEGA1 + iRandomTexure1, vPosZx02, (((rand() % 11) - 20) / 50.f) + 0.8f,
                 vLight2, o, rand() % 380);
}

void RenderStingerBowAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    vec3_t vZX03, vZx04;
    VectorCopy(o->Position, vZX03);
    VectorCopy(o->Position, vZx04);
    int iNumCreateFeather = rand() % 3;

    Vector(0.2f, 0.25f, 0.3f, Light);

    for (int i = 0; i <= 43; i++)
    {
        if (i == 1)
        {
            continue;
        }
        b->TransformByObjectBone(Position, Object, i);  //
        CreateSprite(BITMAP_LIGHT, Position, 0.8f, Light, Object);
    }

    if (o->AnimationFrame >= 4.5f && o->AnimationFrame <= 5.0f && rand_fps_check(1))
    {
        for (int i = 0; i < iNumCreateFeather; i++)
        {
            CreateEffect(MODEL_FEATHER, vZX03, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 0.6f);
            CreateEffect(MODEL_FEATHER, vZX03, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 0.6f);
            CreateEffect(MODEL_FEATHER, vZx04, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 0.6f);
            CreateEffect(MODEL_FEATHER, vZx04, o->Angle, Light, 1, NULL, -1, 0, 0, 0, 0.6f);
        }
    }
}

void RenderDeadlyStaffAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.f, 0.f, 0.f, Position);
    Vector(0.8f, 0.3f, 0.1f, Light);
    b->TransformPosition(BoneTransform[4], Position, p, true);  // Rx01
    CreateSprite(BITMAP_LIGHT, p, 0.8f, Light, o);
    b->TransformPosition(BoneTransform[5], Position, p, true);  // Rx02
    CreateSprite(BITMAP_LIGHT, p, 0.4f, Light, o);
    b->TransformPosition(BoneTransform[6], Position, p, true);  // Zx02
    CreateSprite(BITMAP_LIGHT, p, 0.8f, Light, o);
    b->TransformPosition(BoneTransform[7], Position, p, true);  // Zx03
    CreateSprite(BITMAP_LIGHT, p, 0.8f, Light, o);
    b->TransformPosition(BoneTransform[8], Position, p, true);  // Zx04
    CreateSprite(BITMAP_LIGHT, p, 2.0f, Light, o);
    b->TransformPosition(BoneTransform[9], Position, p, true);  // Zx05
    CreateSprite(BITMAP_LIGHT, p, 0.8f, Light, o);

    float  fLumi = absf((sinf(WorldTime * 0.001f))) * 0.8f + 0.2f;
    vec3_t vDLight;
    Vector(fLumi * 0.8f, fLumi * 0.1f, fLumi * 0.3f, vDLight);
    float fRendomScale = (float)(rand() % 10) / 20.0f + 0.8f;  // (0.5~1.25)
    Vector(0.8f, 0.2f, 0.4f, Light);
    b->TransformPosition(BoneTransform[2], Position, p, true);  // Red01
    CreateSprite(BITMAP_LIGHT, p, 2.0f, vDLight, o);
    CreateSprite(BITMAP_SHINY + 6, p, fRendomScale, Light, o);
    b->TransformPosition(BoneTransform[3], Position, p, true);  // Red02
    CreateSprite(BITMAP_LIGHT, p, 2.0f, vDLight, o);
    CreateSprite(BITMAP_SHINY + 6, p, fRendomScale, Light, o);

    vec3_t vColor;
    VectorCopy(p, o->EyeRight);
    Vector(0.9f, 0.f, 0.f, vColor);
    if (rand_fps_check(1))
    {
        CreateJoint(BITMAP_JOINT_ENERGY, p, p, o->Angle, 47, o, 25.f);
    }
}

void RenderImperialStaffAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.f, 0.f, 0.f, Position);
    Vector(0.3f, 0.3f, 0.9f, Light);
    b->TransformPosition(BoneTransform[2], Position, p, true);  // Zx01
    CreateSprite(BITMAP_LIGHT, p, 2.f, Light, o);
    CreateSprite(BITMAP_LIGHT, p, 2.f, Light, o);
    b->TransformPosition(BoneTransform[3], Position, p, true);  // Zx02
    CreateSprite(BITMAP_LIGHT, p, 2.5f, Light, o);
    CreateSprite(BITMAP_LIGHT, p, 2.5f, Light, o);
    b->TransformPosition(BoneTransform[4], Position, p, true);  // Zx03
    CreateSprite(BITMAP_LIGHT, p, 3.f, Light, o);
    Vector(0.7f, 0.1f, 0.2f, Light);
    b->TransformPosition(BoneTransform[5], Position, p, true);  // Zx04
    CreateSprite(BITMAP_LIGHT, p, 2.f, Light, o);
    Vector(0.9f, 0.3f, 0.5f, Light);
    CreateSprite(BITMAP_SHINY + 6, p, 0.8f, Light, o);

    float fRendomScale = (float)(rand() % 15) / 20.0f + 1.0f;
    CreateSprite(BITMAP_SHINY + 1, p, fRendomScale, Light, o);
    CreateSprite(BITMAP_SHINY + 1, p, fRendomScale - 0.3f, Light, o, 90.0f);
    if (rand_fps_check(1))
    {
        CreateParticle(BITMAP_SPARK + 1, p, o->Angle, Light, 11, 2.0f);
        CreateJoint(BITMAP_JOINT_ENERGY, p, p, o->Angle, 17, o, 30.f);
        //vec3_t vColor;
        //Vector(0.f, 0.f, 0.9f, vColor);
        //CreateEffect(MODEL_EFFECT_TRACE, p, o->Angle, vColor, 0, NULL, -1, 0, 0, 0, 30.f);
    }

    // 잔상

    VectorCopy(p, o->EyeLeft);

    Vector(0.7f, 0.7f, 0.7f, Light);
    CreateSprite(BITMAP_SHINY + 2, p, 2.f, Light, o);
}

void RenderStaffVariant32Aura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    float  fRandomScale;
    vec3_t vLight1, vLight2;
    Vector(0.9f, 0.7f, 0.4f, vLight1);
    Vector(0.9f, 0.1f, 0.3f, vLight2);

    b->TransformByObjectBone(Position, Object, 1);  // Zx01
    Vector(1.0f, 0.1f, 0.2f, Light);
    CreateSprite(BITMAP_SHINY + 6, Position, 0.7f, Light, o);
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.6f, Light, o);
    CreateSprite(BITMAP_LIGHT, Position, 2.f, Light, o);

    Vector(0.7f, 0.1f, 0.6f, Light);
    CreateSprite(BITMAP_SHOCK_WAVE, Position, 0.65f, Light, o, -((int)(WorldTime * 0.05f) % 360));
    // Object->Timer
    // Object->EyeRight
    Object->Timer += 0.01f * FPS_ANIMATION_FACTOR;
    if (Object->Timer <= 0.1f || Object->Timer > 0.9f)
    {
        Object->Timer = 0.15f;
        Vector(0.7f, 0.1f, 0.6f, Object->EyeRight);
    }
    if (Object->Timer > 0.5f)
    {
        Object->EyeRight[0] *= 0.95f;
        Object->EyeRight[1] *= 0.95f;
        Object->EyeRight[2] *= 0.95f;
    }

    CreateSprite(BITMAP_SHOCK_WAVE, Position, Object->Timer, Object->EyeRight, o);

    Vector(0.9f, 0.5f, 0.2f, Light);
    fRandomScale = (float)(rand() % 5) / 25.0f + 0.3f;  // (0.3~0.4)
    CreateSprite(BITMAP_LIGHTMARKS, Position, fRandomScale, Light, o);

    b->TransformByObjectBone(Position, Object, 2);  // Zx02
    CreateSprite(BITMAP_SHINY + 6, Position, 0.3f, vLight1, o);
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.4f, vLight2, o);

    b->TransformByObjectBone(Position, Object, 3);  // Zx03
    CreateSprite(BITMAP_SHINY + 6, Position, 0.2f, vLight1, o);
    CreateSprite(BITMAP_LIGHTMARKS, Position, 0.3f, vLight2, o);
}

void RenderCrimsongloryAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    vec3_t vDLight;
    Vector(0.8f, 0.6f, 0.2f, Light);
    b->TransformByObjectBone(Position, Object, 4);  // Zx03
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 5);  // Zx04
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 6);  // Zx05
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 7);  // Zx06
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 8);  // Zx07
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 9);  // Zx08
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
    b->TransformByObjectBone(Position, Object, 10);  // Zx09
    CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);

    float fLumi = absf((sinf(WorldTime * 0.0005f)));
    Vector(fLumi * 1.f, fLumi * 1.f, fLumi * 1.f, vDLight);
    b->TransformByObjectBone(Position, Object, 1);  // Zx01
    CreateSprite(BITMAP_FLARE_RED, Position, 0.5f, vDLight, o);
    b->TransformByObjectBone(Position, Object, 2);  // Zx02
    CreateSprite(BITMAP_FLARE_RED, Position, 0.3f, vDLight, o);
    b->TransformByObjectBone(Position, Object, 3);  // Zx002
    CreateSprite(BITMAP_FLARE_RED, Position, 0.3f, vDLight, o);
}

void RenderSalamanderShieldAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.9f, 0.f, 0.2f, Light);
    b->TransformByObjectBone(Position, Object, 1);  // Zx01
    CreateSprite(BITMAP_LIGHT, Position, 2.0f, Light, o);

    if (rand_fps_check(1))
    {
        Vector(1.f, 1.f, 1.f, Light);
        switch (rand() % 3)
        {
            case 0:
                CreateParticle(BITMAP_FIRE_HIK1, Position, Object->Angle, Light, 0, 0.7f);
                break;
            case 1:
                CreateParticle(BITMAP_FIRE_CURSEDLICH, Position, Object->Angle, Light, 4, 0.7f);
                break;
            case 2:
                CreateParticle(BITMAP_FIRE_HIK3, Position, Object->Angle, Light, 0, 0.7);
                break;
        }
    }
}

void RenderGuardianShiledAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    auto& Light = scratch.light;
    Vector(0.f, 0.f, 0.f, Position);
    float fLumi = fabs(sinf(WorldTime * 0.001f)) + 0.1f;
    Vector(0.8f * fLumi, 0.3f * fLumi, 0.8f * fLumi, Light);
    b->TransformPosition(BoneTransform[1], Position, p, true);  // b01
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[2], Position, p, true);  // Zx01
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[3], Position, p, true);  // Zx05
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[4], Position, p, true);  // Zx04
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[5], Position, p, true);  // Object04
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[6], Position, p, true);  // Object05
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[7], Position, p, true);  // Zx02
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[8], Position, p, true);  // Object01
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
    b->TransformPosition(BoneTransform[9], Position, p, true);  // Object03
    CreateSprite(BITMAP_LIGHT, p, 1.5f, Light, o);
}

void RenderCrossShieldAura(LinkedWeaponEffectScratch& scratch)
{
    auto* Object = scratch.item;
    auto* b = scratch.model;
    vec3_t vPos, vLight;
    Vector(0.f, 0.f, 0.f, vPos);
    float fLumi = fabs(sinf(WorldTime * 0.001f)) + 0.1f;
    Vector(0.2f * fLumi, 0.2f * fLumi, 0.8f * fLumi, vLight);
    b->TransformByObjectBone(vPos, Object, 4);
    CreateSprite(BITMAP_LIGHT, vPos, 1.2f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 5);
    CreateSprite(BITMAP_LIGHT, vPos, 1.2f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 6);
    CreateSprite(BITMAP_LIGHT, vPos, 1.2f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 7);
    CreateSprite(BITMAP_LIGHT, vPos, 1.2f, vLight, Object);

    Vector(0.2f * fLumi, 0.6f * fLumi, 0.6f * fLumi, vLight);
    b->TransformByObjectBone(vPos, Object, 8);
    CreateSprite(BITMAP_LIGHT, vPos, 1.4f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 9);
    CreateSprite(BITMAP_LIGHT, vPos, 1.4f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 10);
    CreateSprite(BITMAP_LIGHT, vPos, 1.4f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 11);
    CreateSprite(BITMAP_LIGHT, vPos, 1.4f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 12);
    CreateSprite(BITMAP_LIGHT, vPos, 1.4f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 13);
    CreateSprite(BITMAP_LIGHT, vPos, 1.4f, vLight, Object);
}

void RenderChromaticStaffAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    vec3_t vPos, vLight;

    b->TransformByObjectBone(vPos, Object, 8);
    Vector(0.9f, 0.1f, 0.4f, vLight);
    CreateSprite(BITMAP_LIGHT, vPos, 3.5f, vLight, Object);
    vLight[0] = 0.1f + 0.8f * absf(sinf(WorldTime * 0.0008f));
    vLight[1] = 0.1f * absf(sinf(WorldTime * 0.0008f));
    vLight[2] = 0.1f + 0.4f * absf(sinf(WorldTime * 0.0008f));
    CreateSprite(BITMAP_MAGIC, vPos, 0.3f, vLight, Object);
    if (rand_fps_check(1))
    {
        CreateEffect(MODEL_MOONHARVEST_MOON, vPos, o->Angle, vLight, 2, NULL, -1, 0, 0, 0, 0.12f);
    }

    Vector(0.8f, 0.8f, 0.2f, vLight);
    CreateSprite(BITMAP_SHINY + 1, vPos, 1.0f, vLight, Object);

    //작은 구슬
    for (int i = 1; i < 8; i++)
    {
        b->TransformByObjectBone(vPos, Object, i);
        Vector(0.8f, 0.1f, 0.4f, vLight);
        CreateSprite(BITMAP_LIGHT, vPos, 0.6f, vLight, Object);
        CreateSprite(BITMAP_MAGIC, vPos, 0.12f, vLight, Object);
        Vector(0.8f, 0.8f, 0.2f, vLight);
        CreateSprite(BITMAP_SHINY + 1, vPos, 0.3f, vLight, Object);
    }
}

void RenderRavenStickAura(LinkedWeaponEffectScratch& scratch)
{
    auto* Object = scratch.item;
    auto* b = scratch.model;
    vec3_t vPos, vLight;

    //zx01
    b->TransformByObjectBone(vPos, Object, 1);
    Vector(0.4f, 0.2f, 1.0f, vLight);
    CreateSprite(BITMAP_SHINY + 6, vPos, 1.4f, vLight, Object);
    Vector(0.7f, 0.1f, 0.9f, vLight);
    CreateSprite(BITMAP_LIGHT, vPos, 1.5f, vLight, Object);
    Vector(0.0f, 0.0f, 1.0f, vLight);
    CreateSprite(BITMAP_SHINY + 2, vPos, 1.5f, vLight, Object);
    Vector(0.4f, 0.4f, 1.0f, vLight);
    CreateSprite(BITMAP_PIN_LIGHT, vPos, 0.7f, vLight, Object, -((int)(WorldTime * 0.04f) % 360));
    CreateSprite(BITMAP_PIN_LIGHT, vPos, 0.8f, vLight, Object, -((int)(WorldTime * 0.03f) % 360));

    float quarterAngle, theta, fSize;
    quarterAngle = Q_PI / 180.0f * (int(WorldTime * 0.02f) % 90);
    theta        = absf(sinf(quarterAngle + Q_PI / 2));
    fSize        = absf(sinf(quarterAngle)) * 0.5f;
    Vector(0.7f * theta, 0.1f * theta, 0.9f * theta, vLight);
    CreateSprite(BITMAP_MAGIC, vPos, fSize, vLight, Object);
    quarterAngle = Q_PI / 180.0f * (int(WorldTime * 0.05f) % 60 + 30);
    theta        = absf(sinf(quarterAngle + Q_PI / 2));
    fSize        = absf(sinf(quarterAngle)) * 0.5f;
    Vector(0.1f + 0.7f * theta, 0.1f * theta, 0.1f + 0.3f * theta, vLight);
    CreateSprite(BITMAP_MAGIC, vPos, fSize, vLight, Object);

    //zx02
    Vector(0.9f, 0.0f, 0.1f, vLight);
    b->TransformByObjectBone(vPos, Object, 2);
    CreateSprite(BITMAP_SHINY + 6, vPos, 0.8f, vLight, Object);

    //zx03
    Vector(0.9f, 0.4f, 0.7f, vLight);
    b->TransformByObjectBone(vPos, Object, 3);
    CreateSprite(BITMAP_SHINY + 6, vPos, 0.6f, vLight, Object);
}

void RenderBeurobaAura(LinkedWeaponEffectScratch& scratch)
{
    auto* Object = scratch.item;
    auto* b = scratch.model;
    vec3_t vPos, vLight;

    //zx01, zx02
    Vector(0.9f, 0.2f, 0.7f, vLight);
    b->TransformByObjectBone(vPos, Object, 3);
    CreateSprite(BITMAP_SHINY + 6, vPos, 0.8f, vLight, Object);
    CreateSprite(BITMAP_SHINY + 6, vPos, 0.3f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 4);
    CreateSprite(BITMAP_SHINY + 6, vPos, 0.8f, vLight, Object);
    CreateSprite(BITMAP_SHINY + 6, vPos, 0.3f, vLight, Object);

    //bone02
    Vector(0.2f, 0.9f, 0.1f, vLight);
    b->TransformByObjectBone(vPos, Object, 5);
    CreateSprite(BITMAP_LIGHT, vPos, 1.5f, vLight, Object);
}

void RenderStrykerScepterAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    vec3_t vPos, vLight;
    float  fSize = 0.0f;

    //rx01
    b->TransformByObjectBone(vPos, Object, 5);
    Vector(0.5f, 0.8f, 0.9f, vLight);
    CreateSprite(BITMAP_SHINY + 1, vPos, 0.5f, vLight, Object);
    Vector(0.4f, 0.7f, 0.9f, vLight);
    CreateSprite(BITMAP_LIGHTMARKS, vPos, 1.0f, vLight, Object);

    Vector(0.4f, 0.6f, 0.9f, vLight);
    if (int(WorldTime) % 14 == 0)
        CreateParticle(BITMAP_SHINY + 6, vPos, o->Angle, vLight, 1);

    //rx02
    Vector(0.5f, 0.6f, 0.9f, vLight);
    b->TransformByObjectBone(vPos, Object, 6);
    CreateSprite(BITMAP_SHINY + 1, vPos, 1.1f, vLight, Object);

    //zx 01, 02
    Vector(0.8f, 0.5f, 0.2f, vLight);
    b->TransformByObjectBone(vPos, Object, 2);
    CreateSprite(BITMAP_SHINY + 1, vPos, 0.5f, vLight, Object);
    b->TransformByObjectBone(vPos, Object, 3);
    CreateSprite(BITMAP_SHINY + 1, vPos, 0.5f, vLight, Object);

    //zx03
    Vector(1.0f, 1.0f, 1.0f, vLight);
    b->TransformByObjectBone(vPos, Object, 4);
    fSize = 0.5f * absf((sinf(WorldTime * 0.0015f)));
    CreateSprite(BITMAP_FLARE, vPos, fSize, vLight, Object);
}

void RenderAirLynBowAura(LinkedWeaponEffectScratch& scratch)
{
    auto* o = scratch.owner;
    auto* Object = scratch.item;
    auto* b = scratch.model;
    vec3_t vPos, vLight;
    float  quarterAngle, theta, fSize;

    //zx02, 03
    Vector(0.2f, 0.8f, 0.5f, vLight);
    int iBoneNum[2] = {7, 11};

    for (int i = 0; i < 2; i++)
    {
        b->TransformByObjectBone(vPos, Object, iBoneNum[i]);

        CreateSprite(BITMAP_LIGHT, vPos, 0.8f, vLight, Object);
        CreateSprite(BITMAP_LIGHT, vPos, 0.8f, vLight, Object);

        quarterAngle = Q_PI / 180.0f * (int(WorldTime * 0.02f) % 90);
        theta        = absf(sinf(quarterAngle + Q_PI / 2));
        fSize        = absf(sinf(quarterAngle)) * 0.3f;
        Vector(0.2f * theta, 0.8f * theta, 0.5f * theta, vLight);
        CreateSprite(BITMAP_SHOCK_WAVE, vPos, fSize, vLight, Object);

        quarterAngle = Q_PI / 180.0f * (int(WorldTime * 0.05f) % 60 + 30);
        theta        = absf(sinf(quarterAngle + Q_PI / 2));
        fSize        = absf(sinf(quarterAngle)) * 0.3f;
        Vector(0.2f * theta, 0.8f * theta, 0.5f * theta, vLight);
        CreateSprite(BITMAP_SHOCK_WAVE, vPos, fSize, vLight, Object);
    }

    //model_bow action, frame
    if (Engine::Object::IsAttackAction(o->CurrentAction))
    {
        Vector(0.2f, 0.8f, 0.5f, vLight);
        for (int i = 0; i < 8; i++)
        {
            b->TransformByObjectBone(vPos, Object, 22 + i);
            CreateSprite(BITMAP_FLARE, vPos, 0.4f, vLight, Object);
        }
    }
}

void RenderSword35WingAura(LinkedWeaponEffectScratch& scratch)
{
    auto* Object = scratch.item;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.worldPosition;
    vec3_t vLight;
    float  fSize = (double)(rand() % 30) / 300.0;
    Vector(0.18f, 0.45f, 0.22f, vLight);
    Vector(0.f, 0.f, 0.f, p);
    for (int i = 0; i < 8; ++i)
    {
        b->TransformPosition(BoneTransform[3 + i], p, Position, true);
        CreateSprite(BITMAP_LIGHT_MARKS, Position, fSize + 0.3f, vLight, Object, rand() % 360);
    }
    for (int i = 0; i < 8; ++i)
    {
        b->TransformPosition(BoneTransform[13 + i], p, Position, true);
        CreateSprite(BITMAP_LIGHT_MARKS, Position, fSize + 0.3f, vLight, Object, rand() % 360);
    }
}


using WeaponAuraHandler = void (*)(LinkedWeaponEffectScratch&);
struct WeaponAuraRoute
{
    int modelType;
    WeaponAuraHandler draw;
};

constexpr WeaponAuraRoute kWeaponAuraRoutes[] = {
    {MODEL_TIGER_BOW, RenderTigerBowAura},
    {MODEL_SILVER_BOW, RenderTigerBowAura},
    {MODEL_CHAOS_NATURE_BOW, RenderTigerBowAura},
    {MODEL_CELESTIAL_BOW, RenderTigerBowAura},
    {MODEL_DIVINE_STAFF_OF_ARCHANGEL, RenderDivineStaffOfArchangelAura},
    {MODEL_SYLPH_WIND_BOW, RenderSylphWindBowAura},
    {MODEL_SOLEIL_SCEPTER, RenderSoleilScepterAura},
    {MODEL_BONE_BLADE, RenderBoneBladeAura},
    {MODEL_EXPLOSION_BLADE, RenderExplosionBladeAura},
    {MODEL_GRAND_VIPER_STAFF, RenderGrandViperStaffAura},
    {MODEL_DAYBREAK, RenderDaybreakAura},
    {MODEL_SWORD_DANCER, RenderSwordDancerAura},
    {MODEL_SHINING_SCEPTER, RenderShiningScepterAura},
    {MODEL_ALBATROSS_BOW, RenderAlbatrossBowAura},
    {MODEL_PLATINA_STAFF, RenderPlatinaStaffAura},
    {MODEL_STAFF_OF_KUNDUN, RenderStaffOfKundunAura},
    {MODEL_GREAT_LORD_SCEPTER, RenderGreatLordScepterAura},
    {MODEL_DIVINE_SWORD_OF_ARCHANGEL, RenderDivineSwordOfArchangelAura},
    {MODEL_DIVINE_CB_OF_ARCHANGEL, RenderDivineCbOfArchangelAura},
    {MODEL_GREAT_REIGN_CROSSBOW, RenderGreatReignCrossbowAura},
    {MODEL_GRAND_SOUL_SHIELD, RenderGrandSoulShieldAura},
    {MODEL_ELEMENTAL_MACE, RenderElementalMaceAura},
    {MODEL_BATTLE_SCEPTER, RenderBattleScepterAura},
    {MODEL_MASTER_SCEPTER, RenderMasterScepterAura},
    {MODEL_GREAT_SCEPTER, RenderGreatScepterAura},
    {MODEL_LORD_SCEPTER, RenderLordScepterAura},
    {MODEL_DIVINE_SCEPTER_OF_ARCHANGEL, RenderDivineScepterOfArchangelAura},
    {MODEL_KNIGHT_BLADE, RenderKnightBladeAura},
    {MODEL_ARROW_VIPER_BOW, RenderArrowViperBowAura},
    {MODEL_DARK_REIGN_BLADE, RenderDarkReignBladeAura},
    {MODEL_RUNE_BLADE, RenderDarkReignBladeAura},
    {MODEL_DRAGON_SPEAR, RenderDragonSpearAura},
    {MODEL_FLAMBERGE, RenderFlambergeAura},
    {MODEL_SWORD_BREAKER, RenderSwordBreakerAura},
    {MODEL_IMPERIAL_SWORD, RenderImperialSwordAura},
    {MODEL_FROST_MACE, RenderFrostMaceAura},
    {MODEL_ABSOLUTE_SCEPTER, RenderAbsoluteScepterAura},
    {MODEL_STINGER_BOW, RenderStingerBowAura},
    {MODEL_DEADLY_STAFF, RenderDeadlyStaffAura},
    {MODEL_IMPERIAL_STAFF, RenderImperialStaffAura},
    {MODEL_STAFF + 32, RenderStaffVariant32Aura},
    {MODEL_CRIMSONGLORY, RenderCrimsongloryAura},
    {MODEL_SALAMANDER_SHIELD, RenderSalamanderShieldAura},
    {MODEL_GUARDIAN_SHILED, RenderGuardianShiledAura},
    {MODEL_CROSS_SHIELD, RenderCrossShieldAura},
    {MODEL_CHROMATIC_STAFF, RenderChromaticStaffAura},
    {MODEL_RAVEN_STICK, RenderRavenStickAura},
    {MODEL_BEUROBA, RenderBeurobaAura},
    {MODEL_STRYKER_SCEPTER, RenderStrykerScepterAura},
    {MODEL_AIR_LYN_BOW, RenderAirLynBowAura},
    {MODEL_SWORD_35_WING, RenderSword35WingAura},
};

constexpr auto BuildWeaponAuraIndex()
{
    std::array<WeaponAuraHandler, MAX_MODELS> index{};
    for (const auto& route : kWeaponAuraRoutes)
        index[route.modelType] = route.draw;
    return index;
}

constexpr auto kWeaponAuraIndex = BuildWeaponAuraIndex();

void RenderLinkedWeaponAura(CHARACTER* character, OBJECT* object, OBJECT* item, BMD* model, int modelType,
                           vec3_t& relative, vec3_t& position)
{
    // Keep the random draw even when this model does not have a dedicated aura.
    const float luminosity = (float)(rand() % 30 + 70) * 0.005f;
    const auto handler = kWeaponAuraIndex[modelType];
    if (handler == nullptr)
        return;

    vec3_t light;
    LinkedWeaponEffectScratch scratch{character, object, item, model, modelType, relative, position, light, luminosity};
    handler(scratch);
}
}

namespace
{
struct ArmorAttachmentPose
{
    int modelType;
    vec3_t anglesDeg;
    vec3_t offsetWorld;
};

constexpr ArmorAttachmentPose kArmorAttachmentPoses[] = {
    {MODEL_15GRADE_ARMOR_OBJ_ARMLEFT, {0.f, -90.f, 0.f}, {30.f, 0.f, 20.f}},
    {MODEL_15GRADE_ARMOR_OBJ_ARMRIGHT, {0.f, -90.f, 0.f}, {30.f, 0.f, -20.f}},
    {MODEL_15GRADE_ARMOR_OBJ_BODYLEFT, {0.f, -90.f, 0.f}, {5.f, -20.f, 0.f}},
    {MODEL_15GRADE_ARMOR_OBJ_BODYRIGHT, {0.f, -90.f, 0.f}, {5.f, -20.f, 0.f}},
    {MODEL_15GRADE_ARMOR_OBJ_BOOTLEFT, {0.f, 90.f, 180.f}, {20.f, 15.f, -10.f}},
    {MODEL_15GRADE_ARMOR_OBJ_BOOTRIGHT, {0.f, 90.f, 180.f}, {20.f, 15.f, 10.f}},
    {MODEL_15GRADE_ARMOR_OBJ_HEAD, {180.f, -90.f, 0.f}, {28.f, 20.f, 0.f}},
    {MODEL_15GRADE_ARMOR_OBJ_PANTLEFT, {0.f, 90.f, 180.f}, {25.f, 5.f, -5.f}},
    {MODEL_15GRADE_ARMOR_OBJ_PANTRIGHT, {0.f, 90.f, 180.f}, {25.f, 5.f, 5.f}},
};

bool TryArmorAttachmentPose(int modelType, float matrix[3][4])
{
    for (const auto& pose : kArmorAttachmentPoses)
    {
        if (pose.modelType != modelType)
            continue;
        AngleMatrix(pose.anglesDeg, matrix);
        for (int axis = 0; axis < 3; ++axis)
            matrix[axis][3] = pose.offsetWorld[axis];
        return true;
    }
    return false;
}

void ApplyShieldAttachmentOffset(int Type, vec3_t Angle, float Matrix[3][4])
{
    if (Type == MODEL_ELEMENTAL_SHIELD)
    {
        Vector(30.f, 0.f, 90.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = -20.f;
        Matrix[1][3] = 0.f;
        Matrix[2][3] = -20.f;
    }
    else if (Type == MODEL_LEGENDARY_SHIELD || Type == MODEL_GRAND_SOUL_SHIELD)
    {
        Vector(50.f, 0.f, 90.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = -28.f;
        Matrix[1][3] = 0.f;
        Matrix[2][3] = -25.f;
    }
    else if (Type == MODEL_SKULL_SHIELD)
    {
        Vector(30.f, 0.f, 90.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = -15.f;
        Matrix[1][3] = 0.f;
        Matrix[2][3] = -25.f;
    }
    else
    {
        Matrix[0][3] = -10.f;
        Matrix[1][3] = 0.f;
        Matrix[2][3] = 0.f;
    }
}

void SetStandardAttachmentPose(int Type, vec3_t Angle, float Matrix[3][4])
{
    if (Type == MODEL_DRAGON_SOUL_STAFF)
    {
        Vector(90.f + 20.f, 180.f, 90.f, Angle);
        AngleMatrix(Angle, Matrix);
    }
    else
    {
        Vector(90.f - 20.f, 0.f, 90.f, Angle);
        AngleMatrix(Angle, Matrix);
    }

    if (Type == MODEL_ARROW_VIPER_BOW)
    {
        Vector(-60.f, 0.f, -80.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = -5.f;
        Matrix[1][3] = 20.f;
        Matrix[2][3] = 0.f;
    }
    else if (Type == MODEL_STINGER_BOW)
    {
        Vector(-60.f, 0.f, -80.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = -5.f;
        Matrix[1][3] = 20.f;
        Matrix[2][3] = -5.f;
    }
    else if (Type == MODEL_AIR_LYN_BOW)
    {
        Vector(90.f, 0.f, -80.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = 10.f;
        Matrix[1][3] = 20.f;
        Matrix[2][3] = -5.f;
    }
    else if (Type >= MODEL_BOW && Type < MODEL_BOW + MAX_ITEM_INDEX)
    {
        Matrix[0][3] = -10.f;
        Matrix[1][3] = 5.f;
        Matrix[2][3] = 10.f;
    }
    else if (Type == MODEL_DRAGON_SOUL_STAFF)
    {
        Matrix[0][3] = -10.f;
        Matrix[1][3] = 5.f;
        Matrix[2][3] = -10.f;
    }
    else if (Type == MODEL_STAFF_OF_DESTRUCTION)
    {
        Matrix[0][3] = -10.f;
        Matrix[1][3] = 5.f;
        Matrix[2][3] = 10.f;
    }
    else if (Type >= MODEL_SHIELD && Type < MODEL_SHIELD + MAX_ITEM_INDEX)
    {
        ApplyShieldAttachmentOffset(Type, Angle, Matrix);
    }
    else
    {
        Matrix[0][3] = -20.f;
        Matrix[1][3] = 5.f;
        Matrix[2][3] = 40.f;
    }
}

void SelectLinkedAttachmentPose(int monsterType, int Type, float x, float y, float z,
                                float Matrix[3][4])
{
    vec3_t Angle{};
    if (monsterType >= MONSTER_STATUE_OF_SAINT_1 && monsterType <= MONSTER_STATUE_OF_SAINT_3)
    {
        SetStatueWeaponTransform(Type, Angle, Matrix);
    }
    else if (Type == MODEL_SWORD_35_WING)
    {
        Vector(x, y, z, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = 15.f;
        Matrix[1][3] = -5.f;
        Matrix[2][3] = 0.f;
    }
    else if (Type == MODEL_CAPE_OF_OVERRULE)
    {
        Vector(0.f, 90.f, 0.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = 10.f;
        Matrix[1][3] = -15.f;
        Matrix[2][3] = 0.f;
    }
    else if (Type >= MODEL_CAPE_OF_EMPEROR)
    {
        Vector(0.f, 90.f, 0.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = -47.f;
        Matrix[1][3] = -7.f;
        Matrix[2][3] = 0.f;
    }

    else if ((Type >= MODEL_CROSSBOW && Type < MODEL_ARROWS) ||
             (Type >= MODEL_SAINT_CROSSBOW && Type < MODEL_CELESTIAL_BOW) ||
             (Type >= MODEL_DIVINE_CB_OF_ARCHANGEL && Type < MODEL_ARROW_VIPER_BOW))
    {
        Vector(0.f, 20.f, 180.f, Angle);
        AngleMatrix(Angle, Matrix);
        Matrix[0][3] = -10.f;
        Matrix[1][3] = 8.f;
        Matrix[2][3] = 40.f;
    }
    else if (!TryArmorAttachmentPose(Type, Matrix))
    {
        SetStandardAttachmentPose(Type, Angle, Matrix);
    }
}

struct LinkedEquipmentPlacement
{
    CHARACTER* character;
    OBJECT* owner;
    OBJECT* item;
    BMD* model;
    PART_t* part;
    int modelType;
    float x;
    float y;
    float z;
    bool boneLinked;
    bool rightHand;
};

void PlaceBoneLinkedEquipment(const LinkedEquipmentPlacement& placement)
{
    auto* c = placement.character;
    auto* o = placement.owner;
    auto* Object = placement.item;
    auto* b = placement.model;
    auto* f = placement.part;
    const int Type = placement.modelType;
    const bool bRightHandItem = placement.rightHand;
    float Matrix[3][4]{{1.f, 0.f, 0.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {0.f, 0.f, 1.f, 0.f}};
    SelectLinkedAttachmentPose(c->MonsterIndex, Type, placement.x, placement.y, placement.z, Matrix);

    if (g_CMonkSystem.IsRagefighterCommonWeapon(c->Class, Type))
    {
        Matrix[1][3] += 10.0f;
        Matrix[2][3] += 25.0f;
        b->BodyScale = 0.9f;
    }

    if (bRightHandItem == false && !(Type >= MODEL_SHIELD && Type < MODEL_SHIELD + MAX_ITEM_INDEX) &&
        Type != MODEL_ARROW_VIPER_BOW)
    {
        vec3_t vNewAngle;
        float  mNewRot[3][4];
        float  _Angle = 275.0f;
        if (g_CMonkSystem.IsRagefighterCommonWeapon(c->Class, Type))
        {
            _Angle = 265.0f;
            Matrix[1][3] += 7.0f;
        }
        Vector(145.f, 0.f, _Angle, vNewAngle);
        AngleMatrix(vNewAngle, mNewRot);
        mNewRot[0][3] = 0.f;
        mNewRot[1][3] = 10.f;
        mNewRot[2][3] = -30.f;

        Render::Skeletal::Pose::Compose(Matrix, mNewRot, Matrix);
    }

    R_ConcatTransforms(o->BoneTransform[f->LinkBone], Matrix, ParentMatrix);
    VectorCopy(c->Object.Position, b->BodyOrigin);
    Vector(0.f, 0.f, 0.f, Object->Angle);
}

void PlaceFreeLinkedEquipment(const LinkedEquipmentPlacement& placement, vec3_t p, vec3_t Position)
{
    auto* o = placement.owner;
    auto* Object = placement.item;
    auto* b = placement.model;
    auto* f = placement.part;
    const float x = placement.x;
    const float y = placement.y;
    const float z = placement.z;
    Vector(x, y, z, p);
    const auto& ownerBone = o->BoneTransform[f->LinkBone];
    VectorRotate(p, ownerBone, Position);
    VectorScale(Position, o->Scale, Position);
    VectorAdd(o->Position, Position, b->BodyOrigin);
    Vector(0.f, 0.f, 0.f, Object->Angle);
    // Wings and other unlinked items still use the owner's orientation.
    std::memcpy(ParentMatrix, ownerBone, sizeof(ParentMatrix));
}

void ApplyBossHeadAttachment(OBJECT* Object, BMD* b, int Type)
{
    if (Type == MODEL_BOSS_HEAD)
    {
        VectorAdd(b->BodyOrigin, BossHeadPosition, b->BodyOrigin);
        b->BoneHead = 0;
        Vector(0.f, 0.f, WorldTime, Object->Angle);
    }
}

void PrepareLinkedEquipmentModel(CHARACTER* c, OBJECT* o, OBJECT* Object, BMD* b, const PART_t* f,
                                 int Type, int& RenderType)
{
    b->ContrastEnable = o->ContrastEnable;
    b->BodyScale      = o->Scale;
    b->CurrentAction  = f->CurrentAction;
    b->BodyHeight     = 0.f;

    Object->Type = Type;
    ItemObjectAttribute(Object);
    Object->EnableShadow    = o->EnableShadow;
    Object->m_bRenderShadow = o->m_bRenderShadow;
    Object->m_bySkillCount  = o->m_bySkillCount;
    b->LightEnable          = false;

    g_CharacterCopyBuff(Object, o);

    if ((f->Type >= MODEL_WINGS_OF_DARKNESS && f->Type <= MODEL_WINGS_OF_DARKNESS) && c->SafeZone)
        b->CurrentAction = 1;

    if (c->MonsterIndex >= MONSTER_TERRIBLE_BUTCHER && c->MonsterIndex <= MONSTER_DOPPELGANGER_SUM)
    {
        if (gMapManager.WorldActive == WD_65DOPPLEGANGER1)
            RenderType = RENDER_DOPPELGANGER | RENDER_TEXTURE;
        else
            RenderType = RENDER_DOPPELGANGER | RENDER_BRIGHT | RENDER_TEXTURE;
    }
}

bool CanProcessLinkedObject(CHARACTER* c, const PART_t* f, int Type)
{
    if (c == nullptr || f == nullptr || Type < 0 || Type >= MAX_MODELS ||
        Type >= static_cast<int>(std::size(g_ItemObject)))
        return false;

    OBJECT* o = &c->Object;
    if (!o->BoneTransform || o->Type < 0 || o->Type >= MAX_MODELS || f->LinkBone < 0 || f->LinkBone >= MAX_BONES)
        return false;

    if (o->SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER || o->SubType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER)
    {
        if ((Type >= MODEL_WING && Type <= MODEL_WINGS_OF_DARKNESS) ||
            (Type >= MODEL_WING_OF_STORM && Type <= MODEL_WING_OF_DIMENSION) ||
            (Type >= MODEL_WING + 130 && Type <= MODEL_WING + 135) ||
            (Type >= MODEL_CAPE_OF_FIGHTER && Type <= MODEL_CAPE_OF_OVERRULE))
            return false;
    }

    if (Type >= MODEL_BOOK_OF_SAHAMUTT && Type <= MODEL_STAFF + 29)
        return false;

    return !g_isCharacterBuff(o, eBuff_Cloaking);
}

void AnimateLinkedEquipment(CHARACTER* c, OBJECT* o, OBJECT* Object, BMD* b, PART_t* f,
                            int Type, bool Link, vec3_t Position)
{
    if ((c->Skill == AT_SKILL_PENETRATION || c->Skill == AT_SKILL_PENETRATION_STR) &&
        ((o->Type == MODEL_PLAYER && Engine::Object::IsAttackAction(o->CurrentAction))))
    {
        if (o->AnimationFrame >= 5.f && o->AnimationFrame <= 10.f)
        {
            f->PriorAnimationFrame = 2.f;
            f->AnimationFrame      = 3.2f;
        }
    }
    if ((f->Type >= MODEL_WINGS_OF_DARKNESS && f->Type <= MODEL_WINGS_OF_DARKNESS) && c->SafeZone)
    {
        b->CurrentAction = 1;
    }
    if (!Link || (Type < MODEL_BOW || Type >= MODEL_BOW + MAX_ITEM_INDEX) || Type == MODEL_STINGER_BOW)
    {
        if (!g_isCharacterBuff(o, eDeBuff_Stun) && !g_isCharacterBuff(o, eDeBuff_Sleep))
        {
            b->PlayAnimation(&f->AnimationFrame, &f->PriorAnimationFrame, &f->PriorAction, f->PlaySpeed, Position,
                             Object->Angle);
        }
    }

    VectorCopy(b->BodyOrigin, Object->Position);
}

void ProjectLinkedEquipment(CHARACTER* c, OBJECT* Object, BMD* b, PART_t* f,
                            int Type, bool Link, bool Translate)
{
    OBB_t OBB{};
    vec3_t Temp{};
    b->Animation(BoneTransform, f->AnimationFrame, f->PriorAnimationFrame, f->PriorAction, Object->Angle, Object->Angle,
                 true, true, ParentMatrix);
    if (g_CMonkSystem.IsRagefighterCommonWeapon(c->Class, Type) && !Link)
    {
        float _KnightScale = 0.9f;
        if (Type == MODEL_FLAIL)
            b->InterpolationTrans(BoneTransform[0], BoneTransform[2], _KnightScale);
        b->Transform(BoneTransform, Temp, Temp, &OBB, Translate, _KnightScale);
    }
    else
        b->Transform(BoneTransform, Temp, Temp, &OBB, Translate);
}

void DrawLinkedEquipmentMesh(CHARACTER* c, OBJECT* o, OBJECT* Object, int Type, int Level,
                             int Option1, int RenderType)
{
    if (Type != MODEL_CAPE_OF_LORD        // Cape of Lord
        && Type != MODEL_CAPE_OF_FIGHTER  // Cape of Fighter
        && Type != MODEL_WING + 130       // Small Cape of Lord
        && Type != MODEL_WING + 135       // Small Cape of Fighter
    )
    {
        RenderPartObjectEffect(
            Object, Type, c->Light, o->Alpha, Level, Option1, false, 0,
            RenderType | ((c->MonsterIndex == MONSTER_METAL_BALROG || c->MonsterIndex == MONSTER_ORC_ARCHER_OF_DOOM)
                              ? (RENDER_EXTRA | RENDER_TEXTURE)
                              : RENDER_TEXTURE));
    }
}

void DrawLinkedEquipmentShadow(OBJECT* o, BMD* b, int Type)
{
    if (gMapManager.WorldActive != WD_10HEAVEN && gMapManager.InHellas() == FALSE &&
        !g_Direction.m_CKanturu.IsMayaScene() && !IsWingShadowDisabledDebug())  // DXP-23 diagnostic
    {
        switch (Type)  // 날개인지 검사
        {
            case MODEL_WINGS_OF_ELF:     // Wings of Elf
            case MODEL_WINGS_OF_HEAVEN:  // Wings of Heaven
            case MODEL_WINGS_OF_SATAN:   // Wings of Satan
            case MODEL_WING_OF_CURSE:    // Wing of Curse

            case MODEL_WINGS_OF_SPIRITS:   // Wings of Spirits
            case MODEL_WINGS_OF_SOUL:      // Wings of Soul
            case MODEL_WINGS_OF_DRAGON:    // Wings of Dragon
            case MODEL_WINGS_OF_DARKNESS:  // Wings of Darkness
            case MODEL_WINGS_OF_DESPAIR:   // Wings of Despair

            case MODEL_WING_OF_STORM:      // Wing of Storm
            case MODEL_WING_OF_ETERNAL:    // Wing of Eternal
            case MODEL_WING_OF_ILLUSION:   // Wing of Illusion
            case MODEL_WING_OF_RUIN:       // Wing of Ruin
            case MODEL_WING_OF_DIMENSION:  // Wing of Dimension

            case MODEL_WING + 131:  // Small Wing of Curse
            case MODEL_WING + 132:  // Small Wings of Elf
            case MODEL_WING + 133:  // Small Wings of Heaven
            case MODEL_WING + 134:  // Small Wings of Satan
                b->RenderBodyShadow();
                break;

            case MODEL_CAPE_OF_LORD:      // Cape of Lord
            case MODEL_CAPE_OF_FIGHTER:   // Cape of Fighter
            case MODEL_CAPE_OF_EMPEROR:   // Cape of Emperor
            case MODEL_CAPE_OF_OVERRULE:  // Cape of Overrule
            case MODEL_WING + 130:        // Small Cape of Lord
            case MODEL_WING + 135:        // Little Warrior's Cloak
                b->RenderBodyShadow(-1, -1, -1, -1, o->m_pCloth, o->m_byNumCloth);
                break;
            default:
                if (o->m_pCloth)
                {
                    b->RenderBodyShadow(-1, -1, -1, -1, o->m_pCloth, o->m_byNumCloth);
                }
                break;
        }
    }
}

}

void StepLinkObjectVisuals(float x, float y, float z, CHARACTER* c, PART_t* f, int Type,
                           int /*Level*/, int /*Option1*/, bool Link, bool Translate, bool bRightHandItem)
{
    if (!CanProcessLinkedObject(c, f, Type))
        return;

    OBJECT* o = &c->Object;
    BMD* b = &Models[Type];
    Render::Skeletal::ScopedLinkedPose poseScope(*b);
    if (!poseScope)
        return;

    if (Type == MODEL_WING_OF_RUIN)
        f->PlaySpeed = 0.15f;

    int renderType = 0;
    OBJECT* item = &g_ItemObject[Type];
    PrepareLinkedEquipmentModel(c, o, item, b, f, Type, renderType);

    vec3_t p{}, Position{};
    const LinkedEquipmentPlacement placement{c, o, item, b, f, Type, x, y, z, Link, bRightHandItem};
    if (placement.boneLinked)
        PlaceBoneLinkedEquipment(placement);
    else
        PlaceFreeLinkedEquipment(placement, p, Position);
    ApplyBossHeadAttachment(item, b, Type);

    AnimateLinkedEquipment(c, o, item, b, f, Type, Link, Position);
    ProjectLinkedEquipment(c, item, b, f, Type, Link, Translate);
    if (!item->EnableShadow)
        RenderLinkedWeaponAura(c, o, item, b, Type, p, Position);
}

void RenderLinkObject(float x, float y, float z, CHARACTER* c, PART_t* f, int Type, int Level, int Option1, bool Link,
                      bool Translate, int RenderType, bool bRightHandItem)
{
    if (!CanProcessLinkedObject(c, f, Type))
        return;

    OBJECT* o = &c->Object;
    BMD* b = &Models[Type];
    Render::Skeletal::ScopedLinkedPose poseScope(*b);
    if (!poseScope)
        return;

    PART_t localPart = *f;
    if ((c->Skill == AT_SKILL_PENETRATION || c->Skill == AT_SKILL_PENETRATION_STR) &&
        (o->Type == MODEL_PLAYER && Engine::Object::IsAttackAction(o->CurrentAction)) &&
        (o->AnimationFrame >= 5.f && o->AnimationFrame <= 10.f))
    {
        localPart.PriorAnimationFrame = 2.f;
        localPart.AnimationFrame      = 3.2f;
    }

    OBJECT localItem = g_ItemObject[Type];
    PrepareLinkedEquipmentModel(c, o, &localItem, b, &localPart, Type, RenderType);

    vec3_t p{}, Position{};
    const LinkedEquipmentPlacement placement{c, o, &localItem, b, &localPart, Type, x, y, z, Link, bRightHandItem};
    if (placement.boneLinked)
        PlaceBoneLinkedEquipment(placement);
    else
        PlaceFreeLinkedEquipment(placement, p, Position);
    ApplyBossHeadAttachment(&localItem, b, Type);
    VectorCopy(b->BodyOrigin, localItem.Position);

    ProjectLinkedEquipment(c, &localItem, b, &localPart, Type, Link, Translate);
    DrawLinkedEquipmentMesh(c, o, &localItem, Type, Level, Option1, RenderType);
    if (!localItem.EnableShadow)
        DrawLinkedEquipmentShadow(o, b, Type);
}

void RenderLight(OBJECT* o, int Texture, float Scale, int Bone, float x, float y, float z)
{
    BMD*   b = &Models[o->Type];
    vec3_t p, Position;
    Vector(x, y, z, p);
    b->TransformPosition(o->BoneTransform[Bone], p, Position, true);
    float  Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.7f;
    vec3_t Light;
    Vector(Luminosity * 1.f, Luminosity * 0.6f, Luminosity * 0.4f, Light);
    CreateSprite(Texture, Position, Scale, Light, o);
}

void RenderEye(OBJECT* o, int Left, int Right, float fSize)
{
    BMD*   b = &Models[o->Type];
    vec3_t p, Position;
    float  Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.8f;
    vec3_t Light;
    Vector(Luminosity, Luminosity, Luminosity, Light);
    Vector(5.f, 0.f, 0.f, p);
    b->TransformPosition(o->BoneTransform[Left], p, Position, true);
    //CreateParticle(BITMAP_SHINY+3,Position,o->Angle,Light);
    CreateSprite(BITMAP_SHINY + 3, Position, fSize, Light, NULL);
    Vector(-5.f, 0.f, 0.f, p);
    b->TransformPosition(o->BoneTransform[Right], p, Position, true);
    //CreateParticle(BITMAP_SHINY+3,Position,o->Angle,Light);
    CreateSprite(BITMAP_SHINY + 3, Position, fSize, Light, NULL);
    VectorCopy(Position, o->EyeLeft);
}
