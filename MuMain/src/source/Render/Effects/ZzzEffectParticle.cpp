///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "Render/Effects/VisualChance.h"
#include "EffectPreferences.h"
#include "Families/ParticleMotion.h"
#include "Families/ParticleBirth.h"
#include "EffectPools.h"
#include "EffectStep.h"
#include "OwnerLease.h"
#include "HandAttachment.h"
#include "BillboardStream.h"
#include "Render/Models/BoneManager.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "ZzzEffect.h"
#include "Audio/DSPlaySound.h"
#include "Network/Server/WSclient.h"
#include "World/MapInfra/MapManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Effects/ParticleDrawOrder.h"
#include "Render/Core/RenderConfig.h"
#include "Scenes/MainScene.h"

namespace
{
std::array<Render::Effects::OwnerLease, MAX_PARTICLES> s_ParticleOwner;
struct Anchor
{
    vec3_t position{};
    bool   active{};
};
std::array<Anchor, MAX_PARTICLES> anchors;
}

Render::Effects::OwnerLease& Render::Effects::ParticleLease(int index)
{
    return s_ParticleOwner[index];
}

void Render::Effects::SetHandAnchor(int index, const float* point)
{
    auto& anchor  = anchors[index];
    anchor.active = point != nullptr;
    if (point)
        std::copy_n(point, 3, anchor.position);
}

bool Render::Effects::ReadHandAnchor(int index, float* point)
{
    const auto& anchor = anchors[index];
    if (!anchor.active || s_ParticleOwner[index].epoch != Step::mapGeneration)
        return false;
    std::copy_n(anchor.position, 3, point);
    return true;
}

vec3_t g_vParticleWind     = {0.0f, 0.0f, 0.0f};
vec3_t g_vParticleWindVelo = {0.0f, 0.0f, 0.0f};

int CreateParticleFpsChecked(int Type, vec3_t Position, vec3_t Angle, vec3_t Light, int SubType, float Scale,
                             OBJECT* Owner)
{
    if (Render::Effects::VisualChance(1))
    {
        return CreateParticle(Type, Position, Angle, Light, SubType, Scale, Owner);
    }
    else
    {
        return false;
    }
}

bool InitializeAgAdditionParticle(PARTICLE* particle, vec3_t light)
{
    constexpr int   BaseLifetimes[]   = {33, 27, 38};
    constexpr float RotationOffsets[] = {270.f, 0.f, 135.f};
    constexpr float ScaleFactors[]    = {0.5f, 1.5f, 1.f};
    constexpr int   SubtypeCount      = 3;
    constexpr int   LifetimeVariation = 5;
    constexpr int   RotationVariation = 90;
    constexpr int   ScaleVariation    = 20;
    constexpr float ScaleDivisor      = 50.f;
    constexpr int   GravityVariation  = 16;
    constexpr int   GravityOffset     = 12;
    constexpr float GravityScale      = 0.1f;
    const int       subtype           = particle->SubType;
    if (subtype < 0 || subtype >= SubtypeCount)
    {
        particle->Live = false;
        return false;
    }
    particle->LifeTime = BaseLifetimes[subtype] + rand() % LifetimeVariation;
    particle->Rotation = rand() % RotationVariation + RotationOffsets[subtype];
    particle->Scale =
        (rand() % ScaleVariation + static_cast<float>(ScaleVariation)) / ScaleDivisor * ScaleFactors[subtype];
    particle->Gravity = (rand() % GravityVariation + GravityOffset) * GravityScale;
    particle->Alpha   = 0.f;
    Vector(1.f, 0.f, 0.6f, light);
    VectorCopy(light, particle->TurningForce);
    Vector(0.f, 0.f, 0.f, particle->Light);
    return true;
}

int CreateParticle(int Type, vec3_t Position, vec3_t Angle, vec3_t Light, int SubType, float Scale, OBJECT* Owner)
{
    if (!Render::Effects::EffectsEnabled())
    {
        return false;
    }

    auto       lease          = Render::Effects::OwnerLease::Capture(Owner);
    const bool safeHandFamily = Type == BITMAP_FLARE_RED || Type == BITMAP_SHINY + 2 ||
                                (Type == BITMAP_SHINY + 1 && SubType != 5 && SubType != 99);
    const bool safePositionOnly = Type == BITMAP_SHINY || Type == BITMAP_TRUE_FIRE || Type == BITMAP_TORCH_FIRE ||
                                  Type == BITMAP_SMOKE || (Type == BITMAP_WATERFALL_4 && SubType == 12);
    const bool isExternal = Owner && lease.stamp.kind == Render::Effects::AttachmentKind::External;
    const bool detached   = isExternal && safeHandFamily;
    if (detached || (isExternal && safePositionOnly))
    {
        // Heap/stack world or weapon-link props expose no lifetime token. Retain position only, never a raw pointer.
        Owner = nullptr;
        lease = Render::Effects::OwnerLease::Capture(nullptr);
    }
    if (Owner && (!lease.stamp.live || lease.stamp.kind == Render::Effects::AttachmentKind::Joint ||
                  lease.stamp.kind == Render::Effects::AttachmentKind::Particle))
        return false;

    if (const int i = Render::Effects::Pools::particles.Acquire(Particles, WorldTime); i >= 0)
    {
        PARTICLE* o = &Particles[i];
        if (!o->Live)
        {
            // Input arrays can alias a retired slot: snapshot before clearing old state.
            vec3_t spawnPos, spawnAngle, spawnLight;
            VectorCopy(Position, spawnPos);
            VectorCopy(Angle, spawnAngle);
            VectorCopy(Light, spawnLight);
            Position = spawnPos;
            Angle    = spawnAngle;
            Light    = spawnLight;
            *o       = {};
            Render::Effects::Step::ReferenceTime reference(FPS_ANIMATION_FACTOR, WorldTime, WorldTime);
            o->Live    = true;
            o->Type    = Type;
            o->TexType = Type;
            o->SubType = SubType;

            VectorCopy(Position, o->Position);
            VectorCopy(Position, o->StartPosition);
            VectorCopy(Light, o->Light);
            o->Scale           = Scale;
            o->Gravity         = 0.f;
            o->LifeTime        = 2;
            o->Frame           = 0;
            o->Target          = Owner;
            s_ParticleOwner[i] = lease;
            Render::Effects::SetHandAnchor(i, detached ? Position : nullptr);
            o->Rotation    = 0.f;
            o->bEnableMove = true;
            VectorCopy(Angle, o->Angle);
            Vector(0.f, 0.f, 0.f, o->Velocity);

            vec3_t p;
            float  Matrix[3][4];
            {
                EffectFamilies::ParticleBirth frame{o,     Type,  Position, Angle, Light, SubType,
                                                    Scale, Owner, i,        p,     Matrix};
                if (frame.Dispatch() == EffectFamilies::Outcome::Stop)
                    return -1;
            }
            return i;
        }
    }
    return false;
}

namespace
{
struct ParticleSample
{
    std::uint64_t generation{};
    vec3_t        position{};
    float         rotation{}, scale{};
};
std::array<ParticleSample, MAX_PARTICLES> s_ParticleSamples;
}

static void MoveParticleTick()
{
    if (!Render::Effects::EffectsEnabled())
    {
        return;
    }

    for (int i = 0; i < 2; ++i)
    {
        g_vParticleWindVelo[i] += (rand() % 2001 - 1000) * (0.001f * 0.6f);
        g_vParticleWindVelo[i] = std::max<float>(-.6f, std::min<float>(g_vParticleWindVelo[i], .6f));
    }

    for (int i = 0; i < 2; ++i)
    {
        g_vParticleWind[i] += g_vParticleWindVelo[i];
        g_vParticleWind[i] = std::max<float>(-1.7f, std::min<float>(g_vParticleWind[i], 1.7f));
    }

    for (int i : Render::Effects::Pools::particles.Visit(Particles))
    {
        PARTICLE* o = &Particles[i];

        if (o->Live)
        {
            if (!s_ParticleOwner[i].SyncAndValidate(o->Target))
            {
                o->Live = false;
                continue;
            }
            auto& pool = Render::Effects::Pools::particles;
            if (pool.Born(i) > WorldTime + 1e-5)
                continue;
            Render::Effects::Step::Source source({&o->Live, &pool.Generation(i), pool.Generation(i)});
            auto&                         sample = s_ParticleSamples[i];
            sample.generation                    = pool.Generation(i);
            VectorCopy(o->Position, sample.position);
            sample.rotation = o->Rotation;
            sample.scale    = o->Scale;
            o->LifeTime -= FPS_ANIMATION_FACTOR;
            if (o->LifeTime <= 0)
            {
                o->Live = false;
            }

            vec3_t Position;
            vec3_t TargetPosition;
            vec3_t Light;
            float  Luminosity = 0.0f;
            float  Height;
            float  Matrix[3][4];

            if (o->bEnableMove)
            {
                MovePosition(o->Position, o->Angle, o->Velocity);
            }

            {
                EffectFamilies::ParticleMotion frame{o, i, Position, TargetPosition, Light, Luminosity, Height, Matrix};
                if (frame.Dispatch() == EffectFamilies::Outcome::Stop)
                    continue;
            }
        }
    }
}

void MoveParticles()
{
    using namespace Render::Effects::Step;
    if (!Render::Effects::EffectsEnabled())
    {
        particles.Reset();
        return;
    }
    Run(particles, FPS_ANIMATION_FACTOR, WorldTime, gMapManager.WorldActive, static_cast<int>(SceneFlag),
        MoveParticleTick, [](double now) { Render::Effects::Pools::particles.RebaselineBirths(now); });
}

namespace
{
// Extracted from RenderParticles' loop body. particleIndex is the particle's slot in
// the Particles array: a couple of cases (BITMAP_FIRECRACKER's tail length,
// BITMAP_CLOUD's spin direction) deliberately derive their look from it, so it has to
// travel with the particle rather than being recomputed from a loop counter.
PARTICLE SampleParticle(const PARTICLE* o, int particleIndex)
{
    // Interpolation is presentation-only. Never feed a render pass (including
    // the second water pass) back into a particle's simulation state.
    PARTICLE    draw = *o;
    const auto& prev = s_ParticleSamples[particleIndex];
    if (prev.generation == Render::Effects::Pools::particles.Generation(particleIndex))
    {
        const float t  = Render::Effects::Step::particles.clock.Blend(WorldTime);
        const float dx = o->Position[0] - prev.position[0], dy = o->Position[1] - prev.position[1],
                    dz = o->Position[2] - prev.position[2];
        if (dx * dx + dy * dy + dz * dz < 800.f * 800.f)
        {
            for (int axis = 0; axis < 3; ++axis)
                draw.Position[axis] = prev.position[axis] + (o->Position[axis] - prev.position[axis]) * t;
            draw.Scale    = prev.scale + (o->Scale - prev.scale) * t;
            draw.Rotation = prev.rotation + std::remainder(o->Rotation - prev.rotation, 360.f) * t;
        }
    }
    return draw;
}

void RenderParticle(PARTICLE* o, int particleIndex)
{
    auto draw         = SampleParticle(o, particleIndex);
    o                 = &draw;
    BITMAP_t* pBitmap = Bitmaps.GetTexture(o->TexType);
    if (pBitmap == nullptr)
    {
        return;
    }
    float Width  = pBitmap->Width * o->Scale;
    float Height = pBitmap->Height * o->Scale;
    if (pBitmap->Components == 3)
    {
        EnableAlphaBlend();
    }
    else
    {
        EnableAlphaTest(false);
    }

    if (o->Type == BITMAP_LIGHT && o->SubType == 6)
    {
        EnableDepthTest();
    }
    if (o->Type == BITMAP_EXPLOTION && o->SubType == 5)
    {
        DisableDepthTest();
    }
    int Frame;
    switch (o->Type)
    {
        case BITMAP_WATERFALL_1:
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            break;

        case BITMAP_BUBBLE:
            Frame = o->Frame % 9;
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, 0.f, Frame % 3 * 0.25f + 0.005f,
                         Frame / 3 * 0.25f + 0.005f, 0.25f - 0.01f, 0.25f - 0.01f);
            break;
        case BITMAP_SPOT_WATER:
            RenderSprite(o->TexType, o->Position, Width, Height * 0.125, o->Light, o->Angle[0], 0.f,
                         o->Frame % 8 * 0.125f, 1.f, 0.125f);
            break;

        case BITMAP_SPARK + 2:
            if (o->SubType == 0 || o->SubType == 2 || o->SubType == 3)
            {
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, 0.f, o->Frame % 2 * 0.5f,
                             o->Frame / 2 * 0.5f, 0.5f, 0.5f);
            }
            break;

        case BITMAP_EXPLOTION_MONO:
        case BITMAP_EXPLOTION:
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, 0.f, o->Frame % 4 * 0.25f + 0.005f,
                         o->Frame / 4 * 0.25f + 0.005f, 0.25f - 0.01f, 0.25f - 0.01f);
            break;
        case BITMAP_EXPLOTION + 1:
            RenderSprite(o->TexType, o->Position, Width * 0.25f, Height, o->Light, o->Angle[0], o->Frame % 4 * 0.25f,
                         0.f, 0.25f, 1.f);
            break;
        case BITMAP_SUMMON_SAHAMUTT_EXPLOSION:
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, 0.f, o->Frame % 4 * 0.25f + 0.005f,
                         o->Frame / 4 * 0.25f + 0.005f, 0.25f - 0.01f, 0.25f - 0.01f);
            break;
        case BITMAP_CLUD64: {
            if (o->SubType == 0 || o->SubType == 5 || o->SubType == 11)
            {
                EnableAlphaBlendMinus();
            }

            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
        }
        break;
        case BITMAP_TORCH_FIRE: {
            vec3_t vPos;
            VectorCopy(o->Position, vPos);
            for (int i = 0; i < 3; ++i)
            {
                RenderSprite(o->Type, vPos, Width, Height, o->Light, o->Rotation);
                vPos[2] -= 10.f;
            }
        }
        break;
        case BITMAP_GHOST_CLOUD1:
        case BITMAP_GHOST_CLOUD2: {
            RenderSprite(o->Type, o->Position, Width, Height, o->Light, o->Rotation);
        }
        break;
        case BITMAP_LIGHT + 3: {
            RenderSprite(o->Type, o->Position, Width, Height, o->Light, o->Rotation);
        }
        break;
        case BITMAP_TWINTAIL_WATER: {
            EnableAlphaBlend();
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
        }
        break;
        case BITMAP_SMOKE:
            if (o->SubType == 2 || o->SubType == 5 || o->SubType == 12 || o->SubType == 14 || o->SubType == 15 ||
                o->SubType == 20 || o->SubType == 21 || o->SubType == 29)
                EnableAlphaBlendMinus();
            if (o->SubType == 37 || o->SubType == 38 || o->SubType == 59)
                EnableAlphaBlendMinus();
            if (o->SubType == 6)
            {
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light);
            }
            else
            {
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            }
            break;
        case BITMAP_SMOKE + 1:
        case BITMAP_SMOKE + 4:
            EnableAlphaBlend3();
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            break;
        case BITMAP_ADV_SMOKE + 1:
            if (o->SubType == 2)
            {
                // DXP-08a: GL_TEXTURE_ENV_MODE=GL_ADD is FFP-only state the shader path never
                // read, so this additive glow was silently lost once the VBO/shader path became
                // permanent — ported to PassthroughShader's u_TexCombineAdd uniform (real FFP
                // call kept for the legacy compatibility-profile path).
                if (!g_CoreProfile)
                    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_ADD);
                PassthroughShader::Instance().SetTexCombineAdd(true);
                EnableAlphaBlend3();
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
                if (!g_CoreProfile)
                    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
                PassthroughShader::Instance().SetTexCombineAdd(false);
            }
            else
            {
                EnableAlphaBlend3();
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            }
            break;
        case BITMAP_SMOKE + 3:
            if (o->SubType == 3 || o->SubType == 4)
            {
                EnableAlphaBlendMinus();
            }
            else
            {
                EnableAlphaBlend3();
            }
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            break;
        case BITMAP_LIGHTNING:
            RenderSprite(o->TexType, o->Position, Width * 0.25f, Height, o->Light, o->Angle[0], o->Frame % 4 * 0.25f,
                         0.f, 0.25f, 1.f);
            break;
        case BITMAP_BLOOD + 1:
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, 0.f, o->Frame % 2 * 0.5f,
                         o->Frame / 2 * 0.5f, 0.5f, 0.5f);
            break;
        case BITMAP_CHROME_ENERGY2:
            RenderSprite(o->TexType, o->Position, Width * 0.25f, Height, o->Light, o->Rotation, o->Frame % 4 * 0.25f,
                         0.f, 0.25f, 1.f);
            break;
        case BITMAP_FIRE_CURSEDLICH:
        case BITMAP_FIRE_HIK2_MONO:
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            break;
        case BITMAP_LEAF_TOTEMGOLEM:
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            break;
        case BITMAP_FIRE:
        case BITMAP_FIRE + 2:
        case BITMAP_FIRE + 3:
            if (o->SubType == 17 || o->SubType == 5 || o->SubType == 7 || o->SubType == 8 || o->SubType == 11 ||
                o->SubType == 12 || o->SubType == 13)
            {
                RenderSprite(o->TexType, o->Position, Width * 0.25f, Height, o->Light, o->Rotation,
                             o->Frame % 4 * 0.25f, 0.f, 0.25f, 1.f);
            }
            else if (o->SubType == 18)
            {
                EnableAlphaBlend3();
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            }
            else if (o->SubType == 14 || o->SubType == 15)
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            else
            {
                RenderSprite(o->TexType, o->Position, Width * 0.25f, Height, o->Light, o->Angle[0],
                             o->Frame % 4 * 0.25f, 0.f, 0.25f, 1.f);
            }
            break;
        case BITMAP_FIRECRACKER: {
            int    iCount = particleIndex % 8 + 22;
            vec3_t Position;
            vec3_t Light;
            int    iTemp = o->LifeTime / 4 + o->SubType;
            //int iTemp = 0;
            int iColor       = iTemp / 10;
            int iColorChange = iTemp % 10;
            for (int j = iCount; j >= 0; --j)
            {
                for (int k = 0; k < 3; ++k)
                {
                    Position[k] = o->Position[k] - (float)j * o->Velocity[k] * 0.1f;
                    Light[k]    = (float)(std::min<int>(iCount - j, 10)) *
                                  (o->Light[(k + iColor) % 3] * (10 - iColorChange) +
                                   o->Light[(k + iColor + 1) % 3] * iColorChange) *
                                  ((float)std::min<int>(o->LifeTime, 10) * 0.001f);
                }
                RenderSprite(o->TexType, Position, Width, Height, Light, o->Rotation);
            }
        }
        break;
        case BITMAP_FLARE:
            if (o->SubType == 11)
            {
                Width  = pBitmap->Width * 0.5f * o->Scale;
                Height = pBitmap->Height * 0.4f;

                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            }
            else if (o->SubType != 4)
            {
                if (o->LifeTime != 60)
                    RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            }
            else
            {
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            }
            break;
        case BITMAP_FLARE_BLUE:
            if (o->SubType == 0)
            {
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            }
            else if (o->SubType == 1)
            {
                Width  = pBitmap->Width * 0.2f * o->Scale;
                Height = pBitmap->Height * 0.3f;
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            }
            break;
        case BITMAP_FLARE + 1:
            if (o->SubType == 0)
            {
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            }
            break;
        case BITMAP_LIGHT + 2:
            if (o->SubType == 3 || o->SubType == 4 || o->SubType == 6)  // || o->SubType == 7)
            {
                EnableAlphaBlendMinus();
            }
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            break;
        case BITMAP_MAGIC + 1:
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            break;
        case BITMAP_CLOUD:
            switch (o->SubType)
            {
                case 10:
                case 12:
                case 7:
                case 14:
                case 16:
                    EnableAlphaBlendMinus();
                    break;
                case 0:
                case 8:
                case 3:
                case 18:
                    if ((particleIndex % 2) == 0)
                    {
                        o->Rotation = (WorldTime * 0.02f * o->TurningForce[0]) + o->StartPosition[1];
                    }
                    else
                    {
                        o->Rotation = (WorldTime * (-0.02f) * o->TurningForce[0]) + o->StartPosition[1];
                    }
                    break;
            }
            if (o->SubType == 8 || o->SubType == 9 || o->SubType == 20 || o->SubType == 21)
            {
                vec3_t Light;
                Light[0] = o->Light[0] * o->Alpha;
                Light[1] = o->Light[1] * o->Alpha;
                Light[2] = o->Light[2] * o->Alpha;
                RenderSprite(o->TexType, o->Position, Width, Height, Light, o->Rotation);
            }
            else if (o->SubType == 17)
            {
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            }
            else if (o->SubType == 18)
            {
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            }
            else if (o->SubType == 19)
            {
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            }
            else
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            break;
        case BITMAP_SPARK:
            if (o->SubType == 10)
                EnableAlphaBlendMinus();
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            break;
        case BITMAP_FLAME:
            if (o->SubType == 11)
            {
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            }
            else
            {
                RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            }
            break;
        case BITMAP_CURSEDTEMPLE_EFFECT_MASKER:
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            break;
        case BITMAP_SHINY + 6:
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            RenderSprite(BITMAP_LIGHT, o->Position, Width, Height, o->Light, o->Rotation);
            break;
        case BITMAP_SMOKELINE2: {
            if (o->SubType == 3)
            {
                EnableAlphaBlendMinus();
            }
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
        }
        break;
        case BITMAP_SBUMB: {
            RenderSprite(o->TexType, o->Position, Width * 0.25f, Height, o->Light, 0.0f, o->Frame % 4 * 0.25f + 0.005f,
                         0.0f, 0.25f - 0.01f, 1.0f);
        }
        break;
        case BITMAP_DAMAGE1: {
            vec3_t vLight;
            VectorScale(o->Light, 2.0f, vLight);
            RenderSprite(o->TexType, o->Position, Width, Height, vLight, o->Rotation);
        }
        break;
        case BITMAP_SWORD_EFFECT_MONO: {
            vec3_t vPos;
            VectorCopy(o->Position, vPos);
            vPos[2] += (31.0f * o->Scale);
            RenderSprite(o->TexType, vPos, Width * 0.9f, Height * 1.1f, o->Light, o->Rotation);
        }
        break;
        case BITMAP_DAMAGE2: {
            vec3_t vLight;
            VectorCopy(o->Light, vLight);
            VectorScale(vLight, 1.4f, vLight);
            RenderSprite(o->TexType, o->Position, Width, Height, vLight, o->Rotation);
        }
        break;
        case BITMAP_TRUE_FIRE:
        default:
            RenderSprite(o->TexType, o->Position, Width, Height, o->Light, o->Rotation);
            break;
    }
}

bool ShouldRenderInPass(const PARTICLE* o, BYTE byRenderOneMore)
{
    if (!o->Live || !s_ParticleOwner[o - Particles].Matches(o->Target))
        return false;
    if (byRenderOneMore == 1)
        return o->Position[2] <= 350.f;
    if (byRenderOneMore == 2)
        return o->Position[2] > 300.f;
    return true;
}

// Draw cases that pick their own blend mode instead of keeping the additive default
// RenderParticle() sets before the switch. Their sprites are subtractive or
// alpha-blended, neither of which is order-independent, so they never get reordered.
// Derived by reading every case body in RenderParticle() for a blend-state call; a
// missing entry here would be a real ordering bug, so it is checked by a script-assisted
// sweep rather than by memory, and the switch below must be kept in step with that
// function.
bool DrawCaseOverridesBlend(int type)
{
    switch (type)
    {
        case BITMAP_CLUD64:
        case BITMAP_TWINTAIL_WATER:
        case BITMAP_SMOKE:
        case BITMAP_SMOKE + 1:
        case BITMAP_SMOKE + 3:
        case BITMAP_SMOKE + 4:
        case BITMAP_ADV_SMOKE + 1:
        case BITMAP_FIRE:
        case BITMAP_FIRE + 2:
        case BITMAP_FIRE + 3:
        case BITMAP_LIGHT + 2:
        case BITMAP_CLOUD:
        case BITMAP_SPARK:
        case BITMAP_SMOKELINE2:
            return true;
        default:
            return false;
    }
}

// The two depth-test toggles in RenderParticle() are sticky -- nothing restores the
// previous state, so once one fires every particle drawn after it in the frame inherits
// it. Those particles have to keep their position, and because DrawOrder treats
// non-reorderable entries as barriers, nothing gets moved across them either.
bool DrawTogglesDepthState(const PARTICLE* o)
{
    return (o->Type == BITMAP_LIGHT && o->SubType == 6) || (o->Type == BITMAP_EXPLOTION && o->SubType == 5);
}

bool IsReorderable(const PARTICLE* o)
{
    if (DrawTogglesDepthState(o))
        return false;
    if (DrawCaseOverridesBlend(o->Type))
        return false;

    // Components == 3 is exactly what RenderParticle() tests to choose additive
    // blending (GL_ONE, GL_ONE) over the alpha-tested branch. Additive accumulation is
    // commutative, so those sprites can be permuted freely; alpha-tested ones cannot.
    const BITMAP_t* pBitmap = Bitmaps.GetTexture(o->TexType);
    return pBitmap != nullptr && pBitmap->Components == 3;
}

class ParticleBatch
{
    Render::Effects::BillboardStream stream;
    int                              texture = -1;
    const BITMAP_t*                  bitmap  = nullptr;

public:
    void Submit(int id)
    {
        auto* p = &Particles[id];
        // Whitelist only draws equivalent to the plain full texture quad.
        // Other cases can change UVs, blend state, depth test or side effects.
        const bool plain = p->Type == BITMAP_TRUE_FIRE || p->Type == BITMAP_WATERFALL_1 ||
                           (p->Type == BITMAP_LIGHT && p->SubType != 6);
        if (!plain)
        {
            stream.Close();
            texture = -1;
            RenderParticle(p, id);
            return;
        }
        if (texture != p->TexType || !bitmap)
        {
            stream.Close();
            texture = p->TexType;
            bitmap  = Bitmaps.GetTexture(texture);
            if (!bitmap)
                return;
            if (bitmap->Components == 3)
                EnableAlphaBlend();
            else
                EnableAlphaTest(false);
            stream.Begin(texture);
        }
        const auto draw        = SampleParticle(p, id);
        const bool opaqueAlpha = bitmap->Components == 3 || texture == BITMAP_BLOOD + 1 || texture == BITMAP_FONT_HIT;
        stream.Emit(draw.Position, bitmap->Width * draw.Scale, bitmap->Height * draw.Scale, draw.Rotation, draw.Light,
                    opaqueAlpha ? 1.f : draw.Light[0]);
    }
};

void RenderParticlesInSlotOrder(BYTE byRenderOneMore)
{
    ParticleBatch batch;
    for (int i : Render::Effects::Pools::particles.Visit(Particles))
    {
        PARTICLE* o = &Particles[i];
        if (!ShouldRenderInPass(o, byRenderOneMore))
            continue;

        batch.Submit(i);
    }
}

void RenderParticlesGroupedByTexture(BYTE byRenderOneMore)
{
    // File-scope rather than a local: MAX_PARTICLES entries is far too much to put on
    // the stack, and this only ever runs on the main render thread.
    static Render::Effects::DrawOrder::Entry s_DrawOrder[MAX_PARTICLES];

    size_t count = 0;
    for (int i : Render::Effects::Pools::particles.Visit(Particles))
    {
        PARTICLE* o = &Particles[i];
        if (!ShouldRenderInPass(o, byRenderOneMore))
            continue;

        s_DrawOrder[count].particleIndex = i;
        s_DrawOrder[count].textureKey    = o->TexType;
        s_DrawOrder[count].reorderable   = IsReorderable(o);
        count++;
    }

    Render::Effects::DrawOrder::GroupByTexture(s_DrawOrder, count);

    ParticleBatch batch;
    for (size_t entry = 0; entry < count; entry++)
    {
        const int particleIndex = s_DrawOrder[entry].particleIndex;
        batch.Submit(particleIndex);
    }
}
}

void RenderParticles(BYTE byRenderOneMore)
{
    if (!Render::Effects::EffectsEnabled())
    {
        return;
    }
    if (IsParticlesDisabledDebug())  // DXP-23 diagnostic
    {
        return;
    }

    if (g_SortParticleDraws)
    {
        RenderParticlesGroupedByTexture(byRenderOneMore);
        return;
    }

    RenderParticlesInSlotOrder(byRenderOneMore);
}