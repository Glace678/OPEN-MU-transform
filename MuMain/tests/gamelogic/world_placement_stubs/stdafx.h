// Purpose: minimal headless stubs for compiling real WorldObjectPlacement.cpp under ASan/UBSan.
// Entry points: OBJECT, OBJECT_BLOCK, OPERATE, Operates, SelectedOperate, PickObject and map preset stubs.
// Collaborators: WorldObjectPlacement.cpp and WorldObjectPlacementTests.cpp.
// Invariant: Only external endpoints are stubbed; real CreateObject, DeleteObject, and DeleteObjectTile run verbatim.

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <map>
#include <optional>
#include <span>
#include <vector>

using BYTE = std::uint8_t;
using BOOL = int;
using vec3_t = float[3];
constexpr BOOL FALSE = 0;
constexpr int MAX_OPERATES = 200;
constexpr int MAX_MODELS = 512;
constexpr float TERRAIN_SCALE = 100.f;
constexpr int LOG_IN_SCENE = 1;
constexpr int CHARACTER_SCENE = 2;
constexpr int MAIN_SCENE = 3;
constexpr int MB_OK = 0;
constexpr int WM_DESTROY = 0;

enum WorldMapId
{
    WD_0LORENCIA = 0,
    WD_1DUNGEON = 1,
    WD_2DEVIAS = 2,
    WD_3NORIA = 3,
    WD_4LOSTTOWER = 4,
    WD_7ATLANSE = 7,
    WD_8TARKAN = 8,
    WD_38KANTURU_2ND = 38,
    WD_55LOGINSCENE = 55,
};

enum ModelId
{
    MODEL_TREE01 = 200,
    MODEL_FURNITURE01 = 220,
    MODEL_SIGN01 = 240,
    MODEL_HOUSE01 = 250,
    MODEL_HOUSE_WALL01 = 260,
    MODEL_BRIDGE = 270,
    MODEL_WATERSPOUT = 271,
    MODEL_BONFIRE = 272,
    MODEL_CARRIAGE01 = 273,
    MODEL_STREET_LIGHT = 274,
    MODEL_CANDLE = 275,
    MODEL_TREASURE_CHEST = 276,
    MODEL_POSE_BOX = 277,
    MODEL_WARP = 278,
    MODEL_WARP2 = 279,
    MODEL_WARP3 = 280,
    MODEL_SHIP = 281,
    MODEL_WAVEBYSHIP = 282,
    MODEL_MUGAME = 283,
    MODEL_LOGO = 284,
    MODEL_LOGOSUN = 290,
    MODEL_DRAGON = 291,
};

class OBJECT
{
public:
    OBJECT* Prior = nullptr;
    OBJECT* Next = nullptr;
    bool Live = false;
    bool Visible = false;
    bool AlphaEnable = false;
    bool LightEnable = false;
    bool ContrastEnable = false;
    bool EnableBoneMatrix = false;
    bool m_bCollisionCheck = false;
    bool m_bRenderAfterCharacter = false;
    int Type = 0;
    float Scale = 1.f;
    float Alpha = 1.f;
    float AlphaTarget = 1.f;
    float Velocity = 0.f;
    float ShadowScale = 0.f;
    int HiddenMesh = -1;
    int CurrentAction = 0;
    int PriorAction = 0;
    float AnimationFrame = 0.f;
    float PriorAnimationFrame = 0.f;
    BYTE Block = 0;
    int BlendMesh = -1;
    float BlendMeshLight = 1.f;
    float BlendMeshTexCoordU = 0.f;
    float BlendMeshTexCoordV = 0.f;
    float CollisionRange = 0.f;
    float Timer = 0.f;
    BOOL m_bpcroom = FALSE;
    vec3_t Position{};
    vec3_t StartPosition{};
    vec3_t Angle{};
    vec3_t Light{};
    vec3_t HeadAngle{};
    vec3_t HeadTargetAngle{};
    vec3_t Direction{};
    vec3_t BoundingBoxMin{};
    vec3_t BoundingBoxMax{};

    void Initialize()
    {
        *this = OBJECT{};
    }
};

struct OBJECT_BLOCK
{
    OBJECT* Head = nullptr;
    OBJECT* Tail = nullptr;
    bool Visible = false;
};

struct OPERATE
{
    bool Live = false;
    OBJECT* Owner = nullptr;
};

inline OBJECT_BLOCK ObjectBlock[256]{};
inline OPERATE Operates[MAX_OPERATES]{};
inline int SelectedOperate = -1;
inline OBJECT* PickObject = nullptr;
inline int g_iTotalObj = 0;
inline int SceneFlag = MAIN_SCENE;
inline void* g_hWnd = nullptr;

struct MapManagerStub
{
    int WorldActive = WD_0LORENCIA;
};
inline MapManagerStub gMapManager;

inline void Vector(float x, float y, float z, vec3_t out)
{
    out[0] = x;
    out[1] = y;
    out[2] = z;
}

inline void VectorCopy(const vec3_t in, vec3_t out)
{
    out[0] = in[0];
    out[1] = in[1];
    out[2] = in[2];
}

template <class T>
inline void SafeDelete(T*& ptr)
{
    delete ptr;
    ptr = nullptr;
}

inline void g_CharacterClearBuff(OBJECT*) {}
template <class... Args>
inline void CreateEffect(Args&&...) {}
inline bool CreateChaosCastleObject(OBJECT*) { return false; }
inline bool CreateHellasObject(OBJECT*) { return false; }
namespace battleCastle { inline void CreateBattleCastleObject(OBJECT*) {} }
namespace M31HuntingGround { inline void CreateHuntingGroundObject(OBJECT*) {} }
namespace M34CryingWolf2nd { inline void CreateCryingWolf2ndObject(OBJECT*) {} }
namespace M33Aida { inline void CreateAidaObject(OBJECT*) {} }
namespace M34CryWolf1st { inline void CreateCryWolf1stObject(OBJECT*) {} }
namespace M37Kanturu1st { inline void CreateKanturu1stObject(OBJECT*) {} }
namespace M38Kanturu2nd { inline void Create_Kanturu2nd_Object(OBJECT*) {} }
namespace M39Kanturu3rd { inline void CreateKanturu3rdObject(OBJECT*) {} }
struct MapHookStub
{
    void CreateObject(OBJECT*) {}
    void CreateBalgasBarrackObject(OBJECT*) {}
    void CreateBalgasRefugeObject(OBJECT*) {}
};
inline MapHookStub& TheMapProcess() { static MapHookStub stub; return stub; }
inline MapHookStub* g_CursedTemple = &TheMapProcess();
namespace SEASON3A { struct CGM3rdChangeUp { static MapHookStub& Instance() { return TheMapProcess(); } }; }
namespace SEASON3B::GMNewTown { inline void CreateObject(OBJECT*) {} }
namespace SEASON3C::GMSwampOfQuiet { inline void CreateObject(OBJECT*) {} }

namespace Core::IO
{
inline std::optional<std::vector<std::uint8_t>> ReadBinaryFile(const wchar_t*, std::size_t)
{
    return std::nullopt;
}
}
inline void MapFileDecrypt(std::uint8_t*, const std::uint8_t*, int) {}
inline void MapFileEncrypt(std::uint8_t*, const std::uint8_t*, int) {}
template <class... Args>
inline int mu_swprintf_s(wchar_t* buffer, std::size_t count, const wchar_t* format, Args&&... args)
{
    return std::swprintf(buffer, count, format, args...);
}
inline void MessageBox(void*, const wchar_t*, const wchar_t*, int) {}
inline void SendMessage(void*, int, int, int) {}
inline FILE* _wfopen(const wchar_t*, const wchar_t*) { return nullptr; }
#define SDL_LOG_CATEGORY_APPLICATION 0
template <class... Args>
inline void SDL_LogWarn(int, const char*, Args&&...) {}

void CreateOperate(OBJECT* Owner);
OBJECT* CreateObject(int Type, vec3_t Position, vec3_t Angle, float Scale = 1.f);
void DeleteObject(OBJECT* object, OBJECT_BLOCK* block);
void DeleteObjectTile(int x, int y);
