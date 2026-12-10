// Purpose: exercise real bitmap references and Crywolf state changes at headless I/O boundaries.
// Entry points: the production map asset loader, release and occupation transition.
// Invariant: no game assets, OpenGL context, packets or online targets are used.
#include "stdafx.h"
#include "doctest.h"
#include "WorldLifecycleTestBackend.h"

#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Textures/ZzzTexture.h"
#include "World/MapInfra/WorldAssetManifest.h"
#include "World/MapInfra/MapManager.h"
#include "World/GameMaps/GMCrywolf1st.h"
#include "World/GameMaps/CrywolfState.h"
#include <array>

namespace
{
using namespace World::Maps::Assets;
using namespace World::Maps::TestBackend;
constexpr std::array<GLuint, 4> WeatherSlots{BITMAP_SHINES, BITMAP_LEAF1, BITMAP_LEAF2, BITMAP_RAIN};

struct WorldFixture
{
    const int oldWorld = gMapManager.WorldActive;
    WorldFixture()
    {
        ReleaseWorldWeatherAssets();
        Bitmaps.UnloadAllImages();
        Reset();
    }
    ~WorldFixture()
    {
        ReleaseWorldWeatherAssets();
        Bitmaps.UnloadAllImages();
        gMapManager.WorldActive = oldWorld;
    }
};

void LoadWeather(int world, const wchar_t* name)
{
    gMapManager.WorldActive = world;
    LoadWorldShineTexture();
    LoadWorldTileAssets(gMapManager, name, world);
}

void CheckWeatherRefs(unsigned expected)
{
    for (auto slot : WeatherSlots)
    {
        const auto* bitmap = Bitmaps.FindTexture(slot);
        REQUIRE(bitmap);
        CHECK(bitmap->Ref == expected);
    }
}
}

TEST_CASE("world weather owns one reference and releases only its own successful loads")
{
    const WorldFixture fixture;
    REQUIRE(LoadBitmap(L"Object8\\light01.jpg", BITMAP_SHINES, GL_LINEAR, GL_REPEAT));
    REQUIRE(LoadBitmap(L"World1\\leaf01.tga", BITMAP_LEAF1));
    REQUIRE(LoadBitmap(L"World1\\leaf02.jpg", BITMAP_LEAF2));
    REQUIRE(LoadBitmap(L"World1\\rain01.tga", BITMAP_RAIN));
    for (int visit = 0; visit < 4; ++visit)
    {
        LoadWeather(WD_0LORENCIA, L"World1");
        LoadWeather(WD_0LORENCIA, L"World1");
        CheckWeatherRefs(2);
        ReleaseWorldWeatherAssets();
        CheckWeatherRefs(1);
        ReleaseWorldWeatherAssets();
        CheckWeatherRefs(1);
    }
}

TEST_CASE("world leaf selection loads its authored file exactly once per load")
{
    const WorldFixture fixture;
    for (const auto world : {WD_0LORENCIA, WD_1DUNGEON, WD_3NORIA, WD_63PK_FIELD})
    {
        bitmapLoads.clear();
        LoadWeather(world, L"WorldFixture");
        const bool tga = world != WD_1DUNGEON;
        const auto expected = tga ? L"WorldFixture\\leaf01.tga" : L"WorldFixture\\leaf01.jpg";
        CHECK(std::count(bitmapLoads.begin(), bitmapLoads.end(), expected) == 1);
        const auto other = tga ? L"WorldFixture\\leaf01.jpg" : L"WorldFixture\\leaf01.tga";
        CHECK(std::count(bitmapLoads.begin(), bitmapLoads.end(), other) == 0);
        CheckWeatherRefs(1);
        ReleaseWorldWeatherAssets();
        for (auto slot : WeatherSlots)
            CHECK(Bitmaps.FindTexture(slot) == nullptr);
        Bitmaps.UnloadAllImages();
    }
}

TEST_CASE("weather retry after unavailable art or complete cache reset reacquires exactly one reference")
{
    const WorldFixture fixture;
    failFirstLeaf = true;
    LoadWeather(WD_0LORENCIA, L"World1");
    CHECK(Bitmaps.FindTexture(BITMAP_LEAF1) == nullptr);
    failFirstLeaf = false;
    LoadWeather(WD_0LORENCIA, L"World1");
    CheckWeatherRefs(1);
    Bitmaps.UnloadAllImages();
    LoadWeather(WD_0LORENCIA, L"World1");
    CheckWeatherRefs(1);
    ReleaseWorldWeatherAssets();
    for (auto slot : WeatherSlots)
        CHECK(Bitmaps.FindTexture(slot) == nullptr);
}

TEST_CASE("Crywolf keeps the three authored occupation terrain mappings")
{
    const WorldFixture fixture;
    gMapManager.WorldActive = WD_34CRYWOLF_1ST;
    m_OccupationState = CRYWOLF_OCCUPATION_STATE_WAR;
    m_CrywolfState = CRYWOLF_STATE_NONE;
    const wchar_t* lights[]{L"World35\\TerrainLight.jpg", L"World35\\TerrainLight1.jpg", L"World35\\TerrainLight2.jpg"};
    const wchar_t* attrs[]{L"Data\\World35\\EncTerrain35.att", L"Data\\World35\\EncTerrain351.att",
                           L"Data\\World35\\EncTerrain352.att"};
    for (BYTE state = CRYWOLF_OCCUPATION_STATE_PEACE; state <= CRYWOLF_OCCUPATION_STATE_WAR; ++state)
    {
        terrainLoads.clear();
        M34CryWolf1st::CheckCryWolf1stMVP(state, CRYWOLF_STATE_NONE);
        CHECK(m_OccupationState == state);
        REQUIRE(terrainLoads.size() == 2);
        CHECK(terrainLoads[0] == lights[state]);
        CHECK(terrainLoads[1] == attrs[state]);
    }
}

TEST_CASE("an unknown future Crywolf occupation leaves prior event and result state untouched")
{
    const WorldFixture fixture;
    m_OccupationState = CRYWOLF_OCCUPATION_STATE_PEACE;
    m_CrywolfState = CRYWOLF_STATE_NONE;
    View_Bal = true;
    Dark_Elf_Check = false;
    HeroScore[0] = 17;
    Suc_Or_Fail = -1;
    constexpr BYTE futureOccupation = CRYWOLF_OCCUPATION_STATE_WAR + 1;
    for (const BYTE stage : {CRYWOLF_STATE_START, CRYWOLF_STATE_END})
    {
        M34CryWolf1st::CheckCryWolf1stMVP(futureOccupation, stage);
        CHECK(m_OccupationState == CRYWOLF_OCCUPATION_STATE_PEACE);
        CHECK(m_CrywolfState == CRYWOLF_STATE_NONE);
        CHECK(View_Bal);
        CHECK_FALSE(Dark_Elf_Check);
        CHECK(HeroScore[0] == 17);
        CHECK(Suc_Or_Fail == -1);
        CHECK(terrainLoads.empty());
    }
}
