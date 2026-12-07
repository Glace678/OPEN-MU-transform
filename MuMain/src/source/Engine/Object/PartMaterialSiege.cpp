// Purpose: Siege weapons, elemental sets and event characters.
// Entry points: DrawSiegeFamily.
// Collaborators: part-material dispatch and BMD draw submission.
// Invariant: specialized layer order is preserved.

#include "Engine/Object/PartMaterialClient.h"
#include "Engine/Object/PartMaterialClock.h"
#include "Engine/Object/PartMaterialPasses.h"

namespace PartMaterial
{
bool TryDrawFaithArmorAndHelms(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_FAITH_ARMOR || Type == MODEL_FAITH_PANTS || Type == MODEL_ARMOR + 53 ||
             Type == MODEL_PANTS + 53)
    {
        DrawFaithArmor(b, o, Type, Alpha, RenderType);
        return true;
    }

    if (Type == MODEL_SERAPHIM_HELM)
    {
        if (b->HideSkin == true)
        {
            ::glColor3fv(b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (Type == MODEL_SERAPHIM_ARMOR)
    {
        if (b->HideSkin == true)
        {
            ::glColor3fv(b->BodyLight);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (Type == MODEL_FAITH_HELM)
    {
        if (b->HideSkin == true)
        {
            ::glColor3fv(b->BodyLight);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }
    return false;
}

bool TryDrawFaithWeaponsAndQuestMap(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_HELM + 53)
    {
        if (b->HideSkin == true)
        {
            ::glColor3fv(b->BodyLight);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (Type == MODEL_BEUROBA)
    {
        ::glColor3fv(b->BodyLight);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(4, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(5, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, 0.4f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, 0.8f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_STRYKER_SCEPTER)
    {
        ::glColor3fv(b->BodyLight);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(4, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(5, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(6, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, 0.5f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawSiegeWeapons(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_ARROW_VIPER_BOW)
    {
        float Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.5f;
        b->BeginRender(1.f);
        glColor3f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2]);
        b->RenderMesh(0, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(6, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE, 1.f, 3, Luminosity, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(4, RENDER_TEXTURE, 1.f, 4, Luminosity, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        glColor3f(1.f, 1.f, 1.f);
        b->RenderMesh(5, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

        b->EndRender();
        return true;
    }

    if (Type == MODEL_LOST_MAP)
    {
        glColor3f(1.f, 1.f, 1.f);
        b->StreamMesh = 1;
        b->RenderMesh(1, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, WorldTime * 0.0005f);
        b->StreamMesh = -1;
        b->RenderMesh(0, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_SYMBOL_OF_KUNDUN)
    {
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->StreamMesh = 1;
        b->RenderMesh(1, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, WorldTime * 0.0005f);
        b->StreamMesh = -1;

        Vector(1.f, 0.5f, 0.f, b->BodyLight);
        b->RenderMesh(2, RENDER_TEXTURE, 1.0f, 2, SymbolLight(WorldTime), o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

        glColor3f(1.f, 1.f, 1.f);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderMesh(0, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, 0.3f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawGuardianAndSiegeConsumables(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_STAFF_OF_KUNDUN)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, Alpha, 1, 0.2f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

        glColor3f(1.f, 1.f, 1.f);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, 0, sinf(WorldTime * 0.005f), o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_CHROME4 | RENDER_BRIGHT, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_DEMONIC_STICK)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, 1, 1.f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_STORM_BLITZ_STICK)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        float fLumi = (sinf(WorldTime * 0.002f) + 0.5f) * 0.5f;
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, 1, fLumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_GREAT_LORD_SCEPTER)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, 1, 1.f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, 3, 1.f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_GRAND_SOUL_SHIELD && !(RenderType & RENDER_DOPPELGANGER))
    {
        b->BeginRender(1.f);

        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        Vector(Light[0] * 0.3f, Light[1] * 0.3f, Light[2] * 0.3f, b->BodyLight);
        glColor3f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2]);
        b->RenderMesh(2, RENDER_COLOR, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

        VectorCopy(Light, b->BodyLight);
        glColor3f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2]);
        b->RenderMesh(2, RENDER_CHROME | RENDER_BRIGHT, 1.f, 2, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      WorldTime * 0.01f, BITMAP_CHROME);
        b->RenderMesh(0, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, 1.f, 1, o->BlendMeshLight, ShieldJitter(WorldTime, Type, 0),
                      ShieldJitter(WorldTime, Type, 1));

        float Luminosity = sinf(WorldTime * 0.001f) * 0.4f + 0.6f;
        Vector(Light[0] * Luminosity, Light[0] * Luminosity, Light[0] * Luminosity, b->BodyLight);
        glColor3f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2]);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, 1.f, 2, o->BlendMeshLight, WorldTime * 0.0001f,
                      WorldTime * 0.0005f);
        b->EndRender();
        return true;
    }
    return false;
}

bool TryDrawElementalShield(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_ELEMENTAL_SHIELD)
    {
        b->BeginRender(1.f);
        glColor4f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2], 0.8f);
        b->RenderMesh(1, RENDER_TEXTURE, 0.8f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        glColor4f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2], 0.5f);
        b->RenderMesh(3, RENDER_TEXTURE, 0.5f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

        glColor3f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2]);
        b->RenderMesh(0, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE, 1.f, 2, o->BlendMeshLight, WorldTime * 0.0005f, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE, 1.f, 3, o->BlendMeshLight, ShieldJitter(WorldTime, Type, 0),
                      ShieldJitter(WorldTime, Type, 1));
        b->EndRender();
        return true;
    }

    if (Type == MODEL_BATTLE_BOW && (RenderType & RENDER_EXTRA))
    {
        RenderType -= RENDER_EXTRA;
        Vector(0.1f, 0.1f, 0.1f, b->BodyLight);
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_ANGEL && b->NumMeshs)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        if (RenderType & RENDER_CHROME)
        {
            Vector(0.75f, 0.55f, 0.5f, b->BodyLight);
            b->RenderMesh(0, RENDER_CHROME4 | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderMesh(0, RENDER_CHROME | RENDER_TEXTURE | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        }
        return true;
    }
    return false;
}

bool TryDrawSiegePotion(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_SIEGE_POTION)
    {
        b->BeginRender(1.f);
        if (o->HiddenMesh == 1)
        {
            glColor3f(1.f, 1.f, 1.f);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            Vector(0.1f, 0.5f, 1.f, b->BodyLight);
            b->RenderMesh(0, RENDER_METAL | RENDER_BRIGHT, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else if (o->HiddenMesh == 0)
        {
            glColor3f(1.f, 1.f, 1.f);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderMesh(1, RENDER_TEXTURE, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            Vector(0.1f, 0.5f, 1.f, b->BodyLight);
            b->RenderMesh(1, RENDER_METAL | RENDER_BRIGHT, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        b->EndRender();
        return true;
    }

    if (Type == MODEL_HELPER + 7)
    {
        b->BeginRender(1.f);
        if (o->HiddenMesh == 1)
        {
            glColor3f(1.f, 1.f, 1.f);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else if (o->HiddenMesh == 0)
        {
            glColor3f(1.f, 1.f, 1.f);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderMesh(1, RENDER_TEXTURE, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        b->EndRender();
        return true;
    }

    if (Type == MODEL_LIFE_STONE_ITEM)
    {
        b->BeginRender(1.f);
        glColor3f(1.f, 1.f, 1.f);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderMesh(0, RENDER_TEXTURE, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        Vector(0.f, 0.5f, 1.f, b->BodyLight);
        b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->EndRender();
        return true;
    }
    return false;
}

bool TryDrawBolt(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_BOLT || Type == MODEL_ARROWS)
    {
        if (g_isCharacterBuff(o, eBuff_InfinityArrow))
        {
            Vector(1.f, 0.8f, 0.2f, b->BodyLight);
            b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderBody(RENDER_CHROME | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        return true;
    }

    if (o->m_bpcroom == TRUE &&
             (Type == MODEL_PLATE_HELM || Type == MODEL_PLATE_ARMOR || Type == MODEL_PLATE_PANTS ||
              Type == MODEL_PLATE_GLOVES || Type == MODEL_PLATE_BOOTS))
    {
        if (Type == MODEL_PLATE_ARMOR)
        {
            vec3_t EndRelative, EndPos;
            Vector(0.f, 0.f, 0.f, EndRelative);

            b->TransformPosition(o->BoneTransform[0], EndRelative, EndPos, true);

            Vector(0.4f, 0.6f, 0.8f, o->Light);
            CreateSprite(BITMAP_LIGHT, EndPos, 6.0f, o->Light, o, 0.5f);

            float Luminosity;
            Luminosity = sinf(WorldTime * 0.05f) * 0.4f + 0.9f;
            Vector(Luminosity * 0.3f, Luminosity * 0.5f, Luminosity * 0.8f, o->Light);
            CreateSprite(BITMAP_LIGHT, EndPos, 2.0f, o->Light, o);
        }

        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        Vector(0.9f, 0.7f, 1.0f, b->BodyLight);

        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_FENRIR_THUNDER);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_METAL, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_FENRIR_THUNDER);
        VectorCopy(Light, b->BodyLight);
        return true;
    }

    if (Type == MODEL_JEWEL_OF_HARMONY || Type == MODEL_LOWER_REFINE_STONE || Type == MODEL_HIGHER_REFINE_STONE)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawSeedFire(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type >= MODEL_SEED_FIRE && Type <= MODEL_SEED_EARTH)
    {
        int iCategoryIndex = Type - (MODEL_SEED_FIRE) + 1;
        switch (iCategoryIndex)
        {
            case 1:  // 0~9
                Vector(0.9f, 0.1f, 0.2f, b->BodyLight);
                break;
            case 2:  // 10~15
                Vector(0.4f, 0.5f, 1.0f, b->BodyLight);
                break;
            case 3:  // 16~20
                Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
                break;
            case 4:  // 21~28
                Vector(0.4f, 1.0f, 0.6f, b->BodyLight);
                break;
            case 5:  // 29~33
                Vector(1.0f, 0.8f, 0.4f, b->BodyLight);
                break;
            case 6:  // 34~40
                Vector(1.0f, 0.4f, 1.0f, b->BodyLight);
                break;
        }
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type >= MODEL_SEED_SPHERE_FIRE_1 && Type <= MODEL_SEED_SPHERE_EARTH_5)
    {
        DrawSeedSphereFire1(b, o, Type, Alpha, RenderType);
        return true;
    }

    if (Type == MODEL_HELPER + 71 || Type == MODEL_HELPER + 72 || Type == MODEL_HELPER + 73 ||
             Type == MODEL_HELPER + 74 || Type == MODEL_HELPER + 75)
    {
        int   _angle = int(b->BodyAngle[1]) % 360;
        float _meshLight1;
        if (0 < _angle && _angle <= 180)
        {
            _meshLight1 = 0.2f - (sinf(Q_PI * (_angle) / 180.0f) * 0.2f);
        }
        else
        {
            _meshLight1 = 0.2f;
        }
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, 0.35f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, _meshLight1, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, 2, _meshLight1, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawSkeletonPcbang(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_SKELETON_PCBANG)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        Vector(0.9f, 0.8f, 1.0f, b->BodyLight);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_FENRIR_THUNDER);
        b->RenderBody(RENDER_BRIGHT | RENDER_METAL, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_FENRIR_THUNDER);
        VectorCopy(Light, b->BodyLight);
        return true;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER)
    {
        DrawCursedtempleAlliedPlayer(b, o, Type, Alpha, RenderType);
        return true;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER)
    {
        DrawCursedtempleIllusionPlayer(b, o, Type, Alpha, RenderType);
        return true;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_HALLOWEEN)
    {
        DrawHalloween(b, o, Type, Alpha, RenderType);
        return true;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_PANDA)
    {
        float fLumi = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_PANDABODY_R);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);

        return true;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL)
    {
        DrawXmasEventChangeGirl(b, o, Type, Alpha, RenderType);
        return true;
    }
    return false;
}

bool TryDrawXmasEventChaDeer(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (o->SubType == MODEL_XMAS_EVENT_CHA_DEER)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        float fLumi = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, 1, fLumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_BLOOD + 1);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, 1, fLumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_BLOOD + 1);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, 1, fLumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_BLOOD + 1);
        return true;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_GM_CHARACTER)
    {
        DrawGmCharacter(b, o, Type, Alpha, RenderType);
        return true;
    }

    if (Type == MODEL_HELPER + 69)
    {
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        float Luminosity = (sinf(WorldTime * 0.003f) + 1) * 0.3f + 0.3f;
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, Luminosity, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_HELPER + 70)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_HELPER + 81)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_HELPER + 82)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }
    return false;
}


bool DrawSiegeFamily(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    return TryDrawFaithArmorAndHelms(b, o, Type, Alpha, RenderType)
        || TryDrawFaithWeaponsAndQuestMap(b, o, Type, Alpha, RenderType)
        || TryDrawSiegeWeapons(b, o, Type, Alpha, RenderType)
        || TryDrawGuardianAndSiegeConsumables(b, o, Type, Alpha, RenderType)
        || TryDrawElementalShield(b, o, Type, Alpha, RenderType)
        || TryDrawSiegePotion(b, o, Type, Alpha, RenderType)
        || TryDrawBolt(b, o, Type, Alpha, RenderType)
        || TryDrawSeedFire(b, o, Type, Alpha, RenderType)
        || TryDrawSkeletonPcbang(b, o, Type, Alpha, RenderType)
        || TryDrawXmasEventChaDeer(b, o, Type, Alpha, RenderType);
}

}
