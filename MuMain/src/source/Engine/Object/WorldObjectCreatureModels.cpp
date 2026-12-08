// Purpose: Creature models, siege ghosts and mount mesh rules.
// Entry points: DrawPrimaryObjectModel and DrawSiegeGhost.
// Collaborators: equipment, status lighting and mesh renderers.
// Invariant: special model recipes match before default material passes.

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

#include "Engine/Object/WorldObjectModelPasses.h"

namespace WorldModel
{
enum class SiegeTeam { Unknown, Attack, Attack2, Attack3, Defense };

SiegeTeam ResolveSiegeTeam(int marker)
{
    switch (marker)
    {
        case PARTS_ATTACK_KING_TEAM_MARK:
        case PARTS_ATTACK_TEAM_MARK: return SiegeTeam::Attack;
        case PARTS_ATTACK_KING_TEAM_MARK2:
        case PARTS_ATTACK_TEAM_MARK2: return SiegeTeam::Attack2;
        case PARTS_ATTACK_KING_TEAM_MARK3:
        case PARTS_ATTACK_TEAM_MARK3: return SiegeTeam::Attack3;
        case PARTS_DEFENSE_KING_TEAM_MARK:
        case PARTS_DEFENSE_TEAM_MARK: return SiegeTeam::Defense;
        default: return SiegeTeam::Unknown;
    }
}

bool MayDrawSiegeGhost(OBJECT* object)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; ++i)
    {
        const auto* character = &CharactersClient[i];
        if (&character->Object != object->Owner)
            continue;
        if (character == Hero || !battleCastle::IsBattleCastleStart() ||
            !g_isCharacterBuff(object->Owner, eBuff_Cloaking))
            continue;
        const auto ownTeam = ResolveSiegeTeam(Hero->EtcPart);
        if (ownTeam != SiegeTeam::Unknown && ownTeam != ResolveSiegeTeam(character->EtcPart))
            return false;
    }
    return true;
}

void DrawSiegeGhost(OBJECT* object, BMD* model)
{
    if (!MayDrawSiegeGhost(object))
        return;
    constexpr float visualAlpha = 0.5f;
    const float scrollU = object->BlendMeshTexCoordU * 8.f;
    const float scrollV = object->BlendMeshTexCoordV * 2.f;
    Vector(1.f, 1.f, 1.f, model->BodyLight);
    for (int mesh = 0; mesh < Models[object->Type].NumMeshs; ++mesh)
        model->RenderMesh(mesh, RENDER_BRIGHT | RENDER_CHROME5, visualAlpha, object->BlendMesh,
            object->BlendMeshLight, scrollU, scrollV, BITMAP_CHROME2);
}

void PrepareSpecialObjectLight(OBJECT* o, BMD* b, int ExtraMon)
{
    if (gMapManager.WorldActive == WD_10HEAVEN)
    {
        if (o->Type == MODEL_DRAGON_)
        {
            Vector(0.02f, 0.05f, 0.15f, b->BodyLight);
        }
    }
    if (gMapManager.InDevilSquare())
    {
        if (o->Type == MODEL_ICE_QUEEN)
        {
            Vector(0.0f, 0.3f, 1.0f, b->BodyLight);
        }
    }
    if (ExtraMon && o->Type == MODEL_BALROG)
    {
        Vector(0.0f, 0.0f, 1.0f, b->BodyLight);
    }
}

void PrepareObjectAilmentLight(OBJECT* o, BMD* b)
{
    if (g_isCharacterBuff(o, eDeBuff_Poison) && g_isCharacterBuff(o, eDeBuff_Freeze))
    {
        Vector(0.3f, 1.f, 0.8f, b->BodyLight);
    }
    else if (g_isCharacterBuff(o, eDeBuff_Poison))
    {
        Vector(0.3f, 1.f, 0.5f, b->BodyLight);
    }
    else if (g_isCharacterBuff(o, eDeBuff_Freeze))
    {
        Vector(0.3f, 0.5f, 1.f, b->BodyLight);
    }
    else if (g_isCharacterBuff(o, eDeBuff_BlowOfDestruction))
    {
        Vector(0.3f, 0.5f, 1.f, b->BodyLight);
    }

    if (o->Type == MODEL_VALKYRIE || o->Type == MODEL_ICE_MONSTER || o->Type == MODEL_ALQUAMOS ||
        o->Type == MODEL_QUEEN_RAINER)
    {
        if (o->Alpha == 1.0f && o->BlendMeshLight == 0.05f)
        {
            o->BlendMeshLight = 1.0f;
        }
    }
}

void AdvanceFred(OBJECT* o, BMD* b)
{
    if (!o->BoneTransform || b->NumBones <= 74)
        return;
    // Eye, pin and collider sampling use the model's scale/origin after the owner's bone matrix.
    // Fixed simulation can run before any draw; another actor may have left its transform in this BMD.
    struct RestoreBasis
    {
        BMD& model;
        float scale;
        vec3_t origin;
        ~RestoreBasis() { model.BodyScale = scale; VectorCopy(origin, model.BodyOrigin); }
    } restore{*b, b->BodyScale, {b->BodyOrigin[0], b->BodyOrigin[1], b->BodyOrigin[2]}};
    b->BodyScale = o->Scale;
    VectorCopy(o->Position, b->BodyOrigin);
    MoveEye(o, b, 14, 15, 71, 72, 73, 74);

    if (!o->m_pCloth)
    {
        auto* pCloth = new CPhysicsCloth[1];
        pCloth[0].Create(o, 10, 0.0f, -10.0f, 0.0f, 5, 12, 150.0f, 190.0f, BITMAP_DEASULER_CLOTH,
                         BITMAP_DEASULER_CLOTH, PCT_MASK_ALPHA | PCT_HEAVY | PCT_STICKED | PCT_SHORT_SHOULDER);
        pCloth[0].AddCollisionSphere(50.0f, -140.0f, -20.0f, 30.0f, 2);
        o->m_pCloth     = (void*)pCloth;
        o->m_byNumCloth = 1;
    }
    auto* pCloth = (CPhysicsCloth*)o->m_pCloth;
    if (!pCloth[0].Move2(0.005f, 5))
        DeleteCloth(nullptr, o); // Fred owns this object cloth, not a character's equipment.
}

void SpecialObjectDrawFred(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->m_pCloth && o->m_byNumCloth == 1)
        static_cast<CPhysicsCloth*>(o->m_pCloth)[0].Render();

    Vector(1.f, 1.f, 1.f, b->BodyLight);
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);

    if (o->CurrentAction != MONSTER01_ATTACK2 || o->AnimationFrame < 2.5f)
    {
        b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        Vector(0.4f, 0.5f, 1.0f, b->BodyLight);
        b->RenderMesh(4, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }
}

void SpecialObjectDrawSpecialmaterial(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == 32)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight);
        b->StreamMesh = 2;
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      -(int)WorldTime % 4000 * 0.00025f, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      -(int)WorldTime % 5000 * 0.0002f, o->BlendMeshTexCoordV);
        b->StreamMesh = -1;
    }
    else if (o->Type == 39 || o->Type == 41)
    {
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight);
    }
    else if (o->Type == 46)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight);
    }
    else if (o->Type == 62)
    {
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh,
                      o->BlendMeshLight);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh,
                      o->BlendMeshLight);

        vec3_t vPos, vRelativePos, vLight;
        Vector(0.f, 0.f, 0.f, vPos);
        Vector(6.f, 5.f, 2.f, vRelativePos);
        Vector(1.f, 1.f, 1.f, vLight);
        float fLumi = sinf(WorldTime * 0.001f) * 0.5f + 0.5f;
        b->TransformPosition(BoneTransform[22], vRelativePos, vPos);
        Vector(1.f, 0.5f, 0.5f, vLight);
        CreateSprite(BITMAP_SHINY + 1, vPos, 1.5f + fLumi / 2.f, vLight, NULL);
        Vector(6.f, -5.f, 2.f, vRelativePos);
        b->TransformPosition(BoneTransform[23], vRelativePos, vPos);
        Vector(1.f, 0.5f, 0.5f, vLight);
        CreateSprite(BITMAP_SHINY + 1, vPos, 1.5f + fLumi / 2.f, vLight, NULL);

        if (rand_fps_check(5))
        {
            Vector(0.f, 0.f, 0.f, vRelativePos);
            b->TransformPosition(BoneTransform[20], vRelativePos, vPos);
            Vector(1.f, 1.f, 1.f, vLight);
            CreateParticleFpsChecked(BITMAP_SMOKE, vPos, o->Angle, vLight);
        }
    }
    else if (o->Type == 67)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh,
                      o->BlendMeshLight);
    }
    else if (o->Type == 68)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh,
                      o->BlendMeshLight);
    }
    else if (o->Type == 64 || o->Type == 65 || o->Type == 66 || o->Type == 80)
    {
        o->m_bRenderAfterCharacter = true;
    }
}

void SpecialObjectDrawDarkHorse(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    Vector(1.f, 1.f, 1.f, b->BodyLight);
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);

    Vector(1.f, 0.8f, 0.3f, b->BodyLight);
    b->RenderMesh(12, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(13, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(14, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(15, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);

    if (gMapManager.WorldActive != WD_10HEAVEN && gMapManager.InHellas() == false)
    {
        if (!g_Direction.m_CKanturu.IsMayaScene())
        {
            EnableAlphaTest();

            if (gMapManager.WorldActive == WD_7ATLANSE)
            {
                glColor4f(0.f, 0.f, 0.f, 0.2f);
            }
            else
            {
                glColor4f(0.f, 0.f, 0.f, 0.7f);
            }
            b->RenderBodyShadow(-1, -1, 8, 9);
            glColor4f(1.f, 1.f, 1.f, 1.f);
            DisableAlphaBlend();
        }
    }
}

void DrawFenrirMeshLayers(OBJECT* o, BMD* b, float fLuminosity)
{
    vec3_t vLight, vPos, vPosition;
    b->BeginRender(1.f);

    b->BodyLight[0] = 1.0f;
    b->BodyLight[1] = 1.0f;
    b->BodyLight[2] = 1.0f;

    if (o->Type == MODEL_FENRIR_GOLD)
    {
        b->StreamMesh = 0;

        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh,
                      o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);

        if (o->CurrentAction == FENRIR_ATTACK_SKILL)
        {
            Vector(1.0f, 0.0f, 0.0f, vLight);
            Vector((float)(rand() % 10 - 10) * 0.5f, 0.f, (float)(rand() % 40 - 20) * 0.5f, vPos);
            b->TransformPosition(BoneTransform[14], vPos, vPosition, false);
            CreateParticleFpsChecked(BITMAP_SPARK + 1, vPosition, o->Angle, vLight, 15,
                                     0.7f + (fLuminosity * 0.05f));
        }

        b->StreamMesh = -1;
    }
    else
    {
        b->StreamMesh = 0;

        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);

        // custom glow? :
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh,
                      o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

        if (o->CurrentAction == FENRIR_ATTACK_SKILL)
        {
            b->BodyLight[0] = 1.0f;
            b->BodyLight[1] = 1.0f;
            b->BodyLight[2] = 1.0f;

            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh,
                          o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

            Vector(1.0f, 0.0f, 0.0f, vLight);
            Vector((float)(rand() % 10 - 10) * 0.5f, 0.f, (float)(rand() % 40 - 20) * 0.5f, vPos);
            b->TransformPosition(BoneTransform[14], vPos, vPosition, false);
            CreateParticleFpsChecked(BITMAP_SPARK + 1, vPosition, o->Angle, vLight, 15,
                                     0.7f + (fLuminosity * 0.05f));
        }
        b->StreamMesh = -1;
    }

    b->EndRender();

}

void DrawFenrirProjectedShadow(BMD* b)
{
    if (gMapManager.WorldActive != WD_10HEAVEN && gMapManager.InHellas() == FALSE)
    {
        if (!g_Direction.m_CKanturu.IsMayaScene())
        {
            EnableAlphaTest();

            if (gMapManager.WorldActive == WD_7ATLANSE)
            {
                glColor4f(0.f, 0.f, 0.f, 0.2f);
            }
            else
            {
                glColor4f(0.f, 0.f, 0.f, 0.7f);
            }

            b->RenderBodyShadow();
            glColor4f(1.f, 1.f, 1.f, 1.f);
            DisableAlphaBlend();
        }
    }

}

void EmitFenrirFaceLights(OBJECT* o, BMD* b, float fLuminosity, vec3_t vLight, vec3_t vPos, vec3_t vPosition)
{
    Vector(0.9f + fLuminosity, 0.2f + (fLuminosity * 0.5f), 0.1f + (fLuminosity * 0.5f), vLight);
    Vector(50.f, 2.f, 11.f, vPos);
    b->TransformPosition(BoneTransform[11], vPos, vPosition, false);
    CreateSprite(BITMAP_LIGHT, vPosition, 0.5f + (fLuminosity * 0.1f), vLight, o);
    CreateSprite(BITMAP_LIGHT, vPosition, 0.5f + (fLuminosity * 0.1f), vLight, o);
    Vector(50.f, 2.f, -11.f, vPos);
    b->TransformPosition(BoneTransform[11], vPos, vPosition, false);
    CreateSprite(BITMAP_LIGHT, vPosition, 0.5f + (fLuminosity * 0.1f), vLight, o);
    CreateSprite(BITMAP_LIGHT, vPosition, 0.5f + (fLuminosity * 0.1f), vLight, o);

    Vector(1.0f, 0.3f, 0.2f, vLight);
    Vector(40.f, 15.f, 0.f, vPos);
    b->TransformPosition(BoneTransform[13], vPos, vPosition, false);
    CreateSprite(BITMAP_LIGHT, vPosition, 1.5f, vLight, o);
    CreateSprite(BITMAP_LIGHT, vPosition, 1.0f, vLight, o);

}

void EmitFenrirGaitEffects(OBJECT* o, BMD* b, float fLuminosity)
{
    vec3_t vLight, vPos, vPosition;
    EmitFenrirFaceLights(o, b, fLuminosity, vLight, vPos, vPosition);

    int iSubType = 0;
    if (o->Type == MODEL_FENRIR_RED)
    {
        Vector(0.8f, 0.0f, 0.0f, vLight);
        iSubType = 1;
    }
    else if (o->Type == MODEL_FENRIR_BLUE)
    {
        Vector(0.1f, 0.1f, 0.8f, vLight);
        iSubType = 2;
    }
    else if (o->Type == MODEL_FENRIR_GOLD)
    {
        Vector(0.8f, 0.8f, 0.1f, vLight);
        iSubType = 4;
    }
    else
    {
        Vector(1.0f, 1.0f, 0.2f, vLight);
        iSubType = 3;
    }
    CreateEffect(MODEL_FENRIR_THUNDER, o->Position, o->Angle, vLight, 0, o);
    CreateEffect(MODEL_FENRIR_THUNDER, o->Position, o->Angle, vLight, 0, o);

    Vector(1.0f, 1.0f, 1.0f, vLight);
    if (o->CurrentAction == FENRIR_WALK)
    {
        if (o->AnimationFrame >= 0.0f && o->AnimationFrame <= 1.5f)
        {
            Vector(0.0f, 0.0f, 0.0f, vPos);
            b->TransformPosition(BoneTransform[22], vPos, vPosition, false);
            CreateEffect(MODEL_FENRIR_FOOT_THUNDER, vPosition, o->Angle, vLight, iSubType, o);
            Vector(0.0f, 0.0f, 0.0f, vPos);
            b->TransformPosition(BoneTransform[28], vPos, vPosition, false);
            CreateEffect(MODEL_FENRIR_FOOT_THUNDER, vPosition, o->Angle, vLight, iSubType, o);
            Vector(0.0f, 0.0f, 0.0f, vPos);
            b->TransformPosition(BoneTransform[36], vPos, vPosition, false);
            CreateEffect(MODEL_FENRIR_FOOT_THUNDER, vPosition, o->Angle, vLight, iSubType, o);
            Vector(0.0f, 0.0f, 0.0f, vPos);
            b->TransformPosition(BoneTransform[44], vPos, vPosition, false);
            CreateEffect(MODEL_FENRIR_FOOT_THUNDER, vPosition, o->Angle, vLight, iSubType, o);
        }
    }
    else if (o->CurrentAction == FENRIR_RUN)
    {
        if (o->AnimationFrame > 1.f && o->AnimationFrame <= 1.4f)
        {
            Vector(0.0f, 0.0f, 0.0f, vPos);
            b->TransformPosition(BoneTransform[22], vPos, vPosition, false);
            CreateEffect(MODEL_FENRIR_FOOT_THUNDER, vPosition, o->Angle, vLight, iSubType, o);
            Vector(0.0f, 0.0f, 0.0f, vPos);
            b->TransformPosition(BoneTransform[28], vPos, vPosition, false);
            CreateEffect(MODEL_FENRIR_FOOT_THUNDER, vPosition, o->Angle, vLight, iSubType, o);
        }
        else if (o->AnimationFrame > 4.8f && o->AnimationFrame <= 5.2f)
        {
            Vector(0.0f, 0.0f, 0.0f, vPos);
            b->TransformPosition(BoneTransform[36], vPos, vPosition, false);
            CreateEffect(MODEL_FENRIR_FOOT_THUNDER, vPosition, o->Angle, vLight, iSubType, o);
            Vector(0.0f, 0.0f, 0.0f, vPos);
            b->TransformPosition(BoneTransform[44], vPos, vPosition, false);
            CreateEffect(MODEL_FENRIR_FOOT_THUNDER, vPosition, o->Angle, vLight, iSubType, o);
        }
    }
}

void SpecialObjectDrawFenrirBlack(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    const float fLuminosity = (float)sinf(WorldTime * 0.002f) * 0.2f;
    DrawFenrirMeshLayers(o, b, fLuminosity);
    DrawFenrirProjectedShadow(b);
    EmitFenrirGaitEffects(o, b, fLuminosity);
}

void SpecialObjectDrawDarkSpirit(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    glColor3f(1.f, 1.f, 1.f);
    b->BeginRender(o->Alpha);
    b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    if (o->WeaponLevel >= 40)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        Vector(0.3f, 0.6f, 1.f, b->BodyLight);
        b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderMesh(3, RENDER_BRIGHT | RENDER_TEXTURE, o->Alpha, 3, sinf(WorldTime * 0.001f),
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_MONSTER_SKIN + 2);
    }
    else if (o->WeaponLevel >= 20)
    {
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
    else
    {
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
    b->EndRender();

    if (gMapManager.WorldActive != WD_10HEAVEN && gMapManager.InHellas() == false)
    {
        if (!g_Direction.m_CKanturu.IsMayaScene())
        {
            vec3_t Position;
            EnableAlphaTest();

            if (gMapManager.WorldActive == WD_7ATLANSE)
            {
                glColor4f(0.f, 0.f, 0.f, 0.2f);
            }
            else
            {
                glColor4f(0.f, 0.f, 0.f, 1.f);
            }
            VectorCopy(o->Position, Position);
            Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
            VectorCopy(Position, b->BodyOrigin);
            b->RenderBodyShadow();
            glColor4f(1.f, 1.f, 1.f, 1.f);
            DisableAlphaBlend();
        }
    }
}

void SpecialObjectDrawSpecialmaterialVariant2(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    vec3_t Light, p;
    float  Luminosity;
    Luminosity = (float)(rand() % 2 + 6) * 0.1f;
    Vector(Luminosity * 0.4f, Luminosity * 0.8f, Luminosity * 1.f, Light);
    Vector(0.f, 0.f, 0.f, p);
    if (o->Type == 23)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
    else if (o->Type == 19 || o->Type == 20)
    {
        VectorCopy(b->BodyLight, Light);
        Vector(1.f, 0.2f, 0.1f, b->BodyLight);
        b->StreamMesh = 2;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
        VectorCopy(Light, b->BodyLight);
        b->StreamMesh = -1;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
    else if (o->Type == 3 || o->Type == 4)
    {
        VectorCopy(b->BodyLight, Light);
        Vector(1.f, 0.2f, 0.1f, b->BodyLight);
        b->StreamMesh = 1;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
        VectorCopy(Light, b->BodyLight);
        b->StreamMesh = -1;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
}

bool TrySpecialObjectSpecialmaterial(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->RenderType == RENDER_DARK)
    {
        b->RenderBody(RENDER_TEXTURE | RENDER_DARK, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_CHANGE_UP_EFF)
    {
        if (o->SubType == 0 || o->SubType == 1)
        {
            Vector(0.1f, 0.4f, 0.6f, b->BodyLight);
        }
        else
        {
            Vector(0.1f, 0.2f, 0.9f, b->BodyLight);
        }
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_CHANGE_UP_NASA)
    {
        Vector(0.5f, 0.5f, 0.9f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_CHANGE_UP_CYLINDER)
    {
        Vector(0.4f, 0.5f, 1.f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_SUMMON)
    {
        //			Vector(0.4f,0.5f,1.f,b->BodyLight);
        //			b->RenderBody(RENDER_TEXTURE,o->Alpha,o->BlendMesh,o->BlendMeshLight,o->BlendMeshTexCoordU,o->BlendMeshTexCoordV);
        if (!M39Kanturu3rd::IsInKanturu3rd())
        {
            VectorCopy(o->Light, b->BodyLight)
                b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
        }
        return true;
    }

    if (o->Type == MODEL_DEASULER)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        Vector(0.3f, 0.4f, 1.0f, b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TrySpecialObjectFred(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_FRED)
    {
        SpecialObjectDrawFred(o, b, Translate, Select, ExtraMon);
        return true;
    }

    if (o->Type == MODEL_BANSHEE)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.35f;

        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);

        Vector(fLumi, fLumi, fLumi, b->BodyLight);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_ASSASSIN_EFFECT1);
        return true;
    }

    if (o->Type == MODEL_RAKLION_BOSS_CRACKEFFECT)
    {
        float fLumi = o->Alpha;
        Vector(o->Light[0] * fLumi, o->Light[1] * fLumi, o->Light[2] * fLumi, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_RAKLION_BOSS_MAGIC)
    {
        float fLumi = o->Alpha;
        Vector(o->Light[0] * fLumi, o->Light[1] * fLumi, o->Light[2] * fLumi, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_NIGHTWATER_01)
    {
        float fLumi = o->Alpha;
        Vector(o->Light[0] * fLumi, o->Light[1] * fLumi, o->Light[2] * fLumi, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_KNIGHT_PLANCRACK_A)
    {
        float fLumi = o->Alpha;
        Vector(o->Light[0] * fLumi, o->Light[1] * fLumi, o->Light[2] * fLumi, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      -(int)WorldTime % 2000 * 0.0001f);
        return true;
    }

    if (o->Type == MODEL_KNIGHT_PLANCRACK_B)
    {
        float fLumi = o->Alpha;
        Vector(o->Light[0] * fLumi, o->Light[1] * fLumi, o->Light[2] * fLumi, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      -(int)WorldTime % 2000 * 0.0001f);
        return true;
    }
    return false;
}

bool TrySpecialObjectAliceBuffskillEffect(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_ALICE_BUFFSKILL_EFFECT || o->Type == MODEL_ALICE_BUFFSKILL_EFFECT2)
    {
        if (o->SubType == 1)
        {
            b->RenderBody(RENDER_TEXTURE | RENDER_DARK, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        return true;
    }

    if (o->Type == MODEL_CURSEDTEMPLE_HOLYITEM)
    {
        vec3_t Light;
        float  fLuminosity = (float)sinf((WorldTime) * 0.0002f) * 0.002f;
        Vector(0.9f, 0.4f, 0.4f, Light);
        CreateSprite(BITMAP_LIGHT, o->Position, 3.f, Light, o, 0.0f, 0);  // flare01.jpg
        Vector(0.9f, 0.6f, 0.6f, Light);
        CreateSprite(BITMAP_POUNDING_BALL, o->Position, 0.9f + fLuminosity, Light, NULL, (WorldTime / 10.0f));
        CreateParticleFpsChecked(BITMAP_POUNDING_BALL, o->Position, o->Angle, Light, 2, 0.1f, o);

        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, 0);
        b->RenderMesh(0, RENDER_TEXTURE, 0.7f, 0, o->BlendMeshLight * 3.f, o->BlendMeshTexCoordU,
                      -WorldTime * 0.004f);
        return true;
    }

    if (o->Type == MODEL_CURSEDTEMPLE_PRODECTION_SKILL)
    {
        Vector(0.3f, 0.3f, 1.0f, b->BodyLight);
        VectorCopy(o->Angle, b->BodyAngle);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      -WorldTime * 0.0004f);
        return true;
    }

    if (o->Type == MODEL_CURSEDTEMPLE_RESTRAINT_SKILL)
    {
        float fLuminosity = (float)sinf((WorldTime) * 0.0002f) * 0.002f;
        b->RenderMesh(0, RENDER_TEXTURE, 0.7f, 0, 0.35f + fLuminosity, -WorldTime * 0.0004f, WorldTime * 0.0004f);
        return true;
    }

    if (gMapManager.IsCursedTemple() == true &&
             (o->Type == 32 || o->Type == 39 || o->Type == 41 || o->Type == 46 || o->Type == 62 || o->Type == 67 ||
              o->Type == 68 || o->Type == 64 || o->Type == 65 || o->Type == 66 || o->Type == 80))
    {
        SpecialObjectDrawSpecialmaterial(o, b, Translate, Select, ExtraMon);
        return true;
    }

    if (o->Type == MODEL_EFFECT_SKURA_ITEM)
    {
        b->RenderBody(RENDER_COLOR, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }
    return false;
}

bool TrySpecialObjectDevil(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_DEVIL)
    {
        Vector(0.4f, 0.6f, 1.f, b->BodyLight);
        b->StreamMesh = 0;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->StreamMesh = -1;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_PEGASUS)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_SKIN_SHELL)
    {
        if (o->SubType == 0)
        {
            VectorCopy(o->Light, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
        }
        else if (o->SubType == 1)
        {
            Vector(0.1f, 0.5f, 1.f, b->BodyLight);
            b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
        }
        return true;
    }

    if (o->Type == MODEL_STUN_STONE)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);

        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderBody(RENDER_CHROME, 0.5f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU * 5.f,
                      o->BlendMeshTexCoordV * 2.f, -1, BITMAP_CHROME);
        return true;
    }

    if (o->Type == MODEL_DARK_HORSE && o->SubType == 1)
    {
        if (gMapManager.WorldActive == WD_65DOPPLEGANGER1)
        {
            o->Alpha = 0.7f;
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        else
        {
            Vector(0.2f, 0.2f, 0.2f, b->BodyLight);
            b->RenderBody(RENDER_BRIGHT | RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }
    return false;
}

bool TrySpecialObjectDarkHorse(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (o->Type == MODEL_DARK_HORSE)
    {
        SpecialObjectDrawDarkHorse(o, b, Translate, Select, ExtraMon);
        return true;
    }

    if (o->Type == MODEL_FENRIR_BLACK || o->Type == MODEL_FENRIR_BLUE || o->Type == MODEL_FENRIR_RED ||
             o->Type == MODEL_FENRIR_GOLD)
    {
        SpecialObjectDrawFenrirBlack(o, b, Translate, Select, ExtraMon);
        return true;
    }

    if (o->Type >= MODEL_FACE && o->Type <= MODEL_FACE + 6)
    {
        Vector(4.8f, 4.8f, 4.8f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        return true;
    }

    if (o->Type == MODEL_DARKLORD_SKILL)
    {
        VectorCopy(o->Light, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        return true;
    }

    if (o->Type == MODEL_DARK_SPIRIT)
    {
        SpecialObjectDrawDarkSpirit(o, b, Translate, Select, ExtraMon);
        return true;
    }

    if (gMapManager.WorldActive == WD_0LORENCIA && o->Type == MODEL_WATERSPOUT)
    {
        b->BeginRender(o->Alpha);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight);
        b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, 3, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->EndRender();
        return true;
    }

    if (gMapManager.WorldActive == WD_4LOSTTOWER &&
             (o->Type == 23 || o->Type == 19 || o->Type == 20 || o->Type == 3 || o->Type == 4))
    {
        SpecialObjectDrawSpecialmaterialVariant2(o, b, Translate, Select, ExtraMon);
        return true;
    }

    if (gMapManager.WorldActive == WD_8TARKAN && (o->Type == 81))
    {
        b->BeginRender(o->Alpha);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME);
        b->EndRender();
        return true;
    }
    return false;
}

bool TrySpecialObjectSpecialmaterial6(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (gMapManager.InBloodCastle() == true && (o->Type == 28 || o->Type == 29))
    {
        b->BeginRender(o->Alpha);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->EndRender();

        EnableAlphaTest();

        vec3_t Position;

        glColor4f(0.f, 0.f, 0.f, 1.f);
        VectorCopy(o->Position, Position);
        Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
        VectorCopy(Position, b->BodyOrigin);
        o->HiddenMesh = 2;
        b->RenderBodyShadow(o->BlendMesh, o->HiddenMesh);
        o->HiddenMesh = -1;
        return true;
    }

    if (gMapManager.WorldActive == WD_3NORIA && o->Type == MODEL_WARP3)
    {
        b->BodyLight[0] = 0.8f;
        b->BodyLight[1] = 0.8f;
        b->BodyLight[2] = 0.8f;

        b->StreamMesh = 0;
        b->RenderMesh(0, RENDER_DARK, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->StreamMesh = -1;
        return true;
    }

    if (gMapManager.WorldActive == WD_55LOGINSCENE && o->Type == 90)
    {
        b->BodyLight[0] = 1.0f;
        b->BodyLight[1] = 1.0f;
        b->BodyLight[2] = 1.0f;

        o->Alpha          = 1.0f;
        o->BlendMeshLight = 1.0f;
        b->StreamMesh     = 0;
        b->RenderMesh(0, RENDER_DARK, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->StreamMesh = -1;
        return true;
    }
    return false;
}

bool DrawPrimaryObjectModel(OBJECT* o, BMD* b, bool Translate, int Select, int ExtraMon)
{
    if (TrySpecialObjectSpecialmaterial(o, b, Translate, Select, ExtraMon))
        return true;
    if (TrySpecialObjectFred(o, b, Translate, Select, ExtraMon))
        return true;
    if (TrySpecialObjectAliceBuffskillEffect(o, b, Translate, Select, ExtraMon))
        return true;
    if (TrySpecialObjectDevil(o, b, Translate, Select, ExtraMon))
        return true;
    if (TrySpecialObjectDarkHorse(o, b, Translate, Select, ExtraMon))
        return true;
    if (TrySpecialObjectSpecialmaterial6(o, b, Translate, Select, ExtraMon))
        return true;
    return false;
}

void DrawObjectAilmentAndModelOverlays(OBJECT* o, BMD* b)
{
    if (g_isCharacterBuff(o, eDeBuff_Freeze))
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, -2, 1.f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
    }
    else if (g_isCharacterBuff(o, eDeBuff_BlowOfDestruction))
    {
        Vector(0.3f, 0.5f, 1.f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, -2, 1.f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
    }

    if (o->Type == MODEL_HYDRA)
    {
        b->BeginRender(o->Alpha);
        float Light = sinf(WorldTime * 0.002f) * 0.3f + 0.5f;
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, 0, Light, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      b->IndexTexture[6]);
        float TexCoord = (float)((int)WorldTime % 100) * 0.01f;
        b->RenderMesh(3, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, 3, Light, o->BlendMeshTexCoordU, -TexCoord);
        b->EndRender();
    }
    if (o->Type == MODEL_NPC_ARCHANGEL_MESSENGER || o->Type == MODEL_NPC_ARCHANGEL)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight);
    }
    if (o->Type == MODEL_ARROW_DRILL)
    {
        vec3_t Position, p, Light;

        Vector(1.f, 0.6f, 0.4f, Light);
        Vector(0.f, 0.f, 0.f, p);
        b->TransformPosition(BoneTransform[1], p, Position);
        CreateSprite(BITMAP_SHINY + 1, Position, (float)(sinf(WorldTime * 0.002f) * 0.3f + 1.3f), Light, o,
                     (float)(rand() % 360));
        CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o, 90.f);
        CreateSprite(BITMAP_SHINY + 1, Position, (float)(sinf(WorldTime * 0.002f) * 0.3f + 1.3f), Light, o,
                     (float)(rand() % 360));
        CreateParticleFpsChecked(BITMAP_SPARK, Position, o->Angle, Light);
    }
    if (o->Type == MODEL_ARROW_TANKER_HIT || o->Type == MODEL_ARROW_TANKER)
    {
        b->BodyLight[0] = 1.0f;
        b->BodyLight[1] = 1.0f;
        b->BodyLight[2] = 1.0f;

        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, -2, 1.f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);

        vec3_t p1, p2;
        BMD*   b = &Models[o->Type];

        Vector(1.0f, 1.0f, 1.0f, o->Light);
        Vector(0.0f, 1.5f, 0.0f, p1);
        b->TransformPosition(BoneTransform[2], p1, p2);
        CreateParticleFpsChecked(BITMAP_FIRE + 1, o->Position, o->Angle, o->Light, 8, o->Scale - 0.4f, o);
        CreateParticleFpsChecked(BITMAP_FIRE + 1, o->Position, o->Angle, o->Light, 8, o->Scale - 0.4f, o);
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 38, o->Scale, o);
        Vector(1.0f, 0.4f, 0.0f, o->Light);
        CreateParticleFpsChecked(BITMAP_FIRE + 1, o->Position, o->Angle, o->Light, 9, o->Scale - 0.4f, o);

        for (int i = 0; i < 10; i++)
        {
            Vector(1.0f - (i * 0.1f), 0.4f - (i * 0.04f), 0.0f, o->Light);
            Vector(15.0f * i, 1.5f, 0.0f, p1);
            b->TransformPosition(BoneTransform[1], p1, p2);
            CreateSprite(BITMAP_SPARK + 1, p2, 3.0f + (i * 0.9f), o->Light, o);
        }
    }
}

}
