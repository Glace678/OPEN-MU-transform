///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "Render/Effects/VisualChance.h"
#include "Families/JointMotion.h"
#include "Families/JointBirth.h"
#include "EffectPools.h"
#include "OwnerLease.h"
#include "JointRibbonGpu.h"
#include "EffectStep.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>
#include <SDL3/SDL.h>
#include "Core/Utilities/Log/ErrorReport.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "ZzzEffect.h"
#include "JointTrail.h"
#include "RibbonRuntime.h"
#include "Scenes/SceneConstants.h"
#include "Audio/DSPlaySound.h"
#include "Network/Server/WSclient.h"
#include "GameLogic/Pets/CSPetSystem.h"
#include "Scenes/MainScene.h"

extern float g_fBoneSave[10][3][4];
extern int   EditFlag;

extern EGameScene SceneFlag;
extern float      FPS_ANIMATION_FACTOR;

namespace RibbonRuntime
{
namespace Tail = Render::Effects::JointTrail;

constexpr float MaxTargetStep = 800.f;

struct JointHistory
{
    Tail::Ring<MAX_TAILS>       tails;
    std::uint64_t               generation;
    std::uint64_t               geometryRevision;
    vec3_t                      trackedTargetPosition;
    Render::Effects::OwnerLease ownerLease;
    float                       startLifetime;
    double                      createdMs;
    // A seed is valid only after WriteQuad; the slot may contain old vertices.
    bool hasTails;
};

std::array<JointHistory, MAX_JOINTS> s_JointHistory;
Tail::Clock                          s_JointClock;
double                               s_JointTickMs;
int                                  s_StepJointIndex = -1;
int                                  s_LastJointWorld = -1;
int                                  s_LastJointScene = -1;
std::uint64_t                        s_JointEpoch{};
double                               s_LastJointTime = -1.;

class JointReferenceStep
{
public:
    JointReferenceStep() : saved_(FPS_ANIMATION_FACTOR) { FPS_ANIMATION_FACTOR = 1.f; }
    ~JointReferenceStep() { FPS_ANIMATION_FACTOR = saved_; }
    JointReferenceStep(const JointReferenceStep&)            = delete;
    JointReferenceStep& operator=(const JointReferenceStep&) = delete;

private:
    float saved_;
};

struct JointLight
{
    int           index;
    std::uint64_t generation;
    float         x, y;
    vec3_t        light;
    int           range;
};

struct JointSprite
{
    int           index;
    std::uint64_t generation;
    int           type;
    vec3_t        position;
    float         scale;
    vec3_t        light;
    OBJECT*       owner;
    float         rotation;
    int           subtype;
};

// These commands describe the last simulation step; without replay a 1-frame
// sprite or dynamic terrain light would blink between 25 Hz ticks.
std::vector<JointLight>  s_JointLights;
std::vector<JointSprite> s_JointSprites;

JointHistory& History(JOINT* joint)
{
    return s_JointHistory[joint - Joints];
}

JointQuad& At(JOINT* joint, int age)
{
    return joint->Tails[History(joint).tails.Index(age)];
}

bool TargetStillLive(JOINT* joint)
{
    return History(joint).ownerLease.Matches(joint->Target);
}

bool SyncJointTarget(JOINT* joint)
{
    auto& lease = History(joint).ownerLease;
    if (!lease.SyncAndValidate(joint->Target))
        return false;
    using Render::Effects::AttachmentKind;
    return lease.stamp.kind != AttachmentKind::Particle && lease.stamp.kind != AttachmentKind::Joint;
}

double JointTimeMs()
{
    return s_StepJointIndex >= 0 ? s_JointTickMs : WorldTime;
}

void TrackJointLight(float x, float y, vec3_t light, int range, vec3_t* buffer)
{
    if (s_StepJointIndex < 0)
    {
        AddTerrainLight(x, y, light, range, buffer);
        return;
    }
    s_JointLights.push_back(
        {s_StepJointIndex, s_JointHistory[s_StepJointIndex].generation, x, y, {light[0], light[1], light[2]}, range});
}

void TrackJointSprite(int type, vec3_t position, float scale, vec3_t light, OBJECT* owner, float rotation, int subtype)
{
    if (s_StepJointIndex < 0)
    {
        CreateSprite(type, position, scale, light, owner, rotation, subtype);
        return;
    }
    s_JointSprites.push_back({s_StepJointIndex,
                              s_JointHistory[s_StepJointIndex].generation,
                              type,
                              {position[0], position[1], position[2]},
                              scale,
                              {light[0], light[1], light[2]},
                              owner,
                              rotation,
                              subtype});
}

bool CanReplay(int index, std::uint64_t generation, bool stepped)
{
    return s_JointHistory[index].generation == generation && (stepped || Joints[index].Live) &&
           TargetStillLive(&Joints[index]);
}

void ReplayJointDrawCommands(bool stepped)
{
    for (auto& light : s_JointLights)
        if (CanReplay(light.index, light.generation, stepped))
            AddTerrainLight(light.x, light.y, light.light, light.range, PrimaryTerrainLight);
    for (auto& sprite : s_JointSprites)
        if (CanReplay(sprite.index, sprite.generation, stepped) && (!sprite.owner || sprite.owner->Live))
            CreateSprite(sprite.type, sprite.position, sprite.scale, sprite.light, sprite.owner, sprite.rotation,
                         sprite.subtype);
}

void WriteQuad(JointQuad& out, const vec3_t position, float scale, const float matrix[3][4], bool yAxis)
{
    const float half      = scale * 0.5f;
    const int   otherAxis = yAxis ? 1 : 2;
    for (int component = 0; component < 3; ++component)
    {
        const float across = matrix[component][0] * half;
        const float other  = matrix[component][otherAxis] * half;
        out[0][component]  = position[component] - across;
        out[1][component]  = position[component] + across;
        out[2][component]  = position[component] - other;
        out[3][component]  = position[component] + other;
    }
}
}

using namespace RibbonRuntime;

float RibbonRuntime::BirthLifetime(JOINT* o)
{
    return History(o).startLifetime;
}

OBJECT* Render::Effects::LinkedJointTarget(const void* joint)
{
    const int slot = SlotIndex(joint, Joints, sizeof(JOINT), MAX_JOINTS);
    return slot >= 0 ? History(&Joints[slot]).ownerLease.ResolveSecondary(Joints[slot].Target) : nullptr;
}

void BindJointTarget(JOINT* joint, OBJECT* target)
{
    joint->Target = target;
    if (!SyncJointTarget(joint))
        joint->Live = false;
    else if (target)
        VectorCopy(target->Position, History(joint).trackedTargetPosition);
}

void CreateJointFpsChecked(int Type, vec3_t Position, vec3_t TargetPosition, vec3_t Angle, int SubType, OBJECT* Target,
                           float Scale, short PKKey, WORD SkillIndex, WORD SkillSerialNum, int iChaIndex,
                           const float* vPriorColor, short int sTargetindex)
{
    if (Render::Effects::VisualChance(1))
    {
        CreateJoint(Type, Position, TargetPosition, Angle, SubType, Target, Scale, PKKey, SkillIndex, SkillSerialNum,
                    iChaIndex, vPriorColor, sTargetindex);
    }
}

bool IsValidJointPosition(const vec3_t pos)
{
    return (pos[0] != 0.f || pos[1] != 0.f || pos[2] != 0.f);
}

void UpdateJointTargetPosition(JOINT* o, vec3_t OBJECT::* eye)
{
    if (o->Target == nullptr)
    {
        o->Live = false;
        return;
    }

    const auto& eyePos = o->Target->*eye;
    if (IsValidJointPosition(eyePos))
    {
        VectorCopy(eyePos, o->Position);
    }
    else if (o->Target != NULL && IsValidJointPosition(o->Target->Position))
    {
        VectorCopy(o->Target->Position, o->Position);
    }
}

namespace RibbonRuntime
{
bool CopyJointTargetTransform(JOINT* joint)
{
    if (joint->Target == nullptr)
    {
        joint->Live = false;
        return false;
    }
    VectorCopy(joint->Target->Position, joint->Position);
    VectorCopy(joint->Target->Angle, joint->Angle);
    return true;
}

void MoveAttachedJointTrail(JOINT* joint, bool rotate)
{
    if (joint->Target == nullptr)
    {
        joint->Live = false;
        return;
    }
    constexpr int   subdivisions    = 3;
    constexpr float SegmentRotation = 30.f;
    const auto*     current         = joint->Target->Position;
    const auto*     prior           = joint->Target->StartPosition;
    const int       segmentCount    = Tail::AttachmentSampleCount(prior, current, MaxTargetStep, subdivisions);
    // StartPosition can still be the pre-teleport location (or a spawn
    // anchor with no recent sample). Never fabricate intermediate world
    // positions in either case. MoveJoint handles history invalidation
    // separately, using the previous observed live target position.
    if (segmentCount == 1)
        prior = current;
    vec3_t step, angle;
    float  tailMatrix[3][4];
    VectorSubtract(current, prior, step);
    VectorScale(step, 1.f / segmentCount, step);
    VectorCopy(prior, joint->TargetPosition);
    VectorCopy(joint->Angle, angle);
    AngleMatrix(joint->Angle, tailMatrix);

    for (int segment = 0; segment < segmentCount; ++segment)
    {
        if (rotate)
            angle[1] += SegmentRotation * FPS_ANIMATION_FACTOR;
        VectorAdd(joint->TargetPosition, step, joint->TargetPosition);
        float  matrix[3][4];
        vec3_t offset;
        AngleMatrix(angle, matrix);
        VectorRotate(joint->Direction, matrix, offset);
        VectorAdd(joint->TargetPosition, offset, joint->Position);
        if (joint->NumTails < joint->MaxTails - 1 || joint->Skill != 0)
            CreateTail(joint, tailMatrix);
    }
}
}

namespace
{
bool ValidJointSpawnTarget(int type, int subtype, const OBJECT* target)
{
    if (type == BITMAP_JOINT_THUNDER && (subtype == 2 || subtype == 21))
        return target && target->BoneTransform && target->Type >= 0 && target->Type < MAX_MODELS &&
               Models[target->Type].NumBones > 33;

    if ((type == BITMAP_FLARE || type == BITMAP_FLARE_BLUE) && subtype == 20)
        return target && target->BoneTransform && target->Type >= 0 && target->Type < MAX_MODELS &&
               Models[target->Type].NumBones > 33;

    if ((type == BITMAP_JOINT_ENERGY && (subtype == 25 || subtype == 54)) ||
        (type == BITMAP_JOINT_HEALING && (subtype == 4 || subtype == 9 || subtype == 10)) ||
        ((type == BITMAP_FLARE || type == BITMAP_FLARE_BLUE) &&
         (subtype == 1 || subtype == 4 || subtype == 10 || subtype == 22)))
        return target != nullptr;
    return true;
}
}

static void InitializeJointFields(JOINT* o, int Type, int SubType, OBJECT* Target, short PKKey, WORD SkillIndex,
                                  WORD SkillSerialNum, short sTargetindex, const float* birthPosition,
                                  const float* birthTargetPosition, const float* birthAngle, const float* birthColor)
{
    o->Live        = true;
    o->m_iChaIndex = -1;
    VectorCopy(birthTargetPosition, o->TargetPosition);
    VectorCopy(birthPosition, o->StartPosition);
    VectorCopy(birthAngle, o->HeadAngle);
    o->Type               = Type;
    o->TexType            = o->Type;
    o->SubType            = SubType;
    o->RenderType         = RENDER_TYPE_ALPHA_BLEND;
    o->RenderFace         = RENDER_FACE_ONE | RENDER_FACE_TWO;
    o->Collision          = false;
    o->PKKey              = PKKey;
    o->Skill              = SkillIndex;
    o->Velocity           = 0.f;
    o->Target             = NULL;
    o->m_bCreateTails     = true;
    o->byOnlyOneRender    = 0;
    o->bTileMapping       = false;
    o->m_byReverseUV      = 0;
    o->m_bySkillSerialNum = (BYTE)SkillSerialNum;
    o->m_sTargetIndex     = sTargetindex;
    VectorCopy(birthPosition, o->Position);
    VectorCopy(birthAngle, o->Angle);
    if (birthColor)
    {
        VectorCopy(birthColor, o->Light);
    }
    else
    {
        Vector(1.f, 1.f, 1.f, o->Light);
    }
    Vector(0.f, 0.f, 0.f, o->Direction);
    o->Target = Target;
}

static void SeedRibbonHistory(JOINT* o, JointHistory& history, int Type, float (&Matrix)[3][4])
{
    bool bCreateStartTail = true;
    if (Type == BITMAP_FLARE + 1 && o->SubType == 8)
    {
        bCreateStartTail = false;
        o->NumTails      = -1;
    }
    else if (Type == BITMAP_SCOLPION_TAIL)
    {
        bCreateStartTail = false;
        o->NumTails      = -1;
    }
    else if (Type == BITMAP_JOINT_ENERGY && (o->SubType == 10 || o->SubType == 11))
    {
        bCreateStartTail = false;
        o->NumTails      = -1;
    }
    else if (Type == BITMAP_JOINT_ENERGY && (o->SubType == 14 || o->SubType == 15))
    {
        bCreateStartTail = false;
        o->NumTails      = -1;
    }
    else if (Type == BITMAP_JOINT_ENERGY && (o->SubType == 55 || o->SubType == 56))
    {
        bCreateStartTail = false;
        o->NumTails      = -1;
    }
    else if (Type == BITMAP_JOINT_ENERGY && o->SubType == 57)
    {
        bCreateStartTail = false;
        o->NumTails      = -1;
    }

    if (Type == BITMAP_FLARE_FORCE && (o->SubType == 5 || o->SubType == 6 || o->SubType == 7))
    {
        bCreateStartTail = false;
    }

    if (Type == MODEL_SPEARSKILL && (o->SubType == 5 || o->SubType == 6 || o->SubType == 7))
    {
        bCreateStartTail = false;
    }

    if ((Type == BITMAP_FLASH) && (o->SubType == 6))
        bCreateStartTail = false;

    if (bCreateStartTail)
    {
        AngleMatrix(o->Angle, Matrix);
        WriteQuad(At(o, 0), o->Position, o->Scale, Matrix, false);
        history.hasTails = true;
    }
    else
    {
        o->NumTails = -1;
    }
}

static JointHistory& BeginRibbonLife(JOINT* o, OBJECT* Target, const Render::Effects::OwnerLease& lease)
{
    static_assert(std::is_trivially_copyable_v<JOINT> && std::is_standard_layout_v<JOINT>);
    std::memset(static_cast<void*>(o), 0, offsetof(JOINT, Tails));
    auto& history = History(o);
    ++history.generation;
    history.tails.Reset();
    history.hasTails   = false;
    history.createdMs  = JointTimeMs();
    history.ownerLease = lease;
    if (Target)
        VectorCopy(Target->Position, history.trackedTargetPosition);
    return history;
}

void CreateJoint(int Type, vec3_t initialPosition, vec3_t TargetPosition, vec3_t Angle, int SubType, OBJECT* Target,
                 float Scale, short PKKey, WORD SkillIndex, WORD SkillSerialNum, int iChaIndex,
                 const float* vPriorColor, short int sTargetindex)
{
    const auto lease = Render::Effects::OwnerLease::Capture(Target);
    using Render::Effects::AttachmentKind;
    if (Target && (!lease.stamp.live || lease.stamp.kind == AttachmentKind::Joint ||
                   lease.stamp.kind == AttachmentKind::Particle))
        return;
    if (!ValidJointSpawnTarget(Type, SubType, Target))
        return;

    const int i = Render::Effects::Pools::joints.Acquire(Joints, WorldTime);
    if (i < 0 || Joints[i].Live)
        return;
    JOINT* o = &Joints[i];
    // Snapshot input even if a producer passed this slot's previous fields.
    vec3_t birthPosition, birthTargetPosition, birthAngle, birthColor;
    VectorCopy(initialPosition, birthPosition);
    VectorCopy(TargetPosition, birthTargetPosition);
    VectorCopy(Angle, birthAngle);
    if (vPriorColor)
        VectorCopy(vPriorColor, birthColor);

    auto&              history = BeginRibbonLife(o, Target, lease);
    JointReferenceStep setupStep;

    InitializeJointFields(o, Type, SubType, Target, PKKey, SkillIndex, SkillSerialNum, sTargetindex, birthPosition,
                          birthTargetPosition, birthAngle, vPriorColor ? birthColor : nullptr);
    if (Target && Type == MODEL_SPEARSKILL && iChaIndex != -1)
    {
        if (SubType == 4 || SubType == 9)
            o->m_iChaIndex = iChaIndex;
        else if (SubType == 10 || SubType == 11)
            o->m_iChaIndex = FindCharacterIndex(iChaIndex);
    }

    o->NumTails = 0;
    float  Matrix[3][4];
    vec3_t Position, p;

    o->Scale = Scale;
    SeedRibbonHistory(o, history, Type, Matrix);
    vec3_t BitePosition;
    {
        EffectFamilies::JointBirth frame{o,
                                         Type,
                                         TargetPosition,
                                         Angle,
                                         SubType,
                                         Target,
                                         Scale,
                                         PKKey,
                                         SkillIndex,
                                         SkillSerialNum,
                                         iChaIndex,
                                         vPriorColor,
                                         sTargetindex,
                                         i,
                                         birthPosition,
                                         birthTargetPosition,
                                         birthAngle,
                                         birthColor,
                                         Matrix,
                                         Position,
                                         p,
                                         BitePosition};
        if (frame.Dispatch() == EffectFamilies::Outcome::Stop)
            return;
    }

    o->MaxTails           = std::clamp(o->MaxTails, 0, MAX_TAILS);
    history.startLifetime = o->LifeTime;
    if (!history.hasTails)
        o->NumTails = -1;

    return;
}

void DeleteJoint(int Type, OBJECT* Target, int SubType)
{
    for (int i : Render::Effects::Pools::joints.Visit(Joints))
    {
        JOINT* o = &Joints[i];

        if (Target == NULL)
        {
            if (o->Live && o->Type == Type)
            {
                if (SubType == -1 || o->SubType == SubType)
                {
                    o->Live = false;
                }
            }
        }
        else if (o->Live && o->Type == Type && o->Target == Target)
        {
            if (SubType == -1 || o->SubType == SubType)
                o->Live = false;
        }
    }
}

bool SearchJoint(int Type, OBJECT* Target, int SubType)
{
    for (int i : Render::Effects::Pools::joints.Visit(Joints))
    {
        JOINT* o = &Joints[i];
        if (o->Live && o->Type == Type && o->Target == Target)
        {
            if (SubType == -1 || o->SubType == SubType)
                return true;
        }
    }
    return false;
}

namespace
{
void PushJointQuad(JOINT* joint, const JointQuad& quad)
{
    auto& history = History(joint);
    if (!history.hasTails)
        joint->NumTails = -1;
    history.tails.Push(joint->NumTails, joint->MaxTails);
    std::memcpy(At(joint, 0), quad, sizeof(JointQuad));
    history.hasTails = true;
}
}

void CreateTailAxis(JOINT* joint, float matrix[3][4], BYTE axis)
{
    if (joint->MaxTails <= 0)
        return;

    JointQuad quad;
    WriteQuad(quad, joint->Position, joint->Scale, matrix, axis != 0);
    PushJointQuad(joint, quad);
}

void CreateTail(JOINT* joint, float matrix[3][4], bool blur)
{
    if (joint->MaxTails <= 0)
        return;

    JointQuad quad;
    WriteQuad(quad, joint->Position, joint->Scale, matrix, false);
    if (blur && joint->NumTails > 0)
    {
        auto&     previous = At(joint, 0);
        JointQuad middle;
        for (int vertex = 0; vertex < 4; ++vertex)
            for (int axis = 0; axis < 3; ++axis)
                middle[vertex][axis] = (quad[vertex][axis] + previous[vertex][axis]) * 0.5f;
        PushJointQuad(joint, middle);
    }
    else if (blur)
    {
        PushJointQuad(joint, quad);
    }
    PushJointQuad(joint, quad);
}

//LONG FAR PASCAL WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

void MoveJoint(JOINT* o, int iIndex)
{
    ++History(o).geometryRevision;
    if (!SyncJointTarget(o))
    {
        o->Live = false;
        return;
    }

    if (o->Target)
    {
        auto& history = History(o);
        if (!Tail::PositionGapWithin(o->Target->Position, history.trackedTargetPosition, MaxTargetStep))
        {
            history.hasTails = false;
            o->NumTails      = -1;
        }
        VectorCopy(o->Target->Position, history.trackedTargetPosition);
    }

    float  Height;
    vec3_t Light;
    float  Luminosity;
    vec3_t Position, p;

    float Distance = 1.0e30f;
    float dx       = o->Position[0] - o->TargetPosition[0];
    float dy       = o->Position[1] - o->TargetPosition[1];

    float Matrix[3][4];
    AngleMatrix(o->Angle, Matrix);

    if (!(o->Type == BITMAP_JOINT_FORCE && o->SubType == 0) && !(o->Type == BITMAP_JOINT_THUNDER && o->SubType == 15) &&
        o->Type != BITMAP_LIGHT && o->Type != BITMAP_PIERCING && o->Type != BITMAP_FLARE_FORCE &&
        !((o->Type == BITMAP_FLARE || o->Type == BITMAP_FLARE_BLUE) && o->SubType == 1) &&
        !(o->Type == MODEL_SPEARSKILL && (o->SubType == 5 || o->SubType == 6 || o->SubType == 7 || o->SubType == 8)) &&
        !((o->Type == BITMAP_FLARE) && (o->SubType == 42)) && !((o->Type == BITMAP_FLASH) && (o->SubType == 6)))
    {
        if (o->Velocity != 0.0f)
        {
            Vector(0.f, -o->Velocity, 0.f, p);
            VectorRotate(p, Matrix, Position);
            VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
        }
    }

    {
        EffectFamilies::JointMotion frame{o, iIndex, Height, Light, Luminosity, Position, p, Distance, dx, dy, Matrix};
        if (frame.Dispatch() == EffectFamilies::Outcome::Stop)
            return;
    }

    if (o->m_bCreateTails)
    {
        if (o->Type == BITMAP_JOINT_ENERGY && o->SubType == 54)
            CreateTail(o, Matrix, true);
        else
            CreateTail(o, Matrix);
    }

    if (o->NumTails > 0 && o->Type == BITMAP_JOINT_THUNDER + 1 && o->SubType == 6)
        o->Velocity *= 1.f / 1.1f;
    if (o->NumTails > 1 && o->Type == BITMAP_JOINT_HEALING && (o->SubType == 9 || o->SubType == 10))
        VectorScale(o->Light, powf(0.9978f, static_cast<float>(o->NumTails - 1)), o->Light);

    o->LifeTime -= FPS_ANIMATION_FACTOR;
    if (o->LifeTime < 0)
    {
        o->Live = false;
    }
}

namespace
{
void TailCentre(JOINT* joint, int age, vec3_t centre)
{
    Vector(0.f, 0.f, 0.f, centre);
    for (const auto& corner : At(joint, age))
        VectorAdd(centre, corner, centre);
    VectorScale(centre, 0.25f, centre);
}

bool DrawableSegment(JOINT* joint, int age)
{
    return age >= 0 && age < joint->NumTails && age + 1 < MAX_TAILS &&
           Tail::SegmentUsable(At(joint, age), At(joint, age + 1), joint->Velocity);
}

void SpearGlint(JOINT* joint)
{
    const int age = joint->NumTails / 2;
    if (!DrawableSegment(joint, age))
        return;
    vec3_t centre, color = {1.f, 1.f, 1.f};
    TailCentre(joint, age, centre);
    if (joint->Target)
    {
        const float offset = joint->SubType == 9 ? 180.f : 50.f;
        const float fade   = std::max(0.f, (At(joint, age)[0][2] - joint->Target->Position[2] - offset) * 0.01f);
        for (int axis = 0; axis < 3; ++axis)
            color[axis] = joint->Light[axis] - fade;
    }
    TrackJointSprite(BITMAP_FLARE_BLUE, centre, 0.7f, color, nullptr);
}

void EmitTailGlints(JOINT* joint)
{
    if (!joint->Live || !History(joint).hasTails || !TargetStillLive(joint))
        return;
    const int sub = joint->SubType;
    if (joint->Type == MODEL_SPEARSKILL && (sub == 0 || sub == 4 || sub == 9))
        return SpearGlint(joint);
    vec3_t centre, color;
    if (joint->Type == BITMAP_FLARE + 1 && (sub == 6 || sub == 8) && DrawableSegment(joint, 0))
    {
        TailCentre(joint, 0, centre);
        TrackJointSprite(BITMAP_FLARE_BLUE, centre, sub == 6 ? 0.5f : 0.3f, joint->Light, nullptr, rand() % 360, 3);
        TrackJointSprite(BITMAP_SHINY + 1, centre, sub == 6 ? 1.5f : 1.f, joint->Light, nullptr, rand() % 360, 3);
        return;
    }
    if (!joint->Target || joint->Type != BITMAP_JOINT_HEALING || (sub != 9 && sub != 10))
        return;
    for (int age = 0; age + 1 < std::min<int>(joint->NumTails, MAX_TAILS); ++age)
    {
        if (!DrawableSegment(joint, age))
            continue;
        TailCentre(joint, age, centre);
        for (int axis = 0; axis < 3; ++axis)
            color[axis] = joint->Light[axis] - age * 0.01f;
        TrackJointSprite(BITMAP_FLARE_BLUE, centre, sub == 9 ? 0.5f : 0.7f, color, nullptr);
    }
}
}

void MoveJoints()
{
    const bool rolledBack = std::isfinite(WorldTime) && WorldTime < s_LastJointTime;
    if (s_LastJointWorld != gMapManager.WorldActive || s_LastJointScene != static_cast<int>(SceneFlag) ||
        s_JointEpoch != Render::Effects::Step::mapGeneration || rolledBack)
    {
        s_JointEpoch     = Render::Effects::Step::mapGeneration;
        s_LastJointWorld = gMapManager.WorldActive;
        s_LastJointScene = static_cast<int>(SceneFlag);
        s_JointClock     = {};
        s_JointLights.clear();
        s_JointSprites.clear();
        if (rolledBack)
        {
            for (int i : Render::Effects::Pools::joints.Visit(Joints))
                s_JointHistory[i].createdMs = std::min(s_JointHistory[i].createdMs, WorldTime);
            Render::Effects::Pools::joints.RebaselineBirths(WorldTime);
        }
    }
    if (std::isfinite(WorldTime))
        s_LastJointTime = WorldTime;

    bool stepped = false;
    s_JointClock.Advance(WorldTime, [&stepped](double tickMs) {
        stepped = true;
        Render::Effects::Step::ReferenceTime step(FPS_ANIMATION_FACTOR, WorldTime, tickMs);
        s_JointTickMs = tickMs;
        s_JointLights.clear();
        s_JointSprites.clear();

        for (int i : Render::Effects::Pools::joints.Visit(Joints))
        {
            JOINT* o = &Joints[i];
            if (o->Live && s_JointHistory[i].createdMs <= tickMs + 1e-5)
            {
                s_StepJointIndex = i;
                MoveJoint(o, i);
                EmitTailGlints(o);
            }
        }
        s_StepJointIndex = -1;
    });
    ReplayJointDrawCommands(stepped);
}

namespace
{
bool JointVisibleForPass(JOINT* joint, BYTE pass)
{
    if (!joint->Live || joint->NumTails <= 0 || joint->RenderFace == 0 || !TargetStillLive(joint))
        return false;
    if (joint->Type == BITMAP_JOINT_ENERGY && joint->SubType == 54 &&
        (!joint->Target || joint->Target->CurrentAction != MONSTER01_ATTACK1))
        return false;
    if (joint->Target &&
        !Tail::PositionGapWithin(joint->Target->Position, History(joint).trackedTargetPosition, MaxTargetStep))
        return false;  // interpolation must not pull a teleported target's old strip across the map
    return !((pass == 1 && joint->byOnlyOneRender == 2) || (pass == 2 && joint->byOnlyOneRender == 1));
}

bool IsJointReorderable(const JOINT& joint)
{
    if (joint.RenderType != RENDER_TYPE_ALPHA_BLEND)
        return false;
    // Each excluded case overrides a GL state or emits an ordered sprite/ground-decal.
    return joint.Type != MODEL_SPEARSKILL && joint.Type != BITMAP_JOINT_HEALING &&
           !(joint.Type == BITMAP_FLARE_BLUE && joint.SubType == 20) &&
           !(joint.Type == BITMAP_FLARE + 1 && (joint.SubType == 6 || joint.SubType == 8)) &&
           !(joint.Type == BITMAP_JOINT_THUNDER + 1 && joint.SubType == 6);
}

namespace Ribbon = Render::Effects::Ribbon;
Ribbon::Device s_RibbonGpu;

bool CanRetainRibbon(const JOINT& o)
{
    if (!IsJointReorderable(o) || o.NumTails <= 0 || o.NumTails >= MAX_TAILS || o.MaxTails > MAX_TAILS)
        return false;
    // The only accepted cases are additive ribbons with no per-segment
    // sprite, decal, depth change or arbitrary color override.
    const bool simple = o.Type == BITMAP_JOINT_THUNDER || o.Type == BITMAP_JOINT_THUNDER + 1 ||
                        o.Type == BITMAP_SWORDEFF || o.Type == BITMAP_JOINT_ENERGY;
    return simple && std::isfinite(o.Light[0]) && std::isfinite(o.Light[1]) && std::isfinite(o.Light[2]);
}

bool RenderRetainedRun(const Tail::Draw* run, int n, unsigned pass, unsigned batchId, float phase)
{
    static_assert(MAX_TAILS <= 256);
    static_assert(Ribbon::MaxJointsPerDraw * (MAX_TAILS * 4 + 8) < 65536);
    auto&                                                batch = s_RibbonGpu.Get(pass, batchId);
    std::array<Ribbon::Key, Ribbon::MaxJointsPerDraw>    keys{};
    std::array<Ribbon::Params, Ribbon::MaxJointsPerDraw> params{};
    const auto fading = [](const JOINT& j) { return j.Type == BITMAP_JOINT_THUNDER + 1 && j.SubType == 0; };
    for (int i = 0; i < n; ++i)
    {
        auto*       j       = &Joints[run[i].index];
        const auto& hist    = History(j);
        const bool  fade    = fading(*j);
        const bool  thunder = j->Type == BITMAP_JOINT_THUNDER || j->Type == BITMAP_JOINT_THUNDER + 1;
        keys[i]             = {run[i].index,
                               hist.generation,
                               hist.geometryRevision,
                               j->NumTails,
                               j->RenderFace,
                               fade,
                               fade ? std::trunc(j->Light[2]) : 0.f,
                               j->Velocity};
        params[i]           = {j->Light[0],
                               j->Light[1],
                               j->Light[2],
                               j->Light[2] - std::trunc(j->Light[2]),
                               static_cast<float>(j->NumTails),
                               static_cast<float>(std::max(j->MaxTails - 1, 1)),
                               static_cast<float>(j->m_byReverseUV),
                               static_cast<float>((j->bTileMapping ? 1 : 0) | (thunder ? 2 : 0))};
    }
    const std::span<const Ribbon::Key> stamp(keys.data(), n);
    if (!batch.ready || !std::equal(batch.key.begin(), batch.key.end(), stamp.begin(), stamp.end()))
    {
        // A material run is rebuilt on a simulation revision, not on a render
        // frame. Scroll, view, projection and current color remain uniforms.
        static Ribbon::Mesh mesh;
        mesh.vertices.clear();
        mesh.indices.clear();
        for (int i = 0; i < n; ++i)
        {
            auto* j = &Joints[run[i].index];
            mesh.Append(
                i, j->NumTails, j->RenderFace,
                [&](int age) { return Tail::SegmentUsable(At(j, age), At(j, age + 1), j->Velocity); },
                [&](int age) -> const JointQuad& { return At(j, age); },
                [&](int age) { return fading(*j) ? Ribbon::Shade(age, j->Light[2]) : 0; });
        }
        if (!s_RibbonGpu.Upload(batch, mesh, stamp))
            return false;
    }
    s_RibbonGpu.Draw(batch, run[0].texture, phase, std::span<const Ribbon::Params>(params.data(), n));

    // The legacy renderer leaves its immediate-mode color and UV sticky.
    // Reproduce the final draw's values for callers which intentionally
    // inherit them. This is independent of the retained VBO's contents.
    IR::Color3fv(Joints[run[n - 1].index].Light);
    for (int i = n - 1; i >= 0; --i)
    {
        auto* last = &Joints[run[i].index];
        for (int age = last->NumTails - 1; age >= 0; --age)
        {
            if (!Tail::SegmentUsable(At(last, age), At(last, age + 1), last->Velocity))
                continue;
            const bool isThunder = last->Type == BITMAP_JOINT_THUNDER || last->Type == BITMAP_JOINT_THUNDER + 1;
            if (i == n - 1 && fading(*last))
            {
                const int   shade = Ribbon::Shade(age, last->Light[2]);
                const float value = shade == 1 ? 0.f : shade == 2 ? params[i].fraction : 0.7f;
                IR::Color3f(value, value, value);
            }
            const auto uv =
                Ribbon::UV(age + 1, (last->RenderFace & RENDER_FACE_TWO) ? 2 : 0, last->NumTails,
                           std::max(last->MaxTails - 1, 1), last->m_byReverseUV, last->bTileMapping, isThunder, phase);
            IR::TexCoord2f(uv[0], uv[1]);
            return true;
        }
    }
    return true;
}

}

void RenderJoints(BYTE bRenderOneMore)
{
    s_RibbonGpu.Maintain(WorldTime, Render::Effects::Step::mapGeneration, gMapManager.WorldActive,
                         static_cast<int>(SceneFlag));
    if (IsJointsDisabledDebug())
        return;

    std::array<Tail::Draw, MAX_JOINTS> order;
    int                                count = 0;
    for (int i : Render::Effects::Pools::joints.Visit(Joints))
    {
        JOINT* o = &Joints[i];
        if (JointVisibleForPass(o, bRenderOneMore))
            order[count++] = {i, o->TexType, IsJointReorderable(*o)};
    }
    Tail::GroupAdditive(order.data(), count);
    const float scrollPhase = static_cast<float>(std::fmod(WorldTime, 1000.) / 1000.);
    const bool  canRetain   = count && s_RibbonGpu.Ready();
    unsigned    batchId     = 0;
    for (int i = 0; i < count;)
    {
        if (!canRetain || !CanRetainRibbon(Joints[order[i].index]))
        {
            DrawJointRibbon(&Joints[order[i++].index], scrollPhase);
            continue;
        }
        int end = i + 1;
        while (end < count && end - i < Ribbon::MaxJointsPerDraw && order[end].texture == order[i].texture &&
               CanRetainRibbon(Joints[order[end].index]))
            ++end;
        if (!RenderRetainedRun(order.data() + i, end - i, bRenderOneMore, batchId++, scrollPhase))
            for (int j = i; j < end; ++j)
                DrawJointRibbon(&Joints[order[j].index], scrollPhase);
        i = end;
    }
    if (canRetain)
        s_RibbonGpu.Finish(bRenderOneMore, batchId, WorldTime);
}

void GetMagicScrew(int iParam, vec3_t vResult, float fSpeedRate)
{
    iParam += static_cast<int>(std::fmod(JointTimeMs() / 40., 100000000.));

    vec3_t vDirTemp;
    float  fSpeed[3] = {0.048f, 0.0613f, 0.1113f};
    fSpeed[0] *= fSpeedRate;
    fSpeed[1] *= fSpeedRate;
    fSpeed[2] *= fSpeedRate;
    vDirTemp[0]   = sinf((float)(iParam + 55555) * fSpeed[0]) * cosf((float)iParam * fSpeed[1]);
    vDirTemp[1]   = sinf((float)(iParam + 55555) * fSpeed[0]) * sinf((float)iParam * fSpeed[1]);
    vDirTemp[2]   = cosf((float)(iParam + 55555) * fSpeed[0]);
    float fSinAdd = sinf((float)(iParam + 11111) * fSpeed[2]);
    float fCosAdd = cosf((float)(iParam + 11111) * fSpeed[2]);
    vResult[2]    = vDirTemp[0];
    vResult[1]    = fSinAdd * vDirTemp[1] + fCosAdd * vDirTemp[2];
    vResult[0]    = fCosAdd * vDirTemp[1] - fSinAdd * vDirTemp[2];
}
