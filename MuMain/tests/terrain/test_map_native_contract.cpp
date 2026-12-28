// Purpose: verify native map routing, warp reset and a render-only Raklion path.
// Entry points: full-client dojo tests using synthetic objects and empty model data.
// Collaborators: MapProcess, Battle Castle, Kalima, Crywolf and Empire Guardian.
// Invariant: no map assets, network or real game login are needed.
#include "stdafx.h"
#include "doctest.h"

#include <array>
#include <cstdlib>
#include <memory>

#include "Render/Core/GlobalUBO.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/TerrainLighting.h"
#include "Render/Terrain/TerrainPipelineParts.h"
#include "Render/Terrain/TerrainVisibilityRuntime.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include <vector>
#include "World/MapInfra/w_MapHeaders.h"
#include "World/GameMaps/BattleCastleRuntime.h"
#include "Engine/Object/WorldObjectModelPasses.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Combat/SkillExecution.h"

namespace
{
class RoutingProbe final : public BaseMap
{
public:
    bool CreateObject(OBJECT*) override
    {
        ++objects;
        return true;
    }

    CHARACTER* CreateMonster(int, int, int, int) override
    {
        ++monsters;
        return &monster;
    }

    void ResetMapRuntimeState() override { ++resets; }

    CHARACTER monster{};
    int objects = 0;
    int monsters = 0;
    int resets = 0;
};

struct ClientWorldFixture
{
    const int previousWorld = gMapManager.WorldActive;
    const double previousTime = WorldTime;
    MapProcessPtr previousRegistry = std::exchange(g_MapProcess, MapProcess::Make());

    ~ClientWorldFixture()
    {
        g_MapProcess = std::move(previousRegistry);
        gMapManager.WorldActive = previousWorld;
        WorldTime = previousTime;
    }
};

struct VisualState
{
    float frame;
    float alpha;
    float timer;
    int action;
    int ai;

    bool operator==(const VisualState&) const = default;
};

VisualState Snapshot(const OBJECT& object)
{
    return {object.AnimationFrame, object.Alpha, object.Timer, object.CurrentAction, object.AI};
}

template <class Item>
std::size_t LiveCount(const Item* pool, std::size_t capacity)
{
    return static_cast<std::size_t>(std::count_if(pool, pool + capacity, [](const Item& entry) { return entry.Live; }));
}

std::array<std::size_t, 3> EffectPopulation()
{
    return {LiveCount(Effects, MAX_EFFECTS), LiveCount(Particles, MAX_PARTICLES), LiveCount(Joints, MAX_JOINTS)};
}

VisualState DrawRaklionProps(int drawCount, int& randomTail)
{
    OBJECT statue{};
    statue.Type = 19;
    statue.AnimationFrame = 20.0f;
    statue.Alpha = 0.6f;
    statue.Timer = 10.0f;
    statue.CurrentAction = 0;
    statue.AI = 23;
    OBJECT fire{};
    fire.Type = 70;
    OBJECT portal{};
    portal.Type = MODEL_WARP;
    WorldTime = 400.0;
    BMD model;
    std::srand(37);
    const auto before = EffectPopulation();
    const auto lightBefore = std::to_array(model.BodyLight);
    for (int i = 0; i < drawCount; ++i)
    {
        REQUIRE(TheMapProcess().RenderObjectMesh(&statue, &model));
        REQUIRE(TheMapProcess().RenderObjectVisual(&fire, &model));
        REQUIRE(TheMapProcess().RenderObjectMesh(&portal, &model));
    }
    CHECK(EffectPopulation() == before);
    CHECK(std::to_array(model.BodyLight) == lightBefore);
    randomTail = std::rand();
    return Snapshot(statue);
}
}

TEST_CASE("MapProcess creation is isolated to the active world and releases all aliases")
{
    const ClientWorldFixture fixture;
    auto first = std::make_shared<RoutingProbe>();
    auto second = std::make_shared<RoutingProbe>();
    first->AddMapIndex(WD_0LORENCIA);
    second->AddMapIndex(WD_1DUNGEON);
    second->AddMapIndex(WD_2DEVIAS);
    TheMapProcess().Register(first);
    TheMapProcess().Register(second);

    OBJECT object{};
    for (const auto world : {WD_1DUNGEON, WD_2DEVIAS})
    {
        gMapManager.WorldActive = world;
        CHECK(TheMapProcess().CreateObject(&object));
        CHECK(TheMapProcess().CreateMonster(1, 100, 101, 0) == &second->monster);
    }
    CHECK(first->objects == 0);
    CHECK(first->monsters == 0);
    CHECK(second->objects == 2);
    CHECK(second->monsters == 2);
    TheMapProcess().ResetMapRuntimeState();
    CHECK(first->resets == 1);
    CHECK(second->resets == 1);

    TheMapProcess().UnRegister(WD_1DUNGEON);
    CHECK_FALSE(TheMapProcess().CreateObject(&object));
    CHECK(TheMapProcess().CreateMonster(1, 100, 101, 0) == nullptr);
    gMapManager.WorldActive = NUM_WD;
    CHECK_FALSE(TheMapProcess().CreateObject(&object));
    CHECK(TheMapProcess().CreateMonster(1, 100, 101, 0) == nullptr);
}

TEST_CASE("map runtime reset releases Kalima water and resets siege, Crywolf and Empire state")
{
    const ClientWorldFixture fixture;
    for (int warp = 0; warp < 3; ++warp)
    {
        gMapManager.WorldActive = -1;
        battleCastle::SetBattleCastleStart(true);
        REQUIRE(battleCastle::IsBattleCastleStart());
        gMapManager.WorldActive = WD_24HELLAS;
        REQUIRE(CreateWaterTerrain(WD_24HELLAS));
        REQUIRE(IsWaterTerrain());
        m_AltarState[3] = 5;
        m_StatueHP = 99;
        View_Bal = true;
        g_EmpireGuardian4.SetWeather(GMEmpireGuardian1::WEATHER_STORM);
        REQUIRE(g_EmpireGuardian1.GetWeather() == GMEmpireGuardian1::WEATHER_STORM);

        gMapManager.WorldActive = WD_57ICECITY;
        TheMapProcess().ResetMapRuntimeState();
        CHECK_FALSE(battleCastle::IsBattleCastleStart());
        CHECK_FALSE(IsWaterTerrain());
        CHECK(m_AltarState[3] == 2);
        CHECK(m_StatueHP == 0);
        CHECK_FALSE(View_Bal);
        CHECK(g_EmpireGuardian1.GetWeather() == GMEmpireGuardian1::WEATHER_SUN);
    }
}

TEST_CASE("Raklion statue and fire draw leave simulation, effects and C RNG unchanged")
{
    const ClientWorldFixture fixture;
    gMapManager.WorldActive = WD_57ICECITY;
    int baselineRandom = 0;
    const auto baseline = DrawRaklionProps(0, baselineRandom);
    for (const int passes : {1, 10})
    {
        int randomTail = 0;
        CHECK(DrawRaklionProps(passes, randomTail) == baseline);
        CHECK(randomTail == baselineRandom);
    }
}


TEST_CASE("Kalima Warcraft animation emits from movement rather than creature drawing")
{
    const ClientWorldFixture fixture;
    gMapManager.WorldActive = WD_24HELLAS;
    CHARACTER creature{};
    auto& object = creature.Object;
    object.Type = MODEL_WARCRAFT;
    object.CurrentAction = 1;
    object.LifeTime = 0.0f;
    BMD model;
    WorldTime = 400.0;

    const auto before = EffectPopulation();
    for (int i = 0; i < 10; ++i)
        REQUIRE(RenderHellasMonsterVisual(&creature, &object, &model));
    CHECK(object.LifeTime == 0.0f);
    CHECK(EffectPopulation() == before);

    REQUIRE(MoveHellasMonsterVisual(&object, &model));
    REQUIRE(MoveHellasMonsterVisual(&object, &model));
    CHECK(object.LifeTime == 1.0f);

    WorldTime = 440.0;
    REQUIRE(MoveHellasMonsterVisual(&object, &model));
    CHECK(object.LifeTime == 2.0f);
    TheMapProcess().ResetMapRuntimeState();
}


TEST_CASE("Kalima Kundun mesh does not consume a pending simulation phase")
{
    const ClientWorldFixture fixture;
    gMapManager.WorldActive = WD_24HELLAS;
    TheMapProcess().ResetMapRuntimeState();
    OBJECT object{};
    object.Type = MODEL_ILLUSION_OF_KUNDUN;
    object.CurrentAction = MONSTER01_DIE;
    object.AnimationFrame = 15.0f;
    object.LifeTime = 90.0f;
    object.Alpha = 0.7f;
    WorldTime = 400.0;
    BMD model;
    const auto before = EffectPopulation();
    const auto snapshot = Snapshot(object);
    const auto light = std::to_array(model.BodyLight);
    std::srand(37);
    const int randomBefore = std::rand();

    for (const int count : {0, 1, 10})
    {
        std::srand(37);
        for (int i = 0; i < count; ++i)
            REQUIRE(RenderHellasMonsterObjectMesh(&object, &model));
        CHECK(object.LifeTime == 90.0f);
        CHECK(Snapshot(object) == snapshot);
        CHECK(std::to_array(model.BodyLight) == light);
        CHECK(EffectPopulation() == before);
        CHECK(std::rand() == randomBefore);
    }
}

TEST_CASE("CreateLodBuffer selects all three levels on real periodic height grids")
{
    constexpr int cells = TERRAIN_SIZE * TERRAIN_SIZE;
    const std::vector<float> saved(BackTerrainHeight, BackTerrainHeight + cells);
    const bool low = DetailLowEnable;
    std::fill_n(BackTerrainHeight, cells, 0.f);
    for (int y = 0; y < TERRAIN_SIZE; ++y)
        for (int x : {9, 11, 17, 19})
            BackTerrainHeight[y * TERRAIN_SIZE + x] = x < 16 ? 40.f : 120.f;
    DetailLowEnable = false;
    CreateLodBuffer();
    CHECK(LodBuffer[0] == 4);
    CHECK(LodBuffer[2] == 2);
    CHECK(LodBuffer[4] == 1);
    CHECK(LodBuffer[64 * 64 - 1] == 4);
    DetailLowEnable = true;
    CreateLodBuffer();
    CHECK(std::all_of(LodBuffer, LodBuffer + 64 * 64, [](char level) { return level == 4; }));
    DetailLowEnable = low;
    std::copy(saved.begin(), saved.end(), BackTerrainHeight);
    CreateLodBuffer();
}

TEST_CASE("full-world fallback includes both edges of the final four-by-four terrain tile")
{
    const std::array<int, 4> saved{FrustrumBoundMinX, FrustrumBoundMinY, FrustrumBoundMaxX, FrustrumBoundMaxY};
    ResetFrustrumBoundsFullTerrain();
    CHECK(FrustrumBoundMinX == 0);
    CHECK(FrustrumBoundMinY == 0);
    for (int offset = 0; offset < 4; ++offset)
    {
        CHECK(FrustrumBoundMaxX + offset == 252 + offset);
        CHECK(FrustrumBoundMaxY + offset == 252 + offset);
    }
    FrustrumBoundMinX = saved[0];
    FrustrumBoundMinY = saved[1];
    FrustrumBoundMaxX = saved[2];
    FrustrumBoundMaxY = saved[3];
}

TEST_CASE("siege fortifications reflect both sides of the real castle state transition")
{
    const ClientWorldFixture fixture;
    gMapManager.WorldActive = -1;
    const bool initial = battleCastle::IsBattleCastleStart();
    OBJECT fortification;
    for (bool active : {false, true, false})
    {
        battleCastle::SetBattleCastleStart(active);
        battleCastle::detail::ApplyFortificationMesh(fortification);
        CHECK(fortification.HiddenMesh == (active ? -1 : -2));
    }
    battleCastle::SetBattleCastleStart(initial);
}

TEST_CASE("Fred simulation advances a real cloth grid and all six authored eye bones")
{
    const ClientWorldFixture fixture;
    WorldTime = 0.0;
    BMD model;
    OBJECT owner;
    vec34_t bones[75]{};
    struct Reset
    {
        OBJECT& owner;
        BMD* previous;
        ~Reset() { DeleteCloth(nullptr, &owner); owner.BoneTransform = nullptr; Models = previous; }
    } reset{owner, Models};
    Models = &model;
    model.NumBones = 75;
    model.BodyScale = 1.f;
    Vector(0.f, 0.f, 0.f, model.BodyOrigin);
    owner.Type = 0;
    owner.Scale = 1.f;
    Vector(0.f, 0.f, 0.f, owner.Position);
    owner.BoneTransform = bones;
    for (int i = 0; i < 75; ++i)
    {
        bones[i][0][0] = bones[i][1][1] = bones[i][2][2] = 1.f;
        bones[i][0][3] = static_cast<float>(i);
    }
    WorldModel::AdvanceFred(&owner, &model);
    REQUIRE(owner.m_byNumCloth == 1);
    REQUIRE(owner.m_pCloth != nullptr);
    auto& cloth = *static_cast<CPhysicsCloth*>(owner.m_pCloth);
    REQUIRE(cloth.GetVerticesCount() == 5 * 12);
    CHECK(owner.EyeRight[0] == 14.f);
    CHECK(owner.EyeLeft[0] == 15.f);
    CHECK(owner.EyeRight2[0] == 71.f);
    CHECK(owner.EyeLeft2[0] == 72.f);
    CHECK(owner.EyeRight3[0] == 73.f);
    CHECK(owner.EyeLeft3[0] == 74.f);
    vec3_t before{}, after{}, velocity{};
    cloth.GetSimulationState(0, before, velocity);
    bones[10][0][3] += 12.f;
    WorldTime = 40.0;
    WorldModel::AdvanceFred(&owner, &model);
    REQUIRE(owner.m_pCloth == &cloth);
    cloth.GetSimulationState(0, after, velocity);
    CHECK(after[0] == before[0] + 12.f);
    CHECK(std::isfinite(after[2]));
    bones[10][0][3] += 6.f;
    WorldModel::AdvanceFred(&owner, &model);
    cloth.GetSimulationState(0, after, velocity);
    CHECK(after[0] == before[0] + 12.f);
}

TEST_CASE("promoted classes keep their real cast families and inclusive common-skill overlay")
{
    using namespace GameLogic::Combat;
    struct Row { CLASS_TYPE id; CastRoutes ordinary; };
    const std::array cases{
        Row{CLASS_GRANDMASTER, {false, false, false, true, false}},
        Row{CLASS_BLADEMASTER, {false, true, false, false, false}},
        Row{CLASS_HIGHELF, {true, false, false, false, false}},
        Row{CLASS_DUELMASTER, {false, true, false, true, false}},
        Row{CLASS_LORDEMPEROR, {false, true, false, false, false}},
        Row{CLASS_DIMENSIONMASTER, {false, false, false, true, false}},
        Row{CLASS_TEMPLENIGHT, {false, false, true, false, false}},
    };
    for (const Row& row : cases)
    {
        CAPTURE(static_cast<int>(row.id));
        const int baseClass = gCharacterManager.GetBaseClass(row.id);
        for (int skill : {int(AT_SKILL_STUN) - 1, int(AT_SKILL_STUN),
                          int(AT_SKILL_REMOVAL_BUFF), int(AT_SKILL_REMOVAL_BUFF) + 1})
        {
            auto expected = row.ordinary;
            expected.common = skill == AT_SKILL_STUN || skill == AT_SKILL_REMOVAL_BUFF;
            CHECK(ResolveCastRoutes(baseClass, static_cast<ActionSkillType>(skill)) == expected);
        }
    }
}

TEST_CASE("two Freds sharing one model keep their own translated scaled eyes and pinned cloth")
{
    const ClientWorldFixture fixture;
    WorldTime = 0.0;
    BMD model;
    OBJECT first, other;
    vec34_t firstBones[75]{}, otherBones[75]{};
    struct Restore
    {
        BMD* previous;
        OBJECT& first;
        OBJECT& other;
        ~Restore()
        {
            for (auto* actor : {&first, &other})
            {
                DeleteCloth(nullptr, actor);
                actor->BoneTransform = nullptr;
            }
            Models = previous;
        }
    } restore{Models, first, other};
    Models = &model;
    model.NumBones = 75;
    model.BodyScale = 6.f;
    Vector(900.f, -800.f, 700.f, model.BodyOrigin);
    first.BoneTransform = firstBones;
    other.BoneTransform = otherBones;
    Vector(100.f, -50.f, 25.f, first.Position);
    Vector(-200.f, 70.f, 120.f, other.Position);
    first.Scale = 2.f;
    other.Scale = 0.5f;
    for (auto* actor : {&first, &other})
    {
        actor->Type = 0;
        for (int bone = 0; bone < 75; ++bone)
        {
            auto& pose = actor->BoneTransform[bone];
            pose[0][0] = pose[1][1] = pose[2][2] = 1.f;
            pose[0][3] = static_cast<float>(bone) + (actor == &first ? 0.f : 4.f);
        }
    }
    auto check = [&](OBJECT& actor)
    {
        WorldModel::AdvanceFred(&actor, &model);
        REQUIRE(actor.m_pCloth != nullptr);
        auto& cloth = *static_cast<CPhysicsCloth*>(actor.m_pCloth);
        REQUIRE(cloth.GetVerticesCount() == 60);
        vec3_t position{}, velocity{};
        cloth.GetSimulationState(0, position, velocity);
        CHECK(position[0] == actor.Position[0] + actor.Scale * actor.BoneTransform[10][0][3]);
        CHECK(actor.EyeRight[0] == actor.Position[0] + actor.Scale * actor.BoneTransform[14][0][3]);
        CHECK(actor.EyeLeft2[1] == actor.Position[1]);
        CHECK(actor.EyeLeft3[2] == actor.Position[2]);
        CHECK(model.BodyScale == 6.f);
        CHECK(model.BodyOrigin[0] == 900.f);
        CHECK(model.BodyOrigin[1] == -800.f);
        CHECK(model.BodyOrigin[2] == 700.f);
    };
    check(first);
    check(other);
    WorldTime = 40.0;
    firstBones[10][0][3] += 8.f;
    otherBones[10][0][3] -= 4.f;
    check(other);
    check(first);
}

TEST_CASE("RenderTerrain picking skips light upload state while preserving CPU tile selection")
{
    const ClientWorldFixture fixture;
    const int                savedBufIdx     = g_TerrainLightBufIdx;
    const bool               savedSelectFlag = SelectFlag;
    const float              savedSelectXF   = SelectXF;
    const float              savedSelectYF   = SelectYF;
    std::array<float, 16>    savedProj{};
    std::array<float, 16>    savedView{};
    std::copy_n(GlobalUBO::Instance().GetProj(), 16, savedProj.begin());
    std::copy_n(GlobalUBO::Instance().GetView(), 16, savedView.begin());

    struct PickingGuard
    {
        int                   bufIdx;
        bool                  selectFlag;
        float                 selectXF;
        float                 selectYF;
        std::array<float, 16> proj;
        std::array<float, 16> view;
        ~PickingGuard()
        {
            Render::Terrain::VisibilityRuntime::EndLightUpload();
            g_TerrainLightBufIdx = bufIdx;
            SelectFlag           = selectFlag;
            SelectXF             = selectXF;
            SelectYF             = selectYF;
            GlobalUBO::Instance().SetProj(proj.data());
            GlobalUBO::Instance().SetView(view.data());
            Render::Terrain::VisibilityRuntime::UpdateRenderFrustum();
        }
    } guard{savedBufIdx, savedSelectFlag, savedSelectXF, savedSelectYF, savedProj, savedView};

    // Frame only chunk (0, 0) in world space [0, 400] x [0, 400], leaving chunk (12, 12) off-screen.
    GlobalUBO::Instance().SetOrtho(0.f, 400.f, 0.f, 400.f, -500.f, 500.f);
    Render::Terrain::VisibilityRuntime::InvalidateAll();
    Render::Terrain::VisibilityRuntime::UpdateRenderFrustum();

    // Seed flat walkable height on tile (1, 1) and aim the picking ray straight down its center.
    for (int y = 0; y <= 2; ++y)
    {
        for (int x = 0; x <= 2; ++x)
        {
            const int idx           = TERRAIN_INDEX(x, y);
            BackTerrainHeight[idx]  = 0.f;
            TerrainWall[idx]        = 0;
        }
    }
    Vector(160.f, 125.f, 200.f, MousePosition);
    Vector(160.f, 125.f, -200.f, MouseTarget);

    // Mark an off-screen chunk dirty in both light buffers and enable filtered light upload mode.
    g_TerrainLightBufIdx = 0;
    Render::Terrain::Lighting::PendingLight(0).Mark(200, 200, 4);
    Render::Terrain::Lighting::PendingLight(1).Mark(200, 200, 4);
    Render::Terrain::VisibilityRuntime::BeginLightUpload(true);
    REQUIRE_FALSE(TerrainLightChunkMayDraw(12, 12));

    RenderTerrain(true);

    // CPU picking must still select tile (1, 1).
    CHECK(SelectFlag);
    CHECK(SelectXF == doctest::Approx(1.f));
    CHECK(SelectYF == doctest::Approx(1.f));

    // Picking must not flip g_TerrainLightBufIdx, reset BeginLightUpload filtering, or flush off-screen chunks.
    CHECK(g_TerrainLightBufIdx == 0);
    CHECK_FALSE(TerrainLightChunkMayDraw(12, 12));
    for (int buf = 0; buf < 2; ++buf)
    {
        int pendingVertices = 0;
        Render::Terrain::Lighting::PendingLight(buf).Consume(
            [](int cx, int cy) { return cx == 12 && cy == 12; },
            [&](int, int count) { pendingVertices += count; });
        CHECK(pendingVertices >= 4);
    }
}
