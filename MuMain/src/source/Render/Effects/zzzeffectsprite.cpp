///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "EffectPreferences.h"
#include "EffectPools.h"
#include "EffectStep.h"
#include "BillboardStream.h"
#include "JointTrail.h"
#include "SpritePass.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "ZzzEffect.h"
#include "Audio/DSPlaySound.h"
#include "Network/Server/WSclient.h"
#include "UI/NewUI/NewUISystem.h"
#include "Scenes/MainScene.h"

#include <algorithm>

namespace
{
void RenderNonCommutativeSprite(OBJECT& sprite)
{
    namespace SpritePass   = Render::Effects::SpritePass;
    const bool depthMasked = SpritePass::NeedsDepthMaskedAlphaTest(sprite.Type, sprite.SubType, BITMAP_FORMATION_MARK);
    SpritePass::ScopedDepthMaskAlphaTest depthMaskGuard(
        depthMasked, []() { EnableAlphaTest(); }, []() { DisableDepthMask(); });
    if (!depthMasked)
    {
        if (sprite.SubType == 1)
            EnableAlphaBlendMinus();
        else if (sprite.SubType == 3)
            EnableAlphaBlend2();
    }
    RenderSprite(&sprite, sprite.Owner);
}
}  // namespace

OBJECT Sprites[MAX_SPRITES];

int CreateSprite(int Type, vec3_t Position, float Scale, vec3_t Light, OBJECT* Owner, float Rotation, int SubType)
{
    if (!Render::Effects::EffectsEnabled())
    {
        return false;
    }

    if (Render::Effects::Step::Record(Render::Effects::Step::Kind::Sprite, Type, SubType, Scale, Rotation, Position, Light))
        return false;
    if (const int i = Render::Effects::Pools::sprites.Acquire(Sprites, WorldTime); i >= 0)
    {
        OBJECT* o = &Sprites[i];
        if (!o->Live)
        {
            o->Visible        = true;
            o->Live           = true;
            o->Type           = Type;
            o->SubType        = SubType;
            o->Owner          = Owner;
            o->AnimationFrame = 1.f;
            o->Scale          = Scale;
            o->Angle[2]       = Rotation;
            VectorCopy(Position, o->Position);
            VectorCopy(Position, o->StartPosition);
            VectorCopy(Light, o->Light);
            return i;
        }
    }
    return false;
}

void RenderSprite(OBJECT* o, OBJECT* Owner)
{
    float Scale = o->AnimationFrame * o->Scale;

    BITMAP_t* pBitmap = Bitmaps.GetTexture(o->Type);
    if (pBitmap == nullptr)
    {
        return;
    }
    float Width  = pBitmap->Width * Scale;
    float Height = pBitmap->Height * Scale;

    if (o->Type == BITMAP_FORMATION_MARK)
    {
        float u = 0.0f, v = 0.0f, uw, vw;
        uw = 0.33f;
        vw = 0.33f;
        switch (o->SubType)
        {
            case 0:
                u = 0.f;
                v = 0.f;
                break;

            case 1:
                u = 0.33f;
                v = 0.f;
                break;

            case 2:
                u = 0.66f;
                v = 0.f;
                break;

            case 3:
                u = 0.f;
                v = 0.33f;
                break;

            case 4:
                u = 0.33f;
                v = 0.33f;
                break;

            case 5:
                u = 0.66f;
                v = 0.33f;
                break;

            case 6:
                u = 0.f;
                v = 0.66f;
                break;

            case 7:
                u = 0.33f;
                v = 0.66f;
                break;
        }

        RenderSprite(o->Type, o->Position, 64, 64, o->Light, o->Angle[2], u, v, uw, vw);
    }
    else
    {
        RenderSprite(o->Type, o->Position, Width, Height, o->Light, o->Angle[2]);
    }
}

void MoveSprites()
{
    Render::Effects::SpritePass::AdvanceSprites(Sprites, Render::Effects::Pools::sprites, FPS_ANIMATION_FACTOR);
}

void RetireSprites()
{
    Render::Effects::SpritePass::RetireSprites(Sprites, Render::Effects::Pools::sprites);
}

void RenderSprites(BYTE byRenderOneMore)
{
    using namespace Render::Effects;
    const bool suppress = !g_pOption->GetRenderAllEffects() || IsSpritesDisabledDebug();
    std::array<JointTrail::Draw, MAX_SPRITES> order;
    const int count = SpritePass::BuildDrawOrder(Sprites, Pools::sprites, byRenderOneMore, BITMAP_FORMATION_MARK,
                                                 suppress, order.data());
    if (count == 0)
    {
        return;
    }

    BillboardStream stream;
    int             texture = -1;
    const BITMAP_t* bitmap  = nullptr;
    for (int k = 0; k < count; ++k)
    {
        auto& p = Sprites[order[k].index];
        if (!order[k].commutative)
        {
            stream.Close();
            texture = -1;
            RenderNonCommutativeSprite(p);
            continue;
        }
        if (texture != p.Type || !bitmap)
        {
            stream.Close();
            texture = p.Type;
            bitmap  = Bitmaps.GetTexture(texture);
            EnableAlphaBlend();
            if (bitmap)
                stream.Begin(texture);
        }
        if (bitmap)
        {
            const float scale = p.AnimationFrame * p.Scale;
            const bool  opaqueAlpha =
                bitmap->Components == 3 || texture == BITMAP_BLOOD + 1 || texture == BITMAP_FONT_HIT;
            const float alpha = opaqueAlpha ? 1.f : p.Light[0];
            stream.Emit(p.Position, bitmap->Width * scale, bitmap->Height * scale, p.Angle[2], p.Light, alpha);
        }
    }
}

void CheckSprites()
{
    if (!g_pOption->GetRenderAllEffects())
    {
        return;
    }

    for (int i : Render::Effects::Pools::sprites.Visit(Sprites))
    {
        OBJECT* o = &Sprites[i];
        if (o->Live)
        {
            o->Visible = true;
        }
    }
}