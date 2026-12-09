// Purpose: Sky-layer and equipment attachment lighting.
// Entry points: RenderCloudLowLevel and NextGradeObjectRender.
// Collaborators: character skeletons and world lighting.
// Invariant: equipment attachments resolve on the owning skeleton.

#include "stdafx.h"
#include "Engine/Object/GroundItemWorld.h"
#include <SDL3/SDL_log.h>
#include <limits>
#include <memory>
#include "Core/Time/FrameScaling.h"
#include "Camera/CameraMove.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Shaders/ItemSpecularShader.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/CharacterPipelineInternal.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Effects/ZzzEffect.h"
#include "Scenes/SceneCore.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Audio/DSPlaySound.h"
#include "Camera/ICamera.h"

#include "Render/Models/SideHair.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Engine/AI/GOBoid.h"
#include "Character/CSParts.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Core/RenderConfig.h"
#include "GameLogic/Items/CSItemOption.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "Scenes/MainScene.h"
#include "World/MapInfra/MapManager.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "GameLogic/Items/CComGem.h"
#include "Render/Models/BoneManager.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "Character/CharacterManager.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "GameLogic/Social/MonkSystem.h"
#include "UI/NewUI/NewUISystem.h"
#include "Camera/CameraManager.h"
#include "Camera/CameraProjection.h"
#include "Camera/OrbitalCamera.h"
#include "Engine/Object/CullingConstants.h"

// DevEditor function declarations
#ifdef _EDITOR
extern "C" float DevEditor_GetLoginObjectDist();
#endif

extern vec3_t VertexTransform[MAX_MESH][MAX_VERTICES];
extern vec3_t LightTransform[MAX_MESH][MAX_VERTICES];


OBJECT g_CloudsLow;
void   RenderCloudLowLevel(int index, int Type)
{
    OBJECT* o = &g_CloudsLow;

    o->Alpha   = 1.f;
    o->Live    = true;
    o->Type    = Type;
    o->SubType = 0;
    o->Scale   = 10.f;

    if (o->LifeTime != 10)
    {
        Vector(0.f, 0.f, 0.f, o->StartPosition);
        Vector(0.f, 0.f, 0.f, o->Position);
    }
    o->LifeTime = 10;

    Vector(0.f, 0.f, 0.f, o->Angle);
    Vector(0.f, 0.f, 0.f, o->HeadAngle);
    Vector(0.f, 0.f, 0.f, o->HeadTargetAngle);

    o->EnableBoneMatrix    = false;
    o->CurrentAction       = 0;
    o->PriorAction         = 0;
    o->AnimationFrame      = 1.f;
    o->PriorAnimationFrame = 1.f;

    o->BlendMeshLight = 1.f;
    o->LightEnable    = true;

    o->HiddenMesh = -1;

    if (index != 0)
    {
        vec3_t delPosition;
        delPosition[0] = (Hero->Object.Position[0] - o->Position[0]);
        delPosition[1] = (Hero->Object.Position[1] - o->Position[1]);
        delPosition[2] = 0.f;

        float  Matrix[3][4];
        vec3_t angle;

        Vector(0.f, 0.f, -45.f, angle);
        AngleMatrix(angle, Matrix);
        VectorRotate(delPosition, Matrix, delPosition);

        if (index == 1)
        {
            o->StartPosition[0] -= sinf(WorldTime * 0.0002f) * 0.001f;
            o->StartPosition[1] += cosf(WorldTime * 0.0002f) * 0.001f;
        }
        else
        {
            o->StartPosition[0] += sinf(WorldTime * 0.0002f) * 0.001f;
            o->StartPosition[1] -= cosf(WorldTime * 0.0002f) * 0.001f;
        }

        if (index == 1)
        {
            o->BlendMesh = -1;
        }
        else
        {
            o->BlendMeshLight = 1.f;
            o->BlendMesh      = 0;
        }
        o->BlendMeshTexCoordU = o->StartPosition[0];
        o->BlendMeshTexCoordV = o->StartPosition[1];
        Vector(Hero->Object.Position[0], Hero->Object.Position[1], Hero->Object.Position[2] - 150.f + (index * 20),
               o->Position);

        RenderObject(o);
    }
}

namespace
{
void EmitGradeWeaponLights(CHARACTER* c, BMD* b)
{
    int     weaponIndex;
    int     weaponIndex2;
    vec3_t  vRelativePos, vPos, vLight;
    float   fLight2, fScale;
    int     Level;
    PART_t* w;

    for (int i = 0; i < 2; i++)
    {
        w     = &c->Weapon[i];
        Level = w->Level;
        if (Level < 15 || w->Type == -1)
            continue;

        if (MODEL_BOW <= w->Type && w->Type < MODEL_STAFF)
        {
            weaponIndex  = 27;
            weaponIndex2 = 28;
        }
        else
        {
            weaponIndex  = (i == 0 ? 27 : 36);
            weaponIndex2 = (i == 0 ? 28 : 37);
        }

        switch (Level)
        {
            case 15: {
                Vector(0.0f, 0.0f, 0.0f, vRelativePos);
                b->TransformByObjectBone(vPos, &c->Object, weaponIndex, vRelativePos);
                Vector(1.0f, 0.6f, 0.0f, vLight);
                CreateSprite(BITMAP_LIGHT, vPos, 0.6f, vLight, &c->Object);

                Vector(10.0f, 0.0f, 0.0f, vRelativePos);
                b->TransformByObjectBone(vPos, &c->Object, weaponIndex, vRelativePos);
                Vector(1.0f, 0.6f, 0.0f, vLight);
                CreateSprite(BITMAP_LIGHT, vPos, 0.6f, vLight, &c->Object);

                Vector(20.0f, 0.0f, 0.0f, vRelativePos);
                b->TransformByObjectBone(vPos, &c->Object, weaponIndex, vRelativePos);
                Vector(1.0f, 0.6f, 0.0f, vLight);
                CreateSprite(BITMAP_LIGHT, vPos, 0.6f, vLight, &c->Object);

                Vector(10.0f, 0.0f, 0.0f, vRelativePos);
                b->TransformByObjectBone(vPos, &c->Object, weaponIndex2, vRelativePos);

                fLight2 = absf(sinf(WorldTime * 0.002f));
                Vector(0.7f * fLight2 + 0.3f, 0.1f * fLight2 + 0.1f, 0.0f, vLight);
                CreateSprite(BITMAP_MAGIC, vPos, 0.35f, vLight, &c->Object);

                Vector(1.0f, 1.0f, 1.0f, vLight);
                fScale = (float)(rand() % 60) * 0.01f;
                CreateSprite(BITMAP_FLARE_RED, vPos, 0.6f * fScale + 0.4f, vLight, &c->Object);

                Vector(1.0f, 0.2f, 0.0f, vLight);
                fScale = (float)(rand() % 80 + 10) * 0.01f * 1.0f;
                CreateParticleFpsChecked(BITMAP_LIGHTNING_MEGA1 + rand() % 3, vPos, c->Object.Angle, vLight, 0, fScale);
            }
            break;
        }  //switch
    }  //for
}

void FindGradeArmorAttachments(int k, int (&bornIndex)[2], int (&gradeType)[2])
{
    switch (k)
    {
        case 1: {
            bornIndex[0] = 20;
            bornIndex[1] = -1;
            gradeType[0] = MODEL_15GRADE_ARMOR_OBJ_HEAD;
            gradeType[1] = -1;
        }
        break;
        case 2: {
            bornIndex[0] = 35;
            bornIndex[1] = 26;
            gradeType[0] = MODEL_15GRADE_ARMOR_OBJ_BODYLEFT;
            gradeType[1] = MODEL_15GRADE_ARMOR_OBJ_BODYRIGHT;
        }
        break;
        case 3: {
            bornIndex[0] = 3;
            bornIndex[1] = 10;
            gradeType[0] = MODEL_15GRADE_ARMOR_OBJ_PANTLEFT;
            gradeType[1] = MODEL_15GRADE_ARMOR_OBJ_PANTRIGHT;
        }
        break;
        case 4: {
            bornIndex[0] = 36;
            bornIndex[1] = 27;
            gradeType[0] = MODEL_15GRADE_ARMOR_OBJ_ARMLEFT;
            gradeType[1] = MODEL_15GRADE_ARMOR_OBJ_ARMRIGHT;
        }
        break;
        case 5: {
            bornIndex[0] = 4;
            bornIndex[1] = 11;
            gradeType[0] = MODEL_15GRADE_ARMOR_OBJ_BOOTLEFT;
            gradeType[1] = MODEL_15GRADE_ARMOR_OBJ_BOOTRIGHT;
        }
        break;
        default:
            bornIndex[0] = -1;
            bornIndex[1] = -1;
            gradeType[0] = -1;
            gradeType[1] = -1;
            break;
    }
}

void StepSingleGradeArmorSpriteSet(CHARACTER* c, BMD* b, PART_t* w, int boneIdx, int modelType)
{
    w->LinkBone = static_cast<BYTE>(boneIdx);
    StepLinkObjectVisuals(0.f, 0.f, 0.f, c, w, modelType, 0, 0, true, true);

    OBJECT* o = &c->Object;
    vec3_t vPos, vLight;
    b->TransformByBoneMatrix(vPos, BoneTransform[0], o->Position);

    const float fLight2 = absf(sinf(WorldTime * 0.01f));
    Vector(0.2f * fLight2, 0.4f * fLight2, 1.0f * fLight2, vLight);
    CreateSprite(BITMAP_MAGIC, vPos, 0.12f, vLight, o);

    Vector(0.4f, 0.7f, 1.0f, vLight);
    CreateSprite(BITMAP_SHINY + 5, vPos, 0.4f, vLight, o);

    Vector(0.1f, 0.3f, 1.0f, vLight);
    CreateSprite(BITMAP_PIN_LIGHT, vPos, 0.6f, vLight, o, 90.0f);
}

void StepGradeArmorVisuals(CHARACTER* c, BMD* b)
{
    int bornIndex[2]{};
    int gradeType[2]{};

    for (int k = 1; k < MAX_BODYPART; k++)
    {
        PART_t* w = &c->BodyPart[k];
        if (w->Level != 15 || w->Type == -1)
            continue;

        FindGradeArmorAttachments(k, bornIndex, gradeType);
        for (int m = 0; m < 2; m++)
        {
            if (gradeType[m] != -1)
                StepSingleGradeArmorSpriteSet(c, b, w, bornIndex[m], gradeType[m]);
        }
    }
}

void RenderGradeArmorLinksPure(CHARACTER* c)
{
    int bornIndex[2]{};
    int gradeType[2]{};

    for (int k = 1; k < MAX_BODYPART; k++)
    {
        const PART_t* w = &c->BodyPart[k];
        if (w->Level != 15 || w->Type == -1)
            continue;

        FindGradeArmorAttachments(k, bornIndex, gradeType);
        for (int m = 0; m < 2; m++)
        {
            if (gradeType[m] == -1)
                continue;

            PART_t partCopy = *w;
            partCopy.LinkBone = static_cast<BYTE>(bornIndex[m]);
            RenderLinkObject(0.f, 0.f, 0.f, c, &partCopy, gradeType[m], 0, 0, true, true);
        }
    }
}
} // namespace

void StepGradeObjectVisuals(CHARACTER* c)
{
    if (c == nullptr || !c->Object.BoneTransform)
        return;

    BMD* b = &Models[c->Object.Type];
    EmitGradeWeaponLights(c, b);
    StepGradeArmorVisuals(c, b);
}

void NextGradeObjectRender(CHARACTER* c)
{
    if (c == nullptr || !c->Object.BoneTransform)
        return;

    RenderGradeArmorLinksPure(c);
}
