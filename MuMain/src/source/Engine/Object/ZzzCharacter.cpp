// Character pipeline entry map. Slot order is draw order; slot numbers are not durable identities.
// MoveCharactersClient: update, visibility and animation scheduling. RenderCharactersClient: draw the resulting poses.
// CharacterPlayerActions owns player poses; CharacterAttackStages owns their timed impact transitions.
// CharacterMonsterAttackVisuals and CharacterSkillResolution emit monster and skill effects.
// CharacterIdleAndBlur and CharacterMotionVisuals drive idle, movement and their effects.
// CharacterLinkedEquipment renders attached meshes. This unit composes the final avatar and manages roster lifetime.
#include "stdafx.h"
#include "Core/Time/FrameScaling.h"
#include <execution>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <span>
#include <utility>
#include "UI/Chat/Chat.h"
#include "Core/Globals/_enum.h"
#ifdef _WIN32
#include <eh.h>
#endif
#include "UI/Legacy/UIManager.h"
#include "Guild/GuildCache.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Models/BMDPoseDispatch.h"
#include "Render/Models/BMDPoseMath.h"
#include "Render/Models/BMDPreparedPose.h"
#include "Render/Models/ScopedLinkedPose.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/PlayerActionState.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Scenes/SceneCore.h"
#include "Scenes/MainScene.h"
#include "Audio/DSPlaySound.h"
#include "I18N/All.h"

#include "Engine/Physics/PhysicsManager.h"
#include "Engine/AI/GOBoid.h"
#include "GameLogic/Items/CSItemOption.h"

// Phase 5: Camera system includes for 3D frustum culling
#include "Camera/CameraManager.h"
#include "Camera/ICamera.h"
#include "Engine/Object/CullingConstants.h"

// DevEditor function declarations
#ifdef _EDITOR
extern "C" bool DevEditor_ShouldShowCharacterPickBoxes();

static bool s_bShowCharacterPickBoxes = false;
#endif

namespace
{
// Character selection screen: generous axis-aligned pick box dimensions.
constexpr float CHARSCENE_PICK_MIN_HEIGHT = 300.0f;
constexpr float CHARSCENE_PICK_HALF_WIDTH = 72.0f;
}

void BuildCharacterScenePickOBB(const OBJECT* o, OBB_t& outOBB)
{
    float charHeight = Models[o->Type].fTransformedSize * 2.0f;
    if (charHeight < CHARSCENE_PICK_MIN_HEIGHT)
        charHeight = CHARSCENE_PICK_MIN_HEIGHT;

    outOBB.StartPos[0] = o->Position[0] - CHARSCENE_PICK_HALF_WIDTH;
    outOBB.StartPos[1] = o->Position[1] - CHARSCENE_PICK_HALF_WIDTH;
    outOBB.StartPos[2] = o->Position[2];
    outOBB.XAxis[0]    = CHARSCENE_PICK_HALF_WIDTH * 2.0f;
    outOBB.XAxis[1]    = 0.0f;
    outOBB.XAxis[2]    = 0.0f;
    outOBB.YAxis[0]    = 0.0f;
    outOBB.YAxis[1]    = CHARSCENE_PICK_HALF_WIDTH * 2.0f;
    outOBB.YAxis[2]    = 0.0f;
    outOBB.ZAxis[0]    = 0.0f;
    outOBB.ZAxis[1]    = 0.0f;
    outOBB.ZAxis[2]    = charHeight;
}

#ifdef _EDITOR
// Declared at file scope -- an `extern` inside an anonymous namespace would give
// the symbol internal linkage and fail to resolve against the real global.
extern EGameScene SceneFlag;

namespace
{
// Draws the pick volume used by SelectCharacter as a wireframe box.
// Main scene: model OBB. Character scene: our synthesized box.
void RenderCharacterPickBoxDebug(const OBJECT* o)
{
    if (SceneFlag == CHARACTER_SCENE)
    {
        OBB_t pickBox;
        BuildCharacterScenePickOBB(o, pickBox);
        RenderDebugBox(pickBox.StartPos, pickBox.XAxis[0], pickBox.YAxis[1], pickBox.ZAxis[2], 0.0f, 1.0f, 1.0f);
    }
    else
    {
        RenderDebugBox(o->OBB.StartPos, o->OBB.XAxis[0], o->OBB.YAxis[1], o->OBB.ZAxis[2], 0.0f, 1.0f, 1.0f);
    }
}
}
#endif

#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "GameLogic/Pets/w_PetProcess.h"
#include "Character/CSParts.h"
#include "Render/Models/BoneManager.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Core/Input/Input.h"
#include "GameLogic/Items/ChangeRingManager.h"
#include "GameLogic/Events/Event.h"
#include "GameLogic/Social/PartyManager.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "GameLogic/Skills/SummonSystem.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Character/CharacterManager.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "GameLogic/Combat/DuelMgr.h"
#include "GameLogic/Social/MonkSystem.h"
#include "UI/NewUI/NewUISystem.h"

CHARACTER*               CharactersClient;
CHARACTER                CharacterView;
CHARACTER*               Hero;
Script_Skill             MonsterSkill[MODEL_MONSTER_END];
extern CKanturuDirection KanturuDirection;
float                    g_fBoneSave[10][3][4];
int          EquipmentLevelSet  = 0;
bool         g_bAddDefense      = false;
int          g_iLimitAttackTime = 15;

#include "Engine/Object/CharacterPipelineInternal.h"
#include "Engine/Object/CharacterFrameRoster.h"

static wchar_t g_chStar[10] = {10, 18, 37, 38, 51, 52, 58, 59, 66, 24};

// The haptics source contract follows these actual, reachable basic-attack poses.
namespace
{
// BEGIN BASIC ATTACK POSES
void SetFenrirBasicAttackPose(CHARACTER* c)
{
    if (c->Weapon[0].Type >= MODEL_SPEAR && c->Weapon[0].Type < MODEL_DOUBLE_POLEAXE)
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_SPEAR);
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_BOW)
    {
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_BOW);
    }
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_CROSSBOW)
    {
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_CROSSBOW);  //석궁공격
    }
    else
    {
        if (c->Weapon[0].Type != -1 && c->Weapon[1].Type != -1)
            SetAction(&c->Object, PLAYER_FENRIR_ATTACK_TWO_SWORD);
        else if (c->Weapon[0].Type != -1 && c->Weapon[1].Type == -1)
            SetAction(&c->Object, PLAYER_FENRIR_ATTACK_ONE_SWORD);
        else if (c->Weapon[0].Type == -1 && c->Weapon[1].Type != -1 &&
                 (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER))
            SetAction(&c->Object, PLAYER_RAGE_FENRIR_ATTACK_RIGHT);
        else if (c->Weapon[0].Type == -1 && c->Weapon[1].Type != -1)
            SetAction(&c->Object, PLAYER_FENRIR_ATTACK_ONE_SWORD);
        else
            SetAction(&c->Object, PLAYER_FENRIR_ATTACK);
    }

    if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD)
    {
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_DARKLORD_SWORD);
    }
}

void SetSmallMountBasicAttackPose(CHARACTER* c)
{
    if (c->Weapon[0].Type >= MODEL_SPEAR && c->Weapon[0].Type < MODEL_DOUBLE_POLEAXE)
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_SPEAR);
    else if (c->Weapon[0].Type >= MODEL_DOUBLE_POLEAXE && c->Weapon[0].Type < MODEL_SPEAR + MAX_ITEM_INDEX)
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_SCYTHE);
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_BOW)
    {
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_BOW);
    }
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_CROSSBOW)
    {
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_CROSSBOW);
    }
    else
    {
        if (c->Weapon[0].Type == -1)
        {
            if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
                SetAction(&c->Object, PLAYER_RAGE_UNI_ATTACK);
            else
                SetAction(&c->Object, PLAYER_ATTACK_RIDE_SWORD);
        }
        else
        {
            if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
            {
                if (!ItemAttribute[c->Weapon[0].Type - MODEL_ITEM].TwoHand)
                    SetAction(&c->Object, PLAYER_RAGE_UNI_ATTACK);
                else
                    SetAction(&c->Object, PLAYER_RAGE_UNI_ATTACK_ONE_RIGHT);
            }
            else
            {
                if (!ItemAttribute[c->Weapon[0].Type - MODEL_ITEM].TwoHand)
                    SetAction(&c->Object, PLAYER_ATTACK_RIDE_SWORD);
                else
                    SetAction(&c->Object, PLAYER_ATTACK_RIDE_TWO_HAND_SWORD);
            }
        }
    }
}

void SetGroundSwordAttackPose(CHARACTER* c)
{
    if (!ItemAttribute[c->Weapon[0].Type - MODEL_ITEM].TwoHand)
    {
        if (c->Weapon[1].Type >= MODEL_SWORD && c->Weapon[1].Type < MODEL_MACE + MAX_ITEM_INDEX)
        {
            switch (c->SwordCount % 4)
            {
                case 0:
                    SetAction(&c->Object, PLAYER_ATTACK_SWORD_RIGHT1);
                    break;
                case 1:
                    SetAction(&c->Object, PLAYER_ATTACK_SWORD_LEFT1);
                    break;
                case 2:
                    SetAction(&c->Object, PLAYER_ATTACK_SWORD_RIGHT1 + 1);
                    break;
                case 3:
                    SetAction(&c->Object, PLAYER_ATTACK_SWORD_LEFT1 + 1);
                    break;
            }
        }
        else
            SetAction(&c->Object, PLAYER_ATTACK_SWORD_RIGHT1 + c->SwordCount % 2);
    }
    else if (c->Weapon[0].Type == MODEL_DARK_REIGN_BLADE || c->Weapon[0].Type == MODEL_RUNE_BLADE ||
             c->Weapon[0].Type == MODEL_EXPLOSION_BLADE || c->Weapon[0].Type == MODEL_SWORD_DANCER)
    {
        SetAction(&c->Object, PLAYER_ATTACK_TWO_HAND_SWORD_TWO);
    }
    else
    {
        SetAction(&c->Object, PLAYER_ATTACK_TWO_HAND_SWORD1 + c->SwordCount % 3);
    }
}

void SetGroundBasicAttackPose(CHARACTER* c)
{
    if (c->Weapon[0].Type == -1 && c->Weapon[1].Type == -1)
    {
        SetAction(&c->Object, PLAYER_ATTACK_FIST);
    }
    else
    {
        if (c->Weapon[0].Type >= MODEL_SWORD && c->Weapon[0].Type < MODEL_MACE + MAX_ITEM_INDEX)
        {
            SetGroundSwordAttackPose(c);
        }
        else if (c->Weapon[1].Type >= MODEL_SWORD && c->Weapon[1].Type < MODEL_MACE + MAX_ITEM_INDEX)
        {
            SetAction(&c->Object, PLAYER_ATTACK_SWORD_LEFT1 + rand() % 2);
        }
        else if (c->Weapon[0].Type >= MODEL_STAFF && c->Weapon[0].Type < MODEL_STAFF + MAX_ITEM_INDEX)
        {
            if (!ItemAttribute[c->Weapon[0].Type - MODEL_ITEM].TwoHand)
                SetAction(&c->Object, PLAYER_ATTACK_SWORD_RIGHT1 + rand() % 2);
            else
                SetAction(&c->Object, PLAYER_SKILL_WEAPON1 + rand() % 2);
        }
        else if (c->Weapon[0].Type == MODEL__SPEAR || c->Weapon[0].Type == MODEL_DRAGON_LANCE)
            SetAction(&c->Object, PLAYER_ATTACK_SPEAR1);
        else if (c->Weapon[0].Type >= MODEL_SPEAR && c->Weapon[0].Type < MODEL_SPEAR + MAX_ITEM_INDEX)
            SetAction(&c->Object, PLAYER_ATTACK_SCYTHE1 + c->SwordCount % 3);
        else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_BOW)
        {
            if (c->Wing.Type != -1)
                SetAction(&c->Object, PLAYER_ATTACK_FLY_BOW);
            else
                SetAction(&c->Object, PLAYER_ATTACK_BOW);
        }
        else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_CROSSBOW)
        {
            if (c->Wing.Type != -1)
                SetAction(&c->Object, PLAYER_ATTACK_FLY_CROSSBOW);
            else
                SetAction(&c->Object, PLAYER_ATTACK_CROSSBOW);
        }
        else
            SetAction(&c->Object, PLAYER_ATTACK_FIST);
    }
}

void SetAvatarBasicAttackPose(CHARACTER* c)
{
    SetAttackSpeed();
    const int mountType = c->Helper.Type;

    if (mountType == MODEL_HORN_OF_FENRIR && !c->SafeZone)
        SetFenrirBasicAttackPose(c);
    else if (mountType == MODEL_DARK_HORSE_ITEM && !c->SafeZone)
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_HORSE_SWORD);
    else if ((mountType == MODEL_HORN_OF_UNIRIA || mountType == MODEL_HORN_OF_DINORANT) && !c->SafeZone)
        SetSmallMountBasicAttackPose(c);
    else
        SetGroundBasicAttackPose(c);
}
// END BASIC ATTACK POSES
}

void SetPlayerAttack(CHARACTER* c)
{
    auto* object = &c->Object;
    if (object->Type == MODEL_PLAYER)
        SetAvatarBasicAttackPose(c);
    else
        Engine::Characters::Actions::SetNonPlayerBasicAttack(c, object);

    Engine::Characters::Actions::PlayBasicAttackSound(c, object);
    ++c->SwordCount;
}

namespace
{
using Engine::Characters::FrameEntry;
Engine::Characters::FrameRoster<MAX_CHARACTERS_CLIENT> frameRoster;
CHARACTER* lastRoster = nullptr;

bool CaptureLiveSlot(FrameEntry& entry)
{
    return Engine::Characters::CaptureLiveEntry(entry, CharactersClient[entry.slot].Object, g_Camera.Position);
}

template <class Visitor>
void VisitLiveCharacters(Visitor&& visitor)
{
    if (lastRoster != CharactersClient)
    {
        frameRoster.Invalidate();
        lastRoster = CharactersClient;
    }
    frameRoster.ForEach(CaptureLiveSlot, [&](FrameEntry& entry) {
        auto& character = CharactersClient[entry.slot];
        if (character.Object.Live)
            visitor(character, entry);
    });
}

bool CharacterInGroundFrustum(const OBJECT& object)
{
    return TestFrustrum2D(object.Position[0] * 0.01f, object.Position[1] * 0.01f, -20.f);
}

void MarkOccupancyAndVisibility(CHARACTER& character, FrameEntry& entry)
{
    auto& object = character.Object;
    if (!character.Dead && object.Kind != KIND_TRAP)
    {
        const int cell = TERRAIN_INDEX_REPEAT(character.PositionX, character.PositionY);
        TerrainWall[cell] |= TW_CHARACTER;
    }
    entry.visible = CharacterInGroundFrustum(object);
    entry.sampledFrustum = true;
    object.Visible = entry.visible;
}

void AdvanceLiveCharacter(CHARACTER& character, bool visible)
{
    auto* object = &character.Object;
    object->Visible = visible;
    MoveMonsterClient(&character, object);
    MoveCharacter(&character, object);
    MoveCharacterVisual(&character, object);
    battleCastle::MoveBattleCastleMonster(&character, object);
}

void UpdateRosterAnimation();
}

void MoveCharacterClient(CHARACTER* character)
{
    if (character->Object.Live)
        AdvanceLiveCharacter(*character, CharacterInGroundFrustum(character->Object));
}

void MoveCharactersClient()
{
    for (int cell = 0; cell < TERRAIN_SIZE * TERRAIN_SIZE; ++cell)
        if (TerrainWall[cell] & TW_CHARACTER)
            TerrainWall[cell] -= TW_CHARACTER;

    frameRoster.Invalidate();
    VisitLiveCharacters(MarkOccupancyAndVisibility);
    VisitLiveCharacters([](CHARACTER& character, FrameEntry& entry) {
        const auto& object = character.Object;
        const bool samePosition = entry.x == object.Position[0] && entry.y == object.Position[1];
        const bool visible = entry.sampledFrustum && samePosition ? entry.visible : CharacterInGroundFrustum(object);
        AdvanceLiveCharacter(character, visible);
    });
    UpdateRosterAnimation();
    MoveBlurs();
}

// TEMP diagnostic (2026-07-31, Devil Square FPS investigation) — active-character count and
// which animation path was taken this tick, read by the debug HUD (SceneManager.cpp).
size_t g_LastActiveCharacterCount = 0;
bool   g_LastAnimationWasParallel = false;

namespace
{
using Render::Skeletal::Pose::PreparedPose;
struct CharacterPoseJob
{
    OBJECT* object;
    PreparedPose* prepared;
};
std::array<PreparedPose, MAX_CHARACTERS_CLIENT> characterPreparedPoses{};

bool CharacterPoseWorthPrecomputing(const OBJECT& object, const ICamera* camera)
{
    if (!object.Live || !object.Visible || !object.BoneTransform || object.Type < 0 || object.Type >= MAX_MODELS)
        return false;
    if (!camera)
        return true;

    // Circumscribe all eight local bounds corners around the object's origin.
    // This only influences eager scheduling; the object's render/effects
    // still run their normal on-demand pose path when visibility requires it.
    float squaredRadius = 0.f;
    for (int axis = 0; axis < 3; ++axis)
    {
        const float extent = std::max(std::abs(object.BoundingBoxMin[axis]), std::abs(object.BoundingBoxMax[axis]));
        squaredRadius += extent * extent;
    }
    const float radius = std::sqrt(squaredRadius) * std::max(1.f, std::abs(object.Scale));
    return !std::isfinite(radius) || radius <= 0.f || !camera->ShouldCullObject(object.Position, radius);
}

void EvaluateCharacterPose(void* context, std::size_t index)
{
    auto& job = static_cast<CharacterPoseJob*>(context)[index];
    auto& object = *job.object;
    BMD& model = Models[object.Type];
    if (model.NumBones <= 0)
        return;

    model.Animation(object.BoneTransform, object.AnimationFrame, object.PriorAnimationFrame, object.PriorAction,
                    object.Angle, object.HeadAngle, false, false, nullptr, object.CurrentAction);
    object.EnableBoneMatrix = true;
    if (job.prepared)
    {
        *job.prepared = {&model, object.BoneTransform, model.Bones, model.Actions, object.CurrentAction,
                         object.PriorAction, object.AnimationFrame, object.PriorAnimationFrame, model.BodyHeight,
                         model.BoneHead, model.NumBones, model.NumActions,
                         {object.Angle[0], object.Angle[1], object.Angle[2]},
                         {object.HeadAngle[0], object.HeadAngle[1], object.HeadAngle[2]}, {}};
        std::memcpy(job.prepared->placement, ParentMatrix, sizeof(ParentMatrix));
    }
}
}

namespace
{
struct PoseBatch
{
    std::array<CharacterPoseJob, MAX_CHARACTERS_CLIENT> jobs;
    std::size_t count = 0;
    const ICamera* camera = CameraManager::Instance().GetActiveCamera();
    Render::Skeletal::Pose::Matrix callerPlacement;
};

void QueueCharacterPose(PoseBatch& batch, OBJECT& object, PreparedPose* previous)
{
    object.EnableBoneMatrix = false;
    if (previous)
        previous->model = nullptr;
    if (!CharacterPoseWorthPrecomputing(object, batch.camera))
        return;
    CharacterPoseJob job{&object, previous};
    if (batch.count < batch.jobs.size())
        batch.jobs[batch.count++] = job;
    else
        EvaluateCharacterPose(&job, 0);
}
}

extern bool g_bDisableAnimationTaskPool;

namespace
{
void RunCharacterPoses(PoseBatch& batch)
{
    g_LastActiveCharacterCount = batch.count;
    g_LastAnimationWasParallel = false;
    constexpr std::size_t kParallelAnimationThreshold = 20;
    if (!g_bDisableAnimationTaskPool && batch.count >= kParallelAnimationThreshold)
    {
        static Render::Skeletal::Pose::Dispatch dispatch;
        g_LastAnimationWasParallel = dispatch.Run(batch.jobs.data(), batch.count, EvaluateCharacterPose);
    }
    if (!g_LastAnimationWasParallel)
        for (std::size_t index = 0; index < batch.count; ++index)
            EvaluateCharacterPose(batch.jobs.data(), index);
    std::memcpy(ParentMatrix, batch.callerPlacement, sizeof(ParentMatrix));
}

void UpdateRosterAnimation()
{
    PoseBatch batch;
    std::memcpy(batch.callerPlacement, ParentMatrix, sizeof(ParentMatrix));
    VisitLiveCharacters([&](CHARACTER& character, FrameEntry& entry) {
        QueueCharacterPose(batch, character.Object, &characterPreparedPoses[entry.slot]);
    });
    RunCharacterPoses(batch);
}
}

void UpdateCharactersAnimationParallel(std::span<CHARACTER> characters)
{
    // Standalone animation callers can supply a subspan or a roster larger than the game pool.
    PoseBatch batch;
    std::memcpy(batch.callerPlacement, ParentMatrix, sizeof(ParentMatrix));
    const bool gameplayRoster = characters.data() == CharactersClient;
    // Legacy callers may prepare only a prefix: untouched slots must not reuse poses from a prior call.
    if (gameplayRoster)
        for (std::size_t slot = characters.size(); slot < characterPreparedPoses.size(); ++slot)
            characterPreparedPoses[slot].model = nullptr;
    for (std::size_t index = 0; index < characters.size(); ++index)
    {
        auto* pose = gameplayRoster && index < characterPreparedPoses.size() ? &characterPreparedPoses[index] : nullptr;
        QueueCharacterPose(batch, characters[index].Object, pose);
    }
    RunCharacterPoses(batch);
}

void WaitCharactersAnimation()
{
    // Compatibility entry point: character jobs now join before movement,
    // effects or render code may mutate the same model and object state.
}

namespace
{
void RenderGoldenDragonAura(OBJECT* object, BMD* model, vec3_t relativePosition)
{
    constexpr float kFireEffectScaleFactor = 1.6f;
    constexpr int kGlowBones[] = {0, 4, 57, 60, 87};
    constexpr int kFireBones[] = {57, 60, 66, 78, 91};
    constexpr int kEmitFireReferenceFrames = 1;
    const float effectScale = object->Scale * kFireEffectScaleFactor;
    vec3_t light;
    vec3_t position;

    Vector(0.f, 0.f, 0.f, relativePosition);
    Vector(1.0f, 0.6f, 0.1f, light);
    for (int bone : kGlowBones)
    {
        model->TransformPosition(object->BoneTransform[bone], relativePosition, position, true);
        CreateSprite(BITMAP_LIGHTMARKS, position, 2.5f, light, object);
    }

    Vector(1.0f, 0.8f, 0.1f, light);
    if (!rand_fps_check(kEmitFireReferenceFrames))
        return;

    for (int bone : kFireBones)
    {
        model->TransformPosition(object->BoneTransform[bone], relativePosition, position, true);
        CreateEffect(MODEL_EFFECT_FIRE_HIK3_MONO, position, object->Angle, light, 1, nullptr,
                     -1, 0, 0, 0, effectScale);
    }
}

void RenderMonsterReflectiveCoat(CHARACTER* c, OBJECT* o, BMD* b, vec3_t p)
{
    vec3_t vBackupBodyLight;

    float Bright = 1.f;
    if (c->MonsterIndex == MONSTER_ZAIKAN)
        Bright = 0.5f;
    if (c->MonsterIndex == MONSTER_GOLDEN_BUDGE_DRAGON ||
        (78 <= c->MonsterIndex && c->MonsterIndex <= MONSTER_GOLDEN_WHEEL) ||
        (c->MonsterIndex >= MONSTER_GOLDEN_DARK_KNIGHT && c->MonsterIndex <= MONSTER_GOLDEN_RABBIT))
    {
        if (c->MonsterIndex >= MONSTER_GOLDEN_DARK_KNIGHT)
        {
            VectorCopy(Models[o->Type].BodyLight, vBackupBodyLight);
            Vector(1.f, 0.6f, 0.3f, Models[o->Type].BodyLight);
        }

        if (c->MonsterIndex == MONSTER_GOLDEN_GREAT_DRAGON)
        {
            Vector(1.f, 0.0f, 0.0f, Models[o->Type].BodyLight);

            RenderGoldenDragonAura(o, b, p);
        }
        RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_METAL | RENDER_BRIGHT, Bright);
    }

    if (c->MonsterIndex == MONSTER_METAL_BALROG)
    {
        RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha,
                                  RENDER_CHROME | RENDER_BRIGHT | RENDER_EXTRA, Bright);
    }
    else
    {
        RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_CHROME | RENDER_BRIGHT, Bright);
    }

    if (c->MonsterIndex >= MONSTER_GOLDEN_DARK_KNIGHT && c->MonsterIndex <= MONSTER_GOLDEN_RABBIT)
    {
        VectorCopy(vBackupBodyLight, Models[o->Type].BodyLight);
    }
}

struct CharacterEffectScratch
{
    vec3_t& relative;
    vec3_t& worldPosition;
    vec3_t& light;
};

void RenderAlquamosEyes(OBJECT* o, BMD* b, CharacterEffectScratch scratch)
{
    float Luminosity = (float)(rand() % 30 + 70) * 0.01f;
    Vector(Luminosity * 0.8f, Luminosity * 0.9f, Luminosity * 1.f, scratch.light);

    for (int i = 0; i < 9; ++i)
    {
        b->TransformPosition(o->BoneTransform[g_chStar[i]], scratch.relative, scratch.worldPosition, true);
        CreateSprite(BITMAP_LIGHT, scratch.worldPosition, 0.6f, scratch.light, o);
    }

    Vector(Luminosity * 0.6f, Luminosity * 0.7f, Luminosity * 0.8f, scratch.light);

    if (rand_fps_check(1))
    {
        for (int i = 0; i < 3; i++)
        {
            Vector((float)(rand() % 20 - 10), (float)(rand() % 20 - 10), (float)(rand() % 20 - 10), scratch.relative);
            b->TransformPosition(o->BoneTransform[rand() % b->NumBones], scratch.relative, scratch.worldPosition, true);
            CreateParticle(BITMAP_SPARK + 1, scratch.worldPosition, o->Angle, scratch.light, 3);
        }
    }
}

void RenderQueenRainerEyes(OBJECT* o, BMD* b, CharacterEffectScratch scratch)
{
    b->TransformPosition(o->BoneTransform[20], scratch.relative, scratch.worldPosition, true);
    CreateSprite(BITMAP_LIGHT, scratch.worldPosition, 0.8f, scratch.light, o);
}

void RenderCrustCloth(CHARACTER* c, OBJECT* o)
{
    if (!c->Object.m_pCloth)
    {
        int   iTex   = (c->MonsterIndex == MONSTER_MEGA_CRUST) ? BITMAP_ROBE + 3 : BITMAP_ROBE + 5;
        auto* pCloth = new CPhysicsCloth[1];
        pCloth[0].Create(&(c->Object), 19, 0.0f, 10.0f, 0.0f, 5, 15, 30.0f, 300.0f, iTex, iTex,
                         PCT_RUBBER | PCT_MASK_ALPHA);
        c->Object.m_pCloth     = (void*)pCloth;
        c->Object.m_byNumCloth = 1;
    }
    auto* pCloth = (CPhysicsCloth*)c->Object.m_pCloth;
    if (!pCloth[0].Move2(0.005f, 5))
    {
        DeleteCloth(c, o);
    }
    else
    {
        pCloth[0].Render();
    }
}

void RenderDrakanEmbers(CHARACTER* c, OBJECT* o, BMD* b, CharacterEffectScratch scratch)
{
    vec3_t pos1, pos2;
    switch (c->MonsterIndex)
    {
        case MONSTER_DRAKAN:
            Vector(0.1f, 0.1f, 1.f, scratch.light);

            for (int i = 13; i < 27; ++i)
            {
                b->TransformPosition(o->BoneTransform[i], scratch.relative, scratch.worldPosition, true);
                CreateSprite(BITMAP_LIGHT, scratch.worldPosition, 0.8f, scratch.light, o);

                VectorCopy(scratch.worldPosition, pos2);
                if ((i >= 14 && i <= 16 || i == 23) && rand_fps_check(1))
                {
                    CreateJoint(BITMAP_JOINT_THUNDER, pos1, pos2, o->Angle, 7, NULL, 20.f);
                }
                VectorCopy(scratch.worldPosition, pos1);
            }

            for (int i = 52; i < 59; ++i)
            {
                b->TransformPosition(o->BoneTransform[i], scratch.relative, scratch.worldPosition, true);
                CreateSprite(BITMAP_LIGHT, scratch.worldPosition, 0.8f, scratch.light, o);
            }
            break;
        case MONSTER_GREAT_DRAKAN:
            Vector(1.f, 1.f, 1.0f, scratch.light);

            if (rand_fps_check(1))
            {
                for (int i = 18; i < 19; ++i)
                {
                    Vector(0.f, 0.f, 0.f, scratch.relative);
                    b->TransformPosition(o->BoneTransform[i], scratch.relative, scratch.worldPosition, true);
                    CreateParticle(BITMAP_FIRE, scratch.worldPosition, o->Angle, scratch.light, 0, 0.3f);
                }
            }
            break;
    }

    int RenderType = (c->MonsterIndex == MONSTER_DRAKAN) ? 0 : RENDER_EXTRA;
    RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_CHROME | RENDER_BRIGHT | RenderType,
                              1.f);

    if (c->MonsterIndex == MONSTER_DRAKAN)
    {
        RenderPartObjectBodyColor2(&Models[o->Type], o, o->Type, o->Alpha,
                                   RENDER_CHROME2 | RENDER_LIGHTMAP | RENDER_BRIGHT, 1.f);
    }
}

void RenderDarkPhoenix(CHARACTER* c, OBJECT* o, bool Translate, int Select)
{
    float fSin = 0.5f * (1.0f + sinf((float)((int)WorldTime % 10000) * 0.001f));
    RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_CHROME | RENDER_BRIGHT,
                              0.3f + fSin * 0.7f);
    fSin              = 0.3f * (1.0f - fSin) + 0.3f;
    o->BlendMeshLight = fSin;
    o->BlendMesh      = 0;
    RenderObject(o, Translate, 2, 0);
    RenderObject(o, Translate, 3, 0);
    o->BlendMesh = -1;
    memcpy(g_fBoneSave[2], o->BoneTransform[24], 3 * 4 * sizeof(float));
    o->Type++;
    RenderObject(o, Translate, Select, 0);
    memcpy(g_fBoneSave[0], o->BoneTransform[23], 3 * 4 * sizeof(float));
    memcpy(g_fBoneSave[1], o->BoneTransform[14], 3 * 4 * sizeof(float));

    if (!c->Object.m_pCloth)
    {
        auto* pCloth = new CPhysicsCloth[1];
        pCloth[0].Create(o, 10, 0.0f, -10.0f, 0.0f, 5, 12, 15.0f, 240.0f, BITMAP_PHO_R_HAIR, BITMAP_PHO_R_HAIR,
                         PCT_RUBBER | PCT_MASK_ALPHA);
        pCloth[0].AddCollisionSphere(0.0f, 0.0f, 40.0f, 30.0f, 10);
        o->m_pCloth     = (void*)pCloth;
        o->m_byNumCloth = 1;
    }
    auto* pCloth = (CPhysicsCloth*)c->Object.m_pCloth;
    if (!pCloth[0].Move2(0.005f, 5))
    {
        DeleteCloth(c, o);
    }
    else
    {
        pCloth[0].Render();
    }
    o->Type--;
}

void RenderMonsterModelEffects(CHARACTER* c, OBJECT* o, BMD* b, CharacterEffectScratch scratch,
                               bool Translate, int Select)
{
    if (c->MonsterIndex == MONSTER_BALROG || c->MonsterIndex == MONSTER_GOLDEN_BUDGE_DRAGON ||
        c->MonsterIndex == MONSTER_SILVER_VALKYRIE || c->MonsterIndex == MONSTER_ZAIKAN ||
        c->MonsterIndex == MONSTER_METAL_BALROG || (78 <= c->MonsterIndex && c->MonsterIndex <= MONSTER_GOLDEN_WHEEL) ||
        (c->MonsterIndex >= MONSTER_GOLDEN_DARK_KNIGHT && c->MonsterIndex <= MONSTER_GOLDEN_RABBIT))
        RenderMonsterReflectiveCoat(c, o, b, scratch.relative);
    else if (c->MonsterIndex == MONSTER_ALQUAMOS)
        RenderAlquamosEyes(o, b, scratch);
    else if (c->MonsterIndex == MONSTER_QUEEN_RAINER)
        RenderQueenRainerEyes(o, b, scratch);
    else if (c->MonsterIndex == MONSTER_MEGA_CRUST || c->MonsterIndex == MONSTER_ALPHA_CRUST ||
             c->MonsterIndex == MONSTER_OMEGA_WING)
        RenderCrustCloth(c, o);
    else if (c->MonsterIndex == MONSTER_DRAKAN || c->MonsterIndex == MONSTER_GREAT_DRAKAN)
        RenderDrakanEmbers(c, o, b, scratch);
    else if (c->MonsterIndex == MONSTER_DARK_PHOENIX)
        RenderDarkPhoenix(c, o, Translate, Select);
}

void RenderMonsterAttachments(CHARACTER* c, OBJECT* o, bool Translate)
{
    if (c->MonsterIndex == MONSTER_GOLDEN_TITAN || c->MonsterIndex == MONSTER_GOLDEN_SOLDIER)
    {
        RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_METAL | RENDER_BRIGHT, 1.f,
                                  BITMAP_SHINY + 1);
    }

    if (c->MonsterIndex == MONSTER_RED_DRAGON)
    {
        PART_t* w        = &c->Wing;
        w->Type          = MODEL_BOSS_HEAD;
        w->LinkBone      = 9;
        w->CurrentAction = 1;
        w->PriorAction   = 1;
        w->PlaySpeed     = 0.2f;
        RenderLinkObject(0.f, 0.f, -40.f, c, w, w->Type, 0, 0, false, Translate);

        w->Type          = MODEL_PRINCESS;
        w->LinkBone      = 61;
        float  TempScale = o->Scale;
        vec3_t TempLight;
        VectorCopy(c->Light, TempLight);
        Vector(1.f, 1.f, 1.f, c->Light);
        o->Scale = 0.9f;
        RenderLinkObject(0.f, -40.f, 45.f, c, w, w->Type, 0, 0, false, Translate);
        VectorCopy(TempLight, c->Light);
        o->Scale = TempScale;
    }
    else if (c->MonsterIndex >= MONSTER_STATUE_OF_SAINT_1 && c->MonsterIndex <= MONSTER_STATUE_OF_SAINT_3)
    {
        PART_t* w        = &c->Wing;
        w->LinkBone      = 1;
        w->CurrentAction = 1;
        w->PriorAction   = 1;
        w->PlaySpeed     = 0.2f;
        float TempScale  = o->Scale;
        o->Scale         = 0.7f;

        if (c->MonsterIndex == MONSTER_STATUE_OF_SAINT_1)
            w->Type = MODEL_DIVINE_STAFF_OF_ARCHANGEL;
        if (c->MonsterIndex == MONSTER_STATUE_OF_SAINT_2)
            w->Type = MODEL_DIVINE_SWORD_OF_ARCHANGEL;
        if (c->MonsterIndex == MONSTER_STATUE_OF_SAINT_3)
        {
            w->Type  = MODEL_DIVINE_CB_OF_ARCHANGEL;
            o->Scale = 0.9f;
        }

        RenderLinkObject(0.f, 0.f, 0.f, c, w, w->Type, 0, 0, true, true);
        o->Scale = TempScale;
    }
    else if (c->MonsterIndex == MONSTER_WHITE_WIZARD)
    {
        RenderPartObjectBodyColor(&Models[o->Type], o, o->Type, o->Alpha, RENDER_BRIGHT | RENDER_EXTRA, 1.0f);
    }
}

void RenderCherryBlossomVisuals(OBJECT* o, vec3_t Light)
{
    if (o->Type != MODEL_NPC_CHERRYBLOSSOM)
        return;

    vec3_t vRelativePos, vtaWorldPos, vLight, vLight1, vLight2;
    BMD*   b = &Models[MODEL_NPC_CHERRYBLOSSOM];

    Vector(0.f, 0.f, 0.f, vRelativePos);
    Vector(1.f, 0.6f, 0.8f, vLight);
    Vector(0.3f, 0.3f, 0.3f, vLight1);
    Vector(1.f, 1.f, 1.f, vLight2);

    float Scale      = absf(sinf(WorldTime * 0.002f)) * 0.2f;
    float Luminosity = absf(sinf(WorldTime * 0.002f)) * 0.4f;
    Vector(0.5f + Luminosity, 0.0f + Luminosity, 0.0f + Luminosity, Light);

    if (rand_fps_check(2))
    {
        VectorCopy(o->Position, b->BodyOrigin);
        b->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                     o->HeadAngle);
        b->TransformPosition(BoneTransform[43], vRelativePos, vtaWorldPos, false);
        vtaWorldPos[2] += 20.f;

        CreateParticle(BITMAP_CHERRYBLOSSOM_EVENT_PETAL, vtaWorldPos, o->Angle,
                       rand_fps_check(3) ? vLight : vLight1, 1, 0.3f);
    }

    VectorCopy(o->Position, b->BodyOrigin);
    b->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle);
    b->TransformPosition(BoneTransform[43], vRelativePos, vtaWorldPos, false);
    vtaWorldPos[2] += 20.f;

    if (rand_fps_check(1))
    {
        CreateParticle(BITMAP_SPARK + 1, vtaWorldPos, o->Angle, rand_fps_check(3) ? vLight2 : vLight1, 25,
                       Scale + 0.2f);
        CreateParticle(BITMAP_SPARK + 1, vtaWorldPos, o->Angle, rand_fps_check(2) ? vLight2 : vLight1, 25,
                       Scale + 0.3f);
    }

    Vector(0.7f, 0.5f, 0.2f, vLight);
    CreateSprite(BITMAP_LIGHT, vtaWorldPos, 2.f, vLight, o, 0.f);

    Vector(0.7f, 0.2f, 0.6f, vLight);
    VectorCopy(o->Position, b->BodyOrigin);
    b->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle);
    b->TransformPosition(BoneTransform[3], vRelativePos, vtaWorldPos, false);
    CreateSprite(BITMAP_LIGHT, vtaWorldPos, 5.f, vLight, o, 0.f);

    int iRedFlarePos[] = {53, 56, 59, 62};
    for (int i = 0; i < 4; ++i)
    {
        Vector(0.9f, 0.4f, 0.8f, vLight);
        VectorCopy(o->Position, b->BodyOrigin);
        b->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                     o->HeadAngle);
        b->TransformPosition(BoneTransform[iRedFlarePos[i]], vRelativePos, vtaWorldPos, false);

        CreateSprite(BITMAP_LIGHT, vtaWorldPos, 1.5f, vLight, o, 0.f);

        if (rand_fps_check(3))
        {
            auto randpos = (float)(rand() % 30 + 5);

            if (rand_fps_check(2))
            {
                vtaWorldPos[0] += randpos;
            }
            else
            {
                vtaWorldPos[0] -= randpos;
            }

            Vector(1.f, 0.8f, 0.4f, vLight);
            CreateParticle(BITMAP_SPARK + 1, vtaWorldPos, o->Angle, vLight, 15, Scale + 0.4f);
        }
    }
}

}

namespace
{
struct AvatarRenderScratch
{
    CHARACTER* character;
    OBJECT* object;
    BMD* model;
    int select;
    bool translate;
    vec3_t& relative;
    vec3_t& position;
    vec3_t& light;
    vec3_t cloakLight;
    bool fullset = false;
    bool cloak = false;
    float luminosity = 0.f;
};

BYTE PrepareSkeletonClothOrChooseRenderMode(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    BYTE byRender = CHARACTER_NONE;

    switch (c->MonsterIndex)
    {
        case MONSTER_MAGIC_SKELETON_1:
        case MONSTER_MAGIC_SKELETON_2:
        case MONSTER_MAGIC_SKELETON_3:
        case MONSTER_MAGIC_SKELETON_4:
        case MONSTER_MAGIC_SKELETON_5:
        case MONSTER_MAGIC_SKELETON_6:
        case MONSTER_MAGIC_SKELETON_7: {
            BOOL bRender = Calc_RenderObject(o, Translate, Select, 0);

            if (!c->Object.m_pCloth)
            {
                auto* pCloth = new CPhysicsClothMesh[1];
                pCloth[0].Create(&(c->Object), 2, 18, PCT_HEAVY);
                pCloth[0].AddCollisionSphere(0.0f, 0.0f, 0.0f, 50.0f, 18);
                pCloth[0].AddCollisionSphere(0.0f, -20.0f, 0.0f, 30.0f, 18);
                c->Object.m_pCloth     = (void*)pCloth;
                c->Object.m_byNumCloth = 1;
            }
            auto* pCloth = (CPhysicsCloth*)c->Object.m_pCloth;

            if (pCloth)
            {
                if (!pCloth[0].Move2(0.005f, 5))
                {
                    DeleteCloth(c, o);
                }
                else
                {
                    pCloth[0].Render();
                }
            }
            if (bRender)
            {
                Draw_RenderObject(o, Translate, Select, 0);
            }
        }
        break;

        default:
            if (o->Type == MODEL_PLAYER)
            {
                byRender = CHARACTER_ANIMATION;
            }
            else
                byRender = CHARACTER_RENDER_OBJ;
            break;
    }
    return byRender;
}

bool RefreshChristmasCostumeOwnerAndAction(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (o->Type == MODEL_PLAYER &&
        (o->SubType == MODEL_XMAS_EVENT_CHA_SSANTA || o->SubType == MODEL_XMAS_EVENT_CHA_SNOWMAN ||
         o->SubType == MODEL_XMAS_EVENT_CHA_DEER))
    {
        OBJECT* pOwner = o->Owner;
        if (pOwner == nullptr || pOwner->Live == false)
        {
            DeleteCharacter(c, o);
            return false;
        }

        VectorCopy(pOwner->Position, o->Position);
        VectorCopy(pOwner->Angle, o->Angle);
        o->PriorAction         = pOwner->PriorAction;
        o->PriorAnimationFrame = pOwner->PriorAnimationFrame;
        o->CurrentAction       = pOwner->CurrentAction;
        o->AnimationFrame      = pOwner->AnimationFrame;

        if (GetMillisecondsTimestamp() - o->m_dwTime >= XMAS_EVENT_TIME.count())
        {
            DeleteCharacter(c, o);
            return false;
        }
    }
    else if (o->Type == MODEL_PLAYER && o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL ||
             o->Type == MODEL_PLAYER && o->SubType == MODEL_PANDA ||
             o->Type == MODEL_PLAYER && o->SubType == MODEL_SKELETON_CHANGED)
    {
        if (o->m_iAnimation >= 1)
        {
            o->m_iAnimation = 0;
            SetPlayerStop(c);
        }
    }
    return true;
}

void ClampBloodCastleCorpseToGround(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (gMapManager.InBloodCastle() && o->m_bActionStart && c->Dead > 0)
    {
        float height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        if (height < o->Position[2])
        {
            o->Position[2] = height;
        }
    }
}

void RenderPlayerTerrainShadow(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const bool Translate = scratch.translate;
    if (!(o->Alpha >= 0.5f && !c->HideShadow))
        return;
    if (!(gMapManager.WorldActive != WD_10HEAVEN && o->Type == MODEL_PLAYER &&
          (!(MODEL_HORN_OF_UNIRIA <= c->Helper.Type && c->Helper.Type <= MODEL_HORN_OF_DINORANT) || c->SafeZone) &&
          !gMapManager.InHellas()))
        return;

    ClampBloodCastleCorpseToGround(scratch);
    o->EnableShadow = true;
    for (int i = MAX_BODYPART - 1; i >= 0; i--)
    {
        PART_t* p = &c->BodyPart[i];
        if (p->Type != -1)
        {
            int Type = p->Type;

            RenderPartObject(&c->Object, Type, p, c->Light, o->Alpha, 0, 0, 0, false, false, Translate);
        }
        else
        {
            RenderPartObject(&c->Object, MODEL_SHADOW_BODY, NULL, c->Light, o->Alpha, 0, 0, 0, false, false,
                             Translate);
        }
    }

    for (int i = 0; i < 2; i++)
    {
        if (c->Weapon[i].Type >= MODEL_SHORT_BOW && c->Weapon[i].Type <= MODEL_BOW + 32)
        {
            continue;
        }

        PART_t* p = &c->Weapon[i];

        if (p->Type != -1 && c->SafeZone == false)
        {
            int    Type       = p->Type;
            PART_t ShadowPart = *p;

            RenderLinkObject(0.f, 0.f, 0.f, c, &ShadowPart, Type, 0, 0, false, Translate);
        }
    }
    o->EnableShadow = false;
}

void RenderCharacterNonPlayerBase(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    if (MONSTER_METAL_BALROG == c->MonsterIndex || MONSTER_ALPHA_CRUST == c->MonsterIndex ||
        MONSTER_GREAT_DRAKAN == c->MonsterIndex || MONSTER_WHITE_WIZARD == c->MonsterIndex ||
        MONSTER_ORC_SOLDIER_OF_DOOM == c->MonsterIndex || MONSTER_ORC_ARCHER_OF_DOOM == c->MonsterIndex ||
        MONSTER_MUTANT_HERO == c->MonsterIndex || MONSTER_OMEGA_WING == c->MonsterIndex ||
        MONSTER_AXE_HERO == c->MonsterIndex || MONSTER_GIGAS_GOLEM == c->MonsterIndex ||
        MONSTER_SCOUTHERO == c->MonsterIndex || MONSTER_WEREWOLFHERO == c->MonsterIndex ||
        MONSTER_VALAM == c->MonsterIndex || MONSTER_SOLAM == c->MonsterIndex || MONSTER_SCOUT == c->MonsterIndex ||
        319 == c->MonsterIndex)
    {
        RenderObject(o, Translate, Select, c->MonsterIndex);
    }
    else
    {
        if ((c->MonsterIndex == MONSTER_DREADFEAR && o->CurrentAction == MONSTER01_ATTACK2))
        {
            RenderObject_AfterImage(o, Translate, Select, 0);
        }
        else
        {
            RenderObject(o, Translate, Select, 0);
        }
    }
}

void RenderMonsterTerrainShadow(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Light = scratch.light;
    const bool Translate = scratch.translate;
    if (!(o->Type != MODEL_PLAYER && o->Kind != KIND_TRAP && c->MonsterIndex != MONSTER_ICE_QUEEN &&
          c->MonsterIndex != MONSTER_ICE_MONSTER && c->MonsterIndex != MONSTER_RED_DRAGON &&
          c->MonsterIndex != MONSTER_ELF_LALA && c->MonsterIndex != MONSTER_ZAIKAN &&
          c->MonsterIndex != MONSTER_DEATH_BEAM_KNIGHT && c->MonsterIndex != MONSTER_GATE_TO_KALIMA_1 &&
          gMapManager.WorldActive != WD_10HEAVEN))
        return;
    if (!(o->Alpha >= 0.3f))
        return;

    ClampBloodCastleCorpseToGround(scratch);
    if (c->MonsterIndex == MONSTER_ARCHANGEL)
        o->HiddenMesh = 2;
    else if (c->MonsterIndex == MONSTER_MESSENGER_OF_ARCH)
        o->HiddenMesh = 2;

    if (o->Type != MODEL_STATUE_OF_SAINT && o->Type != MODEL_CASTLE_GATE &&
        !(o->Type >= MODEL_FACE && o->Type <= MODEL_FACE + 6))
    {
        o->EnableShadow = true;
        RenderPartObject(&c->Object, o->Type, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate);
        o->EnableShadow = false;
    }
    if (c->MonsterIndex == MONSTER_ARCHANGEL || c->MonsterIndex == MONSTER_MESSENGER_OF_ARCH)
    {
        EnableAlphaBlend();

        vec3_t Position, Light;

        VectorCopy(o->Position, Position);
        Position[2] += 20.f;

        float Luminosity = sinf(WorldTime * 0.0015f) * 0.3f + 0.8f;

        Vector(Luminosity * 0.5f, Luminosity * 0.5f, Luminosity, Light);
        RenderTerrainAlphaBitmap(BITMAP_MAGIC + 1, o->Position[0], o->Position[1], 2.7f, 2.7f, Light,
                                 -o->Angle[2]);

        o->HiddenMesh = -1;
    }
}

bool PrepareCharacterRenderBase(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    const BYTE mode = PrepareSkeletonClothOrChooseRenderMode(scratch);
    if (!RefreshChristmasCostumeOwnerAndAction(scratch))
        return false;
    if (mode == CHARACTER_ANIMATION)
        Calc_ObjectAnimation(o, Translate, Select);
    RenderPlayerTerrainShadow(scratch);
    if (mode == CHARACTER_RENDER_OBJ)
        RenderCharacterNonPlayerBase(scratch);
    RenderMonsterTerrainShadow(scratch);
    return true;
}

void ScatterLunarRabbitHarvest(OBJECT* o, vec3_t vPos, vec3_t vLight)
{
    switch (o->SubType)
    {
        case 0: {
            for (int i = 0; i < 10; i++)
            {
                CreateEffect(MODEL_MOONHARVEST_GAM, vPos, o->Angle, vLight);
            }
        }
        break;
        case 1: {
            for (int i = 0; i < 5; i++)
            {
                CreateEffect(MODEL_MOONHARVEST_SONGPUEN1, vPos, o->Angle, vLight);
                CreateEffect(MODEL_MOONHARVEST_SONGPUEN2, vPos, o->Angle, vLight);
            }
        }
        break;
        case 2: {
            for (int i = 0; i < 10; i++)
            {
                CreateEffect(MODEL_NEWYEARSDAY_EVENT_BEKSULKI, vPos, o->Angle, vLight);
            }
        }
        break;
    }
}

void RenderLunarRabbitDeathBurst(OBJECT* o, vec3_t vPos, vec3_t vLight)
{
    Vector(0.5f, 0.5f, 0.0f, vLight);
    BoneManager::GetBonePosition(o, L"Rabbit_1", vPos);

    Vector(0.7f, 1.0f, 0.6f, vLight);
    vec3_t vMoonPos;
    VectorCopy(vPos, vMoonPos);
    vMoonPos[2] += 28.f;
    CreateEffect(MODEL_MOONHARVEST_MOON, vMoonPos, o->Angle, vLight, 0, NULL, -1, 0, 0, 0, 0.5f);

    Vector(0.4f, 0.4f, 0.8f, vLight);
    CreateParticle(BITMAP_EXPLOTION_MONO, vPos, o->Angle, vLight, 10, 1.0f);

    Vector(1.0f, 1.0f, 1.0f, vLight);
    for (int i = 0; i < 200; i++)
    {
        CreateParticle(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 21);
    }

    for (int i = 0; i < 150; i++)
    {
        CreateParticle(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 22);
    }
    Vector(1.0f, 1.0f, 1.0f, vLight);
    ScatterLunarRabbitHarvest(o, vPos, vLight);
    o->SubType = -1;

    if (o->AnimationFrame <= 10.f)
    {
        // flare
        Vector(1.0f, 0.0f, 0.0f, vLight);
        CreateSprite(BITMAP_LIGHT, vPos, 8.0f, vLight, o);
    }
}

void RenderLunarRabbitEffects(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    if (o->Type != MODEL_LUNAR_RABBIT)
        return;
    vec3_t vLight;
    vec3_t vPos, vRelatedPos;
    Vector(0.3f, 0.3f, 0.0f, vLight);
    Vector(0.f, 0.f, 0.f, vRelatedPos);

    if (o->CurrentAction == MONSTER01_WALK)
    {
        o->m_iAnimation++;
        if (rand_fps_check(20))
            PlayBuffer(SOUND_MOONRABBIT_WALK);
    }

    if (o->CurrentAction == MONSTER01_SHOCK)
    {
        if (o->AnimationFrame > 2.f && o->AnimationFrame <= 3.f && rand_fps_check(1))
            PlayBuffer(SOUND_MOONRABBIT_DAMAGE);
    }

    if (o->CurrentAction == MONSTER01_DIE)
    {
        if (o->AnimationFrame > 1.f && o->AnimationFrame <= 2.f && rand_fps_check(1))
            PlayBuffer(SOUND_MOONRABBIT_DEAD);
        if (o->AnimationFrame > 9.f && o->SubType != -1)
            RenderLunarRabbitDeathBurst(o, vPos, vLight);
        return;
    }
    BoneManager::GetBonePosition(o, L"Rabbit_1", vPos);  // Bip01 Spine
    Vector(0.4f, 0.4f, 0.9f, vLight);
    CreateSprite(BITMAP_LIGHT, vPos, 3.0f, vLight, o);  // flare01.jpg

    BoneManager::GetBonePosition(o, L"Rabbit_2", vPos);  // Bip01 Head
    Vector(0.4f, 0.4f, 0.9f, vLight);
    CreateSprite(BITMAP_LIGHT, vPos, 2.0f, vLight, o);  // flare01.jpg

    BoneManager::GetBonePosition(o, L"Rabbit_4", vPos);  // Bip01 Pelvis
    Vector(0.4f, 0.4f, 0.9f, vLight);
    CreateSprite(BITMAP_LIGHT, vPos, 1.0f, vLight, o);  // flare01.jpg
}

void RenderCharacterMonsterOrFestivalEffects(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    RenderMonsterModelEffects(c, o, b, {p, Position, Light}, Translate, Select);
    RenderMonsterAttachments(c, o, Translate);
    RenderLunarRabbitEffects(scratch);
    RenderCherryBlossomVisuals(o, Light);
}

void ChooseSoccerTeamCapeColor(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto& CloakLight = scratch.cloakLight;
    auto& bCloak = scratch.cloak;
    if (c->GuildMarkIndex == -1)
        return;
    if (EnableSoccer)
    {
        if (wcscmp(GuildMark[Hero->GuildMarkIndex].GuildName, GuildMark[c->GuildMarkIndex].GuildName) == 0)
        {
            bCloak = true;
            if (HeroSoccerTeam == 0)
            {
                Vector(1.f, 0.2f, 0.f, CloakLight);
            }
            else
            {
                Vector(0.f, 0.2f, 1.f, CloakLight);
            }
        }
        if (wcscmp(GuildWarName, GuildMark[c->GuildMarkIndex].GuildName) == 0)
        {
            bCloak = true;
            if (HeroSoccerTeam == 0)
            {
                Vector(0.f, 0.2f, 1.f, CloakLight);
            }
            else
            {
                Vector(1.f, 0.2f, 0.f, CloakLight);
            }
        }
    }
    if (SoccerObserver)
    {
        if (wcscmp(SoccerTeamName[0], GuildMark[c->GuildMarkIndex].GuildName) == 0)
        {
            bCloak = true;
            Vector(1.f, 0.2f, 0.f, CloakLight);
        }
        if (wcscmp(SoccerTeamName[1], GuildMark[c->GuildMarkIndex].GuildName) == 0)
        {
            bCloak = true;
            Vector(0.f, 0.2f, 1.f, CloakLight);
        }
    }
}

void ChooseCharacterCapeColor(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& CloakLight = scratch.cloakLight;
    auto& fullset = scratch.fullset;
    auto& bCloak = scratch.cloak;
    fullset = false;
    if (o->Type == MODEL_PLAYER)
    {
        if (c->HideShadow == false)
        {
            fullset = CheckFullSet(c);
        }
    }

    bCloak = false;

    if ((c->Class == CLASS_DARK || gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD ||
         gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER) &&
        o->Type == MODEL_PLAYER)
    {
        if (c->Change == false || (c->Change == true && c->Object.Type == MODEL_PLAYER))
        {
            bCloak = true;
        }
    }

    if (c->MonsterIndex == MONSTER_DEATH_KING || c->MonsterIndex == MONSTER_NIGHTMARE)
    {
        bCloak = true;
    }

    if (c->MonsterIndex >= MONSTER_TERRIBLE_BUTCHER && c->MonsterIndex <= MONSTER_DOPPELGANGER_SUM)
    {
        bCloak = false;
    }

    if (gMapManager.InChaosCastle() == true)
    {
        bCloak = false;
    }

    Vector(1.f, 1.f, 1.f, CloakLight);
    ChooseSoccerTeamCapeColor(scratch);

    if (g_DuelMgr.IsDuelEnabled())
    {
        if (g_DuelMgr.IsDuelPlayer(c, DUEL_ENEMY, FALSE))
        {
            bCloak = true;
            Vector(1.f, 0.2f, 0.f, CloakLight);
        }
        else if (g_DuelMgr.IsDuelPlayer(c, DUEL_HERO, FALSE))
        {
            bCloak = true;
            Vector(0.f, 0.2f, 1.f, CloakLight);
        }
    }
}


void SetCharacterLighting(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Light = scratch.light;
    if (SceneFlag == CHARACTER_SCENE)
    {
        Vector(0.4f, 0.4f, 0.4f, Light);
    }
    else
    {
        RequestTerrainLight(o->Position[0], o->Position[1], Light);
    }

    VectorAdd(Light, o->Light, c->Light);
}

void RenderCharacterSpecialModelShading(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    if (o->Type == MODEL_DARK_PHEONIX_SHIELD)
    {
        Vector(.6f, .6f, .6f, c->Light);
    }

    else if (c->MonsterIndex >= MONSTER_TERRIBLE_BUTCHER && c->MonsterIndex <= MONSTER_DOPPELGANGER_SUM)
    {
        c->HideShadow = true;

        if (gMapManager.WorldActive == WD_65DOPPLEGANGER1)
        {
            Vector(0.5f, 0.7f, 1.0f, c->Light);
            c->Object.Alpha = 0.7f;
        }
        else
        {
            Vector(1.0f, 0.3f, 0.1f, c->Light);
        }

        if (gMapManager.WorldActive == WD_65DOPPLEGANGER1)
            ;
        else if (o->CurrentAction != PLAYER_DIE1)
        {
            // 			if (!g_isCharacterBuff((&c->Object), eBuff_Doppelganger_Ascension))
            // 			{
            c->Object.Alpha = 1.0f;
            // 			}
        }
        else
        {
            c->Object.Alpha -= 0.07f * FPS_ANIMATION_FACTOR;
            float fAlpha = c->Object.Alpha;
            if (fAlpha < 0)
                fAlpha = 0;

            Vector(1.0f * fAlpha, 0.3f * fAlpha, 0.1f * fAlpha, c->Light);

            // 			vec3_t vLight;
            vec3_t vPos;
            BMD*   b = &Models[o->Type];

            //Vector(0.5f, 0.5f, 0.5f, vLight);

            int iNumBones = Models[o->Type].NumBones;
            if (iNumBones > 0 && rand_fps_check(1))
            {
                Models[o->Type].TransformByObjectBone(vPos, o, rand() % iNumBones);
                CreateParticle(BITMAP_TWINTAIL_WATER, vPos, o->Angle, c->Light, 2, 0.5f);
            }
        }
        c->Object.BlendMesh = -1;

        if (g_isCharacterBuff((&c->Object), eBuff_Doppelganger_Ascension))
        {
            // Frame-normalized hover rise so an idle ascended monster floats up at
            // the same rate at any refresh rate (unscaled it rose ~6x faster at 144fps).
            o->Position[2] += 2.0f * FPS_ANIMATION_FACTOR;
        }
    }
}

void RenderHeroEquipmentBuffs(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Light = scratch.light;
    if (c == Hero)
    {
        vec3_t AbilityLight = {1.f, 1.f, 1.f};
        if (CharacterAttribute->Ability & ABILITY_FAST_ATTACK_SPEED)
        {
            AbilityLight[0] *= 0.9f;
            AbilityLight[1] *= 0.5f;
            AbilityLight[2] *= 0.5f;
        }
        if (CharacterAttribute->Ability & ABILITY_PLUS_DAMAGE)
        {
            AbilityLight[0] *= 0.5f;
            AbilityLight[1] *= 0.9f;
            AbilityLight[2] *= 0.5f;
        }
        if (CharacterAttribute->Ability & ABILITY_FAST_ATTACK_RING)
        {
            AbilityLight[0] *= 0.9f;
            AbilityLight[1] *= 0.5f;
            AbilityLight[2] *= 0.5f;
        }
        if (CharacterAttribute->Ability & ABILITY_FAST_ATTACK_SPEED2)
        {
            AbilityLight[0] *= 0.9f;
            AbilityLight[1] *= 0.5f;
            AbilityLight[2] *= 0.5f;
        }
        if (SceneFlag == CHARACTER_SCENE)
        {
            Vector(0.5f, 0.5f, 0.5f, Light);
            VectorAdd(Light, o->Light, c->Light);
        }
        else
            VectorCopy(AbilityLight, c->Light);
    }
}

int SelectBodyPartModel(AvatarRenderScratch& scratch, PART_t* p, int i)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    int Type = p->Type;

    if (CLASS_SUMMONER == gCharacterManager.GetBaseClass(c->Class))
    {
        int nItemType    = (Type - MODEL_ITEM) / MAX_ITEM_INDEX;
        int nItemSubType = (Type - MODEL_ITEM) % MAX_ITEM_INDEX;

        if (nItemType >= 7 && nItemType <= 11 && (nItemSubType == 10 || nItemSubType == 11))
        {
            Type = MODEL_HELM2 + (nItemType - 7) * MODEL_ITEM_COMMON_NUM + nItemSubType - 10;
        }
    }
    else if (CLASS_RAGEFIGHTER == gCharacterManager.GetBaseClass(c->Class))
    {
        Type = g_CMonkSystem.ModifyTypeCommonItemMonk(Type);
    }

    BMD* b = &Models[Type];

    if (CLASS_RAGEFIGHTER == gCharacterManager.GetBaseClass(c->Class))
    {
        b->Skin =
            gCharacterManager.GetBaseClass(c->Class) * 2 + gCharacterManager.IsThirdClass(c->Class);
    }
    else
    {
        b->Skin =
            gCharacterManager.GetBaseClass(c->Class) * 2 + gCharacterManager.IsSecondClass(c->Class);
    }

    if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD && i == BODYPART_HELM)
    {
        o->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.1f + 0.7f;
        if (i == BODYPART_HELM)
        {
            int index = Type - MODEL_HELM;
            if (index == 0 || index == 5 || index == 6 || index == 8 || index == 9)
            {
                Type              = MODEL_MASK_HELM + index;
                Models[Type].Skin = b->Skin;
            }
        }
    }
    return Type;
}

void RenderEquippedBodyPart(AvatarRenderScratch& scratch, PART_t* p, int i)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    int Type = SelectBodyPartModel(scratch, p, i);
    if (c->MonsterIndex >= MONSTER_TERRIBLE_BUTCHER && c->MonsterIndex <= MONSTER_DOPPELGANGER_SUM)
    {
        int flags = RENDER_DOPPELGANGER | RENDER_TEXTURE;
        if (gMapManager.WorldActive != WD_65DOPPLEGANGER1)
            flags |= RENDER_BRIGHT;
        RenderPartObject(&c->Object, Type, p, c->Light, o->Alpha, p->Level, p->ExcellentFlags,
                         p->AncientDiscriminator, false, false, Translate, Select, flags);
        return;
    }

    if (o->CurrentAction == PLAYER_SKILL_DRAGONKICK && gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
    {
        RenderCharacter_AfterImage(c, p, Translate, Select, 2.5f, 1.0f);
        return;
    }
    if (o->CurrentAction == PLAYER_SKILL_DARKSIDE_READY &&
        gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER &&
        !(o->m_sTargetIndex < 0 || c->JumpTime > 0))
    {
        g_CMonkSystem.DarksideRendering(c, p, Translate, Select);
        return;
    }
    RenderPartObject(&c->Object, Type, p, c->Light, o->Alpha, p->Level, p->ExcellentFlags,
                     p->AncientDiscriminator, false, false, Translate, Select);
}

void RenderArmorGuildCrest(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (gMapManager.InChaosCastle())
        return;
    if (!(c->GuildMarkIndex >= 0 && o->Type == MODEL_PLAYER && o->Alpha != 0.0f &&
          (c->GuildMarkIndex == MARK_EDIT || !g_isCharacterBuff(o, eBuff_Cloaking))))
        return;

    CreateGuildMark(c->GuildMarkIndex);
    if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
    {
        vec3_t vPos;
        if (c->BodyPart[BODYPART_ARMOR].Type == MODEL_SACRED_ARMOR ||
            c->BodyPart[BODYPART_ARMOR].Type == MODEL_STORM_HARD_ARMOR ||
            c->BodyPart[BODYPART_ARMOR].Type == MODEL_PIERCING_ARMOR ||
            c->BodyPart[BODYPART_ARMOR].Type == MODEL_PHOENIX_SOUL_ARMOR)
        {
            Vector(5.0f, 0.0f, -35.0f, vPos);
        }
        else
        {
            Vector(5.0f, 0.0f, -21.0f, vPos);
        }
        RenderGuild(o, c->BodyPart[BODYPART_ARMOR].Type, vPos);
    }
    else
    {
        RenderGuild(o, c->BodyPart[BODYPART_ARMOR].Type);
    }
}

#ifndef GUILD_WAR_EVENT
void RenderChaosCastleAngelArmor(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    int     RenderType = RENDER_TEXTURE;
    PART_t* p          = &c->BodyPart[BODYPART_HEAD];
    if (c == Hero)
    {
        RenderType |= RENDER_CHROME;
    }

    if ((o->CurrentAction == PLAYER_SKILL_DRAGONKICK) &&
        (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER))
    {
        PART_t angelPart = *p;
        angelPart.Type   = MODEL_ANGEL;
        RenderCharacter_AfterImage(c, &angelPart, Translate, Select, 2.5f, 1.0f);
    }
    else if ((gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER))
    {
        OBJECT* pObj = &c->Object;
        if (pObj->m_sTargetIndex < 0 || c->JumpTime > 0)
        {
            RenderPartObject(&c->Object, MODEL_ANGEL, p, c->Light, o->Alpha, 0, 0, 0, false, false, Translate,
                             Select, RenderType);
        }
        else
        {
            PART_t angelPart = *p;
            angelPart.Type   = MODEL_ANGEL;
            g_CMonkSystem.DarksideRendering(c, &angelPart, Translate, Select);
        }
    }
    else
    {
        RenderPartObject(&c->Object, MODEL_ANGEL, p, c->Light, o->Alpha, 0, 0, 0, false, false, Translate,
                         Select, RenderType);
    }
}

#endif

void RenderEquippedAvatarArmor(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    #ifndef GUILD_WAR_EVENT
    if (o->Kind == KIND_PLAYER && gMapManager.InChaosCastle())
    {
        RenderChaosCastleAngelArmor(scratch);
    }
    else
    #endif
    {
        for (int i = MAX_BODYPART - 1; i >= 0; --i)
        {
            PART_t* part = &c->BodyPart[i];
            if (part->Type != -1)
                RenderEquippedBodyPart(scratch, part, i);
        }
    }
    RenderArmorGuildCrest(scratch);
}

void RenderEventDisguise(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    PART_t  tempPart = c->BodyPart[BODYPART_ARMOR];
    PART_t* p        = &tempPart;
    if (o->CurrentAction == PLAYER_SKILL_DRAGONKICK)
    {
        p->Type = o->SubType;
        RenderCharacter_AfterImage(c, p, Translate, Select, 2.5f, 1.0f);
    }
    else if (o->CurrentAction == PLAYER_SKILL_DARKSIDE_READY || o->CurrentAction == PLAYER_SKILL_DARKSIDE_ATTACK)
    {
        OBJECT* pObj = &c->Object;
        if (pObj->m_sTargetIndex < 0 || c->JumpTime > 0)
        {
            RenderPartObject(&c->Object, o->SubType, p, c->Light, o->Alpha, 0, 0, 0, false, false, Translate,
                             Select);
        }
        else
        {
            p->Type = o->SubType;
            g_CMonkSystem.DarksideRendering(c, p, Translate, Select);
        }
    }
    else
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate,
                         Select);
    }

    if (o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL)
    {
        if (c->m_pTempParts == NULL)
        {
            c->m_pTempParts = (CSIPartsMDL*)new CSParts(MODEL_XMAS_EVENT_EARRING, 20);
            auto*   pParts  = (CSIPartsMDL*)c->m_pTempParts;
            OBJECT* pObj    = pParts->GetObject();
            pObj->Velocity  = 0.25f;
            pObj->Owner     = &c->Object;
        }
        else
        {
            RenderParts(c);
        }
    }
}

void RenderChristmasGirlDisguise(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);

    if (c->m_pTempParts == NULL)
    {
        c->m_pTempParts = (CSIPartsMDL*)new CSParts(MODEL_XMAS_EVENT_EARRING, 20);
        auto*   pParts  = (CSIPartsMDL*)c->m_pTempParts;
        OBJECT* pObj    = pParts->GetObject();
        pObj->Velocity  = 0.25f;
        pObj->Owner     = &c->Object;
    }
    else
    {
        auto*   pParts = (CSIPartsMDL*)c->m_pTempParts;
        OBJECT* pObj   = pParts->GetObject();

        RenderParts(c);
    }
}

void RenderAdministratorDisguise(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);

    if (g_isCharacterBuff(o, eBuff_Cloaking))
        return;

    vec3_t vLight, vPos;
    Vector(0.4f, 0.6f, 0.8f, vLight);
    VectorCopy(o->Position, vPos);
    vPos[2] += 100.f;
    CreateSprite(BITMAP_LIGHT, vPos, 6.0f, vLight, o, 0.5f);

    float fLumi;
    fLumi = sinf(WorldTime * 0.05f) * 0.4f + 0.9f;
    Vector(fLumi * 0.3f, fLumi * 0.5f, fLumi * 0.8f, vLight);
    CreateSprite(BITMAP_LIGHT, vPos, 2.0f, vLight, o);

    Vector(0.3f, 0.2f, 1.f, vLight);
    RenderAurora(BITMAP_MAGIC + 1, RENDER_BRIGHT, o->Position[0], o->Position[1], 2.5f, 2.5f, vLight);

    Vector(1.0f, 1.0f, 1.f, vLight);
    fLumi = sinf(WorldTime * 0.0015f) * 0.3f + 0.5f;
    EnableAlphaBlend();
    Vector(fLumi * vLight[0], fLumi * vLight[1], fLumi * vLight[2], vLight);
    RenderTerrainAlphaBitmap(BITMAP_GM_AURORA, o->Position[0], o->Position[1], 1.5f, 1.5f, vLight,
                             WorldTime * 0.01f);
    RenderTerrainAlphaBitmap(BITMAP_GM_AURORA, o->Position[0], o->Position[1], 1.f, 1.f, vLight,
                             -WorldTime * 0.01f);
    //RenderAurora ( BITMAP_GM_AURORA, RENDER_BRIGHT, o->Position[0], o->Position[1], 1.5f, 1.5f, vLight );

    if (c->Object.m_pCloth == NULL)
    {
        int iNumCloth = 2;

        auto* pCloth = new CPhysicsCloth[iNumCloth];

        pCloth[0].Create(o, 20, 0.0f, 5.0f, 10.0f, 6, 5, 30.0f, 70.0f, BITMAP_GM_HAIR_1, BITMAP_GM_HAIR_1,
                         PCT_COTTON | PCT_SHORT_SHOULDER | PCT_MASK_ALPHA);
        pCloth[0].SetWindMinMax(10, 20);
        pCloth[0].AddCollisionSphere(-10.f, 20.0f, 20.0f, 27.0f, 17);
        pCloth[0].AddCollisionSphere(10.f, 20.0f, 20.0f, 27.0f, 17);

        pCloth[1].Create(o, 20, 0.0f, 5.0f, 25.0f, 4, 4, 30.0f, 40.0f, BITMAP_GM_HAIR_3, BITMAP_GM_HAIR_3,
                         PCT_COTTON | PCT_SHORT_SHOULDER | PCT_MASK_ALPHA);
        pCloth[1].SetWindMinMax(8, 15);
        pCloth[1].AddCollisionSphere(-10.f, 20.0f, 20.0f, 27.0f, 17);
        pCloth[1].AddCollisionSphere(10.f, 20.0f, 20.0f, 27.0f, 17);

        o->m_pCloth     = (void*)pCloth;
        o->m_byNumCloth = iNumCloth;
    }

    auto* pCloth = (CPhysicsCloth*)c->Object.m_pCloth;

    if (pCloth != nullptr)
    {
        for (int i = 0; i < o->m_byNumCloth; ++i)
        {
            if (pCloth[i].Move2(0.005f, 5) == false)
            {
                DeleteCloth(c, o);
                break;
            }
            else
            {
                vec3_t vLight;
                Vector(1.f, 1.f, 1.f, vLight);
                pCloth[i].Render(&vLight);
            }
        }
    }

    DisableAlphaBlend();
}

void RenderChristmasCreatureDisguise(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    vec3_t vOriginPos;
    VectorCopy(o->Position, vOriginPos);
    o->Position[0] += 50.f;
    o->Position[1] += 50.f;
    o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
    RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);

    VectorCopy(vOriginPos, o->Position);
    o->Position[0] -= 50.f;
    o->Position[1] -= 50.f;
    o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
    RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);

    VectorCopy(vOriginPos, o->Position);
    o->Position[0] += 50.f;
    o->Position[1] -= 50.f;
    o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
    RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    VectorCopy(vOriginPos, o->Position);
}

void RenderAvatarBodyAndCostume(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    if (o->Kind == KIND_NPC && gMapManager.WorldActive == WD_0LORENCIA && o->Type == MODEL_PLAYER &&
        (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3))
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, c->Level, 0, 0, false, false, Translate,
                         Select);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER &&
             gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER &&
             (o->SubType == MODEL_SKELETON_PCBANG || o->SubType == MODEL_HALLOWEEN || o->SubType == MODEL_PANDA ||
              o->SubType == MODEL_SKELETON_CHANGED || o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL ||
              o->SubType == MODEL_SKELETON1))
    {
        RenderEventDisguise(scratch);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_SKELETON_PCBANG)
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_HALLOWEEN)
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER)
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER)
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_PANDA)
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_SKELETON_CHANGED)
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL)
    {
        RenderChristmasGirlDisguise(scratch);
    }
    else if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_GM_CHARACTER)
    {
        RenderAdministratorDisguise(scratch);
    }
    else if (o->Type == MODEL_PLAYER &&
             (o->SubType == MODEL_XMAS_EVENT_CHA_SSANTA || o->SubType == MODEL_XMAS_EVENT_CHA_SNOWMAN ||
              o->SubType == MODEL_XMAS_EVENT_CHA_DEER))
    {
        RenderChristmasCreatureDisguise(scratch);
    }
    else if (o->Type == MODEL_PLAYER && (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3))
    {
        RenderPartObject(&c->Object, o->SubType, NULL, c->Light, o->Alpha, 0, 0, 0, false, false, Translate, Select);
    }
    else if (!c->Change)
    {
        RenderEquippedAvatarArmor(scratch);
    }
}

void AttachDarkLordClassCloth(AvatarRenderScratch& scratch, CPhysicsCloth* pCloth, int& numCloth)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (c->Wing.Type == MODEL_CAPE_OF_EMPEROR)
    {
        pCloth[2].Create(o, 19, 0.0f, 8.0f, 10.0f, 10, 10, 180.0f, 180.0f, BITMAP_ROBE + 9, BITMAP_ROBE + 9,
                         PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY | PCT_MASK_ALPHA);
        pCloth[2].AddCollisionSphere(-10.f, -10.0f, -10.0f, 25.0f, 17);
        pCloth[2].AddCollisionSphere(10.f, -10.0f, -10.0f, 25.0f, 17);
        pCloth[2].AddCollisionSphere(-10.f, -10.0f, 20.0f, 27.0f, 17);
        pCloth[2].AddCollisionSphere(10.f, -10.0f, 20.0f, 27.0f, 17);
    }
    else if (c->Wing.Type == MODEL_WING + 130)
    {
        pCloth[2].Create(o, 19, 0.0f, 8.0f, 10.0f, 10, 10, 100.0f, 100.0f, BITMAP_ROBE + 7, BITMAP_ROBE + 7,
                         PCT_CURVED | PCT_SHORT_SHOULDER | PCT_MASK_ALPHA);
        pCloth[2].AddCollisionSphere(-10.f, -10.0f, -10.0f, 25.0f, 17);
        pCloth[2].AddCollisionSphere(10.f, -10.0f, -10.0f, 25.0f, 17);
        pCloth[2].AddCollisionSphere(-10.f, -10.0f, 20.0f, 27.0f, 17);
        pCloth[2].AddCollisionSphere(10.f, -10.0f, 20.0f, 27.0f, 17);
    }
    else
    {
        //
        pCloth[2].Create(o, 19, 0.0f, 8.0f, 10.0f, 10, 10, 180.0f, 180.0f, BITMAP_ROBE + 7, BITMAP_ROBE + 7,
                         PCT_CURVED | PCT_SHORT_SHOULDER | PCT_MASK_ALPHA);
        pCloth[2].AddCollisionSphere(-10.f, -10.0f, -10.0f, 25.0f, 17);
        pCloth[2].AddCollisionSphere(10.f, -10.0f, -10.0f, 25.0f, 17);
        pCloth[2].AddCollisionSphere(-10.f, -10.0f, 20.0f, 27.0f, 17);
        pCloth[2].AddCollisionSphere(10.f, -10.0f, 20.0f, 27.0f, 17);
    }

    if (c->Wing.Type == MODEL_CAPE_OF_EMPEROR)
    {
        numCloth = 6;
    }
    else
    {
        numCloth = 3;
    }

    if (c->BodyPart[BODYPART_ARMOR].Type == static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_DARK_LORD)
    {
        pCloth[3].Create(o, 18, 0.0f, 10.0f, -5.0f, 5, 5, 50.0f, 90.0f, BITMAP_DARK_LOAD_SKIRT,
                         BITMAP_DARK_LOAD_SKIRT,
                         PCT_MASK_ALPHA | PCT_HEAVY | PCT_STICKED | PCT_SHORT_SHOULDER);
        pCloth[3].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
        if (numCloth == 3)
            numCloth = 4;
    }
    else if (c->BodyPart[BODYPART_ARMOR].Type ==
             static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_LORDEMPEROR)
    {
        pCloth[3].Create(o, 18, 0.0f, 10.0f, -5.0f, 5, 5, 50.0f, 90.0f, BITMAP_DARKLOAD_SKIRT_3RD,
                         BITMAP_DARKLOAD_SKIRT_3RD,
                         PCT_MASK_ALPHA | PCT_HEAVY | PCT_STICKED | PCT_SHORT_SHOULDER);
        pCloth[3].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
        if (numCloth == 3)
            numCloth = 4;
    }

    if (c->Wing.Type == MODEL_CAPE_OF_EMPEROR)
    {
        pCloth[4].Create(o, 19, 30.0f, 15.0f, 10.0f, 2, 5, 12.0f, 200.0f, BITMAP_ROBE + 10,
                         BITMAP_ROBE + 10, PCT_FLAT | PCT_SHAPE_NORMAL | PCT_COTTON | PCT_MASK_ALPHA);
        pCloth[4].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
        pCloth[4].AddCollisionSphere(0.f, 0.0f, 0.0f, 35.0f, 17);

        pCloth[5].Create(o, 19, -30.0f, 20.0f, 10.0f, 2, 5, 12.0f, 200.0f, BITMAP_ROBE + 10,
                         BITMAP_ROBE + 10, PCT_FLAT | PCT_SHAPE_NORMAL | PCT_COTTON | PCT_MASK_ALPHA);
        pCloth[5].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
        pCloth[5].AddCollisionSphere(0.f, 0.0f, 0.0f, 35.0f, 17);
    }

}

void InstallDarkLordClassCloth(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    int numCloth = 4;
    if (c->Wing.Type == MODEL_CAPE_OF_EMPEROR)
    {
        numCloth = 6;
    }
    else
    {
        numCloth = 4;
    }

    auto* pCloth = new CPhysicsCloth[numCloth];

    pCloth[0].Create(o, 20, 0.0f, 0.0f, 20.0f, 6, 5, 30.0f, 70.0f, BITMAP_ROBE + 6, BITMAP_ROBE + 6,
                     PCT_CURVED | PCT_RUBBER2 | PCT_MASK_LIGHT | PLS_STRICTDISTANCE | PCT_SHORT_SHOULDER |
                         PCT_NORMAL_THICKNESS | PCT_OPT_HAIR);
    pCloth[0].SetWindMinMax(10, 50);
    pCloth[0].AddCollisionSphere(-10.f, 20.0f, 20.0f, 27.0f, 17);
    pCloth[0].AddCollisionSphere(10.f, 20.0f, 20.0f, 27.0f, 17);

    pCloth[1].Create(o, 20, 0.0f, 5.0f, 18.0f, 5, 5, 30.0f, 70.0f, BITMAP_ROBE + 6, BITMAP_ROBE + 6,
                     PCT_CURVED | PCT_RUBBER2 | PCT_MASK_BLEND | PLS_STRICTDISTANCE | PCT_SHORT_SHOULDER |
                         PCT_NORMAL_THICKNESS | PCT_OPT_HAIR);
    pCloth[1].SetWindMinMax(8, 40);
    pCloth[1].AddCollisionSphere(-10.f, 20.0f, 20.0f, 27.0f, 17);
    pCloth[1].AddCollisionSphere(10.f, 20.0f, 20.0f, 27.0f, 17);

    AttachDarkLordClassCloth(scratch, pCloth, numCloth);

    o->m_pCloth     = (void*)pCloth;
    o->m_byNumCloth = numCloth;
}

void InstallRageFighterClassCloth(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    int numCloth = (c->Wing.Type == MODEL_CAPE_OF_OVERRULE) ? 3 : 1;

    auto* pCloth = new CPhysicsCloth[numCloth];

    if (c->Wing.Type == MODEL_CAPE_OF_OVERRULE)
    {
        pCloth[0].Create(o, 19, 0.0f, 15.0f, 5.0f, 10, 10, 180.0f, 170.0f, BITMAP_MANTOE, BITMAP_MANTOE,
                         PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY | PCT_MASK_ALPHA);
        pCloth[0].AddCollisionSphere(-10.f, -10.0f, -10.0f, 35.0f, 17);
        pCloth[0].AddCollisionSphere(10.f, -10.0f, -10.0f, 35.0f, 17);
        pCloth[0].AddCollisionSphere(-10.f, -10.0f, 20.0f, 37.0f, 17);
        pCloth[0].AddCollisionSphere(10.f, -10.0f, 20.0f, 37.0f, 17);
    }
    else if (c->Wing.Type == MODEL_WING + 135)
    {
        pCloth[0].Create(o, 19, 0.0f, 15.0f, 5.0f, 10, 10, 150.0f, 130.0f, BITMAP_NCCAPE, BITMAP_NCCAPE,
                         PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY | PCT_MASK_ALPHA);
        pCloth[0].AddCollisionSphere(-10.f, -10.0f, -10.0f, 35.0f, 17);
        pCloth[0].AddCollisionSphere(10.f, -10.0f, -10.0f, 35.0f, 17);
        pCloth[0].AddCollisionSphere(-10.f, -10.0f, 20.0f, 37.0f, 17);
        pCloth[0].AddCollisionSphere(10.f, -10.0f, 20.0f, 37.0f, 17);
    }
    else
    {
        pCloth[0].Create(o, 19, 0.0f, 15.0f, 5.0f, 10, 10, 180.0f, 170.0f, BITMAP_NCCAPE, BITMAP_NCCAPE,
                         PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY | PCT_MASK_ALPHA);
        pCloth[0].AddCollisionSphere(-10.f, -10.0f, -10.0f, 35.0f, 17);
        pCloth[0].AddCollisionSphere(10.f, -10.0f, -10.0f, 35.0f, 17);
        pCloth[0].AddCollisionSphere(-10.f, -10.0f, 20.0f, 37.0f, 17);
        pCloth[0].AddCollisionSphere(10.f, -10.0f, 20.0f, 37.0f, 17);
    }

    if (c->Wing.Type == MODEL_CAPE_OF_OVERRULE)
    {
        pCloth[1].Create(o, 19, 25.0f, 15.0f, 2.0f, 2, 5, 12.0f, 180.0f, BITMAP_MANTO01, BITMAP_MANTO01,
                         PCT_FLAT | PCT_SHAPE_NORMAL | PCT_COTTON | PCT_ELASTIC_RAGE_L | PCT_MASK_ALPHA);
        pCloth[1].AddCollisionSphere(0.0f, -15.0f, -20.0f, 35.0f, 2);
        pCloth[1].AddCollisionSphere(0.0f, 0.0f, 0.0f, 45.0f, 17);

        pCloth[2].Create(o, 19, -25.0f, 15.0f, 2.0f, 2, 5, 12.0f, 180.0f, BITMAP_MANTO01, BITMAP_MANTO01,
                         PCT_FLAT | PCT_SHAPE_NORMAL | PCT_COTTON | PCT_ELASTIC_RAGE_R | PCT_MASK_ALPHA);
        pCloth[2].AddCollisionSphere(0.0f, -15.0f, -20.0f, 35.0f, 2);
        pCloth[2].AddCollisionSphere(0.0f, 0.0f, 0.0f, 50.0f, 17);
    }

    o->m_pCloth     = (void*)pCloth;
    o->m_byNumCloth = numCloth;
}

void InstallMonsterOrCostumeCloth(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* pCloth = new CPhysicsCloth[1];

    if (c->MonsterIndex == MONSTER_DEATH_KING)
    {
        pCloth[0].Create(o, 19, 0.0f, 10.0f, 0.0f, 10, 10, 55.0f, 140.0f, BITMAP_ROBE + 2, BITMAP_ROBE + 2,
                         PCT_CURVED | PCT_MASK_ALPHA);
        pCloth[0].AddCollisionSphere(-10.f, -10.0f, -10.0f, 35.0f, 17);
        pCloth[0].AddCollisionSphere(10.f, -10.0f, -10.0f, 35.0f, 17);
        pCloth[0].AddCollisionSphere(0.f, -10.0f, -40.0f, 50.0f, 19);
    }
    else if (c->MonsterIndex == MONSTER_NIGHTMARE)
    {
        pCloth[0].Create(o, 2, 0.0f, 0.0f, 0.0f, 6, 6, 180.0f, 100.0f, BITMAP_NIGHTMARE_ROBE,
                         BITMAP_NIGHTMARE_ROBE, PCT_CYLINDER | PCT_MASK_ALPHA);
    }
    else
    {
        if (c->Wing.Type == MODEL_WING_OF_RUIN)
        {
            pCloth[0].Create(o, 19, 0.0f, 15.0f, 0.0f, 10, 10, 120.0f, 120.0f, BITMAP_ROBE + 8,
                             BITMAP_ROBE + 8, PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY | PCT_MASK_ALPHA);
        }
        else
        {
            pCloth[0].Create(o, 19, 0.0f, 10.0f, 0.0f, 10, 10, /*45.0f*/ 75.0f, 120.0f, BITMAP_ROBE,
                             BITMAP_ROBE + 1, PCT_CURVED | PCT_SHORT_SHOULDER | PCT_HEAVY);
        }
    }
    o->m_pCloth     = (void*)pCloth;
    o->m_byNumCloth = 1;
}

void RefreshDarkLordHairCloth(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (!o || !o->m_pCloth)
        return;

    const int armorType = c->BodyPart[BODYPART_ARMOR].Type;
    int skirtBitmap = 0;
    if (armorType == static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_DARK_LORD)
        skirtBitmap = BITMAP_DARK_LOAD_SKIRT;
    else if (armorType == static_cast<int>(MODEL_BODY_ARMOR) + SKIN_CLASS_LORDEMPEROR)
        skirtBitmap = BITMAP_DARKLOAD_SKIRT_3RD;

    auto* cloth = (CPhysicsCloth*)o->m_pCloth;
    if (skirtBitmap == 0)
    {
        if (o->m_byNumCloth == 4)
        {
            cloth[3].Destroy();
            o->m_byNumCloth = 3;
        }
        else if (o->m_byNumCloth == 6 && cloth[3].GetOwner() != nullptr)
        {
            cloth[3].Destroy();
        }
        return;
    }

    const bool addFourthSegment = o->m_byNumCloth == 3;
    if (!addFourthSegment && !(o->m_byNumCloth == 6 && cloth[3].GetOwner() == nullptr))
        return;
    cloth[3].Create(o, 18, 0.0f, 8.0f, -5.0f, 5, 5, 50.0f, 90.0f, skirtBitmap, skirtBitmap,
                    PCT_MASK_ALPHA | PCT_HEAVY | PCT_STICKED | PCT_CURVED | PCT_SHORT_SHOULDER);
    cloth[3].AddCollisionSphere(0.0f, -15.0f, -20.0f, 30.0f, 2);
    if (addFourthSegment)
        o->m_byNumCloth = 4;
}

bool ShouldRenderClothSegment(AvatarRenderScratch& scratch, int i)
{
    auto* c = scratch.character;
    auto& CloakLight = scratch.cloakLight;
    if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD)
    {
        if (i == 2 && ((c->Wing.Type != MODEL_CAPE_OF_LORD && c->Wing.Type != MODEL_CAPE_OF_EMPEROR &&
                        c->Wing.Type != MODEL_WING + 130) &&
                       (CloakLight[0] == 1.f && CloakLight[1] == 1.f && CloakLight[2] == 1.f)))
        {
            return false;
        }
        if ((i >= 0 && i <= 1) && g_ChangeRingMgr->CheckDarkLordHair(c->Object.SubType) == true)
        {
            return false;
        }
        if (i == 3 && g_ChangeRingMgr->CheckDarkLordHair(c->Object.SubType) == true)
        {
            return false;
        }
    }
    if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
    {
        if (i == 0 && ((c->Wing.Type != MODEL_CAPE_OF_FIGHTER && c->Wing.Type != MODEL_CAPE_OF_OVERRULE &&
                        c->Wing.Type != MODEL_WING + 135) &&
                       (CloakLight[0] == 1.f && CloakLight[1] == 1.f && CloakLight[2] == 1.f)))
        {
            return false;
        }
    }
    if (i == 0 && g_ChangeRingMgr->CheckDarkCloak(c->Class, c->Object.SubType) == true)
    {
        return false;
    }

    if (c->Object.SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER ||
        c->Object.SubType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER)
    {
        return false;
    }
    return true;
}

void SimulateVisibleCloth(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& CloakLight = scratch.cloakLight;
    if (g_isCharacterBuff(o, eBuff_Cloaking))
        return;
    auto* pCloth = (CPhysicsCloth*)c->Object.m_pCloth;
    for (int i = 0; i < o->m_byNumCloth; ++i)
    {
        if (!ShouldRenderClothSegment(scratch, i))
            continue;

        float Flag = 0.005f;
        if (g_isCharacterBuff(o, eDeBuff_Stun) || g_isCharacterBuff(o, eDeBuff_Sleep))
        {
            Flag = 0.0f;
        }

        if (pCloth[i].GetOwner() == NULL)
        {
            continue;
        }
        else if (!pCloth[i].Move2(Flag, 5))
        {
            DeleteCloth(c, o);
            break;
        }
        else
        {
            pCloth[i].Render(&CloakLight);
        }
    }
}

void RenderCharacterCapeAndClassMark(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    const bool bCloak = scratch.cloak;
    if (!bCloak)
        return;

    if (!c->Object.m_pCloth)
    {
        if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD)
            InstallDarkLordClassCloth(scratch);
        else if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
            InstallRageFighterClassCloth(scratch);
        else
            InstallMonsterOrCostumeCloth(scratch);
    }
    else if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD)
    {
        RefreshDarkLordHairCloth(scratch);
    }
    SimulateVisibleCloth(scratch);
}


void RenderCharacterNameAndSiegeMarks(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Luminosity = (float)(rand() % 30 + 70) * 0.01f;
    if (c->PK >= PVP_MURDERER2)
    {
        Vector(1.f, 0.1f, 0.1f, c->Light);
    }
    else
    {
        VectorAdd(Light, o->Light, c->Light);

        int nCastle = BLOODCASTLE_NUM + (gMapManager.WorldActive - WD_11BLOODCASTLE_END);
        if (nCastle > 0 && nCastle <= BLOODCASTLE_NUM)  //. 블러드 캐슬일경우
        {
            if ((c->MonsterIndex >= MONSTER_DARK_SKULL_SOLDIER_1 && c->MonsterIndex <= MONSTER_MAGIC_SKELETON_1) ||
                (c->MonsterIndex >= MONSTER_DARK_SKULL_SOLDIER_2 && c->MonsterIndex <= MONSTER_MAGIC_SKELETON_2) ||
                (c->MonsterIndex == MONSTER_GIANT_OGRE_3 || c->MonsterIndex == MONSTER_RED_SKELETON_KNIGHT_3 ||
                 c->MonsterIndex == MONSTER_MAGIC_SKELETON_3) ||
                (c->MonsterIndex >= MONSTER_DARK_SKULL_SOLDIER_4 && c->MonsterIndex <= MONSTER_MAGIC_SKELETON_4) ||
                (c->MonsterIndex >= MONSTER_DARK_SKULL_SOLDIER_5 && c->MonsterIndex <= MONSTER_MAGIC_SKELETON_5) ||
                (c->MonsterIndex >= MONSTER_DARK_SKULL_SOLDIER_6 && c->MonsterIndex <= MONSTER_MAGIC_SKELETON_6) ||
                (c->MonsterIndex >= MONSTER_CHIEF_SKELETON_WARRIOR_7 && c->MonsterIndex <= MONSTER_MAGIC_SKELETON_7))
            {
                int level = nCastle / 3;
                if (level)
                    Vector(level * 0.5f, 0.1f, 0.1f, c->Light);
            }
        }
    }
}

void RenderCriticalDamageWeaponAura(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    constexpr float CritDamageEffectInterval = 1200.0f;
    if (g_isCharacterBuff(o, eBuff_Cloaking))
        return;
    if (!(g_isCharacterBuff(o, eBuff_AddCriticalDamage) && o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER &&
          c->LastCritDamageEffect < WorldTime - CritDamageEffectInterval))
        return;

    c->LastCritDamageEffect = WorldTime;
    bool  renderSkillWave   = (rand() % 20) ? true : false;
    short weaponType        = -1;
    Vector(0.f, 0.f, 0.f, p);
    Vector(1.f, 0.6f, 0.3f, Light);
    if (c->Weapon[0].Type != -1 &&
        c->Weapon[0].Type != MODEL_ARROWS &&
        c->Weapon[0].LinkBone >= 0 && c->Weapon[0].LinkBone < b->NumBones)
    {
        b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
        if (c->Weapon[0].Type >= MODEL_BOW && c->Weapon[0].Type < MODEL_BOW + MAX_ITEM_INDEX)
        {
            weaponType = 1;
        }
        CreateEffect(BITMAP_FLARE_FORCE, Position, o->Angle, o->Light, 1, o, weaponType,
                     c->Weapon[0].LinkBone);
        if (renderSkillWave == false)
        {
            CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 0);
        }
    }
    if (c->Weapon[1].Type != -1 && c->Weapon[1].Type != MODEL_BOLT &&
        c->Weapon[1].LinkBone >= 0 && c->Weapon[1].LinkBone < b->NumBones &&
        (c->Weapon[1].Type < MODEL_SHIELD || c->Weapon[1].Type >= MODEL_SHIELD + MAX_ITEM_INDEX))
    {
        b->TransformPosition(o->BoneTransform[c->Weapon[1].LinkBone], p, Position, true);
        if (c->Weapon[1].Type >= MODEL_BOW && c->Weapon[1].Type < MODEL_BOW + MAX_ITEM_INDEX)
        {
            weaponType = 1;
        }
        CreateEffect(BITMAP_FLARE_FORCE, Position, o->Angle, o->Light, 1, o, weaponType,
                     c->Weapon[1].LinkBone);
        if (renderSkillWave == false)
        {
            CreateEffect(MODEL_DARKLORD_SKILL, Position, o->Angle, Light, 1);
        }
    }

    PlayBuffer(SOUND_CRITICAL, o);
}

void UpdateEquippedWeaponAnimation(AvatarRenderScratch& scratch, PART_t* w)
{
    auto* o = scratch.object;
    if (o->CurrentAction == PLAYER_ATTACK_BOW || o->CurrentAction == PLAYER_ATTACK_CROSSBOW ||
        o->CurrentAction == PLAYER_ATTACK_FLY_BOW || o->CurrentAction == PLAYER_ATTACK_FLY_CROSSBOW)
    {
        if (w->Type == MODEL_STINGER_BOW)
        {
            w->CurrentAction = 1;
        }
        else
        {
            w->CurrentAction = 0;
        }
        w->PlaySpeed = Models[MODEL_PLAYER].Actions[PLAYER_ATTACK_BOW].PlaySpeed;
    }
    else if (w->Type == MODEL_FLAIL)
    {
        if (o->CurrentAction >= PLAYER_ATTACK_SWORD_RIGHT1 &&
            o->CurrentAction <= PLAYER_ATTACK_SWORD_RIGHT2)
        {
            w->CurrentAction = 2;
            w->PlaySpeed     = Models[MODEL_PLAYER].Actions[PLAYER_ATTACK_SWORD_RIGHT1].PlaySpeed;
        }
        else
        {
            w->CurrentAction = 1;
            w->PlaySpeed     = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed;
        }
    }
    else if (w->Type == MODEL_CRYSTAL_SWORD)
    {
        w->CurrentAction = 0;
        w->PlaySpeed     = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed * 2.f;
    }
    else if (w->Type == MODEL_STAFF_OF_RESURRECTION)
    {
        w->CurrentAction = 0;
        w->PlaySpeed     = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed * 15.f;
    }
    else if (w->Type == MODEL_PHOENIX_SOUL_STAR)
    {
        if (w->AnimationFrame < 2.f)
        {
            w->CurrentAction = 0;
            w->PlaySpeed     = Models[MODEL_PLAYER].Actions[PLAYER_STOP_RAGEFIGHTER].PlaySpeed * 1.5f;
            PlayBuffer(SOUND_EMPIREGUARDIAN_DEFENDER_ATTACK02);
        }
        else
        {
            w->AnimationFrame = 2.f;
        }
    }
    else if ((w->Type >= MODEL_SWORD && w->Type < MODEL_SWORD + MAX_ITEM_INDEX) ||
             w->Type == MODEL_STINGER_BOW || w->Type == MODEL_FROST_MACE ||
             w->Type == MODEL_ABSOLUTE_SCEPTER || w->Type == MODEL_RAVEN_STICK)
    {
        w->CurrentAction = 0;
        w->PlaySpeed = Models[MODEL_PLAYER].Actions[PLAYER_STOP_MALE].PlaySpeed;
    }
    else
    {
        w->CurrentAction       = 0;
        w->PlaySpeed           = 0.f;
        w->AnimationFrame      = 0.001f;
        w->PriorAnimationFrame = 0.f;
    }
}

void ChooseEquippedWeaponLight(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    if (w->Level >= 7)
    {
        Vector(Luminosity * 0.5f, Luminosity * 0.4f, Luminosity * 0.3f, Light);
    }
    else if (w->Level >= 5)
    {
        Vector(Luminosity * 0.3f, Luminosity * 0.3f, Luminosity * 0.5f, Light);
    }
    else if (w->Level >= 3)
    {
        Vector(Luminosity * 0.5f, Luminosity * 0.3f, Luminosity * 0.3f, Light);
    }
    else
    {
        Vector(Luminosity * 0.3f, Luminosity * 0.3f, Luminosity * 0.3f, Light);
    }
}

struct HeldSwordGlow
{
    int model;
    float length;
    float height;
};

constexpr HeldSwordGlow kHeldSwordGlows[] = {
    {MODEL_SWORD_OF_ASSASSIN, 110.f, 5.f},
    {MODEL_BLADE, 110.f, 5.f},
    {MODEL_DOUBLE_BLADE, 110.f, 5.f},
    {MODEL_SERPENT_SWORD, 110.f, -5.f},
    {MODEL_SWORD_OF_SALAMANDER, 110.f, -5.f},
    {MODEL_FALCHION, 110.f, 0.f},
    {MODEL_LIGHT_SABER, 110.f, 0.f},
    {MODEL_LIGHTING_SWORD, 150.f, 0.f},
    {MODEL_LEGENDARY_SWORD, 150.f, 0.f},
    {MODEL_HELIACAL_SWORD, 160.f, 0.f},
};

bool TryRenderHeldSwordGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    static constexpr auto glowBySword = [] {
        std::array<const HeldSwordGlow*, MAX_ITEM_INDEX> indexed{};
        for (const auto& glow : kHeldSwordGlows)
            indexed[glow.model - MODEL_SWORD] = &glow;
        return indexed;
    }();
    const auto modelIndex = w->Type - MODEL_SWORD;
    if (modelIndex < 0 || modelIndex >= MAX_ITEM_INDEX)
        return false;
    const auto* glow = glowBySword[modelIndex];
    if (!glow)
        return false;

    if (w->Type == MODEL_HELIACAL_SWORD)
        Vector(Luminosity, Luminosity, Luminosity, Light);
    Vector(0.f, -glow->length, glow->height, Position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
    CreateSprite(BITMAP_LIGHT, p, 1.4f, Light, o);
    return true;
}

void RenderHeldDarkBreakerGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    auto& Position = scratch.position;
    float Scale   = sinf(WorldTime * 0.004f) * 10.f + 20.f;
    {
        vec3_t pos1, pos2;

        Vector(0.f, -20.f, -40.f, Position);
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, pos1, true);
        Vector(0.f, -160.f, -10.f, Position);
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, pos2, true);
        CreateJoint(BITMAP_FLARE + 1, pos1, pos2, o->Angle, 4, o, Scale);

        Vector(0.f, -10.f, 28.f, Position);
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, pos1, true);
        Vector(0.f, -145.f, 18.f, Position);
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, pos2, true);
        CreateJoint(BITMAP_FLARE + 1, pos1, pos2, o->Angle, 4, o, Scale);
    }
}

void RenderHeldThunderBladeGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;

    Vector(0.f, -20.f, 15.f, Position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);

    float Scale = sinf(WorldTime * 0.004f) * 0.3f + 0.3f;
    Vector(Scale * 0.2f, Scale * 0.2f, Scale * 1.f, Light);
    CreateSprite(BITMAP_SHINY + 1, p, Scale + 1.f, Light, o, 0);

    Vector(0.f, -133.f, 7.f, Position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, Position, true);

    Scale = (Scale * 20.f) + 20.f;
    CreateJoint(BITMAP_JOINT_THUNDER, p, Position, o->Angle, 10, NULL, Scale);
    CreateJoint(BITMAP_JOINT_THUNDER, p, Position, o->Angle, 10, NULL, Scale);
    CreateJoint(BITMAP_JOINT_THUNDER, p, Position, o->Angle, 10, NULL, Scale);
}

void RenderHeldDragonSoulStaffGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(0.f, -120.f, 5.f, Position);
    Vector(Luminosity * 0.6f, Luminosity * 0.6f, Luminosity * 2.f, Light);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
    CreateSprite(BITMAP_SHINY + 1, p, 1.5f, Light, o);
    CreateSprite(BITMAP_LIGHT, p, Luminosity + 1.f, Light, o);

    Vector(0.f, 100.f, 10.f, Position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
    CreateSprite(BITMAP_LIGHT, p, Luminosity + 1.f, Light, o);
}

void RenderHeldGorgonStaffGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(0.f, -90.f, 0.f, Position);
    Vector(Luminosity * 0.4f, Luminosity * 0.8f, Luminosity * 0.6f, Light);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
    CreateSprite(BITMAP_SHINY + 1, p, 2.f, Light, o);
}

void RenderHeldLegendaryShieldGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(20.f, 0.f, 0.f, Position);
    Vector(Luminosity * 0.4f, Luminosity * 0.6f, Luminosity * 1.5f, Light);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
    CreateSprite(BITMAP_SHINY + 1, p, 1.5f, Light, o);
}

void RenderHeldLegendaryStaffGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(0.f, -145.f, 0.f, Position);
    Vector(Luminosity * 0.4f, Luminosity * 0.6f, Luminosity * 1.f, Light);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
    CreateSprite(BITMAP_SHINY + 1, p, 1.5f, Light, o);
    CreateSprite(BITMAP_LIGHTNING + 1, p, 0.3f, Light, o);
}

void RenderHeldChaosLightningStaffGlow(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 0.4f, Luminosity * 0.6f, Luminosity * 1.f, Light);
    RenderBrightEffect(b, BITMAP_SHINY + 1, 27, 2.f, Light, o);

    for (int j = 28; j <= 37; j++)
    {
        RenderBrightEffect(b, BITMAP_LIGHT, j, 1.5f, Light, o);
    }
}

void RenderHeldStaffOfResurrectionGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(0.f, -145.f, 0.f, Position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
    Vector(Luminosity * 1.f, Luminosity * 0.6f, Luminosity * 0.4f, Light);
    CreateSprite(BITMAP_SPARK, p, 3.f, Light, o);
    CreateSprite(BITMAP_SHINY + 2, p, 1.5f, Light, o);

    for (int j = 0; j < 4; j++)
    {
        Vector((float)(rand() % 20 - 10), (float)(rand() % 20 - 10 - 90.f),
               (float)(rand() % 20 - 10), Position);
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
        if (rand_fps_check(1))
        {
            CreateParticle(BITMAP_SPARK, p, o->Angle, Light, 1);
        }
    }
    Vector(Luminosity * 1.f, Luminosity * 0.2f, Luminosity * 0.1f, Light);

    for (int j = 0; j < 10; j++)
    {
        if (rand() % 4 < 3)
        {
            Vector(0.f, -j * 20 + 60.f, 0.f, Position);
            Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
            CreateSprite(BITMAP_LIGHT, p, 1.f, Light, o);
        }
    }
}

void RenderHeldViolentWindStickGlow(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 0.2f, Luminosity * 0.3f, Luminosity * 1.4f, Light);
    Vector(0.f, 0.f, 0.f, Position);
    b->TransformPosition(BoneTransform[1], Position, p, true);
    CreateSprite(BITMAP_SHINY + 1, p, 1.f, Light, o, -(int)WorldTime * 0.1f);
    b->TransformPosition(BoneTransform[2], Position, p, true);
    CreateSprite(BITMAP_SHINY + 1, p, 0.5f, Light, o, (int)WorldTime * 0.1f);
}

void RenderHeldRedWingStickGlow(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 1.0f, Luminosity * 0.3f, Luminosity * 0.4f, Light);
    Vector(0.f, 0.f, 0.f, Position);
    b->TransformPosition(BoneTransform[1], Position, p, true);
    CreateSprite(BITMAP_SHINY + 1, p, 1.f, Light, o, -(int)WorldTime * 0.1f);
    CreateSprite(BITMAP_SHINY + 1, p, 1.f, Light, o, -(int)WorldTime * 0.13f);
}

void RenderHeldAncientStickGlow(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    float Scale      = absf(sinf(WorldTime * 0.002f)) * 0.2f;
    Luminosity = absf(sinf(WorldTime * 0.002f)) * 0.4f;
    Vector(0.5f + Luminosity, 0.2f + Luminosity, 0.9f + Luminosity, Light);

    for (int j = 1; j <= 4; ++j)
        RenderBrightEffect(b, BITMAP_LIGHT, j, Scale + 1.0f, Light, o);
}

void RenderHeldDemonicStickGlow(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    float Scale      = absf(sinf(WorldTime * 0.002f)) * 0.2f;
    Luminosity = absf(sinf(WorldTime * 0.002f)) * 0.4f;
    Vector(0.5f + Luminosity, 0.2f + Luminosity, 0.9f + Luminosity, Light);

    for (int j = 1; j <= 2; ++j)
    {
        RenderBrightEffect(b, BITMAP_SHINY + 1, j, Scale + 1.0f, Light, o);
        RenderBrightEffect(b, BITMAP_LIGHT, j, Scale + 1.0f, Light, o);
    }
    Vector(0.8f + Luminosity, 0.6f + Luminosity, 0.3f + Luminosity, Light);
    RenderBrightEffect(b, BITMAP_LIGHT, 3, Scale + 1.0f, Light, o);
}

void RenderHeldStormBlitzStickGlow(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    float Scale      = absf(sinf(WorldTime * 0.002f)) * 0.2f;
    Luminosity = absf(sinf(WorldTime * 0.002f)) * 0.4f;
    Vector(0.5f + Luminosity, 0.2f + Luminosity, 0.9f + Luminosity, Light);

    for (int j = 2; j <= 3; ++j)
        RenderBrightEffect(b, BITMAP_LIGHT, j, Scale + 1.0f, Light, o);

    Vector(0.8f + Luminosity, 0.6f + Luminosity, 0.3f + Luminosity, Light);
    RenderBrightEffect(b, BITMAP_SHINY + 2, 2, Scale + 1.0f, Light, o);
}

void RenderHeldEternalWingStickGlow(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    Vector(1.0f, 0.2f, 0.1f, Light);
    Vector(0.f, 0.f, 0.f, Position);
    b->TransformPosition(BoneTransform[2], Position, p, true);
    CreateSprite(BITMAP_EVENT_CLOUD, p, 0.25f, Light, o, -(int)WorldTime * 0.1f);
    CreateSprite(BITMAP_EVENT_CLOUD, p, 0.25f, Light, o, -(int)WorldTime * 0.2f);
    Vector(1.0f, 0.4f, 0.3f, Light);
    RenderBrightEffect(b, BITMAP_SHINY + 1, 2, 1.0f, Light, o);
    Vector(1.0f, 0.2f, 0.0f, Light);
    if (rand_fps_check(1))
    {
        CreateParticle(BITMAP_SPARK + 1, p, o->Angle, Light, 16, 1.0f);
        CreateParticle(BITMAP_SPARK + 1, p, o->Angle, Light, 23, 1.0f);
    }

#ifdef ASG_ADD_ETERNALWING_STICK_EFFECT
    if (rand_fps_check(20))
        CreateParticle(BITMAP_SPARK + 1, p, o->Angle, Light, 20, 1.0f);
    Vector(1.0f, 0.0f, 0.0f, Light);
    RenderBrightEffect(b, BITMAP_LIGHT, 2, 3.0f, Light, o);
#endif  // ASG_ADD_ETERNALWING_STICK_EFFECT
}

void RenderHeldSaintCrossbowGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 0.4f, Luminosity * 0.6f, Luminosity * 1.f, Light);

    for (int j = 0; j < 6; j++)
    {
        Vector(0.f, -10.f, -j * 20.f, Position);
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
        CreateSprite(BITMAP_LIGHT, p, 2.f, Light, o);
    }
}

void RenderHeldCrystalSwordGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(Luminosity * 1.f, Luminosity * 0.6f, Luminosity * 0.4f, Light);

    for (int j = 0; j < 8; j++)
    {
        if (rand() % 4 < 3)
        {
            Vector(0.f, -j * 20 - 30.f, 0.f, Position);
            Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
            CreateSprite(BITMAP_LIGHT, p, 1.f, Light, o);
        }
    }
}

void RenderHeldChaosDragonAxeGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    Vector(0.f, -84.f, 0.f, Position);
    Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
    float Scale = sinf(WorldTime * 0.004f) * 0.3f + 0.7f;
    Vector(Scale * 1.f, Scale * 0.2f, Scale * 0.1f, Light);
    CreateSprite(BITMAP_SHINY + 1, p, Scale + 1.5f, Light, o);

    for (int j = 0; j < 5; j++)
    {
        Vector(0.f, -j * 20.f - 10.f, 0.f, Position);
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
        CreateSprite(BITMAP_SHINY + 1, p, 1.f, Light, o);
    }
    Vector(Scale * 0.5f, Scale * 0.1f, Scale * 0.05f, Light);
    RenderBrightEffect(b, BITMAP_SHINY + 1, 2, 1.f, Light, o);
    RenderBrightEffect(b, BITMAP_SHINY + 1, 6, 1.f, Light, o);
}

void RenderHeldFeatheredCrossbowGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    auto* o = scratch.object;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    if (w->Type == MODEL_BLUEWING_CROSSBOW)
    {
        Vector(Luminosity * 0.2f, Luminosity * 0.4f, Luminosity * 0.6f, Light);
    }
    else
    {
        Vector(Luminosity * 0.6f, Luminosity * 0.4f, Luminosity * 0.2f, Light);
    }

    for (int j = 0; j < 6; j++)
    {
        Vector(0.f, -20.f, (float)(-j * 20), Position);
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], Position, p, true);
        CreateSprite(BITMAP_LIGHT, p, 2.f, Light, o);
    }
}

void RenderHeldWeaponAmbientGlow(AvatarRenderScratch& scratch, const PART_t* w)
{
    if (TryRenderHeldSwordGlow(scratch, w))
        return;
    switch (w->Type)
    {
        case MODEL_DARK_BREAKER:
            RenderHeldDarkBreakerGlow(scratch, w);
            break;
        case MODEL_THUNDER_BLADE:
            RenderHeldThunderBladeGlow(scratch, w);
            break;
        case MODEL_DRAGON_SOUL_STAFF:
            RenderHeldDragonSoulStaffGlow(scratch, w);
            break;
        case MODEL_GORGON_STAFF:
            RenderHeldGorgonStaffGlow(scratch, w);
            break;
        case MODEL_LEGENDARY_SHIELD:
            RenderHeldLegendaryShieldGlow(scratch, w);
            break;
        case MODEL_LEGENDARY_STAFF:
            RenderHeldLegendaryStaffGlow(scratch, w);
            break;
        case MODEL_CHAOS_LIGHTNING_STAFF:
            RenderHeldChaosLightningStaffGlow(scratch);
            break;
        case MODEL_STAFF_OF_RESURRECTION:
            RenderHeldStaffOfResurrectionGlow(scratch, w);
            break;
        case MODEL_VIOLENT_WIND_STICK:
            RenderHeldViolentWindStickGlow(scratch);
            break;
        case MODEL_RED_WING_STICK:
            RenderHeldRedWingStickGlow(scratch);
            break;
        case MODEL_ANCIENT_STICK:
            RenderHeldAncientStickGlow(scratch);
            break;
        case MODEL_DEMONIC_STICK:
            RenderHeldDemonicStickGlow(scratch);
            break;
        case MODEL_STORM_BLITZ_STICK:
            RenderHeldStormBlitzStickGlow(scratch);
            break;
        case MODEL_ETERNAL_WING_STICK:
            RenderHeldEternalWingStickGlow(scratch);
            break;
        case MODEL_SAINT_CROSSBOW:
            RenderHeldSaintCrossbowGlow(scratch, w);
            break;
        case MODEL_CRYSTAL_SWORD:
            RenderHeldCrystalSwordGlow(scratch, w);
            break;
        case MODEL_CHAOS_DRAGON_AXE:
            RenderHeldChaosDragonAxeGlow(scratch, w);
            break;
        case MODEL_BLUEWING_CROSSBOW:
        case MODEL_AQUAGOLD_CROSSBOW:
            RenderHeldFeatheredCrossbowGlow(scratch, w);
            break;
    }
}

void RenderWeaponsInHand(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const int Select = scratch.select;
    const bool Translate = scratch.translate;
    RenderCriticalDamageWeaponAura(scratch);
    c->PostMoveProcess_Process();

    for (int i = 0; i < 2; ++i)
    {
        if (i == 0)
        {
            if (o->CurrentAction == PLAYER_ATTACK_SKILL_FURY_STRIKE && o->AnimationFrame <= 4.f)
            {
                continue;
            }

            if (true == c->PostMoveProcess_IsProcessing())
            {
                c->Skill = 0;

                continue;
            }
        }

        PART_t* w = &c->Weapon[i];
        if (w->Type == -1 || w->Type == MODEL_BOLT || w->Type == MODEL_ARROWS || w->Type == MODEL_DARK_RAVEN_ITEM)
            continue;
        UpdateEquippedWeaponAnimation(scratch, w);
        if (g_CMonkSystem.IsSwordformGloves(w->Type))
            g_CMonkSystem.RenderSwordformGloves(c, w->Type, i, o->Alpha, Translate, Select);
        else
            RenderLinkObject(0.f, 0.f, 0.f, c, w, w->Type, w->Level, w->ExcellentFlags, false, Translate);

        ChooseEquippedWeaponLight(scratch, w);
        if (c->PK < PVP_MURDERER2 && c->Level != 4)
            RenderHeldWeaponAmbientGlow(scratch, w);
    }
}

void ResetHolsteredPhoenixSoulStar(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    for (int i = 0; i < 2; i++)
    {
        if (c->Weapon[i].Type == MODEL_PHOENIX_SOUL_STAR)
        {
            if (c->Weapon[i].AnimationFrame > 0.f)
            {
                PlayBuffer(SOUND_EMPIREGUARDIAN_DEFENDER_ATTACK02);
                c->Weapon[i].CurrentAction       = 0;
                c->Weapon[i].AnimationFrame      = 0;
                c->Weapon[i].PriorAnimationFrame = 0;
                c->Weapon[i].PlaySpeed           = 0;
            }
        }
    }
}

void RenderCharacterBackAndHandEquipment(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    const bool Translate = scratch.translate;
    if (!gMapManager.InChaosCastle() && !(gMapManager.IsCursedTemple() && !c->SafeZone))
    {
        NextGradeObjectRender(c);
    }

    for (int i = 0; i < 2; i++)
    {
        if (g_CMonkSystem.EqualItemModelType(c->Weapon[i].Type) == MODEL_PHOENIX_SOUL_STAR)
        {
            g_CMonkSystem.RenderPhoenixGloves(c, i);
        }
    }

    if (RenderCharacterBackItem(c, o, Translate))
        ResetHolsteredPhoenixSoulStar(scratch);
    else
        RenderWeaponsInHand(scratch);
}


bool RenderFlashPartyLinks(CHARACTER* caster, OBJECT* object, vec3_t position)
{
    if (PartyNumber <= 0)
        return true;
    if (!g_pPartyManager->IsPartyMemberChar(caster))
        return false;

    for (int i = 0; i < PartyNumber; ++i)
    {
        const int targetIndex = Party[i].index;
        if (targetIndex < 0 || targetIndex >= MAX_CHARACTERS_CLIENT)
            continue;
        CHARACTER* target = &CharactersClient[targetIndex];
        if (target == caster)
            continue;

        VectorCopy(target->Object.Position, position);
        position[2] += 150.f;
        CreateJoint(BITMAP_JOINT_ENERGY, position, position, object->Angle, 12, object, 20.f);
        CreateJoint(BITMAP_JOINT_ENERGY, position, position, object->Angle, 13, object, 20.f);
    }
    return true;
}

bool RenderFlashCastAura(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD ||
        o->CurrentAction == PLAYER_ATTACK_RIDE_ATTACK_FLASH ||
        o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_FLASH)
    {
        if (o->AnimationFrame >= 1.2f && o->AnimationFrame < 1.6f)
        {
            vec3_t Angle;
            Vector(1.f, 0.f, 0.f, Angle);
            CreateEffect(BITMAP_GATHERING, o->Position, o->Angle, o->Light, 2, o);

            PlayBuffer(SOUND_ELEC_STRIKE_READY);
        }

        if (o->AnimationFrame < 2.f && !RenderFlashPartyLinks(c, o, Position))
            return false;

        if (o->AnimationFrame >= 7 && o->AnimationFrame < 8)
        {
            vec3_t Angle, Light;

            if (c->Weapon[0].LinkBone >= 0 && c->Weapon[0].LinkBone < b->NumBones)
                b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
            else
                VectorCopy(o->Position, Position);

            Vector(0.8f, 0.5f, 1.f, Light);
            Vector(180.f, 45.f, 0.f, Angle);
            CreateEffect(MODEL_DARKLORD_SKILL, Position, Angle, Light, 2);

            Vector(0.f, 0.f, o->Angle[2], Angle);
            CreateEffect(MODEL_DARKLORD_SKILL, Position, Angle, Light, 2);
        }
    }
    else
    {
        if (g_isCharacterBuff(o, eBuff_Cloaking) &&
            c->Weapon[0].LinkBone >= 0 && c->Weapon[0].LinkBone < b->NumBones)
        {
            b->TransformPosition(o->BoneTransform[c->Weapon[0].LinkBone], p, Position, true);
            Vector(0.1f, 0.1f, 1.f, Light);
            float Scale = o->AnimationFrame * 0.1f;
            CreateSprite(BITMAP_LIGHTNING + 1, Position, Scale * 0.3f, Light, o);
            CreateSprite(BITMAP_LIGHTNING + 1, Position, Scale * 1.f, o->Light, o, -(int)WorldTime * 0.1f);
            CreateSprite(BITMAP_LIGHTNING + 1, Position, Scale * 2.5f, o->Light, o, (int)WorldTime * 0.1f);
        }
    }
    return true;
}

void RenderLightningOrbCastAura(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    vec3_t vLight, vRelativePos, vWorldPos;
    Vector(1.0f, 1.0f, 1.0f, vLight);
    Vector(0.f, 0.f, 0.f, vRelativePos);
    Vector(0.f, 0.f, 0.f, vWorldPos);
    // 27 "Bip01 R Forearm"
    b->TransformPosition(o->BoneTransform[27], vRelativePos, vWorldPos, true);

    Vector(0.2f, 0.2f, 1.0f, vLight);
    CreateEffect(MODEL_FENRIR_THUNDER, vWorldPos, o->Angle, vLight, 2, o);
    CreateEffect(MODEL_FENRIR_THUNDER, vWorldPos, o->Angle, vLight, 2, o);
}

struct SummonerCastColors
{
    int skill;
    vec3_t shiny;
    vec3_t pin;
    vec3_t particles;
    bool blind = false;
};

constexpr SummonerCastColors kSummonerCastColors[] = {
    {AT_SKILL_ALICE_SLEEP, {0.5f, 0.2f, 0.8f}, {0.7f, 0.0f, 0.8f}, {0.6f, 0.1f, 0.8f}},
    {AT_SKILL_ALICE_SLEEP_STR, {0.5f, 0.2f, 0.8f}, {0.7f, 0.0f, 0.8f}, {0.6f, 0.1f, 0.8f}},
    {AT_SKILL_ALICE_BLIND, {1.f, 1.f, 1.f}, {1.f, 1.f, 1.f}, {1.f, 1.f, 1.f}, true},
    {AT_SKILL_ALICE_THORNS, {0.8f, 0.5f, 0.2f}, {0.8f, 0.5f, 0.2f}, {0.8f, 0.5f, 0.2f}},
    {AT_SKILL_ALICE_BERSERKER, {1.f, 0.1f, 0.2f}, {1.f, 0.1f, 0.2f}, {1.f, 0.1f, 0.2f}},
    {AT_SKILL_ALICE_BERSERKER_STR, {1.f, 0.1f, 0.2f}, {1.f, 0.1f, 0.2f}, {1.f, 0.1f, 0.2f}},
    {AT_SKILL_ALICE_WEAKNESS, {0.8f, 0.1f, 0.1f}, {0.8f, 0.1f, 0.1f}, {0.8f, 0.1f, 0.1f}},
    {AT_SKILL_ALICE_ENERVATION, {0.25f, 1.f, 0.7f}, {0.25f, 1.f, 0.7f}, {0.25f, 1.f, 0.7f}},
};

void RenderSummonerCastAura(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto iSkillType = CharacterAttribute->Skill[Hero->CurrentSkill];

    vec3_t vLight, vRelativePos, vWorldPos;
    Vector(1.0f, 1.0f, 1.0f, vLight);
    Vector(0.f, 0.f, 0.f, vRelativePos);
    Vector(0.f, 0.f, 0.f, vWorldPos);
    b->TransformPosition(o->BoneTransform[37], vRelativePos, vWorldPos, true);  // "Bip01 L Hand"

    float fRot = (WorldTime * 0.0006f) * 360.0f;


    const auto* colors = std::ranges::find(kSummonerCastColors, iSkillType, &SummonerCastColors::skill);
    if (colors != std::end(kSummonerCastColors))
    {
        const int spriteKind = colors->blind ? 1 : 0;
        VectorCopy(colors->shiny, vLight);
        CreateSprite(BITMAP_SHINY + 5, vWorldPos, 1.0f, vLight, o, fRot, spriteKind);
        CreateSprite(BITMAP_SHINY + 5, vWorldPos, 0.7f, vLight, o, -fRot, spriteKind);
        VectorCopy(colors->pin, vLight);
        CreateSprite(BITMAP_PIN_LIGHT, vWorldPos, 1.7f, vLight, o, (float)(rand() % 360), spriteKind);
        CreateSprite(BITMAP_PIN_LIGHT, vWorldPos, 1.5f, vLight, o, (float)(rand() % 360), spriteKind);
    }
    // The original also samples the FPS gate for unknown skills.
    if (rand_fps_check(1) && colors != std::end(kSummonerCastColors))
    {
        VectorCopy(colors->particles, vLight);
        CreateParticle(BITMAP_LIGHT + 2, vWorldPos, o->Angle, vLight, colors->blind ? 4 : 0, 1.0f);
        CreateParticle(BITMAP_CLUD64, vWorldPos, o->Angle, vLight, colors->blind ? 5 : 3, 0.5f);
    }
}

void RenderChainLightningCastAura(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    vec3_t vRelativePos, vWorldPos, vLight;
    Vector(0.f, 0.f, 0.f, vRelativePos);
    Vector(0.4f, 0.4f, 0.8f, vLight);

    b->TransformPosition(o->BoneTransform[37], vRelativePos, vWorldPos, true);  // "Bip01 L Hand"

    if (rand_fps_check(1))
    {
        CreateEffect(MODEL_FENRIR_THUNDER, vWorldPos, o->Angle, vLight, 2, o);
        CreateEffect(MODEL_FENRIR_THUNDER, vWorldPos, o->Angle, vLight, 2, o);
    }

    CreateSprite(BITMAP_LIGHT, vWorldPos, 1.5f, vLight, o, 0.f);

    b->TransformPosition(o->BoneTransform[28], vRelativePos, vWorldPos, true);  // "Bip01 R Hand"
    if (rand_fps_check(1))
    {
        CreateEffect(MODEL_FENRIR_THUNDER, vWorldPos, o->Angle, vLight, 2, o);
        CreateEffect(MODEL_FENRIR_THUNDER, vWorldPos, o->Angle, vLight, 2, o);
    }

    CreateSprite(BITMAP_LIGHT, vWorldPos, 1.5f, vLight, o, 0.f);
}

void RenderCombatPowerBuffs(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    const bool hasAttackBuff = g_isCharacterBuff(o, eBuff_Attack) || g_isCharacterBuff(o, eBuff_HelpNpc);
    if ((!hasAttackBuff && !g_isCharacterBuff(o, eBuff_Defense)) || g_isCharacterBuff(o, eBuff_Cloaking))
        return;

    if (hasAttackBuff)
    {
        for (int i = 0; i < 2; i++)
        {
            if (c->Weapon[i].Type == -1 || c->Weapon[i].LinkBone < 7 ||
                c->Weapon[i].LinkBone >= b->NumBones)
                continue;
            Luminosity = (float)(rand() % 30 + 70) * 0.01f;
            Vector(Luminosity * 1.f, Luminosity * 0.3f, Luminosity * 0.2f, Light);
            b->TransformPosition(o->BoneTransform[c->Weapon[i].LinkBone], p, Position, true);
            CreateSprite(BITMAP_SHINY + 1, Position, 1.5f, Light, o);
            b->TransformPosition(o->BoneTransform[c->Weapon[i].LinkBone - 6], p, Position, true);
            CreateSprite(BITMAP_SHINY + 1, Position, 1.5f, Light, o);
            b->TransformPosition(o->BoneTransform[c->Weapon[i].LinkBone - 7], p, Position, true);
            CreateSprite(BITMAP_SHINY + 1, Position, 1.5f, Light, o);
        }
    }
    if (SearchJoint(MODEL_SPEARSKILL, o, 4) || SearchJoint(MODEL_SPEARSKILL, o, 9))
        return;
    for (int i = 0; i < 5; ++i)
    {
        CreateJoint(MODEL_SPEARSKILL, o->Position, o->Position, o->Angle, 4, o, 20.0f, -1, 0, 0,
                    c->TargetCharacter);
    }
}

void RenderSealAndStaffBuffs(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (g_isCharacterBuff((&c->Object), eBuff_PcRoomSeal1) ||
        g_isCharacterBuff((&c->Object), eBuff_PcRoomSeal2) ||
        g_isCharacterBuff((&c->Object), eBuff_PcRoomSeal3) || g_isCharacterBuff((&c->Object), eBuff_Seal1) ||
        g_isCharacterBuff((&c->Object), eBuff_Seal2) || g_isCharacterBuff((&c->Object), eBuff_Seal3) ||
        g_isCharacterBuff((&c->Object), eBuff_Seal4))
    {
        if (SearchJoint(MODEL_SPEARSKILL, o, 10) == false && SearchJoint(MODEL_SPEARSKILL, o, 11) == false)
        {
            for (int i = 0; i < 3; ++i)
            {
                CreateJoint(MODEL_SPEARSKILL, o->Position, o->Position, o->Angle, 10, o, 12.0f, -1, 0, 0,
                            c->Key);
            }
        }
    }
    else
    {
        DeleteJoint(MODEL_SPEARSKILL, o, 10);
        DeleteJoint(MODEL_SPEARSKILL, o, 11);
    }
    if (g_isCharacterBuff((&c->Object), eBuff_Thorns))
    {
        if (SearchJoint(BITMAP_FLARE, o, 43) == false)
        {
            vec3_t vLight;
            Vector(0.9f, 0.6f, 0.1f, vLight);
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 43, o, 50.f, 0, 0, 0, 0, vLight);
        }
    }
    else
    {
        DeleteJoint(BITMAP_FLARE, o, 43);
    }

    if (g_isCharacterBuff((&c->Object), eBuff_Berserker))
    {
        if (!SearchEffect(BITMAP_ORORA, o, 0))
        {
            vec3_t vLight[2];
            Vector(0.9f, 0.0f, 0.1f, vLight[0]);
            Vector(1.0f, 1.0f, 1.0f, vLight[1]);
            for (int i = 0; i < 4; ++i)
            {
                CreateEffect(BITMAP_ORORA, o->Position, o->Angle, vLight[0], i, o);
                if (i == 2 || i == 3)
                    CreateEffect(BITMAP_SPARK + 2, o->Position, o->Angle, vLight[1], i, o);
            }
            CreateEffect(BITMAP_LIGHT_MARKS, o->Position, o->Angle, vLight[0], 0, o);
        }
    }
    else
    {
        for (int i = 0; i < 4; ++i)
        {
            DeleteEffect(BITMAP_ORORA, o, i);
            if (i == 2 || i == 3)
                DeleteEffect(BITMAP_SPARK + 2, o, i);
        }
        DeleteEffect(BITMAP_LIGHT_MARKS, o);
    }
}

void RenderSummonerControlDebuffs(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (g_isCharacterBuff((&c->Object), eDeBuff_Blind))
    {
        if (SearchEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o, 3) == false)
        {
            vec3_t vLight;
            Vector(1.0f, 1.f, 1.f, vLight);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o->Position, o->Angle, vLight, 3, o);
        }
    }
    else
    {
        DeleteEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o, 3);
    }

    if (g_isCharacterBuff((&c->Object), eDeBuff_Sleep))
    {
        if (SearchEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o, 4) == false)
        {
            vec3_t vLight;
            Vector(0.8f, 0.3f, 0.9f, vLight);
            CreateEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o->Position, o->Angle, vLight, 4, o);
        }
    }
    else
    {
        DeleteEffect(MODEL_ALICE_BUFFSKILL_EFFECT, o, 4);
    }

    if (g_isCharacterBuff((&c->Object), eDeBuff_AttackDown))
    {
        if (!SearchEffect(BITMAP_SHINY + 6, o, 1))
        {
            vec3_t vLight;
            Vector(1.4f, 0.2f, 0.2f, vLight);
            CreateEffect(BITMAP_SHINY + 6, o->Position, o->Angle, vLight, 1, o, -1, 0, 0, 0, 0.5f);
            CreateEffect(BITMAP_PIN_LIGHT, o->Position, o->Angle, vLight, 1, o, -1, 0, 0, 0, 1.f);
        }
    }
    else
    {
        DeleteEffect(BITMAP_SHINY + 6, o, 1);
        DeleteEffect(BITMAP_PIN_LIGHT, o, 1);
    }

    if (g_isCharacterBuff((&c->Object), eDeBuff_DefenseDown))
    {
        if (!SearchEffect(BITMAP_SHINY + 6, o, 2))
        {
            vec3_t vLight;
            Vector(0.25f, 1.0f, 0.7f, vLight);
            CreateEffect(BITMAP_SHINY + 6, o->Position, o->Angle, vLight, 2, o, -1, 0, 0, 0, 0.5f);
            CreateEffect(BITMAP_PIN_LIGHT, o->Position, o->Angle, vLight, 2, o, -1, 0, 0, 0, 1.f);
        }
    }
    else
    {
        DeleteEffect(BITMAP_SHINY + 6, o, 2);
        DeleteEffect(BITMAP_PIN_LIGHT, o, 2);
    }
}

void RenderSummonedDamageAndMagicBuff(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (g_isCharacterBuff((&c->Object), eDeBuff_SahamuttDOT))
    {
        g_SummonSystem.CreateDamageOfTimeEffect(AT_SKILL_SUMMON_EXPLOSION, &c->Object);
    }
    else
    {
        g_SummonSystem.RemoveDamageOfTimeEffect(AT_SKILL_SUMMON_EXPLOSION, &c->Object);
    }

    if (g_isCharacterBuff((&c->Object), eDeBuff_NeilDOT))
    {
        g_SummonSystem.CreateDamageOfTimeEffect(AT_SKILL_SUMMON_REQUIEM, &c->Object);
    }
    else
    {
        g_SummonSystem.RemoveDamageOfTimeEffect(AT_SKILL_SUMMON_REQUIEM, &c->Object);
    }

    if (g_isCharacterBuff((&c->Object), eBuff_SwellOfMagicPower))
    {
        if (!g_isCharacterBuff((&c->Object), eBuff_Cloaking))
        {
            if (!SearchEffect(MODEL_SWELL_OF_MAGICPOWER_BUFF_EFF, o, 0))
            {
                vec3_t vLight;
                Vector(0.7f, 0.2f, 0.9f, vLight);
                CreateEffect(MODEL_SWELL_OF_MAGICPOWER_BUFF_EFF, o->Position, o->Angle, vLight, 0, o);
            }
        }
    }
    else
    {
        DeleteEffect(MODEL_SWELL_OF_MAGICPOWER_BUFF_EFF, o, 0);
    }
}

void RenderExtendedStateSparkle(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto& Light = scratch.light;
    if (c->ExtendState)
    {
        if ((o->CurrentAction < PLAYER_WALK_MALE || o->CurrentAction == PLAYER_DARKLORD_STAND ||
             o->CurrentAction == PLAYER_STOP_RIDE_HORSE ||
             o->CurrentAction == PLAYER_STOP_TWO_HAND_SWORD_TWO) &&
            c->ExtendStateTime >= 100)
        {
            Vector(0.2f, 0.7f, 0.9f, Light);
            CreateEffect(BITMAP_LIGHT, o->Position, o->Angle, Light, 3, o);

            c->ExtendStateTime = 0;
        }
        // Reference-frame timer (threshold 100 = 4.0s at 25fps); accumulate
        // the frame factor so the idle sparkle cadence is fps-independent.
        c->ExtendStateTime += FPS_ANIMATION_FACTOR;
    }
}

void RenderFullSetBoneGlows(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    if (!g_isCharacterBuff(o, eBuff_Cloaking))
    {
        for (int i = 0; i < 2; i++)
        {
            if (c->Weapon[i].Type == -1 || c->Weapon[i].LinkBone < 7 ||
                c->Weapon[i].LinkBone >= b->NumBones)
                continue;
            b->TransformPosition(o->BoneTransform[c->Weapon[i].LinkBone], p, Position, true);
            CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);
            b->TransformPosition(o->BoneTransform[c->Weapon[i].LinkBone - 6], p, Position, true);
            CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);
            b->TransformPosition(o->BoneTransform[c->Weapon[i].LinkBone - 7], p, Position, true);
            CreateSprite(BITMAP_LIGHT, Position, 1.3f, Light, o);
        }
    }
}

void RenderFullSetBootAura(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    const auto boots = c->BodyPart[BODYPART_BOOTS].Type;
    if (EquipmentLevelSet <= 9 ||
        !((boots >= MODEL_DRAGON_KNIGHT_BOOTS && boots <= MODEL_SUNLIGHT_BOOTS) || boots == MODEL_AURA_BOOTS))
        return;

    VectorCopy(o->Light, Light);
    switch (boots)
    {
        case MODEL_DRAGON_KNIGHT_BOOTS: Vector(0.65f, 0.3f, 0.1f, o->Light); break;
        case MODEL_VENOM_MIST_BOOTS: Vector(0.1f, 0.1f, 0.9f, o->Light); break;
        case MODEL_SYLPHID_RAY_BOOTS: Vector(0.0f, 0.32f, 0.24f, o->Light); break;
        case MODEL_VOLCANO_BOOTS: Vector(0.5f, 0.24f, 0.8f, o->Light); break;
        case MODEL_SUNLIGHT_BOOTS: Vector(0.6f, 0.4f, 0.0f, o->Light); break;
        case MODEL_AURA_BOOTS: Vector(0.6f, 0.3f, 0.4f, o->Light); break;
    }
    if (EquipmentLevelSet <= 15)
    {
        const int cadence = EquipmentLevelSet < 13 ? 14 - EquipmentLevelSet : 1;
        if (rand_fps_check(cadence))
        {
            const float offset = EquipmentLevelSet < 13 ? 18.f : 20.f;
            for (float y : {-offset, 0.f, offset})
            {
                Vector(0.f, y, y == 0.f ? 70.f : 50.f, p);
                b->TransformPosition(o->BoneTransform[0], p, Position, true);
                CreateParticle(BITMAP_WATERFALL_2, Position, o->Angle, o->Light, 3);
            }
        }
    }
    VectorCopy(Light, o->Light);
}

void RenderFullSetFlares(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto& Light = scratch.light;
    constexpr int kEquipmentSparkleReferenceFrames = 20;
    if (!rand_fps_check(kEquipmentSparkleReferenceFrames))
        return;
    VectorCopy(o->Light, Light);
    Vector(1.f, 1.f, 1.f, o->Light);

    if (EquipmentLevelSet == 10)
    {
        CreateParticle(BITMAP_FLARE, o->Position, o->Angle, o->Light, 0, 0.19f, o);
    }
    else if (EquipmentLevelSet == 11)
    {
        if (rand_fps_check(8))
        {
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 0, o);
        }
        else
        {
            CreateParticle(BITMAP_FLARE, o->Position, o->Angle, o->Light, 0, 0.19f, o);
        }
    }
    else if (EquipmentLevelSet == 12)
    {
        if (rand_fps_check(6))
        {
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 0);
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 1);
        }
        else if (rand_fps_check(3))
        {
            CreateParticle(BITMAP_FLARE, o->Position, o->Angle, o->Light, 0, 0.19f, o);
        }
    }
    else if (EquipmentLevelSet >= 13 && EquipmentLevelSet <= 15)
    {
        if (rand_fps_check(6))
        {
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 0);
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 18, o, 20, -1, 1);
        }

        if (rand_fps_check(4))
        {
            CreateParticle(BITMAP_FLARE, o->Position, o->Angle, o->Light, 0, 0.19f, o);
            CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 7, o, 20, 40, 1);
        }
    }
    VectorCopy(Light, o->Light);
}

void RenderFullSetEyeGlow(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    if (EquipmentLevelSet == 15 && g_pOption->GetRenderLevel() >= 4 && rand_fps_check(1))
    {
        //left
        vec3_t vColor;
        Vector(13.0f, 10.0f, 3.0f, p);
        b->TransformPosition(o->BoneTransform[20], p, Position, true);
        VectorCopy(Position, o->EyeLeft);

        Vector(0.09f, 0.09f, 0.8f, vColor);
        CreateJoint(BITMAP_JOINT_ENERGY, Position, o->Position, o->Angle, 55, o, 6.0f, -1, 0, 0, -1,
                    vColor);
        auto fRad = (float)sinf((WorldTime) * 0.002f);
        Vector(0.2f, 0.4f, 0.8f, vColor);
        CreateSprite(BITMAP_SHINY + 6, Position, 0.5f * fRad, vColor, o);

        Vector(0.1f, 0.15f, 1.0f, vColor);
        CreateSprite(BITMAP_PIN_LIGHT, Position, 1.3f * fRad + 0.5f, vColor, o, 100.0f);

        // right
        Vector(13.0f, 10.0f, -3.0f, p);
        b->TransformPosition(o->BoneTransform[20], p, Position, true);
        VectorCopy(Position, o->EyeRight);

        Vector(0.09f, 0.09f, 0.8f, vColor);
        CreateJoint(BITMAP_JOINT_ENERGY, Position, o->Position, o->Angle, 56, o, 6.0f, -1, 0, 0, -1,
                    vColor);

        Vector(0.2f, 0.4f, 0.8f, vColor);
        CreateSprite(BITMAP_SHINY + 6, Position, 0.5f * fRad, vColor, o);

        Vector(0.1f, 0.15f, 1.0f, vColor);
        CreateSprite(BITMAP_PIN_LIGHT, Position, 1.3f * fRad + 0.5f, vColor, o, 80.0f);
    }
}

void RenderPlayerModelAuras(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    const bool fullset = scratch.fullset;
    Vector(0.f, 0.f, 0.f, p);

    if (c->Class == CLASS_SOULMASTER)
    {
        if (!g_isCharacterBuff(o, eBuff_Cloaking))
        {
            Vector(-4.f, 11.f, 0.f, p);
            Vector(1.f, 1.f, 1.f, Light);
            b->TransformPosition(o->BoneTransform[19], p, Position, true);
            //CreateSprite(BITMAP_SPARK+1,Position,0.6f,Light,NULL); //Effect Point Armor SM

            float scale = sinf(WorldTime * 0.001f) * 0.4f;
            //CreateSprite(BITMAP_SHINY+1,Position,scale,Light,NULL); //Effect Point Armor SM
        }
    }
    if (o->CurrentAction == PLAYER_SKILL_FLASH || o->CurrentAction == PLAYER_ATTACK_RIDE_ATTACK_FLASH ||
        o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_FLASH)
    {
        // A non-party Flash caster skips the remaining player-model auras in this frame.
        if (!RenderFlashCastAura(scratch))
            return;
    }
    else if (o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB ||
             o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_UNI ||
             o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_DINO ||
             o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_FENRIR)
    {
        RenderLightningOrbCastAura(scratch);
    }
    else if (o->CurrentAction >= PLAYER_SKILL_SLEEP && o->CurrentAction <= PLAYER_SKILL_SLEEP_FENRIR)
    {
        RenderSummonerCastAura(scratch);
    }
    else if (o->CurrentAction == PLAYER_SKILL_CHAIN_LIGHTNING)
    {
        RenderChainLightningCastAura(scratch);
    }

    RenderCombatPowerBuffs(scratch);
    RenderSealAndStaffBuffs(scratch);
    RenderSummonerControlDebuffs(scratch);
    RenderSummonedDamageAndMagicBuff(scratch);
    if (gMapManager.InChaosCastle())
        return;

    RenderExtendedStateSparkle(scratch);
    if (!fullset || g_pOption->GetRenderLevel() < 2)
        return;

    PartObjectColor(c->BodyPart[5].Type, o->Alpha, 0.5f, Light);
    RenderFullSetBoneGlows(scratch);
    RenderFullSetBootAura(scratch);
    if (EquipmentLevelSet > 9)
    {
        RenderFullSetFlares(scratch);
        RenderFullSetEyeGlow(scratch);
    }
}

void RenderDevilSquareNpcGlow(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Luminosity = (float)sinf((WorldTime) * 0.002f) * 0.35f + 0.65f;

    float Scale = 0.3f;
    Vector(Luminosity, Luminosity, Luminosity, Light);

    Vector(3.5f, -12.f, 10.f, p);
    b->TransformPosition(o->BoneTransform[20], p, Position, 1);
    CreateSprite(BITMAP_LIGHTNING + 1, Position, Scale, Light, o, (WorldTime / 50.0f));
    CreateSprite(BITMAP_LIGHTNING + 1, Position, Scale, Light, o, ((-WorldTime) / 50.0f));

    if (rand_fps_check(30))
    {
        p[0] = Position[0] + rand() % 100 - 50;
        p[1] = Position[1] + rand() % 100 - 50;
        p[2] = Position[2] + rand() % 100 - 50;

        CreateJoint(BITMAP_JOINT_ENERGY, p, Position, o->Angle, 6, NULL, 20.f);
    }
}

void RenderCastleGateNpcGlow(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Light = scratch.light;
    vec3_t vPos, vRelative;
    float  fLumi, fScale;

    fLumi = (sinf(WorldTime * 0.002f) + 2.0f) * 0.5f;
    Vector(fLumi * 1.0f, fLumi * 0.5f, fLumi * 0.3f, Light);
    fScale = fLumi / 2.0f;

    Vector(4.0f, 3.0f, -4.0f, vRelative);
    b->TransformPosition(o->BoneTransform[2], vRelative, vPos, true);

    CreateSprite(BITMAP_LIGHT, vPos, fScale, Light, o);
    CreateSprite(BITMAP_KANTURU_2ND_EFFECT1, vPos, fScale, Light, o);

    Vector(5.0f, 3.0f, 2.0f, vRelative);
    b->TransformPosition(o->BoneTransform[4], vRelative, vPos, true);

    CreateSprite(BITMAP_LIGHT, vPos, fScale, Light, o);
    CreateSprite(BITMAP_KANTURU_2ND_EFFECT1, vPos, fScale, Light, o);

    if (rand_fps_check(4))
    {
        Vector(-20.0f, 10.0f, 0.0f, vRelative);
        b->TransformPosition(o->BoneTransform[3], vRelative, vPos, true);

        vec3_t Angle;
        VectorCopy(o->Angle, Angle);
        Angle[0] += 120.0f;
        Angle[2] -= 60.0f;

        Vector(1.0f, 1.0f, 1.0f, Light);

        CreateParticle(BITMAP_FLAME, vPos, Angle, Light, 10, o->Scale / 2);
    }
}

void RenderShadowModelGlow(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& p = scratch.relative;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    auto& Luminosity = scratch.luminosity;
    Vector(0.f, 0.f, 0.f, p);
    Luminosity = 1.f;
    if (c->Level == 0)
    {
        Vector(Luminosity * 1.f, Luminosity * 1.f, Luminosity * 1.f, Light);
    }
    else
    {
        Vector(Luminosity * 1.f, Luminosity * 0.4f, Luminosity * 0.f, Light);
        Vector(Luminosity * 0.2f, Luminosity * 0.7f, Luminosity * 0.1f, Light);
    }

    for (int i = 0; i < b->NumBones; i++)
    {
        if (b->Bones[i].Dummy || (i >= 15 && i <= 20) || (i >= 27 && i <= 32))
            continue;

        b->TransformPosition(o->BoneTransform[i], p, Position, true);
        if (c->Level == 0)
            CreateSprite(BITMAP_SHINY + 1, Position, 2.5f, Light, o, 0.f, 1);
        else
            CreateSprite(BITMAP_MAGIC + 1, Position, 0.8f, Light, o, 0.f);
        if (rand_fps_check(4) && o->CurrentAction >= MONSTER01_ATTACK1 &&
            o->CurrentAction <= MONSTER01_ATTACK2)
        {
            CreateParticle(BITMAP_ENERGY, Position, o->Angle, Light);
        }
    }
}

void RenderSeedMasterFlare(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    float fLumi, fScale;
    fScale = 2.0f;
    b->TransformByObjectBone(Position, o, 39);

    fLumi = (sinf(WorldTime * 0.001f) + 1.0f) * 0.3f + 0.4f;
    Vector(fLumi * 0.5f, fLumi * 0.5f, fLumi * 0.5f, Light);
    CreateSprite(BITMAP_FLARE, Position, fScale, Light, o);
}

void RenderSeedInvestigatorFlare(AvatarRenderScratch& scratch)
{
    auto* o = scratch.object;
    auto* b = scratch.model;
    auto& Position = scratch.position;
    auto& Light = scratch.light;
    float fLumi, fScale;
    fScale = 1.0f;
    for (int i = 69; i <= 70; ++i)
    {
        b->TransformByObjectBone(Position, o, i);

        fLumi = (sinf(WorldTime * 0.001f) + 1.0f) * 0.3f + 0.4f;
        Vector(fLumi * 0.5f, fLumi * 0.5f, fLumi * 0.5f, Light);
        CreateSprite(BITMAP_FLARE_BLUE, Position, fScale, Light, o);
    }
}

void TryRenderMapMonsterAura(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    auto* b = scratch.model;
    if (RenderHellasMonsterVisual(c, o, b))
        return;
    if (battleCastle::RenderBattleCastleMonsterVisual(c, o, b))
        return;
    if (M31HuntingGround::RenderHuntingGroundMonsterVisual(c, o, b))
        return;
    if (M34CryingWolf2nd::RenderCryingWolf2ndMonsterVisual(c, o, b))
        return;
    if (M34CryWolf1st::RenderCryWolf1stMonsterVisual(c, o, b))
        return;
    if (M33Aida::RenderAidaMonsterVisual(c, o, b))
        return;
    if (M37Kanturu1st::RenderKanturu1stMonsterVisual(c, o, b))
        return;
    if (M38Kanturu2nd::Render_Kanturu2nd_MonsterVisual(c, o, b))
        return;
    if (M39Kanturu3rd::RenderKanturu3rdMonsterVisual(c, o, b))
        return;
    if (SEASON3A::CGM3rdChangeUp::Instance().RenderBalgasBarrackMonsterVisual(c, o, b))
        return;
    if (g_CursedTemple->RenderMonsterVisual(c, o, b))
        return;
    if (SEASON3B::GMNewTown::RenderMonsterVisual(c, o, b))
        return;
    if (SEASON3C::GMSwampOfQuiet::RenderMonsterVisual(c, o, b))
        return;
    if (TheMapProcess().RenderMonsterVisual(c, o, b) == true)
        return;
}

void RenderCharacterModelBuffs(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    switch (o->Type)
    {
        case MODEL_PLAYER:
            RenderPlayerModelAuras(scratch);
            break;
        case MODEL_BULL_FIGHTER:
        case MODEL_DEATH_COW:
            if ((o->Type == MODEL_BULL_FIGHTER && c->Level == 1) || (o->Type == MODEL_DEATH_COW))
                RenderEye(o, 22, 23);
            break;
        case MODEL_CRUST:
            RenderEye(o, 26, 27, 2.0f);
            break;
        case MODEL_HYDRA:
            RenderLight(o, BITMAP_LIGHTNING + 1, 1.f, 63, 0.f, 0.f, 20.f);
            RenderLight(o, BITMAP_SHINY + 2, 4.f, 63, 0.f, 0.f, 20.f);
            break;
        case MODEL_VEPAR:
            RenderLight(o, BITMAP_LIGHTNING + 1, 0.5f, 30, 0.f, 0.f, -5.f);
            RenderLight(o, BITMAP_LIGHTNING + 1, 0.5f, 39, 0.f, 0.f, -5.f);
            RenderLight(o, BITMAP_SPARK, 4.f, 30, 0.f, 0.f, -5.f);
            RenderLight(o, BITMAP_SPARK, 4.f, 39, 0.f, 0.f, -5.f);
            RenderLight(o, BITMAP_SHINY + 2, 2.f, 30, 0.f, 0.f, -5.f);
            RenderLight(o, BITMAP_SHINY + 2, 2.f, 39, 0.f, 0.f, -5.f);
            break;
        case MODEL_LIZARD:
            RenderEye(o, 42, 43);
            RenderLight(o, BITMAP_SPARK, 2.f, 26, 0.f, 0.f, 0.f);
            RenderLight(o, BITMAP_SPARK, 2.f, 31, 0.f, 0.f, 0.f);
            RenderLight(o, BITMAP_SPARK, 2.f, 36, 0.f, 0.f, 0.f);
            RenderLight(o, BITMAP_SPARK, 2.f, 41, 0.f, 0.f, 0.f);
            RenderLight(o, BITMAP_SHINY + 2, 1.f, 26, 0.f, 0.f, 0.f);
            RenderLight(o, BITMAP_SHINY + 2, 1.f, 31, 0.f, 0.f, 0.f);
            RenderLight(o, BITMAP_SHINY + 2, 1.f, 36, 0.f, 0.f, 0.f);
            RenderLight(o, BITMAP_SHINY + 2, 1.f, 41, 0.f, 0.f, 0.f);
            break;
        case MODEL_BAHAMUT:
            RenderLight(o, BITMAP_SPARK, 4.f, 9, 0.f, 0.f, 5.f);
            RenderLight(o, BITMAP_SHINY + 2, 3.f, 9, 0.f, 0.f, 5.f);
            break;
        case MODEL_MIX_NPC:
            RenderLight(o, BITMAP_LIGHT, 1.5f, 32, 0.f, 0.f, 0.f);
            break;
        case MODEL_NPC_SEVINA:
            RenderLight(o, BITMAP_LIGHT, 2.5f, 6, 0.f, 0.f, 0.f);
            break;
        case MODEL_NPC_DEVILSQUARE:
            RenderDevilSquareNpcGlow(scratch);
            break;
        case MODEL_NPC_CASTEL_GATE:
            RenderCastleGateNpcGlow(scratch);
            break;
        case MODEL_SHADOW:
            RenderShadowModelGlow(scratch);
            break;
        case MODEL_SEED_MASTER:
            RenderSeedMasterFlare(scratch);
            break;
        case MODEL_SEED_INVESTIGATOR:
            RenderSeedInvestigatorFlare(scratch);
            break;
        default:
            TryRenderMapMonsterAura(scratch);
            break;
    }
}

void FinalizeVisibleCharacter(AvatarRenderScratch& scratch)
{
    auto* c = scratch.character;
    auto* o = scratch.object;
    if (SceneFlag == MAIN_SCENE)
    {
        if (o->Kind == KIND_PLAYER && gMapManager.InBloodCastle() == false && gMapManager.InChaosCastle() == false &&
            gMapManager.InBattleCastle() == false)
        {
            RenderProtectGuildMark(c);
        }
    }

    giPetManager::RenderPet(c);

    if (gCharacterManager.GetBaseClass(c->Class) == CLASS_SUMMONER)
    {
        PART_t* w = &c->Weapon[1];
        g_SummonSystem.MoveEquipEffect(c, w->Type, w->Level, w->ExcellentFlags);
    }
}

}

void RenderCharacter(CHARACTER* c, OBJECT* o, int Select)
{
    if (g_isCharacterBuff(o, eBuff_CrywolfNPCHide))
    {
        return;
    }

    BMD* b = &Models[o->Type];
    if (Models[o->Type].NumActions == 0)
        return;

    bool Translate = true;

    vec3_t p, Position, Light;

    Vector(0.f, 0.f, 0.f, p);
    Vector(1.f, 1.f, 1.f, Light);

    AvatarRenderScratch scratch{c, o, b, Select, Translate, p, Position, Light, {}};
    if (!PrepareCharacterRenderBase(scratch))
        return;

    RenderCharacterMonsterOrFestivalEffects(scratch);
    ChooseCharacterCapeColor(scratch);
    SetCharacterLighting(scratch);
    RenderCharacterSpecialModelShading(scratch);
    RenderHeroEquipmentBuffs(scratch);
    RenderAvatarBodyAndCostume(scratch);
    RenderCharacterCapeAndClassMark(scratch);
    RenderCharacterNameAndSiegeMarks(scratch);
    RenderCharacterBackAndHandEquipment(scratch);
    RenderCharacterModelBuffs(scratch);
    FinalizeVisibleCharacter(scratch);
}

namespace
{
enum class SiegeCharacterTeam
{
    Unassigned,
    AttackOne,
    AttackTwo,
    AttackThree,
    Defense
};

SiegeCharacterTeam GetSiegeCharacterTeam(int mark)
{
    switch (mark)
    {
        case PARTS_ATTACK_KING_TEAM_MARK:
        case PARTS_ATTACK_TEAM_MARK:
            return SiegeCharacterTeam::AttackOne;
        case PARTS_ATTACK_KING_TEAM_MARK2:
        case PARTS_ATTACK_TEAM_MARK2:
            return SiegeCharacterTeam::AttackTwo;
        case PARTS_ATTACK_KING_TEAM_MARK3:
        case PARTS_ATTACK_TEAM_MARK3:
            return SiegeCharacterTeam::AttackThree;
        case PARTS_DEFENSE_KING_TEAM_MARK:
        case PARTS_DEFENSE_TEAM_MARK:
            return SiegeCharacterTeam::Defense;
    }
    return SiegeCharacterTeam::Unassigned;
}

bool HideCloakedSiegeOpponent(CHARACTER* character)
{
    if (character == Hero || !battleCastle::IsBattleCastleStart() ||
        !g_isCharacterBuff(&character->Object, eBuff_Cloaking))
        return false;

    const auto heroTeam = GetSiegeCharacterTeam(Hero->EtcPart);
    if (heroTeam == SiegeCharacterTeam::Unassigned || heroTeam == GetSiegeCharacterTeam(character->EtcPart))
        return false;

    if (Hero->TargetCharacter == character->Key)
        Hero->TargetCharacter = -1;
    return true;
}

void RenderVisibleRosterCharacter(CHARACTER* character, int index)
{
    auto* object = &character->Object;
    auto& prepared = characterPreparedPoses[index];
    if (!object->EnableBoneMatrix && object->BoneTransform && object->Type >= 0 && object->Type < MAX_MODELS)
    {
        // 2D visibility can include characters outside the eager 3D pose budget.
        CharacterPoseJob job{object, &prepared};
        EvaluateCharacterPose(&job, 0);
    }

    Render::Skeletal::Pose::UsePreparedPose reuse(prepared);
    if (index != SelectedCharacter && index != SelectedNpc)
        RenderCharacter(character, object);
    else
        RenderCharacter(character, object, true);

    if (object->Type == MODEL_PLAYER)
        battleCastle::CreateBattleCastleCharacter_Visual(character, object);

#ifdef _EDITOR
    if (s_bShowCharacterPickBoxes)
        RenderCharacterPickBoxDebug(object);
#endif
}
}

namespace
{
constexpr int kInvisibleHeroControlFlag = 0x04;

void DrawRosterSlot(CHARACTER* character, int slot)
{
    auto& object = character->Object;
    if (HideCloakedSiegeOpponent(character))
        return;
    if (character == Hero && (Hero->CtlCode & kInvisibleHeroControlFlag) && SceneFlag == MAIN_SCENE)
    {
        object.OBB.StartPos[0] = 1000.f;
        object.OBB.XAxis[0] = object.OBB.YAxis[1] = object.OBB.ZAxis[2] = 1.f;
        return;
    }
    if (object.Live && object.Visible)
        RenderVisibleRosterCharacter(character, slot);
}

bool NeedsVacantSlotSideEffects()
{
    // The legacy siege pass may clear Hero's cloaked target even on a vacated slot.
    // Likewise a hidden GM's pick box is written before the Live check.
    return battleCastle::IsBattleCastleStart() ||
           (Hero && !Hero->Object.Live && (Hero->CtlCode & kInvisibleHeroControlFlag) && SceneFlag == MAIN_SCENE);
}
}

void RenderCharactersClient()
{
#ifdef _EDITOR
    s_bShowCharacterPickBoxes = DevEditor_ShouldShowCharacterPickBoxes();
#endif
    WaitCharactersAnimation();
    if (NeedsVacantSlotSideEffects())
    {
        for (int slot = 0; slot < MAX_CHARACTERS_CLIENT; ++slot)
            DrawRosterSlot(&CharactersClient[slot], slot);
    }
    else
    {
        VisitLiveCharacters([](CHARACTER& character, FrameEntry& entry) { DrawRosterSlot(&character, entry.slot); });
    }
    // Render-only exhibition scenes may not call MoveCharactersClient before the next render.
    frameRoster.Invalidate();
    if (gMapManager.InBattleCastle() || gMapManager.WorldActive == WD_31HUNTING_GROUND)
        battleCastle::InitEtcSetting();
}

void RenderProtectGuildMark(CHARACTER* c)
{
    if (c->GuildType == GT_ANGEL)
    {
        if (c->ProtectGuildMarkWorldTime == 0 || WorldTime - c->ProtectGuildMarkWorldTime > 5000.0f)
        {
            OBJECT* o = &c->Object;
            CreateEffect(MODEL_PROTECTGUILD, o->Position, o->Angle, o->Light, 0, o);
            c->ProtectGuildMarkWorldTime = WorldTime;
        }
    }
}

void ClearCharacters(int Key)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;
        if (o->Live && c->Key != Key)
        {
            o->Live = false;

            BoneManager::UnregisterBone(c);

            for (int j = 0; j < MAX_MOUNTS; j++)
            {
                OBJECT* b = &Mounts[j];
                if (b->Live && b->Owner == o)
                    b->Live = false;
            }
        }

        DeletePet(c);
        DeleteCloth(c, o);
        DeleteParts(c);
    }
}

void DeleteCharacter(int Key)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;
        if (o->Live && c->Key == Key)
        {
            o->Live = false;

            BoneManager::UnregisterBone(c);

            for (int j = 0; j < MAX_MOUNTS; j++)
            {
                OBJECT* b = &Mounts[j];
                if (b->Live && b->Owner == o)
                    b->Live = false;
            }
            DeletePet(c);
            DeleteCloth(c, o);
            DeleteParts(c);
            return;
        }
    }
}

void DeleteCharacter(CHARACTER* c, OBJECT* o)
{
    o->Live = false;

    BoneManager::UnregisterBone(c);

    for (int j = 0; j < MAX_MOUNTS; j++)
    {
        OBJECT* b = &Mounts[j];
        if (b->Live && b->Owner == o)
            b->Live = false;
    }

    DeletePet(c);
    DeleteCloth(c, o);
    DeleteParts(c);
}

int FindCharacterIndex(int Key)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        if (c->Object.Live && c->Key == Key)
        {
            return i;
        }
    }
    return MAX_CHARACTERS_CLIENT;
}

int FindCharacterIndexByMonsterIndex(int Type)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        if (c->Object.Live && c->MonsterIndex == Type)
        {
            return i;
        }
    }
    return MAX_CHARACTERS_CLIENT;
}

int HangerBloodCastleQuestItem(int Key)
{
    int index = MAX_CHARACTERS_CLIENT;
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        if (c->Object.Live && c->Key == Key)
        {
            index = i;
        }
        c->EtcPart = 0;
    }
    return index;
}

void SetAllAction(int Action)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        if (c->Object.Live && c->Object.Type == MODEL_PLAYER)
        {
            Vector(0.f, 0.f, 180.f, c->Object.Angle);
            SetAction(&c->Object, Action);
        }
    }
}

void ReleaseCharacters(void)
{
    frameRoster.Invalidate();
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;
        if (o->BoneTransform != NULL)
        {
            delete[] o->BoneTransform;
            o->BoneTransform = NULL;
        }
        DeletePet(c);
        DeleteCloth(c, o);
        DeleteParts(c);
    }
    OBJECT* o = &CharacterView.Object;
    if (o->BoneTransform != NULL)
    {
        delete[] o->BoneTransform;
        o->BoneTransform = NULL;
    }
    DeletePet(&CharacterView);
    DeleteCloth(&CharacterView, o);
    DeleteParts(&CharacterView);

    BoneManager::UnregisterAll();
}

namespace
{
void ResetSpawnCharacter(CHARACTER* c, int Type, unsigned char PositionX, unsigned char PositionY)
{
    OBJECT* o    = &c->Object;
    c->PositionX = PositionX;
    c->PositionY = PositionY;
    c->TargetX   = PositionX;
    c->TargetY   = PositionY;
    if (c != Hero)
    {
        c->byExtensionSkill = 0;
    }
    c->m_pParts = NULL;

    giPetManager::DeletePet(c);

    int Index = TERRAIN_INDEX_REPEAT((c->PositionX), (c->PositionY));
    if ((TerrainWall[Index] & TW_SAFEZONE) == TW_SAFEZONE)
        c->SafeZone = true;
    else
        c->SafeZone = false;

    c->Path.PathNum                 = 0;
    c->Path.CurrentPath             = 0;
    c->Movement                     = false;
    o->Live                         = true;
    o->Visible                      = false;
    o->AlphaEnable                  = true;
    o->LightEnable                  = true;
    o->ContrastEnable               = false;
    o->EnableBoneMatrix             = true;
    o->EnableShadow                 = false;
    c->Dead                         = 0;
    c->Blood                        = false;
    c->GuildTeam                    = 0;
    c->Run                          = 0;
    c->GuildMarkIndex               = -1;
    c->PK                           = PVP_NEUTRAL;
    o->Type                         = Type;
    o->Scale                        = 0.9f;
    o->Timer                        = 0.f;
    o->Alpha                        = 1.f;
    o->AlphaTarget                  = 1.f;
    o->Velocity                     = 0.f;
    o->ShadowScale                  = 0.f;
    o->m_byHurtByDeathstab          = 0;
    o->AI                           = 0;
    o->m_byBuildTime                = 10;
    c->m_iDeleteTime                = -128;
    o->m_bRenderShadow              = true;
    o->m_fEdgeScale                 = 1.2f;
    c->m_bIsSelected                = true;
    c->ExtendState                  = 0;
    c->ExtendStateTime              = 0;
    c->m_byGensInfluence            = 0;
    c->GuildStatus                  = -1;
    c->GuildType                    = 0;
    c->ProtectGuildMarkWorldTime    = 0.0f;
    c->GuildRelationShip            = 0;
    c->GuildSkill                   = AT_SKILL_STUN;
    c->BackupCurrentSkill           = 255;
    c->GuildMasterKillCount         = 0;
    c->m_byDieType                  = 0;
    o->m_bActionStart               = false;
    o->m_bySkillCount               = 0;
    c->NotRotateOnMagicHit          = false;
    c->CtlCode                      = 0;
    c->m_CursedTempleCurSkill       = AT_SKILL_CURSED_TEMPLE_PRODECTION;
    c->m_CursedTempleCurSkillPacket = false;
    c->HealthStatus                 = -1;
    c->ShieldStatus                 = -1;
}

void ResetSpawnAnimation(CHARACTER* c, OBJECT* o, int Type)
{
    if (Type < MODEL_FACE || Type > MODEL_FACE + 6)
    {
        c->Class = CLASS_WIZARD;
    }

    if (Type == MODEL_PLAYER)
    {
        o->PriorAction   = 1;
        o->CurrentAction = 1;
    }
    else
    {
        o->PriorAction   = 0;
        o->CurrentAction = 0;
    }
    o->AnimationFrame      = 0.002f;
    o->PriorAnimationFrame = 0;
    c->JumpTime            = 0;
    o->HiddenMesh          = -1;
    c->MoveSpeed           = 10;

    g_CharacterClearBuff(o);

    o->Teleport             = TELEPORT_NONE;
    o->Kind                 = KIND_PLAYER;
    c->Change               = false;
    o->SubType              = 0;
    c->MonsterIndex         = MONSTER_UNDEFINED;
    o->BlendMeshTexCoordU   = 0.f;
    o->BlendMeshTexCoordV   = 0.f;
    c->Skill                = 0;
    c->AttackTime           = 0;
    c->LastAttackEffectTime = -1;
    c->TargetCharacter      = -1;
    c->AttackFlag           = ATTACK_FAIL;
    c->Weapon[0].Type       = -1;
    c->Weapon[0].Level      = 0;
    c->Weapon[1].Type       = -1;
    c->Weapon[1].Level      = 0;
    c->Wing.Type            = -1;
    c->Helper.Type          = -1;
}

void InitializeCharacterSpawnTransform(CHARACTER* c, OBJECT* o, float Rotation)
{
    o->Position[0] = (float)((c->PositionX) * TERRAIN_SCALE) + 0.5f * TERRAIN_SCALE;
    o->Position[1] = (float)((c->PositionY) * TERRAIN_SCALE) + 0.5f * TERRAIN_SCALE;

    o->InitialSceneTime = WorldTime;

    if (gMapManager.WorldActive == -1 || c->Helper.Type != MODEL_HORN_OF_DINORANT || c->SafeZone)
    {
        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
    }
    else
    {
        if (gMapManager.WorldActive == WD_8TARKAN || gMapManager.WorldActive == WD_10HEAVEN)
            o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 90.f;
        else
            o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 30.f;
    }

    Vector(0.f, 0.f, Rotation, o->Angle);
    Vector(0.f, 0.f, 0.f, c->Light);
    Vector(0.f, 0.f, 0.f, o->Light);
}

void ResetSpawnAttachments(CHARACTER* c, OBJECT* o)
{
    if (o->BoneTransform != NULL)
    {
        delete[] o->BoneTransform;
        o->BoneTransform = NULL;
    }
    o->BoneTransform = new vec34_t[MAX_BONES];

    for (int i = 0; i < 2; i++)
    {
        c->Weapon[i].Type           = -1;
        c->Weapon[i].Level          = 0;
        c->Weapon[i].ExcellentFlags = 0;
    }

    for (int i = 0; i < MAX_BODYPART; i++)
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

    for (int i = 0; i < 32; ++i)
        c->OwnerID[i] = 0;
}


struct CharacterBounds
{
    int modelType;
    std::array<float, 3> minimumWorld;
    std::array<float, 3> maximumWorld;
};

constexpr CharacterBounds kDefaultCharacterBounds = {-1, {-60.f, -60.f, 0.f}, {50.f, 50.f, 150.f}};
constexpr CharacterBounds kCharacterBounds[] = {
    {MODEL_PLAYER, {-60.f, -60.f, 0.f}, {40.f, 40.f, 120.f}},
    {MODEL_CHAOS_CASTLE_KNIGHT, {-60.f, -60.f, 0.f}, {40.f, 40.f, 120.f}},
    {MODEL_CHAOS_CASTLE_ELF, {-60.f, -60.f, 0.f}, {40.f, 40.f, 120.f}},
    {MODEL_CHAOS_CASTLE_WIZARD, {-60.f, -60.f, 0.f}, {40.f, 40.f, 120.f}},
    {MODEL_BUDGE_DRAGON, {-60.f, -60.f, 0.f}, {50.f, 50.f, 80.f}},
    {MODEL_LARVA, {-60.f, -60.f, 0.f}, {50.f, 50.f, 80.f}},
    {MODEL_SPIDER, {-60.f, -60.f, 0.f}, {50.f, 50.f, 80.f}},
    {MODEL_CHAIN_SCORPION, {-60.f, -60.f, 0.f}, {50.f, 50.f, 80.f}},
    {MODEL_GOBLIN, {-60.f, -60.f, 0.f}, {50.f, 50.f, 80.f}},
    {MODEL_WORM, {-60.f, -60.f, 0.f}, {50.f, 50.f, 80.f}},
    {MODEL_GORGON, {-60.f, -60.f, 0.f}, {70.f, 70.f, 250.f}},
    {MODEL_DRAGON_, {-60.f, -60.f, 0.f}, {70.f, 70.f, 250.f}},
    {MODEL_TITAN, {-60.f, -60.f, 0.f}, {70.f, 70.f, 250.f}},
    {MODEL_TANTALLOS, {-60.f, -60.f, 0.f}, {70.f, 70.f, 250.f}},
    {MODEL_BEAM_KNIGHT, {-60.f, -60.f, 0.f}, {70.f, 70.f, 250.f}},
    {MODEL_HYDRA, {-60.f, -60.f, 0.f}, {100.f, 100.f, 150.f}},
    {MODEL_CASTLE_GATE, {-120.f, -120.f, 0.f}, {100.f, 100.f, 300.f}},
    {MODEL_STATUE_OF_SAINT, {-90.f, -50.f, 0.f}, {90.f, 50.f, 200.f}},
    {MODEL_SELUPAN, {-150.f, -150.f, 0.f}, {150.f, 150.f, 400.f}},
    {MODEL_SPIDER_EGGS_1, {-100.f, -100.f, 0.f}, {100.f, 100.f, 200.f}},
    {MODEL_SPIDER_EGGS_2, {-100.f, -100.f, 0.f}, {100.f, 100.f, 200.f}},
    {MODEL_SPIDER_EGGS_3, {-100.f, -100.f, 0.f}, {100.f, 100.f, 200.f}},
    {MODEL_LITTLESANTA, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_LITTLESANTA + 1, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_LITTLESANTA + 2, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_LITTLESANTA + 3, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_LITTLESANTA + 4, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_LITTLESANTA + 5, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_LITTLESANTA + 6, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_LITTLESANTA + 7, {-160.f, -60.f, -20.f}, {10.f, 80.f, 50.f}},
    {MODEL_ZOMBIE_FIGHTER, {-100.f, -70.f, 0.f}, {100.f, 70.f, 150.f}},
    {MODEL_GLADIATOR, {-100.f, -100.f, 50.f}, {100.f, 100.f, 150.f}},
    {MODEL_SLAUGHTERER, {-100.f, -100.f, 0.f}, {100.f, 100.f, 180.f}},
    {MODEL_BLOOD_ASSASSIN, {-80.f, -80.f, 0.f}, {80.f, 80.f, 130.f}},
    {MODEL_CRUEL_BLOOD_ASSASSIN, {-80.f, -80.f, 0.f}, {80.f, 80.f, 130.f}},
    {MODEL_LAVA_GIANT, {-100.f, -80.f, 50.f}, {100.f, 70.f, 280.f}},
    {MODEL_BURNING_LAVA_GIANT, {-100.f, -80.f, 50.f}, {100.f, 70.f, 280.f}},
};

struct WeaponAttachmentBones
{
    int modelType;
    int rightBone;
    int leftBone;
};

constexpr WeaponAttachmentBones kWeaponAttachmentBones[] = {
    {MODEL_CHAOS_CASTLE_KNIGHT, 33, 42},
    {MODEL_CHAOS_CASTLE_ELF, 33, 42},
    {MODEL_CHAOS_CASTLE_WIZARD, 33, 42},
    {MODEL_RED_SKELETON_KNIGHT, 30, 39},
    {MODEL_DARK_SKULL_SOLDIER, 33, 20},
    {MODEL_STATUE_OF_SAINT, 1, 1},
    {MODEL_DARK_PHEONIX_SHIELD, 27, 18},
    {MODEL_CRUST, 36, 45},
    {MODEL_PHANTOM_KNIGHT, 30, 39},
    {MODEL_ORC_ARCHER, 39, 39},
    {MODEL_ORC, 27, 38},
    {MODEL_CURSED_KING, 32, 43},
    {MODEL_BEAM_KNIGHT, 55, 70},
    {MODEL_TANTALLOS, 43, -1},
    {MODEL_GOLDEN_WHEEL, 23, -1},
    {MODEL_LIZARD, 52, 65},
    {MODEL_VALKYRIE, 30, 39},
    {MODEL_VEPAR, 30, 39},
    {MODEL_DEVIL, 16, 25},
    {MODEL_DEATH_KNIGHT, 30, 39},
    {MODEL_BALROG, 17, 28},
    {MODEL_AGON, 39, 30},
    {MODEL_HUNTER, 25, 16},
    {MODEL_BEETLE_MONSTER, 24, 19},
    {MODEL_GOBLIN, 31, 22},
    {MODEL_ICE_QUEEN, 26, 35},
    {MODEL_HOMMERD, 30, 39},
    {MODEL_GORGON, 30, 39},
    {MODEL_DARK_KNIGHT, 26, 36},
    {MODEL_BULL_FIGHTER, 42, 33},
    {MODEL_DEATH_COW, 42, 33},
    {MODEL_CYCLOPS, 41, 32},
    {MODEL_LICH, 41, 32},
    {MODEL_GIANT, 41, 32},
    {MODEL_HOUND, 19, 14},
    {MODEL_HELL_SPIDER, 29, 38},
    {MODEL_SOLDIER, 20, 33},
};

template<typename Preset, std::size_t Count>
constexpr auto BuildCharacterModelPresetIndex(const Preset (&presets)[Count])
{
    std::array<std::uint8_t, MAX_MODELS> index{};
    static_assert(Count < 255);
    for (std::uint8_t i = 0; i < Count; ++i)
        index[presets[i].modelType] = i + 1;
    return index;
}

constexpr auto kBoundsPresetIndex = BuildCharacterModelPresetIndex(kCharacterBounds);
constexpr auto kWeaponBonePresetIndex = BuildCharacterModelPresetIndex(kWeaponAttachmentBones);

void ApplyCharacterBounds(OBJECT* object, int modelType)
{
    const int index = modelType >= 0 && modelType < MAX_MODELS ? kBoundsPresetIndex[modelType] : 0;
    const auto& bounds = (index != 0) ? kCharacterBounds[index - 1] : kDefaultCharacterBounds;
    for (int axis = 0; axis < 3; ++axis)
    {
        object->BoundingBoxMin[axis] = bounds.minimumWorld[axis];
        object->BoundingBoxMax[axis] = bounds.maximumWorld[axis];
    }
}

void ApplyCharacterWeaponBones(CHARACTER* character, int modelType)
{
    character->Object.BlendMesh = -1;
    character->Object.BlendMeshLight = 1.f;

    const int index = modelType >= 0 && modelType < MAX_MODELS ? kWeaponBonePresetIndex[modelType] : 0;
    if (index != 0)
    {
        const auto& bones = kWeaponAttachmentBones[index - 1];
        if (bones.rightBone != -1)
            character->Weapon[0].LinkBone = bones.rightBone;
        if (bones.leftBone != -1)
            character->Weapon[1].LinkBone = bones.leftBone;
        return;
    }

    if (SettingHellasMonsterLinkBone(character, modelType))
        return;
    if (battleCastle::SettingBattleCastleMonsterLinkBone(character, modelType))
        return;

    constexpr int kDefaultRightWeaponBone = 33;
    constexpr int kDefaultLeftWeaponBone = 42;
    character->Weapon[0].LinkBone = kDefaultRightWeaponBone;
    character->Weapon[1].LinkBone = kDefaultLeftWeaponBone;
}
}

void CreateCharacterPointer(CHARACTER* character, int modelType, unsigned char tileX, unsigned char tileY, float yawDeg)
{
    // A later slot can be spawned during movement (or between movement and rendering).
    // Scene/inventory previews own separate objects and must not invalidate the game pool.
    const auto before = std::less<const CHARACTER*>{};
    if (CharactersClient && !before(character, CharactersClient) &&
        before(character, CharactersClient + MAX_CHARACTERS_CLIENT))
    {
        frameRoster.Invalidate();
        // A reused slot must not present the previous occupant's prepared model on an intervening render.
        characterPreparedPoses[character - CharactersClient].model = nullptr;
    }
    auto* object = &character->Object;
    ResetSpawnCharacter(character, modelType, tileX, tileY);
    ResetSpawnAnimation(character, object, modelType);
    InitializeCharacterSpawnTransform(character, object, yawDeg);
    ApplyCharacterBounds(object, modelType);
    ResetSpawnAttachments(character, object);
    ApplyCharacterWeaponBones(character, modelType);
}

CHARACTER* CreateCharacter(int Key, int Type, unsigned char PositionX, unsigned char PositionY, float Rotation)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;
        if (o->Live && c->Key == Key)
        {
            CreateCharacterPointer(c, Type, PositionX, PositionY, Rotation);
            g_CharacterClearBuff(o);
            return c;
        }
    }

    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;
        if (!o->Live)
        {
            BoneManager::UnregisterBone(c);
            DeletePet(c);
            DeleteCloth(c, o);
            DeleteParts(c);
            CreateCharacterPointer(c, Type, PositionX, PositionY, Rotation);
            g_CharacterClearBuff(o);
            c->Key = Key;
            return c;
        }
    }

    // CharactersClient is allocated with an extra overflow sentinel slot (MAX_CHARACTERS_CLIENT + 1)
    // in Winmain.cpp because hundreds of CreateCharacter callers dereference the returned pointer directly.
    CHARACTER* sentinel = &CharactersClient[MAX_CHARACTERS_CLIENT];
    BoneManager::UnregisterBone(sentinel);
    DeletePet(sentinel);
    DeleteCloth(sentinel, &sentinel->Object);
    DeleteParts(sentinel);
    CreateCharacterPointer(sentinel, Type, PositionX, PositionY, Rotation);
    g_CharacterClearBuff(&sentinel->Object);
    sentinel->Object.Live = false;
    sentinel->Key         = Key;
    return sentinel;
}

namespace
{
bool ExposesCharacterHead(int helmType)
{
    if (helmType >= MODEL_VINE_HELM && helmType <= MODEL_SPIRIT_HELM)
        return true;

    switch (helmType)
    {
        case MODEL_HELM:
        case MODEL_PAD_HELM:
        case MODEL_HELM + 63:
        case MODEL_HELM + 68:
        case MODEL_HELM + 65:
        case MODEL_HELM + 70:
            return true;
    }
    return false;
}

struct ClassBodyScale
{
    int characterClass;
    float defaultSkinScale;
    float alternateSkinScale;
};

constexpr ClassBodyScale kClassBodyScales[] = {
    {CLASS_WIZARD,      0.90f, 0.93f},
    {CLASS_KNIGHT,      0.90f, 0.93f},
    {CLASS_ELF,         0.88f, 0.86f},
    {CLASS_DARK,        0.95f, 0.95f},
    {CLASS_DARK_LORD,   0.92f, 0.92f},
    {CLASS_SUMMONER,    0.90f, 0.90f},
    {CLASS_RAGEFIGHTER, 1.03f, 1.03f},
};
}

void SetCharacterScale(CHARACTER* character)
{
    if (character->Change)
        return;

    const auto& helm = character->BodyPart[BODYPART_HELM];
    auto& head = character->BodyPart[BODYPART_HEAD];
    head.Type = ExposesCharacterHead(helm.Type) ? static_cast<int>(MODEL_BODY_HELM) + character->SkinIndex : -1;

    const auto baseClass = gCharacterManager.GetBaseClass(character->Class);
    if (SceneFlag == CHARACTER_SCENE)
    {
        constexpr float kRageFighterSelectionScale = 1.35f;
        constexpr float kStandardSelectionScale = 1.2f;
        character->Object.Scale = baseClass == CLASS_RAGEFIGHTER ? kRageFighterSelectionScale
                                                               : kStandardSelectionScale;
        return;
    }

    for (const auto& preset : kClassBodyScales)
    {
        if (preset.characterClass != baseClass)
            continue;
        character->Object.Scale = character->Skin == 0 ? preset.defaultSkinScale : preset.alternateSkinScale;
        return;
    }
}

void SetChangeClass(CHARACTER* c)
{
    if (c->Object.Type != MODEL_PLAYER)
        return;

    bool Success = true;

    if (Engine::Object::IsSitOrPoseAction(c->Object.CurrentAction))
        Success = false;
    if (Engine::Object::IsAttackAction(c->Object.CurrentAction))
        Success = false;
    if (Success)
        SetPlayerStop(c);

    if (c->BodyPart[BODYPART_HELM].Type >= MODEL_BODY_HELM)
    {
        c->BodyPart[BODYPART_HELM].Type                 = static_cast<int>(MODEL_BODY_HELM) + c->SkinIndex;
        c->BodyPart[BODYPART_HELM].Level                = 0;
        c->BodyPart[BODYPART_HELM].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_HELM].AncientDiscriminator = 0;
    }
    if (c->BodyPart[BODYPART_ARMOR].Type >= MODEL_BODY_ARMOR)
    {
        c->BodyPart[BODYPART_ARMOR].Type                 = static_cast<int>(MODEL_BODY_ARMOR) + c->SkinIndex;
        c->BodyPart[BODYPART_ARMOR].Level                = 0;
        c->BodyPart[BODYPART_ARMOR].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_ARMOR].AncientDiscriminator = 0;
    }
    if (c->BodyPart[BODYPART_PANTS].Type >= MODEL_BODY_PANTS)
    {
        c->BodyPart[BODYPART_PANTS].Type                 = static_cast<int>(MODEL_BODY_PANTS) + c->SkinIndex;
        c->BodyPart[BODYPART_PANTS].Level                = 0;
        c->BodyPart[BODYPART_PANTS].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_PANTS].AncientDiscriminator = 0;
    }
    if (c->BodyPart[BODYPART_GLOVES].Type >= MODEL_BODY_GLOVES)
    {
        c->BodyPart[BODYPART_GLOVES].Type                 = static_cast<int>(MODEL_BODY_GLOVES) + c->SkinIndex;
        c->BodyPart[BODYPART_GLOVES].Level                = 0;
        c->BodyPart[BODYPART_GLOVES].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_GLOVES].AncientDiscriminator = 0;
    }
    if (c->BodyPart[BODYPART_BOOTS].Type >= MODEL_BODY_BOOTS)
    {
        c->BodyPart[BODYPART_BOOTS].Type                 = static_cast<int>(MODEL_BODY_BOOTS) + c->SkinIndex;
        c->BodyPart[BODYPART_BOOTS].Level                = 0;
        c->BodyPart[BODYPART_BOOTS].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_BOOTS].AncientDiscriminator = 0;
    }

    SetCharacterScale(c);
}

DWORD GetGuildRelationShipTextColor(BYTE GuildRelationShip)
{
    DWORD dwColor = 0;

    if (GuildRelationShip == GR_NONE)
        dwColor = (255 << 24) + (255 << 16) + (230 << 8) + (230);
    else if (GuildRelationShip == GR_RIVAL || GuildRelationShip == GR_RIVALUNION)
        dwColor = (255 << 24) + (0 << 16) + (30 << 8) + (255);
    else
        dwColor = (255 << 24) + (0 << 16) + (255 << 8) + (200);

    return dwColor;
}

DWORD GetGuildRelationShipBGColor(BYTE GuildRelationShip)
{
    DWORD dwColor = 0;

    if (GuildRelationShip == GR_NONE)
        dwColor = (150 << 24) + (50 << 16) + (30 << 8) + (10);
    else if (GuildRelationShip == GR_RIVAL || GuildRelationShip == GR_RIVALUNION)
        dwColor = (150 << 24) + (0 << 16) + (0 << 8) + (0);
    else
        dwColor = (150 << 24) + (80 << 16) + (50 << 8) + (20);

    return dwColor;
}

CHARACTER* FindCharacterByID(wchar_t* szName)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        if (c->Object.Live && !wcscmp(szName, c->ID))
        {
            return c;
        }
    }
    return NULL;
}

CHARACTER* FindCharacterByKey(int Key)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        if (c->Object.Live && c->Key == Key)
        {
            return c;
        }
    }
    return NULL;
}

extern int HeroIndex;

CHARACTER* CreateHero(int Index, CLASS_TYPE Class, int Skin, float x, float y, float Rotate)
{
    CHARACTER* c = &CharactersClient[Index];
    OBJECT*    o = &c->Object;
    CreateCharacterPointer(c, MODEL_PLAYER, 0, 0, Rotate);
    Vector(0.3f, 0.3f, 0.3f, o->Light);
    c->Key         = Index;
    o->Position[0] = x;
    o->Position[1] = y;
    c->Class       = Class;
    c->SkinIndex   = gCharacterManager.GetSkinModelIndex(c->Class);
    c->Skin        = Skin;

    g_CharacterClearBuff(o);

    if (SceneFlag == LOG_IN_SCENE)
    {
        c->BodyPart[BODYPART_HELM].Type    = MODEL_DARK_MASTER_MASK;
        c->BodyPart[BODYPART_HELM].Level   = 7;
        c->BodyPart[BODYPART_ARMOR].Type   = MODEL_DARK_MASTER_ARMOR;
        c->BodyPart[BODYPART_ARMOR].Level  = 7;
        c->BodyPart[BODYPART_PANTS].Type   = MODEL_DARK_MASTER_PANTS;
        c->BodyPart[BODYPART_PANTS].Level  = 7;
        c->BodyPart[BODYPART_GLOVES].Type  = MODEL_DARK_MASTER_GLOVES;
        c->BodyPart[BODYPART_GLOVES].Level = 7;
        c->BodyPart[BODYPART_BOOTS].Type   = MODEL_DARK_MASTER_BOOTS;
        c->BodyPart[BODYPART_BOOTS].Level  = 7;
        c->Weapon[0].Type                  = MODEL_SOLEIL_SCEPTER;
        c->Weapon[1].Type                  = MODEL_DARK_RAVEN_ITEM;
        c->Weapon[0].Level                 = 13;
        c->Wing.Type                       = MODEL_CAPE_OF_LORD;
        c->Helper.Type                     = MODEL_DARK_HORSE_ITEM;
        //c->Helper.Level = 13;
    }
    else
    {
        c->BodyPart[BODYPART_HELM].Type   = static_cast<int>(MODEL_BODY_HELM) + c->SkinIndex;
        c->BodyPart[BODYPART_ARMOR].Type  = static_cast<int>(MODEL_BODY_ARMOR) + c->SkinIndex;
        c->BodyPart[BODYPART_PANTS].Type  = static_cast<int>(MODEL_BODY_PANTS) + c->SkinIndex;
        c->BodyPart[BODYPART_GLOVES].Type = static_cast<int>(MODEL_BODY_GLOVES) + c->SkinIndex;
        c->BodyPart[BODYPART_BOOTS].Type  = static_cast<int>(MODEL_BODY_BOOTS) + c->SkinIndex;
        c->Weapon[0].Type                 = -1;
        c->Weapon[1].Type                 = -1;
        c->Wing.Type                      = -1;
        c->Helper.Type                    = -1;
    }

    UnRegisterBuff(eBuff_GMEffect, o);

    c->CtlCode = 0;
    SetCharacterScale(c);
    SetPlayerStop(c);
    return c;
}

CHARACTER* CreateHellGate(char* ID, int Key, EMonsterType Index, int x, int y, int CreateFlag)
{
    CHARACTER* portal = CreateMonster(Index, x, y, Key);
    if (portal == nullptr)
        return nullptr;

    portal->Level = Index - 152 + 1;
    constexpr size_t nameLength = MAX_USERNAME_SIZE + 1;
    wchar_t name[nameLength]{};
    if (ID != nullptr)
    {
        CMultiLanguage::ConvertFromUtf8(name, ID, MAX_USERNAME_SIZE);
    }

    wchar_t templateText[nameLength]{};
    wcsncpy_s(templateText, portal->ID, _TRUNCATE);

    const wchar_t* placeholder    = wcsstr(templateText, L"%ls");
    size_t         placeholderLen = 3;
    if (placeholder == nullptr)
    {
        placeholder    = wcsstr(templateText, L"%s");
        placeholderLen = 2;
    }

    if (placeholder != nullptr)
    {
        mu_swprintf_s(portal->ID, nameLength, L"%.*ls%ls%ls", static_cast<int>(placeholder - templateText),
                      templateText, name, placeholder + placeholderLen);
    }
    else if (portal->ID[0] == L'\0' && name[0] != L'\0')
    {
        wcsncpy_s(portal->ID, name, _TRUNCATE);
    }

    if (portal->Level == 7)
        portal->Object.SubType = 1;

    if (CreateFlag)
    {
        CreateJoint(BITMAP_JOINT_THUNDER + 1, portal->Object.Position, portal->Object.Position, portal->Object.Angle, 1,
                    NULL, 60.f + rand() % 10);
        CreateJoint(BITMAP_JOINT_THUNDER + 1, portal->Object.Position, portal->Object.Position, portal->Object.Angle, 1,
                    NULL, 50.f + rand() % 10);
        CreateJoint(BITMAP_JOINT_THUNDER + 1, portal->Object.Position, portal->Object.Position, portal->Object.Angle, 1,
                    NULL, 50.f + rand() % 10);
        CreateJoint(BITMAP_JOINT_THUNDER + 1, portal->Object.Position, portal->Object.Position, portal->Object.Angle, 1,
                    NULL, 60.f + rand() % 10);
    }
    return portal;
}

namespace
{
void PlayCursedSantaSound(int action)
{
    constexpr int kSantaAlternateReferenceFrames = 2;
    switch (action)
    {
        case MONSTER01_STOP1:
            PlayBuffer(rand_fps_check(kSantaAlternateReferenceFrames) ? SOUND_XMAS_SANTA_IDLE_1
                                                                    : SOUND_XMAS_SANTA_IDLE_2);
            return;
        case MONSTER01_WALK:
            PlayBuffer(rand_fps_check(kSantaAlternateReferenceFrames) ? SOUND_XMAS_SANTA_WALK_1
                                                                    : SOUND_XMAS_SANTA_WALK_2);
            return;
        case MONSTER01_ATTACK1:
        case MONSTER01_ATTACK2:
            PlayBuffer(SOUND_XMAS_SANTA_ATTACK_1);
            return;
        case MONSTER01_SHOCK:
            PlayBuffer(rand_fps_check(kSantaAlternateReferenceFrames) ? SOUND_XMAS_SANTA_DAMAGE_1
                                                                    : SOUND_XMAS_SANTA_DAMAGE_2);
            return;
        case MONSTER01_DIE:
            PlayBuffer(SOUND_XMAS_SANTA_DEATH_1);
            return;
    }
}

void PlayEventSnowmanSound(const OBJECT& object)
{
    switch (object.CurrentAction)
    {
        case MONSTER01_WALK:
            PlayBuffer(SOUND_XMAS_SNOWMAN_WALK_1);
            return;
        case MONSTER01_ATTACK1:
            PlayBuffer(SOUND_XMAS_SNOWMAN_ATTACK_1);
            return;
        case MONSTER01_ATTACK2:
            PlayBuffer(SOUND_XMAS_SNOWMAN_ATTACK_2);
            return;
        case MONSTER01_SHOCK:
            PlayBuffer(SOUND_XMAS_SNOWMAN_DAMAGE_1);
            return;
        case MONSTER01_DIE:
            if (object.LifeTime == 100)
                PlayBuffer(SOUND_XMAS_SNOWMAN_DEATH_1);
            return;
    }
}
}

BOOL PlayMonsterSoundGlobal(OBJECT* object)
{
    constexpr float kMaximumGlobalSoundDistanceWorld = 500.0f;
    const float deltaX = object->Position[0] - Hero->Object.Position[0];
    const float deltaY = object->Position[1] - Hero->Object.Position[1];
    const float distanceWorld = sqrtf(deltaX * deltaX + deltaY * deltaY);
    if (distanceWorld > kMaximumGlobalSoundDistanceWorld)
        return TRUE;

    switch (object->Type)
    {
        case MODEL_CURSED_SANTA:
            PlayCursedSantaSound(object->CurrentAction);
            return TRUE;
        case MODEL_XMAS2008_SNOWMAN:
            PlayEventSnowmanSound(*object);
            return TRUE;
        case MODEL_DUEL_NPC_TITUS:
            if (object->CurrentAction == MONSTER01_STOP1)
                PlayBuffer(SOUND_DUEL_NPC_IDLE_1);
            return TRUE;
        case MODEL_DOPPELGANGER_NPC_LUGARD:
            if (object->CurrentAction == MONSTER01_STOP1 && rand_fps_check(2))
                PlayBuffer(SOUND_DOPPELGANGER_LUGARD_BREATH);
            return TRUE;
        case MODEL_DOPPELGANGER_NPC_BOX:
        case MODEL_DOPPELGANGER_NPC_GOLDENBOX:
            if (object->CurrentAction == MONSTER01_DIE)
                PlayBuffer(SOUND_DOPPELGANGER_JEWELBOX_OPEN);
            return TRUE;
    }
    return FALSE;
}

bool IsBackItem(CHARACTER* c, int iType)
{
    int iBowType = gCharacterManager.GetEquipedBowType(c);
    if (iBowType != BOWTYPE_NONE)
    {
        return true;
    }

    if (iType >= MODEL_SWORD && iType < MODEL_SHIELD + MAX_ITEM_INDEX &&
        !(iType >= MODEL_BOOK_OF_SAHAMUTT && iType <= MODEL_STAFF + 29))
    {
        return true;
    }

    return false;
}

namespace
{
bool ShouldBindBackWeapon(CHARACTER* c, OBJECT* o)
{
    bool bBindBack = false;

    if (c->SafeZone)
    {
        bBindBack = true;
    }
    if (o->CurrentAction >= PLAYER_GREETING1 && o->CurrentAction <= PLAYER_SALUTE1)
    {
        bBindBack = true;
    }
    if ((gMapManager.WorldActive == WD_7ATLANSE || gMapManager.InHellas() ||
         gMapManager.WorldActive == WD_67DOPPLEGANGER3) &&
        (o->CurrentAction == PLAYER_WALK_SWIM || o->CurrentAction == PLAYER_RUN_SWIM))
    {
        bBindBack = true;
    }

    if (gMapManager.InBloodCastle() == true)
    {
        bBindBack = false;
        // Note: Removed legacy 'if (IsGMCharacter()) return bBindBack;' early exit
        // so GM characters display wings, pets, and quest items in Blood Castle.
    }
    if (gMapManager.InChaosCastle() == true)
    {
        bBindBack = false;
    }
    return bBindBack;
}

void RenderStowedWeapon(CHARACTER* c, OBJECT* o, int i, int iType, int iLevel, int iOption1, bool bTranslate)
{
    PART_t* w = &c->Wing;

    float fAnimationFrameBackUp = w->AnimationFrame;

    w->LinkBone = 47;

    if (o->CurrentAction == PLAYER_FLY || o->CurrentAction == PLAYER_FLY_CROSSBOW)
    {
        w->PlaySpeed = 1.f;
    }
    else
    {
        w->PlaySpeed = 0.25f;
    }

    PART_t t_Part = *w;

    if (iType >= MODEL_SWORD && iType < MODEL_SHIELD + MAX_ITEM_INDEX)
    {
        t_Part.CurrentAction       = 0;
        t_Part.AnimationFrame      = 0.f;
        t_Part.PlaySpeed           = 0.f;
        t_Part.PriorAction         = 0;
        t_Part.PriorAnimationFrame = 0.f;
    }

    if (iType == MODEL_STINGER_BOW)
    {
        PART_t* pWeapon        = &c->Weapon[1];
        BYTE    byTempLinkBone = pWeapon->LinkBone;
        pWeapon->CurrentAction = 2;
        pWeapon->PlaySpeed     = 0.25f;
        pWeapon->LinkBone      = 47;
        RenderLinkObject(0.f, 0.f, 15.f, c, pWeapon, iType, iLevel, iOption1, true, bTranslate);
        pWeapon->LinkBone = byTempLinkBone;
    }
    else if (g_CMonkSystem.IsSwordformGloves(iType))
        g_CMonkSystem.RenderSwordformGloves(c, iType, i, o->Alpha, bTranslate);
    else
    {
        bool bRightHandItem = false;
        if (i == 0)
            bRightHandItem = true;
        RenderLinkObject(0.f, 0.f, 15.f, c, &t_Part, iType, iLevel, iOption1, true, bTranslate, 0,
                         bRightHandItem);
    }

    w->AnimationFrame = fAnimationFrameBackUp;
}

void RenderStowedWeapons(CHARACTER* c, OBJECT* o, bool bBindBack, bool bTranslate)
{
    bool bBack       = false;

    for (int i = 0; i < 2; ++i)
    {
        int iType    = c->Weapon[i].Type;
        int iLevel   = c->Weapon[i].Level;
        int iOption1 = c->Weapon[i].ExcellentFlags;

        if (iType < 0)
            continue;

        if (o->Kind == KIND_NPC && gMapManager.WorldActive == WD_0LORENCIA && o->Type == MODEL_PLAYER &&
            (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3))
        {
            if (i == 0)
            {
                bBack  = true;
                iType  = MODEL_GOLDEN_CROSSBOW;
                iLevel = 8;
            }
        }

        if (IsBackItem(c, iType) == true)
        {
            bBack = true;
        }

        if (iType == MODEL_BOLT || iType == MODEL_ARROWS)
        {
            bBack = true;
        }
        else
        {
            if (bBindBack == false)
                bBack = false;
        }

        if (bBack && iType != -1)
        {
            RenderStowedWeapon(c, o, i, iType, iLevel, iOption1, bTranslate);
        }

    }
}

void RenderBackQuestItem(CHARACTER* c, OBJECT* o, bool bTranslate)
{
    // Blood Castle Archangel Quest Item Check: Bounded to 1..3 to prevent default iType=0
    // from rendering Models[0] (Blood Castle stone wall map object) on character back.
    if (gMapManager.InBloodCastle() && (c->EtcPart >= 1 && c->EtcPart <= 3))
    {
        PART_t* w = &c->Wing;

        int iType    = 0;
        int iLevel   = 0;
        int iOption1 = 0;

        w->LinkBone = 47;
        if (o->CurrentAction == PLAYER_FLY || o->CurrentAction == PLAYER_FLY_CROSSBOW)
            w->PlaySpeed = 1.f;
        else
            w->PlaySpeed = 0.25f;

        switch (c->EtcPart)
        {
            case 1:
                iType = MODEL_DIVINE_STAFF_OF_ARCHANGEL;
                break;
            case 2:
                iType = MODEL_DIVINE_SWORD_OF_ARCHANGEL;
                break;
            case 3:
                iType = MODEL_DIVINE_CB_OF_ARCHANGEL;
                break;
        }

        if (iType != 0)
        {
            RenderLinkObject(0.f, 0.f, 15.f, c, w, iType, iLevel, iOption1, true, bTranslate);
        }
    }
}

void RenderAvatarWing(CHARACTER* c, OBJECT* o, bool bTranslate)
{
    PART_t* w = &c->Wing;
    if (w->Type != -1)
    {
        w->LinkBone = 47;
        if (o->CurrentAction == PLAYER_FLY || o->CurrentAction == PLAYER_FLY_CROSSBOW)
        {
            if (w->Type == MODEL_WING_OF_STORM)
            {
                w->PlaySpeed = 0.5f;
            }
            else
            {
                w->PlaySpeed = 1.f;
            }
        }
        else
        {
            w->PlaySpeed = 0.25f;
        }

        switch (w->Type)
        {
            case MODEL_CAPE_OF_EMPEROR:
            case MODEL_CAPE_OF_OVERRULE:
                w->LinkBone = 19;
                RenderLinkObject(0.f, 0.f, 15.f, c, w, w->Type, w->Level, w->ExcellentFlags, true, bTranslate);
                break;
            default:
                RenderLinkObject(0.f, 0.f, 15.f, c, w, w->Type, w->Level, w->ExcellentFlags, false, bTranslate);
                break;
        }
    }
}

void RenderBackImp(CHARACTER* c, OBJECT* o, bool bTranslate)
{
    int iType    = c->Helper.Type;
    int iLevel   = c->Helper.Level;
    int iOption1 = 0;
    if (iType == MODEL_IMP)
    {
        PART_t* w    = &c->Helper;
        w->LinkBone  = 34;
        w->PlaySpeed = 0.5f;
        iOption1     = w->ExcellentFlags;
        vec3_t vRelativePos;
        if (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER &&
            (c->BodyPart[BODYPART_ARMOR].Type == MODEL_SACRED_ARMOR ||
             c->BodyPart[BODYPART_ARMOR].Type == MODEL_STORM_HARD_ARMOR ||
             c->BodyPart[BODYPART_ARMOR].Type == MODEL_PIERCING_ARMOR ||
             c->BodyPart[BODYPART_ARMOR].Type == MODEL_PHOENIX_SOUL_ARMOR))
        {
            RenderLinkObject(20.f, -5.f, 20.f, c, w, iType, iLevel, iOption1, false, bTranslate);
            Vector(20.f, -5.f, 35.f, vRelativePos);
        }
        else
        {
            RenderLinkObject(20.f, 0.f, 0.f, c, w, iType, iLevel, iOption1, false, bTranslate);
            Vector(20.f, 0.f, 15.f, vRelativePos);
        }

        vec3_t vPos;
        Models[o->Type].TransformPosition(o->BoneTransform[w->LinkBone], vRelativePos, vPos, true);

        vec3_t vLight;
        float  fLuminosity = (float)(rand() % 30 + 70) * 0.01f;
        Vector(fLuminosity * 0.5f, fLuminosity * 0.f, fLuminosity * 0.f, vLight);
        CreateSprite(BITMAP_LIGHT, vPos, 1.5f, vLight, o);
    }
}

}

bool RenderCharacterBackItem(CHARACTER* c, OBJECT* o, bool bTranslate)
{
    const bool bindOnBack = ShouldBindBackWeapon(c, o);
    if (o->Type != MODEL_PLAYER)
        return bindOnBack;

    RenderStowedWeapons(c, o, bindOnBack, bTranslate);
    RenderBackQuestItem(c, o, bTranslate);

    CreatePartsFactory(c);
    RenderParts(c);

    if (!gMapManager.InChaosCastle())
    {
        RenderAvatarWing(c, o, bTranslate);
        RenderBackImp(c, o, bTranslate);
    }
    return bindOnBack;
}

bool IsPlayer(CHARACTER* c)
{
    return c && c->Object.Kind == KIND_PLAYER;
}

bool IsMonster(CHARACTER* c)
{
    return c && c->Object.Kind == KIND_MONSTER;
}
