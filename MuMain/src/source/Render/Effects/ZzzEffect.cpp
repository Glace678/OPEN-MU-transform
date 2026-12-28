///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "Render/Effects/VisualChance.h"
#include "Families/ModelMotion.h"
#include "Families/ModelBirth.h"
#include "EffectPools.h"
#include "EffectStep.h"
#include "OwnerLease.h"
#include "EffectPresentation.h"
#include "ModelPresentation.h"
#include "TickEmissions.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "ZzzEffect.h"
#include "Render/Effects/EffectRegistry.h"
#include "Audio/DSPlaySound.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInterface.h"
#include "Scenes/MainScene.h"

PARTICLE Particles[MAX_PARTICLES];
#ifdef DEVIAS_XMAS_EVENT
PARTICLE Leaves[MAX_LEAVES_DOUBLE];
#else   // DEVIAS_XMAS_EVENT
PARTICLE Leaves[MAX_LEAVES];
#endif  // DEVIAS_XMAS_EVENT
JOINT Joints[MAX_JOINTS];

BYTE g_byUpperBoneLocation[7] = {25, 26, 27, 20, 34, 35, 36};

OBJECT Effects[MAX_EFFECTS];

namespace
{
std::array<std::uint64_t, MAX_SKILL_EFFECTS>                                     s_SkillGeneration{};
std::array<double, MAX_SKILL_EFFECTS>                                            s_SkillBirth{};
std::array<Render::Effects::EffectPresentation, MAX_EFFECTS + MAX_SKILL_EFFECTS> s_Presentation;
std::array<Render::Effects::OwnerLease, MAX_EFFECTS>                             s_EffectOwner;
std::array<Render::Effects::OwnerLease, MAX_SKILL_EFFECTS>                       s_SkillOwner;

}

const std::uint64_t& Render::Effects::SkillSlotGeneration(int i)
{
    return s_SkillGeneration[i];
}

void Render::Effects::NoteSkillBirth(int i, double now)
{
    ++s_SkillGeneration[i];
    s_SkillBirth[i] = now;
}

bool Render::Effects::SampleEffectDraw(int index, double time, OBJECT& output)
{
    if (index < 0 || index >= MAX_EFFECTS + MAX_SKILL_EFFECTS)
        return false;
    const bool  ordinary = index < MAX_EFFECTS;
    const int   skill    = index - MAX_EFFECTS;
    const auto& slot     = ordinary ? ::Effects[index] : *g_SkillEffects.GetEffect(skill);
    const auto& lease    = ordinary ? s_EffectOwner[index] : s_SkillOwner[skill];
    if (!slot.Live || !lease.Matches(slot.Owner))
        return false;
    const auto generation = ordinary ? Pools::effects.Generation(index) : s_SkillGeneration[skill];
    CopyModelForDraw(output, slot);
    s_Presentation[index].Sample(output, generation, Step::mapGeneration, Step::effects.clock.Blend(time));
    return true;
}

OBJECT* Render::Effects::LinkedEffectOwner(OBJECT* effect)
{
    const int slot = SlotIndex(effect, ::Effects, sizeof(OBJECT), MAX_EFFECTS);
    if (slot >= 0)
        return s_EffectOwner[slot].ResolveSecondary(effect->Owner);
    const int skill = SlotIndex(effect, g_SkillEffects.GetEffect(0), sizeof(OBJECT), MAX_SKILL_EFFECTS);
    return skill >= 0 ? s_SkillOwner[skill].ResolveSecondary(effect->Owner) : nullptr;
}

namespace
{
struct ModelSlot
{
    OBJECT*                      object;
    Render::Effects::OwnerLease* lease;
};
ModelSlot AcquireModelSlot(bool skill)
{
    if (!skill)
    {
        const int id = Render::Effects::Pools::effects.Acquire(Effects, WorldTime);
        return id >= 0 ? ModelSlot{&Effects[id], &s_EffectOwner[id]} : ModelSlot{};
    }
    for (int i = 0; i < g_SkillEffects.GetSize(); ++i)
    {
        OBJECT* slot = g_SkillEffects.GetEffect(i);
        if (slot->Live)
            continue;
        Render::Effects::NoteSkillBirth(i, WorldTime);
        return {slot, &s_SkillOwner[i]};
    }
    return {};
}
}

bool BindEffectOwner(OBJECT* effect, OBJECT* owner)
{
    using Render::Effects::SlotIndex;
    const int slot  = SlotIndex(effect, Effects, sizeof(OBJECT), MAX_EFFECTS);
    const int skill = SlotIndex(effect, g_SkillEffects.GetEffect(0), sizeof(OBJECT), MAX_SKILL_EFFECTS);
    if (slot < 0 && skill < 0)
        return false;
    auto& lease = slot >= 0 ? s_EffectOwner[slot] : s_SkillOwner[skill];
    if (!lease.SyncAndValidate(owner))
    {
        effect->Live = false;
        return false;
    }
    effect->Owner = owner;
    return true;
}

void Render::Effects::Step::Replay(const Command& c)
{
    vec3_t pos   = {c.position[0], c.position[1], c.position[2]};
    vec3_t light = {c.color[0], c.color[1], c.color[2]};
    switch (c.kind)
    {
        // The sprite renderer uses position, not the source owner's lifetime.
        case Kind::Sprite:
            CreateSprite(c.typeOrRange, pos, c.scale, light, nullptr, c.rotation, c.subtype);
            break;
        case Kind::AddLight:
            AddTerrainLight(pos[0], pos[1], light, c.typeOrRange, PrimaryTerrainLight);
            break;
        case Kind::SetLight:
            SetTerrainLight(pos[0], pos[1], light, c.typeOrRange, PrimaryTerrainLight);
            break;
        case Kind::ClipLight:
            AddTerrainLightClip(pos[0], pos[1], light, c.typeOrRange, PrimaryTerrainLight);
            break;
    }
}

bool CheckCharacterRange(OBJECT* so, float Range, short PKKey, BYTE Kind = 0)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;

        if (!o->Live || (Kind != 0 && Kind == o->Kind))
            continue;

        if (so->Owner != o)
        {
            float dx       = so->Position[0] - o->Position[0];
            float dy       = so->Position[1] - o->Position[1];
            float Distance = sqrtf(dx * dx + dy * dy);

            if (o->Live && o->Visible && (c != Hero || (Kind == KIND_MONSTER)) && c->Dead == 0 && Distance <= Range)
            {
                return true;
            }
        }
    }
    return false;
}

bool AttackCharacterRange(int Index, vec3_t Position, float Range, BYTE Serial, short PKKey, WORD SkillSerialNum)
{
    return false;  // we don't send this packet anymore
}

void CreateHealing(OBJECT* o)
{
    vec3_t Angle, p, Position;
    float  Matrix[3][4];
    Vector(0.f, -200.f, 0.f, p);
    for (int j = 0; j < 3; j++)
    {
        Vector((float)(rand() % 90), 0.f, (float)(rand() % 360), Angle);
        AngleMatrix(Angle, Matrix);
        VectorRotate(p, Matrix, Position);
        VectorSubtract(o->Position, Position, Position);
        Position[2] += 120.f;
        if (o->SubType == 5)
        {
            CreateJoint(BITMAP_JOINT_HEALING, Position, o->Position, Angle, 11, o->Owner, 5.f);
        }
        else
        {
            CreateJoint(BITMAP_JOINT_HEALING, Position, o->Position, Angle, o->SubType, o->Owner, 5.f);
        }
    }
}

void CreateForce(OBJECT* o, vec3_t Pos)
{
    vec3_t Angle, p, Position;
    float  Matrix[3][4];
    Vector(0.f, -500.f, 0.f, p);
    for (int j = 0; j < 3; j++)
    {
        Vector((float)(rand() % 90), 0.f, (float)(rand() % 360), Angle);
        AngleMatrix(Angle, Matrix);
        VectorRotate(p, Matrix, Position);
        VectorSubtract(Pos, Position, Position);
        Position[2] += 120.f;
        CreateJoint(BITMAP_JOINT_HEALING, Position, Pos, Angle, 8, o, 10.f);
    }
}

void EffectDestructor(OBJECT* o)
{
    switch (o->Type)
    {
        case MODEL_EFFECT_FLAME_STRIKE:
            RemoveObjectBlurs(o, 1);
            RemoveObjectBlurs(o, 2);
            RemoveObjectBlurs(o, 3);
            break;
        case MODEL_SUMMONER_SUMMON_LAGUL:
            for (int i = 48; i <= 53; ++i)
            {
                DeleteJoint(BITMAP_JOINT_ENERGY, o, i);
            }
            break;
    }

    o->Live  = false;
    o->Owner = NULL;
}

void TerminateOwnerEffectObject(int iOwnerObjectType)
{
    if (iOwnerObjectType < 0)
    {
        return;
    }

    for (int i : Render::Effects::Pools::effects.Visit(Effects))
    {
        OBJECT* o = &Effects[i];

        if (!o->Owner || o->Type != MODEL_AIR_FORCE)
            continue;
        if (!s_EffectOwner[i].SyncAndValidate(o->Owner) || o->Owner->Type == iOwnerObjectType)
            BindEffectOwner(o, nullptr);
    }
}

bool DeleteEffect(int Type, OBJECT* Owner, int iSubType)
{
    bool bDelete = false;
    for (int i : Render::Effects::Pools::effects.Visit(Effects))
    {
        OBJECT* o = &Effects[i];
        if (!o->Live || o->Type != Type || (iSubType != -1 && iSubType != o->SubType) || o->Owner != Owner)
            continue;
        EffectDestructor(o);
        bDelete = true;
    }

    if (bDelete == false)
    {
        bDelete = g_SkillEffects.DeleteEffect(Type, Owner, iSubType);
    }

    return bDelete;
}

void DeleteEffect(int efftype)
{
    for (int i : Render::Effects::Pools::effects.Visit(Effects))
    {
        OBJECT* o = &Effects[i];
        if (o->Live && o->Type == efftype)
        {
            EffectDestructor(o);
        }
    }

    g_SkillEffects.DeleteEffect(efftype);
}

bool DeleteParticle(int iType)
{
    if (!g_pOption->GetRenderAllEffects())
    {
        return false;
    }

    for (int i : Render::Effects::Pools::particles.Visit(Particles))
    {
        PARTICLE* o = &Particles[i];
        if (o->Live && o->Type == iType)
        {
            o->Live   = false;
            o->Target = NULL;
            return true;
        }
    }

    return false;
}

bool SearchEffect(int iType, OBJECT* pOwner, int iSubType)
{
    for (int i : Render::Effects::Pools::effects.Visit(Effects))
    {
        OBJECT* o = &Effects[i];
        if (o->Live && o->Type == iType && o->Owner == pOwner)
        {
            if (iSubType == -1 || o->SubType == iSubType)
            {
                return true;
            }
        }
    }

    return g_SkillEffects.SearchEffect(iType, pOwner, iSubType);
    return false;
}

BOOL FindSameEffectOfSameOwner(int iType, OBJECT* pOwner)
{
    for (int i : Render::Effects::Pools::effects.Visit(Effects))
    {
        OBJECT* o = &Effects[i];
        if (o->Live)
        {
            if (o->Type == iType && o->Owner == pOwner)
            {
                return (TRUE);
            }
        }
    }

    return g_SkillEffects.FindSameEffectOfSameOwner(iType, pOwner);
    return (FALSE);
}

void CheckTargetRange(OBJECT* o)
{
    OBJECT* to = o->Owner;
    if (to != NULL && to->Live && to->Visible)
    {
        float dx    = o->Position[0] - to->Position[0];
        float dy    = o->Position[1] - to->Position[1];
        float Range = sqrtf(dx * dx + dy * dy);
        if (Range <= 100.f)
        {
            o->LifeTime = 1;
            vec3_t Light;
            Vector(1.f, 1.f, 1.f, Light);
            switch (o->Type)
            {
                case MODEL_ARROW:
                case MODEL_ARROW_STEEL:
                case MODEL_ARROW_THUNDER:
                case MODEL_ARROW_LASER:
                case MODEL_ARROW_V:
                case MODEL_ARROW_SAW:
                case MODEL_ARROW_NATURE:
                case MODEL_ARROW_WING:
                case MODEL_ARROW_BOMB:
                case MODEL_LACEARROW:
                case MODEL_DARK_SCREAM:
                case MODEL_DARK_SCREAM_FIRE:
                case MODEL_ARROW_SPARK:
                case MODEL_ARROW_RING:
                case MODEL_ARROW_TANKER:
                case MODEL_ARROW_DARKSTINGER:
                case MODEL_ARROW_GAMBLE:
                    break;
                case MODEL_FIRE:
                    if (o->SubType == 1)
                    {
                        for (int j = 0; j < 2; j++)
                            CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, o->Light);
                    }
                    break;

                case BITMAP_ENERGY:
                    CreateParticleFpsChecked(BITMAP_SPARK + 1, o->Position, o->Angle, Light, 1, 6.f);
                    break;

                case MODEL_LIGHTNING_ORB: {
                    CreateEffectFpsChecked(MODEL_LIGHTNING_ORB, o->Position, o->Angle, o->Light, 1);
                }
                break;

                case MODEL_SNOW1: {
                    for (int j = 0; j < 2; j++)
                    {
                        CreateEffectFpsChecked(MODEL_SNOW2 + rand() % 2, o->Position, o->Angle, o->Light);
                        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light);
                    }
                    PlayBuffer(SOUND_BREAK01);
                }
                break;
                case MODEL_WOOSISTONE:
                    if (Range <= 30.f)
                    {
                        for (int j = 0; j < 20; j++)
                        {
                            CreateEffectFpsChecked(MODEL_WOOSISTONE, o->Position, o->Angle, o->Light, 1);
                            CreateParticleFpsChecked(BITMAP_FIRE, o->Position, o->Angle, o->Light, 0, 1, o);
                        }
                        PlayBuffer(SOUND_BREAK01);
                    }
                    else
                    {
                        o->LifeTime = 100;
                    }
                    break;
            }
        }
    }
}

void CreateEffectFpsChecked(int Type, vec3_t Position, vec3_t Angle, vec3_t Light, int SubType, OBJECT* Owner,
                            short PKKey, WORD SkillIndex, WORD Skill, WORD SkillSerialNum, float Scale,
                            short int sTargetIndex)
{
    if (Render::Effects::VisualChance(1))
    {
        CreateEffect(Type, Position, Angle, Light, SubType, Owner, PKKey, SkillIndex, Skill, SkillSerialNum, Scale,
                     sTargetIndex);
    }
}

namespace
{
bool RequiresOwnerForLegacyCreation(int type, int subtype)
{
    switch (type)
    {
        case MODEL_BUTTERFLY01:
        case MODEL_SUMMONER_EQUIP_HEAD_LAGUL:
        case MODEL_XMAS2008_SNOWMAN_HEAD:
        case MODEL_XMAS2008_SNOWMAN_BODY:
        case MODEL_SKILL_JAVELIN:
        case MODEL_FENRIR_SKILL_DAMAGE:
        case MODEL_PROTECTGUILD:
        case MODEL_WOLF_HEAD_EFFECT:
        case BITMAP_SBUMB:
        case MODEL_DOWN_ATTACK_DUMMY_L:
        case MODEL_DOWN_ATTACK_DUMMY_R:
        case MODEL_SHOCKWAVE02:
        case BITMAP_DAMAGE1:
        case MODEL_SHOCKWAVE_SPIN01:
        case MODEL_WOLF_HEAD_EFFECT2:
        case MODEL_DRAGON_KICK_DUMMY:
        case BITMAP_LAVA:
            return true;
        case MODEL_SUMMONER_EQUIP_HEAD_SAHAMUTT:
        case MODEL_SUMMONER_EQUIP_HEAD_NEIL:
        case MODEL_FENRIR_THUNDER:
        case MODEL_EFFECT_SAPITRES_ATTACK_1:
        case MODEL_EFFECT_FLAME_STRIKE:
        case MODEL_INFINITY_ARROW:
        case MODEL_SHIELD_CRASH:
            return subtype == 0;
        case MODEL_SUMMONER_SUMMON_LAGUL:
        case MODEL_DEATH_SPI_SKILL:
        case MODEL_PIER_PART:
            return subtype == 1;
        case MODEL_PIERCING:
            return subtype == 0 || subtype == 3;
        case MODEL_BONE1:
        case MODEL_BONE2:
        case MODEL_BIG_STONE1:
        case MODEL_BIG_STONE2:
            return subtype == 5;
        case MODEL_BLOW_OF_DESTRUCTION:
            return subtype == 0 || subtype == 2;
        default:
            return false;
    }
}
}

static void InitializeModelFields(OBJECT* o, int Type, const float* Position, const float* Angle, const float* Light,
                                  int SubType, OBJECT* Owner, short PKKey, WORD SkillIndex, WORD Skill,
                                  WORD SkillSerialNum, float Scale, short sTargetIndex)
{
    // Values read by generic movement/rendering before any subtype-specific assignment.
    o->Visible                 = true;
    o->m_bRenderAfterCharacter = false;
    o->LifeTime                = 0.f;
    o->Gravity                 = 0.f;
    o->Distance                = 0.f;
    o->Velocity                = 0.f;
    o->AnimationFrame = o->PriorAnimationFrame = 0.f;
    o->BlendMesh                               = -1;
    o->BlendMeshTexCoordU = o->BlendMeshTexCoordV = 0.f;
    VectorCopy(Position, o->StartPosition);
    o->Live                = true;
    o->Type                = Type;
    o->SubType             = SubType;
    o->LightEnable         = true;
    o->HiddenMesh          = -1;
    o->BlendMesh           = -1;
    o->BlendMeshLight      = 1.f;
    o->BlendMeshTexCoordU  = 0.f;
    o->BlendMeshTexCoordV  = 0.f;
    o->AnimationFrame      = 0.f;
    o->AlphaEnable         = false;
    o->Alpha               = 1.f;
    o->PriorAnimationFrame = 0.f;

    o->Scale              = Scale > 0.f ? Scale : .9f;
    o->Owner              = Owner;
    o->Velocity           = 0.3f;
    o->PKKey              = PKKey;
    o->Kind               = Skill;
    o->Skill              = SkillIndex;
    o->RenderType         = 0;
    o->AttackPoint[0]     = 0;
    o->CurrentAction      = 0;
    o->m_bySkillSerialNum = (BYTE)SkillSerialNum;
    o->m_sTargetIndex     = sTargetIndex;

    VectorCopy(Light, o->Light);
    VectorCopy(Angle, o->Angle);
    VectorCopy(Position, o->Position);
    Vector(0.f, 0.f, 0.f, o->Direction);
}

void CreateEffect(int Type, vec3_t Position, vec3_t Angle, vec3_t Light, int SubType, OBJECT* Owner, short PKKey,
                  WORD SkillIndex, WORD Skill, WORD SkillSerialNum, float Scale, short int sTargetIndex)
{
    {
        const auto [o, lease] = AcquireModelSlot(
            Hero && g_SkillEffects.IsSkillEffect(Type, Position, Angle, Light, SubType, Owner, PKKey, SkillIndex, Skill,
                                                 SkillSerialNum, Scale, sTargetIndex));
        if (!o)
            return;
        *lease = Render::Effects::OwnerLease::Capture(Owner);
        const bool safePositionOnly =
            Type == MODEL_STAR_SHINE || Type == MODEL_SKILL_BLAST ||
            (Type == MODEL_FENRIR_THUNDER && SubType == 1) || (Type == BITMAP_SKULL && SubType == 5);
        if (Owner && lease->stamp.kind == Render::Effects::AttachmentKind::External && safePositionOnly)
        {
            Owner  = nullptr;
            *lease = Render::Effects::OwnerLease::Capture(nullptr);
        }

        if (Owner && !lease->stamp.live)
            return;
        const bool attachesJoint = Type == MODEL_SUMMONER_SUMMON_LAGUL && SubType == 1;
        if (lease->stamp.kind == Render::Effects::AttachmentKind::Particle ||
            (lease->stamp.kind == Render::Effects::AttachmentKind::Joint && !attachesJoint))
            return;
        if (!o->Live)
        {
            Render::Effects::Step::ReferenceTime reference(FPS_ANIMATION_FACTOR, WorldTime, WorldTime);
            InitializeModelFields(o, Type, Position, Angle, Light, SubType, Owner, PKKey, SkillIndex, Skill,
                                  SkillSerialNum, Scale, sTargetIndex);
            float  Matrix[3][4];
            vec3_t p1, p2;

            // Data-driven effects: apply their parameter table row and any
            // one-shot creation hook, then we're done. Types whose creation is
            // not registry-driven fall through to the legacy switch below.
            if (const Render::Effects::EffectDescriptor* desc = Render::Effects::Lookup(Type);
                desc && (desc->create || desc->onCreate))
            {
                if (desc->create)
                    Render::Effects::ApplyCreateParams(o, *desc->create);
                if (desc->onCreate)
                    desc->onCreate(o);
                return;
            }

            // Registry callbacks above keep their own contracts. Only the
            // legacy cases which dereference an owner require one here.
            if (o->Owner == nullptr && RequiresOwnerForLegacyCreation(Type, o->SubType))
            {
                o->Live = false;
                return;
            }

            {
                EffectFamilies::ModelBirth frame{o,       lease,        Type,   Position,   Angle, Light,
                                                 SubType, Owner,        PKKey,  SkillIndex, Skill, SkillSerialNum,
                                                 Scale,   sTargetIndex, Matrix, p1,         p2};
                if (frame.Dispatch() == EffectFamilies::Outcome::Stop)
                    return;
            }
            return;
        }
    }
}

void MoveParticle(OBJECT* o, int Turn)
{
    if (Turn)
    {
        float  Matrix[3][4];
        vec3_t Angle;
        vec3_t Position;
        VectorCopy(o->Angle, Angle);
        AngleMatrix(Angle, Matrix);
        VectorRotate(o->Direction, Matrix, Position);
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
    }
    else
    {
        VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
    }
}

void MoveParticle(OBJECT* o, vec3_t angle)
{
    float  Matrix[3][4];
    vec3_t Angle;
    vec3_t Position;
    VectorCopy(angle, Angle);
    AngleMatrix(Angle, Matrix);
    VectorRotate(o->Direction, Matrix, Position);
    VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
}

bool MoveJump(OBJECT* o)
{
    o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (1.f) * FPS_ANIMATION_FACTOR;
    float Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2]  = Height;
        o->Gravity      = -o->Gravity * 0.4f;
        o->Direction[1] = o->Direction[1] * 0.4f;
        return true;
    }
    return false;
}

void CreateBomb(vec3_t p, bool Exp, int SubType)
{
    vec3_t Position, Light;
    VectorCopy(p, Position);
    Position[2] += 80.f;
    vec3_t Angle = {0.f, 0.f, 0.f};

    Vector(1.f, 1.f, 1.f, Light);

    if (SubType != 5)
    {
        for (int j = 0; j < 20; j++)
        {
            Vector((float)(rand() % 60 + 60 + 90), 0.f, (float)(rand() % 30), Angle);
            if (SubType == 2)
            {
                Vector(0.7f, 0.7f, 1.f, Light);
                CreateParticle(BITMAP_SPARK, Position, Angle, Light, 8);
            }
            else if (SubType == 3)
            {
                Vector(1.0f, 0.7f, 0.4f, Light);
                CreateParticle(BITMAP_SPARK, Position, Angle, Light, 8);
            }
            else if (SubType == 4)
            {
                if (j == 5)
                    break;
                Vector(1.0f, 0.5f, 0.3f, Light);
                CreateParticle(BITMAP_SPARK, Position, Angle, Light, 8);
            }
            else if (SubType == 6)
            {
                Vector(0.3f, 0.3f, 0.3f, Light);
                CreateParticle(BITMAP_SPARK, Position, Angle, Light, 10);
            }
            else
            {
                CreateParticle(BITMAP_SPARK, Position, Angle, Light, 2);
            }
        }
    }

    Vector(0.7f, 0.7f, 0.7f, Light);

    if (Exp)
    {
        if (SubType == 2 || SubType == 5 || SubType == 6)
        {
            Vector(0.3f, 0.6, 1.f, Light);
            if (SubType == 6)
            {
                Vector(0.3f, 0.3f, 0.3f, Light);
            }
            CreateParticle(BITMAP_EXPLOTION_MONO, Position, Angle, Light);
        }
        else if (SubType == 3)
        {
            Vector(1.0f, 0.6, 0.3f, Light);
            CreateParticle(BITMAP_EXPLOTION_MONO, Position, Angle, Light);
        }
        else if (SubType == 4)
        {
            Vector(1.0f, 0.4, 0.2f, Light);
            CreateParticle(BITMAP_EXPLOTION_MONO, Position, Angle, Light, 0, 0.5f);
            Vector(1.0f, 0.6, 0.2f, Light);
            CreateParticle(BITMAP_EXPLOTION_MONO, Position, Angle, Light, 0, 0.3f);
        }
        else
        {
            CreateParticle(BITMAP_EXPLOTION, Position, Angle, Light);
        }
    }
}

void CreateBomb2(vec3_t p, bool Exp, int SubType, float Scale)
{
    vec3_t Position, Light;
    VectorCopy(p, Position);
    Position[2] += 30.f;
    vec3_t Angle;
    Vector(1.f, 1.f, 1.f, Light);
    for (int j = 0; j < 20; j++)
    {
        Vector((float)(rand() % 60 + 60 + 90), 0.f, (float)(rand() % 30), Angle);
        CreateParticle(BITMAP_SPARK, Position, Angle, Light, 2);
    }
    Vector(1.f, 1.f, 1.f, Light);
    Vector(0.f, 0.f, 0.f, Angle);
    if (Exp)
    {
        CreateParticle(BITMAP_EXPLOTION_MONO, Position, Angle, Light, 0, 4.f + Scale);
    }
    else
    {
        CreateParticle(BITMAP_EXPLOTION + 1, Position, Angle, Light, 0, 4.f);
    }
}

void CreateBomb3(vec3_t vPos, int iSubType, float fScale)
{
    vec3_t vBombPos, vAngle, vLight;
    VectorCopy(vPos, vBombPos);
    Vector((float)(rand() % 60 + 60 + 90), 0.f, (float)(rand() % 30), vAngle);
    Vector(1.0f, 1.0f, 1.0f, vLight);
    for (int i = 0; i < 2; ++i)
    {
        if (iSubType == 2)
        {
            if (Render::Effects::VisualChance(10))
                break;
            Vector(vPos[0] + rand() % 150 - 75, vPos[1] + rand() % 150 - 75, vPos[2] + rand() % 130 + 30, vBombPos);
        }
        else if (iSubType == 1)
        {
            if (i == 1)
                break;
            else if (Render::Effects::VisualChance(5))
                break;
            Vector(vPos[0] + rand() % 80 - 40, vPos[1] + rand() % 80 - 40, vPos[2] + rand() % 120 + 30, vBombPos);
        }
        else if (iSubType == 3)
        {
            Vector(vPos[0] + rand() % 90 - 40, vPos[1] + rand() % 90 - 40, vPos[2] + rand() % 100 + 70, vBombPos);
        }
        else
        {
            if (i == 1)
                break;
            else if (rand() % 3 != 0)
                break;
            Vector(vPos[0] + rand() % 30 - 15, vPos[1] + rand() % 30 - 15, vPos[2] + rand() % 80 + 30, vBombPos);
        }
        if (fScale != 1.0f)
            CreateParticle(BITMAP_SUMMON_SAHAMUTT_EXPLOSION, vBombPos, vAngle, vLight, 0, fScale);
        else
            CreateParticle(BITMAP_SUMMON_SAHAMUTT_EXPLOSION, vBombPos, vAngle, vLight, 0, 0.15f * (rand() % 10));
    }

    Vector(1.0f, 0.5f, 0.2f, vLight);
    if (fScale != 1.0f)
        CreateParticle(BITMAP_MAGIC + 1, vBombPos, vAngle, vLight, 0, 2.2f * fScale);
    else
        CreateParticle(BITMAP_MAGIC + 1, vBombPos, vAngle, vLight, 0, 1.0f);
    Vector(1.0f, 0.6f, 0.2f, vLight);

    for (int i = 0; i < 3; ++i)
    {
        if (fScale != 1.0f)
            CreateEffect(MODEL_STONE1 + rand() % 2, vBombPos, vAngle, vLight, 14, NULL, -1, 0, 0, 0, 2.2f * fScale);
        else
            CreateEffect(MODEL_STONE1 + rand() % 2, vBombPos, vAngle, vLight, 13);
    }
    Vector(1.0f, 1.0f, 1.0f, vLight);

    int nParCnt = 5;
    if (iSubType == 3)
    {
        nParCnt = 20;
    }

    for (int i = 0; i < nParCnt; ++i)
    {
        CreateParticle(BITMAP_SPARK, vBombPos, vAngle, vLight, 2);
    }
}

void CreateInferno(vec3_t Position, int SubType)
{
    vec3_t p, p2, Angle, Light;
    float  Matrix[3][4];
    Vector(1.f, 1.f, 1.f, Light);
    for (int j = 0; j < 8; j++)
    {
        if (SubType == 2 || SubType == 3 || SubType == 5)
        {
            Vector(0.f, -240.f, 0.f, p);
        }
        else
            Vector(0.f, -220.f, 0.f, p);
        Vector(0.f, 0.f, j * 45.f, Angle);
        AngleMatrix(Angle, Matrix);
        VectorRotate(p, Matrix, p2);
        VectorAdd(Position, p2, p2);
        CreateBomb(p2, true, SubType);
        if (SubType == 1)
        {
            CreateEffect(MODEL_STONE1 + rand() % 2, p2, Angle, Light, 0);
            CreateEffect(MODEL_STONE1 + rand() % 2, p2, Angle, Light, 0);
        }
        else if (SubType == 2 || SubType == 3)
        {
            CreateEffect(MODEL_STONE1 + rand() % 2, p2, Angle, Light, 10);
            CreateEffect(MODEL_STONE1 + rand() % 2, p2, Angle, Light, 10);
            CreateEffect(MODEL_STONE1 + rand() % 2, p2, Angle, Light, 10);
        }
        else if (SubType == 5)
        {
            Vector(0.3f, 0.6f, 1.0f, Light);
            for (int i = 0; i < 3; ++i)
                CreateEffect(MODEL_EFFECT_BROKEN_ICE0 + rand() % 3, p2, Angle, Light, 0);
        }
        else
        {
            CreateEffect(MODEL_STONE1 + rand() % 2, p2, Angle, Light, 1);
            CreateEffect(MODEL_STONE1 + rand() % 2, p2, Angle, Light, 0);
        }
    }
}

namespace
{
bool PiercingArrow(int skill)
{
    return skill == AT_SKILL_PENETRATION || skill == AT_SKILL_PENETRATION_STR;
}
bool ExplosiveArrow(OBJECT* o)
{
    return o->Type == MODEL_ARROW_BOMB || o->Type == MODEL_ARROW_HOLY;
}
void ResolveArrowContact(OBJECT* o, int skill, bool owned)
{
#ifdef PJH_FIX_4_BUGFIX_7
    if (owned && skill == AT_SKILL_DARK_SCREAM)
    {
        o->AttackPoint[0] = 2;
        return;
    }
#endif
    if (PiercingArrow(skill))
    {
        if (o->SubType != 2)
        {
            o->Live = false;
            CreateBomb(o->Position, true);
            return;
        }
        if (owned)
            o->AttackPoint[0] =
                (o->Type == MODEL_ARROW_BOMB || (o->Type == MODEL_ARROW_HOLY && o->LifeTime > 14)) ? 5 : 2;
        CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 6, o, 30.f);
        return;
    }
    o->Live        = false;
    const bool ice = skill == AT_SKILL_ICE_ARROW || skill == AT_SKILL_ICE_ARROW_STR;
    if (owned && !ice)
        PlayBuffer(static_cast<ESound>(SOUND_ATTACK_MELEE_HIT1 + 5 + rand() % 4), o);
    if (ExplosiveArrow(o) && (owned || ice || o->SubType != 1))
        CreateBomb(o->Position, true);
}
void CheckOwnedArrow(OBJECT* o)
{
    if (!Render::Effects::VisualChance(2) || !Hero || o->Owner != &Hero->Object)
        return;
    const int skill = CharacterAttribute->Skill[o->Skill];
    if (PiercingArrow(skill) && o->Type == MODEL_ARROW_BOMB)
    {
        const float x = o->Position[0] - Hero->Object.Position[0];
        const float y = o->Position[1] - Hero->Object.Position[1];
        if (std::sqrt(x * x + y * y) > 500.f)
            return;
    }
    bool limited = PiercingArrow(skill);
#ifdef PJH_FIX_4_BUGFIX_7
    limited |= skill == AT_SKILL_DARK_SCREAM;
#endif
    if (limited && o->AttackPoint[0] > 0)
    {
        --o->AttackPoint[0];
        return;
    }
    if (AttackCharacterRange(o->Skill, o->Position, 100.f, o->Weapon, o->PKKey))
        ResolveArrowContact(o, skill, true);
}
}
void CheckClientArrow(OBJECT* o)
{
    if (battleCastle::IsBattleCastleStart() &&
        (TERRAIN_ATTRIBUTE(o->Position[0], o->Position[1]) & TW_NOATTACKZONE) == TW_NOATTACKZONE)
    {
        o->Velocity = 0.f;
        Vector(0.f, 0.f, 0.f, o->Direction);
        o->LifeTime *= pow(.5f, FPS_ANIMATION_FACTOR);
        return;
    }
    if (o->Type == MODEL_DARK_SCREAM && Hero)
        AttackCharacterRange(Hero->CurrentSkill, o->Position, 100.f, Hero->Object.Weapon, o->PKKey, o->AttackPoint[0]);
    if (!o->Kind || o->SubType == 99)
    {
        if (CheckCharacterRange(o, 100.f, o->PKKey))
            ResolveArrowContact(o, CharacterAttribute->Skill[o->Skill], false);
    }
    else
        CheckOwnedArrow(o);
#ifdef USE_SELFCHECKCODE
    END_OF_FUNCTION(Pos_SelfCheck01);
Pos_SelfCheck01:;
#endif
}

void MoveCharacter(CHARACTER* c, OBJECT* o);

static void AdvanceModelGeometry(OBJECT* o)
{
    if (o->Type == MODEL_SKILL_WHEEL1 || o->Type == MODEL_SKILL_WHEEL2 || o->Type == MODEL_SKILL_FURY_STRIKE ||
        ((o->Type == MODEL_STONE1 || o->Type == MODEL_STONE2) && o->SubType == 5) ||
        (o->Type == MODEL_ARROW_DRILL && o->SubType == 3) || o->Type == MODEL_PIER_PART ||
        o->Type == MODEL_DEATH_SPI_SKILL || o->Type == MODEL_CHANGE_UP_EFF)
        return;
    if (o->Type >= MODEL_BIRD01 && o->Type < MODEL_SKILL_END)
    {
        BMD* b           = &Models[o->Type];
        b->CurrentAction = o->CurrentAction;
        if (o->CurrentAction != 255 && b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction,
                                                        o->Velocity, o->Position, o->Angle) == false)
        {
            o->AnimationFrame = b->Actions[b->CurrentAction].NumAnimationKeys;
            o->CurrentAction  = 255;
        }
    }
    if (o->Type < BITMAP_BOSS_LASER || o->Type > BITMAP_BOSS_LASER + 2)
    {
        switch (o->Type)
        {
            case MODEL_SAW:
            case MODEL_SPEARSKILL:
                MoveParticle(o, false);
                break;
            case MODEL_ARROW_HOLY: {
                float  Matrix[3][4];
                vec3_t Angle;
                vec3_t Position;
                //					if(o->LifeTime > 12 && o->SubType == 1)
                //						break;
                VectorCopy(o->Angle, Angle);
                AngleMatrix(Angle, Matrix);
                VectorRotate(o->Direction, Matrix, Position);
                VectorAdd(o->StartPosition, Position, o->StartPosition);
            }
            break;
            case MODEL_FLY_BIG_STONE1:
            case MODEL_FLY_BIG_STONE2:
                break;

            case MODEL_SKILL_JAVELIN:
                break;
            case MODEL_SWORD_FORCE: {
                BMD* b           = &Models[o->Type];
                b->CurrentAction = o->CurrentAction;
                b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, o->Velocity, o->Position,
                                 o->Angle);
                MoveParticle(o, true);
            }
            break;
            default:
                MoveParticle(o, true);
                break;
        }
    }
}

void MoveEffect(OBJECT* o, int iIndex)
{
    auto&      pool     = Render::Effects::Pools::effects;
    const bool ordinary = iIndex >= 0 && iIndex < MAX_EFFECTS && o == &Effects[iIndex];
    const bool skill = !ordinary && iIndex >= 0 && iIndex < MAX_SKILL_EFFECTS && o == g_SkillEffects.GetEffect(iIndex);
    if ((ordinary && pool.Born(iIndex) > WorldTime + 1e-5) || (skill && s_SkillBirth[iIndex] > WorldTime + 1e-5))
        return;
    if ((ordinary && !s_EffectOwner[iIndex].SyncAndValidate(o->Owner)) ||
        (skill && !s_SkillOwner[iIndex].SyncAndValidate(o->Owner)))
    {
        EffectDestructor(o);
        return;
    }
    const auto* generation = ordinary ? &pool.Generation(iIndex) : (skill ? &s_SkillGeneration[iIndex] : nullptr);
    Render::Effects::Step::Source source(generation ? Render::Effects::Step::Identity{&o->Live, generation, *generation}
                                                    : Render::Effects::Step::Identity{});
    if (ordinary || skill)
    {
        const int presentationIndex = ordinary ? iIndex : MAX_EFFECTS + iIndex;
        s_Presentation[presentationIndex].Remember(*o, *generation, Render::Effects::Step::mapGeneration, WorldTime);
        Render::Effects::AdvanceVisuals(o);
    }
    vec3_t Light;
    vec3_t Angle;
    int    Index;
    vec3_t p, Position;
    float  Matrix[3][4];
    float  Height;
    float  Luminosity = (float)(rand() % 4 + 7) * 0.1f;
    if (o->LifeTime < 5)
    {
        Luminosity -= (5 - o->LifeTime) * 0.2f;
        if (Luminosity < 0.f)
            Luminosity = 0.f;
    }
    Vector(1.f, 1.f, 1.f, Light);

    // Registry-driven per-frame behaviour. A false return mirrors the legacy
    // cases that `return` out of the switch, skipping the shared tail below.
    if (const Render::Effects::EffectDescriptor* desc = Render::Effects::Lookup(o->Type); desc && desc->move)
    {
        if (!desc->move(o, iIndex, Luminosity))
            return;
    }
    else
    {
        EffectFamilies::ModelMotion frame{o, iIndex, Light, Angle, Index, p, Position, Matrix, Height, Luminosity};
        if (frame.Dispatch() == EffectFamilies::Outcome::Stop)
            return;
    }

    AdvanceModelGeometry(o);
    o->LifeTime -= FPS_ANIMATION_FACTOR;
    if (o->LifeTime <= 0)
    {
        EffectDestructor(o);
    }
}

void MoveEffects()
{
    if (SceneFlag == MAIN_SCENE)
    {
        g_pCatapultWindow->SetCameraPos();
    }

    using namespace Render::Effects::Step;
    Run(
        effects, FPS_ANIMATION_FACTOR, WorldTime, gMapManager.WorldActive, static_cast<int>(SceneFlag),
        [] {
            for (int i : Render::Effects::Pools::effects.Visit(Effects))
                MoveEffect(&Effects[i], i);
            g_SkillEffects.MoveEffects();
        },
        [](double now) {
            Render::Effects::Pools::effects.RebaselineBirths(now);
            for (double& birth : s_SkillBirth)
                birth = std::min(birth, now);
        });
}

void CreateMyGensInfluenceGroundEffect()
{
    DeleteEffect(BITMAP_OUR_INFLUENCE_GROUND, &Hero->Object, 0);
    if (::IsStrifeMap(gMapManager.WorldActive))
    {
        vec3_t vTemp = {0.f, 0.f, 0.f};
        CreateEffect(BITMAP_OUR_INFLUENCE_GROUND, Hero->Object.Position, vTemp, vTemp, 0, &Hero->Object);
    }
}
