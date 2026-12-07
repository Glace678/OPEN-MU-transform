// Purpose: verify native map routing, warp reset and a render-only Raklion path.
// Entry points: full-client dojo tests using synthetic objects and empty model data.
// Collaborators: MapProcess, Battle Castle, Kalima, Crywolf and Empire Guardian.
// Invariant: no map assets, network or real game login are needed.
#include "stdafx.h"
#include "doctest.h"

#include <array>
#include <cstdlib>
#include <memory>

#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/ZzzBMD.h"
#include "World/MapInfra/w_MapHeaders.h"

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
