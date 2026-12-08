// Purpose: Top-level character update/render orchestrator, pose batching, and haptics basic-attack contract.
// Entry points: MoveCharacterClient, MoveCharactersClient, RenderCharacter, RenderCharactersClient, SetPlayerAttack.
// Collaborators: CharacterRosterLifecycle.cpp, CharacterVisualStep.cpp, CharacterRender*.cpp, GIPetManager.cpp.
// Invariant: RenderCharactersClient -> RenderCharacter is pure read-only; all mutations run in MoveCharactersClient.
#include "stdafx.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <span>

#include "Camera/CameraManager.h"
#include "Camera/ICamera.h"
#include "Character/CharacterManager.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/CharacterFrameRoster.h"
#include "Engine/Object/CharacterLuminosity.h"
#include "Engine/Object/CharacterRenderPipeline.h"
#include "Engine/Object/PlayerActionState.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "Render/Models/BMDPoseDispatch.h"
#include "Render/Models/BMDPoseMath.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/BMDPreparedPose.h"
#include "Render/Models/ScopedLinkedPose.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Scenes/SceneCore.h"
#include "World/MapInfra/w_MapHeaders.h"

#ifdef _EDITOR
extern "C" bool DevEditor_ShouldShowCharacterPickBoxes();
static bool s_bShowCharacterPickBoxes = false;
#endif

namespace
{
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
    outOBB.XAxis[0] = CHARSCENE_PICK_HALF_WIDTH * 2.0f;
    outOBB.XAxis[1] = 0.0f;
    outOBB.XAxis[2] = 0.0f;
    outOBB.YAxis[0] = 0.0f;
    outOBB.YAxis[1] = CHARSCENE_PICK_HALF_WIDTH * 2.0f;
    outOBB.YAxis[2] = 0.0f;
    outOBB.ZAxis[0] = 0.0f;
    outOBB.ZAxis[1] = 0.0f;
    outOBB.ZAxis[2] = charHeight;
}

#ifdef _EDITOR
extern EGameScene SceneFlag;

namespace
{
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

CHARACTER* CharactersClient;
CHARACTER CharacterView;
CHARACTER* Hero;
Script_Skill MonsterSkill[MODEL_MONSTER_END];
extern CKanturuDirection KanturuDirection;
float g_fBoneSave[10][3][4];
int EquipmentLevelSet = 0;
bool g_bAddDefense = false;
int g_iLimitAttackTime = 15;

// The haptics source contract follows these actual, reachable basic-attack poses.
namespace
{
// BEGIN BASIC ATTACK POSES
void SetFenrirBasicAttackPose(CHARACTER* c)
{
    if (c->Weapon[0].Type >= MODEL_SPEAR && c->Weapon[0].Type < MODEL_DOUBLE_POLEAXE)
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_SPEAR);
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_BOW)
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_BOW);
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_CROSSBOW)
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_CROSSBOW);
    else if (c->Weapon[0].Type != -1 && c->Weapon[1].Type != -1)
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_TWO_SWORD);
    else if (c->Weapon[0].Type != -1 && c->Weapon[1].Type == -1)
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_ONE_SWORD);
    else if (c->Weapon[0].Type == -1 && c->Weapon[1].Type != -1 &&
             gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER)
        SetAction(&c->Object, PLAYER_RAGE_FENRIR_ATTACK_RIGHT);
    else if (c->Weapon[0].Type == -1 && c->Weapon[1].Type != -1)
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_ONE_SWORD);
    else
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK);

    if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD)
        SetAction(&c->Object, PLAYER_FENRIR_ATTACK_DARKLORD_SWORD);
}

void SetSmallMountMeleeAttackPose(CHARACTER* c)
{
    const bool isMonk = (gCharacterManager.GetBaseClass(c->Class) == CLASS_RAGEFIGHTER);
    if (c->Weapon[0].Type == -1)
    {
        if (isMonk)
            SetAction(&c->Object, PLAYER_RAGE_UNI_ATTACK);
        else
            SetAction(&c->Object, PLAYER_ATTACK_RIDE_SWORD);
        return;
    }
    const bool twoHand = ItemAttribute[c->Weapon[0].Type - MODEL_ITEM].TwoHand;
    if (isMonk && !twoHand)
        SetAction(&c->Object, PLAYER_RAGE_UNI_ATTACK);
    else if (isMonk)
        SetAction(&c->Object, PLAYER_RAGE_UNI_ATTACK_ONE_RIGHT);
    else if (!twoHand)
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_SWORD);
    else
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_TWO_HAND_SWORD);
}

void SetSmallMountBasicAttackPose(CHARACTER* c)
{
    if (c->Weapon[0].Type >= MODEL_SPEAR && c->Weapon[0].Type < MODEL_DOUBLE_POLEAXE)
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_SPEAR);
    else if (c->Weapon[0].Type >= MODEL_DOUBLE_POLEAXE && c->Weapon[0].Type < MODEL_SPEAR + MAX_ITEM_INDEX)
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_SCYTHE);
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_BOW)
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_BOW);
    else if (gCharacterManager.GetEquipedBowType(c) == BOWTYPE_CROSSBOW)
        SetAction(&c->Object, PLAYER_ATTACK_RIDE_CROSSBOW);
    else
        SetSmallMountMeleeAttackPose(c);
}

void SetGroundSwordAttackPose(CHARACTER* c)
{
    if (!ItemAttribute[c->Weapon[0].Type - MODEL_ITEM].TwoHand)
    {
        if (c->Weapon[1].Type >= MODEL_SWORD && c->Weapon[1].Type < MODEL_MACE + MAX_ITEM_INDEX)
        {
            switch (c->SwordCount % 4)
            {
                case 0: SetAction(&c->Object, PLAYER_ATTACK_SWORD_RIGHT1); break;
                case 1: SetAction(&c->Object, PLAYER_ATTACK_SWORD_LEFT1); break;
                case 2: SetAction(&c->Object, PLAYER_ATTACK_SWORD_RIGHT1 + 1); break;
                case 3: SetAction(&c->Object, PLAYER_ATTACK_SWORD_LEFT1 + 1); break;
            }
        }
        else
        {
            SetAction(&c->Object, PLAYER_ATTACK_SWORD_RIGHT1 + c->SwordCount % 2);
        }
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
        return;
    }
    if (c->Weapon[0].Type >= MODEL_SWORD && c->Weapon[0].Type < MODEL_MACE + MAX_ITEM_INDEX)
        SetGroundSwordAttackPose(c);
    else if (c->Weapon[1].Type >= MODEL_SWORD && c->Weapon[1].Type < MODEL_MACE + MAX_ITEM_INDEX)
        SetAction(&c->Object, PLAYER_ATTACK_SWORD_LEFT1 + rand() % 2);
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

size_t g_LastActiveCharacterCount = 0;
bool g_LastAnimationWasParallel = false;
extern bool g_bDisableAnimationTaskPool;

namespace
{
using Engine::Characters::FrameEntry;
using Render::Skeletal::Pose::PreparedPose;

Engine::Characters::FrameRoster<MAX_CHARACTERS_CLIENT> frameRoster;
CHARACTER* lastRoster = nullptr;

struct CharacterPoseJob
{
    OBJECT* object;
    PreparedPose* prepared;
};

std::array<PreparedPose, MAX_CHARACTERS_CLIENT> characterPreparedPoses{};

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

bool CharacterPoseWorthPrecomputing(const OBJECT& object, const ICamera* camera)
{
    if (!object.Live || !object.Visible || !object.BoneTransform || object.Type < 0 || object.Type >= MAX_MODELS)
        return false;
    if (!camera)
        return true;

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
    if (!Models)
        return;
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
    {
        for (std::size_t index = 0; index < batch.count; ++index)
            EvaluateCharacterPose(batch.jobs.data(), index);
    }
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

void MoveCharacterClient(CHARACTER* character)
{
    if (character && character->Object.Live)
        AdvanceLiveCharacter(*character, CharacterInGroundFrustum(character->Object));
}

void MoveCharactersClient()
{
    for (int cell = 0; cell < TERRAIN_SIZE * TERRAIN_SIZE; ++cell)
    {
        if (TerrainWall[cell] & TW_CHARACTER)
            TerrainWall[cell] -= TW_CHARACTER;
    }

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

void UpdateCharactersAnimationParallel(std::span<CHARACTER> characters)
{
    PoseBatch batch;
    std::memcpy(batch.callerPlacement, ParentMatrix, sizeof(ParentMatrix));
    const bool gameplayRoster = characters.data() == CharactersClient;
    if (gameplayRoster)
    {
        for (std::size_t slot = characters.size(); slot < characterPreparedPoses.size(); ++slot)
            characterPreparedPoses[slot].model = nullptr;
    }
    for (std::size_t index = 0; index < characters.size(); ++index)
    {
        auto* pose = gameplayRoster && index < characterPreparedPoses.size() ? &characterPreparedPoses[index] : nullptr;
        QueueCharacterPose(batch, characters[index].Object, pose);
    }
    RunCharacterPoses(batch);
}

void WaitCharactersAnimation()
{
    // Character pose workers join inside RunCharacterPoses before visual simulation or rendering executes.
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

        Engine::Characters::EnsureCharacterPoseEvaluated(&object, entry.slot);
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
