// Purpose: verify GroundItemWorld clear, active-slot bitset scan, terrain query count, and gravity clamp.
// Entry points: doctest TEST_CASEs registered by ground_item_world_tests.
// Collaborators: real MuMain/src/source/Engine/Object/GroundItemWorld.cpp and minimal headless stubs.
// Invariant: no GPU, SDL, network, or commercial game assets are required.
#include "doctest.h"
#include "stdafx.h"

#include <array>
#include <vector>

ITEM_t            Items[MAX_ITEMS]{};
int               SelectedItem         = -1;
float             FPS_ANIMATION_FACTOR = 1.f;
double            WorldTime            = 0.0;
float             BoneScale            = 1.f;
int               EditFlag             = 0;
int               RandomTable[100]{};
vec34_t           BoneTransform[1]{};
static BMD        g_stubModels[MAX_MODELS]{};
BMD*              Models = g_stubModels;
static CHARACTER  g_stubHero{};
CHARACTER*        Hero = &g_stubHero;
static ICamera    g_stubCamera{};
ICamera*          g_Camera = &g_stubCamera;
CCharacterManager gCharacterManager{};
CMapManager       gMapManager{};
CDirection        g_Direction{};

CameraManager& CameraManager::Instance()
{
    static CameraManager instance;
    return instance;
}

#ifdef _EDITOR
extern "C" bool  DevEditor_ShouldShowItemCullSphere() { return false; }
extern "C" bool  DevEditor_ShouldShowItemPickBoxes() { return false; }
extern "C" float DevEditor_GetCullRadiusItem() { return 60.f; }
#endif

namespace
{
struct ProbeLog
{
    int              terrainHeightCalls = 0;
    float            fixedTerrainHeight = 100.f;
    bool             frustumVisible     = true;
    std::vector<int> terrainCallSlots;
    std::vector<int> rngCheckArgs;
    std::vector<int> frustumSlots;
    std::vector<int> renderedSlots;

    void Reset()
    {
        terrainHeightCalls = 0;
        fixedTerrainHeight = 100.f;
        frustumVisible     = true;
        terrainCallSlots.clear();
        rngCheckArgs.clear();
        frustumSlots.clear();
        renderedSlots.clear();
    }
};

ProbeLog g_probe{};

int SlotFromX(float x)
{
    return static_cast<int>(x);
}

ItemCreationParams MakeParams(int group, int number)
{
    ItemCreationParams params{};
    params.Group      = group;
    params.Number     = number;
    params.Level      = 1;
    params.Durability = 10;
    return params;
}

void SpawnItemAtSlot(int slotIndex, int group, int number, bool isFreshDrop)
{
    vec3_t pos{static_cast<float>(slotIndex), 50.f, 0.f};
    CreateItemDrop(&Items[slotIndex], MakeParams(group, number), pos, isFreshDrop);
}

void SpawnMoneyAtSlot(int slotIndex, int amount, bool isFreshDrop)
{
    vec3_t pos{static_cast<float>(slotIndex), 50.f, 0.f};
    CreateMoneyDrop(&Items[slotIndex], amount, pos, isFreshDrop);
}
}  // namespace

float RequestTerrainHeight(float x, float)
{
    ++g_probe.terrainHeightCalls;
    g_probe.terrainCallSlots.push_back(SlotFromX(x));
    return g_probe.fixedTerrainHeight;
}

void RequestTerrainLight(float, float, vec3_t light)
{
    Vector(1.f, 1.f, 1.f, light);
}

float GetWaterTerrain(float, float)
{
    return 0.f;
}

bool TestFrustrum(vec3_t position, float)
{
    g_probe.frustumSlots.push_back(SlotFromX(position[0]));
    return g_probe.frustumVisible;
}

bool rand_fps_check(int referenceFrames)
{
    g_probe.rngCheckArgs.push_back(referenceFrames);
    return false;
}

void PlayBuffer(int, OBJECT*) {}
void CreateEffect(int, vec3_t, vec3_t, vec3_t, int, OBJECT*, short) {}
void CreateParticle(int, vec3_t, vec3_t, vec3_t, int) {}
void g_CharacterClearBuff(OBJECT*) {}
bool Check_LuckyItem(int) { return false; }
void BodyLight(OBJECT*, BMD*) {}
void RenderDebugSphere(vec3_t, float, float, float, float) {}
void RenderDebugBox(vec3_t, float, float, float, float, float, float) {}

void RenderPartObject(OBJECT* o, int, void*, vec3_t, float, int, int, int, bool, bool, bool)
{
    g_probe.renderedSlots.push_back(SlotFromX(o->Position[0]));
}

TEST_CASE("GroundItemWorld - ClearItems resets SelectedItem, Visible, Live, and bitset")
{
    ClearItems();
    g_probe.Reset();

    SpawnItemAtSlot(7, 14, 0, false);
    SpawnMoneyAtSlot(500, 1000, false);
    Items[7].Object.Visible   = true;
    Items[500].Object.Visible = true;
    SelectedItem              = 7;

    ClearItems();

    CHECK(SelectedItem == -1);
    CHECK_FALSE(Items[7].Object.Live);
    CHECK_FALSE(Items[7].Object.Visible);
    CHECK_FALSE(Items[500].Object.Live);
    CHECK_FALSE(Items[500].Object.Visible);

    g_probe.Reset();
    MoveItems();
    RenderItems();

    CHECK(g_probe.terrainHeightCalls == 0);
    CHECK(g_probe.rngCheckArgs.empty());
    CHECK(g_probe.frustumSlots.empty());
    CHECK(g_probe.renderedSlots.empty());
}

TEST_CASE("GroundItemWorld - bitset iterates live slots in ascending order and preserves RNG parity")
{
    ClearItems();
    g_probe.Reset();

    // Populate slots across multiple 64-bit words in non-ascending order.
    const std::array<int, 6> insertOrder   = {999, 64, 0, 512, 63, 128};
    const std::vector<int>   expectedOrder = {0, 63, 64, 128, 512, 999};

    for (int slot : insertOrder)
    {
        if (slot == 512)
            SpawnMoneyAtSlot(slot, 250, false);
        else
            SpawnItemAtSlot(slot, 14, 0, false);
    }

    g_probe.Reset();
    MoveItems();

    CHECK(g_probe.terrainCallSlots == expectedOrder);
    REQUIRE(g_probe.rngCheckArgs.size() == expectedOrder.size());
    for (int arg : g_probe.rngCheckArgs)
        CHECK(arg == 1);

    RenderItems();
    CHECK(g_probe.frustumSlots == expectedOrder);
    CHECK(g_probe.renderedSlots == expectedOrder);
}

TEST_CASE("GroundItemWorld - lazy bit pruning after external Live clear and invalid CreateItemDrop")
{
    ClearItems();
    g_probe.Reset();

    SpawnItemAtSlot(10, 14, 0, false);
    SpawnItemAtSlot(64, 14, 0, false);
    SpawnItemAtSlot(128, 14, 0, false);
    SpawnItemAtSlot(900, 14, 0, false);

    // Simulate ReceiveDeleteItemViewport clearing Live directly outside GroundItemWorld.
    Items[64].Object.Live = false;

    g_probe.Reset();
    MoveItems();
    CHECK(g_probe.terrainCallSlots == std::vector<int>{10, 128, 900});

    // External clear before RenderItems should also prune lazily.
    Items[128].Object.Live = false;
    g_probe.Reset();
    RenderItems();
    CHECK(g_probe.frustumSlots == std::vector<int>{10, 900});
    CHECK(g_probe.renderedSlots == std::vector<int>{10, 900});

    // Invalid CreateItemDrop params on an active slot must deactivate and clear its bit.
    vec3_t pos{900.f, 50.f, 0.f};
    CreateItemDrop(&Items[900], MakeParams(MAX_ITEM_TYPE, 0), pos, false);
    CHECK_FALSE(Items[900].Object.Live);

    g_probe.Reset();
    MoveItems();
    RenderItems();
    CHECK(g_probe.terrainCallSlots == std::vector<int>{10});
    CHECK(g_probe.renderedSlots == std::vector<int>{10});
}

TEST_CASE("GroundItemWorld - single terrain height query per resting drop and clamped gravity")
{
    ClearItems();
    g_probe.Reset();
    g_probe.fixedTerrainHeight = 120.f;
    FPS_ANIMATION_FACTOR       = 1.f;

    // Group 0 = sword (+40 height offset), Group 14 = potion (base +30 offset).
    SpawnItemAtSlot(5, 0, 0, false);
    SpawnItemAtSlot(70, 14, 0, false);

    g_probe.Reset();
    g_probe.fixedTerrainHeight = 120.f;
    MoveItems();

    CHECK(g_probe.terrainHeightCalls == 2);
    CHECK(Items[5].Object.Position[2] == doctest::Approx(190.f));
    CHECK(Items[70].Object.Position[2] == doctest::Approx(150.f));
    CHECK(Items[5].Object.Gravity == doctest::Approx(0.f));
    CHECK(Items[70].Object.Gravity == doctest::Approx(0.f));

    // Repeated ticks must keep Gravity clamped at 0.f instead of decaying without bound.
    for (int tick = 0; tick < 50; ++tick)
        MoveItems();
    CHECK(Items[5].Object.Gravity == doctest::Approx(0.f));
    CHECK(Items[70].Object.Gravity == doctest::Approx(0.f));

    // Full-inventory bounce (ZzzInterface sets Gravity = 50.f directly) must still lift and re-land.
    Items[70].Object.Position[2] = 123.f;
    Items[70].Object.Gravity     = 50.f;
    MoveItems();
    CHECK(Items[70].Object.Position[2] > 150.f);
    CHECK(Items[70].Object.Gravity == doctest::Approx(44.f));

    for (int tick = 0; tick < 30; ++tick)
        MoveItems();
    CHECK(Items[70].Object.Position[2] == doctest::Approx(150.f));
    CHECK(Items[70].Object.Gravity == doctest::Approx(0.f));

    // Weapon full-inventory bounce (groundHeight = terrain + 70) and 60 FPS bounce must preserve upward velocity.
    Items[5].Object.Position[2] = 123.f;
    Items[5].Object.Gravity     = 50.f;
    MoveItems();
    CHECK(Items[5].Object.Gravity == doctest::Approx(44.f));
    MoveItems();
    CHECK(Items[5].Object.Position[2] > 190.f);

    FPS_ANIMATION_FACTOR         = 25.f / 60.f;
    Items[70].Object.Position[2] = 123.f;
    Items[70].Object.Gravity     = 50.f;
    MoveItems();
    CHECK(Items[70].Object.Gravity == doctest::Approx(50.f - 6.f * FPS_ANIMATION_FACTOR));
    MoveItems();
    CHECK(Items[70].Object.Position[2] > 150.f);
    FPS_ANIMATION_FACTOR = 1.f;
}
