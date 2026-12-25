// Purpose: headless client endpoints for the production world traversal.
// Entry points: RenderObject, Calc_RenderObject and TestFrustrum2D.
// Collaborators: WorldObjectPasses.cpp and the synthetic map fixture.
// Invariant: Recording geometry never advances simulation clocks.

#pragma once

#include "Engine/Object/WorldObjectVisibility.h"
#include <array>
#include <vector>
#include <cstdlib>
#include <algorithm>
#include <cmath>

struct Box { std::array<float, 3> low{}, high{}; bool operator==(const Box&) const = default; };
struct OBJECT
{
    OBJECT* Next = nullptr;
    OBJECT* Prior = nullptr;
    int id{}, Type{}, HiddenMesh{}, Class{};
    bool Live = true, Visible{}, m_bRenderAfterCharacter{}, EnableBoneMatrix{};
    float Timer{}, AlphaTarget = 0.25f, Alpha = 0.5f, BlendMeshLight = 0.5f;
    float Light[3]{}, PriorAnimationFrame{};
    float Angle[3]{}, AnimationFrame = 20.f, Scale = 1.f, BlendMeshTexCoordU{}, BlendMeshTexCoordV{};
    int CurrentAction{}, PKKey{}, BlendMesh = -1;
    float Position[3]{}, CollisionRange{}, BoundingBoxMin[3]{}, BoundingBoxMax[3]{};
    float localBone[3]{}, *BoneTransform = localBone;
    Box OBB;
};
struct OBJECT_BLOCK { OBJECT* Head{}; OBJECT* Tail{}; bool Visible{}; };
inline OBJECT_BLOCK ObjectBlock[256]{};
struct Camera { float Position[3]{}; bool TopViewEnable{}; };
inline Camera g_Camera;
inline float FPS_ANIMATION_FACTOR = 1.0f;
inline double WorldTime{};
inline float Time_Effect{};
enum WorldID
{
    WD_2DEVIAS = 2, WD_10HEAVEN = 10, WD_37KANTURU_1ST = 37, WD_38KANTURU_2ND, WD_39KANTURU_3RD,
    WD_40AREA_FOR_GM, WD_41CHANGEUP3RD_1ST, WD_42CHANGEUP3RD_2ND, WD_51HOME_6TH_CHAR = 51,
    WD_56MAP_SWAMP_OF_QUIET = 56, WD_57ICECITY, WD_58ICECITY_BOSS, WD_73NEW_LOGIN_SCENE = 73, WD_74NEW_CHARACTER_SCENE
};
struct Maps
{
    int WorldActive{};
    bool IsEmpireGuardian() const { return false; }
    bool IsPKField() const { return WorldActive == 63; }
    bool IsCursedTemple() const { return false; }
};
inline Maps gMapManager;
struct Maya { bool IsMayaScene() const { return gMapManager.WorldActive == 39; } };
struct Direction { Maya m_CKanturu; };
inline Direction g_Direction;
inline bool IsIceCity() { return gMapManager.WorldActive == 57 || gMapManager.WorldActive == 58; }
inline bool IsDoppelGanger1() { return false; }
inline bool IsDoppelGanger2() { return gMapManager.WorldActive == 66; }
inline bool IsDoppelGanger3() { return false; }
inline bool IsDoppelGanger4() { return false; }
inline bool IsKarutanMap() { return false; }
inline bool IsUnitedMarketPlace() { return false; }
constexpr int EDIT_NONE = 0, MODEL_STORM2 = 211, MODEL_STORM3 = 212, MAX_WORLD_OBJECTS = 160;
constexpr int CLASS_DARK = 1, CLASS_DARK_LORD = 2, CLASS_RAGEFIGHTER = 3;
inline int EditFlag = EDIT_NONE;
namespace LoginSceneCameraDefaults { constexpr float RENDER_OBJECT_DIST = 3200.0f; }
inline float DevEditor_GetLoginObjectDist() { return LoginSceneCameraDefaults::RENDER_OBJECT_DIST; }
inline void RefreshGroundItemEditorSettings() {}
constexpr unsigned short TW_NOGROUND = 0x0008;
struct TerrainAttributeCall
{
    int x{}, y{}, sx{}, sy{};
    unsigned short attribute{};
    bool add{};
    bool operator==(const TerrainAttributeCall&) const = default;
};
inline std::vector<TerrainAttributeCall> terrainAttributeCalls;
inline int clearActionObjectCalls = 0;
inline void AddTerrainAttributeRange(int x, int y, int sx, int sy, unsigned short attribute, bool add)
{
    terrainAttributeCalls.push_back({x, y, sx, sy, attribute, add});
}
void ClearActionObject();
struct Character { int Class = 0, Level = 70; };
struct Classes { int GetBaseClass(int id) { return id; } };
inline Character player, *Hero = &player, *CharacterAttribute = &player;
inline Classes gCharacterManager;

struct Draw { int id; bool after; Box bounds; bool operator==(const Draw&) const = default; };
inline std::vector<Draw> recorded;
inline bool TestFrustrum2D(float x, float y, float radius)
{
    // The synthetic camera is in world units. Convert in double before comparing
    // tile distances; a fused single-precision multiply/subtract could reject an exact edge.
    const double reach = 25.0 - static_cast<double>(radius) * 0.08;
    const double cameraX = static_cast<double>(g_Camera.Position[0]) / 100.0;
    const double cameraY = static_cast<double>(g_Camera.Position[1]) / 100.0;
    return std::abs(static_cast<double>(x) - cameraX) <= reach
        && std::abs(static_cast<double>(y) - cameraY) <= reach;
}
struct BMD
{
    int NumBones = 24, StreamMesh = -1;
    float BodyLight[3]{1, 1, 1};
    template<class... Args> void RenderBody(Args&&...) {}
    template<class... Args> void RenderMesh(Args&&...) {}
    void TransformPosition(float (*)[4], float* source, float* out, bool) { std::copy_n(source, 3, out); }
    void Transform(const float* offset, const float* min, const float* max, Box* result, bool translate)
    {
        for (int k = 0; k < 3; ++k)
        {
            result->low[k] = min[k] + (translate ? offset[k] : 0.f);
            result->high[k] = max[k] + (translate ? offset[k] : 0.f);
        }
    }
};
inline BMD Models[512];
inline void RecordWorldMesh(OBJECT* o, bool after)
{
    if (!o->Live)
        return;
    WorldObject::TransformBounds(Models[o->Type], *o, o->Position, true);
    recorded.push_back({o->id, after, o->OBB});
}
bool DrawExpansionProp(OBJECT*, BMD*);
inline void RenderObject(OBJECT* o)
{
    if (o->Live)
        DrawExpansionProp(o, &Models[o->Type]);
    RecordWorldMesh(o, false);
}
inline bool Calc_RenderObject(OBJECT* o, bool, int, int) { RecordWorldMesh(o, true); return false; }
void DrawWorldAmbientMesh(OBJECT*);
void RenderObjects();
void RenderObjects_AfterCharacter();
void RenderObject_AfterCharacter(OBJECT*, bool = true, int = 0, int = 0);
void Draw_RenderObject_AfterCharacter(OBJECT*, bool, int, int);
namespace M37Kanturu1st { inline bool IsKanturu1st() { return gMapManager.WorldActive == 37; } }
namespace M37Kanturu1st { inline void RenderKanturu1stAfterObjectMesh(OBJECT*, BMD*) {} }
namespace M38Kanturu2nd { inline void Render_Kanturu2nd_AfterObjectMesh(OBJECT*, BMD*) {} }
namespace M39Kanturu3rd { inline void RenderKanturu3rdAfterObjectMesh(OBJECT*, BMD*) {} }
struct AfterHook
{
    void RenderAfterObjectMesh(OBJECT*, BMD*) {}
    void RenderObject_AfterCharacter(OBJECT*, BMD*) {}
};
inline AfterHook& TheMapProcess() { static AfterHook hook; return hook; }
inline AfterHook* g_CursedTemple = &TheMapProcess();
namespace SEASON3A { struct CGM3rdChangeUp { static AfterHook& Instance() { return TheMapProcess(); } }; }
namespace SEASON3B::GMNewTown { inline void RenderObjectAfterCharacter(OBJECT*, BMD*) {} }
namespace SEASON3C::GMSwampOfQuiet { inline void RenderObjectAfterCharacter(OBJECT*, BMD*) {} }

using vec3_t = float[3];
inline float BoneTransform[100][3][4]{};
inline void Vector(float x, float y, float z, float* out) { out[0] = x; out[1] = y; out[2] = z; }
inline void VectorCopy(const float* a, float* b) { std::copy_n(a, 3, b); }
enum { BITMAP_CHROME8, BITMAP_LIGHT, BITMAP_MAGIC, BITMAP_SMOKE, BITMAP_WATERFALL_2, BITMAP_WATERFALL_3,
       BITMAP_WATERFALL_5, RENDER_BRIGHT, RENDER_CHROME, RENDER_CHROME2, RENDER_DARK, RENDER_TEXTURE };
template<class... Args> void CreateEffect(Args&&...) {}
template<class... Args> void CreateParticle(Args&&...) {}
template<class... Args> void CreateParticleFpsChecked(Args&&...) {}
template<class... Args> void CreateSprite(Args&&...) {}
inline bool rand_fps_check(int mod) { return std::rand() % mod == 0; }
inline void SetAction(OBJECT* o, int action) { o->CurrentAction = action; o->AnimationFrame = 0; }
namespace M34CryWolf1st
{
inline bool IsCyrWolf1st() { return gMapManager.WorldActive == 34; }
inline bool IsCryWolf1stMVPStatePeace() { return IsCyrWolf1st(); }
inline bool RenderCryWolf1stObjectMesh(OBJECT*, BMD*, int) { return rand_fps_check(3); }
}
