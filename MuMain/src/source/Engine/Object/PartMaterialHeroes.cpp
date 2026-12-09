// Purpose: Endgame weapons, seasonal costumes and hero models.
// Entry points: DrawHeroesFamily.
// Collaborators: part-material dispatch and BMD draw submission.
// Invariant: specialized layer order is preserved.

#include "Engine/Object/PartMaterialClient.h"
#include "Engine/Object/PartMaterialClock.h"
#include "Engine/Object/PartMaterialPasses.h"

namespace PartMaterial
{
bool TryDrawDarkReignBlade(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    auto drawHiddenMesh = o->HiddenMesh;
    if (Type == MODEL_DARK_REIGN_BLADE)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, drawHiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE, 1.f, 0, o->BlendMeshLight, WorldTime * 0.0005f, WorldTime * 0.0005f);
        drawHiddenMesh = 0;
        b->StreamMesh = 1;
        b->RenderMesh(1, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, WorldTime * 0.0005f);
        b->StreamMesh = -1;
        return true;
    }

    if (Type == MODEL_HURRICANE_ARMOR || Type == MODEL_HURRICANE_GLOVES || Type == MODEL_HURRICANE_PANTS ||
             Type == MODEL_HURRICANE_BOOTS)
    {
        float  Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.5f;
        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        Vector(Light[0] * 0.3f, Light[1] * 0.8f, Light[1] * 1.f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, drawHiddenMesh, BITMAP_CHROME + 1);
        VectorCopy(Light, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, drawHiddenMesh);
        return true;
    }

    if (Type == MODEL_SYLPH_WIND_BOW || Type == MODEL_GRAND_VIPER_STAFF || Type == MODEL_SOLEIL_SCEPTER ||
             Type == MODEL_BONE_BLADE)
    {
        b->BeginRender(1.0f);

        b->StreamMesh = 0;
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        if (Type == MODEL_BONE_BLADE)
        {
            b->BodyLight[0] = 1.0f;
            b->BodyLight[1] = 0.7f;
            b->BodyLight[2] = 0.4f;
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          (int)WorldTime % 4000 * 0.0004f - 0.7f, o->BlendMeshTexCoordV, BITMAP_CHROME7);
            b->BodyLight[0] = 0.7f;
            b->BodyLight[1] = 0.7f;
            b->BodyLight[2] = 0.7f;
        }
        else if (Type == MODEL_GRAND_VIPER_STAFF)
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          (int)WorldTime % 2000 * 0.0002f - 0.3f, (int)WorldTime % 2000 * 0.0002f - 0.3f,
                          BITMAP_CHROME_ENERGY);
        else
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          (int)WorldTime % 4000 * 0.0002f - 0.3f, (int)WorldTime % 4000 * 0.0002f - 0.3f,
                          BITMAP_CHROME6);
        b->StreamMesh = -1;

        b->EndRender();
        return true;
    }
    return false;
}

bool TryDrawExplosionBlade(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    auto drawHiddenMesh = o->HiddenMesh;
    if (Type == MODEL_EXPLOSION_BLADE)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);

        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordU);
        float Luminosity = sinf(WorldTime * 0.0015f) * 0.03f + 0.3f;
        Vector(Luminosity, Luminosity, Luminosity + 0.1f, b->BodyLight);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, -2, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordU);

        const float fBladeAlpha = 0.5f;
        Vector(0.4f, 0.4f, 0.8f, b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE, fBladeAlpha, -2, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordU);
        return true;
    }

    if (Type == MODEL_SYLPHID_RAY_ARMOR)
    {
        if (b->HideSkin != 0)
        {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, drawHiddenMesh);
        }
        return true;
    }

    if (Type == MODEL_SYLPHID_RAY_PANTS)
    {
        if (b->HideSkin != 0)
        {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, drawHiddenMesh);
        }
        return true;
    }

    if (Type == MODEL_SWORD_DANCER)
    {
        drawHiddenMesh = 1;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, drawHiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE, 0.5f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_LAVA);
        b->RenderMesh(1, RENDER_TEXTURE, 0.7f, 1, o->BlendMeshLight, o->BlendMeshTexCoordU, WorldTime * 0.0009f);
        return true;
    }

    if (Type == MODEL_SHINING_SCEPTER)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawAlbatrossBow(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    auto drawHiddenMesh = o->HiddenMesh;
    if (Type == MODEL_ALBATROSS_BOW)
    {
        drawHiddenMesh = 1;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, drawHiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE, 1.0f, 1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME5, 0.5f, -1, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_PLATINA_STAFF)
    {
        drawHiddenMesh = 1;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, drawHiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 1, o->BlendMeshLight, WorldTime * 0.0009f,
                      WorldTime * 0.0009f);
        return true;
    }

    if (Type == MODEL_IRIS_ARMOR)
    {
        if (b->HideSkin != 0)
        {
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, drawHiddenMesh);
        }
        return true;
    }

    if (Type == MODEL_IRIS_PANTS)
    {
        if (b->HideSkin != 0)
        {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, drawHiddenMesh);
        }
        return true;
    }

    if (Type == MODEL_IRIS_GLOVES)
    {
        if (b->HideSkin != 0)
        {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, drawHiddenMesh);
        }
        return true;
    }
    return false;
}

bool TryDrawMisteryHelm(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (MODEL_MISTERY_HELM <= Type && MODEL_LILIUM_HELM >= Type && !(RenderType & RENDER_DOPPELGANGER))
    {
        if (b->HideSkin)
        {
            ::glColor3fv(b->BodyLight);
            int anMesh[6] = {2, 1, 0, 2, 1, 2};
            b->RenderMesh(anMesh[Type - (MODEL_MISTERY_HELM)], RENDER_TEXTURE, o->Alpha, o->BlendMesh,
                          o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        }
        else
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (MODEL_MISTERY_ARMOR <= Type && MODEL_LILIUM_ARMOR >= Type && !(RenderType & RENDER_DOPPELGANGER))
    {
        if (b->HideSkin)
        {
            ::glColor3fv(b->BodyLight);
            int nTexture = Type - (MODEL_MISTERY_ARMOR);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_INVEN_ARMOR + nTexture);
            for (int i = 1; i < b->NumMeshs; ++i)
                b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
        }
        else
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (MODEL_MISTERY_PANTS <= Type && MODEL_LILIUM_PANTS >= Type && !(RenderType & RENDER_DOPPELGANGER))
    {
        if (b->HideSkin)
        {
            ::glColor3fv(b->BodyLight);
            int nTexture = Type - (MODEL_MISTERY_PANTS);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_INVEN_PANTS + nTexture);
            for (int i = 1; i < b->NumMeshs; ++i)
                b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
        }
        else
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (MODEL_LILIUM_GLOVES == Type)
    {
        if (b->HideSkin)
        {
            ::glColor3fv(b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    return false;
}

bool TryDrawCharacterServiceCards(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
#ifdef PBG_ADD_CHARACTERCARD

    if (MODEL_HELPER + 97 == Type || MODEL_HELPER + 98 == Type || MODEL_POTION + 91 == Type)
    {
        float fLumi   = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.4f;
        int   _R_Type = 0;
        switch (Type)
        {
            case MODEL_HELPER + 97:
                _R_Type = BITMAP_CHARACTERCARD_R_MA;
                break;
            case MODEL_HELPER + 98:
                _R_Type = BITMAP_CHARACTERCARD_R_DA;
                break;
            case MODEL_POTION + 91:
                _R_Type = BITMAP_CHARACTERCARD_R;
                break;
            default:
                break;
        }
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, _R_Type);
        return true;
    }

#endif  //PBG_ADD_CHARACTERCARD
#ifdef PBG_ADD_CHARACTERSLOT

    if (MODEL_HELPER + 99 == Type)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

#endif  //PBG_ADD_CHARACTERSLOT
    return false;
}

void DrawFaithArmor(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    int nTexture = 0;
    switch (Type)
    {
        case MODEL_FAITH_ARMOR:
            nTexture = BITMAP_SKIN_ARMOR_DEVINE;
            break;
        case MODEL_FAITH_PANTS:
            nTexture = BITMAP_SKIN_PANTS_DEVINE;
            break;
        case MODEL_ARMOR + 53:
            nTexture = BITMAP_SKIN_ARMOR_SUCCUBUS;
            break;
        case MODEL_PANTS + 53:
            nTexture = BITMAP_SKIN_PANTS_SUCCUBUS;
            break;
    }
    if (b->HideSkin)
    {
        ::glColor3fv(b->BodyLight);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, nTexture);
        for (int i = 1; i < b->NumMeshs; ++i)
        {
            b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
    }
    else
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
}

void DrawSeedSphereFire1(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);

    int iCategoryIndex = (Type - (MODEL_SEED_SPHERE_FIRE_1)) % 6 + 1;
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
                  o->BlendMeshTexCoordV, 1);
    b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, 1);
}

void DrawCostumeCloth(OBJECT* o)
{
    auto* cloth = static_cast<CPhysicsCloth*>(o->m_pCloth);
    if (cloth)
        for (int k = 0; k < o->m_byNumCloth; ++k)
            cloth[k].Render();
}

void StepCostumeCloth(OBJECT* o, float elapsed)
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

void EmitCursedTempleCostumeSprites(BMD* b, OBJECT* o)
{
    if (!b || !o->BoneTransform || b->NumBones <= 44)
        return;
    if (!g_isCharacterBuff(o, eDeBuff_CursedTempleRestraint) && !g_isCharacterBuff(o, eBuff_CursedTempleProdection))
        return;

    struct RestoreOrigin
    {
        BMD& model;
        vec3_t origin;
        ~RestoreOrigin() { VectorCopy(origin, model.BodyOrigin); }
    } restore{*b, {b->BodyOrigin[0], b->BodyOrigin[1], b->BodyOrigin[2]}};

    vec3_t vRelativePos, vtaWorldPos, Light;
    Vector(0.4f, 0.4f, 0.8f, Light);
    Vector(0.f, 0.f, 0.f, vRelativePos);
    VectorCopy(o->Position, b->BodyOrigin);

    constexpr int boneindex[15] = {1, 2, 17, 18, 19, 20, 44, 25, 27, 34, 37, 3, 5, 10, 12};
    for (int j = 0; j < 15; ++j)
    {
        b->TransformPosition(o->BoneTransform[boneindex[j]], vRelativePos, vtaWorldPos, true);
        CreateSprite(BITMAP_LIGHT, vtaWorldPos, 1.3f, Light, o);
    }
}

void DrawCursedtempleAlliedPlayer(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  1);

    if (g_isCharacterBuff(o, eDeBuff_CursedTempleRestraint))
    {
        float Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.5f;
        b->RenderMesh(1, RENDER_TEXTURE, 0.4f + Luminosity, 0, o->BlendMeshLight * Luminosity,
                      -WorldTime * 0.0005f, WorldTime * 0.0005f);
    }

    DrawCostumeCloth(o);
}

void PrepareAlliedCloth(OBJECT* o)
{
    if (o->m_pCloth == NULL)
    {
        int   iTex   = BITMAP_CURSEDTEMPLE_ALLIED_PHYSICSCLOTH;
        auto* pCloth = new CPhysicsCloth[1];
        pCloth[0].Create(o, 19, 0.0f, 8.0f, 0.0f, 10, 10, 140.0f, 140.0f, iTex, iTex,
                         PCT_CURVED | PCT_SHORT_SHOULDER | PCT_MASK_ALPHA);
        o->m_pCloth     = (void*)pCloth;
        o->m_byNumCloth = 1;
    }
}

void DrawCursedtempleIllusionPlayer(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  2);

    if (g_isCharacterBuff(o, eDeBuff_CursedTempleRestraint))
    {
        float Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.5f;
        b->RenderMesh(2, RENDER_TEXTURE, 0.4f + Luminosity, 0, o->BlendMeshLight * Luminosity,
                      -WorldTime * 0.0005f, WorldTime * 0.0005f);
    }

    DrawCostumeCloth(o);
}

void PrepareIllusionCloth(OBJECT* o)
{
    if (o->m_pCloth == NULL)
    {
        int   iTex   = BITMAP_CURSEDTEMPLE_ILLUSION_PHYSICSCLOTH;
        auto* pCloth = new CPhysicsCloth[1];
        pCloth[0].Create(o, 20, -4.0f, 5.0f, 0.0f, 10, 20, 17.0f, 100.0f, iTex, iTex,
                         PCT_SHAPE_HALLOWEEN | PCT_ELASTIC_HALLOWEEN | PCT_MASK_ALPHA);
        o->m_pCloth     = (void*)pCloth;
        o->m_byNumCloth = 1;
    }
}

void EmitHalloweenHeadLight(BMD* b, OBJECT* o, vec3_t vPos, vec3_t vLight)
{
    Vector(1.f, 1.f, 1.f, vLight);
    vec3_t vRelativePos;
    Vector(6.f, 6.f, 0.f, vRelativePos);
    VectorCopy(o->Position, b->BodyOrigin);
    b->TransformPosition(o->BoneTransform[20], vRelativePos, vPos, true);
    vPos[2] += 36.f;
    if (rand_fps_check(2))
    {
        CreateParticle(BITMAP_TRUE_FIRE, vPos, o->Angle, vLight, 8, 0.5f, o);
    }
    CreateParticleFpsChecked(BITMAP_TRUE_FIRE, vPos, o->Angle, vLight, 9, 0.5f, o);

    vPos[2] -= 5.0f;
    float fLumi;
    fLumi = (float)(rand() % 5 + 10) * 0.1f;
    Vector(fLumi + 0.5f, fLumi * 0.3f + 0.1f, 0.f, vLight);
    CreateSprite(BITMAP_LIGHT, vPos, 1.0f + fLumi * 0.1f, vLight, o);

    if (rand_fps_check(8))
    {
        vPos[2] -= 10.0f;
        fLumi     = (float)(rand() % 100) * 0.01f;
        vLight[0] = fLumi;
        fLumi     = (float)(rand() % 100) * 0.01f;
        vLight[1] = fLumi;
        fLumi     = (float)(rand() % 100) * 0.01f;
        vLight[2] = fLumi;
        CreateParticle(BITMAP_SHINY, vPos, o->Angle, vLight, 4, 0.8f);
    }
}

void AdvanceHalloweenPulse(OBJECT* o, vec3_t vPos, vec3_t vLight, int firstPulseFrame, int finalPulseFrame)
{
    float fLumi;
    int iAnimationFrame = (int)o->AnimationFrame;

    if (iAnimationFrame == firstPulseFrame || iAnimationFrame == finalPulseFrame)
    {
        Vector(1.f, 1.f, 1.f, vLight);
        vPos[2] -= 20.f;
        CreateParticleFpsChecked(BITMAP_SPARK + 2, vPos, o->Angle, vLight, 0, 0.6f);
        CreateParticleFpsChecked(BITMAP_SPARK + 2, vPos, o->Angle, vLight, 0, 0.6f);
        for (int i = 0; i < 20; ++i)
        {
            fLumi     = (float)(rand() % 100) * 0.01f;
            vLight[0] = fLumi;
            fLumi     = (float)(rand() % 100) * 0.01f;
            vLight[1] = fLumi;
            fLumi     = (float)(rand() % 100) * 0.01f;
            vLight[2] = fLumi;
            CreateParticleFpsChecked(BITMAP_SHINY, vPos, o->Angle, vLight, 4, 0.8f);
        }
        o->m_iAnimation++;
    }

    if (o->m_iAnimation >= 40 && iAnimationFrame == finalPulseFrame)
    {
        Vector(1.f, 1.f, 1.f, vLight);
        CreateEffect(MODEL_HALLOWEEN_EX, vPos, o->Angle, vLight, 0);
        vPos[2] -= 40.f;
        CreateParticleFpsChecked(BITMAP_SPARK + 2, vPos, o->Angle, vLight, 1);
        SetAction(o, PLAYER_SHOCK);
        SendRequestAction(*o, PLAYER_SHOCK);
        o->m_iAnimation = 0;
    }

}

void DrawHalloweenPulse(BMD* b, OBJECT* o)
{
    vec3_t vLight;
    float fStageG, fStageB;
    fStageG = 0.8f - ((o->m_iAnimation / 40.f) * 0.8f);
    if (fStageG < 0.2f)
    {
        fStageG = 0.2f;
    }
    fStageB = 0.8f - ((o->m_iAnimation / 40.f) * 0.9f);
    if (fStageB < 0.1f)
    {
        fStageB = 0.1f;
    }
    VectorCopy(b->BodyLight, vLight);
    Vector(1.f, fStageG, fStageB, b->BodyLight);
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    VectorCopy(vLight, b->BodyLight);
}

void PrepareHalloweenCloth(OBJECT* o)
{
    if (o->m_pCloth == NULL)
    {
        int   iTex   = BITMAP_ROBE + 3;
        auto* pCloth = new CPhysicsCloth[1];
        pCloth[0].Create(o, 19, 0.0f, 10.0f, 0.0f, 10, 20, 30.0f, 200.0f, iTex, iTex,
                         PCT_SHAPE_HALLOWEEN | PCT_ELASTIC_HALLOWEEN | PCT_MASK_ALPHA);
        o->m_pCloth     = (void*)pCloth;
        o->m_byNumCloth = 1;
    }
}

void DrawHalloween(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

    if (o->CurrentAction == PLAYER_JACK_1 || o->CurrentAction == PLAYER_JACK_2)
        DrawHalloweenPulse(b, o);
    DrawCostumeCloth(o);
}

void AdvanceHalloween(BMD* b, OBJECT* o)
{
    if (!o->BoneTransform || !b || b->NumBones <= 20)
        return;
    vec3_t headPosition;
    vec3_t pulseLight;
    EmitHalloweenHeadLight(b, o, headPosition, pulseLight);
    switch (o->CurrentAction)
    {
        case PLAYER_JACK_1:
            AdvanceHalloweenPulse(o, headPosition, pulseLight, 2, 9);
            break;
        case PLAYER_JACK_2:
            AdvanceHalloweenPulse(o, headPosition, pulseLight, 10, 19);
            break;
    }

}

void AdvanceSantaCostume(OBJECT* o, int iPriorAnimationFrame)
{

    int        iAnimationFrame      = (int)o->AnimationFrame;

    if (o->CurrentAction == PLAYER_SANTA_1)
    {
        if (iAnimationFrame == 4 || iAnimationFrame == 8 || iAnimationFrame == 12)
        {
            int    iEffectType = rand() % 4 + MODEL_XMAS_EVENT_BOX;
            vec3_t vPos;
            vec3_t vLight;
            Vector(1.f, 1.f, 1.f, vLight);
            VectorCopy(o->Position, vPos);
            vPos[2] += 230.f;
            for (int i = 0; i < 2; ++i)
            {
                CreateEffectFpsChecked(iEffectType, vPos, o->Angle, o->Light);
                CreateParticleFpsChecked(BITMAP_SPARK + 1, vPos, o->Angle, o->Light, 20, 1.f);
            }
            for (int i = 0; i < 5; ++i)
            {
                CreateParticleFpsChecked(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 20, 1.f);
            }
        }
        if (iAnimationFrame >= 19 && iPriorAnimationFrame != iAnimationFrame)
        {
            o->m_iAnimation++;
        }
    }
    else if (o->CurrentAction == PLAYER_SANTA_2)
    {
        vec3_t vPos, vLight;
        VectorCopy(o->Position, vPos);
        vPos[2] += 230;
        Vector(1.f, 1.f, 1.f, vLight);
        CreateParticleFpsChecked(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 20, 1.f);
        CreateParticleFpsChecked(BITMAP_SMOKE, vPos, o->Angle, vLight, 4, 2.0f);
        if (rand_fps_check(6))
        {
            CreateParticle(BITMAP_SNOW_EFFECT_1, vPos, o->Angle, vLight, 0, 0.3f);
        }
        if (rand_fps_check(3))
        {
            CreateParticle(BITMAP_SNOW_EFFECT_2, vPos, o->Angle, vLight, 0, 0.5f);
        }

        if (iAnimationFrame >= 14 && iPriorAnimationFrame != iAnimationFrame)
        {
            o->m_iAnimation++;
            DeleteEffect(MODEL_XMAS_EVENT_ICEHEART, NULL);
            DeleteParticle(BITMAP_DS_EFFECT);
            DeleteParticle(BITMAP_LIGHT);
        }
    }


}

void EmitGmCharacterSprites(BMD* b, OBJECT* o)
{
    if (!b || !o->BoneTransform || b->NumBones <= 35)
        return;

    struct RestoreOrigin
    {
        BMD& model;
        vec3_t origin;
        ~RestoreOrigin() { VectorCopy(origin, model.BodyOrigin); }
    } restore{*b, {b->BodyOrigin[0], b->BodyOrigin[1], b->BodyOrigin[2]}};

    vec3_t vRelativePos, vPos, vLight, vLight2;
    const float fLight = sinf(WorldTime * 0.08f) * 0.2f + 0.2f;

    Vector(0.f, 0.3f, 1.2f, vLight);
    Vector(0.3f + fLight, 0.f + fLight, 0.1f + fLight, vLight2);
    VectorCopy(o->Position, b->BodyOrigin);

    Vector(0.f, 0.f, -7.5f, vRelativePos);
    b->TransformPosition(o->BoneTransform[26], vRelativePos, vPos, true);
    CreateSprite(BITMAP_SHINY + 1, vPos, 0.9f, vLight, o, -WorldTime * 0.08f);
    CreateSprite(BITMAP_LIGHT + 3, vPos, 0.8f, vLight2, o, WorldTime * 0.3f);

    Vector(0.f, 0.f, 7.5f, vRelativePos);
    b->TransformPosition(o->BoneTransform[35], vRelativePos, vPos, true);
    CreateSprite(BITMAP_SHINY + 1, vPos, 0.9f, vLight, o, WorldTime * 0.08f);
    CreateSprite(BITMAP_LIGHT + 3, vPos, 0.8f, vLight2, o, -WorldTime * 0.3f);

    Vector(-5.f, 2.5f, 0.f, vRelativePos);
    b->TransformPosition(o->BoneTransform[5], vRelativePos, vPos, true);
    CreateSprite(BITMAP_SHINY + 1, vPos, 0.9f, vLight, o, -WorldTime * 0.08f);
    CreateSprite(BITMAP_LIGHT + 3, vPos, 0.8f, vLight2, o, WorldTime * 0.3f);

    b->TransformPosition(o->BoneTransform[12], vRelativePos, vPos, true);
    CreateSprite(BITMAP_SHINY + 1, vPos, 0.9f, vLight, o, -WorldTime * 0.08f);
    CreateSprite(BITMAP_LIGHT + 3, vPos, 0.8f, vLight2, o, WorldTime * 0.3f);
}

void AdvanceCostume(BMD* model, OBJECT* o, int priorFrame)
{
    if (!o || o->Kind != KIND_PLAYER || o->Type != MODEL_PLAYER)
        return;
    if (o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL)
        AdvanceSantaCostume(o, priorFrame);
    else if (o->SubType == MODEL_PANDA)
    {
        vec3_t Light;
        vec3_t vPos;

        VectorCopy(o->Position, vPos);
        Vector(1.f, 0.6f, 0.2f, Light);
        if (rand_fps_check(100))
        {
            CreateEffect(MODEL_ARROWSRE06, vPos, o->Angle, Light, 2, o, 0, 0, 0, 0, 1.f);
            CreateEffect(MODEL_ARROWSRE06, vPos, o->Angle, Light, 2, o, 1, 0, 0, 0, 1.f);
        }
    }
    else if (o->SubType == MODEL_HALLOWEEN)
    {
        AdvanceHalloween(model, o);
        PrepareHalloweenCloth(o);
        StepCostumeCloth(o, 0.005f);
    }
    else if (o->SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER || o->SubType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER)
    {
        if (o->SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER)
            PrepareAlliedCloth(o);
        else
            PrepareIllusionCloth(o);
        const bool frozen = g_isCharacterBuff(o, eDeBuff_Stun) || g_isCharacterBuff(o, eDeBuff_Sleep);
        StepCostumeCloth(o, frozen ? 0.0f : 0.005f);
        EmitCursedTempleCostumeSprites(model, o);
    }
    else if (o->SubType == MODEL_GM_CHARACTER)
    {
        EmitGmCharacterSprites(model, o);
    }
}

void DrawXmasEventChangeGirl(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
}

void DrawGmCharacter(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    auto drawHiddenMesh = o->HiddenMesh;
    drawHiddenMesh = 2;
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, drawHiddenMesh);
    b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
}

#ifdef LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM_PART_2
void DrawHelper130(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    Vector(1.f, 1.f, 1.f, b->BodyLight);
    glColor3fv(b->BodyLight);
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    float Luminosity = absf(sinf(WorldTime * 0.001f)) * 0.3f;
    Vector(0.1f + Luminosity, 0.1f + Luminosity, 0.1f + Luminosity, b->BodyLight);
    b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    Luminosity = absf(sinf(WorldTime * 0.001f)) * 0.8f;
    Vector(0.0f + Luminosity, 0.0f + Luminosity, 0.0f + Luminosity, b->BodyLight);

    switch (Type)
    {
        case MODEL_HELPER + 130:
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_ORK_CHAM_LAYER_R);
            break;
        case MODEL_HELPER + 131:
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_MAPLE_CHAM_LAYER_R);
            break;
        case MODEL_HELPER + 132:
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_GOLDEN_ORK_CHAM_LAYER_R);
            break;
        case MODEL_HELPER + 133:
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_GOLDEN_MAPLE_CHAM_LAYER_R);
            break;
        default:
            break;
    }
}
#endif

void DrawItem(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    bool bHide  = false;
    int  nIndex = 0;
    if (Type == MODEL_HELM + 65)
        nIndex = 2;
    else if (Type == MODEL_HELM + 70)
        nIndex = 1;
    if (nIndex > 0)
        bHide = true;

    if (bHide)
    {
        b->RenderMesh(nIndex, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
    }
    else if (b->HideSkin)
    {
        if (Type == MODEL_ARMOR + 65)
            nIndex = BITMAP_INVEN_ARMOR + 6;
        else if (Type == MODEL_ARMOR + 70)
            nIndex = BITMAP_INVEN_ARMOR + 7;
        else if (Type == MODEL_PANTS + 65)
            nIndex = BITMAP_INVEN_PANTS + 6;
        else if (Type == MODEL_PANTS + 70)
            nIndex = BITMAP_INVEN_PANTS + 7;

        if (nIndex > 0)
        {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, nIndex);
            for (int i = 1; i < b->NumMeshs; ++i)
                b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
        }
        else
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
    }
    else
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
}


bool DrawHeroesFamily(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    return TryDrawDarkReignBlade(b, o, Type, Alpha, RenderType)
        || TryDrawExplosionBlade(b, o, Type, Alpha, RenderType)
        || TryDrawAlbatrossBow(b, o, Type, Alpha, RenderType)
        || TryDrawMisteryHelm(b, o, Type, Alpha, RenderType)
        || TryDrawCharacterServiceCards(b, o, Type, Alpha, RenderType);
}

}
