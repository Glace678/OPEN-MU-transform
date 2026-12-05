// Opt-in, asset-backed capture of the actual client scene renderers. No server is contacted.
#include "stdafx.h"
#include "App/Platform/Windows/Winmain.h"
#include "Camera/CameraMove.h"
#include "Core/Input/Input.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Network/Server/ServerListManager.h"
#include "Network/Server/WSclient.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/RHI/RHI.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/CharacterScene.h"
#include "Scenes/LoginScene.h"
#include "Scenes/MainScene.h"
#include "Scenes/SceneCommon.h"
#include "Scenes/SceneCore.h"
#include "Scenes/WebzenScene.h"
#include "UI/Legacy/UIMng.h"
#include "UI/Legacy/UIMapName.h"
#include "UI/NewUI/HUD/Notices.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/MapManager.h"

#include <array>
#include <cstdlib>
#include <fstream>
#include <string_view>
#include <vector>

extern float g_fMULogoAlpha;
extern wchar_t m_ExeVersion[11];
extern int LoadingWorld;
extern CUIMapName* g_pUIMapName;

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

bool CheckLoginButtonHits(CLoginWin& login)
{
    // Logical centers and gaps of the 42 x 26 account-portal buttons. Convert
    // through the actual CWin size so both the legacy and aspect-correct draws
    // are tested against the same expected position within their own panel.
    constexpr std::array<int, 3> centers{36, 80, 124};
    constexpr std::array<int, 2> gutters{58, 102};
    constexpr int panelWidth = 329, panelHeight = 245, buttonCenterY = 215;
    auto& input = CInput::Instance();
    const auto y = login.GetYPos() + buttonCenterY * login.GetHeight() / panelHeight;
    const auto hit = [&](int x) {
        input.OverrideCursorPositionForNextUpdate(login.GetXPos() + x * login.GetWidth() / panelWidth, y);
        input.Update();
        return login.CursorInWin(WA_BUTTON);
    };
    for (const auto center : centers)
        if (!hit(center))
            return false;
    for (const auto gutter : gutters)
        if (hit(gutter))
            return false;
    input.OverrideCursorPositionForNextUpdate(0, 0);
    input.Update();
    return true;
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
    if (!CheckLoginButtonHits(ui.m_LoginWin))
        return false;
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
    CreateCharacterScene();
    auto& ui = CUIMng::Instance();
    ui.ShowWin(&ui.m_CharMakeWin);
    InitTerrainLight();
    MoveCamera();
    RHI::BeginFrame();
    return NewRenderCharacterScene(g_hDC);
}

bool DrawTown()
{
    SceneFlag = MAIN_SCENE;
    EnableMainRender = true;
    LoadingWorld = 0;
    constexpr int townX = 125, townY = 133;
    gMapManager.WorldActive = WD_0LORENCIA;
    gMapManager.LoadWorld(gMapManager.WorldActive);
    CreateCharacterPointer(Hero, MODEL_PLAYER, townX, townY);
    Hero->Class = CLASS_KNIGHT;
    CharacterAttribute->Life = 235;
    CharacterAttribute->LifeMax = 300;
    CharacterAttribute->Mana = 159;
    CharacterAttribute->ManaMax = 200;
    CUIMng::Instance().CreateMainScene();
    // Initialize the map-name overlay as the production scene entry does.
    // We intentionally do not call its networked character-select path.
    g_pUIMapName->Init();
    g_pNewUIMng->ShowInterface(SEASON3B::INTERFACE_MAINFRAME);
    g_pNewUIMng->ShowInterface(SEASON3B::INTERFACE_HERO_POSITION_INFO);
    g_pHeroPositionInfo->SetCurHeroPosition(townX, townY);
    UI::Notices::Create(L"Lorencia · 勇者大陆 · 试炼活动即将开始", 1);
    InitTerrainLight();
    RHI::BeginFrame();
    return RenderMainScene();
}
}

int RunTypographyFrameProof(const char* scene)
{
    g_bWndActive = true;
    std::srand(7);
    WebzenScene(g_hDC);
    if (SceneFlag != LOG_IN_SCENE)
        return 41;

    // Webzen's initial interface loading can leave transient windows visible.
    // Start from the visible scene state, not close callbacks that send packets.
    for (DWORD key = SEASON3B::INTERFACE_BEGIN + 1; key < SEASON3B::INTERFACE_END; ++key)
        g_pNewUIMng->ShowInterface(key, false);

    const std::string_view name{scene};
    if (name == "login")
        return Capture(DrawLogin()) ? 0 : 42;
    if (name == "character")
        return Capture(DrawCharacter()) ? 0 : 43;
    if (name == "town")
        return Capture(DrawTown()) ? 0 : 44;
    return 45;
}
