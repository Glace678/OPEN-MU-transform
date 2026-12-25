// Character pipeline entry map. Slot order is draw order; slot numbers are not durable identities.
// MoveCharactersClient: update, visibility and animation scheduling. RenderCharactersClient: draw the resulting poses.
// CharacterPlayerActions owns player poses; CharacterAttackStages owns their timed impact transitions.
// CharacterMonsterAttackVisuals and CharacterSkillResolution emit monster and skill effects.
// CharacterIdleAndBlur and CharacterMotionVisuals drive idle, movement and their effects.
// CharacterLinkedEquipment renders attached meshes. This unit composes the final avatar and manages roster lifetime.
#include "stdafx.h"
#include "Render/Effects/EffectStep.h"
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

#include "Engine/Object/CharacterRenderPipeline.h"
#include "Engine/Object/CharacterLuminosity.h"
#include "Engine/Object/CharacterFrameRoster.h"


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
    Engine::Characters::RunCharacterVisualStep();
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
int ResolveSiegeTeamCodePure(int mark) noexcept
{
    switch (mark)
    {
        case PARTS_ATTACK_KING_TEAM_MARK:
        case PARTS_ATTACK_TEAM_MARK:
            return 1;
        case PARTS_ATTACK_KING_TEAM_MARK2:
        case PARTS_ATTACK_TEAM_MARK2:
            return 2;
        case PARTS_ATTACK_KING_TEAM_MARK3:
        case PARTS_ATTACK_TEAM_MARK3:
            return 3;
        case PARTS_DEFENSE_KING_TEAM_MARK:
        case PARTS_DEFENSE_TEAM_MARK:
            return 4;
    }
    return 0;
}

bool IsHiddenCloakedSiegeOpponentPure(CHARACTER* character)
{
    if (!Hero || character == Hero || !battleCastle::IsBattleCastleStart() ||
        !g_isCharacterBuff(&character->Object, eBuff_Cloaking))
    {
        return false;
    }
    const int heroTeam = ResolveSiegeTeamCodePure(Hero->EtcPart);
    return heroTeam != 0 && heroTeam != ResolveSiegeTeamCodePure(character->EtcPart);
}
}

namespace Engine::Characters
{
void VisitCharacterVisualSlots(void (*visit)(CHARACTER&, int))
{
    VisitLiveCharacters([&](CHARACTER& character, FrameEntry& entry) { visit(character, entry.slot); });
}

void InvalidateCharacterFrameRoster() noexcept
{
    frameRoster.Invalidate();
}

void InvalidatePreparedCharacterPose(int slot) noexcept
{
    if (slot >= 0 && slot < MAX_CHARACTERS_CLIENT)
        characterPreparedPoses[static_cast<std::size_t>(slot)].model = nullptr;
}

void EnsureCharacterPoseEvaluated(OBJECT* object, int slot)
{
    if (!object || object->EnableBoneMatrix || !object->BoneTransform || object->Type < 0 || object->Type >= MAX_MODELS)
        return;
    PreparedPose* prepared = (slot >= 0 && slot < MAX_CHARACTERS_CLIENT)
                                 ? &characterPreparedPoses[static_cast<std::size_t>(slot)]
                                 : nullptr;
    CharacterPoseJob job{object, prepared};
    EvaluateCharacterPose(&job, 0);
}
}

namespace
{
// Legacy mesh helpers may recalculate a palette (e.g. an afterimage). They must never
// overwrite the simulation pose or leave a pointer to per-draw memory in the renderer.
class DrawPalette
{
public:
    explicit DrawPalette(OBJECT& object)
        : m_object(object), m_saved(object.BoneTransform), m_active(g_pActiveBoneTransform),
          m_binding(m_pose)
    {
        if (!m_saved)
            return;
        std::memcpy(m_matrices, m_saved, sizeof(m_matrices));
        m_object.BoneTransform = m_matrices;
        ResetActiveBoneTransform(m_matrices);
    }

    void Reuse(const PreparedPose* source)
    {
        if (source && source->model && source->output == m_saved)
        {
            m_pose = *source;
            m_pose.output = m_matrices;
        }
    }

    ~DrawPalette()
    {
        m_object.BoneTransform = m_saved;
        ResetActiveBoneTransform(m_active);
    }

    DrawPalette(const DrawPalette&) = delete;
    DrawPalette& operator=(const DrawPalette&) = delete;

private:
    OBJECT& m_object;
    vec34_t* m_saved;
    const vec34_t* m_active;
    vec34_t m_matrices[MAX_BONES];
    PreparedPose m_pose{};
    Render::Skeletal::Pose::UsePreparedPose m_binding;
};
}

void Engine::Characters::DrawPetObject(CHARACTER& pet, int state)
{
    DrawPalette palette(pet.Object);
    ScopedCharacterDrawState restore(&pet, &pet.Object);
    RenderObject(&pet.Object, false, 0, state);
}

void RenderCharacter(CHARACTER* c, OBJECT* o, int Select)
{
    if (!c || !o || g_isCharacterBuff(o, eBuff_CrywolfNPCHide))
        return;
    if (!Models || o->Type < 0 || o->Type >= MAX_MODELS)
        return;

    BMD* b = &Models[o->Type];
    if (b->NumActions == 0)
        return;

    const auto* prepared = Render::Skeletal::Pose::activePreparedPose;
    DrawPalette palette(*o);
    palette.Reuse(prepared);
    Engine::Characters::ScopedCharacterDrawState drawGuard(c, o);
    vec3_t relative{0.f, 0.f, 0.f};
    vec3_t position{0.f, 0.f, 0.f};
    vec3_t light{1.f, 1.f, 1.f};
    Engine::Characters::AvatarRenderScratch scratch{c, o, b, Select, true, relative, position, light, {}};
    scratch.luminosity = Engine::Characters::DeterministicLuminositySample(WorldTime, c->Key, 0xA741u);

    if (!Engine::Characters::PrepareCharacterRenderBasePure(scratch))
        return;

    Engine::Characters::RenderCharacterMonsterOrFestivalMeshesPure(scratch);
    Engine::Characters::ChooseCharacterCapeColorPure(scratch);
    Engine::Characters::SetCharacterLightingPure(scratch);
    Engine::Characters::ApplyCharacterSpecialModelShadingPure(scratch);
    Engine::Characters::ApplyHeroEquipmentBuffTintPure(scratch);
    Engine::Characters::RenderAvatarBodyAndCostumePure(scratch);
    Engine::Characters::RenderCharacterCapeAndClassMarkPure(scratch);
    Engine::Characters::ApplyCharacterBloodCastleAndMurdererTintPure(scratch);
    Engine::Characters::RenderCharacterBackAndHandEquipmentPure(scratch);
    giPetManager::RenderPet(c);
}

void RenderCharactersClient()
{
#ifdef _EDITOR
    s_bShowCharacterPickBoxes = DevEditor_ShouldShowCharacterPickBoxes();
#endif
    WaitCharactersAnimation();
    constexpr int kInvisibleHeroControlFlag = 0x04;
    VisitLiveCharacters([](CHARACTER& character, FrameEntry& entry) {
        auto& object = character.Object;
        if (IsHiddenCloakedSiegeOpponentPure(&character))
            return;
        if (&character == Hero && (Hero->CtlCode & kInvisibleHeroControlFlag) && SceneFlag == MAIN_SCENE)
            return;
        if (!object.Live || !object.Visible)
            return;

        Render::Skeletal::Pose::UsePreparedPose reuse(characterPreparedPoses[entry.slot]);
        const int selectFlag = (entry.slot == SelectedCharacter || entry.slot == SelectedNpc) ? 1 : 0;
        RenderCharacter(&character, &object, selectFlag);

#ifdef _EDITOR
        if (s_bShowCharacterPickBoxes)
            RenderCharacterPickBoxDebug(&object);
#endif
    });
    frameRoster.Invalidate();
}

namespace Engine::Characters
{
CharacterRosterIndex<MAX_CHARACTERS_CLIENT> g_characterRosterIndex;
}

namespace
{
using Engine::Characters::g_characterRosterIndex;
using Engine::Characters::InvalidateCharacterFrameRoster;
using Engine::Characters::InvalidatePreparedCharacterPose;

CHARACTER* s_indexedRosterBase = nullptr;

void EnsureRosterBaseSynchronized() noexcept
{
    if (s_indexedRosterBase == CharactersClient)
        return;

    g_characterRosterIndex.Reset();
    s_indexedRosterBase = CharactersClient;
    if (!CharactersClient)
        return;

    for (int i = 0; i < MAX_CHARACTERS_CLIENT; ++i)
    {
        if (CharactersClient[i].Object.Live)
            g_characterRosterIndex.BindSlot(i, CharactersClient[i].Key);
    }
}

// Decoration and editor code can change a live bit or a key directly, including between
// simulation ticks. A hit stays indexed; audit the bounded pool on a miss before declaring it absent.
int FindLiveCharacterSlot(int key)
{
    const auto hit = g_characterRosterIndex.FindSlot(CharactersClient, key);
    if (hit != MAX_CHARACTERS_CLIENT)
        return hit;
    for (int slot = 0; slot < MAX_CHARACTERS_CLIENT; ++slot)
    {
        if (CharactersClient[slot].Object.Live && CharactersClient[slot].Key == key)
        {
            g_characterRosterIndex.BindSlot(slot, key);
            return slot;
        }
    }
    return MAX_CHARACTERS_CLIENT;
}

int LowestFreeCharacterSlot()
{
    const int indexed = g_characterRosterIndex.AllocateLowestFreeSlot(CharactersClient);
    for (int slot = 0; slot < indexed; ++slot)
    {
        if (!CharactersClient[slot].Object.Live)
        {
            g_characterRosterIndex.UnbindSlot(slot);
            return slot;
        }
    }
    return indexed;
}

int TryResolveRosterSlot(const CHARACTER* c) noexcept
{
    if (!CharactersClient || !c)
        return -1;

    const auto base = reinterpret_cast<std::uintptr_t>(CharactersClient);
    const auto address = reinterpret_cast<std::uintptr_t>(c);
    if (address < base || address - base >= MAX_CHARACTERS_CLIENT * sizeof(CHARACTER))
        return -1;
    const auto distance = address - base;
    return distance % sizeof(CHARACTER) == 0 ? static_cast<int>(distance / sizeof(CHARACTER)) : -1;
}

int TryResolveRosterSlotFromObject(const OBJECT* o) noexcept
{
    if (!CharactersClient || !o)
        return -1;

    const auto baseAddr = reinterpret_cast<std::uintptr_t>(&CharactersClient[0].Object);
    const auto lastAddr = reinterpret_cast<std::uintptr_t>(&CharactersClient[MAX_CHARACTERS_CLIENT - 1].Object);
    const auto objAddr  = reinterpret_cast<std::uintptr_t>(o);
    if (objAddr < baseAddr || objAddr > lastAddr)
        return -1;

    const std::size_t stride = sizeof(CHARACTER);
    const std::size_t delta  = static_cast<std::size_t>(objAddr - baseAddr);
    if ((delta % stride) != 0)
        return -1;

    const int slot = static_cast<int>(delta / stride);
    return (&CharactersClient[slot].Object == o) ? slot : -1;
}

void StampCharacterGeneration(CHARACTER* c) noexcept
{
    c->RosterIncarnation = g_characterRosterIndex.NextIncarnation();
    c->RosterGeneration  = g_characterRosterIndex.NextGeneration();
}

void DetachCharacterCompanions(CHARACTER* c, OBJECT* o)
{
    BoneManager::UnregisterBone(c);
    DeleteMount(o);
    giPetManager::DeletePet(c);
    if (g_petProcess)
        g_petProcess->DeletePet(c, -1, true);
    DeleteCloth(c, o);
    DeleteParts(c);
}

void ReleaseSingleCharacterResources(CHARACTER* c, bool freeBones)
{
    OBJECT* o = &c->Object;
    DetachCharacterCompanions(c, o);
    o->Live   = false;
    c->RosterGeneration = g_characterRosterIndex.NextGeneration();
    if (freeBones && o->BoneTransform != nullptr)
    {
        delete[] o->BoneTransform;
        o->BoneTransform = nullptr;
    }
}

}

void BindCharacterSlotKey(CHARACTER* c, int key)
{
    if (!c)
        return;

    EnsureRosterBaseSynchronized();
    c->Key = key;
    StampCharacterGeneration(c);

    const int slot = TryResolveRosterSlot(c);
    if (slot < 0)
        return;

    InvalidateCharacterFrameRoster();
    InvalidatePreparedCharacterPose(slot);
    if (c->Object.Live)
        g_characterRosterIndex.BindSlot(slot, key);
    else
        g_characterRosterIndex.UnbindSlot(slot);
}

void DeactivateCharacterSlot(CHARACTER* c)
{
    if (!c)
        return;

    EnsureRosterBaseSynchronized();
    c->Object.Live      = false;
    c->RosterGeneration = g_characterRosterIndex.NextGeneration();

    const int slot = TryResolveRosterSlot(c);
    if (slot >= 0)
    {
        g_characterRosterIndex.UnbindSlot(slot);
        InvalidatePreparedCharacterPose(slot);
        InvalidateCharacterFrameRoster();
    }
}

void RetireCharacterObject(OBJECT* o)
{
    if (!o)
        return;

    EnsureRosterBaseSynchronized();
    o->Live = false;
    const int slot = TryResolveRosterSlotFromObject(o);
    if (slot >= 0)
    {
        CharactersClient[slot].RosterGeneration = g_characterRosterIndex.NextGeneration();
        g_characterRosterIndex.UnbindSlot(slot);
        InvalidatePreparedCharacterPose(slot);
        InvalidateCharacterFrameRoster();
    }
}

void ClearCharacters(int Key)
{
    if (!CharactersClient)
        return;

    EnsureRosterBaseSynchronized();
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;
        if (o->Live && c->Key != Key)
        {
            BoneManager::UnregisterBone(c);
            DeleteMount(o);
            if (g_petProcess)
                g_petProcess->DeletePet(c, -1, true);
            DeactivateCharacterSlot(c);
        }

        giPetManager::DeletePet(c);
        DeleteCloth(c, o);
        if (!(o->Live && c->Key == Key))
            DeleteParts(c);
    }
}

void DeleteCharacter(int Key)
{
    const int slot = FindCharacterIndex(Key);
    if (slot < 0 || slot >= MAX_CHARACTERS_CLIENT)
        return;

    CHARACTER* c = &CharactersClient[slot];
    DeleteCharacter(c, &c->Object);
}

void DeleteCharacter(CHARACTER* c, OBJECT* o)
{
    if (!c || !o)
        return;

    DetachCharacterCompanions(c, o);
    DeactivateCharacterSlot(c);
}

int FindCharacterIndex(int Key)
{
    if (!CharactersClient)
        return MAX_CHARACTERS_CLIENT;

    EnsureRosterBaseSynchronized();
    return FindLiveCharacterSlot(Key);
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
    InvalidateCharacterFrameRoster();

    if (CharactersClient)
    {
        for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
        {
            InvalidatePreparedCharacterPose(i);
            ReleaseSingleCharacterResources(&CharactersClient[i], true);
        }
        if (g_characterRosterIndex.ConsumeSentinelTouched())
            ReleaseSingleCharacterResources(&CharactersClient[MAX_CHARACTERS_CLIENT], true);
    }

    ReleaseSingleCharacterResources(&CharacterView, true);
    ++Render::Effects::Step::mapGeneration;
    BoneManager::UnregisterAll();
    g_characterRosterIndex.Reset();
    s_indexedRosterBase = CharactersClient;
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
    DeleteParts(c);
    c->m_iTempKey = -1;
    o->Owner      = nullptr;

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
    o->BoneTransform = new vec34_t[MAX_BONES]{};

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
    BindCharacterSlotKey(character, character->Key);
}

CHARACTER* CreateCharacter(int Key, int Type, unsigned char PositionX, unsigned char PositionY, float Rotation)
{
    EnsureRosterBaseSynchronized();
    int slot = FindLiveCharacterSlot(Key);
    if (slot == MAX_CHARACTERS_CLIENT)
        slot = LowestFreeCharacterSlot();

    auto* character = &CharactersClient[slot];
    if (slot == MAX_CHARACTERS_CLIENT)
        g_characterRosterIndex.MarkSentinelTouched();
    DetachCharacterCompanions(character, &character->Object);
    character->Key = Key;
    CreateCharacterPointer(character, Type, PositionX, PositionY, Rotation);
    g_CharacterClearBuff(&character->Object);
    if (slot == MAX_CHARACTERS_CLIENT)
        character->Object.Live = false;
    return character;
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
    const int slot = FindCharacterIndex(Key);
    return (slot >= 0 && slot < MAX_CHARACTERS_CLIENT) ? &CharactersClient[slot] : nullptr;
}

extern int HeroIndex;

CHARACTER* CreateHero(int Index, CLASS_TYPE Class, int Skin, float x, float y, float Rotate)
{
    CHARACTER* c = &CharactersClient[Index];
    OBJECT*    o = &c->Object;
    DetachCharacterCompanions(c, o);
    c->Key = Index;
    CreateCharacterPointer(c, MODEL_PLAYER, 0, 0, Rotate);
    Vector(0.3f, 0.3f, 0.3f, o->Light);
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

bool IsPlayer(CHARACTER* c)
{
    return c && c->Object.Kind == KIND_PLAYER;
}

bool IsMonster(CHARACTER* c)
{
    return c && c->Object.Kind == KIND_MONSTER;
}
