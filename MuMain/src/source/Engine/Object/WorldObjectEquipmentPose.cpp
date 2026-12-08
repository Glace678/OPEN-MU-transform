// Purpose: Cloth transforms, equipment edges and shadows.
// Entry points: RenderPartObject and RenderPartObjectEdge.
// Collaborators: character poses, physics and material passes.
// Invariant: cloth belongs to the live equipment instance.

#include "stdafx.h"
#include "Engine/Object/GroundItemWorld.h"
#include "Engine/Object/PartMaterialPasses.h"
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


extern float BoneScale;

void RenderPartObjectEdge(BMD* b, OBJECT* o, int Flag, bool Translate, float Scale)
{
    if (g_isCharacterBuff(o, eBuff_Cloaking))
    {
        return;
    }

    b->LightEnable = false;

    BoneScale = Scale;
    if (o->EnableBoneMatrix == 1)
    {
        b->Transform(o->BoneTransform, o->BoundingBoxMin, o->BoundingBoxMax, &o->OBB, Translate);
    }
    else
    {
        b->Transform(BoneTransform, o->BoundingBoxMin, o->BoundingBoxMax, &o->OBB);
    }

    if (o->Type == MODEL_WARCRAFT)
    {
        b->BeginRender(o->Alpha);
        if (o->Alpha >= 0.99f)
        {
            glColor3fv(b->BodyLight);
        }
        else
        {
            glColor4f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2], o->Alpha);
        }
        b->RenderMesh(0, Flag, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        b->EndRender();
    }
    else if (o->Type == MODEL_PERSONA)
    {
        glColor3fv(b->BodyLight);
        b->RenderMesh(0, Flag, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        b->RenderMesh(1, Flag, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
    }
    else if (o->Type == MODEL_DREADFEAR)
    {
        glColor3fv(b->BodyLight);
        b->RenderMesh(0, Flag, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        b->RenderMesh(1, Flag, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
    }
    else if (o->Type == MODEL_DARK_SKULL_SOLDIER_5)
    {
        glColor3fv(b->BodyLight);
        b->RenderMesh(0, Flag, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        b->RenderMesh(2, Flag, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        b->RenderMesh(3, Flag, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
    }
    else
    {
        b->RenderBody(Flag, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
    }

    BoneScale = 1.f;
}

void RenderPartObjectEdge2(BMD* b, OBJECT* o, int Flag, bool Translate, float Scale, OBB_t* OBB)
{
    vec3_t tmp;

    b->LightEnable = false;

    BoneScale = Scale;
    b->Transform(BoneTransform, tmp, tmp, OBB, Translate);
    b->RenderBody(Flag, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  o->HiddenMesh);

    BoneScale = 1.f;
}

void RenderPartObjectEdgeLight(BMD* b, OBJECT* o, int Flag, bool Translate, float Scale)
{
    float Luminosity = sinf(WorldTime * 0.001f) * 0.5f + 0.5f;
    Vector(Luminosity * 1.f, Luminosity * 0.8f, Luminosity * 0.3f, b->BodyLight);
    RenderPartObjectEdge(b, o, Flag, Translate, Scale);
}

namespace
{
void PrepareEquipmentSelectionScale(OBJECT* o, BMD* b, bool Translate, int Select)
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
        float Scale = 1.2f;
        Scale       = o->m_fEdgeScale;
        if (o->Kind == KIND_NPC)
        {
            Vector(0.02f, 0.1f, 0.f, b->BodyLight);
        }
        else
        {
            Vector(0.1f, 0.03f, 0.f, b->BodyLight);
        }

        if (gMapManager.InChaosCastle())
        {
            Vector(0.1f, 0.01f, 0.f, b->BodyLight);
            Scale = 1.f + 0.1f / o->Scale;
        }

        RenderPartObjectEdge(b, o, RENDER_BRIGHT, Translate, Scale);
        if (o->Kind == KIND_NPC)
        {
            Vector(0.16f, 0.7f, 0.f, b->BodyLight);
        }
        else
        {
            Vector(0.7f, 0.2f, 0.f, b->BodyLight);
        }

        if (gMapManager.InChaosCastle())
        {
            Vector(0.7f, 0.07f, 0.f, b->BodyLight);
            Scale = 1.f + 0.04f / o->Scale + 0.02f;
        }
        RenderPartObjectEdge(b, o, RENDER_BRIGHT, Translate, Scale - 0.02f);
    }
}

int EquipmentClothKind(int Type)
{
    switch (Type)
    {
        case MODEL_GRAND_SOUL_PANTS:
            return 1;
        case MODEL_DIVINE_PANTS:
            return 2;
        case MODEL_DARK_SOUL_PANTS:
            return 3;
        default:
            return 0;
    }
}

CPhysicsClothMesh* CreateEquipmentClothInstance(OBJECT* o, BMD* b, int Type, int iCloth)
{
    if (!o)
        return nullptr;
    auto cloth = std::make_unique<CPhysicsClothMesh>();
    switch (iCloth)
    {
        case 1:
            if (!cloth->Create(o, 2, 17, 0.0f, 9.0f, 7.0f, 5, 8, 45.0f, 85.0f, BITMAP_PANTS_G_SOUL,
                               BITMAP_PANTS_G_SOUL, PCT_MASK_ALPHA | PCT_HEAVY | PCT_STICKED | PCT_SHORT_SHOULDER,
                               Type))
                return nullptr;
            cloth->AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
            return cloth.release();
        case 2:
            if (!cloth->Create(o, 3, 2, PCT_OPT_CORRECTEDFORCE | PCT_HEAVY, Type))
                return nullptr;
            cloth->AddCollisionSphere(0.0f, 0.0f, -15.0f, 22.0f, 2);
            cloth->AddCollisionSphere(0.0f, 0.0f, -27.0f, 23.0f, 2);
            cloth->AddCollisionSphere(0.0f, 0.0f, -40.0f, 24.0f, 2);
            cloth->AddCollisionSphere(0.0f, 0.0f, -54.0f, 25.0f, 2);
            cloth->AddCollisionSphere(0.0f, 0.0f, -69.0f, 26.0f, 2);
            return cloth.release();
        case 3:
            if (!b || !b->Meshs || !b->IndexTexture || b->NumMeshs <= 2)
                return nullptr;
            if (!cloth->Create(o, 2, 17, 0.0f, 9.0f, 7.0f, 7, 5, 50.0f, 100.0f,
                               b->IndexTexture[b->Meshs[2].Texture], b->IndexTexture[b->Meshs[2].Texture],
                               PCT_MASK_ALPHA | PCT_HEAVY | PCT_STICKED | PCT_SHORT_SHOULDER, Type))
                return nullptr;
            cloth->AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
            return cloth.release();
        default:
            return nullptr;
    }
}

void InitEquipmentCloth(PART_t* p, OBJECT* o, BMD* b, int Type, int iCloth)
{
    CPhysicsClothMesh* created = CreateEquipmentClothInstance(o, b, Type, iCloth);
    if (!created)
        return;
    p->m_byNumCloth = 1;
    p->m_pCloth[0]  = static_cast<void*>(created);
    p->m_pCloth[1]  = nullptr;
}

void DrawEquipmentCloth(PART_t* p, int Type)
{
    if (!p || !p->m_pCloth[0] || EquipmentClothKind(Type) == 0)
        return;
    for (int i = 0; i < p->m_byNumCloth; ++i)
    {
        auto* pCloth = static_cast<CPhysicsCloth*>(p->m_pCloth[i]);
        if (pCloth)
            pCloth->Render();
    }
}

void StepCostumeClothArray(OBJECT* o, float elapsed)
{
    auto* cloth = static_cast<CPhysicsCloth*>(o->m_pCloth);
    if (!cloth)
        return;
    for (int k = 0; k < o->m_byNumCloth; ++k)
    {
        if (!cloth[k].Move2(elapsed, 5))
        {
            DeleteCloth(nullptr, o);
            return;
        }
    }
}
} // namespace

namespace
{
bool SamplePotionPose(BMD& model, OBJECT& object, int type, bool translate)
{
    if (type != MODEL_POTION + 64 || !model.Actions || model.CurrentAction >= model.NumActions)
        return false;
    const auto& action = model.Actions[model.CurrentAction];
    const int period = action.NumAnimationKeys - (action.LockPositions && !action.Loop ? 1 : 0);
    if (period <= 0 || model.NumBones <= 0 || model.NumBones > MAX_BONES)
        return false;
    const auto phase = static_cast<float>(std::fmod(std::max(0.0, WorldTime) / 140.0, period));
    model.Animation(BoneTransform, phase, phase, model.CurrentAction, object.Angle, object.HeadAngle,
                    false, !translate);
    return true;
}
}

void RenderPartObject(OBJECT* o, int Type, void* p2, vec3_t Light, float Alpha, int ItemLevel, int ExcellentFlags,
                      int ancientDiscriminator, bool GlobalTransform, bool HideSkin, bool Translate, int Select,
                      int RenderType)
{
    if (Alpha <= 0.01f)
    {
        return;
    }

    auto* p = (PART_t*)p2;

    if (Type == MODEL_POTION + 12)
    {
        int Level = ItemLevel;

        if (Level == 0)
        {
            Type = MODEL_EVENT;
        }
        else if (Level == 2)
        {
            Type = MODEL_EVENT + 1;
        }
    }

    BMD* b            = &Models[Type];
    b->HideSkin       = HideSkin;
    b->BodyScale      = o->Scale;
    b->ContrastEnable = o->ContrastEnable;
    b->LightEnable    = o->LightEnable;
    VectorCopy(o->Position, b->BodyOrigin);

    PrepareEquipmentSelectionScale(o, b, Translate, Select);
    BodyLight(o, b);

    if (SamplePotionPose(*b, *o, Type, Translate) || GlobalTransform)
    {
        b->Transform(BoneTransform, o->BoundingBoxMin, o->BoundingBoxMax, &o->OBB, Translate);
    }
    else
    {
        b->Transform(o->BoneTransform, o->BoundingBoxMin, o->BoundingBoxMax, &o->OBB, Translate);
    }

    DrawEquipmentCloth(p, Type);

    if (!g_CMonkSystem.RageFighterEffect(o, Type))
        RenderPartObjectEffect(o, Type, Light, Alpha, ItemLevel, ExcellentFlags, ancientDiscriminator, Select,
                               RenderType);
}

namespace PartMaterial
{
void StepActorCostumeCloth(OBJECT* o)
{
    if (!o || !o->Live || o->Kind != KIND_PLAYER || o->Type != MODEL_PLAYER)
        return;
    if (o->SubType == MODEL_HALLOWEEN)
    {
        PrepareHalloweenCloth(o);
        StepCostumeClothArray(o, 0.005f);
    }
    else if (o->SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER || o->SubType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER)
    {
        if (o->SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER)
            PrepareAlliedCloth(o);
        else
            PrepareIllusionCloth(o);
        const bool frozen = g_isCharacterBuff(o, eDeBuff_Stun) || g_isCharacterBuff(o, eDeBuff_Sleep);
        StepCostumeClothArray(o, frozen ? 0.0f : 0.005f);
    }
}

void StepEquipmentPartCloth(void* rawPart, OBJECT* o, BMD* b, int type)
{
    auto* p = static_cast<PART_t*>(rawPart);
    if (!p)
        return;
    const int iCloth = (!o || !o->Live) ? 0 : EquipmentClothKind(type);
    if (iCloth == 0)
    {
        if (p->m_pCloth[0] || p->m_pCloth[1])
            DeleteCloth(nullptr, nullptr, p);
        return;
    }
    if (!p->m_pCloth[0])
        InitEquipmentCloth(p, o, b, type, iCloth);
    if (!p->m_pCloth[0])
        return;
    for (int i = 0; i < p->m_byNumCloth; ++i)
    {
        auto* pCloth = static_cast<CPhysicsCloth*>(p->m_pCloth[i]);
        if (!pCloth || !pCloth->Move2(0.005f, 5))
        {
            DeleteCloth(nullptr, nullptr, p);
            return;
        }
    }
}
}

float AmbientShadowAngle = 180.f;

void CopyShadowAngle(OBJECT* o, BMD* b)
{
    /*VectorCopy(o->ShadowAngle,b->ShadowAngle);
    if(o->ShadowAlpha >= 0.5f)
    {
    }
    else
    {
        b->ShadowAngle[2] = AmbientShadowAngle;
    }*/
}

void InitShadowAngle()
{
    /*for(int i=0;i<16;i++)
    {
        for(int j=0;j<16;j++)
        {
            OBJECT_BLOCK *ob = &ObjectBlock[i*16+j];
            OBJECT       *o  = ob->Head;
            while(1)
            {
                if(o != NULL)
                {
                    if(o->Live && o->Visible)
                    {
                        o->Distance = 9999.f*9999.f;
                        o->ShadowAlpha = 0.f;
                    }
                    if(o->Next == NULL) break;
                    o = o->Next;
                }
                else break;
            }
        }
    }*/
}

void ShadowAngle(OBJECT* Owner)
{
    /*for(int i=0;i<16;i++)
    {
        for(int j=0;j<16;j++)
        {
            OBJECT_BLOCK *ob = &ObjectBlock[i*16+j];
            OBJECT       *o  = ob->Head;
            while(1)
            {
                if(o != NULL)
                {
                    if(o->Live && o->Visible)
                    {
                        vec3_t Range;
                        VectorSubtract(Owner->Position,o->Position,Range);
                        float Distance = Range[0]*Range[0]+Range[1]*Range[1];
                        if(Distance<=400.f*400.f && o->Distance>Distance)
                        {
                            o->Distance = Distance;
                            o->ShadowAlpha = (400.f*400.f-Distance)/(400.f*400.f);
                            o->ShadowAngle[2] = 360.f-CreateAngle2D(o->Position, Owner->Position);
                        }
                    }
                    if(o->Next == NULL) break;
                    o = o->Next;
                }
                else break;
            }
        }
    }*/
}

void CreateShadowAngle()
{
    for (auto& block : ObjectBlock)
    {
        for (auto* object = block.Head; object; object = object->Next)
        {
            if (!object->Live)
                continue;
            object->Visible = true;
            ShadowAngle(object);
        }
    }
}

void RenderObjectShadow() {}

bool IsPartyMemberBuff(int partyindex, eBuffState buffstate)
{
    return false;
}

bool isPartyMemberBuff(int partyindex)
{
    return false;
}

#ifdef CSK_DEBUG_RENDER_BOUNDINGBOX
void RenderBoundingBox(OBJECT* pObj)
{
    EnableAlphaBlend();

    float Matrix[3][4];
    AngleMatrix(pObj->Angle, Matrix);
    Matrix[0][3] = pObj->Position[0];
    Matrix[1][3] = pObj->Position[1];
    Matrix[2][3] = pObj->Position[2];

    vec3_t BoundingVertices[8];
    Vector(pObj->BoundingBoxMax[0], pObj->BoundingBoxMax[1], pObj->BoundingBoxMax[2], BoundingVertices[0]);
    Vector(pObj->BoundingBoxMax[0], pObj->BoundingBoxMax[1], pObj->BoundingBoxMin[2], BoundingVertices[1]);
    Vector(pObj->BoundingBoxMax[0], pObj->BoundingBoxMin[1], pObj->BoundingBoxMax[2], BoundingVertices[2]);
    Vector(pObj->BoundingBoxMax[0], pObj->BoundingBoxMin[1], pObj->BoundingBoxMin[2], BoundingVertices[3]);
    Vector(pObj->BoundingBoxMin[0], pObj->BoundingBoxMax[1], pObj->BoundingBoxMax[2], BoundingVertices[4]);
    Vector(pObj->BoundingBoxMin[0], pObj->BoundingBoxMax[1], pObj->BoundingBoxMin[2], BoundingVertices[5]);
    Vector(pObj->BoundingBoxMin[0], pObj->BoundingBoxMin[1], pObj->BoundingBoxMax[2], BoundingVertices[6]);
    Vector(pObj->BoundingBoxMin[0], pObj->BoundingBoxMin[1], pObj->BoundingBoxMin[2], BoundingVertices[7]);

    vec3_t TransformVertices[8];
    for (int j = 0; j < 8; j++)
    {
        VectorTransform(BoundingVertices[j], Matrix, TransformVertices[j]);
    }

    IR::Begin(GL_LINES);
    PassthroughShader::Instance().SetUseTexture(false);
    struct DebugCorner
    {
        float u;
        float v;
        int vertex;
    };
    struct DebugFace
    {
        float gray;
        DebugCorner corners[4];
    };
    constexpr DebugFace faces[] = {
        {0.2f, {{1.0F, 1.0F, 7}, {1.0F, 0.0F, 6}, {0.0F, 0.0F, 4}, {0.0F, 1.0F, 5}}},
        {0.2f, {{0.0F, 1.0F, 0}, {1.0F, 1.0F, 2}, {1.0F, 0.0F, 3}, {0.0F, 1.0F, 1}}},
        {0.6f, {{1.0F, 1.0F, 7}, {1.0F, 0.0F, 3}, {0.0F, 0.0F, 2}, {1.0F, 1.0F, 6}}},
        {0.6f, {{0.0F, 1.0F, 0}, {1.0F, 1.0F, 1}, {1.0F, 0.0F, 5}, {0.0F, 1.0F, 4}}},
        {0.4f, {{1.0F, 1.0F, 7}, {1.0F, 0.0F, 5}, {0.0F, 0.0F, 1}, {0.0F, 1.0F, 3}}},
        {0.4f, {{0.0F, 1.0F, 0}, {1.0F, 1.0F, 4}, {1.0F, 0.0F, 6}, {0.0F, 1.0F, 2}}},
    };
    for (const auto& face : faces)
    {
        IR::Color3f(face.gray, face.gray, face.gray);
        for (const auto& corner : face.corners)
        {
            IR::TexCoord2f(corner.u, corner.v);
            IR::Vertex3fv(TransformVertices[corner.vertex]);
        }
    }
    IR::End();
}
#endif  // CSK_DEBUG_RENDER_BOUNDINGBOX
