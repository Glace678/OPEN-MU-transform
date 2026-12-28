//*****************************************************************************
// File: LoadingScene.cpp
//*****************************************************************************

#include "stdafx.h"

#include "LoadingScene.h"
#include "LoadingSceneAttempt.h"

#include <chrono>
#include <memory>

#include "Core/Input/Input.h"
#include "UI/Legacy/UIMng.h"
#include "Render/RHI/RHI.h"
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

namespace
{
constexpr int PendingLoadWorld = 9999999;
constexpr auto ResourceRetryInterval = std::chrono::seconds(1);

class LoadingArtwork
{
public:
    explicit LoadingArtwork(CLoadingScene*& slot) : slot_(slot) {}
    ~LoadingArtwork() { Release(); }

    bool Prepare()
    {
        static constexpr const wchar_t* Paths[LDS_BACK_MAX] = {
            L"Interface\\LSBg01.JPG", L"Interface\\LSBg02.JPG",
            L"Interface\\LSBg03.JPG", L"Interface\\LSBg04.JPG"};
        for (const auto* path : Paths)
        {
            if (!LoadBitmap(path, BITMAP_TITLE + acquired_, GL_LINEAR, GL_CLAMP_TO_EDGE, false))
            {
                g_ErrorReport.Write(L"Loading scene: bitmap unavailable (%ls), retrying.\r\n", path);
                return false;
            }
            ++acquired_;
        }
        artwork_ = std::make_unique<CLoadingScene>();
        artwork_->Create();
        slot_ = artwork_.get();
        return true;
    }

    void Release()
    {
        if (slot_ == artwork_.get())
            slot_ = nullptr;
        artwork_.reset();
        // Only relinquish the references actually obtained by this attempt.
        for (int index = 0; index < acquired_; ++index)
            ::DeleteBitmap(BITMAP_TITLE + index);
        acquired_ = 0;
    }

private:
    CLoadingScene*& slot_;
    std::unique_ptr<CLoadingScene> artwork_;
    int acquired_ = 0;
};

void RenderLoadingArtwork(CLoadingScene& artwork)
{
    RHI::BeginFrame();
    FogEnable = true;
    ::BeginOpengl();
    ::ClearColorAndDepthBuffers();
    ::BeginBitmap();

    artwork.Render();

    ::EndBitmap();
    ::EndOpengl();
    ::FlushGL();
#ifdef _EDITOR
    // Always render ImGui (shows "Open Editor" button when closed, or full UI when open)
    g_MuEditorCore.Render();

    // Render game cursor on top of ImGui if not hovering UI
    if (g_bRenderGameCursor)
    {
        BeginBitmap();
        RenderCursor();
        EndBitmap();
    }
#endif
    UI::Reconnect::RenderDialog();
    PlatformSwapBuffers();
}
}

void LoadingScene(HDC hDC)
{
    using Clock = std::chrono::steady_clock;
    static Clock::time_point retryAt;
    const auto now = Clock::now();
    if (now < retryAt)
        return;
    Scenes::Loading::LoadingSceneAttempt attempt(InitLoading, LoadingWorld, PendingLoadWorld);
    if (!attempt)
        return;
    retryAt = now + ResourceRetryInterval;
    g_ConsoleDebug->Write(MCD_NORMAL, L"LoadingScene_Start");

    auto& ui = CUIMng::Instance();
    LoadingArtwork artwork(ui.m_pLoadingScene);
    if (!artwork.Prepare())
        return;
    ::StopMp3(MUSIC_LOGIN_THEME);
    RenderLoadingArtwork(*ui.m_pLoadingScene);
    artwork.Release();
    ::ClearInput();

    SceneFlag = MAIN_SCENE;
    attempt.Commit();
    retryAt = {};
    g_ConsoleDebug->Write(MCD_NORMAL, L"LoadingScene_End");
}
