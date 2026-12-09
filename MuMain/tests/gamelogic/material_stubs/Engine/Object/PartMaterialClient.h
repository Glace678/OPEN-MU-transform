// Purpose: record BMD draw calls while executing actual production material recipes.
// Entry points: BMD::RenderMesh, BMD::RenderBody and Submit.
// Collaborators: PartMaterial families and the material determinism test.
// Invariant: The draw sink records actual arguments, colors, flags and ordering, without a graphics context.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include "Core/Globals/Defined_Global.h"
#include "GameLogic/SystemLimits.h"
#include "GameLogic/Items/ItemTypes.h"
#include "GameLogic/ObjectKindConstants.h"
#include "Render/Models/ModelConstants.h"
#include "Core/Enums/GlobalEnums_2.h"
#include "Core/Enums/GlobalEnums_3.h"
#include "Core/Enums/GlobalEnums_5.h"
#include "Core/Enums/GlobalEnums_Late1.h"
#include "Core/Enums/GlobalEnums_Late3.h"
#include "Core/Globals/_TextureIndex.h"

#define RENDER_COLOR        0x00000001
#define RENDER_TEXTURE      0x00000002
#define RENDER_CHROME       0x00000004
#define RENDER_METAL        0x00000008
#define RENDER_LIGHTMAP     0x00000010
#define RENDER_BRIGHT       0x00000040
#define RENDER_DARK         0x00000080
#define RENDER_EXTRA        0x00000100
#define RENDER_CHROME2      0x00000200
#define RENDER_CHROME3      0x00000800
#define RENDER_CHROME4      0x00001000
#define RENDER_CHROME5      0x00004000
#define RENDER_CHROME6      0x00010000
#define RENDER_DOPPELGANGER 0x00040000
#define PCT_CURVED     (0x00000001)
#define PCT_SHORT_SHOULDER (0x00000004)
#define PCT_SHAPE_HALLOWEEN (0x00000010)
#define PCT_MASK_ALPHA (0x00001000)
#define PCT_ELASTIC_HALLOWEEN (0x00004000)

using vec3_t = float[3];
using Bone = float[3][4];
inline Bone BoneTransform[200]{};
inline double WorldTime{};
inline constexpr float Q_PI = 3.14159265f;
inline void Vector(float x, float y, float z, float* v) { v[0] = x; v[1] = y; v[2] = z; }
inline void VectorCopy(const float* src, float* dst) { std::copy_n(src, 3, dst); }
struct OBJECT
{
    int Type{}, Kind{}, SubType{}, BlendMesh = 1, HiddenMesh = -1, m_iAnimation{}, m_byNumCloth{};
    float Alpha = 0.8f, BlendMeshLight = 0.63f, BlendMeshTexCoordU = 0.11f, BlendMeshTexCoordV = 0.91f;
    float AnimationFrame{}, PriorAnimationFrame{}, Light[3]{}, Position[3]{}, Angle[3]{};
    unsigned short CurrentAction{}, PriorAction{};
    void* m_pCloth{};
    bool m_bpcroom{};
    Bone* BoneTransform = ::BoneTransform;
};
struct DrawCommand
{
    int mesh, flags, blend, texture, hidden, stream;
    std::array<float, 7> values;
    bool operator==(const DrawCommand&) const = default;
};
inline std::vector<DrawCommand> commands;
struct BMD
{
    int NumMeshs = 16, NumBones = 40, StreamMesh = -1, HideSkin{};
    vec3_t BodyLight{0.21f, 0.42f, 0.84f}, BodyAngle{}, BodyOrigin{};
    void Submit(int mesh, int flags, float alpha, int blend, float light, float u, float v, int hidden, int texture)
    {
        commands.push_back({mesh, flags, blend, texture, hidden, StreamMesh,
            {alpha, light, u, v, BodyLight[0], BodyLight[1], BodyLight[2]}});
    }
    void RenderBody(int flags, float alpha = 1, int blend = -1, float light = 1, float u = 0, float v = 0,
                    int hidden = -1, int texture = -1)
    {
        Submit(-1, flags, alpha, blend, light, u, v, hidden, texture);
    }
    void RenderMesh(int mesh, int flags, float alpha = 1, int blend = -1, float light = 1, float u = 0,
                    float v = 0, int texture = -1)
    {
        Submit(mesh, flags, alpha, blend, light, u, v, -1, texture);
    }
    void BeginRender(float) {}
    void EndRender() {}
    void TransformPosition(float (*)[4], float* in, float* out, bool = false) { VectorCopy(in, out); }
};
inline BMD Models[MAX_MODELS];
inline void glColor3f(float, float, float) {}
inline void glColor4f(float, float, float, float) {}
inline void glColor3fv(float*) {}
inline float absf(float x) { return std::abs(x); }
inline bool IsWingExtraLayersDisabledDebug() { return false; }
inline bool Check_LuckyItem(int, int) { return false; }
struct MonkIds
{
    int OrginalTypeCommonItemMonk(int type) const { return type; }
    int EqualItemModelType(int type) const { return type; }
};
inline MonkIds g_CMonkSystem;
inline void FixtureTint(int, float alpha, float bright, float* light, bool extra)
{
    Vector(alpha, bright, extra ? 1.0f : 0.0f, light);
}
inline constexpr auto PartObjectColor = FixtureTint, PartObjectColor2 = FixtureTint, PartObjectColor3 = FixtureTint;
inline bool testBuffRestraint = false;
inline bool g_isCharacterBuff(OBJECT*, eBuffState state)
{
    return testBuffRestraint && state == eDeBuff_CursedTempleRestraint;
}
struct CPhysicsCloth
{
    template<class... Args> void Create(Args&&...) {}
    bool Move2(float, int) { return true; }
    void Render() {}
};
inline void DeleteCloth(void*, OBJECT*) {}
inline bool rand_fps_check(int mod) { return std::rand() % mod == 0; }
template<class... Args> void CreateEffect(Args&&...) {}
template<class... Args> void CreateEffectFpsChecked(Args&&...) {}
template<class... Args> void CreateParticle(Args&&...) {}
template<class... Args> void CreateParticleFpsChecked(Args&&...) {}
inline int testSpriteCalls = 0;
template<class... Args> void CreateSprite(Args&&...) { ++testSpriteCalls; }
template<class... Args> void DeleteEffect(Args&&...) {}
template<class... Args> void DeleteParticle(Args&&...) {}
inline void SetAction(OBJECT*, int) {}
inline void SendRequestAction(OBJECT&, unsigned char) {}
void RenderPartObjectBody(BMD*, OBJECT*, int, float, int);
void RenderPartObjectBodyColor(BMD*, OBJECT*, int, float, int, float, int, int);
void RenderPartObjectBodyColor2(BMD*, OBJECT*, int, float, int, float, int);
