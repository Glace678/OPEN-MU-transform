// Opt-in capture of the actual offline client scene renderers.
// RunHDWorldFrameProof prepares a deterministic scene, then emits a PPM frame.
// Scene fixtures use existing assets and do not contact a game server.
// Capture reads physical backbuffer pixels after the immediate-renderer flush.
// Stock and overlay runs must keep the same world, camera, and offline seed.
#include "stdafx.h"
#include "App/Platform/Windows/Winmain.h"
#include "Camera/CameraMove.h"
#include "Character/CharacterManager.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Network/Server/ServerListManager.h"
#include "Network/Server/WSclient.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Effects/ZzzEffect.h"
#include <iostream>
#include <execinfo.h>
#include <signal.h>
#include <unistd.h>
#include "Render/RHI/RHI.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/CharacterScene.h"
#include "Scenes/LoginScene.h"
#include "Scenes/MainScene.h"
#include "Scenes/SceneCommon.h"
#include "Scenes/SceneCore.h"
#include "Scenes/WebzenScene.h"
#include "UI/Legacy/UIMng.h"
#include "UI/Legacy/UIControls.h"
#include "UI/Legacy/UIMapName.h"
#include "GameLogic/MonsterAiConstants.h"
#include "UI/NewUI/Widgets/NewUISlideWindow.h"
#include "Camera/CameraState.h"
#include "UI/NewUI/HUD/Notices.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Inventory/NewUIMyInventory.h"
#include "UI/NewUI/Inventory/NewUIInventoryCtrl.h"
#include "World/MapInfra/MapManager.h"

#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <string_view>
#include <vector>

extern CUIMapName* g_pUIMapName;
extern float g_fMULogoAlpha;
extern wchar_t m_ExeVersion[11];
extern int LoadingWorld;

namespace
{
bool Capture(bool rendered)
{
    if (!rendered)
        return false;
    IR::Flush();
    const auto w = static_cast<int>(WindowWidth), h = static_cast<int>(WindowHeight);
    std::vector<unsigned char> pixels(static_cast<std::size_t>(w) * h * 3);
    if (!RHI::ReadWindowBackbuffer(w, h, pixels.data()))
        return false;
    std::ofstream out("frame.ppm", std::ios::binary);
    out << "P6\n" << w << " " << h << "\n255\n";
    out.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
    return out.good();
}

bool DrawLogin()
{
    SceneFlag = LOG_IN_SCENE;
    InitLogIn = true;
    gMapManager.WorldActive = WD_73NEW_LOGIN_SCENE;
    gMapManager.LoadWorld(gMapManager.WorldActive);
    OpenLogoSceneData();
    auto& ui = CUIMng::Instance();
    ui.CreateLoginScene();
    wchar_t server[] = L"Valhalla";
    g_ServerListManager->SetSelectServerInfo(server, 1, 1);
    wcscpy_s(m_ExeVersion, 11, L"2.04d");
    CurrentProtocolState = RECEIVE_JOIN_SERVER_SUCCESS;
    ui.ShowWin(&ui.m_LoginMainWin);
    ui.ShowWin(&ui.m_LoginWin);
    CCameraMove::GetInstancePtr()->PlayCameraWalk(Hero->Object.Position, 1000);
    CCameraMove::GetInstancePtr()->SetTourMode(TRUE, FALSE, 0);
    g_fMULogoAlpha = 1.f;
    InitTerrainLight();
    MoveCamera();
    RHI::BeginFrame();
    return NewRenderLogInScene(g_hDC);
}

bool DrawCharacter()
{
    SceneFlag = CHARACTER_SCENE;
    CurrentProtocolState = RECEIVE_CHARACTERS_LIST;
    InitCharacterScene = true;
    std::cerr << "pre-create\n";
    CreateCharacterScene();
    std::cerr << "post-create\n";
    auto& ui = CUIMng::Instance();
    ui.ShowWin(&ui.m_CharMakeWin);
    InitTerrainLight();
    MoveCamera();
    RHI::BeginFrame();
    return NewRenderCharacterScene(g_hDC);
}

enum class TownFeature
{
    Standard,
    Skill,
    IceQueenAndSkill,
    Inventory,
};

void ReadTownCoordinateOverride(int& townX, int& townY)
{
    if (const char* xy = std::getenv("MU_HD_WORLD_FRAME_XY"))
    {
        int a = 0, b = 0;
        if (std::sscanf(xy, "%d,%d", &a, &b) == 2 && a > 4 && a < 249 && b > 4 && b < 249)
        { townX = a; townY = b; }
    }
}

int TownNpcModel(int world)
{
    if (world == WD_3NORIA)
        return MODEL_ELF_MERCHANT;
    if (world == WD_2DEVIAS)
        return MODEL_SNOW_MERCHANT;
    return MODEL_SMITH;
}

EMonsterType TownMonster(int world, TownFeature feature)
{
    if (feature == TownFeature::IceQueenAndSkill)
        return MONSTER_ICE_QUEEN;
    switch (world)
    {
    case WD_1DUNGEON:
        return MONSTER_GORGON;
    case WD_4LOSTTOWER:
        return MONSTER_BALROG;
    case WD_7ATLANSE:
        return MONSTER_HYDRA;
    default:
        return MONSTER_ZAIKAN;
    }
}

void SpawnTownActor(int world, int townX, int townY, TownFeature feature)
{
    const bool townNpcWorld = world == WD_0LORENCIA || world == WD_3NORIA || world == WD_2DEVIAS;
    if (feature != TownFeature::IceQueenAndSkill && townNpcWorld)
    {
        const int model = TownNpcModel(world);
        std::cerr << "pre-NPC-load\n";
        OpenNpc(model);
        if (auto* npc = CreateCharacter(11, model, townX + 1, townY - 1))
        {
            npc->Object.Kind = KIND_NPC;
            npc->Object.Visible = true;
        }
        std::cerr << "post-NPC-load\n";
        return;
    }

    const EMonsterType type = TownMonster(world, feature);
    auto* mob = CreateMonster(type, townX + 2, townY, 11);
    if (!mob)
        return;
    mob->Object.Kind = KIND_MONSTER;
    mob->Object.Visible = true;
    mob->Object.Alpha = mob->Object.AlphaTarget = 1.f;
    Vector(1.f, 1.f, 1.f, mob->Light);
    Vector(1.f, 1.f, 1.f, mob->Object.Light);
    if (Models[mob->Object.Type].NumActions <= MONSTER01_ATTACK1)
        return;
    mob->Object.CurrentAction = MONSTER01_ATTACK1;
    mob->Object.PriorAction = MONSTER01_ATTACK1;
    mob->Object.AnimationFrame = mob->Object.PriorAnimationFrame = 1.f;
}

bool SeedDemoInventory()
{
    constexpr int sword = ITEM_SWORD + 9, potion = ITEM_POTION + 1;
    // This stock asset set has JSON item metadata rather than Item_Eng.bmd.
    // Seed just known fixture dimensions when the underlying data is absent.
    if (!ItemAttribute[sword].Width) ItemAttribute[sword].Width = 2;
    if (!ItemAttribute[sword].Height) ItemAttribute[sword].Height = 3;
    if (!ItemAttribute[potion].Width) ItemAttribute[potion].Width = 1;
    if (!ItemAttribute[potion].Height) ItemAttribute[potion].Height = 1;
    auto* bag = g_pMyInventory->GetInventoryCtrl();
    if (!bag || !bag->AddItem(1, 1, sword / MAX_ITEM_INDEX, sword % MAX_ITEM_INDEX, 0, 255) ||
        !bag->AddItem(5, 1, potion / MAX_ITEM_INDEX, potion % MAX_ITEM_INDEX, 0, 30))
        return false;
    g_pNewUISystem->Show(SEASON3B::INTERFACE_INVENTORY);
    return true;
}

bool DrawTown(
    int world, int townX, int townY, const wchar_t* notice,
    TownFeature feature = TownFeature::Standard)
{
    ReadTownCoordinateOverride(townX, townY);
    SceneFlag = MAIN_SCENE;
    EnableMainRender = true;
    LoadingWorld = 0;
    gMapManager.WorldActive = world;
    gMapManager.LoadWorld(gMapManager.WorldActive);
    std::cerr << "town loaded " << world << "\n";
    CreateCharacterPointer(Hero, MODEL_PLAYER, townX, townY);
    Hero->Class = CLASS_KNIGHT;
    Hero->SkinIndex = gCharacterManager.GetSkinModelIndex(CLASS_KNIGHT);
    SetCharacterClass(Hero);
    SetCharacterScale(Hero);
    Hero->Object.Visible = true;  // This offline frame skips the live movement/frustum pass.
    SpawnTownActor(world, townX, townY, feature);
    CharacterAttribute->Life = 235;
    CharacterAttribute->LifeMax = 300;
    CharacterAttribute->Mana = 159;
    CharacterAttribute->ManaMax = 200;
    CUIMng::Instance().CreateMainScene();
    g_Camera.Angle[2] = -45.f;
    g_pMainFrame->ResetSkillHotKey();
    g_pSlideHelpMgr->Init();
    g_pUIMapName->Init();
    std::cerr << "main HUD created\n";
    if (g_pNewUIMiniMap) g_pNewUIMiniMap->Show(false);
    g_pNewUISystem->HideAll();
    g_pNewUISystem->Show(SEASON3B::INTERFACE_MAINFRAME);
    g_pNewUISystem->Show(SEASON3B::INTERFACE_HERO_POSITION_INFO);
    g_pHeroPositionInfo->SetCurHeroPosition(townX, townY);
    if (feature == TownFeature::Inventory && !SeedDemoInventory())
        return false;
    UI::Notices::Create(const_cast<wchar_t*>(notice), 1);
    if (feature == TownFeature::Skill || feature == TownFeature::IceQueenAndSkill)
    {
        vec3_t at{}, tone{0.4f, 0.72f, 1.f}, angle{};
        VectorCopy(Hero->Object.Position, at);
        CreateEffect(BITMAP_MAGIC + 1, at, angle, tone, 10, &Hero->Object);
    }
    InitTerrainLight();
    RHI::BeginFrame();
    return RenderMainScene();
}
}

int RunHDWorldFrameProof(const char* scene)
{
    signal(SIGSEGV, [](int) {
        void* stack[30];
        int n = backtrace(stack, 30);
        backtrace_symbols_fd(stack, n, STDERR_FILENO);
        std::_Exit(139);
    });
    g_bWndActive = true;
    const char* mode = std::getenv("MU_HD_WORLD_FRAME_MODE");
    g_HDRemaster = mode && std::string_view(mode) == "overlay";
    std::cerr << "HD_SCENE_GL " << glGetString(GL_RENDERER) << '\n';
    std::cerr << "HD_SCENE_MODE " << g_HDRemaster << '\n';
    WorldTime = 11000;
    std::srand(7);
    WebzenScene(g_hDC);
    if (g_pNewUIMiniMap)
        g_pNewUIMiniMap->Show(false);  // Offline stage: bypass network-bound close callback.
    if (SceneFlag != LOG_IN_SCENE)
        return 41;

    const std::string_view name{scene};
    if (name == "login")
        return Capture(DrawLogin()) ? 0 : 42;
    if (name == "character")
        return Capture(DrawCharacter()) ? 0 : 43;
    if (name == "town")
        return Capture(DrawTown(WD_0LORENCIA, 132, 139, L"Lorencia · 勇者大陆")) ? 0 : 44;
    if (name == "noria")
        return Capture(DrawTown(WD_3NORIA, 173, 109, L"Noria · 仙踪林")) ? 0 : 46;
    if (name == "devias")
        return Capture(DrawTown(WD_2DEVIAS, 217, 62, L"Devias · 冰风谷")) ? 0 : 47;
    if (name == "lorencia-skill")
        return Capture(DrawTown(WD_0LORENCIA, 132, 139, L"Lorencia · 勇者大陆", TownFeature::Skill)) ? 0 : 48;
    if (name == "dungeon")
        return Capture(DrawTown(WD_1DUNGEON, 238, 155, L"Dungeon · 地下城")) ? 0 : 49;
    if (name == "losttower")
        return Capture(DrawTown(WD_4LOSTTOWER, 209, 78, L"Lost Tower · 失落之塔")) ? 0 : 50;
    if (name == "atlans")
        return Capture(DrawTown(WD_7ATLANSE, 19, 24, L"Atlans · 亚特兰蒂斯")) ? 0 : 51;
    if (name == "tarkan")
        return Capture(DrawTown(WD_8TARKAN, 183, 58, L"Tarkan · 死亡沙漠")) ? 0 : 52;
    if (name == "devias-icequeen")
    {
        const bool rendered = DrawTown(WD_2DEVIAS, 217, 62, L"Devias · 冰风谷", TownFeature::IceQueenAndSkill);
        return Capture(rendered) ? 0 : 53;
    }
    if (name == "lorencia-inventory")
    {
        const bool rendered = DrawTown(WD_0LORENCIA, 132, 139, L"Lorencia · 勇者大陆", TownFeature::Inventory);
        return Capture(rendered) ? 0 : 54;
    }
    return 45;
}
