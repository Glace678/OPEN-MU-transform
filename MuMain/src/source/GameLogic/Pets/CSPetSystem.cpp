//////////////////////////////////////////////////////////////////////////
//  CSPetSystem.
//////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "I18N/All.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Core/Utilities/Random.h"
#include "CSPetSystem.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Combat/DuelMgr.h"
#include "UI/Legacy/UIManager.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Models/ScopedLinkedPose.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Effects/EffectStep.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Object/ZzzObject.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Scenes/SceneCore.h"
#include "Render/Textures/ZzzTexture.h"
#include "Audio/DSPlaySound.h"

namespace
{
void SendNormalPetCommand(PET_TYPE type)
{
    if (!SocketClient || !SocketClient->ToGameServer())
        return;
    SocketClient->ToGameServer()->SendPetCommandRequest(static_cast<PetType>(type), PetCommandMode::Normal, 0xFFFF);
}
}  // namespace

extern bool g_PetEnableDuel;

extern double  WorldTime;
extern wchar_t TextList[50][100];
extern int     TextListColor[50];
extern int     TextBold[50];

CSPetSystem::CSPetSystem()
    : m_PetCharacter(), m_PetType(PET_TYPE_NONE), m_pPetInfo(nullptr),
      m_byCommand(PET_CMD_DEFAULT), m_BoneTransforms()
{
    m_PetCharacter.Object.BoneTransform = nullptr;
}

CSPetSystem::~CSPetSystem()
{
    m_BoneTransforms.reset();
    m_PetCharacter.Object.BoneTransform = nullptr;
}

void CSPetSystem::CreatePetPointer(int Type, unsigned char PositionX, unsigned char PositionY, float Rotation)
{
    CHARACTER* c = &m_PetCharacter;
    OBJECT*    o = &c->Object;

    m_targetLease = {};
    m_byCommand = PET_CMD_DEFAULT;
    m_pPetInfo  = nullptr;

    o->Initialize();
    c->PositionX = PositionX;
    c->PositionY = PositionY;
    c->TargetX   = PositionX;
    c->TargetY   = PositionY;

    c->byExtensionSkill = 0;
    c->m_pPet           = nullptr;

    int Index = TERRAIN_INDEX_REPEAT(c->PositionX, c->PositionY);
    if ((TerrainWall[Index] & TW_SAFEZONE) == TW_SAFEZONE)
        c->SafeZone = true;
    else
        c->SafeZone = false;

    c->Path.PathNum        = 0;
    c->Path.CurrentPath    = 0;
    c->Movement            = false;
    o->Live                = true;
    o->Visible             = false;
    o->AlphaEnable         = true;
    o->LightEnable         = true;
    o->ContrastEnable      = false;
    o->EnableBoneMatrix    = true;
    o->EnableShadow        = false;
    c->Dead                = 0;
    c->Blood               = false;
    c->GuildTeam           = 0;
    c->Run                 = 0;
    c->GuildMarkIndex      = -1;
    c->PK                  = PVP_NEUTRAL;
    o->Type                = Type;
    o->Scale               = 0.7f;
    o->Timer               = 0.f;
    o->Alpha               = 1.f;
    o->AlphaTarget         = 1.f;
    o->Velocity            = 0.f;
    o->ShadowScale         = 0.f;
    o->m_byHurtByDeathstab = 0;
    o->AI                  = 0;
    o->Velocity            = 1.f;
    o->Gravity             = 13;
    c->ExtendState         = 0;
    c->ExtendStateTime     = 0;

    c->GuildStatus               = -1;
    c->GuildType                 = 0;
    c->ProtectGuildMarkWorldTime = 0.0f;

    c->m_byDieType    = 0;
    o->m_bActionStart = false;
    o->m_bySkillCount = 0;

    c->Class               = CLASS_WIZARD;
    o->PriorAction         = 0;
    o->CurrentAction       = 0;
    o->AnimationFrame      = 0.f;
    o->PriorAnimationFrame = 0;
    c->JumpTime            = 0;
    o->HiddenMesh          = -1;
    c->MoveSpeed           = 10;

    g_CharacterClearBuff(o);

    o->Teleport           = TELEPORT_NONE;
    o->Kind               = KIND_PET;
    c->Change             = false;
    o->SubType            = 0;
    c->MonsterIndex       = MONSTER_UNDEFINED;
    o->BlendMeshTexCoordU = 0.f;
    o->BlendMeshTexCoordV = 0.f;
    o->Position[0]        = (float)(PositionX * TERRAIN_SCALE) + 0.5f * TERRAIN_SCALE;
    o->Position[1]        = (float)(PositionY * TERRAIN_SCALE) + 0.5f * TERRAIN_SCALE;

    o->InitialSceneTime = WorldTime;
    o->Position[2]      = RequestTerrainHeight(o->Position[0], o->Position[1]);

    Vector(0.f, 0.f, Rotation, o->Angle);
    Vector(0.5f, 0.5f, 0.5f, o->Light);
    Vector(-60.f, -60.f, 0.f, o->BoundingBoxMin);
    Vector(50.f, 50.f, 150.f, o->BoundingBoxMax);

    const int boneCount = Models[Type].NumBones;
    if (boneCount > 0)
    {
        m_BoneTransforms = std::make_unique<vec34_t[]>(MAX_BONES);
        o->BoneTransform = m_BoneTransforms.get();
    }
    else
    {
        m_BoneTransforms.reset();
        o->BoneTransform = nullptr;
    }

    int i;
    for (i = 0; i < 2; i++)
    {
        c->Weapon[i].Type           = -1;
        c->Weapon[i].Level          = 0;
        c->Weapon[i].ExcellentFlags = 0;
    }
    for (i = 0; i < MAX_BODYPART; i++)
    {
        c->BodyPart[i].Type                 = -1;
        c->BodyPart[i].Level                = 0;
        c->BodyPart[i].ExcellentFlags       = 0;
        c->BodyPart[i].AncientDiscriminator = 0;
    }

    c->Wing.Type   = -1;
    c->Helper.Type = -1;
    c->Flag.Type   = -1;

    c->LongRangeAttack = -1;
    c->CollisionTime   = 0;
    o->CollisionRange  = 200.f;
    c->Rot             = 0.f;
    c->Level           = 0;
    c->Item            = -1;

    o->BlendMesh      = -1;
    o->BlendMeshLight = 1.f;

    c->Weapon[0].LinkBone = 0;
    c->Weapon[1].LinkBone = 0;
    m_byCommand           = PET_CMD_DEFAULT;
}

bool CSPetSystem::PlayAnimation(OBJECT* o)
{
    BMD*  b         = &Models[o->Type];
    float playSpeed = 0.1f;

    switch (m_PetType)
    {
        case PET_TYPE_DARK_SPIRIT:
            playSpeed = 0.4f;
            break;
    }

    b->CurrentAction = o->CurrentAction;
    return b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, playSpeed, o->Position,
                            o->Angle);
}

void CSPetSystem::SetAI(int AI)
{
    m_PetCharacter.Object.AI       = AI;
    m_PetCharacter.Object.LifeTime = 0;
}

void CSPetSystem::SetCommand(int key, std::uint8_t command)
{
    m_byCommand = command;
    auto& pet = m_PetCharacter;
    auto& object = pet.Object;
    if (object.AI != PET_ATTACK && object.AI != PET_ATTACK_MAGIC)
        object.m_bActionStart = false;

    if (command != PET_CMD_TARGET)
        return;

    m_targetLease = GameLogic::Pets::CaptureCharacter(FindCharacterIndex(key));
    object.m_bActionStart = GameLogic::Pets::ResolveLivingCharacter(m_targetLease) != nullptr;
}

void CSPetSystem::SetAttack(int Key, int attackType)
{
    const int index = FindCharacterIndex(Key);
    auto* owner = m_ownerLease.Resolve();
    const auto target = GameLogic::Pets::CaptureCharacter(index);
    if (!owner || !GameLogic::Pets::ResolveLivingCharacter(target))
        return;

    m_targetLease = target;
    OBJECT* Owner = &owner->Object;

    if (g_isCharacterBuff(Owner, eDeBuff_Stun))
    {
        return;
    }
    else if (g_isCharacterBuff(Owner, eBuff_Cloaking))
    {
        m_PetCharacter.TargetCharacter = index;
        SetAI(PET_ATTACK + attackType);
        return;
    }

    m_PetCharacter.TargetCharacter      = index;
    m_PetCharacter.AttackTime           = 0;
    m_PetCharacter.LastAttackEffectTime = -1;
    SetAI(PET_ATTACK + attackType);

    if (m_PetCharacter.Object.AI == PET_ATTACK)
    {
        OBJECT* o = &m_PetCharacter.Object;

        o->m_bActionStart = true;
        o->Velocity       = m_motionRandom.Range(0, 9) + 20.f;
        o->Gravity        = 0.5f;

        PlayBuffer(SOUND_DSPIRIT_RUSH);
    }
    else if (m_PetCharacter.Object.AI == PET_ATTACK_MAGIC)
    {
        PlayBuffer(SOUND_DSPIRIT_MISSILE);
    }
}

void CSPetSystem::MoveInventory(void) {}

CSPetDarkSpirit::CSPetDarkSpirit(CHARACTER* c)
{
    m_PetType = PET_TYPE_DARK_SPIRIT;
    m_ownerLease = GameLogic::Pets::CharacterOwnerLease::Capture(c);
    m_motionRandom.Reset(static_cast<std::uint32_t>(c->Key) ^ 0xa47d6c21u);
    m_moveClock.Advance(WorldTime, [](double) {});

    m_PetCharacter.Object.BoneTransform = NULL;
    CreatePetPointer(MODEL_DARK_SPIRIT, (c->PositionX), (c->PositionY), 0.f);

    m_PetCharacter.Object.Position[2] += 300.f;
    m_PetCharacter.Object.CurrentAction = 0;
}

CSPetDarkSpirit::~CSPetDarkSpirit(void) = default;

CHARACTER* CSPetDarkSpirit::ResolvePetTarget()
{
    auto* target = GameLogic::Pets::ResolveLivingCharacter(m_targetLease);
    if (target || !m_targetLease.Captured())
        return target;

    m_targetLease = {};
    m_PetCharacter.TargetCharacter = -1;
    auto& object = m_PetCharacter.Object;
    object.m_bActionStart = false;
    if (object.AI == PET_ATTACK || object.AI == PET_ATTACK_MAGIC)
        SetAI(PET_FLYING);
    return nullptr;
}

void CSPetDarkSpirit::MovePet(void)
{
    if (!m_ownerLease.Resolve() || !m_PetCharacter.Object.Live)
        return;

    // Disarm immediately even if this frame does not reach a simulation tick.
    ResolvePetTarget();
    m_moveClock.Advance(WorldTime, [&](double tickMs) {
        auto* owner = m_ownerLease.Resolve();
        if (!owner || !m_PetCharacter.Object.Live)
            return;

        auto& object = m_PetCharacter.Object;
        m_previousPose.emplace(object.Position, object.Angle);
        // Character updates execute on the main thread before the pose batch.
        Render::Effects::Step::ReferenceTime reference(FPS_ANIMATION_FACTOR, WorldTime, tickMs);
        StepPet(*owner, ResolvePetTarget());
        AttackEffect(&m_PetCharacter, &object);
    });
}

namespace
{
constexpr float kNormalFlyRange = 150.0f;
constexpr float kRecallRange = kNormalFlyRange + 100.0f;
}

void CSPetDarkSpirit::StepPet(CHARACTER& owner, CHARACTER* target)
{
    auto& pet = m_PetCharacter;
    auto* object = &pet.Object;
    auto* ownerObject = &owner.Object;
    if (!Models || ownerObject->Type < 0 || ownerObject->Type >= MAX_MODELS ||
        g_isCharacterBuff(ownerObject, eDeBuff_Stun))
        return;

    auto& ownerModel = Models[ownerObject->Type];
    object->WeaponLevel = static_cast<std::uint8_t>(std::clamp(static_cast<int>(pet.Level), 0, 0xFF));
    UpdatePetDisposition(owner, target);
    UpdatePetAnimation();

    vec3_t destination;
    const bool pursuing = object->m_bActionStart && target;
    object->m_bActionStart = pursuing;
    VectorCopy(pursuing ? target->Object.Position : ownerObject->Position, destination);

    vec3_t offset;
    VectorSubtract(destination, object->Position, offset);
    const float rangeSquared = offset[0] * offset[0] + offset[1] * offset[1];
    switch (object->AI)
    {
        case PET_FLY:
        case PET_FLYING:
            StepFlight(owner, ownerModel, destination, rangeSquared);
            break;
        case PET_ATTACK:
        case PET_ESCAPE:
            StepAttack(destination, rangeSquared);
            break;
        case PET_ATTACK_MAGIC:
            if (target && pet.TargetCharacter == m_targetLease.Index())
            {
                const float angle = CreateAngle2D(object->Position, target->Object.Position);
                object->Angle[2] = TurnAngle2(object->Angle[2], angle, 40.0f);
            }
            break;
        case PET_STAND:
        case PET_STAND_START:
            StepLanding(*ownerObject, ownerModel);
            break;
    }

    if (object->AI >= PET_ATTACK && object->AI <= PET_ATTACK_MAGIC)
        pet.AttackTime = std::min(15.0f, pet.AttackTime + 1.0f);
    if (rand_fps_check(100) && rand_fps_check(60))
        PlayBuffer(SOUND_DSPIRIT_SHOUT, object);
    RecallIfSeparated(*ownerObject);
}

void CSPetDarkSpirit::StartPetPerch(const OBJECT& owner)
{
    auto& pet = m_PetCharacter.Object;
    const float dx = pet.Position[0] - owner.Position[0];
    const float dy = pet.Position[1] - owner.Position[1];
    const float distance = std::sqrt(dx * dx + dy * dy);

    SetAI(PET_STAND);
    if (distance > 50 || (pet.AI != PET_STAND_START && pet.AI >= PET_FLYING && pet.AI <= PET_STAND))
    {
        SetAI(PET_STAND_START);
        pet.Velocity = 3.0f;
    }
}

void CSPetDarkSpirit::UpdatePetDisposition(CHARACTER& owner, CHARACTER* target)
{
    auto& pet = m_PetCharacter;
    auto& object = pet.Object;
    if (!g_DuelMgr.IsPetDuelEnabled())
    {
        m_byCommand = 0;
        SendNormalPetCommand(m_PetType);
        g_DuelMgr.EnablePetDuel(TRUE);
    }

    const bool attacking = object.AI == PET_ATTACK || object.AI == PET_ESCAPE || object.AI == PET_ATTACK_MAGIC;
    const bool targetHidden = target && pet.TargetCharacter == m_targetLease.Index()
                              && g_isCharacterBuff(&target->Object, eBuff_Cloaking);
    if (attacking && (targetHidden || g_isCharacterBuff(&owner.Object, eBuff_Cloaking)))
    {
        pet.TargetCharacter = -1;
        SendNormalPetCommand(m_PetType);
        StartPetPerch(owner.Object);
    }

    const bool perching = object.AI == PET_STAND || object.AI == PET_STAND_START;
    if (owner.SafeZone && !perching)
        StartPetPerch(owner.Object);
    else if (!owner.SafeZone && perching)
        SetAI(PET_FLYING);
}

void CSPetDarkSpirit::UpdatePetAnimation()
{
    auto* o = &m_PetCharacter.Object;
    if (PlayAnimation(o))
        return;

    switch (o->AI)
    {
        case PET_FLY:
            SetAction(o, 0);
            break;
        case PET_FLYING:
            SetAction(o, 1);
            break;
        case PET_STAND:
            SetAction(o, 2);
            break;
        case PET_STAND_START:
            SetAction(o, 1);
            break;
        case PET_ATTACK:
        case PET_ESCAPE:
            SetAction(o, 3);
            break;
        default:
            SetAction(o, 0);
            break;
    }
}

void CSPetDarkSpirit::StepFlight(CHARACTER& owner, BMD& ownerModel, vec3_t targetPosition, float distanceSquared)
{
    auto* o = &m_PetCharacter.Object;
    auto* Owner = &owner.Object;
    const bool distant = distanceSquared >= kNormalFlyRange * kNormalFlyRange;
    o->m_bActionStart = false;

    vec3_t p, Pos, Light;
    Vector(0.3f, 0.4f, 0.7f, Light);
    Vector(0.f, 0.f, 0.f, p);

    const int petNumBones = (o->Type >= 0 && o->Type < MAX_MODELS) ? Models[o->Type].NumBones : 0;
    if (!g_isCharacterBuff(Owner, eBuff_Cloaking) && o->BoneTransform != nullptr && petNumBones > 0)
    {
        const int maxBoneIndex = std::min(65, petNumBones - 1);
        for (int i = 0; i < 1; ++i)
        {
            ownerModel.TransformPosition(o->BoneTransform[Random::RangeInt(0, maxBoneIndex)], p, Pos);

            CreateParticleFpsChecked(BITMAP_SPARK + 1, Pos, o->Angle, Light, 5, 0.8f);
        }
    }

    if (distant)
    {
        float Angle = CreateAngle2D(o->Position, targetPosition);
        o->Angle[2] = TurnAngle2(o->Angle[2], Angle, m_motionRandom.Range(0, 14) + 5.f);
    }
    AngleMatrix(o->Angle, o->Matrix);

    vec3_t Direction;
    VectorRotate(o->Direction, o->Matrix, Direction);
    VectorAdd(o->Position, Direction, o->Position);

    const bool raisedSeat = owner.Helper.Type == ITEM_DARK_HORSE_ITEM || gMapManager.WorldActive == WD_55LOGINSCENE;
    const float seatHeight = raisedSeat ? 350.0f : 250.0f;
    UpdateFlightSpeed(targetPosition[2] + seatHeight, distant);

    const int nextAction = o->Direction[1] < -12.0f ? PET_FLYING : PET_FLY;
    if (o->AI != nextAction)
        SetAI(nextAction);
}

void CSPetDarkSpirit::UpdateFlightSpeed(float Height, bool distant)
{
    auto* o = &m_PetCharacter.Object;
    int speedRandom     = 28;
    if (o->Position[2] < Height)
    {
        speedRandom = 10;
        o->Angle[0] -= 2.f;
        if (o->Angle[0] < -15.f)
            o->Angle[0] = -15.f;
    }
    else if (o->Position[2] > Height + 100)
    {
        speedRandom = 20;
        o->Angle[0] += 2.f;
        if (o->Angle[0] > 15.f)
            o->Angle[0] = 15.f;
    }

    float Speed = 0;
    if (m_motionRandom.OneIn(static_cast<std::uint32_t>(speedRandom)))
    {
        if (distant)
        {
            Speed = -(m_motionRandom.Range(0, 63) + 128.f) * 0.1f;
        }
        else
        {
            Speed = -(m_motionRandom.Range(0, 7) + 32.f) * 0.1f;
            o->Angle[2] += m_motionRandom.Range(0, 59) * FPS_ANIMATION_FACTOR;
        }

        Speed += o->Direction[1] * FPS_ANIMATION_FACTOR;
        Speed = Speed / 2.f;

        o->Direction[0] = 0.f;
        o->Direction[1] = Speed;
        o->Direction[2] = m_motionRandom.Range(-32, 31) * 0.1f;
    }
}

void CSPetDarkSpirit::StepAttack(vec3_t targetPosition, float distanceSquared)
{
    auto* o = &m_PetCharacter.Object;
    vec3_t p, Pos;

    AngleMatrix(o->Angle, o->Matrix);
    Vector(0.f, -o->Velocity, 0.f, p);
    VectorRotate(p, o->Matrix, Pos);
    VectorAddScaled(o->Position, Pos, o->Position, FPS_ANIMATION_FACTOR);

    if (o->AI == PET_ATTACK)
    {
        targetPosition[2] += 50.f * FPS_ANIMATION_FACTOR;
        float Distance = MoveHumming(o->Position, o->Angle, targetPosition, o->Velocity);
        if (Distance < 20 || o->LifeTime > 20)
        {
            SetAI(PET_ESCAPE);
            o->Angle[0] = -45.f;
            if (m_byCommand != PET_CMD_TARGET)
            {
                o->m_bActionStart = false;
            }
        }
        o->Velocity += o->Gravity * FPS_ANIMATION_FACTOR;
        o->Gravity += 0.2f * FPS_ANIMATION_FACTOR;
        o->LifeTime += FPS_ANIMATION_FACTOR;
    }
    else if (o->AI == PET_ESCAPE)
    {
        if (distanceSquared >= kRecallRange * kRecallRange)
        {
            SetAI(PET_FLYING);
        }
        o->Velocity -= 1.f * FPS_ANIMATION_FACTOR;
    }
    SetAction(o, 3);
}

void CSPetDarkSpirit::StepLanding(OBJECT& owner, BMD& ownerModel)
{
    auto* o = &m_PetCharacter.Object;
    if (o->AI == PET_STAND)
    {
        vec3_t p;

        Vector(-10.f, 0.f, 10.f, p);
        if (owner.BoneTransform != nullptr && 37 < ownerModel.NumBones)
        {
            ownerModel.TransformPosition(owner.BoneTransform[37], p, o->Position, true);
        }
        else
        {
            VectorCopy(owner.Position, o->Position);
        }
        VectorCopy(owner.Angle, o->Angle);
        o->Angle[2] -= 120.f;
    }
    else if (o->AI == PET_STAND_START)
    {
        vec3_t p, Pos;

        AngleMatrix(o->Angle, o->Matrix);
        if (o->Velocity != 0.0f)
        {
            Vector(0.f, -o->Velocity, 0.f, p);
            VectorRotate(p, o->Matrix, Pos);
            VectorAddScaled(o->Position, Pos, o->Position, FPS_ANIMATION_FACTOR);
        }
        Vector(0.f, 0.f, 0.f, p);
        if (owner.BoneTransform != nullptr && 42 < ownerModel.NumBones)
        {
            ownerModel.TransformPosition(owner.BoneTransform[42], p, Pos, true);
        }
        else
        {
            VectorCopy(owner.Position, Pos);
        }

        float Distance = MoveHumming(o->Position, o->Angle, Pos, o->Velocity);
        o->Velocity += FPS_ANIMATION_FACTOR;
        if (Distance < 50)
        {
            SetAI(PET_STAND);
        }
    }
}

void CSPetDarkSpirit::RecallIfSeparated(OBJECT& owner)
{
    auto* o = &m_PetCharacter.Object;
    vec3_t Range;
    VectorSubtract(owner.Position, o->Position, Range);
    float Distance = Range[0] * Range[0] + Range[1] * Range[1];
    if (o->Position[2] < (owner.Position[2] - 200.f) || Distance > 409600.f)
    {
        o->LifeTime += FPS_ANIMATION_FACTOR;
    }
    if (o->LifeTime > 90)
    {
        o->LifeTime = 0;
        VectorCopy(owner.Position, o->Position);
        o->Position[2] += 250.f * FPS_ANIMATION_FACTOR;
    }
}

void CSPetDarkSpirit::CalcPetInformation(const PET_INFO& Petinfo) {}

void CSPetDarkSpirit::RenderPetInventory(void)
{
    RenderCmdType();
}

void CSPetDarkSpirit::RenderPet(int PetState)
{
    const auto* owner = m_ownerLease.Resolve();
    auto& object = m_PetCharacter.Object;
    if (!owner || !object.Live || (owner->Object.Type != MODEL_PLAYER && object.Type != MODEL_DARK_SPIRIT))
        return;

    const GameLogic::Pets::RenderPose latest(object.Position, object.Angle);
    const GameLogic::Pets::ScopedDrawPose drawPose(object.Position, object.Angle, m_previousPose.value_or(latest),
                                                    m_moveClock.Blend(WorldTime));
    const bool previousVisible = object.Visible;
    const bool visible = TestFrustrum2D(object.Position[0] * 0.01f, object.Position[1] * 0.01f, -20.f);
    if (!visible)
    {
        object.Visible = previousVisible;
        return;
    }

    const auto previousLevel = object.WeaponLevel;
    object.Visible = true;
    if (m_pPetInfo)
        object.WeaponLevel = static_cast<std::uint8_t>(m_pPetInfo->m_wLevel & 0xFF);
    RenderObject(&object, false, 0, PetState);
    object.WeaponLevel = previousLevel;
    object.Visible = previousVisible;
}

void CSPetDarkSpirit::EmitMagicImpactEffect(OBJECT& petObject, BMD& petModel, OBJECT& targetObject)
{
    Render::Skeletal::ScopedLinkedPose poseScope(petModel);
    if (!poseScope)
        return;

    VectorCopy(petObject.Position, petModel.BodyOrigin);
    petModel.BodyScale = petObject.Scale;
    petModel.CurrentAction = petObject.CurrentAction;
    petModel.Animation(BoneTransform, petObject.AnimationFrame, petObject.PriorAnimationFrame, petObject.PriorAction,
                       petObject.Angle, petObject.HeadAngle);
    OBB_t obb{};
    vec3_t zero{};
    petModel.Transform(BoneTransform, zero, zero, &obb, false);
    petModel.RenderMeshEffect(1, BITMAP_LIGHT, 1, petObject.Angle, &targetObject);
}

void CSPetDarkSpirit::Eff_LevelUp(void)
{
    OBJECT* o = &m_PetCharacter.Object;

    vec3_t Angle    = {0.f, 0.f, 0.f};
    vec3_t Position = {o->Position[0], o->Position[1], o->Position[2]};

    for (int i = 0; i < 5; ++i)
    {
        CreateJoint(BITMAP_FLARE, Position, Position, Angle, 0, o, 40, 2);
    }
}

void CSPetDarkSpirit::Eff_LevelDown(void)
{
    OBJECT* o = &m_PetCharacter.Object;

    vec3_t Position = {o->Position[0], o->Position[1], o->Position[2]};

    for (int i = 0; i < 15; ++i)
    {
        CreateJoint(BITMAP_FLARE, Position, o->Position, o->Angle, 0, o, 40, 2);
    }
}

void CSPetDarkSpirit::RenderCmdType(void)
{
    float x, y, Width, Height;
    float PartyWidth = 0.f;

    g_pRenderText->SetFont(g_hFontBold);
    g_pRenderText->SetTextColor(220, 220, 220, 255);
    g_pRenderText->SetBgColor(0, 0, 0, 128);

    if (PartyNumber > 0)
    {
        PartyWidth = 50.f;
    }
    if ((Hero->Helper.Type >= MODEL_GUARDIAN_ANGEL && Hero->Helper.Type <= MODEL_DARK_HORSE_ITEM) ||
        Hero->Helper.Type == MODEL_HORN_OF_FENRIR)
    {
        PartyWidth += 60.f;
    }

    int Dur  = 255;
    Width    = 50;
    Height   = 2;
    x        = GetScreenWidth() - Width - PartyWidth - 15;
    y        = 4;
    int Life = CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT].Durability * (int)Width / Dur;

    EnableAlphaTest();

    g_pRenderText->RenderText((int)x + 50, (int)y, I18N::Game::DarkRaven, 0, 0, RT3_WRITE_RIGHT_TO_LEFT);

    RenderBar(x, y + 12, Width, Height, (float)Life);

    glColor3f(1.f, 1.f, 1.f);

    Width  = 20.f;
    Height = 28.f;
    x      = GetScreenWidth() - Width - PartyWidth - 65.f;
    y      = 5.f;
    RenderBitmap(BITMAP_SKILL_INTERFACE + 2, (float)x, (float)y, (float)Width - 4, (float)Height - 8,
                 (((m_byCommand) % 8) * 32 + 6.f) / 256.f, (((m_byCommand) / 8) * Height + 3.f) / 256.f, Width / 256.f,
                 (Height - 1.f) / 256.f);

    Width -= 8.f;
    Height -= 8.f;

    if (MouseX >= x && MouseX <= x + Width && MouseY >= y && MouseY <= y + Height)
    {
        RenderTipText((int)x, (int)(y + Height), I18N::Game::Lookup(1219 + m_byCommand));
    }
}

void CSPetDarkSpirit::AttackEffect(CHARACTER* c, OBJECT* o)
{
    const auto* owner = m_ownerLease.Resolve();
    auto* target = GameLogic::Pets::ResolveLivingCharacter(m_targetLease);
    if (!owner || o->Type < 0 || o->Type >= MAX_MODELS)
        return;

    BMD*   b = &Models[o->Type];
    vec3_t p, Pos, Light;

    switch (o->AI)
    {
        case PET_ATTACK:
            if (c->AttackTime >= 0 && c->AttackTime <= 2 && target != nullptr)
            {
                // Exactly one reference burst per simulation tick during the lunge.
                for (int i = 0; i < 10; i++)
                    CreateJoint(BITMAP_LIGHT, o->Position, o->Position, o->Angle, 1, nullptr,
                                Random::RangeFloat(0, 39) + 20.f);

                if (c->CheckAttackTime(1))
                {
                    vec3_t Angle, Light;

                    Vector(45.f, Random::RangeFloat(0, 179) - 90.f, 0.f, Angle);
                    Vector(1.f, 0.8f, 0.6f, Light);
                    CreateEffect(MODEL_DARKLORD_SKILL, o->Position, Angle, Light, 3);
                    c->SetLastAttackEffectTime();
                }
            }
            if (c->AttackTime > 3 && static_cast<int>(c->AttackTime) % 2)
            {
                if (o->Position[2] > (owner->Object.Position[2] + 100.f) && o->BoneTransform != nullptr &&
                    6 < b->NumBones)
                {
                    Vector(50.f, 0.f, 0.f, p);
                    b->TransformPosition(o->BoneTransform[6], p, Pos);

                    CreateEffect(MODEL_AIR_FORCE, Pos, o->Angle, o->Light, 0, o);
                }
            }
            break;

        case PET_ATTACK_MAGIC:
            if (c->AttackTime < 15)
            {
                if (o->BoneTransform != NULL)
                {
                    Vector(1.f, 0.6f, 0.4f, Light);
                    Vector(0.f, 0.f, 0.f, p);
                    for (int i = Random::RangeInt(0, 1); i < 66 && i < b->NumBones; i += 2)
                    {
                        if (!b->Bones[i].Dummy)
                        {
                            b->TransformPosition(o->BoneTransform[i], p, Pos);
                            CreateParticleFpsChecked(BITMAP_LIGHT, Pos, o->Angle, Light, 6, 1.3f);
                        }
                    }
                }
            }
            else if (c->AttackTime >= 15)
            {
                if (target && c->TargetCharacter == m_targetLease.Index())
                    EmitMagicImpactEffect(*o, *b, target->Object);
                SetAI(PET_FLYING);
                c->AttackTime           = 0;
                c->LastAttackEffectTime = -1;
            }
            break;

        default:
            break;
    }
}
