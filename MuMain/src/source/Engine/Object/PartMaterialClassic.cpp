// Purpose: Classic armor, wings and runic weapons.
// Entry points: DrawClassicFamily.
// Collaborators: part-material dispatch and BMD draw submission.
// Invariant: specialized layer order is preserved.

#include "Engine/Object/PartMaterialClient.h"
#include "Engine/Object/PartMaterialClock.h"
#include "Engine/Object/PartMaterialPasses.h"

namespace PartMaterial
{
bool TryDrawClassicArmorAndEarlyWings(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if ((Type == MODEL_STORM_CROW_ARMOR || Type == MODEL_STORM_CROW_GLOVES || Type == MODEL_STORM_CROW_PANTS ||
         Type == MODEL_STORM_CROW_BOOTS))
    {
        b->RenderBody(RENDER_TEXTURE | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME + 1);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_THUNDER_HAWK_ARMOR || Type == MODEL_THUNDER_HAWK_GLOVES ||
             Type == MODEL_THUNDER_HAWK_PANTS || Type == MODEL_THUNDER_HAWK_BOOTS)
    {
        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        Vector(0.85f * Light[0], 0.85f * Light[1], 1.2f * Light[2], b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME + 1);
        VectorCopy(Light, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_WINGS_OF_DARKNESS)
    {
        Vector(0.8f, 0.6f, 1.f, b->BodyLight);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, 0.5f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME + 1);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_WING_OF_STORM)
    {
        Vector(1.f, 0.7f, 0.5f, b->BodyLight);
        glColor3fv(b->BodyLight);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);

        const float fU = StormAtlasU(WorldTime);
        Vector(0.9f, 0.6f, 0.3f, b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, fU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        return true;
    }

    // else if( Type==MODEL_WING+37 )	// ()
    //     {
    // 		Vector(1.f,1.f,1.f,b->BodyLight);
    // 		b->RenderBody(RENDER_TEXTURE,o->Alpha,o->BlendMesh,o->BlendMeshLight,o->BlendMeshTexCoordU,o->BlendMeshTexCoordV,o->HiddenMesh);
    //     }
    return false;
}

bool TryDrawWingsAndArchangelWeapons(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_WING_OF_RUIN)
    {
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        glColor3fv(b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        if (!IsWingExtraLayersDisabledDebug())  // DXP-23 diagnostic
        {
            float Luminosity = absf(sinf(WorldTime * 0.001f)) * 0.3f;
            Vector(0.1f + Luminosity, 0.1f + Luminosity, 0.1f + Luminosity, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            Luminosity = absf(sinf(WorldTime * 0.001f)) * 0.8f;
            Vector(0.0f + Luminosity, 0.0f + Luminosity, 0.0f + Luminosity, b->BodyLight);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_3RDWING_LAYER);
        }
        return true;
    }

    if (Type == MODEL_CAPE_OF_EMPEROR)
    {
        if (b->BodyLight[0] == 1 && b->BodyLight[1] == 1 && b->BodyLight[2] == 1)
        {
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            glColor3fv(b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        else
        {
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            glColor3fv(b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        return true;
    }

    struct WingRecipe
    {
        int type;
        int secondLayer;
    };
    constexpr WingRecipe wings[] = {
        {MODEL_WINGS_OF_DESPAIR, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME6},
        {MODEL_WING_OF_DIMENSION, RENDER_BRIGHT | RENDER_CHROME}
    };
    for (const auto& wing : wings)
    {
        if (Type != wing.type)
            continue;
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        glColor3fv(b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, wing.secondLayer, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawCrossbowsAndRunicWeapons(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_DIVINE_SWORD_OF_ARCHANGEL)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_METAL, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_LIGHTMAP | RENDER_TEXTURE, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      WorldTime * 0.0001f, BITMAP_CHROME);
        b->RenderMesh(1, RENDER_TEXTURE, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_DIVINE_STAFF_OF_ARCHANGEL)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_METAL, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_LIGHTMAP | RENDER_TEXTURE, 1.f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      -WorldTime * 0.0001f, BITMAP_CHROME);
        b->RenderMesh(1, RENDER_TEXTURE, Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_DIVINE_CB_OF_ARCHANGEL)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_METAL, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_LIGHTMAP | RENDER_TEXTURE, 1.f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      -WorldTime * 0.0001f, BITMAP_CHROME);
        b->RenderMesh(1, RENDER_TEXTURE, Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_DIVINE_SCEPTER_OF_ARCHANGEL)
    {
        b->RenderMesh(0, RENDER_TEXTURE, Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_LIGHTMAP | RENDER_TEXTURE, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      -WorldTime * 0.0001f, BITMAP_CHROME);
        return true;
    }

    if (Type == MODEL_GREAT_REIGN_CROSSBOW)
    {
        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        Vector(0.8f * Light[0], 0.f, 0.8f * Light[2], b->BodyLight);
        b->RenderMesh(0, RENDER_LIGHTMAP | RENDER_TEXTURE, 1.f, 0, o->BlendMeshLight, -WorldTime * 0.0002f,
                      o->BlendMeshTexCoordV, BITMAP_CHROME);
        VectorCopy(Light, b->BodyLight);
        b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, 1.f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_CHROME + 1);
        VectorCopy(Light, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }
    return false;
}

bool TryDrawSceptersAndWeapons(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_PUMPKIN_OF_LUCK)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_DARK | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, -WorldTime * 0.0002f,
                      o->BlendMeshTexCoordV, BITMAP_CHROME);

        vec3_t vPos, vRelativePos;
        Vector(0.f, 0.f, 0.f, vRelativePos);
        b->TransformPosition(BoneTransform[8], vRelativePos, vPos, true);
        float fLumi = (sinf(WorldTime * 0.004f) + 1.0f) * 0.05f;
        Vector(0.8f + fLumi, 0.8f + fLumi, 0.3f + fLumi, o->Light);
        CreateSprite(BITMAP_LIGHT, vPos, 1.5f, o->Light, o, 0.5f);
        b->TransformPosition(BoneTransform[10], vRelativePos, vPos, true);
        CreateSprite(BITMAP_LIGHT, vPos, 0.5f, o->Light, o, 0.5f);
        b->TransformPosition(BoneTransform[11], vRelativePos, vPos, true);
        CreateSprite(BITMAP_LIGHT, vPos, 0.5f, o->Light, o, 0.5f);
        return true;
    }

    if (o->Type >= MODEL_CHAIN_LIGHTNING_PARCHMENT && o->Type <= MODEL_INNOVATION_PARCHMENT)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.0f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh, BITMAP_ROOLOFPAPER_EFFECT_R);
        return true;
    }

    if (Type == MODEL_RUNE_BLADE && !(RenderType & RENDER_DOPPELGANGER))
    {
        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        b->BeginRender(1.f);
        glColor3f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2]);
        b->RenderMesh(3, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, sinf(WorldTime * 0.01f), 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_CHROME | RENDER_TEXTURE, 1.f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      WorldTime * 0.001f, BITMAP_CHROME);

        float Luminosity = sinf(WorldTime * 0.001f) * 0.5f + 0.5f;
        Vector(Light[0] * Luminosity, Light[0] * Luminosity, Light[0] * Luminosity, b->BodyLight);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, 1.f, 2, o->BlendMeshLight, WorldTime * 0.0001f,
                      -WorldTime * 0.0005f);
        b->EndRender();
        return true;
    }

    if (Type == MODEL_DRAGON_SPEAR)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE, 1.f, 1, o->BlendMeshLight, WorldTime * 0.0001f, WorldTime * 0.0005f);
        return true;
    }
    return false;
}

bool TryDrawImperialWeaponsAndShields(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    auto drawBlendMesh = o->BlendMesh;
    auto meshLight = o->BlendMeshLight;
    if (Type == MODEL_ELEMENTAL_MACE)
    {
        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        b->RenderBody(RenderType, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);

        float time       = WorldTime * 0.001f;
        float Luminosity = sinf(time) * 0.5f + 0.3f;
        Vector(Light[0] * Luminosity, Light[0] * Luminosity, Light[0] * Luminosity, b->BodyLight);
        b->RenderMesh(2, RENDER_TEXTURE, 1.f, 2, meshLight, time, -WorldTime * 0.0005f);
        return true;
    }

    if (Type == MODEL_DARK_HORSE_ITEM)
    {
        b->RenderBody(RenderType, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        Vector(0.8f, 0.4f, 0.1f, b->BodyLight);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_DARK_RAVEN_ITEM)
    {
        b->RenderBody(RenderType, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        Vector(0.3f, 0.8f, 1.f, b->BodyLight);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_BATTLE_SCEPTER)
    {
        meshLight = sinf(WorldTime * 0.001f) * 0.6f + 0.4f;
        b->BeginRender(1.f);
        b->RenderBody(RENDER_TEXTURE, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE, Alpha, 0, meshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        b->EndRender();
        return true;
    }

    if (Type == MODEL_MASTER_SCEPTER)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        Vector(0.1f, 0.3f, 1.f, b->BodyLight);
        drawBlendMesh      = 0;
        meshLight = sinf(WorldTime * 0.001f) * 0.6f + 0.4f;
        b->RenderMesh(0, RENDER_TEXTURE, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        Vector(0.6f, 0.8f, 1.f, b->BodyLight);
        drawBlendMesh      = 1;
        meshLight = 1.f;
        b->RenderMesh(1, RENDER_TEXTURE, Alpha, drawBlendMesh, meshLight, o->BlendMeshTexCoordU,
                      WorldTime * 0.0003f, BITMAP_CHROME);
        return true;
    }
    return false;
}


bool DrawClassicFamily(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    return TryDrawClassicArmorAndEarlyWings(b, o, Type, Alpha, RenderType)
        || TryDrawWingsAndArchangelWeapons(b, o, Type, Alpha, RenderType)
        || TryDrawCrossbowsAndRunicWeapons(b, o, Type, Alpha, RenderType)
        || TryDrawSceptersAndWeapons(b, o, Type, Alpha, RenderType)
        || TryDrawImperialWeaponsAndShields(b, o, Type, Alpha, RenderType);
}

}
