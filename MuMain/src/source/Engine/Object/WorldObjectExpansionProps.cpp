// Purpose: partition mixed expansion-map prop callbacks into fixed ticks and mesh draws.
// Entry points: TickExpansionProp, DrawExpansionProp.
// Collaborators: world ambient tick, map-dispatch facade and original map managers.
// Invariant: an owned map recipe runs its randomness only on the simulation clock.

#include "Engine/Object/WorldObjectPassClient.h"
#include "Engine/Object/WorldObjectSceneUpdate.h"

namespace
{
void StepIce16(OBJECT* o, BMD* b)
{
    if (o->AnimationFrame >= 19)
    {
        SetAction(o, rand() % 2);
    }
}

void StepIce17(OBJECT* o, BMD* b)
{
    if (o->CurrentAction >= 0 && o->CurrentAction <= 1 && o->AnimationFrame >= 19)
    {
        int iAniIndex = rand() % 100;

        if (iAniIndex < 90)
        {
            if (iAniIndex % 2 == 0)
                SetAction(o, 0);
            else
                SetAction(o, 1);
        }
        else
        {
            if (iAniIndex % 2 == 0)
                SetAction(o, 2);
            else
                SetAction(o, 3);
        }
    }
    else if (o->CurrentAction == 2 && o->AnimationFrame >= 97)
    {
        SetAction(o, rand() % 2);
    }
    else if (o->CurrentAction == 3 && o->AnimationFrame >= 98)
    {
        SetAction(o, rand() % 2);
    }
}

void StepIce19(OBJECT* o, BMD* b)
{
    if (o->CurrentAction == 0)
    {
        vec3_t vRelativePos, vWorldPos, vLight;
        Vector(0, 0, 0, vRelativePos);
        Vector(1.f, 1.f, 1.f, vLight);

        if ((o->AnimationFrame >= 2 && o->AnimationFrame <= 5))
        {
            for (int i = 0; i < b->NumBones; ++i)
            {
                b->TransformPosition(BoneTransform[i], vRelativePos, vWorldPos, false);
                CreateParticle(BITMAP_WATERFALL_5, vWorldPos, o->Angle, vLight, 7);
            }
        }
        else if (o->AnimationFrame >= 11 && o->AnimationFrame <= 12)
        {
            b->TransformPosition(BoneTransform[6], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_5, vWorldPos, o->Angle, vLight, 7);
            b->TransformPosition(BoneTransform[7], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_5, vWorldPos, o->Angle, vLight, 7);
            b->TransformPosition(BoneTransform[8], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_5, vWorldPos, o->Angle, vLight, 7);
        }
        else if (o->AnimationFrame >= 13 && o->AnimationFrame <= 14)
        {
            b->TransformPosition(BoneTransform[9], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_5, vWorldPos, o->Angle, vLight, 7);
            b->TransformPosition(BoneTransform[10], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_5, vWorldPos, o->Angle, vLight, 7);
            b->TransformPosition(BoneTransform[11], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_5, vWorldPos, o->Angle, vLight, 7);
        }
        else if (o->AnimationFrame >= 15 && o->AnimationFrame <= 17)
        {
            for (int i = 12; i < 20; ++i)
            {
                b->TransformPosition(BoneTransform[i], vRelativePos, vWorldPos, false);
                CreateParticle(BITMAP_WATERFALL_5, vWorldPos, o->Angle, vLight, 7);
            }
        }
        else if (o->AnimationFrame >= 19.5f)
        {
            o->CurrentAction = 1;
        }

        for (int i = 0; i < b->NumBones; ++i)
        {
            b->TransformPosition(BoneTransform[i], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_3, vWorldPos, o->Angle, vLight, 8, 1.5f);
        }
    }
    else if (o->CurrentAction == 1)
    {
        if (rand() % 40 == 30)
        {
            o->CurrentAction = 0;
        }
    }
}

void DrawIce20(OBJECT* o, BMD* b)
{
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    b->RenderMesh(1, RENDER_CHROME2 | RENDER_DARK, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, BITMAP_CHROME8);
    b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, BITMAP_CHROME8);
}

void StepIce20(OBJECT* o, BMD* b)
{
    if (o->CurrentAction == 0)
            {
                vec3_t vRelativePos, vWorldPos, vLight;
                Vector(0, 0, 0, vRelativePos);
                Vector(1.f, 1.f, 1.f, vLight);

                // Head.
                b->TransformPosition(BoneTransform[5], vRelativePos, vWorldPos, false);
                CreateParticle(BITMAP_WATERFALL_3, vWorldPos, o->Angle, vLight, 8, 2.f);

                if (o->AnimationFrame <= 8)
                {
                    // Head.
                    b->TransformPosition(BoneTransform[6], vRelativePos, vWorldPos, false);
                    CreateParticle(BITMAP_WATERFALL_3, vWorldPos, o->Angle, vLight, 8, 1.5f);
                    CreateParticle(BITMAP_WATERFALL_5, vWorldPos, o->Angle, vLight, 7, 0.1f);
                }

                if (o->AnimationFrame >= 12)
                {
                    // Side of the mouth.
                    b->TransformPosition(BoneTransform[6], vRelativePos, vWorldPos, false);
                    CreateParticle(BITMAP_WATERFALL_3, vWorldPos, o->Angle, vLight, 8, 2.f);
                    CreateParticle(BITMAP_WATERFALL_5, vWorldPos, o->Angle, vLight, 7, 0.1f);
                }

                if (o->AnimationFrame <= 15)
                {
                    // Wing.
                    b->TransformPosition(BoneTransform[8], vRelativePos, vWorldPos, false);
                    CreateParticle(BITMAP_WATERFALL_3, vWorldPos, o->Angle, vLight, 9, 2.f);
                    CreateParticle(BITMAP_WATERFALL_5, vWorldPos, o->Angle, vLight, 7, 0.1f);

                    b->TransformPosition(BoneTransform[11], vRelativePos, vWorldPos, false);
                    CreateParticle(BITMAP_WATERFALL_3, vWorldPos, o->Angle, vLight, 9, 2.f);
                    CreateParticle(BITMAP_WATERFALL_5, vWorldPos, o->Angle, vLight, 7, 0.1f);
                }

                if (o->AnimationFrame >= 19)
                {
                    o->CurrentAction = 1;
                }
            }
            else if (o->CurrentAction == 1)
            {
                if (rand() % 40 == 25)
                {
                    o->CurrentAction = 0;
                }
            }
}

void StepIce21(OBJECT* o, BMD* b)
{
    // Ice-breaking animation.
    if (o->CurrentAction == 0)
    {
        if (o->AnimationFrame >= 4 && o->AnimationFrame <= 8)
        {
            vec3_t vRelativePos, vWorldPos, vLight;
            Vector(0, 0, 0, vRelativePos);
            Vector(1.f, 1.f, 1.f, vLight);
            // Bone in front of the mouth.
            b->TransformPosition(BoneTransform[7], vRelativePos, vWorldPos, false);
            // Water burst.
            CreateParticle(BITMAP_WATERFALL_3, vWorldPos, o->Angle, vLight, 9, 0.5f);
            CreateParticle(BITMAP_WATERFALL_5, vWorldPos, o->Angle, vLight, 7);

            // 7, 16, 17, 21, 22
            // Smoke plume.
            b->TransformPosition(BoneTransform[7], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_2, vWorldPos, o->Angle, vLight, 5, 1.f);
            b->TransformPosition(BoneTransform[16], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_2, vWorldPos, o->Angle, vLight, 5, 0.5f);
            b->TransformPosition(BoneTransform[17], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_2, vWorldPos, o->Angle, vLight, 5, 0.7f);
            b->TransformPosition(BoneTransform[20], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_2, vWorldPos, o->Angle, vLight, 5, 0.3f);
            b->TransformPosition(BoneTransform[21], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_2, vWorldPos, o->Angle, vLight, 5, 0.3f);
            b->TransformPosition(BoneTransform[22], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_2, vWorldPos, o->Angle, vLight, 5, 0.5f);
            b->TransformPosition(BoneTransform[23], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_2, vWorldPos, o->Angle, vLight, 5, 0.3f);
            b->TransformPosition(BoneTransform[24], vRelativePos, vWorldPos, false);
            CreateParticle(BITMAP_WATERFALL_2, vWorldPos, o->Angle, vLight, 5, 0.3f);
        }

        if (o->AnimationFrame >= 19.f)
        {
            o->CurrentAction = 1;
        }
    }
    else if (o->CurrentAction == 1)
    {
        if (rand() % 40 == 19)
        {
            o->CurrentAction = 0;
        }
    }
}

void DrawDoppel67(OBJECT* o, BMD* b)
{
    b->StreamMesh = 1;
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  (int)WorldTime % 10000 * 0.0001f);
    b->StreamMesh = -1;
    vec3_t light;
    Vector(1.0f, 0.0f, 0.0f, light);
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    VectorCopy(light, b->BodyLight);
    b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, 0.5f, 0, 0.5f, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
}

void DrawDoppel68(OBJECT* o, BMD* b)
{
    b->StreamMesh = 1;
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  (int)WorldTime % 10000 * 0.0001f);
    b->StreamMesh = -1;

    vec3_t light;
    Vector(1.0f, 0.0f, 0.0f, light);
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    VectorCopy(light, b->BodyLight);
    b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, 0.5f, 0, 0.5f, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
}

void StepDoppel67(OBJECT* o, BMD* b)
{
    vec3_t vLightFire, Position, vPos;
                Vector(1.0f, 0.0f, 0.0f, vLightFire);
                Vector(0.0f, 0.0f, 0.0f, vPos);

                b->TransformPosition(BoneTransform[6], vPos, Position, false);
                CreateSprite(BITMAP_LIGHT, Position, o->Scale * 5.0f, vLightFire, o);

                Vector(0.0f, 0.0f, -350.0f, vPos);
                b->TransformPosition(BoneTransform[6], vPos, Position, false);
                CreateSprite(BITMAP_LIGHT, Position, o->Scale * 5.0f, vLightFire, o);

                if (o->AnimationFrame >= 35 && o->AnimationFrame <= 37)
                {
                    o->PKKey = -1;
                }

                if (o->AnimationFrame >= 1 && o->AnimationFrame <= 2 && o->PKKey != 1)
                {
                    o->AnimationFrame = 1;

                    const int roll = rand() % 1000;
                    if (roll < 2)
                    {
                        o->PKKey = 1;
                    }
                    else
                    {
                        o->PKKey = -1;
                    }
                }
                vec3_t p, Pos, Light;
                Vector(0.4f, 0.1f, 0.1f, Light);
                Vector(-150.0f, 0.0f, 0.0f, p);
                b->TransformPosition(BoneTransform[4], p, Pos, false);
                if (o->AnimationFrame >= 35.0f && o->AnimationFrame < 50.0f)
                    CreateParticleFpsChecked(BITMAP_SMOKE, Pos, o->Angle, Light, 24, o->Scale * 1.5f);
}

void StepDoppel68(OBJECT* o, BMD* b)
{
    vec3_t vLightFire, Position, vPos;
                Vector(1.0f, 0.0f, 0.0f, vLightFire);
                Vector(0.0f, 0.0f, 0.0f, vPos);

                b->TransformPosition(BoneTransform[6], vPos, Position, false);
                CreateSprite(BITMAP_LIGHT, Position, o->Scale * 5.0f, vLightFire, o);

                Vector(0.0f, 0.0f, -350.0f, vPos);
                b->TransformPosition(BoneTransform[6], vPos, Position, false);
                CreateSprite(BITMAP_LIGHT, Position, o->Scale * 5.0f, vLightFire, o);

                vec3_t p, Pos, Light;
                Vector(0.3f, 0.1f, 0.1f, Light);
                Vector(rand() % 20 - 30.0f, rand() % 20 - 30.0f, 0.0f, p);
                b->TransformPosition(BoneTransform[4], p, Pos, false);
                if (o->AnimationFrame >= 7.0f && o->AnimationFrame < 13.0f)
                    CreateParticleFpsChecked(BITMAP_SMOKE, Pos, o->Angle, Light, 18, o->Scale * 1.5f);
}

enum class Recipe { None, CryBody, CryEmitter, Karutan, Ice16, Ice17, Ice19, Ice20, Ice21, Doppel67, Doppel68 };

Recipe FindRecipe(int type)
{
    if (M34CryWolf1st::IsCyrWolf1st())
    {
        if (type == 56)
            return Recipe::CryBody;
        if (type == 57 || (type >= 71 && type <= 74) || type == 77 || type == 78)
            return Recipe::CryEmitter;
    }
#ifdef ASG_ADD_MAP_KARUTAN
    if (IsKarutanMap() && type == 66)
        return Recipe::Karutan;
#endif
    if (IsDoppelGanger2() && type == 67)
        return Recipe::Doppel67;
    if (IsDoppelGanger2() && type == 68)
        return Recipe::Doppel68;
    if (!IsIceCity())
        return Recipe::None;
    switch (type)
    {
        case 16: return Recipe::Ice16;
        case 17: return Recipe::Ice17;
        case 19: return Recipe::Ice19;
        case 20: return Recipe::Ice20;
        case 21: return Recipe::Ice21;
        default: return Recipe::None;
    }
}

void StepCryStatue(OBJECT* o)
{
    if (!M34CryWolf1st::IsCryWolf1stMVPStatePeace())
        return;
    const float value = (rand() % 10000) * 0.0001f;
    vec3_t light{value, value, value};
    if (rand_fps_check(3))
        CreateEffect(BITMAP_MAGIC, o->Position, o->Angle, light, 3, o, 4.0f);
}
}

void TickExpansionProp(OBJECT* o, BMD* b)
{
    switch (FindRecipe(o->Type))
    {
        case Recipe::CryBody: StepCryStatue(o); return;
        case Recipe::CryEmitter: M34CryWolf1st::RenderCryWolf1stObjectMesh(o, b, 0); return;
        case Recipe::Karutan:
            if (o->AnimationFrame >= 19)
                SetAction(o, rand_fps_check(10) ? 1 : 0);
            o->m_bRenderAfterCharacter = true;
            return;
        case Recipe::Ice16: StepIce16(o, b); return;
        case Recipe::Ice17: StepIce17(o, b); return;
        case Recipe::Ice19: StepIce19(o, b); return;
        case Recipe::Ice20: StepIce20(o, b); return;
        case Recipe::Ice21: StepIce21(o, b); return;
        case Recipe::Doppel67: StepDoppel67(o, b); return;
        case Recipe::Doppel68: StepDoppel68(o, b); return;
        default: return;
    }
}

bool DrawExpansionProp(OBJECT* o, BMD* b)
{
    switch (FindRecipe(o->Type))
    {
        case Recipe::None: return false;
        case Recipe::CryEmitter:
        case Recipe::Karutan: return true;
        case Recipe::Ice20: DrawIce20(o, b); return true;
        case Recipe::Doppel67: DrawDoppel67(o, b); return true;
        case Recipe::Doppel68: DrawDoppel68(o, b); return true;
        case Recipe::CryBody:
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            return true;
        default:
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            return true;
    }
}


namespace
{
template<class... Types>
bool Among(int type, Types... types)
{
    return ((type == types) || ...);
}
}

bool WorldObject::RequiresAfterPass(int type)
{
    if (M37Kanturu1st::IsKanturu1st() || IsDoppelGanger4())
    {
        if (Among(type, 76, 77, 91, 92, 95, 105))
            return true;
    }
    if (IsDoppelGanger1() || IsDoppelGanger2() || IsDoppelGanger3() || IsDoppelGanger4())
    {
        if (Among(type, 19, 20, 31, 33))
            return true;
    }
    if (IsDoppelGanger1())
        return type == 98;
    if (IsDoppelGanger2())
        return type == 10;
    if (IsDoppelGanger3())
        return type == 38;
    if (IsUnitedMarketPlace())
        return Among(type, 8, 30);
    if (IsIceCity())
        return Among(type, 46, 53, 76);
#ifdef ASG_ADD_MAP_KARUTAN
    if (IsKarutanMap())
        return Among(type, 1, 3, 54, 55, 56, 57, 58, 62, 63, 66, 119);
#endif
    if (gMapManager.IsEmpireGuardian())
        return Among(type, 0, 1, 3, 44, 81);
    switch (gMapManager.WorldActive)
    {
        case WD_38KANTURU_2ND: return Among(type, 8, 10, 31, 33, 35, 36, 59, 76, 80);
        case WD_39KANTURU_3RD: return Among(type, 8, 10, 19, 20, 21, 24, 25, 73);
        case WD_41CHANGEUP3RD_1ST:
        case WD_42CHANGEUP3RD_2ND: return Among(type, 57, 78, 84);
        case WD_51HOME_6TH_CHAR: return Among(type, 2, 53, 55, 78, 79, 89, 110, 125, 128);
        default: return false;
    }
}
