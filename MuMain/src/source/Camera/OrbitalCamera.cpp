// OrbitalCamera.cpp - Spherical coordinate orbital camera implementation

#include "stdafx.h"
#include "OrbitalCamera.h"
#include "CameraManager.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Engine/Object/ZzzCharacter.h"
#include <cmath>

#include "UI/Legacy/UIControls.h"
#include "Data/GameConfig/GameConfig.h"
#include "CameraDebugLog.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// External globals
extern int  MouseWheel;
extern bool MouseMButton;
extern bool MouseMButtonPush;
extern int  MouseX;
extern int  MouseY;
// Hero is declared in ZzzCharacter.h as CHARACTER*

#ifdef _EDITOR
// DevEditor per-camera config override (global scope required for extern "C").
extern "C" bool DevEditor_IsCameraOverrideEnabled(const char* cameraName);
extern "C" void DevEditor_ApplyCameraOverride(const char* cameraName, CameraConfig* cfg);
extern "C" bool DevEditor_GetOrbitalHullTrapezoid(float* outFarDist, float* outFarWidth, float* outNearDist,
                                                  float* outNearWidth);
#endif

namespace
{
// Match the natural-pyramid near-edge width used by ZzzLodTerrain's Orbital
// path so FreeFly-spectator hull equals the active-render hull.
constexpr float NATURAL_NEAR_HALF_WIDTH = 400.0f;

// Fallback orbit-origin parameters used by non-MainScene activation.
// We synthesize a "static camera" and ray-cast from it to find where to
// place the orbit pivot at the character's Z height.
constexpr float NON_CHAR_STATIC_CAM_HEIGHT_OFFSET = 300.0f;  // above the character
constexpr float NON_CHAR_STATIC_CAM_PITCH         = -45.0f;

// Sanity-check ranges for ray-cast intersection t values (world units).
constexpr float ORBIT_ORIGIN_MAX_T = 5000.0f;
constexpr float LOOKAT_MAX_T       = 2000.0f;
}

OrbitalCamera::OrbitalCamera(CameraState& state)
    : m_State(state), m_pDefaultCamera(std::make_unique<DefaultCamera>(state)),
      m_Config(CameraConfig::ForMainSceneOrbitalCamera())  // OrbitalCamera defaults to extended visibility
      ,
      m_bInitialOffsetSet(false), m_BaseYaw(0.0f), m_BasePitch(0.0f), m_DeltaYaw(0.0f), m_DeltaPitch(0.0f),
      m_Radius((float)GameConfig::GetInstance().GetZoom()), m_LastSceneFlag(-1)  // Phase 5: Initialize to invalid scene
      ,
      m_bJustActivated(false)  // Initialize activation flag
{
    IdentityVector3D(m_Target);
    IdentityVector3D(m_InitialCameraOffset);

    // OrbitalCamera owns its own frustum; suppress redundant rebuilds inside m_pDefaultCamera.
    m_pDefaultCamera->SetFrustumUpdateEnabled(false);

    // Sync ViewFar with loaded zoom level
    UpdateConfigForView();
}

void OrbitalCamera::Reset()
{
    m_BaseYaw           = 0.0f;
    m_BasePitch         = 0.0f;
    m_DeltaYaw          = 0.0f;
    m_DeltaPitch        = 0.0f;
    m_Radius            = (float)GameConfig::GetInstance().GetZoom();
    m_Input.Rotating    = false;
    m_bInitialOffsetSet = false;
    // Phase 5: Reset scene tracking to force config reload
    m_LastSceneFlag = -1;
    InvalidateFrustumCache();
    m_pDefaultCamera->Reset();
}

void OrbitalCamera::ResetView()
{
    // F11: drop the player's accumulated rotation and zoom radius back to
    // defaults. Yaw/pitch base stays as-is so the camera's "anchor angle"
    // for this orbit isn't lost — only the user-driven deltas are zeroed.
    m_DeltaYaw   = 0.0f;
    m_DeltaPitch = 0.0f;
    m_Radius     = DEFAULT_RADIUS;
    UpdateConfigForView();
    InvalidateFrustumCache();
    UpdateFrustum();
}

void OrbitalCamera::ResetForScene(EGameScene scene)
{
    // Save current zoom before scene transition
    GameConfig::GetInstance().SetZoom((int)m_Radius);
    GameConfig::GetInstance().Save();

    // Phase 5: Proper scene-specific reset using switch statement
    switch (scene)
    {
        case CHARACTER_SCENE:
        case MAIN_SCENE:
            LoadConfigForScene(scene);
            ApplyConfigToState();

            // Reset orbital parameters for new scene
            m_DeltaYaw          = 0.0f;
            m_DeltaPitch        = 0.0f;
            m_Radius            = (float)GameConfig::GetInstance().GetZoom();
            m_bInitialOffsetSet = false;
            break;

        case LOG_IN_SCENE:
        case SERVER_LIST_SCENE:
        case WEBZEN_SCENE:
        case LOADING_SCENE:
        default:
            LoadConfigForScene(scene);
            ApplyConfigToState();
            break;
    }

    // Update target immediately with new scene context
    UpdateTarget();
    InvalidateFrustumCache();

    // Force DefaultCamera to recalculate as well
    m_pDefaultCamera->ResetForScene(scene);
}

void OrbitalCamera::LoadConfigForScene(EGameScene scene)
{
    switch (scene)
    {
        case CHARACTER_SCENE:
            m_Config = CameraConfig::ForCharacterScene();
            break;
        case MAIN_SCENE:
            m_Config = CameraConfig::ForMainSceneOrbitalCamera();
            break;
        default:
            m_Config = CameraConfig::ForMainSceneOrbitalCamera();
            break;
    }
}

void OrbitalCamera::ApplyConfigToState()
{
    extern unsigned int WindowWidth, WindowHeight;
    float               aspect = (WindowHeight > 0) ? ((float)WindowWidth / (float)WindowHeight) : 1.0f;
    m_State.ViewFar            = m_Config.farPlane;
    m_State.FOV                = HFovToVFov(m_Config.hFov, aspect);
    m_State.TopViewEnable      = false;
}

void OrbitalCamera::OnActivate(const CameraState& previousState)
{
    extern EGameScene SceneFlag;

    CAMERA_LOG(
        "[CAM] OrbitalCamera::OnActivate - Scene=%d, PrevPos=(%.1f,%.1f,%.1f), PrevAngle=(%.1f,%.1f,%.1f), PrevDist=%.0f",
        (int)SceneFlag, previousState.Position[0], previousState.Position[1], previousState.Position[2],
        previousState.Angle[0], previousState.Angle[1], previousState.Angle[2], previousState.Distance);

    // Step 1: Load config (don't use ResetForScene — it would call UpdateTarget with wrong pos)
    LoadConfigForScene(SceneFlag);
    ApplyConfigToState();
    CAMERA_LOG("[CAM]   Config: Far=%.0f, hFOV=%.1f, TerrainCull=%.0f", m_Config.farPlane, m_Config.hFov,
               m_Config.terrainCullRange);

    // Step 2: Update target to Hero/Character position
    UpdateTarget();

    // Step 3: Either inherit the previous camera pose (MainScene) or ray-cast from a static
    // camera pose to find a sensible orbit origin (CharacterScene/LoginScene).
    if (SceneFlag == MAIN_SCENE)
    {
        VectorCopy(previousState.Position, m_State.Position);
        VectorCopy(previousState.Angle, m_State.Angle);
        CAMERA_LOG("[CAM]   MainScene: Inherited Pos=(%.1f,%.1f,%.1f), Angle=(%.1f,%.1f,%.1f)", m_State.Position[0],
                   m_State.Position[1], m_State.Position[2], m_State.Angle[0], m_State.Angle[1], m_State.Angle[2]);
    }
    else
    {
        CalculateOrbitOriginForStaticScene(SceneFlag, previousState);
    }

    // Step 4: Compute look-at point and initialize orbital parameters from it
    m_DeltaYaw   = 0.0f;
    m_DeltaPitch = 0.0f;

    vec3_t lookAtPoint;
    CalculateLookAtPoint(SceneFlag, lookAtPoint);
    InitializeOrbitalFromCurrentState(lookAtPoint, previousState);

    // Apply zoom-scaled farPlane / cull ranges now, before the first render.
    UpdateConfigForView();

    // Step 5: Materialize the orbital pose synchronously so frame 1 already
    // renders at m_Target ± (m_InitialCameraOffset · zoomScale). Without
    // this call frame 1 would render the inherited (previous-camera)
    // position and the user would see a brief one-frame "animation" as
    // frame 2 snaps to the orbital pose.
    if (SceneFlag == MAIN_SCENE)
        ComputeCameraTransform();
    else
        m_State.UpdateMatrix();

    // Sync to g_Camera so the global state matches what we just produced.
    SyncStateToGlobalCamera();

    // Step 6: Initialize frustum and scene tracking
    InvalidateFrustumCache();
    UpdateFrustum();
    m_LastSceneFlag = (int)SceneFlag;

    // Skip DefaultCamera's first-frame update so our inherited pose isn't overwritten
    m_bJustActivated = true;

    // Sync the internal DefaultCamera's mount state immediately so
    // GetMountCameraOffset() returns the correct value — without this,
    // on the first-ever activation the internal DefaultCamera hasn't run
    // Update() yet and would return 0 even though the inherited position
    // already has the offset baked in from the main DefaultCamera.
    m_pDefaultCamera->SyncMountOffset();
    m_ActivationMountOffset = m_pDefaultCamera->GetMountCameraOffset();
}

void OrbitalCamera::CalculateOrbitOriginForStaticScene(EGameScene scene, const CameraState& previousState)
{
    // CharacterScene/LoginScene: DefaultCamera uses static hardcoded positions, not
    // character-relative. Inheriting them would place the camera far from the orbit pivot,
    // so instead we ray-cast from the static camera through its forward direction to
    // find where on the character's Z plane to place the pivot.

    vec3_t staticCameraPos, staticCameraAngle;
    if (scene == CHARACTER_SCENE)
    {
        staticCameraPos[0]   = CharacterSceneCamera::POSITION_X;
        staticCameraPos[1]   = CharacterSceneCamera::POSITION_Y;
        staticCameraPos[2]   = CharacterSceneCamera::POSITION_Z;
        staticCameraAngle[0] = CharacterSceneCamera::ANGLE_PITCH;
        staticCameraAngle[1] = 0.0f;
        staticCameraAngle[2] = CharacterSceneCamera::ANGLE_ROLL;
    }
    else
    {
        // LoginScene/others: synthesize a camera above the character
        VectorCopy(m_Target, staticCameraPos);
        staticCameraPos[2] += NON_CHAR_STATIC_CAM_HEIGHT_OFFSET;
        staticCameraAngle[0] = NON_CHAR_STATIC_CAM_PITCH;
        staticCameraAngle[1] = 0.0f;
        staticCameraAngle[2] = 0.0f;
    }

    float Matrix[3][4];
    AngleMatrix(staticCameraAngle, Matrix);
    vec3_t forward = {Matrix[1][0], Matrix[1][1], Matrix[1][2]};
    VectorNormalize(forward);

    // Ray from static camera to the character's Z plane
    constexpr float MIN_RAY_Z_COMPONENT = 1e-6f;
    float           targetZ             = m_Target[2];
    vec3_t          orbitOrigin;
    VectorCopy(m_Target, orbitOrigin);
    if (fabsf(forward[2]) > MIN_RAY_Z_COMPONENT)
    {
        float rayDistance = (targetZ - staticCameraPos[2]) / forward[2];
        if (rayDistance > 0.0f && rayDistance < ORBIT_ORIGIN_MAX_T)
        {
            orbitOrigin[0] = staticCameraPos[0] + rayDistance * forward[0];
            orbitOrigin[1] = staticCameraPos[1] + rayDistance * forward[1];
            orbitOrigin[2] = targetZ;
        }
    }

    // Inherit the previous camera pose, but orbit around the calculated origin
    VectorCopy(previousState.Position, m_State.Position);
    VectorCopy(previousState.Angle, m_State.Angle);
    VectorCopy(orbitOrigin, m_Target);

    CAMERA_LOG(
        "[CAM]   CharScene: StaticCam=(%.1f,%.1f,%.1f), CalcOrigin=(%.1f,%.1f,%.1f), InheritedPos=(%.1f,%.1f,%.1f)",
        staticCameraPos[0], staticCameraPos[1], staticCameraPos[2], orbitOrigin[0], orbitOrigin[1], orbitOrigin[2],
        m_State.Position[0], m_State.Position[1], m_State.Position[2]);
}

void OrbitalCamera::CalculateLookAtPoint(EGameScene scene, vec3_t outLookAt) const
{
    // For CharacterScene/LoginScene, m_Target already IS the orbit pivot (set above).
    if (scene != MAIN_SCENE)
    {
        VectorCopy(m_Target, outLookAt);
        return;
    }

    // MainScene: project forward from the inherited camera pose onto the Hero's Z plane
    // to find what point the camera was actually looking at.
    float Matrix[3][4];
    AngleMatrix(m_State.Angle, Matrix);
    vec3_t forward = {Matrix[1][0], Matrix[1][1], Matrix[1][2]};
    VectorNormalize(forward);

    constexpr float MIN_RAY_Z_COMPONENT = 1e-6f;
    float           targetZ             = m_Target[2];
    VectorCopy(m_Target, outLookAt);
    if (!(fabsf(forward[2]) > MIN_RAY_Z_COMPONENT))
        return;

    float rayDistance = (targetZ - m_State.Position[2]) / forward[2];
    if (rayDistance > 0.0f && rayDistance < LOOKAT_MAX_T)
    {
        outLookAt[0] = m_State.Position[0] + rayDistance * forward[0];
        outLookAt[1] = m_State.Position[1] + rayDistance * forward[1];
        outLookAt[2] = targetZ;
    }
}

void OrbitalCamera::InitializeOrbitalFromCurrentState(const vec3_t lookAtPoint, const CameraState& previousState)
{
    // Capture the offset from the *current m_Target* (= Hero, as set by
    // UpdateTarget() before this call) — NOT from lookAtPoint. The
    // orbital camera's pivot is m_Target, and UpdateTarget() will keep
    // re-setting it to Hero every frame. If we anchored the offset to
    // lookAtPoint here and overwrote m_Target = lookAtPoint, the very
    // next frame UpdateTarget would snap m_Target back to Hero and the
    // camera would jump by (Hero − lookAtPoint) — visible as a one-frame
    // character teleport on F9 switch.
    //
    // lookAtPoint is kept as a parameter for the static-scene path
    // (CalculateOrbitOriginForStaticScene already overwrote m_Target with
    // its own pivot before calling us), but for the MainScene path it is
    // only used by SyncMountOffset / logging.
    m_InitialCameraOffset[0] = m_State.Position[0] - m_Target[0];
    m_InitialCameraOffset[1] = m_State.Position[1] - m_Target[1];
    m_InitialCameraOffset[2] = m_State.Position[2] - m_Target[2];
    m_bInitialOffsetSet      = true;

    // Diagnostic distances for logging (horizontal matches DefaultCamera's distance convention)
    float dx                 = m_InitialCameraOffset[0];
    float dy                 = m_InitialCameraOffset[1];
    float horizontalDistance = sqrtf(dx * dx + dy * dy);
    float fullDistance       = sqrtf(m_InitialCameraOffset[0] * m_InitialCameraOffset[0] +
                                     m_InitialCameraOffset[1] * m_InitialCameraOffset[1] +
                                     m_InitialCameraOffset[2] * m_InitialCameraOffset[2]);

    // Load radius from config so zoom persists across activations
    m_Radius = (float)GameConfig::GetInstance().GetZoom();
    m_Radius = std::clamp(m_Radius, MIN_RADIUS, MAX_RADIUS);

    CAMERA_LOG("[CAM]   LookAtPoint: (%.1f,%.1f,%.1f), Target (Hero): (%.1f,%.1f,%.1f)", lookAtPoint[0], lookAtPoint[1],
               lookAtPoint[2], m_Target[0], m_Target[1], m_Target[2]);
    CAMERA_LOG("[CAM]   InitialOffset (to Target): (%.1f,%.1f,%.1f)", m_InitialCameraOffset[0],
               m_InitialCameraOffset[1], m_InitialCameraOffset[2]);
    CAMERA_LOG("[CAM]   HorizontalDist=%.1f, FullDist=%.1f, m_Radius=%.1f, prevDist=%.1f", horizontalDistance,
               fullDistance, m_Radius, previousState.Distance);
}

void OrbitalCamera::SyncStateToGlobalCamera()
{
    VectorCopy(m_State.Position, g_Camera.Position);
    VectorCopy(m_State.Angle, g_Camera.Angle);
    g_Camera.FOV     = m_State.FOV;
    g_Camera.ViewFar = m_Config.farPlane;
}

void OrbitalCamera::OnDeactivate()
{
    m_Input.Rotating = false;

    // Save zoom level to config.ini
    GameConfig::GetInstance().SetZoom((int)m_Radius);
    GameConfig::GetInstance().Save();
}

bool OrbitalCamera::Update()
{
    // Phase 5: Detect scene transitions and properly reset for new scene
    extern EGameScene SceneFlag;
    if (m_LastSceneFlag != (int)SceneFlag)
    {
        // Scene changed - use dedicated reset function
        m_LastSceneFlag = (int)SceneFlag;
        ResetForScene(SceneFlag);
    }

    if (!m_bJustActivated)
        HandleInput();

    UpdateTarget();

    // First, let DefaultCamera calculate the base camera position
    // EXCEPT on the first frame after activation - we want to preserve inherited position
    bool skipTransformThisFrame = m_bJustActivated;

    if (!m_bJustActivated)
    {
        m_pDefaultCamera->Update();
    }
    else
    {
        // First frame after activation - skip DefaultCamera update to preserve inherited state
        CAMERA_LOG(
            "[CAM] OrbitalCamera: Skipping DefaultCamera update on first frame. Current Pos=(%.1f,%.1f,%.1f), Angle=(%.1f,%.1f,%.1f)",
            m_State.Position[0], m_State.Position[1], m_State.Position[2], m_State.Angle[0], m_State.Angle[1],
            m_State.Angle[2]);
        m_bJustActivated = false;  // Clear flag for next frame
    }

    // Then modify it with our orbital transformations.
    // BUT skip ComputeCameraTransform on first frame to preserve inherited position
    if (!skipTransformThisFrame)
    {
        ComputeCameraTransform();

        // Apply mount camera offset as a DELTA from a fixed activation baseline.
        //
        // m_ActivationMountOffset is captured once at OnActivate and is intentionally
        // never updated while the orbital camera is active — it is a *reference
        // point*, not a "current" value. The reasoning:
        //
        //   - At activation, the inherited pose already had m_ActivationMountOffset
        //     baked into Position[2] (DefaultCamera applied it before handoff). The
        //     spherical (BaseYaw, BasePitch, Radius) we derived from that pose
        //     therefore reproduces an inheritedZ that includes the activation offset.
        //   - GetMountCameraOffset() is the DefaultCamera's current (lerped) offset,
        //     updated by AdjustHeroHeight() each frame.
        //   - mountDelta = current - activation. While the player is in the same
        //     mount state as activation, delta == 0 and Z matches the inherited pose.
        //     When the player dismounts, current → 0 and delta → -activation, so the
        //     camera correctly drops by the lost mount lift. When they remount,
        //     delta returns to 0 and the camera returns to the activation height.
        //
        // Updating m_ActivationMountOffset on mount changes (a reasonable-sounding
        // "fix" against staleness) would make delta always 0 and freeze the camera
        // height across mount/dismount transitions — the opposite of what we want.
        float mountDelta = m_pDefaultCamera->GetMountCameraOffset() - m_ActivationMountOffset;
        if (fabsf(mountDelta) > 0.5f)
            m_State.Position[2] += mountDelta;

        // Rebuild frustum only after final camera Z (including mountDelta) is applied.
        UpdateFrustumIfDirty();

        // Clamp m_DeltaPitch based on what was actually achieved
        // If we tried to pitch but didn't move much, we're stuck at a constraint
        // This prevents accumulation when hitting ground/ceiling
        const float tolerance = 0.1f;
        if (std::abs(m_DeltaPitch - m_Input.LastEffectivePitch) > tolerance)
        {
            // We tried to pitch more but hit a constraint, clamp to effective value
            m_DeltaPitch = m_Input.LastEffectivePitch;
        }
    }

#ifdef _EDITOR
    // Debug text rendering to verify camera values (editor only)
    {
        g_pRenderText->SetFont(g_hFixFont);
        g_pRenderText->SetTextColor(255, 255, 0, 255);  // Yellow text
        g_pRenderText->SetBgColor(0, 0, 0, 180);        // Semi-transparent black background

        wchar_t   debugText[256];
        int       yPos       = 10;
        const int lineHeight = 15;

        // Camera type and scene
        swprintf(debugText, 256, L"Camera: OrbitalCamera | Scene: %d", (int)SceneFlag);
        g_pRenderText->RenderText(10, yPos, debugText);
        yPos += lineHeight;

        // State values
        swprintf(debugText, 256, L"State.ViewFar: %.0f | State.FOV: %.1f", m_State.ViewFar, m_State.FOV);
        g_pRenderText->RenderText(10, yPos, debugText);
        yPos += lineHeight;

        // Config values
        swprintf(debugText, 256, L"Config.farPlane: %.0f | Config.hFov: %.1f", m_Config.farPlane, m_Config.hFov);
        g_pRenderText->RenderText(10, yPos, debugText);
        yPos += lineHeight;

        // Near plane and culling
        swprintf(debugText, 256, L"Config.nearPlane: %.0f | Config.terrainCullRange: %.0f", m_Config.nearPlane,
                 m_Config.terrainCullRange);
        g_pRenderText->RenderText(10, yPos, debugText);
        yPos += lineHeight;

        // Orbital-specific values
        swprintf(debugText, 256, L"Radius: %.0f | DeltaYaw: %.1f | DeltaPitch: %.1f", m_Radius, m_DeltaYaw,
                 m_DeltaPitch);
        g_pRenderText->RenderText(10, yPos, debugText);
        yPos += lineHeight;

        // Rendering value (what BeginOpengl actually uses)
        swprintf(debugText, 256, L"g_Camera.ViewFar (rendering): %.0f", g_Camera.ViewFar);
        g_pRenderText->RenderText(10, yPos, debugText);
    }
#endif

    return false;  // Camera not locked
}

void OrbitalCamera::HandleInput()
{
    // Mouse wheel zoom. Always consume the wheel even when locked so a
    // tick received while F10-locked doesn't leak through on unlock.
    if (MouseWheel != 0)
    {
        const int wheel = MouseWheel;
        MouseWheel      = 0;

        if (!CameraManager::Instance().IsZoomLocked())
        {
            // 150 units/tick is intentionally a touch faster than the
            // Default-camera ladder step (100 distance/rung) so continuous
            // orbital zoom doesn't feel sluggish over the wider radius
            // range. MouseWheel is already normalized to ticks in Winmain,
            // so multiplying by it preserves multi-tick scrolls.
            const float zoomSpeed = 150.0f;
            m_Radius -= wheel * zoomSpeed;
            m_Radius = std::clamp(m_Radius, MIN_RADIUS, MAX_RADIUS);
        }
    }

    // Middle mouse drag rotation - only rotate when button is held AND mouse moves
    // Check if button is currently pressed (not just was pressed)
    bool buttonHeld = MouseMButton;

    if (buttonHeld)
    {
        if (!m_Input.Rotating)
        {
            // Button just pressed - record starting position
            m_Input.Rotating   = true;
            m_Input.LastMouseX = MouseX;
            m_Input.LastMouseY = MouseY;
        }
        else
        {
            // Button held - only rotate if mouse actually moved
            int deltaX = MouseX - m_Input.LastMouseX;
            int deltaY = MouseY - m_Input.LastMouseY;

            // Only apply rotation if there's actual mouse movement
            if (deltaX != 0 || deltaY != 0)
            {
                const float sensitivity = 0.5f;
                m_DeltaYaw += deltaX * sensitivity;
                m_DeltaPitch -= deltaY * sensitivity;  // Inverted Y

                // Clamp pitch delta to prevent extreme angles
                float totalPitch = m_BasePitch + m_DeltaPitch;
                if (totalPitch < MIN_PITCH)
                    m_DeltaPitch = MIN_PITCH - m_BasePitch;
                else if (totalPitch > MAX_PITCH)
                    m_DeltaPitch = MAX_PITCH - m_BasePitch;

                // Update last position
                m_Input.LastMouseX = MouseX;
                m_Input.LastMouseY = MouseY;
            }
        }
    }
    else
    {
        // Button released - reset rotation state
        m_Input.Rotating = false;
    }
}

bool OrbitalCamera::IsHeroValid() const
{
    extern CHARACTER* Hero;
    return (Hero != nullptr && Hero->Object.Live);
}

void OrbitalCamera::GetTargetPosition(vec3_t outTarget) const
{
    extern CHARACTER* Hero;
    if (IsHeroValid())
    {
        // Priority 3: Hero exists - use Hero position as target
        VectorCopy(Hero->Object.Position, outTarget);
    }
    else if (Hero != nullptr)
    {
        // Hero exists (e.g. dead/awaiting respawn) - keep Hero position as orbit pivot
        VectorCopy(Hero->Object.Position, outTarget);
    }
    else
    {
        // Priority 4: In CharacterScene, use CharactersClient[0] as target
        extern EGameScene SceneFlag;
        if (SceneFlag == CHARACTER_SCENE)
        {
            extern CHARACTER* CharactersClient;
            if (CharactersClient && CharactersClient[0].Object.Live)
            {
                VectorCopy(CharactersClient[0].Object.Position, outTarget);
                return;
            }
        }

        // Priority 5 (Fallback): Preserve existing non-zero static pivot if already computed;
        // otherwise seed from current camera position.
        if (m_Target[0] != 0.0f || m_Target[1] != 0.0f || m_Target[2] != 0.0f)
        {
            VectorCopy(m_Target, outTarget);
            return;
        }
        VectorCopy(m_State.Position, outTarget);
    }
}

void OrbitalCamera::UpdateTarget()
{
    // Phase 5: Use safe GetTargetPosition() instead of direct Hero access
    GetTargetPosition(m_Target);
}

void OrbitalCamera::ComputeCameraTransform()
{
    // At this point, DefaultCamera has calculated m_State.Position, m_State.Angle, and m_State.ViewFar
    // Save the ViewFar that DefaultCamera calculated (we'll multiply it later)
    float defaultCameraViewFar = m_State.ViewFar;

    // Calculate camera offset relative to character
    float relativeX = m_State.Position[0] - m_Target[0];
    float relativeY = m_State.Position[1] - m_Target[1];
    float relativeZ = m_State.Position[2] - m_Target[2];

    // Save initial offset on first frame (only latch once a non-zero offset is available)
    if (!m_bInitialOffsetSet)
    {
        const float relLen = sqrtf(relativeX * relativeX + relativeY * relativeY + relativeZ * relativeZ);
        if (relLen > 0.001f)
        {
            m_InitialCameraOffset[0] = relativeX;
            m_InitialCameraOffset[1] = relativeY;
            m_InitialCameraOffset[2] = relativeZ;
            m_bInitialOffsetSet      = true;
        }
    }

    // m_Radius is the absolute camera-to-target distance in world units.
    // Normalize the captured direction and scale to m_Radius so the camera
    // sits exactly that far from m_Target — no hidden ratio.
    float offsetX    = m_InitialCameraOffset[0];
    float offsetY    = m_InitialCameraOffset[1];
    float offsetZ    = m_InitialCameraOffset[2];
    float initialLen = sqrtf(offsetX * offsetX + offsetY * offsetY + offsetZ * offsetZ);
    if (initialLen <= 0.001f)
    {
        // Fallback isometric direction when camera pose initially coincided with pivot
        constexpr float kInvSqrt2 = 0.70710678f;
        offsetX                   = 0.0f;
        offsetY                   = -kInvSqrt2;
        offsetZ                   = kInvSqrt2;
        initialLen                = 1.0f;
    }
    float dirScale = m_Radius / initialLen;

    float scaledX = offsetX * dirScale;
    float scaledY = offsetY * dirScale;
    float scaledZ = offsetZ * dirScale;

    // Apply horizontal rotation around Z axis
    float angleRad = m_DeltaYaw * (M_PI / 180.0f);
    float rotatedX = scaledX * cosf(angleRad) - scaledY * sinf(angleRad);
    float rotatedY = scaledX * sinf(angleRad) + scaledY * cosf(angleRad);
    float rotatedZ = scaledZ;

    // Apply vertical pitch rotation
    float horizontalDist   = sqrtf(rotatedX * rotatedX + rotatedY * rotatedY);
    float totalDist        = sqrtf(rotatedX * rotatedX + rotatedY * rotatedY + rotatedZ * rotatedZ);
    float currentElevation = atan2f(rotatedZ, horizontalDist);

    // Calculate additional height offset when zooming in close
    // This makes the camera focus on character's head/upper body instead of feet
    // Increased from 80 to 150 to center character on screen (was showing feet at center)
    const float CAMERA_HEIGHT_OFFSET = 150.0f;
    const float maxHeightOffset      = 270.0f;  // Increased proportionally

    float zoomFactor = 0.0f;
    if (m_Radius < DEFAULT_RADIUS)  // Only add extra offset when zooming in from default
    {
        zoomFactor = (DEFAULT_RADIUS - m_Radius) / (DEFAULT_RADIUS - MIN_RADIUS);
        zoomFactor = std::max(0.0f, std::min(1.0f, zoomFactor));  // Clamp to 0-1
    }

    // Calculate the target offset for current zoom level
    float targetHeightOffset = CAMERA_HEIGHT_OFFSET + ((maxHeightOffset - CAMERA_HEIGHT_OFFSET) * zoomFactor);
    float additionalOffset   = targetHeightOffset - CAMERA_HEIGHT_OFFSET;

    // Check if requested pitch would hit ground or ceiling constraints
    float pitchRad              = m_DeltaPitch * (M_PI / 180.0f);
    float requestedElevation    = currentElevation + pitchRad;
    float requestedVerticalDist = totalDist * sinf(requestedElevation);
    float requestedZ            = m_Target[2] + requestedVerticalDist + additionalOffset;

    const float minCameraHeight     = 50.0f;
    float       finalElevation      = requestedElevation;
    float       effectivePitchDelta = m_DeltaPitch;

    // Clamp to prevent looking too far down (below minimum height)
    if (totalDist > 0.001f && requestedZ < m_Target[2] + minCameraHeight)
    {
        // Calculate maximum downward elevation that keeps us above minimum height
        float maxRelativeZ = minCameraHeight - additionalOffset;
        finalElevation     = asinf(std::clamp(maxRelativeZ / totalDist, -1.0f, 1.0f));

        // Calculate effective pitch delta
        effectivePitchDelta = (finalElevation - currentElevation) * (180.0f / M_PI);
    }

    // Clamp to prevent looking straight down at character (limit to ~80-90 degrees)
    // When camera is directly above, elevation approaches 90 degrees (PI/2)
    // We want to stop before reaching that to keep character visible
    const float maxElevationRad = 90.0f * (M_PI / 180.0f);  // ~90 degrees maximum
    if (finalElevation > maxElevationRad)
    {
        finalElevation      = maxElevationRad;
        effectivePitchDelta = (finalElevation - currentElevation) * (180.0f / M_PI);
    }

    // Apply the final (possibly clamped) elevation
    float newHorizontalDist = totalDist * cosf(finalElevation);
    float newVerticalDist   = totalDist * sinf(finalElevation);

    float xyScale = (horizontalDist > 0.001f) ? (newHorizontalDist / horizontalDist) : 1.0f;
    rotatedX *= xyScale;
    rotatedY *= xyScale;
    rotatedZ = newVerticalDist;

    // Set final camera position with additional height offset
    m_State.Position[0] = m_Target[0] + rotatedX;
    m_State.Position[1] = m_Target[1] + rotatedY;
    m_State.Position[2] = m_Target[2] + rotatedZ + additionalOffset;

    // Modify camera angles - use effective pitch that accounts for ground collision
    m_State.Angle[0] = m_State.Angle[0] + effectivePitchDelta;
    m_State.Angle[1] = 0.0f;
    m_State.Angle[2] = m_State.Angle[2] - m_DeltaYaw;  // Inverted like CustomCamera3D

    // Store the effective pitch for next frame's constraint checking
    m_Input.LastEffectivePitch = effectivePitchDelta;

    // Update transformation matrix
    m_State.UpdateMatrix();

    // Update distance properties
    m_State.Distance       = m_Radius;
    m_State.DistanceTarget = m_Radius;

    // Sync ViewFar and fog distances with current zoom level
    UpdateConfigForView();
}

// ========== Phase 1: Configuration & Frustum Management ==========

void OrbitalCamera::SetConfig(const CameraConfig& config)
{
    m_Config = config;
    InvalidateFrustumCache();
    UpdateFrustum();
}

void OrbitalCamera::UpdateConfigForView()
{
    float        zoomRatio  = m_Radius / DEFAULT_RADIUS;
    CameraConfig baseConfig = CameraConfig::ForMainSceneOrbitalCamera();

    float zoomScale;
    if (zoomRatio >= 1.0f)
    {
        // Zooming OUT: scale up gently
        zoomScale = 1.0f + (zoomRatio - 1.0f) * 0.33f;
    }
    else
    {
        // Zooming IN: reduce proportionally
        zoomScale = 0.5f + (zoomRatio * 0.5f);
    }

    // Scale far plane with zoom only (not pitch).
    // The 2D frustum projection already adapts its shape to the actual camera pitch.
    m_Config.farPlane = baseConfig.farPlane * zoomScale;

    // Sync g_Camera.ViewFar so BeginOpengl uses the updated far plane for
    // projection and percentage-based fog (fog = ViewFar * 80%/90%).
    m_State.ViewFar  = m_Config.farPlane;
    g_Camera.ViewFar = m_Config.farPlane;

    // Restore orbital's FOV. The internal m_pDefaultCamera->Update() call in
    // OrbitalCamera::Update() writes m_State.FOV from its own (default-cam,
    // hFov=40°) config; without this re-assert the orbital frame would
    // render at the narrower default-cam FOV from frame 2 onward.
    extern unsigned int WindowWidth, WindowHeight;
    if (WindowWidth > 0 && WindowHeight > 0)
    {
        float aspect = SafeAspectRatio(WindowWidth, WindowHeight);
        m_State.FOV  = HFovToVFov(m_Config.hFov, aspect);
    }

    // Keep cull ranges in lockstep with farPlane. Previously objectCullRange was
    // set once at config load and never updated, so zooming the camera widened
    // the terrain hull but left object culling at the static initial value.
    m_Config.terrainCullRange = m_Config.farPlane * RENDER_DISTANCE_MULTIPLIER;
    m_Config.objectCullRange  = m_Config.farPlane;
}

float OrbitalCamera::ComputeViewportAspectRatio() const
{
    // Match the viewport aspect ratio that BeginOpengl() passes to SetupPerspective().
    extern unsigned int WindowWidth;
    extern unsigned int WindowHeight;
    extern EGameScene   SceneFlag;
    extern int          GetScreenWidth();

    int refWidth  = REFERENCE_WIDTH;
    int refHeight = REFERENCE_HEIGHT;
    if (SceneFlag == MAIN_SCENE)
    {
        refWidth  = GetScreenWidth();
        refHeight = REFERENCE_HEIGHT;
    }
    else if (SceneFlag == LOG_IN_SCENE)
    {
        refHeight = 430;
    }
    const float viewportWidth  = static_cast<float>(refWidth * WindowWidth) / static_cast<float>(REFERENCE_WIDTH);
    const float viewportHeight = static_cast<float>(refHeight * WindowHeight) / static_cast<float>(REFERENCE_HEIGHT);
    return SafeAspectRatio(viewportWidth, viewportHeight);
}

OrbitalFrustumMath::OrbitalFrustumCacheInput OrbitalCamera::BuildFrustumCacheInput(float aspectRatio) const
{
    OrbitalFrustumMath::OrbitalFrustumCacheInput input;
    input.position[0]      = m_State.Position[0];
    input.position[1]      = m_State.Position[1];
    input.position[2]      = m_State.Position[2];
    input.angleDeg[0]      = m_State.Angle[0];
    input.angleDeg[1]      = m_State.Angle[1];
    input.angleDeg[2]      = m_State.Angle[2];
    input.viewFarUnits     = m_Config.farPlane;
    input.verticalFovDeg   = m_State.FOV;
    input.aspectRatio      = aspectRatio;
    input.nearPlaneUnits   = m_Config.nearPlane;
    input.terrainCullUnits = m_Config.terrainCullRange;
    return input;
}

void OrbitalCamera::InvalidateFrustumCache()
{
    m_FrustumCache.Invalidate();
}

bool OrbitalCamera::NeedsFrustumUpdate() const
{
#ifdef _EDITOR
    if (DevEditor_IsCameraOverrideEnabled("Orbital"))
        return true;

    float overrideFarDist   = 0.0f;
    float overrideFarWidth  = 0.0f;
    float overrideNearDist  = 0.0f;
    float overrideNearWidth = 0.0f;
    if (DevEditor_GetOrbitalHullTrapezoid(&overrideFarDist, &overrideFarWidth, &overrideNearDist, &overrideNearWidth))
        return true;
#endif

    const float aspectRatio = ComputeViewportAspectRatio();
    return m_FrustumCache.IsDirty(BuildFrustumCacheInput(aspectRatio));
}

void OrbitalCamera::UpdateFrustumIfDirty()
{
    if (NeedsFrustumUpdate())
        UpdateFrustum();
}

void OrbitalCamera::UpdateCustom2DHull(const OrbitalFrustumMath::OrbitalAngleTrig& angleTrig, float verticalFovDeg,
                                       float aspectRatio, float terrainCullRangeUnits)
{
    // Inject Orbital's actual 2D terrain-cull hull into m_Frustum so FreeFly
    // spectator (which reads Frustum::Get2DX/Y) sees exactly what Orbital's
    // active-render path uses. Matches ZzzLodTerrain::CreateFrustrum2D logic:
    //   - override on  -> user's trapezoid (farDist/farWidth/nearDist/nearWidth)
    //   - override off -> natural pyramid + 400 half-width at near edge
    float hullFarDist   = 0.0f;
    float hullFarHalfW  = 0.0f;
    float hullNearDist  = 0.0f;
    float hullNearHalfW = 0.0f;

#ifdef _EDITOR
    float ovFarD = 0.0f, ovFarW = 0.0f, ovNearD = 0.0f, ovNearW = 0.0f;
    if (DevEditor_GetOrbitalHullTrapezoid(&ovFarD, &ovFarW, &ovNearD, &ovNearW))
    {
        hullFarDist   = ovFarD;
        hullFarHalfW  = ovFarW * 0.5f;
        hullNearDist  = ovNearD;
        hullNearHalfW = ovNearW * 0.5f;
    }
    else
#endif
    {
        const float tanHalfV = tanf(verticalFovDeg * 0.5f * Q_PI / 180.0f);
        hullFarDist          = terrainCullRangeUnits;
        hullFarHalfW         = tanHalfV * terrainCullRangeUnits * aspectRatio;
        hullNearDist         = 0.0f;
        hullNearHalfW        = NATURAL_NEAR_HALF_WIDTH;
    }

    const float hullFarHalfH  = hullFarHalfW / aspectRatio;
    const float hullNearHalfH = hullNearHalfW / aspectRatio;

    // Build the SAME rotation matrix BeginOpengl produces (Ry(A1) * Rx(A0) * Rz(A2)),
    // reusing the trig values computed for forward/up.
    float rotationMatrix[3][4];
    OrbitalFrustumMath::BuildOrbitalRotationMatrix(angleTrig, rotationMatrix);

    vec3_t viewPts[8];
    Vector(-hullNearHalfW, hullNearHalfH, -hullNearDist, viewPts[0]);
    Vector(hullNearHalfW, hullNearHalfH, -hullNearDist, viewPts[1]);
    Vector(hullNearHalfW, -hullNearHalfH, -hullNearDist, viewPts[2]);
    Vector(-hullNearHalfW, -hullNearHalfH, -hullNearDist, viewPts[3]);
    Vector(-hullFarHalfW, hullFarHalfH, -hullFarDist, viewPts[4]);
    Vector(hullFarHalfW, hullFarHalfH, -hullFarDist, viewPts[5]);
    Vector(hullFarHalfW, -hullFarHalfH, -hullFarDist, viewPts[6]);
    Vector(-hullFarHalfW, -hullFarHalfH, -hullFarDist, viewPts[7]);

    float hullX[8];
    float hullY[8];
    for (int i = 0; i < 8; i++)
    {
        vec3_t world;
        VectorIRotate(viewPts[i], rotationMatrix, world);
        VectorAdd(world, m_State.Position, world);
        hullX[i] = world[0] * 0.01f;
        hullY[i] = world[1] * 0.01f;
    }
    m_Frustum.SetCustom2DHull(hullX, hullY, 8);
}

void OrbitalCamera::UpdateFrustum()
{
    bool editorOverrideActive = false;
#ifdef _EDITOR
    // Scaffolding: the Orbital override is wired but has no sliders at present,
    // so this is a no-op until a future pass adds Orbital-specific tuning.
    if (DevEditor_IsCameraOverrideEnabled("Orbital"))
    {
        DevEditor_ApplyCameraOverride("Orbital", &m_Config);
        editorOverrideActive = true;
    }
    float ovFarD = 0.0f, ovFarW = 0.0f, ovNearD = 0.0f, ovNearW = 0.0f;
    if (DevEditor_GetOrbitalHullTrapezoid(&ovFarD, &ovFarW, &ovNearD, &ovNearW))
        editorOverrideActive = true;
#endif

    // Derive forward and up vectors from m_State.Angle to match the OpenGL view setup.
    // BeginOpengl() applies: glRotatef(A1, Y) * glRotatef(A0, X) * glRotatef(A2, Z).
    const OrbitalFrustumMath::OrbitalAngleTrig angleTrig =
        OrbitalFrustumMath::ComputeOrbitalAngleTrig(m_State.Angle);
    vec3_t forward;
    vec3_t up;
    OrbitalFrustumMath::ComputeOrbitalViewBasis(angleTrig, forward, up);

    const float aspectRatio               = ComputeViewportAspectRatio();
    const float effectiveFarPlane         = m_Config.farPlane;
    const float effectiveTerrainCullRange = m_Config.terrainCullRange;
    const float verticalFovDeg            = m_State.FOV;

    // Skip BuildFromCamera's 2D hull calculation because UpdateCustom2DHull overwrites it immediately.
    m_Frustum.BuildFromCamera(m_State.Position, forward, up, verticalFovDeg, aspectRatio, m_Config.nearPlane,
                              effectiveFarPlane, effectiveTerrainCullRange, /*build2DHull=*/false);

    UpdateCustom2DHull(angleTrig, verticalFovDeg, aspectRatio, effectiveTerrainCullRange);
    if (editorOverrideActive)
        m_FrustumCache.Invalidate();
    else
        m_FrustumCache.Store(BuildFrustumCacheInput(aspectRatio));
}
