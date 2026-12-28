///////////////////////////////////////////////////////////////////////////////
// CharacterScene.cpp - Character selection scene implementation
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "Engine/Object/WorldObjectSceneUpdate.h"
#include "CharacterScene.h"
#include "SceneCore.h"
#include "Character/CharacterManager.h"
#include "World/MapInfra/MapManager.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Core/RenderConfig.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Object/ZzzInterface.h"
#include "Input/Selection.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/GOBoid.h"
#include "GameLogic/Pets/w_PetProcess.h"
#include "UI/Legacy/UIMng.h"
#include "Core/Input/Input.h"
#include "Network/Server/WSclient.h"
#include "Network/Server/CSMapServer.h"
#include "Core/Utilities/Log/muConsoleDebug.h"
#include "UI/NewUI/NewUISystem.h"
#include "Audio/DSPlaySound.h"
#include "App/Platform/Windows/Winmain.h"
#include "SceneCommon.h"
#include "Camera/CameraUtility.h"
#include "Camera/CameraManager.h"
#include "Engine/Object/ZzzOpenData.h"
#include "LoginScene.h"
#include "Camera/CameraProjection.h"
#ifdef _EDITOR
#include "Camera/CameraMode.h"
#include "Camera/FrustumRenderer.h"
#endif

// External declarations
extern EGameScene       SceneFlag;
extern int              ErrorMessage;
extern CHARACTER        CharacterView;
extern int              SelectedCharacter;
extern int              g_iKeyPadEnable;
extern int              g_iChatInputType;
extern CUITextInputBox* g_pSinglePasswdInputBox;
extern BOOL             g_bIMEBlock;
extern DWORD            g_dwBKConv;
extern DWORD            g_dwBKSent;
extern HWND             g_hWnd;
extern CErrorReport     g_ErrorReport;
extern double           WorldTime;
extern int              MouseX;
extern int              MouseY;
extern vec3_t           MouseTarget;

// Forward declaration
BOOL Util_CheckOption(std::wstring lpszCommandLine, wchar_t cOption, std::wstring& lpszString);

void StartGame()
{
    {
        if (SelectedHero < 0 || SelectedHero >= MAX_CHARACTERS_PER_ACCOUNT)
        {
            return;
        }

        if (CTLCODE_01BLOCKCHAR & CharactersClient[SelectedHero].CtlCode)
            CUIMng::Instance().PopUpMsgWin(MESSAGE_BLOCKED_CHARACTER);
        else
        {
            CharacterAttribute->Level = CharactersClient[SelectedHero].Level;
            CharacterAttribute->Class = CharactersClient[SelectedHero].Class;
            CharacterAttribute->Skin  = CharactersClient[SelectedHero].Skin;
            ::wcscpy_s(CharacterAttribute->Name, MAX_USERNAME_SIZE + 1, CharactersClient[SelectedHero].ID);

            ::ReleaseCharacterSceneData();
            InitLoading = false;
            SceneFlag   = LOADING_SCENE;
        }
    }
}

void CreateCharacterScene()
{
    g_pNewUIMng->ResetActiveUIObj();

    EnableMainRender = true;
    MouseOnWindow    = false;
    ErrorMessage     = 0;

    gMapManager.WorldActive = WD_74NEW_CHARACTER_SCENE;

    gMapManager.LoadWorld(gMapManager.WorldActive);
    OpenCharacterSceneData();

    CreateCharacterPointer(&CharacterView, MODEL_FACE + 1, 0, 0);
    CharacterView.Class       = CLASS_KNIGHT;
    CharacterView.SkinIndex   = gCharacterManager.GetSkinModelIndex(CLASS_KNIGHT);
    CharacterView.Object.Kind = 0;

    SelectedHero = -1;
    CUIMng::Instance().CreateCharacterScene();

    ClearInventory();
    CharacterAttribute->SkillNumber = 0;

    for (int i = 0; i < MAX_MAGIC; i++)
        CharacterAttribute->Skill[i] = AT_SKILL_UNDEFINED;

    for (int i = EQUIPMENT_WEAPON_RIGHT; i < EQUIPMENT_HELPER; i++)
        CharacterMachine->Equipment[i].Level = 0;

    g_pNewUISystem->HideAll();

    g_iKeyPadEnable  = 0;
    GuildInputEnable = false;
    TabInputEnable   = false;
    GoldInputEnable  = false;
    InputEnable      = true;
    ClearInput();
    InputIndex     = 0;
    InputTextWidth = 90;
    InputNumber    = 1;

    for (int i = 0; i < MAX_WHISPER; i++)
    {
        g_pChatListBox->AddText(L"", L"", SEASON3B::TYPE_WHISPER_MESSAGE);
    }

    HIMC  hIMC = ImmGetContext(g_hWnd);
    DWORD Conversion, Sentence;

    Conversion = IME_CMODE_NATIVE;
    Sentence   = IME_SMODE_NONE;

    g_bIMEBlock = FALSE;
    RestoreIMEStatus();
    ImmSetConversionStatus(hIMC, Conversion, Sentence);
    ImmGetConversionStatus(hIMC, &g_dwBKConv, &g_dwBKSent);
    SaveIMEStatus();
    ImmReleaseContext(g_hWnd, hIMC);
    g_bIMEBlock = TRUE;

    g_ErrorReport.Write(L"> Character scene init success.\r\n");
}

void NewMoveCharacterScene()
{
    if (CurrentProtocolState < RECEIVE_CHARACTERS_LIST)
    {
        return;
    }

    if (!InitCharacterScene)
    {
        InitCharacterScene = true;
        CreateCharacterScene();
    }
    InitTerrainLight();
    MoveObjects();
    MoveMounts();

    // Update camera BEFORE checking character visibility
    MoveCamera();

    // Now check character visibility with updated frustum
    MoveCharactersClient();
    RunCharacterCostumes();
    MoveCharacterClient(&CharacterView);

    MoveEffects();
    MoveJoints();
    MoveParticles();
    MoveSprites();
    MoveBoids();

    ThePetProcess().UpdatePets();

#if defined _DEBUG || defined FOR_WORK
    std::wstring lpszTemp = {0};
    if (::Util_CheckOption(::GetCommandLine(), L'c', lpszTemp))
    {
        SelectedHero = ::_wtoi(lpszTemp.c_str());
        ::StartGame();
    }
#endif

    CInput& rInput = CInput::Instance();
    CUIMng& rUIMng = CUIMng::Instance();

    if (rInput.IsKeyDown(VK_RETURN))
    {
        if (!(rUIMng.m_MsgWin.IsShow() || rUIMng.m_CharMakeWin.IsShow() || rUIMng.m_SysMenuWin.IsShow() ||
              g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_OPTION)) &&
            SelectedHero > -1 && SelectedHero < MAX_CHARACTERS_PER_ACCOUNT)
        {
            ::PlayBuffer(SOUND_CLICK01);

            if (SelectedCharacter >= 0 && SelectedCharacter < MAX_CHARACTERS_PER_ACCOUNT)
                SelectedHero = SelectedCharacter;

            ::StartGame();
        }
    }
    // ESC menu toggle is handled by CUIMng::Update()

    if (rUIMng.IsCursorOnUI())
    {
        return;
    }

    if (rInput.IsLBtnDbl() && rUIMng.m_CharSelMainWin.IsShow())
    {
        if (SelectedCharacter < 0 || SelectedCharacter >= MAX_CHARACTERS_PER_ACCOUNT)
        {
            return;
        }

        SelectedHero = SelectedCharacter;
        ::StartGame();
    }
    else if (rInput.IsLBtnDn())
    {
        if (SelectedCharacter < 0 || SelectedCharacter >= MAX_CHARACTERS_PER_ACCOUNT)
            SelectedHero = -1;
        else
            SelectedHero = SelectedCharacter;
        rUIMng.m_CharSelMainWin.UpdateDisplay();
    }

    g_ConsoleDebug->UpdateMainScene();
}

// Frame the whole drawable, including the area behind the footer. BeginOpengl
// accepts reference units, not drawable pixels; its default rectangle is full size.
static void SetupCharacterSceneViewport()
{
    MoveMainCamera();
    glColor3f(1.f, 1.f, 1.f);
    SetClearColor(0.f, 0.f, 0.f, 1.f);
    BeginOpengl();

    // CreateFrustrum expects horizontal/vertical half-extents relative to
    // tan(vertical FOV / 2). Use the same physical aspect as the projection.
    CreateFrustrum(static_cast<float>(WindowWidth) / static_cast<float>(WindowHeight), 1.f, g_Camera.Position);
    CameraProjection::ScreenToWorldRay(g_Camera, MouseX, MouseY, MouseTarget);

    // Reset character positions and lighting
    for (int i = 0; i < MAX_CHARACTERS_PER_ACCOUNT; i++)
    {
        CharactersClient[i].Object.Position[2] = 163.0f;
        Vector(0.0f, 0.0f, 0.0f, CharactersClient[i].Object.Light);
    }
}

/**
 * @brief Applies lighting to the currently selected character.
 */
static void ApplySelectedCharacterLighting()
{
    if (SelectedHero < 0 || SelectedHero >= MAX_CHARACTERS_PER_ACCOUNT)
        return;

    OBJECT* o = &CharactersClient[SelectedHero].Object;
    if (!o->Live)
        return;

    EnableAlphaBlend();
    vec3_t Light;
    Vector(1.0f, 1.0f, 1.0f, Light);
    Vector(1.0f, 1.0f, 1.0f, o->Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 1, PrimaryTerrainLight);
    DisableAlphaBlend();
}

/**
 * @brief Renders all 3D elements for the character selection scene.
 */
static void RenderCharacterScene3D()
{
    // DXP-16 increment 1: terrain has a real D3D11 path now -- call unconditionally.
    // DXP-16 increment 2: RenderObjects() (BMD static world meshes) joins it.
    // DXP-16 increment 3: RenderCharactersClient()/RenderMount() join it too (see LoginScene.cpp's
    RenderTerrain(false);
    RenderObjects();
    RenderCharactersClient();
    RenderMount();

    if (!CUIMng::Instance().IsCursorOnUI())
        Input::Selection::SelectObjects();

    RenderBlurs();
    RenderJoints();
    RenderEffects();
    ThePetProcess().RenderPets();
    RenderBoids();
    RenderObjects_AfterCharacter();
    CheckSprites();
}

/**
 * @brief Renders special effects for the selected character (aurora, particles).
 */
static void RenderSelectedCharacterEffects()
{
    if (SelectedHero == -1)
        return;

    OBJECT* o = &CharactersClient[SelectedHero].Object;
    if (!o->Live)
        return;

    // Aurora luminance pulses between (BASE - AMPLITUDE) and (BASE + AMPLITUDE)
    // with period ~2π / FREQUENCY ms.
    constexpr float AURORA_FREQUENCY      = 0.0015f;
    constexpr float AURORA_AMPLITUDE      = 0.3f;
    constexpr float AURORA_BASE_LUMINANCE = 0.5f;

    vec3_t vLight;
    Vector(1.0f, 1.0f, 1.f, vLight);
    float fLumi = sinf(WorldTime * AURORA_FREQUENCY) * AURORA_AMPLITUDE + AURORA_BASE_LUMINANCE;
    Vector(fLumi * vLight[0], fLumi * vLight[1], fLumi * vLight[2], vLight);

    EnableAlphaBlend();
    RenderTerrainAlphaBitmap(BITMAP_GM_AURORA, o->Position[0], o->Position[1], 1.8f, 1.8f, vLight, WorldTime * 0.01f);
    RenderTerrainAlphaBitmap(BITMAP_GM_AURORA, o->Position[0], o->Position[1], 1.2f, 1.2f, vLight, -WorldTime * 0.01f);
    DisableAlphaBlend();

    float Rotation = (int)WorldTime % 3600 / (float)10.f;
    Vector(0.15f, 0.15f, 0.15f, o->Light);
    CreateParticleFpsChecked(BITMAP_EFFECT, o->Position, o->Angle, o->Light, 4);
    CreateParticleFpsChecked(BITMAP_EFFECT, o->Position, o->Angle, o->Light, 5);

    g_csMapServer.SetHeroID((wchar_t*)CharactersClient[SelectedHero].ID);
}

/**
 * @brief Renders UI elements for character selection scene.
 */
static void RenderCharacterSceneUI()
{
    BeginSprite();
    RenderSprites();
    RetireSprites();
    RenderParticles();
    RenderPoints();
    EndSprite();

    BeginBitmap();
    RenderInfomation();

#ifdef ENABLE_EDIT
    RenderDebugWindow();
#endif

    EndBitmap();
}

/**
 * @brief Main rendering function for the character selection scene.
 *
 * Orchestrates the complete rendering pipeline:
 * 1. Viewport setup and character positioning
 * 2. Character lighting application
 * 3. Character height adjustment
 * 4. 3D world rendering
 * 5. Selected character effects
 * 6. UI rendering
 *
 * @param hDC Device context (unused but required by interface)
 * @return true if rendering succeeded, false if scene not initialized
 */
bool NewRenderCharacterScene(HDC hDC)
{
    if (!InitCharacterScene || WindowWidth == 0 || WindowHeight == 0)
    {
        return false;
    }
    if (CurrentProtocolState < RECEIVE_CHARACTERS_LIST)
    {
        return false;
    }

    FogEnable = true;

    SetupCharacterSceneViewport();
    ApplySelectedCharacterLighting();
    RenderCharacterScene3D();
    RenderSelectedCharacterEffects();

#ifdef _EDITOR
    if (CameraManager::Instance().GetCurrentMode() == CameraMode::FreeFly)
    {
        ICamera* spectated = CameraManager::Instance().GetSpectatedCamera();
        if (spectated)
            RenderFrustumWireframe(spectated->GetFrustum());
    }
#endif

    RenderCharacterSceneUI();

    // Handle option window in login/character scenes (can't use full g_pNewUISystem update)
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_OPTION))
    {
        g_pOption->UpdateMouseEvent();
        g_pOption->UpdateKeyEvent();
        BeginBitmap();
        g_pOption->Render();
        EndBitmap();
    }

    // Match the in-game scene: the game cursor must be the final UI layer.
    // Otherwise the opaque Options window hides it while the OS cursor is off.
    BeginBitmap();
    RenderCursor();
    EndBitmap();

    EndOpengl();

    return true;
}
