// Purpose: Verify PR-2 native contracts for cloth fixed-step simulation, name-window roster
// snapshots, HD texture batch cost gating, and ground-item ABA pickup protection.

#include "stdafx.h"
#include "Engine/Object/GroundItemWorld.h"
#include "Engine/Object/WorldObjectSceneUpdate.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Physics/PhysicsManager.h"
#include "GameLogic/Pets/PetEntityRefs.h"
#include "MUHelper/MuHelper.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Sprites/TextureBatchCost.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "UI/NewUI/Character/NewUINameWindow.h"
#include "World/MapInfra/MapManager.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span >
#include <cstring>

extern int TargetX;
extern int TargetY;

extern "C" void* __wrap__ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv(const void*)
{
    return nullptr;
}

namespace
{
void Require(bool ok, const char* reason)
{
    if (!ok)
    {
        std::fprintf(stderr, "PR-2 native contract failed: %s\n", reason);
        std::abort();
    }
}

struct HeadlessClientFixture
{
    CHARACTER*                   prevRoster = CharactersClient;
    CHARACTER*                   prevHero   = Hero;
    BMD*                         prevModels = Models;
    CHARACTER_ATTRIBUTE*         prevAttr   = CharacterAttribute;
    int                          prevWorld  = gMapManager.WorldActive;
    double                       prevTime   = WorldTime;
    bool                         prevHd     = g_HDRemaster;
    int                          prevScale  = g_HDRemasterTextureScale;
    std::unique_ptr<CHARACTER[]> roster     = std::make_unique<CHARACTER[]>(MAX_CHARACTERS_CLIENT);
    std::unique_ptr<BMD[]>       models     = std::make_unique<BMD[]>(MAX_MODELS);
    CHARACTER_ATTRIBUTE          attribute{};

    HeadlessClientFixture()
    {
        CharactersClient        = roster.get();
        Hero                    = &roster[0];
        Models                  = models.get();
        CharacterAttribute      = &attribute;
        gMapManager.WorldActive = WD_0LORENCIA;
        WorldTime               = 100.0;
    }

    ~HeadlessClientFixture()
    {
        ClearItems();
        g_HDRemasterTextureScale = prevScale;
        g_HDRemaster             = prevHd;
        WorldTime                = prevTime;
        gMapManager.WorldActive  = prevWorld;
        CharacterAttribute       = prevAttr;
        Models                   = prevModels;
        Hero                     = prevHero;
        CharactersClient         = prevRoster;
    }
};

struct ClothGridStorage
{
    std::array<Mesh_t, 3>      meshes{};
    std::array<Vertex_t, 40>   vertices{};
    std::array<Normal_t, 40>   normals{};
    std::array<TexCoord_t, 40> texCoords{};
    std::array<Triangle_t, 56> triangles{};
};

void PopulateClothGridVertices(ClothGridStorage& storage)
{
    for (int iy = 0; iy < 8; ++iy)
    {
        for (int ix = 0; ix < 5; ++ix)
        {
            const std::size_t idx = static_cast<std::size_t>(iy * 5 + ix);
            storage.vertices[idx].Node = 17;
            Vector(static_cast<float>(ix) * 10.0f, static_cast<float>(iy) * 10.0f, 0.0f,
                   storage.vertices[idx].Position);
            storage.normals[idx].Node = 17;
            Vector(0.0f, 0.0f, 1.0f, storage.normals[idx].Normal);
            storage.texCoords[idx].TexCoordU = static_cast<float>(ix) * 0.25f;
            storage.texCoords[idx].TexCoordV = static_cast<float>(iy) / 7.0f;
        }
    }
}

void PopulateClothGridMesh(BMD& model, ClothGridStorage& storage)
{
    PopulateClothGridVertices(storage);
    std::size_t tri = 0;
    for (int iy = 0; iy < 7; ++iy)
    {
        for (int ix = 0; ix < 4; ++ix)
        {
            const short v00 = static_cast<short>(iy * 5 + ix);
            const short v10 = static_cast<short>(v00 + 1);
            const short v01 = static_cast<short>(v00 + 5);
            const short v11 = static_cast<short>(v01 + 1);

            Triangle_t& first    = storage.triangles[tri++];
            first.Polygon        = 3;
            first.VertexIndex[0] = first.NormalIndex[0] = first.TexCoordIndex[0] = v00;
            first.VertexIndex[1] = first.NormalIndex[1] = first.TexCoordIndex[1] = v10;
            first.VertexIndex[2] = first.NormalIndex[2] = first.TexCoordIndex[2] = v11;

            Triangle_t& second    = storage.triangles[tri++];
            second.Polygon        = 3;
            second.VertexIndex[0] = second.NormalIndex[0] = second.TexCoordIndex[0] = v00;
            second.VertexIndex[1] = second.NormalIndex[1] = second.TexCoordIndex[1] = v11;
            second.VertexIndex[2] = second.NormalIndex[2] = second.TexCoordIndex[2] = v01;
        }
    }

    Mesh_t& mesh      = storage.meshes[2];
    mesh.NumVertices  = 40;
    mesh.Vertices     = storage.vertices.data();
    mesh.NumNormals   = 40;
    mesh.Normals      = storage.normals.data();
    mesh.NumTexCoords = 40;
    mesh.TexCoords    = storage.texCoords.data();
    mesh.NumTriangles = 56;
    mesh.Triangles    = storage.triangles.data();

    model.NumMeshs = 3;
    model.NumBones = 30;
    model.Meshs    = storage.meshes.data();
}

void WriteDummyFile(const std::filesystem::path& path, std::size_t sizeBytes)
{
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    std::string   payload(sizeBytes, '\x5A');
    out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
}

struct TextureReq
{
    std::wstring filename;
};

void VerifyTextureBatchCostGating()
{
    namespace fs = std::filesystem;
    const fs::path originalCwd = fs::current_path();
    const fs::path tempDir     = fs::temp_directory_path() / "openmu_pr2_tex_batch_cost";
    fs::remove_all(tempDir);
    WriteDummyFile(tempDir / "Data" / "Object1" / "Grass01.OZJ", 20 * 1024);
    WriteDummyFile(tempDir / "Data" / "Object1" / "Grass02.OZJ", 20 * 1024);
    WriteDummyFile(tempDir / "Data" / "Object1" / "Heavy01.OZJ", 80 * 1024);
    WriteDummyFile(tempDir / "Data" / "Object1" / "Heavy02.OZJ", 80 * 1024);
    fs::current_path(tempDir);

    const std::wstring prefix =
        !Render::HD::SourcePath(L"Object1/Grass01.OZJ").empty() ? L"Object1/" : L"Data/Object1/";
    const auto resolved = Render::HD::SourcePath(prefix + L"Grass01.OZJ");
    Require(!resolved.empty(), "SourcePath resolves temporary Object1 OZJ");
    Require(mu::hd::IsRebuiltAssetPath(resolved, mu::hd::AssetKind::Ozj), "Object1 OZJ is an HD rebuilt asset path");

    const std::array<TextureReq, 2> smallBatch{{{prefix + L"Grass01.jpg"}, {prefix + L"Grass02.jpg"}}};
    const std::array<TextureReq, 2> heavyBatch{{{prefix + L"Heavy01.jpg"}, {prefix + L"Heavy02.jpg"}}};
    const std::array<TextureReq, 2> missingBatch{{{prefix + L"Missing1.jpg"}, {prefix + L"Missing2.jpg"}}};
    const auto                      allCold = [](std::size_t) { return true; };

    g_HDRemaster             = false;
    g_HDRemasterTextureScale = 2;
    Require(Render::Sprites::EstimateColdTextureWorkBytes(smallBatch[0].filename) == 20 * 1024, "classic byte cost");
    Require(!Render::Sprites::WorthParallelDecode(std::span<const TextureReq>(smallBatch), allCold, 2, 0),
            "40 KB classic batch stays single-threaded");
    Require(Render::Sprites::WorthParallelDecode(std::span<const TextureReq>(heavyBatch), allCold, 2, 0),
            "160 KB classic batch enables parallel decode");
    Require(!Render::Sprites::WorthParallelDecode(std::span<const TextureReq>(missingBatch), allCold, 2, 0),
            "missing files do not trigger auto parallel decode");

    g_HDRemaster = true;
    Require(Render::Sprites::EstimateColdTextureWorkBytes(smallBatch[0].filename) == 80 * 1024, "2x HD scales work");
    Require(Render::Sprites::WorthParallelDecode(std::span<const TextureReq>(smallBatch), allCold, 2, 0),
            "HD-scaled 160 KB effective work enables parallel decode");
    Require(!Render::Sprites::WorthParallelDecode(std::span<const TextureReq>(heavyBatch), allCold, 1, 0),
            "single cold texture stays on caller thread");

    fs::current_path(originalCwd);
    fs::remove_all(tempDir);
}

void VerifyFredAndCostumeClothStepping(vec34_t* bones)
{
    Models[MODEL_FRED].NumBones                         = 30;
    Models[MODEL_PLAYER].NumBones                       = 50;
    Models[MODEL_CURSEDTEMPLE_ILLUSION_PLAYER].NumBones = 50;

    CHARACTER& fredActor           = CharactersClient[1];
    fredActor.Object.Live          = true;
    fredActor.Object.Type          = MODEL_FRED;
    fredActor.Object.Scale         = 1.0f;
    fredActor.Object.BoneTransform = bones;

    CHARACTER& illusionActor           = CharactersClient[2];
    illusionActor.Object.Live          = true;
    illusionActor.Object.Kind          = KIND_PLAYER;
    illusionActor.Object.Type          = MODEL_PLAYER;
    illusionActor.Object.SubType       = MODEL_CURSEDTEMPLE_ILLUSION_PLAYER;
    illusionActor.Object.Scale         = 1.0f;
    illusionActor.Object.BoneTransform = bones;

    WorldTime = 200.0;
    RunWorldAmbient();
    Require(fredActor.Object.m_pCloth != nullptr && fredActor.Object.m_byNumCloth == 1, "Fred cloth created on tick");
    Require(illusionActor.Object.m_pCloth != nullptr && illusionActor.Object.m_byNumCloth == 1,
            "Illusion cloth created with count 1");

    auto*      fredCloth     = static_cast<CPhysicsCloth*>(fredActor.Object.m_pCloth);
    auto*      illusionCloth = static_cast<CPhysicsCloth*>(illusionActor.Object.m_pCloth);
    const auto fredTick0     = fredCloth[0].GetSimulationTick();
    const auto illusionTick0 = illusionCloth[0].GetSimulationTick();
    const int  tailVertex    = fredCloth[0].GetVerticesCount() - 1;
    vec3_t     posBefore{};
    vec3_t     velBefore{};
    fredCloth[0].GetSimulationState(tailVertex, posBefore, velBefore);

    WorldTime = 240.0;
    RunWorldAmbient();
    vec3_t posAfter{};
    vec3_t velAfter{};
    fredCloth[0].GetSimulationState(tailVertex, posAfter, velAfter);
    Require(fredCloth[0].GetSimulationTick() > fredTick0, "Fred cloth advances on 25 Hz fixed step");
    Require(illusionCloth[0].GetSimulationTick() > illusionTick0, "Illusion costume cloth advances on 25 Hz step");
    Require(posBefore[0] != posAfter[0] || posBefore[1] != posAfter[1] || posBefore[2] != posAfter[2],
            "Fred cloth simulation state displaces on 25 Hz step");

    WorldTime = 260.0;
    RunWorldAmbient();
    vec3_t interpMid{};
    fredCloth[0].GetPosition(tailVertex, &interpMid);
    Require(fredCloth[0].GetSimulationTick() == fredTick0 + 1, "Sub-period frame does not advance physics tick");
    Require(interpMid[0] != posBefore[0] || interpMid[1] != posBefore[1] || interpMid[2] != posBefore[2],
            "Mid-period interpolated position reflects simulated cloth displacement");

    DeleteCloth(&fredActor, &fredActor.Object);
    DeleteCloth(nullptr, &illusionActor.Object);
    fredActor.Object.Live     = false;
    illusionActor.Object.Live = false;
}

void VerifyEquipmentPartClothStepping(vec34_t* bones)
{
    ClothGridStorage storage;
    BMD&             pantsModel = Models[MODEL_GRAND_SOUL_PANTS];
    PopulateClothGridMesh(pantsModel, storage);

    CHARACTER& wearer                        = CharactersClient[3];
    wearer.Object.Live                       = true;
    wearer.Object.Scale                      = 1.0f;
    wearer.Object.BoneTransform              = bones;
    wearer.BodyPart[BODYPART_PANTS].Type     = MODEL_GRAND_SOUL_PANTS;

    WorldTime = 280.0;
    RunWorldAmbient();
    PART_t& pantsPart = wearer.BodyPart[BODYPART_PANTS];
    Require(pantsPart.m_pCloth[0] != nullptr && pantsPart.m_byNumCloth == 1, "Grand Soul pants cloth initialized");
    auto*      eqCloth = static_cast<CPhysicsCloth*>(pantsPart.m_pCloth[0]);
    const auto tick0   = eqCloth->GetSimulationTick();

    WorldTime = 320.0;
    RunWorldAmbient();
    Require(eqCloth->GetSimulationTick() > tick0, "Grand Soul pants cloth advances in RunWorldAmbient");

    pantsPart.Type = -1;
    WorldTime      = 360.0;
    RunWorldAmbient();
    Require(pantsPart.m_pCloth[0] == nullptr, "Unequipping cloth armor retires cloth instance on step");

    wearer.Object.Live  = false;
    pantsModel.Meshs    = nullptr;
    pantsModel.NumMeshs = 0;
    pantsModel.NumBones = 0;
}

void VerifyNameWindowRosterAndGroundSlots()
{
    Hero->Object.Live = true;
    Hero->Object.Kind = KIND_PLAYER;

    CharactersClient[4].Object.Live = true;
    CharactersClient[4].Object.Kind = KIND_PLAYER;

    CharactersClient[9].Object.Live       = true;
    CharactersClient[9].Object.Visible    = true;
    CharactersClient[9].Object.Kind       = KIND_MONSTER;
    CharactersClient[9].Object.Alpha      = 1.0f;
    CharactersClient[9].Object.HiddenMesh = -1;

    CharactersClient[12].Object.Live       = true;
    CharactersClient[12].Object.Visible    = true;
    CharactersClient[12].Object.Kind       = KIND_MONSTER;
    CharactersClient[12].Object.Alpha      = 1.0f;
    CharactersClient[12].Object.HiddenMesh = -2;

    SEASON3B::CNewUINameWindow window;
    WorldTime = 500.0;
    window.RefreshRosterSnapshot(true, true);
    window.RefreshRosterSnapshot(true, true);
    Require(window.RosterPassCount() == 1, "Single roster scan cached per frame");
    const auto livePlayers = window.LivePlayerSlots();
    Require(livePlayers.size() == 2 && livePlayers[0] == 0 && livePlayers[1] == 4,
            "LivePlayerSlots collects all live KIND_PLAYER slots including Hero");
    const auto visibleMonsters = window.VisibleMonsterSlots();
    Require(visibleMonsters.size() == 1 && visibleMonsters[0] == 9,
            "VisibleMonsterSlots excludes HiddenMesh -2 monsters");

    Hero->Object.Live                 = false;
    CharactersClient[4].Object.Live   = false;
    CharactersClient[9].Object.Live   = false;
    CharactersClient[9].Object.Alpha  = 0.0f;
    CharactersClient[12].Object.Live  = false;
    CharactersClient[12].Object.Alpha = 0.0f;
}

void VerifyGroundItemAbaProtection()
{
    ClearItems();
    Hero->PositionX = 10;
    Hero->PositionY = 10;
    Vector(1050.0f, 1050.0f, 0.0f, Hero->Object.Position);

    const BYTE prevWall15                = TerrainWall[TERRAIN_INDEX(15, 15)];
    const BYTE prevWall16                = TerrainWall[TERRAIN_INDEX(16, 16)];
    TerrainWall[TERRAIN_INDEX(15, 15)]   = TW_NOMOVE;
    TerrainWall[TERRAIN_INDEX(16, 16)]   = TW_NOMOVE;

    vec3_t dropPos{1550.0f, 1550.0f, 0.0f};
    CreateMoneyDrop(&Items[5], 500, dropPos, false);
    const DWORD zenKey1  = Items[5].Item.Key;
    const auto  petLease = GameLogic::Pets::LootSlotLease::Capture(5);
    Require(zenKey1 != 0 && petLease.ResolveIndex() == 5, "Initial Zen drop lease resolves");
    Require(CollectActiveGroundItemSlots().size() == 1 && CollectActiveGroundItemSlots()[0] == 5,
            "Active ground item slot 5 registered on spawn");

    // Identical Zen respawn at the exact same slot, amount, and coordinates must still invalidate the pet lease.
    CreateMoneyDrop(&Items[5], 500, dropPos, false);
    const DWORD zenKey2 = Items[5].Item.Key;
    Require(zenKey2 > zenKey1 && petLease.ResolveIndex() == -1,
            "Monotonic Item.Key invalidates pet LootSlotLease on identical-value ABA respawn");

    MUHelper::ConfigData cfg{};
    cfg.iObtainingRange = 8;
    cfg.bPickZen        = true;
    cfg.bPickAllItems   = false;
    MUHelper::g_MuHelper.Load(cfg);
    MUHelper::g_MuHelper.Start();
    MUHelper::g_MuHelper.AddItem(5, {15, 15});

    TargetX = -1;
    TargetY = -1;
    MUHelper::CMuHelper::TimerProc(nullptr, 0, 0, 0);
    Require(TargetX == 15 && TargetY == 15, "MUHelper selects and targets Zen drop at slot 5");

    // Simulate ABA slot reuse by a non-Zen item (Apple) without an intervening DeleteItem(5).
    ItemCreationParams apple{};
    apple.Group  = 14;
    apple.Number = 0;
    vec3_t applePos{1650.0f, 1650.0f, 0.0f};
    CreateItemDrop(&Items[5], apple, applePos, false);
    Require(Items[5].Item.Key > zenKey2 && Items[5].Item.Type == ITEM_POTION, "Slot 5 reused by non-Zen item");

    TargetX = -1;
    TargetY = -1;
    MUHelper::CMuHelper::TimerProc(nullptr, 0, 0, 0);
    Require(TargetX == -1 && TargetY == -1, "MUHelper evicts ABA-reused slot 5 instead of chasing unwanted item");

    MUHelper::g_MuHelper.DeleteItem(5);
    MUHelper::g_MuHelper.Stop();
    TerrainWall[TERRAIN_INDEX(15, 15)] = prevWall15;
    TerrainWall[TERRAIN_INDEX(16, 16)] = prevWall16;
    ClearItems();
}
} // namespace

int main()
{
    HeadlessClientFixture fixture;
    vec34_t               bones[50]{};
    for (int i = 0; i < 50; ++i)
    {
        bones[i][0][0] = 1.0f;
        bones[i][1][1] = 1.0f;
        bones[i][2][2] = 1.0f;
        bones[i][0][3] = 200.0f;
        bones[i][1][3] = 200.0f;
        bones[i][2][3] = 120.0f + static_cast<float>(i);
    }

    VerifyTextureBatchCostGating();
    VerifyFredAndCostumeClothStepping(bones);
    VerifyEquipmentPartClothStepping(bones);
    VerifyNameWindowRosterAndGroundSlots();
    VerifyGroundItemAbaProtection();

    std::puts("PR-2 native contracts passed: cloth step, texture cost, name window, ABA loot");
    return 0;
}
