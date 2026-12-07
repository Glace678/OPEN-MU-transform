// Purpose: Ordered base and rarity material dispatch.
// Entry points: RenderPartObjectBody and the two tint passes.
// Collaborators: equipment and part-material families.
// Invariant: matching is ordered and each pass restores shared lighting.

#include "Engine/Object/PartMaterialClient.h"
#include "Engine/Object/PartMaterialClock.h"
#include "Engine/Object/PartMaterialPasses.h"

void RenderPartObjectBody(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    const PartMaterial::ScopedMaterialState restoreDrawState(*b);
    if (PartMaterial::DrawClassicFamily(b, o, Type, Alpha, RenderType)
        || PartMaterial::DrawConsumablesFamily(b, o, Type, Alpha, RenderType)
        || PartMaterial::DrawHeroesFamily(b, o, Type, Alpha, RenderType)
        || PartMaterial::DrawSiegeFamily(b, o, Type, Alpha, RenderType)
        || PartMaterial::DrawArtifactsFamily(b, o, Type, Alpha, RenderType))
        return;
    b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
}

namespace
{
bool DrawPrimaryTintSpecialWeapons(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    auto drawBlendMesh = o->BlendMesh;
    if (Type == MODEL_LEGENDARY_STAFF)
    {
        b->RenderBody(RenderType, Alpha, drawBlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      1, Texture);
        return true;
    }
    if (Type == MODEL_KNIGHT_BLADE)
    {
        b->RenderBody(RenderType, Alpha, drawBlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      1, Texture);
        return true;
    }
    if (Type == MODEL_DARK_REIGN_BLADE)
    {
        b->RenderBody(RenderType, Alpha, drawBlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      0, Texture);
        return true;
    }
    if (Type == MODEL_RUNE_BLADE || Type == MODEL_DRAGON_SPEAR || Type == MODEL_ELEMENTAL_MACE ||
             Type == MODEL_ELEMENTAL_SHIELD)
    {
        b->RenderBody(RenderType, Alpha, drawBlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      Type == MODEL_ELEMENTAL_MACE ? 2 : o->HiddenMesh, Texture);
        return true;
    }
    if (Type >= MODEL_BATTLE_SCEPTER && Type <= MODEL_DIVINE_SCEPTER_OF_ARCHANGEL)
    {
        b->RenderBody(RenderType, Alpha, drawBlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh, Texture);
        return true;
    }
    if (Type == MODEL_FLAMBERGE)
    {
        b->RenderBody(RenderType, Alpha, drawBlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      5);
        return true;
    }
    if (Type == MODEL_SWORD_BREAKER)
    {
        b->RenderMesh(0, RenderType, o->Alpha, drawBlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_IMPERIAL_SWORD)
    {
        b->RenderMesh(2, RenderType, o->Alpha, drawBlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_DEADLY_STAFF)
    {
        b->RenderBody(RenderType, Alpha, drawBlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      -1, Texture);
        drawBlendMesh = 1;
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderMesh(1, RenderType, o->Alpha, drawBlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_STAFF + 32)
    {
        b->RenderMesh(1, RenderType, o->Alpha, drawBlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool DrawPrimaryTintShieldsAndClassicHelms(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (Type == MODEL_FROST_BARRIER)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_GUARDIAN_SHILED)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_SERAPHIM_HELM)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_FAITH_HELM)
    {
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_HELM + 53)
    {
        b->RenderMesh(2, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_CROSS_SHIELD)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_BEUROBA)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool DrawPrimaryTintWandsAndMonkEquipment(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (Type == MODEL_CHROMATIC_STAFF)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_RAVEN_STICK)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_STRYKER_SCEPTER)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_AIR_LYN_BOW)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type >= MODEL_SACRED_GLOVE && Type <= MODEL_PHOENIX_SOUL_STAR)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_SACRED_HELM || Type == MODEL_STORM_HARD_HELM)
    {
        ::glColor3fv(b->BodyLight);
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PIERCING_HELM)
    {
        ::glColor3fv(b->BodyLight);
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool DrawPrimaryTintMonkArmor(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (Type == MODEL_SACRED_ARMOR)
    {
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_STORM_HARD_ARMOR)
    {
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PIERCING_ARMOR)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PHOENIX_SOUL_HELMET)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PHOENIX_SOUL_ARMOR)
    {
        b->RenderMesh(2, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_ARMORINVEN_74)
    {
        if (RenderType & RENDER_METAL)
        {
            b->RenderMesh(0, RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(0, RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        b->RenderMesh(0, RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PHOENIX_SOUL_BOOTS)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

void DrawPrimaryTintGeometry(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (DrawPrimaryTintSpecialWeapons(b, o, Type, Alpha, RenderType, Texture))
        return;
    if (DrawPrimaryTintShieldsAndClassicHelms(b, o, Type, Alpha, RenderType, Texture))
        return;
    if (DrawPrimaryTintWandsAndMonkEquipment(b, o, Type, Alpha, RenderType, Texture))
        return;
    if (DrawPrimaryTintMonkArmor(b, o, Type, Alpha, RenderType, Texture))
        return;

    b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  -1, Texture);
}
} // namespace

void RenderPartObjectBodyColor(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, float Bright, int Texture,
                               int iMonsterIndex)
{
    const PartMaterial::ScopedMaterialState restoreDrawState(*b);
    if (Type >= MODEL_HELM_MONK && Type <= MODEL_BOOTS_MONK + MODEL_ITEM_COMMONCNT_RAGEFIGHTER)
        Type = g_CMonkSystem.OrginalTypeCommonItemMonk(Type);
    if ((RenderType & RENDER_LIGHTMAP) == RENDER_LIGHTMAP)
    {
        Vector(1.f, 1.f, 1.f, b->BodyLight);
    }
    else if (Type == MODEL_DRAKAN)
    {
        if (RenderType & RENDER_EXTRA)
        {
            RenderType -= RENDER_EXTRA;
            Vector(1.f, 0.1f, 0.1f, b->BodyLight);
        }
        else
        {
            Vector(0.2f, 0.2f, 0.8f, b->BodyLight);
            //Vector(1.0f,0.5f,0.0f,b->BodyLight);
        }
    }
    else if (iMonsterIndex >= 493 && iMonsterIndex <= 502)
    {
        if (iMonsterIndex == 495)
        {
            Vector(1.0f, 0.8f, 0.0f, b->BodyLight);
        }
        else if (iMonsterIndex == 496)
        {
            Vector(1.0f, 0.6f, 0.0f, b->BodyLight);
        }
        else if (iMonsterIndex == 499)
        {
            Vector(1.0f, 0.5f, 0.0f, b->BodyLight);
        }
        else if (iMonsterIndex == 501)
        {
            Vector(1.0f, 0.5f, 0.0f, b->BodyLight);
        }
        else
        {
            Vector(1.f, 0.6f, 0.1f, b->BodyLight);
        }
    }
    else
    {
        PartObjectColor(Type, Alpha, Bright, b->BodyLight, (RenderType & RENDER_EXTRA) ? true : false);
    }


    DrawPrimaryTintGeometry(b, o, Type, Alpha, RenderType, Texture);

}


namespace
{
bool DrawSecondaryTintSpecialWeapons(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (Type == MODEL_LEGENDARY_STAFF)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      1, Texture);
        return true;
    }
    if (Type == MODEL_KNIGHT_BLADE)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      1, Texture);
        return true;
    }
    if (Type == MODEL_DARK_REIGN_BLADE)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      0, Texture);
        return true;
    }
    if (Type == MODEL_GRAND_SOUL_SHIELD || Type == MODEL_ELEMENTAL_SHIELD)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      -1, Texture);
        return true;
    }
    if (Type == MODEL_ILLUSION_SORCERER_COVENANT)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      1, Texture);
        return true;
    }
    if (Type == MODEL_POTION + 64)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      0, Texture);
        return true;
    }
    if (Type == MODEL_FLAMBERGE)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      5, Texture);
        return true;
    }
    return false;
}

bool DrawSecondaryTintShieldsAndClassicHelms(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (Type == MODEL_FROST_BARRIER)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_SERAPHIM_HELM)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_FAITH_HELM)
    {
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_HELM + 53)
    {
        b->RenderMesh(2, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type >= MODEL_SACRED_GLOVE && Type <= MODEL_PHOENIX_SOUL_STAR)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_SACRED_HELM || Type == MODEL_STORM_HARD_HELM)
    {
        ::glColor3fv(b->BodyLight);
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PIERCING_HELM)
    {
        ::glColor3fv(b->BodyLight);
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool DrawSecondaryTintWandsAndMonkEquipment(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (Type == MODEL_SACRED_ARMOR)
    {
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_STORM_HARD_ARMOR)
    {
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PIERCING_ARMOR)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PHOENIX_SOUL_HELMET)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PHOENIX_SOUL_ARMOR)
    {
        b->RenderMesh(2, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_ARMORINVEN_74)
    {
        b->RenderMesh(0, RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PHOENIX_SOUL_BOOTS)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

void DrawSecondaryTintGeometry(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (DrawSecondaryTintSpecialWeapons(b, o, Type, Alpha, RenderType, Texture))
        return;
    if (DrawSecondaryTintShieldsAndClassicHelms(b, o, Type, Alpha, RenderType, Texture))
        return;
    if (DrawSecondaryTintWandsAndMonkEquipment(b, o, Type, Alpha, RenderType, Texture))
        return;

    b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  -1, Texture);
}
} // namespace

void RenderPartObjectBodyColor2(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, float Bright, int Texture)
{
    const PartMaterial::ScopedMaterialState restoreDrawState(*b);
    if (Type >= MODEL_HELM_MONK && Type <= MODEL_BOOTS_MONK + MODEL_ITEM_COMMONCNT_RAGEFIGHTER)
        Type = g_CMonkSystem.OrginalTypeCommonItemMonk(Type);

    if ((RenderType & RENDER_LIGHTMAP) == RENDER_LIGHTMAP)
    {
        Vector(1.f, 1.f, 1.f, b->BodyLight);
    }
    else if ((RenderType & RENDER_CHROME3) == RENDER_CHROME3)
    {
        PartObjectColor3(Type, Alpha, Bright, b->BodyLight, (RenderType & RENDER_EXTRA) ? true : false);
    }
    else
    {
        PartObjectColor2(Type, Alpha, Bright, b->BodyLight, (RenderType & RENDER_EXTRA) ? true : false);
    }
    DrawSecondaryTintGeometry(b, o, Type, Alpha, RenderType, Texture);
}
