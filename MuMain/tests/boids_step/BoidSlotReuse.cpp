// 职责：回归验证坐骑、群落与鱼类复用槽位的状态重置以及 StepBoid 越界保护。
// 不变量：复用生产入口与全局槽位数组，结束后清理事件标志和模型动作指针，不遗留悬空状态。
#include "stdafx.h"
#include "Engine/AI/GOBoidInternal.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneConstants.h"
#include "World/MapInfra/MapManager.h"

#include <algorithm>
#include <array>
#include <cmath>

extern EGameScene SceneFlag;
extern WORD TerrainWall[TERRAIN_SIZE * TERRAIN_SIZE];
extern float BackTerrainHeight[TERRAIN_SIZE * TERRAIN_SIZE];

namespace
{
constexpr double baseTimeMs = 1000.0;
constexpr double stepIntervalMs = 40.0;

void PrepareHeroAndTerrain(int worldId)
{
    SceneFlag = MAIN_SCENE;
    gMapManager.WorldActive = worldId;
    Hero->Object.Initialize();
    Hero->Object.Live = true;
    Hero->Object.Type = MODEL_PLAYER;
    Hero->Object.Kind = KIND_PLAYER;
    Hero->SafeZone = false;
    Vector(6000.f, 6000.f, 100.f, Hero->Object.Position);
    std::fill(std::begin(TerrainWall), std::end(TerrainWall), static_cast<WORD>(0));
    std::fill(std::begin(BackTerrainHeight), std::end(BackTerrainHeight), 0.f);
}

bool VerifyMountSlotReuse()
{
    PrepareHeroAndTerrain(WD_0LORENCIA);
    Action_t impAction{};
    impAction.NumAnimationKeys = 10;
    impAction.Loop = true;

    Action_t* const savedActions = Models[MODEL_IMP].Actions;
    const short savedNumActions = Models[MODEL_IMP].NumActions;
    Models[MODEL_IMP].Actions = &impAction;
    Models[MODEL_IMP].NumActions = 1;

    OBJECT& mountSlot = Mounts[0];
    mountSlot.Initialize();
    mountSlot.Live = false;
    mountSlot.Type = MODEL_DARK_HORSE;
    mountSlot.CurrentAction = 6;
    mountSlot.PriorAction = 6;
    mountSlot.WeaponLevel = 15;
    Vector(4.0f, -18.5f, 2.0f, mountSlot.Direction);
    mountSlot.LastHorseWaveEffect = 50000.0f;
    mountSlot.m_bRenderAfterCharacter = true;

    const bool createFailed = CreateMountSub(MODEL_IMP, Hero->Object.Position, &Hero->Object, &mountSlot, 0, 0);
    const bool fieldsReset = !createFailed && mountSlot.Live && mountSlot.Type == MODEL_IMP &&
                             mountSlot.CurrentAction == 0 && mountSlot.PriorAction == 0 &&
                             mountSlot.WeaponLevel == 0 && mountSlot.Direction[0] == 0.0f &&
                             mountSlot.Direction[1] == 0.0f && mountSlot.Direction[2] == 0.0f &&
                             mountSlot.LastHorseWaveEffect == 0.0f && !mountSlot.m_bRenderAfterCharacter;

    FPS_ANIMATION_FACTOR = 1.0f;
    Models[MODEL_IMP].CurrentAction = mountSlot.CurrentAction;
    Models[MODEL_IMP].PlayAnimation(&mountSlot.AnimationFrame, &mountSlot.PriorAnimationFrame,
                                    &mountSlot.PriorAction, mountSlot.Velocity, mountSlot.Position, mountSlot.Angle);
    const bool animationAdvanced = mountSlot.AnimationFrame > 0.0f;

    Models[MODEL_IMP].Actions = savedActions;
    Models[MODEL_IMP].NumActions = savedNumActions;
    mountSlot.Live = false;
    return fieldsReset && animationAdvanced;
}

bool VerifyEventDragonSlotReuse()
{
    DeleteBoids();
    PrepareHeroAndTerrain(WD_0LORENCIA);

    std::array<Action_t, 8> dragonActions{};
    for (Action_t& action : dragonActions)
    {
        action.NumAnimationKeys = 10;
        action.Loop = true;
    }

    Action_t* const savedActions = Models[MODEL_DRAGON_].Actions;
    const short savedNumActions = Models[MODEL_DRAGON_].NumActions;
    Models[MODEL_DRAGON_].Actions = dragonActions.data();
    Models[MODEL_DRAGON_].NumActions = static_cast<short>(dragonActions.size());

    constexpr int lorenciaSlots = 5;
    for (int slot = 0; slot < lorenciaSlots; ++slot)
    {
        Boids[slot].Initialize();
        Boids[slot].Live = false;
        Boids[slot].Type = MODEL_MAP_TORNADO;
        Boids[slot].m_bRenderAfterCharacter = true;
        Boids[slot].HeadAngle[0] = 2.5f;
        Boids[slot].WeaponLevel = 7;
    }

    EnableEvent = 1;
    WorldTime = baseTimeMs;
    FPS_ANIMATION_FACTOR = 1.0f;
    MoveBoids();

    bool dragonResetVerified = false;
    constexpr int maxEventTicks = 2000;
    for (int tick = 1; tick <= maxEventTicks && !dragonResetVerified; ++tick)
    {
        WorldTime = baseTimeMs + tick * stepIntervalMs;
        MoveBoids();
        for (int slot = 0; slot < lorenciaSlots; ++slot)
        {
            const OBJECT& boid = Boids[slot];
            if (!boid.Live || boid.Type != MODEL_DRAGON_)
                continue;
            dragonResetVerified = !boid.m_bRenderAfterCharacter && boid.HeadAngle[0] == 0.0f && boid.WeaponLevel == 0;
            break;
        }
    }

    EnableEvent = 0;
    Models[MODEL_DRAGON_].Actions = savedActions;
    Models[MODEL_DRAGON_].NumActions = savedNumActions;
    DeleteBoids();
    return dragonResetVerified;
}

bool VerifyFishSlotReuse()
{
    DeleteBoids();
    PrepareHeroAndTerrain(WD_0LORENCIA);
    std::fill_n(TerrainMappingLayer1, TERRAIN_SIZE * TERRAIN_SIZE, static_cast<unsigned char>(5));

    constexpr int lorenciaFishSlots = 3;
    for (int slot = 0; slot < lorenciaFishSlots; ++slot)
    {
        Fishs[slot].Initialize();
        Fishs[slot].Live = false;
        Fishs[slot].Type = MODEL_SCOLPION;
        Fishs[slot].CurrentAction = 4;
        Fishs[slot].PriorAction = 4;
        Fishs[slot].AnimationFrame = 9.5f;
        Vector(42.0f, -17.0f, 3.0f, Fishs[slot].Direction);
        Fishs[slot].Timer = 12.5f;
        Fishs[slot].m_bRenderAfterCharacter = true;
        Fishs[slot].WeaponLevel = 9;
    }

    WorldTime = baseTimeMs;
    FPS_ANIMATION_FACTOR = 1.0f;
    MoveFishs();
    WorldTime = baseTimeMs + stepIntervalMs;
    MoveFishs();

    const OBJECT& fish = Fishs[0];
    const float deltaX = std::abs(fish.Position[0] - Hero->Object.Position[0]);
    const float deltaY = std::abs(fish.Position[1] - Hero->Object.Position[1]);
    const bool positionPreserved = deltaX <= 600.0f && deltaY <= 600.0f;
    const bool stateReset = fish.Live && fish.Type == MODEL_FISH01 && fish.CurrentAction == 0 &&
                            fish.Timer == 0.0f && !fish.m_bRenderAfterCharacter && fish.WeaponLevel == 0;

    std::fill_n(TerrainMappingLayer1, TERRAIN_SIZE * TERRAIN_SIZE, static_cast<unsigned char>(0));
    DeleteBoids();
    return positionPreserved && stateReset;
}

bool VerifyStepBoidBoundsGuards()
{
    DeleteBoids();
    EnableEvent = 0;
    PrepareHeroAndTerrain(WD_0LORENCIA);

    Boids[0].Initialize();
    Boids[0].Live = true;
    Boids[0].Type = -1;
    Boids[0].LifeTime = 50.0f;

    Boids[1].Initialize();
    Boids[1].Live = true;
    Boids[1].Type = MAX_MODELS;
    Boids[1].LifeTime = 50.0f;

    WorldTime = baseTimeMs;
    FPS_ANIMATION_FACTOR = 1.0f;
    MoveBoids();
    WorldTime = baseTimeMs + stepIntervalMs;
    MoveBoids();
    const bool invalidTypeSkipped = Boids[0].LifeTime == 50.0f && Boids[1].LifeTime == 50.0f;

    DeleteBoids();
    PrepareHeroAndTerrain(WD_51HOME_6TH_CHAR);

    Action_t singleAction{};
    singleAction.NumAnimationKeys = 10;
    singleAction.Loop = true;
    singleAction.PlaySpeed = 2.0f;

    Action_t* const savedBirdActions = Models[MODEL_BIRD01].Actions;
    const short savedBirdNumActions = Models[MODEL_BIRD01].NumActions;
    Action_t* const savedBatActions = Models[MODEL_BAT01].Actions;
    const short savedBatNumActions = Models[MODEL_BAT01].NumActions;

    Models[MODEL_BIRD01].Actions = nullptr;
    Models[MODEL_BIRD01].NumActions = 0;
    Models[MODEL_BAT01].Actions = &singleAction;
    Models[MODEL_BAT01].NumActions = 1;

    Boids[0].Initialize();
    Boids[0].Live = true;
    Boids[0].Type = MODEL_BIRD01;
    Boids[0].CurrentAction = 0;
    Boids[0].LifeTime = 10.0f;

    Boids[1].Initialize();
    Boids[1].Live = true;
    Boids[1].Type = MODEL_BAT01;
    Boids[1].CurrentAction = 5;
    Boids[1].LifeTime = 10.0f;

    WorldTime = baseTimeMs;
    MoveBoids();
    WorldTime = baseTimeMs + stepIntervalMs;
    MoveBoids();
    const bool invalidActionGuarded = Boids[0].LifeTime == 9.0f && Boids[1].LifeTime == 9.0f;

    Models[MODEL_BIRD01].Actions = savedBirdActions;
    Models[MODEL_BIRD01].NumActions = savedBirdNumActions;
    Models[MODEL_BAT01].Actions = savedBatActions;
    Models[MODEL_BAT01].NumActions = savedBatNumActions;
    DeleteBoids();
    return invalidTypeSkipped && invalidActionGuarded;
}
}  // namespace

bool VerifyBoidSlotReuse()
{
    return VerifyMountSlotReuse() && VerifyEventDragonSlotReuse() && VerifyFishSlotReuse() &&
           VerifyStepBoidBoundsGuards();
}
