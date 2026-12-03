//*****************************************************************************
// File: LoadingScene.cpp
//*****************************************************************************

#include "stdafx.h"

#include "LoadingScene.h"

#include "Core/Input/Input.h"
#include "UI/Legacy/UIMng.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "SceneCore.h"
#include "Engine/Object/ZzzInterface.h"
#include "SceneCommon.h"
#include "UI/NewUI/Dialogs/ReconnectDialog.h"

#ifdef _EDITOR
#include "Core/MuEditorCore.h"
#endif

CLoadingScene::CLoadingScene() {}

CLoadingScene::~CLoadingScene() {}

void CLoadingScene::Create()
{
    // Loading artwork is a tiled 800x600 canvas (two 400x512 top tiles and two
    // 400x88 bottom strips). Keep full source texel dimensions in Create() so
    // UVs are not cropped, then resize/position quads in float art space.
    constexpr float kCanvasSX = (float)REFERENCE_WIDTH / 800.0f;   // 0.8
    constexpr float kCanvasSY = (float)REFERENCE_HEIGHT / 600.0f;  // 0.8

    const int   anSrcHeight[LDS_BACK_MAX] = {512, 512, 88, 88};
    const float tileArtW                  = 400.0f * kCanvasSX;
    const float rightArtW                 = (float)REFERENCE_WIDTH - tileArtW;
    const float mainArtH                  = 512.0f * kCanvasSY;
    const float stripArtH                 = (float)REFERENCE_HEIGHT - mainArtH;
    const float afArtWidth[LDS_BACK_MAX]  = {tileArtW, rightArtW, tileArtW, rightArtW};
    const float afArtHeight[LDS_BACK_MAX] = {mainArtH, mainArtH, stripArtH, stripArtH};
    for (int i = 0; i < LDS_BACK_MAX; ++i)
    {
        m_asprBack[i].Create(400, anSrcHeight[i], BITMAP_TITLE + i);
        m_asprBack[i].SetSizeArt(afArtWidth[i], afArtHeight[i]);
        m_asprBack[i].Show(true);
    }

    m_asprBack[1].SetPositionArt(tileArtW, 0.0f, X);
    m_asprBack[2].SetPositionArt(0.0f, mainArtH, Y);
    m_asprBack[3].SetPositionArt(tileArtW, mainArtH);
    m_asprBack[1].SetSizeArt(rightArtW, mainArtH);
    m_asprBack[2].SetSizeArt(tileArtW, stripArtH);
    m_asprBack[3].SetSizeArt(rightArtW, stripArtH);
}

void CLoadingScene::Release()
{
    for (int i = 0; i < LDS_BACK_MAX; ++i)
        m_asprBack[i].Release();
}

void CLoadingScene::Render()
{
    for (int i = 0; i < LDS_BACK_MAX; ++i)
    {
        m_asprBack[i].Render();
    }
}

// External variables
extern int        LoadingWorld;
extern bool       FogEnable;
extern EGameScene SceneFlag;

void LoadingScene(HDC hDC)
{
    g_ConsoleDebug->Write(MCD_NORMAL, L"LoadingScene_Start");

    CUIMng& rUIMng = CUIMng::Instance();
    if (!InitLoading)
    {
        LoadingWorld = 9999999;

        InitLoading = true;
        LoadBitmap(L"Interface\\LSBg01.JPG", BITMAP_TITLE, GL_LINEAR);
        LoadBitmap(L"Interface\\LSBg02.JPG", BITMAP_TITLE + 1, GL_LINEAR);
        LoadBitmap(L"Interface\\LSBg03.JPG", BITMAP_TITLE + 2, GL_LINEAR);
        LoadBitmap(L"Interface\\LSBg04.JPG", BITMAP_TITLE + 3, GL_LINEAR);

        ::StopMp3(MUSIC_LOGIN_THEME);

        rUIMng.m_pLoadingScene = new CLoadingScene;
        rUIMng.m_pLoadingScene->Create();
    }

    FogEnable = true;
    ::BeginOpengl();
    ::ClearColorAndDepthBuffers();
    ::BeginBitmap();

    rUIMng.m_pLoadingScene->Render();

    ::EndBitmap();
    ::EndOpengl();
    ::FlushGL();
#ifdef _EDITOR
    // Always render ImGui (shows "Open Editor" button when closed, or full UI when open)
    g_MuEditorCore.Render();

    // Render game cursor on top of ImGui if not hovering UI
    extern bool g_bRenderGameCursor;
    if (g_bRenderGameCursor)
    {
        BeginBitmap();
        RenderCursor();
        EndBitmap();
    }
#endif
    UI::Reconnect::RenderDialog();
    PlatformSwapBuffers();

    SafeDelete(rUIMng.m_pLoadingScene);

    SceneFlag = MAIN_SCENE;
    for (int i = 0; i < 4; ++i)
        ::DeleteBitmap(BITMAP_TITLE + i);

    ::ClearInput();

    g_ConsoleDebug->Write(MCD_NORMAL, L"LoadingScene_End");
}