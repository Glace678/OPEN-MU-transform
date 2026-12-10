// Purpose: count global Raklion update opportunities at the real world-frame entry point.
// Entry points: MoveObject and RunWorldAmbient linked to the native client.
// Invariant: only the RNG decision boundary is replaced; object count never drives a global tick.
#include "stdafx.h"
#include "doctest.h"
#include "Engine/Object/WorldObjectSceneUpdate.h"
#include "Engine/Object/ZzzObject.h"
#include <array>
#include "Render/Effects/EffectStep.h"
#include "World/MapInfra/w_MapHeaders.h"

namespace
{
int randomChecks = 0;

struct RaklionWorldFixture
{
    int world = gMapManager.WorldActive;
    EGameScene scene = SceneFlag;
    double time = WorldTime;
    float frameScale = FPS_ANIMATION_FACTOR;
    MapProcessPtr registry = std::exchange(g_MapProcess, MapProcess::Make());
    std::array<OBJECT_BLOCK, 256> blocks;

    RaklionWorldFixture()
    {
        std::copy_n(ObjectBlock, blocks.size(), blocks.begin());
        std::fill_n(ObjectBlock, blocks.size(), OBJECT_BLOCK{});
    }

    ~RaklionWorldFixture()
    {
        std::copy(blocks.begin(), blocks.end(), ObjectBlock);
        g_MapProcess = std::move(registry);
        gMapManager.WorldActive = world;
        SceneFlag = scene;
        WorldTime = time;
        FPS_ANIMATION_FACTOR = frameScale;
        ++Render::Effects::Step::mapGeneration;
    }
};
}

// GNU ld's wrap is local to this test executable, never to the client or production library.
extern "C" bool __wrap__Z14rand_fps_checki(int)
{
    ++randomChecks;
    return false;
}

TEST_CASE("Raklion world effects step once at 25 Hz independently of prop count and stop outside Raklion")
{
    const RaklionWorldFixture fixture;
    for (const int world : {WD_57ICECITY, WD_58ICECITY_BOSS})
    {
        for (const int objectCount : {0, 1, 10, 100})
        {
            gMapManager.WorldActive = world;
            WorldTime = 0.;
            FPS_ANIMATION_FACTOR = 1.f;
            ++Render::Effects::Step::mapGeneration;
            g_Raklion.ResetMapRuntimeState();
            g_Raklion.SetState(SEASON4A::CGM_Raklion::RAKLION_STATE_NOTIFY_1, 0);
            RunWorldAmbient();
            const int before = randomChecks;
            OBJECT object{};
            for (int i = 0; i < objectCount; ++i)
                g_Raklion.MoveObject(&object);
            CHECK(randomChecks == before);
            WorldTime = 40.;
            RunWorldAmbient();
            CHECK(randomChecks == before + 1);
            RunWorldAmbient();
            CHECK(randomChecks == before + 1);
            WorldTime = 80.;
            RunWorldAmbient();
            CHECK(randomChecks == before + 2);
            gMapManager.WorldActive = WD_0LORENCIA;
            WorldTime = 120.;
            RunWorldAmbient();
            WorldTime = 160.;
            RunWorldAmbient();
            CHECK(randomChecks == before + 2);
            gMapManager.WorldActive = WD_65DOPPLEGANGER1;
            WorldTime = 200.;
            RunWorldAmbient();
            WorldTime = 240.;
            RunWorldAmbient();
            CHECK(randomChecks == before + 2);
        }
    }
}
