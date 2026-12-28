// 职责：比较真实多通道绘制的位状态、随机数、堆与像素。
// 入口：CheckPassCounts 与 DrawAndCheck。
// 上游：原生无资产测试。
// 下游：真实客户端绘制与固定步入口。
// 不变量：业务状态与渲染缓存分开检查。
#include "EffectTestScene.h"
#include "Camera/CameraState.h"
#include "Engine/Object/ZzzCharacter.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/RHI/RHI.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/w_MapProcess.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>
namespace
{
bool     counting{};
unsigned allocations{};
}
extern "C" SEASON3B::CNewUIOptionWindow* __wrap__ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv(const void*)
{
    static SEASON3B::CNewUIOptionWindow config;
    return &config;
}
void* operator new(std::size_t n)
{
    void* data = std::malloc(std::max<std::size_t>(1, n));
    if (!data)
        throw std::bad_alloc();
    if (counting)
        ++allocations;
    return data;
}
void* operator new[](std::size_t n)
{
    return ::operator new(n);
}
void operator delete(void* data) noexcept
{
    std::free(data);
}
void operator delete[](void* data) noexcept
{
    std::free(data);
}
void operator delete(void* data, std::size_t) noexcept
{
    std::free(data);
}
void operator delete[](void* data, std::size_t) noexcept
{
    std::free(data);
}
namespace FXFixture
{
void MakeModel(BMD& model);
namespace
{
namespace Pools       = Render::Effects::Pools;
constexpr int kinds[] = {MODEL_SKILL_WHEEL1,
                         MODEL_SKILL_WHEEL2,
                         MODEL_SKILL_FURY_STRIKE,
                         MODEL_SPEARSKILL,
                         MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_,
                         MODEL_EMPIREGUARDIAN_BLOW_OF_DESTRUCTION,
                         MODEL_DRAGON};
void          Pose(OBJECT& o, int type)
{
    o.Type          = type;
    o.CurrentAction = o.PriorAction = 0;
    o.Scale = o.Alpha = o.BlendMeshLight = 1.f;
    o.BlendMesh                          = 0;
    o.HiddenMesh                         = -1;
    o.Live                               = true;
    o.LightEnable                        = false;
    o.LifeTime                           = 26.f;
    o.Direction[2]                       = 3.25f;
    Vector(1.f, 1.f, 1.f, o.Light);
}
struct State
{
    std::array<float, 16> numeric{};
    int                   type{}, subtype{}, blend{};
    bool                  live{};
    bool                  operator==(const State&) const = default;
};
State Snapshot(const OBJECT& o)
{
    State s{};
    std::copy_n(o.Position, 3, s.numeric.begin());
    std::copy_n(o.Direction, 3, s.numeric.begin() + 3);
    std::copy_n(o.Angle, 3, s.numeric.begin() + 6);
    std::copy_n(o.Light, 3, s.numeric.begin() + 9);
    s.numeric[12] = o.Scale;
    s.numeric[13] = o.Alpha;
    s.numeric[14] = o.LifeTime;
    s.numeric[15] = o.BlendMeshLight;
    s.type        = o.Type;
    s.subtype     = o.SubType;
    s.blend       = o.BlendMesh;
    s.live        = o.Live;
    return s;
}
auto States()
{
    std::array<State, std::size(kinds) + 1> states{};
    for (int i = 0; i < static_cast<int>(std::size(kinds)); ++i)
        states[i] = Snapshot(Effects[i]);
    states.back() = Snapshot(*g_SkillEffects.GetEffect(0));
    return states;
}
unsigned SpritesAlive()
{
    return std::count_if(Sprites, Sprites + MAX_SPRITES, [](const auto& s) { return s.Live; });
}
std::uint64_t TerrainLightFingerprint()
{
    std::uint64_t hash = 0xcbf29ce484222325ULL;
    for (const vec3_t* layer : {PrimaryTerrainLight, BackTerrainLight, TerrainLight})
    {
        const auto* bytes = reinterpret_cast<const unsigned char*>(layer);
        for (std::size_t i = 0; i < TERRAIN_SIZE * TERRAIN_SIZE * sizeof(vec3_t); ++i)
            hash = (hash ^ bytes[i]) * 0x100000001b3ULL;
    }
    return hash;
}
void Pair()
{
    RenderEffects(false);
    RenderEffects(true);
}
using Pixels = std::array<std::uint8_t, Width * Width * 3>;
bool Frame(Pixels& result, int layers)
{
    RHI::Clear(true, true, 0, 0, 0, 1);
    if (layers & 1)
        Pair();
    if (layers & 2)
        RenderParticles(0);
    if (layers & 4)
        RenderJoints(0);
    IR::Flush();
    return RHI::ReadColorFramebuffer(0, 0, Width, Width, result.data()) && glGetError() == GL_NO_ERROR;
}
}
void SetupPools()
{
    g_pOption->SetRenderAllEffects(true);
    g_pOption->SetRenderLevel(5);
    Models = new BMD[MAX_MODELS]{};
    for (int i = 0; i < 3; ++i)
        g_Camera.Matrix[i][i] = 1.f;
    g_MapProcess        = MapProcess::Make();
    Hero                   = &CharacterView;
    Hero->Object.Live      = true;
    Hero->Object.Weapon    = 0;
    Hero->Key              = 1;
    Hero->RosterGeneration = 1;
    MakeModel(Models[MODEL_SWORD]);
    for (int type : kinds)
    {
        MakeModel(Models[type]);
        int i = Pools::effects.Acquire(Effects, 0);
        Pose(Effects[i], type);
        if (type == MODEL_SKILL_WHEEL1 || type == MODEL_SKILL_WHEEL2 || type == MODEL_SKILL_FURY_STRIKE)
            BindEffectOwner(&Effects[i], &Hero->Object);
    }
    Pose(*g_SkillEffects.GetEffect(0), MODEL_DRAGON);
    int   index = Pools::particles.Acquire(Particles, 0);
    auto& p     = Particles[index];
    p           = {};
    p.Live      = true;
    p.Type = p.TexType = BITMAP_FLARE;
    p.Scale            = 0.05f;
    p.Alpha            = 1.f;
    Vector(1.f, 0.f, 0.f, p.Light);
    vec3_t v{}, target{0.25f, 0.25f, 0.f}, angle{};
    CreateJoint(BITMAP_JOINT_SPARK, v, target, angle, 0, nullptr, 0.2f);
    float matrix[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    for (int i = 0; i < 4; ++i)
    {
        Joints[0].Position[1] += 0.15f;
        CreateTail(&Joints[0], matrix);
    }
}
bool CheckPassCounts()
{
    Pair();
    IR::Flush();
    const auto originals = States();
    const auto particles = Particles[0];
    const auto joint     = Joints[0];
    const auto sprites   = SpritesAlive();
    const auto lights    = TerrainLightFingerprint();
    std::srand(137);
    const int expected = std::rand();
    for (int times : {0, 1, 8})
    {
        std::srand(137);
        allocations = 0;
        counting    = true;
        for (int i = 0; i < times; ++i)
            Pair();
        counting = false;
        if (allocations || States() != originals || std::rand() != expected || SpritesAlive() != sprites)
            return false;
        if (std::memcmp(&particles, &Particles[0], sizeof(particles)) || std::memcmp(&joint, &Joints[0], sizeof(joint)))
            return false;
        if (TerrainLightFingerprint() != lights)
            return false;
        IR::Flush();
        std::cout << "pairs=" << times << " heap=" << allocations
                  << " rng=unchanged terrain_light=unchanged sprites=" << sprites << '\n';
    }
    return true;
}
bool DrawAndCheck()
{
    for (int mask : {1, 2, 4, 7})
    {
        Pixels one{}, two{};
        if (!Frame(one, mask) || !Frame(two, mask) || one != two)
            return false;
        const auto lit = std::count_if(one.begin(), one.end(), [](auto c) { return c != 0; });
        std::cout << "layers=" << mask << " nonzero_channels=" << lit << " stable=true gl_error=0\n";
        if (!lit)
            return false;
    }
    return true;
}
}
int main(int argc, char** argv)
{
    if (argc > 2 && std::string_view(argv[1]) == "timeline")
        return FXFixture::Timeline(std::atoi(argv[2]));
    if (!FXFixture::OpenFrame())
    {
        std::cerr << SDL_GetError() << '\n';
        return 1;
    }
    FXFixture::SetupPools();
    const bool pixels = argc > 1 && std::string_view(argv[1]) == "pixels";
    const bool ok     = pixels ? FXFixture::DrawAndCheck() : FXFixture::CheckPassCounts();
    FXFixture::CloseFrame();
    return ok ? 0 : 2;
}
