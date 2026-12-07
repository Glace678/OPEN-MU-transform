// Purpose: world object movement and render orchestration.
// Start here: RenderObjects, RenderObjects_AfterCharacter and MoveObjects.
// Object placement: WorldObjectPlacement.cpp owns spatial-block operations and file I/O.
// Item drops and world presentation: GroundItemWorld.cpp; labels remain in inventory UI.
// Part palettes: ObjectPartPalette.cpp; ordered material passes: ObjectPartMaterials.cpp.
// Invariant: preserve world pass ordering, animation clocks, and object-list ownership.

#include "stdafx.h"
#include "Engine/Object/WorldObjectVisibility.h"
#include "Engine/Object/WorldObjectModelPasses.h"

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

int          g_iTotalObj = 0;
OBJECT_BLOCK ObjectBlock[256];
OBJECT       Boids[MAX_BOIDS];
OBJECT       Fishs[MAX_FISHS];
OBJECT       Mounts[MAX_MOUNTS];
OPERATE      Operates[MAX_OPERATES];
//int   World = -1;
float EarthQuake;

namespace
{
bool IntersectsObject(OBJECT* object)
{
    if (!object->Live || !object->Visible || !(object->Alpha >= 0.01f))
        return false;
    BMD* model = &Models[object->Type];
    model->BodyScale = object->Scale;
    model->CurrentAction = object->CurrentAction;
    VectorCopy(object->Position, model->BodyOrigin);
    model->Animation(BoneTransform, object->AnimationFrame, object->PriorAnimationFrame,
        object->PriorAction, object->Angle, object->HeadAngle, false, false);
    model->Transform(BoneTransform, object->BoundingBoxMin, object->BoundingBoxMax, &object->OBB, true);
    return CollisionDetectLineToOBB(MousePosition, MouseTarget, object->OBB)
        && model->CollisionDetectLineToMesh(MousePosition, MouseTarget);
}
} // namespace

OBJECT* CollisionDetectObjects(OBJECT* PickObject)
{
    OBJECT* lastHit = nullptr;
    InitCollisionDetectLineToFace();
    for (auto& block : ObjectBlock)
    {
        for (auto* object = block.Head; object; object = object->Next)
        {
            // Preserve the legacy last eligible hit in traversal order.
            if (IntersectsObject(object))
                lastHit = object;
        }
    }
    return lastHit;
}

void BodyLight(OBJECT* o, BMD* b)
{
    if (o->Type == MODEL_DARK_PHEONIX_SHIELD)
    {
        Vector(.6f, .6f, .6f, b->BodyLight);
        return;
    }
    if (o->Type == MODEL_PROTECT)
    {
        float Luminosity = sinf(WorldTime * 0.003f) * 0.5f + 0.5f;
        Vector(Luminosity, Luminosity, Luminosity, b->BodyLight);
        return;
    }

    b->LightEnable = o->LightEnable;
    if (o->LightEnable)
    {
        vec3_t Light;
        RequestTerrainLight(o->Position[0], o->Position[1], Light);
        VectorAdd(Light, o->Light, b->BodyLight);
    }
    else
    {
        vec3_t Light;
        RequestTerrainLight(o->Position[0], o->Position[1], Light);
        VectorScale(Light, 0.1f, Light);
        VectorAdd(Light, o->Light, b->BodyLight);
    }
}

extern float BoneScale;

namespace
{
void PrepareObjectSelectionScale(OBJECT* o, BMD* b, int Select, bool Translate)
{
    BoneScale = 1.f;
    if (3 == Select)
    {
        BoneScale = 1.4f;
    }
    else if (2 == Select)
    {
        BoneScale = 1.2f;
    }
    else if (1 == Select)
    {
        b->LightEnable = false;

        if (gMapManager.InChaosCastle() == true || o->Kind != KIND_NPC)
        {
            Vector(0.1f, 0.01f, 0.f, b->BodyLight);
            if (o->Type == MODEL_BALI)
            {
                BoneScale = 1.2f;
            }
            else
            {
                BoneScale = 1.f + (0.1f / o->Scale);
            }
            if (o->m_fEdgeScale != 1.2f)
            {
                BoneScale = o->m_fEdgeScale;
            }
        }
        else
        {
            Vector(0.02f, 0.1f, 0.f, b->BodyLight);
            BoneScale = 1.2f;
            BoneScale = o->m_fEdgeScale;
        }
        float Scale = BoneScale;
        RenderPartObjectEdge(b, o, RENDER_BRIGHT, Translate, Scale);

        if (gMapManager.InChaosCastle() == true || o->Kind != KIND_NPC)
        {
            Vector(0.7f, 0.07f, 0.f, b->BodyLight);
            if (o->Type == MODEL_BALI)
            {
                BoneScale = 1.08f;
            }
            else
            {
                BoneScale = 1.f + (0.04f / o->Scale);
            }
            if (o->m_fEdgeScale != 1.2f)
            {
                BoneScale = maxf(o->m_fEdgeScale - 0.04f, 1.01f);
            }
        }
        else
        {
            Vector(0.16f, 0.7f, 0.f, b->BodyLight);
            BoneScale = 1.08f;
            BoneScale = maxf(o->m_fEdgeScale - 0.12f, 1.01f);
        }

        Scale = BoneScale;
        RenderPartObjectEdge(b, o, RENDER_BRIGHT, Translate, Scale);
        BodyLight(o, b);
        BoneScale = 1.f;
    }
}

} // namespace

bool Calc_RenderObject(OBJECT* o, bool Translate, int Select, int ExtraMon)
{
    if (o->Alpha < 0.01f)
    {
        return false;
    }

    BMD* b            = &Models[o->Type];
    b->BodyHeight     = 0.f;
    b->ContrastEnable = o->ContrastEnable;
    BodyLight(o, b);
    b->BodyScale     = o->Scale;
    b->CurrentAction = o->CurrentAction;
    VectorCopy(o->Position, b->BodyOrigin);

    if (o->Type == MODEL_CASTLE_GATE)
    {
        vec3_t Position;
        VectorCopy(o->Position, Position);

        Position[1] += 60.f;
        VectorCopy(Position, b->BodyOrigin);
    }
    else if (o->Type == MODEL_STATUE_OF_SAINT)
    {
        vec3_t Position;
        VectorCopy(o->Position, Position);

        Position[1] += 120.f;
        VectorCopy(Position, b->BodyOrigin);
    }

    float poseFrame = o->AnimationFrame;
    if (o->Owner != NULL)
    {
        if (g_isCharacterBuff(o->Owner, eDeBuff_Stun) || g_isCharacterBuff(o->Owner, eDeBuff_Sleep))
        {
            poseFrame = 0.f;
        }
    }

    if (o->EnableBoneMatrix)
    {
        b->Animation(o->BoneTransform, poseFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                     o->HeadAngle, false, !Translate);
        SetActiveBoneTransform(o->BoneTransform);
    }
    else
    {
        b->Animation(BoneTransform, poseFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle,
                     false, !Translate);
        SetActiveBoneTransform(BoneTransform);
    }

    PrepareObjectSelectionScale(o, b, Select, Translate);
    // CPU fallbacks can still read per-mesh transformed vertices.
    WorldObject::TransformBounds(*b, *o, BoneTransform, Translate);

    return true;
}

bool Calc_ObjectAnimation(OBJECT* o, bool Translate, int Select)
{
    if (o->Alpha < 0.01f)
        return false;

    BMD* b            = &Models[o->Type];
    b->BodyHeight     = 0.f;
    b->ContrastEnable = o->ContrastEnable;
    BodyLight(o, b);
    b->BodyScale     = o->Scale;
    b->CurrentAction = o->CurrentAction;
    VectorCopy(o->Position, b->BodyOrigin);

    if (o->EnableBoneMatrix)
    {
        b->Animation(o->BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                     o->HeadAngle, false, !Translate);
    }
    else
    {
        b->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle,
                     false, !Translate);
    }
    return true;
}

void Draw_RenderObject(OBJECT* o, bool Translate, int Select, int ExtraMon)
{
    BMD* b = &Models[o->Type];
    if (EditFlag == EDIT_NONE && o->HiddenMesh == -2)
        return;
    if (ExtraMon == 10)
    {
        WorldModel::DrawSiegeGhost(o, b);
        return;
    }

    WorldModel::PrepareSpecialObjectLight(o, b, ExtraMon);
    if (WorldModel::DrawPrimaryObjectModel(o, b, Translate, Select, ExtraMon))
        return;

    WorldModel::PrepareObjectAilmentLight(o, b);
    if (!WorldModel::DrawMapAndNpcObjectModel(o, b, Translate, Select, ExtraMon) &&
        !WorldModel::DrawAlternateObjectModel(o, b, Translate, Select, ExtraMon))
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
    WorldModel::DrawObjectAilmentAndModelOverlays(o, b);
}

void RenderObject(OBJECT* o, bool Translate, int Select, int ExtraMon)
{
    if (Calc_RenderObject(o, Translate, Select, ExtraMon) == false)
    {
        return;
    }
    Draw_RenderObject(o, Translate, Select, ExtraMon);
}

void RenderObject_AfterImage(OBJECT* o, bool Translate, int Select, int ExtraMon)
{
    float fAnimationFrame = o->AnimationFrame;
    float fAni1, fAni2;

    fAni1 = fAnimationFrame - 1.4f;
    fAni2 = fAnimationFrame - 0.7f;
    if (fAni1 > 0.0f)
    {
        o->Alpha          = 0.2f;
        o->AnimationFrame = fAni1;
        RenderObject(o, Translate, Select, 0);
    }
    if (fAni2 > 0.0f)
    {
        o->Alpha          = 0.6f;
        o->AnimationFrame = fAni2;
        RenderObject(o, Translate, Select, 0);
    }

    o->Alpha          = 1.0f;
    o->AnimationFrame = fAnimationFrame;
    RenderObject(o, Translate, Select, 0);
}

void RenderCharacter_AfterImage(CHARACTER* pCha, PART_t* pPart, bool Translate, int Select, float AniInterval1,
                                float AniInterval2)
{
    OBJECT* pObj            = &pCha->Object;
    float   fAnimationFrame = pObj->AnimationFrame;
    float   fAni1, fAni2;
    int     Type = pPart->Type;

    fAni1 = (float)(fAnimationFrame - AniInterval1);
    fAni2 = (float)(fAnimationFrame - AniInterval2);

    vec3_t vPos, vStartPos, vOrgPos;
    VectorCopy(pObj->Position, vOrgPos);
    VectorCopy(pObj->Position, vPos);
    VectorCopy(pObj->StartPosition, vStartPos);
    VectorSubtract(vPos, vStartPos, vPos);
    float fDis = fAni1 / Models[pObj->Type].Actions[pObj->CurrentAction].NumAnimationKeys;

    if (fAni1 > 0.0f)
    {
        pObj->Alpha          = 0.3f;
        pObj->AnimationFrame = fAni1;
        VectorScale(vPos, fDis, vPos);
        VectorAdd(vStartPos, vPos, vPos);
        VectorCopy(vPos, pObj->Position);
        Calc_ObjectAnimation(pObj, Translate, Select);
        RenderPartObject(pObj, Type, pPart, pCha->Light, pObj->Alpha, pPart->Level, pPart->ExcellentFlags,
                         pPart->AncientDiscriminator, false, false, Translate, Select);
    }

    VectorCopy(vOrgPos, vPos);
    VectorCopy(pObj->StartPosition, vStartPos);
    VectorSubtract(vPos, vStartPos, vPos);
    if (fAni2 > 0.0f)
    {
        fDis                 = fAni2 / Models[pObj->Type].Actions[pObj->CurrentAction].NumAnimationKeys;
        pObj->Alpha          = 0.5f;
        pObj->AnimationFrame = fAni2;
        VectorScale(vPos, fDis, vPos);
        VectorAdd(vStartPos, vPos, vPos);
        VectorCopy(vPos, pObj->Position);
        Calc_ObjectAnimation(pObj, Translate, Select);
        RenderPartObject(pObj, Type, pPart, pCha->Light, pObj->Alpha, pPart->Level, pPart->ExcellentFlags,
                         pPart->AncientDiscriminator, false, false, Translate, Select);
    }

    VectorCopy(vOrgPos, pObj->Position);
    pObj->Alpha          = 1.0f;
    pObj->AnimationFrame = fAnimationFrame;
    Calc_ObjectAnimation(pObj, Translate, Select);
    RenderPartObject(pObj, Type, pPart, pCha->Light, pObj->Alpha, pPart->Level, pPart->ExcellentFlags,
                     pPart->AncientDiscriminator, false, false, Translate, Select);
}
