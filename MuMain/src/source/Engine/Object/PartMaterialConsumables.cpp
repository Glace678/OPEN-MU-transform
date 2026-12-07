// Purpose: Castle quest items, crafting materials and consumables.
// Entry points: DrawConsumablesFamily.
// Collaborators: part-material dispatch and BMD draw submission.
// Invariant: specialized layer order is preserved.

#include "Engine/Object/PartMaterialClient.h"
#include "Engine/Object/PartMaterialClock.h"
#include "Engine/Object/PartMaterialPasses.h"

namespace PartMaterial
{
bool TryDrawCastleQuestItems(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    auto drawBlendMesh = o->BlendMesh;
    auto meshLight = o->BlendMeshLight;
    if (Type == MODEL_FLAMBERGE)
    {
        //b->RenderBody( RenderType, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, 5 );

        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        drawBlendMesh = 1;
        Vector(1.f, 0.f, 0.2f, b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(4, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        float fV;
        fV = (((int)(WorldTime * 0.05) % 16) / 4) * 0.25f;
        b->RenderMesh(5, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 5, meshLight, o->BlendMeshTexCoordU, fV);
        return true;
    }

    if (Type == MODEL_SWORD_BREAKER)
    {
        b->RenderBody(RenderType, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_IMPERIAL_SWORD)
    {
        b->RenderBody(RenderType, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        drawBlendMesh      = 1;
        meshLight = sinf(WorldTime * 0.001f) * 0.6f + 0.4f;
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_FROST_MACE)
    {
        b->RenderBody(RenderType, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      1);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_DEADLY_STAFF)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        drawBlendMesh      = 1;
        meshLight = 1.f;
        Vector(1.f, 0.5f, 0.5f, b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawCondorUpgradeItems(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    auto drawBlendMesh = o->BlendMesh;
    auto meshLight = o->BlendMeshLight;
    if (Type == MODEL_IMPERIAL_STAFF)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        drawBlendMesh      = 0;
        meshLight = fabs(sinf(WorldTime * 0.001f)) + 0.1f;
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_SOCKETSTAFF);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_SOCKETSTAFF);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_SOCKETSTAFF);
        return true;
    }

    if (Type == MODEL_STAFF + 32)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_CRIMSONGLORY)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_SALAMANDER_SHIELD)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, 1);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_FROST_BARRIER)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        drawBlendMesh      = 2;
        meshLight = absf((sinf(WorldTime * 0.001f)));
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, drawBlendMesh, meshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawGuardianShiled(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_GUARDIAN_SHILED)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_CROSS_SHIELD)
    {
        glColor3f(1.f, 1.f, 1.f);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->StreamMesh = 1;
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, -(int)WorldTime % 2000 * 0.0005f);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type >= MODEL_POTION + 55 && Type <= MODEL_POTION + 57)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME2, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_OLD_SCROLL)
    {
        float sine = float(sinf(WorldTime * 0.002f) * 0.3f) + 0.7f;
        b->RenderBody(RenderType, 0.7f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      1);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 4, sine, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, 0);
        return true;
    }

    if (o->Type == MODEL_ILLUSION_SORCERER_COVENANT)
    {
        float sine = float(sinf(WorldTime * 0.00004f) * 0.15f) + 0.5f;
        b->RenderBody(RenderType, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      0);
        // The third argument is the blend-mesh index (int). This was `0.5f`,
        // which truncates to mesh 0 -- the same mesh MODEL_SCROLL_OF_BLOOD
        // uses for the same call shape. The literal was copied from the `+ 0.5f`
        // on the sine line above; spelling the truncation out keeps the
        // behaviour identical and stops the float->int narrowing there.
        b->RenderBody(RenderType, 1.f, 0, sine, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, 1);
        return true;
    }

    if (o->Type == MODEL_SCROLL_OF_BLOOD)
    {
        float sine = float(sinf(WorldTime * 0.002f) * 0.3f) + 0.7f;
        b->RenderBody(RenderType, 0.7f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      0);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 0, sine, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, 1);
        return true;
    }
    return false;
}

bool TryDrawPotion64(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_POTION + 64)
    {
        float fLumi = (sinf(WorldTime * 0.001f) + 1.5f) * 0.25f;

        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight * 1.5f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight / 4.0f, WorldTime * 0.005f,
                      -WorldTime * 0.005f, 0);

        vec3_t Light;
        vec3_t vRelativePos, vWorldPos;
        Vector(0.f, 0.f, 0.f, vRelativePos);
        Vector(1.f, 0.f, 0.0f, Light);

        b->TransformPosition(BoneTransform[1], vRelativePos, vWorldPos, true);
        CreateSprite(BITMAP_LIGHT, vWorldPos, 3.f, Light, o, 0.f);
        return true;
    }

    if (o->Type == MODEL_FLAME_OF_CONDOR)
    {
        b->RenderBody(RENDER_TEXTURE, 0.9, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_FEATHER_OF_CONDOR)
    {
        b->RenderBody(RENDER_TEXTURE, 0.9, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_FLAME_OF_DEATH_BEAM_KNIGHT)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.5f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_ITEM_EFFECT_DBSTONE_R);
        return true;
    }

    if (o->Type == MODEL_HORN_OF_HELL_MAINE)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.5f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_ITEM_EFFECT_HELLHORN_R);
        return true;
    }

    if (o->Type == MODEL_FEATHER_OF_DARK_PHOENIX)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.5f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_ITEM_EFFECT_PFEATHER_R);
        return true;
    }
    return false;
}

bool TryDrawEyeOfAbyssal(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (o->Type == MODEL_EYE_OF_ABYSSAL)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.5f) * 0.4f;
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, 1, fLumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_ITEM_EFFECT_DEYE_R);
        b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, 0.2f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type >= MODEL_HELPER + 46 && Type <= MODEL_HELPER + 48)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.3f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_FREETICKET_R);
        return true;
    }

    if (Type == MODEL_POTION + 54)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, 1);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_CHAOSCARD_R);
        return true;
    }

    if (Type == MODEL_POTION + 58)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM1_R);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_POTION + 59)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM2_R);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_POTION + 60)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM3_R);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawPotion61(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_POTION + 61)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM4_R);
        return true;
    }

    if (Type == MODEL_POTION + 62)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM5_R);
        return true;
    }

    if (o->Type == MODEL_POTION + 53)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.5f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_LUCKY_CHARM_EFFECT53);
        return true;
    }

    if (o->Type == MODEL_HELPER + 43 || o->Type == MODEL_HELPER + 93)
    {
        float fLumi = (sinf(WorldTime * 0.001f) + 1.5f) * 0.25f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_LUCKY_SEAL_EFFECT43);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_HELPER + 44 || o->Type == MODEL_HELPER + 94 || o->Type == MODEL_HELPER + 116)
    {
        float fLumi = (sinf(WorldTime * 0.001f) + 1.5f) * 0.25f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_LUCKY_SEAL_EFFECT44);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_HELPER + 45)
    {
        float fLumi = (sinf(WorldTime * 0.001f) + 1.5f) * 0.25f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_LUCKY_SEAL_EFFECT45);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawPotion70(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (o->Type >= MODEL_POTION + 70 && o->Type <= MODEL_POTION + 71)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_CHROME4, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type >= MODEL_POTION + 72 && o->Type <= MODEL_POTION + 77)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_HELPER + 59)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type >= MODEL_HELPER + 54 && o->Type <= MODEL_HELPER + 58)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type >= MODEL_POTION + 78 && o->Type <= MODEL_POTION + 82)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_HELPER + 60)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_HELPER + 61)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.3f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_FREETICKET_R);
        return true;
    }

    if (o->Type == MODEL_POTION + 83)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM5_R);
        return true;
    }
    return false;
}

bool TryDrawPotion145(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (o->Type == MODEL_POTION + 145)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM7);
        return true;
    }

    if (o->Type == MODEL_POTION + 146)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM8);
        return true;
    }

    if (o->Type == MODEL_POTION + 147)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM9);
        return true;
    }

    if (o->Type == MODEL_POTION + 148)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM10);
        return true;
    }

    if (o->Type == MODEL_POTION + 149)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM11);
        return true;
    }

    if (o->Type == MODEL_POTION + 150)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM12);
        return true;
    }

    if (Type == MODEL_HELPER + 125)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.3f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_DOPPLEGANGGER_FREETICKET);
        return true;
    }
    return false;
}

bool TryDrawHelper126(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_HELPER + 126)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.3f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_BARCA_FREETICKET);
        return true;
    }

    if (Type == MODEL_HELPER + 127)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.3f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_BARCA7TH_FREETICKET);
        return true;
    }

    if (Type == MODEL_POTION + 91)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, 1);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_CHARACTERCARD_R);
        return true;
    }

    if (Type == MODEL_POTION + 92)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, 1);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_NEWCHAOSCARD_GOLD_R);
        return true;
    }

    if (Type == MODEL_POTION + 93)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, 1);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_NEWCHAOSCARD_RARE_R);
        return true;
    }

    if (Type == MODEL_POTION + 95)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, 1);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_NEWCHAOSCARD_MINI_R);
        return true;
    }
    return false;
}

bool TryDrawPotion94(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_POTION + 94)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_CHERRY_BLOSSOM_PLAYBOX)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_CHERRY_BLOSSOM_WINE)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_CHERRY_BLOSSOM_RICE_CAKE)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_CHERRY_BLOSSOM_FLOWER_PETAL)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_POTION + 88)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_POTION + 89)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_GOLDEN_CHERRY_BLOSSOM_BRANCH)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type >= MODEL_HELPER + 62 && Type <= MODEL_HELPER + 63)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type >= MODEL_POTION + 97 && Type <= MODEL_POTION + 98)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }
    return false;
}

bool TryDrawPotion96(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    auto drawHiddenMesh = o->HiddenMesh;
    auto drawBlendMesh = o->BlendMesh;
    auto meshLight = o->BlendMeshLight;
    auto texU = o->BlendMeshTexCoordU;
    if (Type == MODEL_POTION + 96)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.5f) * 0.5f;

        b->RenderBody(RENDER_TEXTURE, o->Alpha, drawBlendMesh, meshLight, texU,
                      o->BlendMeshTexCoordV, drawHiddenMesh);
        return true;
    }

    if (Type == MODEL_DEMON)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, drawBlendMesh, meshLight, texU,
                      o->BlendMeshTexCoordV, drawHiddenMesh);
        return true;
    }

    if (Type == MODEL_SPIRIT_OF_GUARDIAN)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, drawBlendMesh, meshLight, texU,
                      o->BlendMeshTexCoordV, drawHiddenMesh);
        return true;
    }

    if (Type == MODEL_GREAT_SCEPTER && !(RenderType & RENDER_DOPPELGANGER))
    {
        float Luminosity = WorldTime * 0.0005f;

        drawHiddenMesh     = 2;
        drawBlendMesh      = 2;
        meshLight = 1.f;
        b->BeginRender(1.f);
        b->RenderBody(RENDER_TEXTURE, Alpha, drawBlendMesh, meshLight, texU,
                      o->BlendMeshTexCoordV, drawHiddenMesh);
        b->RenderMesh(2, RENDER_TEXTURE, Alpha, drawBlendMesh, meshLight, Luminosity, Luminosity);
        b->EndRender();
        return true;
    }

    if (Type == MODEL_LORD_SCEPTER)
    {
        meshLight     = 1.f;
        texU = WorldTime * 0.0008f;
        b->RenderBody(RENDER_TEXTURE, Alpha, drawBlendMesh, meshLight, texU,
                      o->BlendMeshTexCoordV, drawHiddenMesh);
        meshLight = sinf(WorldTime * 0.001f) * 0.3f + 0.7f;
        b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, Alpha, 0, meshLight, 0.f, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_KNIGHT_BLADE)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, drawBlendMesh, meshLight, texU,
                      o->BlendMeshTexCoordV, drawHiddenMesh);

        float Luminosity = sinf(WorldTime * 0.0008f) * 0.7f + 0.5f;
        b->RenderMesh(2, RENDER_TEXTURE, Alpha, 2, Luminosity, texU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, Alpha, 1, meshLight, texU, o->BlendMeshTexCoordV);

        glColor3f(0.43f, 0.14f, 0.6f);

        b->RenderMesh(3, RENDER_BRIGHT | RENDER_CHROME, Alpha, 3, meshLight, WorldTime * 0.0001f,
                      WorldTime * 0.0005f);
        glColor3f(1.f, 1.f, 1.f);
        return true;
    }
    return false;
}


bool DrawConsumablesFamily(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    return TryDrawCastleQuestItems(b, o, Type, Alpha, RenderType)
        || TryDrawCondorUpgradeItems(b, o, Type, Alpha, RenderType)
        || TryDrawGuardianShiled(b, o, Type, Alpha, RenderType)
        || TryDrawPotion64(b, o, Type, Alpha, RenderType)
        || TryDrawEyeOfAbyssal(b, o, Type, Alpha, RenderType)
        || TryDrawPotion61(b, o, Type, Alpha, RenderType)
        || TryDrawPotion70(b, o, Type, Alpha, RenderType)
        || TryDrawPotion145(b, o, Type, Alpha, RenderType)
        || TryDrawHelper126(b, o, Type, Alpha, RenderType)
        || TryDrawPotion94(b, o, Type, Alpha, RenderType)
        || TryDrawPotion96(b, o, Type, Alpha, RenderType);
}

}
