// Purpose: Equipment visual-level and rarity material recipes.
// Entry points: RenderPartObjectEffect.
// Collaborators: item effects and mesh materials.
// Invariant: base and rarity layers retain their source order.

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


extern float g_Luminosity;


namespace
{
enum class PartShadowStyle { Primary, Late };
enum class PartEffectDecision { Unmatched, ContinueMaterial, Complete };

void DrawEquipmentShadow(OBJECT* o, BMD* b, PartShadowStyle path)
{
    if (gMapManager.WorldActive == 7)
    {
        EnableAlphaTest();
        glColor4f(0.f, 0.f, 0.f, 0.2f);
    }
    else
    {
        DisableAlphaBlend();
        glColor3f(0.f, 0.f, 0.f);
    }
    bool bRenderShadow = true;

    if (gMapManager.InHellas())
    {
        bRenderShadow = false;
    }

    if (WD_10HEAVEN == gMapManager.WorldActive || o->m_bySkillCount == 3 || g_Direction.m_CKanturu.IsMayaScene())
    {
        bRenderShadow = false;
    }

    if (g_isCharacterBuff(o, eBuff_Cloaking))
    {
        bRenderShadow = false;
    }

    if (!bRenderShadow || !o->m_bRenderShadow)
        return;

    int hiddenMesh = o->HiddenMesh;
    if (path == PartShadowStyle::Primary)
    {
        if (o->Type == MODEL_DREADFEAR)
            hiddenMesh = 2;
        else if (o->Type == MODEL_GAYION)
            hiddenMesh = 0;
    }
    b->RenderBodyShadow(o->BlendMesh, hiddenMesh);
}

int ApplySpecialVisualLevel(int Type, int Level)
{
    switch (Type)
    {
        case MODEL_HORN_OF_DINORANT:
        case MODEL_TRANSFORMATION_RING:
        case MODEL_JEWEL_OF_BLESS:
        case MODEL_JEWEL_OF_SOUL:
        case MODEL_JEWEL_OF_LIFE:
        case MODEL_JEWEL_OF_GUARDIAN:
        case MODEL_PACKED_JEWEL_OF_LIFE:
        case MODEL_PACKED_JEWEL_OF_GUARDIAN:
        case MODEL_PACKED_JEWEL_OF_CHAOS:
        case MODEL_COMPILED_CELE:
        case MODEL_COMPILED_SOUL:
        case MODEL_JEWEL_OF_CHAOS:
        case MODEL_POTION + 12:
        case MODEL_JEWEL_OF_CREATION:
        case MODEL_PACKED_JEWEL_OF_CREATION:
        case MODEL_TEAR_OF_ELF:
        case MODEL_SOUL_SHARD_OF_WIZARD:
        case MODEL_EVENT + 9:
        case MODEL_EVENT + 15:
        case MODEL_EVENT:
        case MODEL_EVENT + 1:
            return 8;
        case MODEL_ELITE_TRANSFER_SKELETON_RING:
        case MODEL_JACK_OLANTERN_TRANSFORMATION_RING:
        case MODEL_CHRISTMAS_TRANSFORMATION_RING:
        case MODEL_CHRISTMAS_STAR:
        case MODEL_GAME_MASTER_TRANSFORMATION_RING:
#ifdef LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM
        case MODEL_HELPER + 134:
#endif
            return 13;
        case MODEL_ORB_OF_TWISTING_SLASH:
        case MODEL_ORB_OF_RAGEFUL_BLOW:
        case MODEL_ORB_OF_IMPALE:
        case MODEL_ORB_OF_FIRE_SLASH:
        case MODEL_ORB_OF_PENETRATION:
        case MODEL_ORB_OF_ICE_ARROW:
        case MODEL_ORB_OF_DEATH_STAB:
        case MODEL_CRYSTAL_OF_DESTRUCTION:
        case MODEL_CRYSTAL_OF_MULTI_SHOT:
        case MODEL_CRYSTAL_OF_RECOVERY:
        case MODEL_CRYSTAL_OF_FLAME_STRIKE:
        case MODEL_ORB_OF_GREATER_FORTITUDE:
        case MODEL_POTION + 20:
            return 9;
        case MODEL_DEVILS_EYE:
        case MODEL_DEVILS_KEY:
        case MODEL_DEVILS_INVITATION:
            return Level <= 6 ? Level / 2 : 13;
        case MODEL_EVENT + 6:
            return Level == 13 ? 13 : 9;
        case MODEL_EVENT + 10:
            return (Level - 8) * 2 + 1;
        case MODEL_EVENT + 11:
            return Level - 1;
        case MODEL_EVENT + 14:
            return Level + 7;
        case MODEL_BOLT:
        case MODEL_ARROWS:
            return Level >= 1 ? Level * 2 + 1 : 0;
        default: return Level;
    }
}

int ApplyUnlitVisualLevel(int Type, int Level)
{
    switch (Type)
    {
        case MODEL_CAPE_OF_LORD:
        case MODEL_CAPE_OF_FIGHTER:
        case MODEL_EVENT + 16:
        case MODEL_WING_OF_STORM:
        case MODEL_WING_OF_ETERNAL:
        case MODEL_WING_OF_ILLUSION:
        case MODEL_WING_OF_RUIN:
        case MODEL_CAPE_OF_EMPEROR:
        case MODEL_WING_OF_CURSE:
        case MODEL_WINGS_OF_DESPAIR:
        case MODEL_WING_OF_DIMENSION:
        case MODEL_WINGS_OF_SPIRITS:
        case MODEL_WINGS_OF_SOUL:
        case MODEL_WINGS_OF_DRAGON:
        case MODEL_WINGS_OF_DARKNESS:
        case MODEL_WING:
        case MODEL_WINGS_OF_HEAVEN:
        case MODEL_CAPE_OF_OVERRULE:
        case MODEL_WINGS_OF_SATAN:
        case MODEL_ORB_OF_SUMMONING:
        case MODEL_PACKED_GEMSTONE:
        case MODEL_PACKED_JEWEL_OF_HARMONY:
        case MODEL_PACKED_LOWER_REFINE_STONE:
        case MODEL_PACKED_HIGHER_REFINE_STONE:
        case MODEL_GEMSTONE:
        case MODEL_JEWEL_OF_HARMONY:
        case MODEL_LOWER_REFINE_STONE:
        case MODEL_HIGHER_REFINE_STONE:
        case MODEL_ILLUSION_SORCERER_COVENANT:
        case MODEL_POTION + 64:
        case MODEL_FLAME_OF_CONDOR:
        case MODEL_FEATHER_OF_CONDOR:
        case MODEL_EVENT + 4:
        case MODEL_EVENT + 7:
        case MODEL_EVENT + 8:
        case MODEL_EVENT + 5:
        case MODEL_EVENT + 12:
        case MODEL_EVENT + 13:
            return 0;
        default: return Level;
    }
}

void EmitPartBillOfBalrog(OBJECT* o, BMD* b)
{
    Vector(0.5f, 0.5f, 1.5f, b->BodyLight);
    b->StreamMesh = 0;
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
    b->StreamMesh = -1;
}

void EmitPartPotion27(OBJECT* o, BMD* b, int Level)
{
    Vector(1.f, 1.f, 1.f, b->BodyLight);
    b->StreamMesh = 0;
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    if (Level == 1)
    {
    }
    else if (Level == 2)
    {
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        Vector(0.75f, 0.65f, 0.5f, b->BodyLight);
        b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_CHROME);
    }
    else if (Level == 3)
    {
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        Vector(0.75f, 0.65f, 0.5f, b->BodyLight);
        b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_CHROME);
        b->RenderMesh(2, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_CHROME);
    }
    b->StreamMesh = -1;
}

void EmitPartFirecracker(OBJECT* o, BMD* b)
{
    b->StreamMesh     = 0;
    o->BlendMeshLight = 1.f;
    Vector(1.f, 1.f, 1.f, b->BodyLight);
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    Vector(1.f, 0.f, 0.f, b->BodyLight);
    b->LightEnable = true;
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->StreamMesh = -1;
}

void EmitPartGmGift(OBJECT* o, BMD* b)
{
    Vector(1.f, 1.f, 1.f, b->BodyLight);
    b->RenderBody(RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    b->LightEnable = true;
    Vector(0.1f, 0.6f, 0.4f, b->BodyLight);
    o->Alpha = 0.5f;
    b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
}

void EmitPartEvent14(OBJECT* o, BMD* b)
{
    Vector(0.3f, 0.8f, 1.f, b->BodyLight);
    b->RenderBody(RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    Vector(1.f, 0.8f, 0.3f, b->BodyLight);
    b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
}

void EmitPartScrollOfFireburst(OBJECT* o, BMD* b, float Alpha)
{
    b->BeginRender(o->Alpha);
    glColor3f(1.f, 1.f, 1.f);
    o->BlendMeshLight = 1.f;
    b->RenderMesh(0, RENDER_TEXTURE, Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  o->HiddenMesh);
    o->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.5f + 0.5f;
    b->RenderMesh(1, RENDER_BRIGHT | RENDER_TEXTURE, Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(2, RENDER_BRIGHT | RENDER_TEXTURE, Alpha, 2, 1 - o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->EndRender();
}

void EmitPartSpirit(OBJECT* o, BMD* b, int Level, float Alpha)
{
    b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    switch (Level)
    {
        case 0:
            b->RenderMesh(0, RENDER_BRIGHT | RENDER_TEXTURE, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            break;

        case 1:
            Vector(0.3f, 0.8f, 1.f, b->BodyLight);
            b->RenderMesh(0, RENDER_BRIGHT | RENDER_TEXTURE, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            break;
    }
}

void EmitPartFruits(OBJECT* o, BMD* b, int Level)
{
    switch (Level)
    {
        case 0:
            Vector(0.0f, 0.5f, 1.0f, b->BodyLight);
            break;
        case 1:
            Vector(1.0f, 0.2f, 0.0f, b->BodyLight);
            break;
        case 2:
            Vector(1.0f, 0.8f, 0.0f, b->BodyLight);
            break;
        case 3:
            Vector(0.6f, 0.8f, 0.4f, b->BodyLight);
            break;
    }
    b->RenderBody(RENDER_METAL, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME + 1);
    b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME + 1);
}

void EmitPartEvent11(OBJECT* o, BMD* b)
{
    Vector(0.9f, 0.9f, 0.9f, b->BodyLight);
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderBody(RENDER_CHROME | RENDER_BRIGHT, 0.5f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, -1, BITMAP_CHROME + 1);
}

void EmitPartEvent5(OBJECT* o, BMD* b)
{
    Vector(0.2f, 0.3f, 0.5f, b->BodyLight);
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    Vector(0.1f, 0.3f, 1.f, b->BodyLight);
    b->RenderBody(RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderBody(RENDER_METAL | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
}

void EmitPartEvent5Variant2(OBJECT* o, BMD* b)
{
    Vector(0.5f, 0.3f, 0.2f, b->BodyLight);
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    Vector(1.f, 0.3f, 0.1f, b->BodyLight);
    b->RenderBody(RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderBody(RENDER_METAL | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
}

void EmitPartBloodBone(OBJECT* o, BMD* b)
{
    Vector(.9f, .1f, .1f, b->BodyLight);
    o->BlendMeshTexCoordU      = sinf(gMapManager.WorldActive * 0.0001f);
    o->BlendMeshTexCoordV      = -WorldTime * 0.0005f;
    Models[o->Type].StreamMesh = 0;
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME);
    Models[o->Type].StreamMesh = -1;
    Vector(.9f, .9f, .9f, b->BodyLight);
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
}

void EmitPartInvisibilityCloak(OBJECT* o, BMD* b)
{
    Vector(0.8f, 0.8f, 0.8f, b->BodyLight);
    float sine = float(sinf(WorldTime * 0.002f) * 0.3f) + 0.7f;

    b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 0, sine, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  o->HiddenMesh);
}

void EmitPartEvent12(OBJECT* o, BMD* b)
{
    float  Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.35f + 0.65f;
    vec3_t p, Position, EffLight;
    Vector(0.f, 0.f, 15.f, p);

    float Scale = Luminosity * 0.8f + 2.f;
    Vector(Luminosity * 0.32f, Luminosity * 0.32f, Luminosity * 2.f, EffLight);

    b->TransformPosition(BoneTransform[0], p, Position);
    VectorAdd(Position, o->Position, Position);

    CreateSprite(BITMAP_SPARK + 1, Position, Scale, EffLight, o);
}

void EmitPartEvent6(OBJECT* o, BMD* b)
{
    Vector(0.4f, 0.6f, 1.0f, b->BodyLight);
    b->RenderBody(RENDER_COLOR, 1.0f, 0, 1.0f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderBody(RENDER_CHROME | RENDER_BRIGHT, 1.0f, 0, 1.0f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  o->HiddenMesh);
}

void EmitPartEvent13(OBJECT* o, BMD* b)
{
    float  Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.35f + 0.65f;
    vec3_t p, Position, EffLight;
    Vector(0.f, -5.f, -15.f, p);

    float Scale = Luminosity * 0.8f + 2.5f;
    Vector(Luminosity * 2.f, Luminosity * 0.32f, Luminosity * 0.32f, EffLight);

    b->StreamMesh         = 0;
    o->BlendMeshTexCoordV = (int)-WorldTime % 4000 * 0.00025f;

    b->TransformPosition(BoneTransform[0], p, Position);
    VectorAdd(Position, o->Position, Position);

    CreateSprite(BITMAP_SPARK + 1, Position, Scale, EffLight, o);
}

void EmitPartDevilsEye(OBJECT* o)
{
    float sine = (float)sinf(WorldTime * 0.002f) * 10.f + 15.65f;

    o->BlendMesh          = 1;
    o->BlendMeshLight     = sine;
    o->BlendMeshTexCoordV = (int)WorldTime % 2000 * 0.0005f;
    o->Alpha              = 2.0f;

    float Luminosity = sine;
    Vector(Luminosity / 5.0f, Luminosity / 5.0f, Luminosity / 5.0f, o->Light);
}

void EmitPartDevilsKey(OBJECT* o, BMD* b)
{
    float  Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.35f + 0.65f;
    vec3_t p, Position, EffLight;
    Vector(0.f, 0.f, 0.f, p);

    float Scale = Luminosity * 0.8f;
    Vector(Luminosity * 2, Luminosity * 0.32f, Luminosity * 0.32f, EffLight);

    b->TransformPosition(BoneTransform[1], p, Position);
    VectorAdd(Position, o->Position, Position);
    CreateSprite(BITMAP_SPARK + 1, Position, Scale, EffLight, o);

    b->TransformPosition(BoneTransform[2], p, Position);
    VectorAdd(Position, o->Position, Position);
    CreateSprite(BITMAP_SPARK + 1, Position, Scale, EffLight, o);
}

void EmitPartDevilsInvitation(OBJECT* o, BMD* b)
{
    float  Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.35f + 0.65f;
    vec3_t p, Position, EffLight;
    Vector(0.f, 0.f, 0.f, p);

    float Scale = Luminosity * 0.8f;
    Vector(Luminosity * 2, Luminosity * 0.32f, Luminosity * 0.32f, EffLight);

    b->TransformPosition(BoneTransform[9], p, Position);
    VectorAdd(Position, o->Position, Position);
    CreateSprite(BITMAP_SPARK + 1, Position, Scale, EffLight, o);

    b->TransformPosition(BoneTransform[10], p, Position);
    VectorAdd(Position, o->Position, Position);
    CreateSprite(BITMAP_SPARK + 1, Position, Scale, EffLight, o);
}

void EmitPartPotion21(OBJECT* o)
{
    float  Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.25f + 0.75f;
    vec3_t EffLight;

    Vector(Luminosity * 1.f, Luminosity * 0.5f, Luminosity * 0.f, EffLight);
    CreateSprite(BITMAP_SPARK + 1, o->Position, 2.5f, EffLight, o);
}

void EmitPartWingsOfDragon(OBJECT* o)
{
    o->BlendMeshLight = (float)(sinf(WorldTime * 0.001f) + 1.f) / 4.f;
}

void EmitPartWingsOfSoul(OBJECT* o)
{
    o->BlendMeshLight = (float)sinf(WorldTime * 0.001f) + 1.1f;
}

void EmitPartRedSpiritPants(OBJECT* o)
{
    o->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.4f + 0.6f;
}

void EmitPartStaffOfKundun(OBJECT* o)
{
    o->BlendMeshLight = sinf(WorldTime * 0.004f) * 0.3f + 0.7f;
}

void EmitPartDivineHelm(OBJECT* o)
{
    o->BlendMeshLight = 1.f;
}

void EmitPartSiegePotion(OBJECT* o, int Level)
{
    switch (Level)
    {
        case 0:
            o->HiddenMesh = 1;
            break;
        case 1:
            o->HiddenMesh = 0;
            break;
    }
}

void EmitPartHelper7(OBJECT* o, int Level)
{
    switch (Level)
    {
        case 0:
            o->HiddenMesh = 1;
            break;
        case 1:
            o->HiddenMesh = 0;
            break;
    }
}

void EmitPartLifeStoneItem(OBJECT* o)
{
    o->HiddenMesh = 1;
}

void EmitPartEvent18(OBJECT* o)
{
    o->BlendMesh = 1;
}

void EmitPartWingsOfDarkness(OBJECT* o, BMD* b)
{
    vec3_t posCenter, p, Position, Light;
    float  Scale = sinf(WorldTime * 0.004f) * 0.3f + 0.3f;

    Scale = (Scale * 10.f) + 20.f;

    Vector(0.6f, 0.3f, 0.8f, Light);

    Vector(0.f, 0.f, 0.f, p);

    for (int i = 0; i < 5; ++i)
    {
        b->TransformPosition(BoneTransform[22 - i], p, posCenter, true);
        b->TransformPosition(BoneTransform[30 - i], p, Position, true);
        if (rand_fps_check(1))
        {
            CreateJoint(BITMAP_JOINT_THUNDER, Position, posCenter, o->Angle, 14, o, Scale);
            CreateJoint(BITMAP_JOINT_SPIRIT, posCenter, Position, o->Angle, 4, o, Scale + 5);
        }

        CreateSprite(BITMAP_FLARE_BLUE, posCenter, Scale / 28.f, Light, o);
    }

    for (int i = 0; i < 5; ++i)
    {
        b->TransformPosition(BoneTransform[7 - i], p, posCenter, true);
        b->TransformPosition(BoneTransform[11 + i], p, Position, true);
        if (rand_fps_check(1))
        {
            CreateJoint(BITMAP_JOINT_THUNDER, Position, posCenter, o->Angle, 14, o, Scale);
            CreateJoint(BITMAP_JOINT_SPIRIT, posCenter, Position, o->Angle, 4, o, Scale + 5);
        }

        CreateSprite(BITMAP_FLARE_BLUE, posCenter, Scale / 28.f, Light, o);
    }
}

void EmitPartWingOfStorm(OBJECT* o, BMD* b)
{
    vec3_t vRelativePos, vPos, vLight;
    Vector(0.f, 0.f, 0.f, vRelativePos);
    Vector(0.f, 0.f, 0.f, vPos);
    Vector(0.f, 0.f, 0.f, vLight);

    float fLuminosity = absf(sinf(WorldTime * 0.0004f)) * 0.4f;
    Vector(0.5f + fLuminosity, 0.5f + fLuminosity, 0.5f + fLuminosity, vLight);
    int   iBone[] = {9,  20, 19, 10, 18, 28, 27, 36, 35, 38, 37,  53, 48,
                     62, 70, 72, 71, 78, 79, 80, 87, 90, 91, 106, 102};
    float fScale  = 0.f;

    for (int i = 0; i < 25; ++i)
    {
        b->TransformPosition(BoneTransform[iBone[i]], vRelativePos, vPos, true);
        fScale = 0.5f;  // (rand()%10) * 0.05f + 0.3f;
        CreateSprite(BITMAP_CLUD64, vPos, fScale, vLight, o, WorldTime * 0.01f, 1);
    }

    int iBoneThunder[] = {11, 21, 29, 63, 81, 89};
    if (rand_fps_check(2))
    {
        for (int i = 0; i < 6; ++i)
        {
            b->TransformPosition(BoneTransform[iBoneThunder[i]], vRelativePos, vPos, true);
            if (rand_fps_check(20))
            {
                Vector(0.6f, 0.6f, 0.9f, vLight);
                CreateEffect(MODEL_FENRIR_THUNDER, vPos, o->Angle, vLight, 1, o);
            }
        }
    }

    int iBoneLight[] = {64, 61, 69, 77, 86, 98, 97, 99, 104, 103, 105, 12, 8, 17, 26, 34, 52, 44, 51, 50, 49, 45};

    fScale = absf(sinf(WorldTime * 0.003f)) * 0.2f;

    for (int i = 0; i < 22; ++i)
    {
        b->TransformPosition(BoneTransform[iBoneLight[i]], vRelativePos, vPos, true);
        if (iBoneLight[i] == 12 || iBoneLight[i] == 64 || iBoneLight[i] == 98 || iBoneLight[i] == 52)
        {
            Vector(0.9f, 0.0f, 0.0f, vLight);
            CreateSprite(BITMAP_LIGHT, vPos, fScale + 1.4f, vLight, o);
        }
        else
        {
            Vector(0.8f, 0.5f, 0.2f, vLight);
            CreateSprite(BITMAP_LIGHT, vPos, fScale + 0.3f, vLight, o);
        }
    }
}

void EmitPartWingOfEternal(OBJECT* o, BMD* b)
{
    vec3_t p, Position, Light;
    Vector(0.f, 0.f, 0.f, p);
    float Scale      = absf(sinf(WorldTime * 0.003f)) * 0.2f;
    float Luminosity = absf(sinf(WorldTime * 0.003f)) * 0.3f;

    Vector(0.5f + Luminosity, 0.5f + Luminosity, 0.6f + Luminosity, Light);
    //int iRedFlarePos[] = { 25, 32, 53, 15, 9, 35 };
    int iRedFlarePos[] = {24, 31, 15, 8, 53, 35};
    for (int i = 0; i < 6; ++i)
    {
        b->TransformPosition(BoneTransform[iRedFlarePos[i]], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, Scale + 1.3f, Light, o);
    }

    Vector(0.1f, 0.1f, 0.9f, Light);
    //int iGreenFlarePos[] = { 23, 22, 24, 34, 5, 31, 14, 12, 27, 8, 6, 7, 16, 13, 56, 37, 58, 40, 39, 38 };
    int iGreenFlarePos[] = {22, 23, 25, 29, 30, 28, 32, 13, 16, 14, 12, 9, 7, 6, 57, 58, 40, 39};

    for (int i = 0; i < 18; ++i)
    {
        b->TransformPosition(BoneTransform[iGreenFlarePos[i]], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, Scale + 1.5f, Light, o);
    }
    int iGreenFlarePos2[] = {56, 38, 51, 45};

    for (int i = 0; i < 4; ++i)
    {
        b->TransformPosition(BoneTransform[iGreenFlarePos2[i]], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, Scale + 0.5f, Light, o);
    }
}

void EmitPartWingOfIllusion(OBJECT* o, BMD* b)
{
    vec3_t p, Position, Light;
    Vector(0.f, 0.f, 0.f, p);
    float Scale      = absf(sinf(WorldTime * 0.002f)) * 0.2f;
    float Luminosity = absf(sinf(WorldTime * 0.002f)) * 0.4f;

    Vector(0.5f + Luminosity, 0.0f + Luminosity, 0.0f + Luminosity, Light);
    int iRedFlarePos[] = {5, 6, 7, 8, 18, 19, 23, 24, 25, 27, 37, 38};
    for (int i = 0; i < 12; ++i)
    {
        b->TransformPosition(BoneTransform[iRedFlarePos[i]], p, Position, true);
        CreateSprite(BITMAP_FLARE, Position, Scale + 0.6f, Light, o);
    }

    Vector(0.0f + Luminosity, 0.5f + Luminosity, 0.0f + Luminosity, Light);
    int iGreenFlarePos[] = {4, 9, 13, 14, 26, 32, 31, 33};

    for (int i = 0; i < 8; ++i)
    {
        b->TransformPosition(BoneTransform[iGreenFlarePos[i]], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);
    }

    Vector(1.0f, 1.0f, 1.0f, Light);
    float fLumi = (sinf(WorldTime * 0.004f) + 1.0f) * 0.05f;
    Vector(0.8f + fLumi, 0.8f + fLumi, 0.3f + fLumi, Light);
    CreateSprite(BITMAP_LIGHT, Position, 0.4f, Light, o, 0.5f);
    if (rand_fps_check(2))
    {
        b->TransformPosition(BoneTransform[13], p, Position, true);
        CreateParticle(BITMAP_SHINY, Position, o->Angle, Light, 5, 0.5f);
        b->TransformPosition(BoneTransform[31], p, Position, true);
        CreateParticle(BITMAP_SHINY, Position, o->Angle, Light, 5, 0.5f);
    }
}

void EmitPartWingOfRuin(OBJECT* o, BMD* b)
{
    vec3_t p, Position, Light;
    Vector(0.f, 0.f, 0.f, p);
    float Scale      = absf(sinf(WorldTime * 0.003f)) * 0.2f;
    float Luminosity = absf(sinf(WorldTime * 0.003f)) * 0.3f;

    Vector(0.7f + Luminosity, 0.5f + Luminosity, 0.8f + Luminosity, Light);
    int iRedFlarePos[] = {6, 15, 24, 56, 47, 38};
    for (int i = 0; i < 6; ++i)
    {
        b->TransformPosition(BoneTransform[iRedFlarePos[i]], p, Position, true);
        CreateSprite(BITMAP_LIGHT, Position, Scale + 1.5f, Light, o);
    }

    Vector(0.6f, 0.4f, 0.7f, Light);
    int iSparkPos[]  = {7,  16, 25, 57, 48, 39, 11, 22, 31, 63, 54, 40, 10, 21, 30, 62, 53, 41, 9,
                        20, 29, 61, 52, 42, 8,  19, 28, 60, 51, 43, 18, 27, 59, 50, 17, 26, 58, 49};
    int iNumParticle = 1;

    for (int i = 0; i < 6; ++i)
    {
        b->TransformPosition(BoneTransform[iSparkPos[i]], p, Position, true);
        for (int j = 0; j < iNumParticle; ++j)
            if (rand_fps_check(1))
                CreateParticle(BITMAP_CHROME_ENERGY2, Position, o->Angle, Light, 0, 0.1f);
    }

    for (int i = 6; i < 18; ++i)
    {
        b->TransformPosition(BoneTransform[iSparkPos[i]], p, Position, true);
        for (int j = 0; j < iNumParticle; ++j)
            if (rand_fps_check(1))
                CreateParticle(BITMAP_CHROME_ENERGY2, Position, o->Angle, Light, 0, 0.3f);
    }

    for (int i = 18; i < 30; ++i)
    {
        b->TransformPosition(BoneTransform[iSparkPos[i]], p, Position, true);
        for (int j = 0; j < iNumParticle; ++j)
            if (rand_fps_check(1))
                CreateParticle(BITMAP_CHROME_ENERGY2, Position, o->Angle, Light, 0, 0.5f);
    }

    for (int i = 30; i < 38; ++i)
    {
        b->TransformPosition(BoneTransform[iSparkPos[i]], p, Position, true);
        for (int j = 0; j < iNumParticle; ++j)
            if (rand_fps_check(1))
                CreateParticle(BITMAP_CHROME_ENERGY2, Position, o->Angle, Light, 0, 0.7f);
    }
}

void EmitPartWingOfDimension(OBJECT* o, BMD* b)
{
    vec3_t p, Position, Light;
    Vector(0.f, 0.f, 0.f, p);
    float Scale      = absf(sinf(WorldTime * 0.002f)) * 0.2f;
    float Luminosity = absf(sinf(WorldTime * 0.002f)) * 0.4f;

    Vector((1.0f + Luminosity) / 2.f, (0.7f + Luminosity) / 2.f, (0.2f + Luminosity) / 2.f, Light);
    int iFlarePos0[] = {7, 30, 31, 43, 8, 20};

    int icnt;
    for (icnt = 0; icnt < 2; ++icnt)
    {
        b->TransformPosition(BoneTransform[iFlarePos0[icnt]], p, Position, true);
        CreateSprite(BITMAP_FLARE, Position, Scale + 2.0f, Light, o);
    }
    Vector((1.0f + Luminosity) / 4.f, (0.7f + Luminosity) / 4.f, (0.2f + Luminosity) / 4.f, Light);
    for (; icnt < 6; ++icnt)
    {
        b->TransformPosition(BoneTransform[iFlarePos0[icnt]], p, Position, true);
        CreateSprite(BITMAP_FLARE, Position, Scale + 0.5f, Light, o);
    }

    Vector((0.5f + Luminosity) / 2.f, (0.1f + Luminosity) / 2.f, (0.4f + Luminosity) / 2.f, Light);
    int iGreenFlarePos[] = {29, 38, 42, 19, 15, 6};

    for (int i = 0; i < 6; ++i)
    {
        b->TransformPosition(BoneTransform[iGreenFlarePos[i]], p, Position, true);
        CreateSprite(BITMAP_FLARE, Position, Scale + 2.0f, Light, o);
    }
}

PartEffectDecision EmitPartAlchemyAndScroll(OBJECT* o, BMD* b, int Type, int& Level, int ItemLevel, float Alpha,
    int RenderType, vec3_t Light)
{
    if (o->Type == MODEL_BILL_OF_BALROG)
    {
        EmitPartBillOfBalrog(o, b);
        return PartEffectDecision::ContinueMaterial;
    }
    if (o->Type == MODEL_POTION + 27)
    {
        EmitPartPotion27(o, b, Level);
        return PartEffectDecision::Complete;
    }
    if (o->Type == MODEL_FIRECRACKER)
    {
        EmitPartFirecracker(o, b);
        return PartEffectDecision::Complete;
    }
    if (o->Type == MODEL_GM_GIFT)
    {
        EmitPartGmGift(o, b);
        return PartEffectDecision::Complete;
    }
    if (o->Type == MODEL_EVENT + 14 && Level == 9)
    {
        EmitPartEvent14(o, b);
        return PartEffectDecision::Complete;
    }
    if ((o->Type >= MODEL_SCROLL_OF_FIREBURST && o->Type <= MODEL_SCROLL_OF_ELECTRIC_SPARK) ||
             o->Type == MODEL_SCROLL_OF_FIRE_SCREAM || (o->Type == MODEL_SCROLL_OF_CHAOTIC_DISEIER))
    {
        EmitPartScrollOfFireburst(o, b, Alpha);
        return PartEffectDecision::Complete;
    }
    if (o->Type == MODEL_SPIRIT)
    {
        EmitPartSpirit(o, b, Level, Alpha);
        return PartEffectDecision::Complete;
    }
    if (o->Type >= MODEL_POTION && o->Type <= MODEL_LARGE_MANA_POTION)
    {
        if (Level > 0)
            Level = 7;
        return PartEffectDecision::ContinueMaterial;
    }
    if ((o->Type >= MODEL_SEED_FIRE && o->Type <= MODEL_SEED_EARTH) ||
             (o->Type >= MODEL_SPHERE_MONO && o->Type <= MODEL_SPHERE_5) ||
             (o->Type >= MODEL_SEED_SPHERE_FIRE_1 && o->Type <= MODEL_SEED_SPHERE_EARTH_5))
    {
        Level = 0;
        return PartEffectDecision::ContinueMaterial;
    }
    if (o->Type == MODEL_FRUITS)
    {
        EmitPartFruits(o, b, Level);
        return PartEffectDecision::Complete;
    }
    if (o->Type == MODEL_EVENT + 11)
    {
        EmitPartEvent11(o, b);
        return PartEffectDecision::Complete;
    }
    if (Type == MODEL_EVENT + 5 && ItemLevel == 14)
    {
        EmitPartEvent5(o, b);
        return PartEffectDecision::Complete;
    }
    if (Type == MODEL_EVENT + 5 && ItemLevel == 15)
    {
        EmitPartEvent5Variant2(o, b);
        return PartEffectDecision::Complete;
    }
    return PartEffectDecision::Unmatched;
}

PartEffectDecision EmitPartFruitAndCastleEntry(OBJECT* o, BMD* b, int Type, int Level, int ItemLevel, float Alpha,
    int RenderType, vec3_t Light)
{
    if (o->Type == MODEL_BLOOD_BONE)
    {
        EmitPartBloodBone(o, b);
        return PartEffectDecision::Complete;
    }
    if (o->Type == MODEL_INVISIBILITY_CLOAK)
    {
        EmitPartInvisibilityCloak(o, b);
        return PartEffectDecision::Complete;
    }
    if (o->Type == MODEL_EVENT + 12)
    {
        EmitPartEvent12(o, b);
        return PartEffectDecision::ContinueMaterial;
    }
    if (o->Type == MODEL_EVENT + 6 && Level == 13)
    {
        EmitPartEvent6(o, b);
        return PartEffectDecision::Complete;
    }
    if (o->Type == MODEL_EVENT + 13)
    {
        EmitPartEvent13(o, b);
        return PartEffectDecision::ContinueMaterial;
    }
    if (o->Type == MODEL_DEVILS_EYE)
    {
        EmitPartDevilsEye(o);
        return PartEffectDecision::ContinueMaterial;
    }
    if (o->Type == MODEL_DEVILS_KEY)
    {
        EmitPartDevilsKey(o, b);
        return PartEffectDecision::ContinueMaterial;
    }
    if (o->Type == MODEL_DEVILS_INVITATION)
    {
        EmitPartDevilsInvitation(o, b);
        return PartEffectDecision::ContinueMaterial;
    }
    if (o->Type == MODEL_POTION + 21)
    {
        EmitPartPotion21(o);
        return PartEffectDecision::ContinueMaterial;
    }
    if (o->Type == MODEL_WINGS_OF_DRAGON)
    {
        EmitPartWingsOfDragon(o);
        return PartEffectDecision::ContinueMaterial;
    }
    if (o->Type == MODEL_WINGS_OF_SOUL)
    {
        EmitPartWingsOfSoul(o);
        return PartEffectDecision::ContinueMaterial;
    }
    if (Type == MODEL_RED_SPIRIT_PANTS || Type == MODEL_RED_SPIRIT_HELM)
    {
        EmitPartRedSpiritPants(o);
        return PartEffectDecision::ContinueMaterial;
    }
    if (o->Type == MODEL_STAFF_OF_KUNDUN)
    {
        EmitPartStaffOfKundun(o);
        return PartEffectDecision::ContinueMaterial;
    }
    if (Type == MODEL_DIVINE_HELM || Type == MODEL_DIVINE_GLOVES || Type == MODEL_DIVINE_BOOTS)
    {
        EmitPartDivineHelm(o);
        return PartEffectDecision::ContinueMaterial;
    }
    return PartEffectDecision::Unmatched;
}

PartEffectDecision EmitPartEventTokensAndPotions(OBJECT* o, BMD* b, int Type, int Level, int ItemLevel, float Alpha,
    int RenderType, vec3_t Light)
{
    if (Type == MODEL_SIEGE_POTION)
    {
        EmitPartSiegePotion(o, Level);
        return PartEffectDecision::ContinueMaterial;
    }
    if (Type == MODEL_HELPER + 7)
    {
        EmitPartHelper7(o, Level);
        return PartEffectDecision::ContinueMaterial;
    }
    if (Type == MODEL_LIFE_STONE_ITEM)
    {
        EmitPartLifeStoneItem(o);
        return PartEffectDecision::ContinueMaterial;
    }
    if (Type == MODEL_EVENT + 18)
    {
        EmitPartEvent18(o);
        return PartEffectDecision::ContinueMaterial;
    }
    if (o->Type == MODEL_WINGS_OF_DARKNESS)
    {
        EmitPartWingsOfDarkness(o, b);
        return PartEffectDecision::ContinueMaterial;
    }
    if (Type == MODEL_WING_OF_STORM)
    {
        EmitPartWingOfStorm(o, b);
        return PartEffectDecision::ContinueMaterial;
    }
    if (Type == MODEL_WING_OF_ETERNAL)
    {
        EmitPartWingOfEternal(o, b);
        return PartEffectDecision::ContinueMaterial;
    }
    if (Type == MODEL_WING_OF_ILLUSION)
    {
        EmitPartWingOfIllusion(o, b);
        return PartEffectDecision::ContinueMaterial;
    }
    if (Type == MODEL_WING_OF_RUIN)
    {
        EmitPartWingOfRuin(o, b);
        return PartEffectDecision::ContinueMaterial;
    }
    if (Type == MODEL_WING_OF_DIMENSION)
    {
        EmitPartWingOfDimension(o, b);
        return PartEffectDecision::ContinueMaterial;
    }
    return PartEffectDecision::Unmatched;
}

PartEffectDecision EmitSpecialPartEffects(OBJECT* o, BMD* b, int Type, int& Level, int ItemLevel, float Alpha,
    int RenderType, vec3_t Light)
{
    if (const auto decision = EmitPartAlchemyAndScroll(o, b, Type, Level, ItemLevel, Alpha, RenderType, Light);
        decision != PartEffectDecision::Unmatched) return decision;
    if (const auto decision = EmitPartFruitAndCastleEntry(o, b, Type, Level, ItemLevel, Alpha, RenderType, Light);
        decision != PartEffectDecision::Unmatched) return decision;
    if (const auto decision = EmitPartEventTokensAndPotions(o, b, Type, Level, ItemLevel, Alpha, RenderType, Light);
        decision != PartEffectDecision::Unmatched) return decision;
    return PartEffectDecision::Unmatched;
}

void DrawLowTierBase(OBJECT* o, BMD* b, int Type, float Alpha, int RenderType, vec3_t Light)
{
    if (o->Type == MODEL_POTION + 64)
    {
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
        RenderPartObjectBodyColor2(b, o, Type, 0.5f,
                                   RENDER_TEXTURE | RENDER_BRIGHT | (RenderType & RENDER_EXTRA), 0.5f);
        RenderPartObjectBodyColor2(b, o, Type, 1.f,
                                   RENDER_CHROME4 | RENDER_BRIGHT | (RenderType & RENDER_EXTRA), 1.f);
    }
    else if (o->Type == MODEL_ILLUSION_SORCERER_COVENANT)
    {
        VectorCopy(Light, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
        RenderPartObjectBodyColor2(b, o, Type, 1.5f,
                                   RENDER_CHROME2 | RENDER_BRIGHT | (RenderType & RENDER_EXTRA), 1.5f);
        RenderPartObjectBodyColor2(b, o, Type, 1.f,
                                   RENDER_CHROME4 | RENDER_BRIGHT | (RenderType & RENDER_EXTRA), 1.f);
    }
    else if (o->Type == MODEL_JEWEL_OF_HARMONY || o->Type == MODEL_MOONSTONE_PENDANT)
    {
        VectorCopy(Light, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);

        RenderPartObjectBodyColor2(b, o, Type, 1.5f,
                                   RENDER_CHROME2 | RENDER_BRIGHT | (RenderType & RENDER_EXTRA), 1.5f);
        RenderPartObjectBodyColor2(b, o, Type, 1.f,
                                   RENDER_CHROME4 | RENDER_BRIGHT | (RenderType & RENDER_EXTRA), 1.f);
    }
    else if (o->Type == MODEL_HELPER + 43 || o->Type == MODEL_HELPER + 93)
    {
        Vector(Light[0] * 0.9f, Light[1] * 0.9f, Light[2] * 0.9f, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
        RenderPartObjectBodyColor2(b, o, Type, 1.5f,
                                   RENDER_CHROME2 | RENDER_BRIGHT | (RenderType & RENDER_EXTRA), 1.5f);
        RenderPartObjectBodyColor2(b, o, Type, 1.f,
                                   RENDER_CHROME4 | RENDER_BRIGHT | (RenderType & RENDER_EXTRA), 1.f);
    }
    else if (o->Type == MODEL_HELPER + 44 || o->Type == MODEL_HELPER + 94 || o->Type == MODEL_HELPER + 116)
    {
        Vector(Light[0] * 0.9f, Light[1] * 0.9f, Light[2] * 0.9f, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
        RenderPartObjectBodyColor2(b, o, Type, 1.5f,
                                   RENDER_CHROME2 | RENDER_BRIGHT | (RenderType & RENDER_EXTRA), 1.5f);
        RenderPartObjectBodyColor2(b, o, Type, 1.f,
                                   RENDER_CHROME4 | RENDER_BRIGHT | (RenderType & RENDER_EXTRA), 1.f);
    }
    else if (o->Type == MODEL_HELPER + 45)
    {
        Vector(Light[0] * 0.9f, Light[1] * 0.9f, Light[2] * 0.9f, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
        RenderPartObjectBodyColor2(b, o, Type, 1.5f,
                                   RENDER_CHROME2 | RENDER_BRIGHT | (RenderType & RENDER_EXTRA), 1.5f);
        RenderPartObjectBodyColor2(b, o, Type, 1.f,
                                   RENDER_CHROME4 | RENDER_BRIGHT | (RenderType & RENDER_EXTRA), 1.f);
    }
    else
    {
        VectorCopy(Light, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
    }
}

struct RenderPassSpec
{
    int   renderTypeFlags;
    float alphaScale;
    float bright;
    bool  useColor2;
};

struct ItemPassPipeline
{
    float                         bodyLightScale;
    size_t                        passCount;
    std::array<RenderPassSpec, 3> extraPasses;
};

static constexpr ItemPassPipeline TIER_BASE = {1.0f, 0, {}};

static constexpr ItemPassPipeline TIER_CHROME_1 = {
    0.8f, 1, {{{RENDER_CHROME | RENDER_BRIGHT, 1.0f, 1.0f, false}}}};

static constexpr ItemPassPipeline TIER_CHROME_METAL = {
    0.9f,
    2,
    {{{RENDER_CHROME | RENDER_BRIGHT, 1.0f, 1.0f, false},
      {RENDER_METAL | RENDER_BRIGHT, 1.0f, 1.0f, false}}}};

static constexpr ItemPassPipeline TIER_FULL_SPECULAR_V1 = {
    0.9f,
    3,
    {{{RENDER_CHROME2 | RENDER_BRIGHT, 1.0f, 1.0f, true},
      {RENDER_METAL | RENDER_BRIGHT, 1.0f, 1.0f, false},
      {RENDER_CHROME | RENDER_BRIGHT, 1.0f, 1.0f, false}}}};

static constexpr ItemPassPipeline TIER_FULL_SPECULAR_V2 = {
    0.9f,
    3,
    {{{RENDER_CHROME4 | RENDER_BRIGHT, 1.0f, 1.0f, true},
      {RENDER_METAL | RENDER_BRIGHT, 1.0f, 1.0f, false},
      {RENDER_CHROME | RENDER_BRIGHT, 1.0f, 1.0f, false}}}};

const ItemPassPipeline* GetPartSpecularPipeline(int lvl, int optionLvl, const OBJECT* obj)
{

    if (obj && obj->Distance > 1200.0f)
        return &TIER_BASE;

    if (optionLvl < 1 || lvl < 7)
        return &TIER_BASE;

    int nativeLvl = 0;
    if (lvl < 9)
        nativeLvl = 1;
    else if (lvl < 11)
        nativeLvl = 2;
    else if (lvl < 13)
        nativeLvl = 3;
    else
        nativeLvl = 4;

    int allowedLvl = optionLvl;
    int targetLvl  = (nativeLvl < allowedLvl) ? nativeLvl : allowedLvl;

    if (targetLvl == 1)
        return &TIER_CHROME_1;
    if (targetLvl == 2)
        return &TIER_CHROME_METAL;
    if (targetLvl == 3)
        return &TIER_FULL_SPECULAR_V1;
    if (targetLvl >= 4)
        return &TIER_FULL_SPECULAR_V2;

    return &TIER_BASE;
}

bool TryDrawPartSpecularShader(OBJECT* o, BMD* b, int Type, float Alpha, int RenderType, vec3_t Light,
    const ItemPassPipeline* pipeline)
{
    if (CItemSpecularShader::Instance().IsSupported() && b->NumMeshs > 0)
    {
        EShaderVariant variant = SHADER_VARIANT_CHROME_1;
        if (pipeline == &TIER_FULL_SPECULAR_V2)
            variant = SHADER_VARIANT_FULL_SPECULAR_V2;
        else if (pipeline == &TIER_FULL_SPECULAR_V1)
            variant = SHADER_VARIANT_FULL_SPECULAR_V1;
        else if (pipeline == &TIER_CHROME_METAL)
            variant = SHADER_VARIANT_CHROME_METAL;

        GLuint baseTex = Bitmaps[b->IndexTexture[0]].TextureNumber;
        GLuint animChromeTex =
            (variant == SHADER_VARIANT_FULL_SPECULAR_V1 || variant == SHADER_VARIANT_FULL_SPECULAR_V2)
                ? Bitmaps[BITMAP_CHROME2].TextureNumber
                : 0;
        GLuint metalTex =
            (variant == SHADER_VARIANT_CHROME_METAL || variant == SHADER_VARIANT_FULL_SPECULAR_V1 ||
             variant == SHADER_VARIANT_FULL_SPECULAR_V2)
                ? Bitmaps[BITMAP_SHINY].TextureNumber
                : 0;
        GLuint chrome1Tex = Bitmaps[BITMAP_CHROME].TextureNumber;

        Vector(Light[0] * pipeline->bodyLightScale, Light[1] * pipeline->bodyLightScale,
               Light[2] * pipeline->bodyLightScale, b->BodyLight);

        int prepassFlags = RENDER_CHROME;
        if (variant == SHADER_VARIANT_FULL_SPECULAR_V1)
            prepassFlags = RENDER_CHROME2;
        else if (variant == SHADER_VARIANT_FULL_SPECULAR_V2)
            prepassFlags = RENDER_CHROME4;
        CItemSpecularShader::Instance().SetChromePrepassFlags(prepassFlags);

        // Compute the per-item specular tint: dry-run PartObjectColor with
        // Alpha=1, Bright=1 to get the item's characteristic fixed color (e.g.
        // (0.35, 0.35, 0.6) for blue armor). This matches what the legacy
        // metal/chrome additive passes used via RenderPartObjectBodyColor.
        vec3_t specularTint = {1.f, 1.f, 1.f};
        PartObjectColor(Type, 1.0f, 1.0f, specularTint, false);

        const bool bUsedShader = CItemSpecularShader::Instance().Begin(variant, baseTex, animChromeTex, metalTex,
                                                            chrome1Tex, b->BodyLight, specularTint);

        if (bUsedShader)
        {
            RenderPartObjectBody(b, o, Type, Alpha, RenderType);
            CItemSpecularShader::Instance().End();
        }
        CItemSpecularShader::Instance().SetChromePrepassFlags(0);
        return bUsedShader;
    }
    return false;
}

void DrawLayeredPartSpecular(OBJECT* o, BMD* b, int Type, float Alpha, int RenderType, int Level, vec3_t Light)
{
    const ItemPassPipeline* pipeline = GetPartSpecularPipeline(Level, g_pOption->GetRenderLevel(), o);

    if (pipeline->passCount > 0)
    {
        bool bUsedShader = false;
        bUsedShader = TryDrawPartSpecularShader(o, b, Type, Alpha, RenderType, Light, pipeline);
        if (!bUsedShader)
        {
            Vector(Light[0] * pipeline->bodyLightScale, Light[1] * pipeline->bodyLightScale,
                   Light[2] * pipeline->bodyLightScale, b->BodyLight);
            RenderPartObjectBody(b, o, Type, Alpha, RenderType);

            for (size_t i = 0; i < pipeline->passCount; ++i)
            {
                const auto& pass      = pipeline->extraPasses[i];
                int         passFlags = pass.renderTypeFlags | (RenderType & RENDER_EXTRA);
                if (pass.useColor2)
                    RenderPartObjectBodyColor2(b, o, Type, pass.alphaScale, passFlags, pass.bright);
                else
                    RenderPartObjectBodyColor(b, o, Type, Alpha * pass.alphaScale, passFlags, pass.bright);
            }
        }
    }
    else
    {
        VectorCopy(Light, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
    }
}

void DrawPartMaterialForLevel(OBJECT* o, BMD* b, int Type, float& Alpha, int Level, int RenderType, vec3_t Light)
{
    float Luminosity = 1.f;

    if (g_isCharacterBuff(o, eBuff_Cloaking))
    {
        Alpha = 0.5f;
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME5, Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU * 8.f, o->BlendMeshTexCoordV * 2.f, -1, BITMAP_CHROME2);
    }
    else if (g_isCharacterBuff(o, eDeBuff_Poison) && g_isCharacterBuff(o, eDeBuff_Freeze))
    {
        Vector(Luminosity * 0.3f, Luminosity * 1.f, Luminosity * 1.f, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
    }
    else if (g_isCharacterBuff(o, eDeBuff_BlowOfDestruction))
    {
        Vector(Luminosity * 0.3f, Luminosity * 1.f, Luminosity * 1.f, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
    }
    else if (g_isCharacterBuff(o, eDeBuff_Poison))
    {
        Vector(Luminosity * 0.3f, Luminosity * 1.f, Luminosity * 0.5f, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
    }
    else if (g_isCharacterBuff(o, eDeBuff_Stun))
    {
        DeleteEffect(BITMAP_SKULL, o, 5);
        CreateEffect(BITMAP_SKULL, o->Position, o->Angle, Light, 5, o);
        Vector(Luminosity * 0.f, Luminosity * 0.f, Luminosity * 1.0f, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
    }
    else if (g_isCharacterBuff(o, eDeBuff_Freeze))
    {
        Vector(Luminosity * 0.3f, Luminosity * 0.5f, Luminosity * 1.f, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
    }
    else if (g_isCharacterBuff(o, eDeBuff_BlowOfDestruction))
    {
        Vector(Luminosity * 0.3f, Luminosity * 0.5f, Luminosity * 1.f, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
    }
    else if (g_isCharacterBuff(o, eDeBuff_Harden))
    {
        Vector(Luminosity * 0.3f, Luminosity * 0.5f, Luminosity * 1.f, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
    }
    else if (Level < 3 || o->Type == MODEL_ZEN)
    {
        DrawLowTierBase(o, b, Type, Alpha, RenderType, Light);
    }
    else if (Level < 5)
    {
        vec3_t l;
        Vector(g_Luminosity, g_Luminosity * 0.6f, g_Luminosity * 0.6f, l);
        VectorMul(l, Light, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
    }
    else if (Level < 7)
    {
        vec3_t l;
        Vector(g_Luminosity * 0.5f, g_Luminosity * 0.7f, g_Luminosity, l);
        VectorMul(l, Light, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
    }
    else if (g_pOption->GetRenderLevel())
    {
        DrawLayeredPartSpecular(o, b, Type, Alpha, RenderType, Level, Light);
    }
    else
    {
        VectorCopy(Light, b->BodyLight);
        RenderPartObjectBody(b, o, Type, Alpha, RenderType);
    }
}

void DrawExcellentPartGeometry(OBJECT* o, BMD* b, int Type, float Alpha)
{
    if (b->HideSkin && MODEL_MISTERY_HELM <= o->Type && MODEL_LILIUM_HELM >= o->Type)
    {
        int anMesh[6] = {2, 1, 0, 2, 1, 2};
        b->RenderMesh(anMesh[o->Type - (MODEL_MISTERY_HELM)], RENDER_TEXTURE | RENDER_BRIGHT, Alpha,
                      o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }

    else if (Type == MODEL_SACRED_HELM || Type == MODEL_STORM_HARD_HELM)
    {
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }
    else if (Type == MODEL_PIERCING_HELM)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }
    else if (Type == MODEL_SACRED_ARMOR)
    {
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }
    else if (Type == MODEL_STORM_HARD_ARMOR)
    {
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }
    else if (Type == MODEL_PIERCING_ARMOR)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }
    else if (Type == MODEL_PHOENIX_SOUL_HELMET)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }
    else if (Type == MODEL_PHOENIX_SOUL_ARMOR)
    {
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }
    else if (Type == MODEL_ARMORINVEN_74)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }
    else if (Type == MODEL_PHOENIX_SOUL_BOOTS)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }
    else
    {
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
    }
}

void DrawEquipmentRarity(OBJECT* o, BMD* b, int Type, float Alpha, int ExcellentFlags, int ancientDiscriminator)
{
    float Luminosity = 1.f;
    if (g_isCharacterBuff(o, eDeBuff_Harden) || g_isCharacterBuff(o, eBuff_Cloaking) ||
        g_isCharacterBuff(o, eDeBuff_CursedTempleRestraint))
        return;

    if ((ExcellentFlags & 63) > 0 && (o->Type < MODEL_WING || o->Type > MODEL_WINGS_OF_DARKNESS) &&
        o->Type != MODEL_CAPE_OF_LORD && (o->Type < MODEL_WING_OF_STORM || o->Type > MODEL_WING_OF_DIMENSION) &&
        (o->Type < MODEL_WING + 130 || MODEL_WING + 134 < o->Type) &&
        !(o->Type >= MODEL_CAPE_OF_FIGHTER && o->Type <= MODEL_CAPE_OF_OVERRULE) &&
        (o->Type != MODEL_WING + 135))
    {
        Luminosity = sinf(WorldTime * 0.002f) * 0.5f + 0.5f;
        Vector(Luminosity, Luminosity * 0.3f, 1.f - Luminosity, b->BodyLight);
        Alpha = 1.f;
        DrawExcellentPartGeometry(o, b, Type, Alpha);
    }
    else if (ancientDiscriminator > 0)
    {
        Alpha = sinf(WorldTime * 0.001f) * 0.5f + 0.4f;
        if (Alpha <= 0.01f)
        {
            b->renderCount = rand() % 100;
        }
        RenderPartObjectBodyColor2(b, o, Type, Alpha, RENDER_CHROME3 | RENDER_BRIGHT, 1.f);
    }
}
} // namespace

void RenderPartObjectEffect(OBJECT* o, int Type, vec3_t Light, float Alpha, int ItemLevel, int ExcellentFlags,
                            int ancientDiscriminator, int Select, int RenderType)
{
    int Level = (RenderType & RENDER_WAVE) ? 0 : ItemLevel;
    BMD* b = &Models[Type];
    if (o->EnableShadow)
    {
        DrawEquipmentShadow(o, b, PartShadowStyle::Primary);
        return;
    }

    Level = ApplySpecialVisualLevel(Type, Level);
    Level = ApplyUnlitVisualLevel(Type, Level);
    if (g_pOption->GetRenderLevel() < 4)
        Level = std::min<int>(Level, g_pOption->GetRenderLevel() * 2 + 5);

    if (EmitSpecialPartEffects(o, b, Type, Level, ItemLevel, Alpha, RenderType, Light) ==
        PartEffectDecision::Complete)
        return;

    if (o->EnableShadow)
    {
#ifndef CAMERA_TEST
        DrawEquipmentShadow(o, b, PartShadowStyle::Late);
#endif
        return;
    }

    DrawPartMaterialForLevel(o, b, Type, Alpha, Level, RenderType, Light);
    if (g_pOption->GetRenderLevel() != 0)
        DrawEquipmentRarity(o, b, Type, Alpha, ExcellentFlags, ancientDiscriminator);
}
