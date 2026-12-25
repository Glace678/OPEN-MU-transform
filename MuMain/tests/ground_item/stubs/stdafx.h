// Purpose: minimal headless stub pch to compile the real GroundItemWorld.cpp in unit tests.
// Entry points: included as "stdafx.h" by GroundItemWorld.cpp and GroundItemWorldTests.cpp.
// Collaborators: real ItemTypes.h, ObjectKindConstants.h, Core/Globals/_enum.h, WorldInstanceStamps.h.
// Invariant: only symbols touched by GroundItemWorld.cpp are stubbed; production logic is untouched.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <vector>

#include "Core/Platform/WinCompat.h"
#include "Core/Globals/_define.h"
#include "Core/Globals/_enum.h"

constexpr int SOUND_JEWEL01     = 1;
constexpr int SOUND_JEWEL02     = 2;
constexpr int SOUND_DROP_ITEM01 = 3;
constexpr int SOUND_DROP_GOLD01 = 4;
constexpr int BITMAP_SHINY      = 10;
constexpr int WD_10HEAVEN       = 10;
constexpr int WD_39KANTURU_3RD  = 39;

using vec3_t  = float[3];
using vec34_t = float[3][4];

inline void Vector(float a, float b, float c, vec3_t out)
{
    out[0] = a;
    out[1] = b;
    out[2] = c;
}

inline void VectorCopy(const vec3_t in, vec3_t out)
{
    out[0] = in[0];
    out[1] = in[1];
    out[2] = in[2];
}

inline void VectorAdd(const vec3_t a, const vec3_t b, vec3_t out)
{
    out[0] = a[0] + b[0];
    out[1] = a[1] + b[1];
    out[2] = a[2] + b[2];
}

inline void AngleMatrix(const vec3_t, float[3][4]) {}
inline void VectorRotate(const vec3_t in, const float[3][4], vec3_t out) { VectorCopy(in, out); }

struct OBB_t
{
    vec3_t StartPos{};
    vec3_t XAxis{};
    vec3_t YAxis{};
    vec3_t ZAxis{};
};

struct OBJECT
{
    bool   Live                = false;
    bool   Visible             = false;
    bool   LightEnable         = false;
    bool   AlphaEnable         = false;
    bool   EnableShadow        = false;
    int    Type                = 0;
    int    SubType             = 0;
    int    HiddenMesh          = -1;
    int    BlendMesh           = -1;
    int    CurrentAction       = 0;
    int    PriorAction         = 0;
    int    ScreenX             = 0;
    int    ScreenY             = 0;
    float  Scale               = 1.f;
    float  Velocity            = 0.f;
    float  CollisionRange      = 0.f;
    float  PriorAnimationFrame = 0.f;
    float  AnimationFrame      = 0.f;
    float  Gravity             = 0.f;
    float  Alpha               = 1.f;
    float  BlendMeshLight      = 1.f;
    float  BlendMeshTexCoordU  = 0.f;
    float  BlendMeshTexCoordV  = 0.f;
    vec3_t Light{};
    vec3_t Position{};
    vec3_t Angle{};
    vec3_t HeadAngle{};
    vec3_t BoundingBoxMin{};
    vec3_t BoundingBoxMax{};
    OBB_t  OBB{};
};

struct ITEM
{
    int  Type                 = 0;
    int  Level                = 0;
    BYTE Durability           = 0;
    bool HasSkill             = false;
    bool HasLuck              = false;
    BYTE OptionLevel          = 0;
    BYTE OptionType           = 0;
    BYTE ExcellentFlags       = 0;
    BYTE AncientDiscriminator = 0;
    BYTE AncientBonusOption   = 0;
    bool option_380           = false;
};

struct ITEM_t
{
    OBJECT Object{};
    ITEM   Item{};
};

struct ItemCreationParams
{
    int  Group                = 0;
    int  Number               = 0;
    BYTE Level                = 0;
    BYTE Durability           = 0;
    bool WithLuck             = false;
    bool WithSkill            = false;
    bool WithOption           = false;
    BYTE OptionLevel          = 0;
    BYTE OptionType           = 0;
    bool HasExcellentOption   = false;
    BYTE ExcellentFlags       = 0;
    bool IsAncient            = false;
    BYTE AncientDiscriminator = 0;
    BYTE AncientBonusOption   = 0;
    bool HasHarmonyOption     = false;
    BYTE HarmonyOptionType    = 0;
    BYTE HarmonyOptionLevel   = 0;
    bool HasGuardianOption    = false;
    BYTE SocketCount          = 0;
    BYTE SocketOptions[5]{};
    BYTE SocketBonusOption    = 0;
    bool WithExpiration       = false;
};

struct BMD
{
    float  BodyScale     = 1.f;
    float  BodyHeight    = 0.f;
    int    CurrentAction = 0;
    int    Skin          = 0;
    vec3_t BodyOrigin{};

    void BeginRender(float) {}
    void EndRender() {}
    void BeginRenderCoinHeap() {}
    int  AddToCoinHeap(int, int target) { return target; }
    void EndRenderCoinHeap(int) {}
    void Transform(vec34_t*, vec3_t, vec3_t, OBB_t*, bool) {}
    void TransformCheap(vec34_t*, vec3_t, vec3_t, OBB_t*, bool) {}
    void SkinVertices(int, vec34_t*, bool, float) {}
    void Animation(vec34_t*, float, float, int, vec3_t, vec3_t, bool, bool) {}
};

enum class CameraMode
{
    Classic,
    Orbital,
};

struct OrbitalCamera
{
    float totalYaw = 0.f;
    float GetTotalYaw() const { return totalYaw; }
};

struct CameraManager
{
    CameraMode     mode      = CameraMode::Classic;
    OrbitalCamera* activeCam = nullptr;

    static CameraManager& Instance();
    CameraMode            GetCurrentMode() const { return mode; }
    OrbitalCamera*        GetActiveCamera() const { return activeCam; }
};

struct ICamera
{
};

namespace CameraProjection
{
inline void WorldToScreen(ICamera*, const vec3_t, int* sx, int* sy)
{
    *sx = 0;
    *sy = 0;
}
}  // namespace CameraProjection

struct CHARACTER
{
    BYTE Class = 0;
};

struct CCharacterManager
{
    int GetBaseClass(BYTE c) const { return static_cast<int>(c); }
};

struct CMapManager
{
    int  WorldActive = 0;
    bool InHellas() const { return false; }
};

struct CKanturuDirection
{
    bool IsMayaScene() const { return false; }
};

struct CDirection
{
    CKanturuDirection m_CKanturu{};
};

extern ITEM_t            Items[MAX_ITEMS];
extern int               SelectedItem;
extern float             FPS_ANIMATION_FACTOR;
extern double            WorldTime;
extern float             BoneScale;
extern int               EditFlag;
extern int               RandomTable[100];
extern vec34_t           BoneTransform[1];
extern BMD*              Models;
extern CHARACTER*        Hero;
extern ICamera*          g_Camera;
extern CCharacterManager gCharacterManager;
extern CMapManager       gMapManager;
extern CDirection        g_Direction;

float RequestTerrainHeight(float x, float y);
void  RequestTerrainLight(float x, float y, vec3_t light);
float GetWaterTerrain(float x, float y);
bool  TestFrustrum(vec3_t position, float radius);
bool  rand_fps_check(int referenceFrames);
void  PlayBuffer(int buffer, OBJECT* o = nullptr);
void  CreateEffect(int type, vec3_t pos, vec3_t angle, vec3_t light, int subType = 0, OBJECT* owner = nullptr,
                   short scale = 0);
void  CreateParticle(int type, vec3_t pos, vec3_t angle, vec3_t light, int subType = 0);
void  g_CharacterClearBuff(OBJECT* o);
bool  Check_LuckyItem(int itemType);
void  BodyLight(OBJECT* o, BMD* b);
void  RenderPartObject(OBJECT* o, int type, void* p2, vec3_t light, float alpha, int level, int excellent, int ancient,
                       bool globalTransform, bool hideSkin, bool translate);
void  RenderDebugSphere(vec3_t position, float radius, float r, float g, float b);
void  RenderDebugBox(vec3_t start, float x, float y, float z, float r, float g, float b);

// Production entry points from GroundItemWorld.cpp
void ClearItems();
void CreateItemDrop(ITEM_t* ip, ItemCreationParams params, vec3_t position, bool isFreshDrop);
void CreateMoneyDrop(ITEM_t* ip, int amount, vec3_t position, bool isFreshDrop);
void MoveItems();
void RenderItems();
