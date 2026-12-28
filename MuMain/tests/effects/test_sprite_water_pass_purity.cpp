// Standalone: c++ -std=c++20 -O2 -Wall -Wextra -Werror -IMuMain/src/source MuMain/tests/effects/test_sprite_water_pass_purity.cpp -o /tmp/test_sprite_water_pass_purity
// Responsibility: Verify sprite water-pass filtering, redraw purity, additive
// batch ordering, animation stepping, explicit retirement, and depth-mask guard.
// Entry points: main().
// Collaborators: Render/Effects/SpritePass.h, ActiveSlots.h, JointTrail.h.
// Invariants: Zero GL/platform dependencies; compiles cleanly with -Wall -Wextra -Werror.
#include "Render/Effects/ActiveSlots.h"
#include "Render/Effects/JointTrail.h"
#include "Render/Effects/SpritePass.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

namespace
{
namespace SpritePass = Render::Effects::SpritePass;
namespace JointTrail = Render::Effects::JointTrail;

constexpr int kCapacity      = 32;
constexpr int kFormationMark = 9001;
constexpr int kLightTex      = 100;
constexpr int kFlareTex      = 101;
constexpr int kSparkTex      = 102;

struct TestSprite
{
    bool  Live           = false;
    bool  Visible        = true;
    int   Type           = 0;
    int   SubType        = 0;
    float AnimationFrame = 1.f;
    float Position[3]    = {0.f, 0.f, 0.f};
};

using SpriteArray = std::array<TestSprite, kCapacity>;
using SpritePool  = Render::Effects::ActiveSlots<kCapacity>;

void Require(bool condition, std::string_view message)
{
    if (condition)
    {
        return;
    }
    std::cerr << "FAILED: " << message << '\n';
    std::exit(1);
}

bool ApproxEqual(float a, float b)
{
    return std::abs(a - b) < 1e-5f;
}

int SpawnSprite(SpriteArray& sprites, SpritePool& pool, int type, int subType, float z, float frame = 1.f,
                bool visible = true, double epoch = 1.0)
{
    const int id = pool.Acquire(sprites.data(), epoch);
    Require(id >= 0, "pool acquire must succeed");
    auto& s          = sprites[id];
    s.Live           = true;
    s.Visible        = visible;
    s.Type           = type;
    s.SubType        = subType;
    s.AnimationFrame = frame;
    s.Position[0]    = 0.f;
    s.Position[1]    = 0.f;
    s.Position[2]    = z;
    return id;
}

int ActiveCount(const SpriteArray& sprites, SpritePool& pool)
{
    int count = 0;
    for (const int index : pool.Visit(sprites.data()))
    {
        (void)index;
        ++count;
    }
    return count;
}

void TestWaterPassThresholds()
{
    Require(SpritePass::ShouldRenderInPass(299.f, 1), "pass 1 includes z=299");
    Require(SpritePass::ShouldRenderInPass(300.f, 1), "pass 1 includes z=300");
    Require(SpritePass::ShouldRenderInPass(350.f, 1), "pass 1 includes z=350 boundary");
    Require(!SpritePass::ShouldRenderInPass(350.01f, 1), "pass 1 excludes z>350");

    Require(!SpritePass::ShouldRenderInPass(299.f, 2), "pass 2 excludes z=299");
    Require(!SpritePass::ShouldRenderInPass(300.f, 2), "pass 2 excludes z=300 boundary");
    Require(SpritePass::ShouldRenderInPass(300.01f, 2), "pass 2 includes z>300");
    Require(SpritePass::ShouldRenderInPass(350.f, 2), "pass 2 includes overlap band z=350");
    Require(SpritePass::ShouldRenderInPass(400.f, 2), "pass 2 includes above-water z=400");

    for (float z : {0.f, 299.f, 300.f, 325.f, 350.f, 400.f})
    {
        Require(SpritePass::ShouldRenderInPass(z, 0), "pass 0 includes all heights");
    }
}

void TestRedrawPurityAndWaterTwoPass()
{
    SpriteArray sprites{};
    SpritePool  pool;

    const int underWater = SpawnSprite(sprites, pool, kLightTex, 0, 200.f, 0.6f, true);
    const int overlap    = SpawnSprite(sprites, pool, kFlareTex, 0, 325.f, 0.7f, false);
    const int aboveWater = SpawnSprite(sprites, pool, kSparkTex, 0, 420.f, 0.8f, true);

    std::array<JointTrail::Draw, kCapacity> firstPass1{};
    std::array<JointTrail::Draw, kCapacity> secondPass1{};
    std::array<JointTrail::Draw, kCapacity> pass2A{};
    std::array<JointTrail::Draw, kCapacity> pass2B{};
    std::array<JointTrail::Draw, kCapacity> pass0{};

    const int n1A = SpritePass::BuildDrawOrder(sprites.data(), pool, 1, kFormationMark, false, firstPass1.data());
    const int n1B = SpritePass::BuildDrawOrder(sprites.data(), pool, 1, kFormationMark, false, secondPass1.data());
    Require(n1A == 2 && n1B == 2, "pass 1 draws underwater and overlap sprites");
    Require(firstPass1[0].index == underWater && firstPass1[1].index == overlap, "pass 1 order");
    Require(firstPass1[0].index == secondPass1[0].index && firstPass1[1].index == secondPass1[1].index,
            "repeated pass 1 is identical");

    // Above-water sprite must survive pass 1 and render in pass 2.
    const int n2A = SpritePass::BuildDrawOrder(sprites.data(), pool, 2, kFormationMark, false, pass2A.data());
    const int n2B = SpritePass::BuildDrawOrder(sprites.data(), pool, 2, kFormationMark, false, pass2B.data());
    Require(n2A == 2 && n2B == 2, "pass 2 draws overlap and above-water sprites");
    Require(pass2A[0].index == overlap && pass2A[1].index == aboveWater, "pass 2 order");
    Require(pass2A[0].index == pass2B[0].index && pass2A[1].index == pass2B[1].index, "repeated pass 2 is identical");

    // Repeated pass 0 draws all 3 without mutating Live or AnimationFrame.
    const int n0 = SpritePass::BuildDrawOrder(sprites.data(), pool, 0, kFormationMark, false, pass0.data());
    Require(n0 == 3, "pass 0 draws all active sprites");

    // Suppressed render draws nothing and leaves Live untouched until RetireSprites.
    std::array<JointTrail::Draw, kCapacity> suppressedOrder{};
    const int nSup = SpritePass::BuildDrawOrder(sprites.data(), pool, 0, kFormationMark, true, suppressedOrder.data());
    Require(nSup == 0, "suppressed pass emits zero draws");

    Require(ActiveCount(sprites, pool) == 3, "no sprites retired during RenderSprites");
    Require(sprites[underWater].Live && sprites[overlap].Live && sprites[aboveWater].Live, "Live flags preserved");
    Require(ApproxEqual(sprites[underWater].AnimationFrame, 0.6f), "underWater AnimationFrame unchanged");
    Require(ApproxEqual(sprites[overlap].AnimationFrame, 0.7f), "overlap AnimationFrame unchanged");
    Require(ApproxEqual(sprites[aboveWater].AnimationFrame, 0.8f), "aboveWater AnimationFrame unchanged");

    // Explicit retirement clears Live and reaps all slots.
    SpritePass::RetireSprites(sprites.data(), pool);
    Require(ActiveCount(sprites, pool) == 0, "RetireSprites reaps all active slots");
    Require(!sprites[underWater].Live && !sprites[overlap].Live && !sprites[aboveWater].Live, "all Live cleared");

    // Re-acquiring after retirement reuses slot 0 cleanly.
    const int reused = SpawnSprite(sprites, pool, kLightTex, 0, 100.f, 1.f, true, 2.0);
    Require(reused == 0, "reaped slot 0 is reused after RetireSprites");
}

void TestAdditiveGroupingPreserved()
{
    SpriteArray sprites{};
    SpritePool  pool;

    const int s0 = SpawnSprite(sprites, pool, kSparkTex, 0, 100.f);
    const int s1 = SpawnSprite(sprites, pool, kLightTex, 0, 100.f);
    const int s2 = SpawnSprite(sprites, pool, kFlareTex, 0, 100.f);
    const int b3 = SpawnSprite(sprites, pool, kFormationMark, 0, 100.f);
    const int s4 = SpawnSprite(sprites, pool, kSparkTex, 0, 100.f);
    const int s5 = SpawnSprite(sprites, pool, kLightTex, 0, 100.f);
    const int b6 = SpawnSprite(sprites, pool, kLightTex, 2, 100.f);

    std::array<JointTrail::Draw, kCapacity> order{};
    const int count = SpritePass::BuildDrawOrder(sprites.data(), pool, 0, kFormationMark, false, order.data());
    Require(count == 7, "all 7 sprites scheduled");
    Require(order[0].index == s1 && order[1].index == s0 && order[2].index == s2,
            "first additive run sorts prefix by texture while keeping last draw s2 anchored");
    Require(order[3].index == b3 && !order[3].commutative, "formation mark barrier stays at index 3");
    Require(order[4].index == s4 && order[5].index == s5, "second additive run stays between barriers");
    Require(order[6].index == b6 && !order[6].commutative, "SubType==2 barrier stays at index 6");
}

void TestMoveSpritesClamping()
{
    SpriteArray sprites{};
    SpritePool  pool;

    const int growing  = SpawnSprite(sprites, pool, kLightTex, 0, 100.f, 0.95f, true);
    const int fading   = SpawnSprite(sprites, pool, kLightTex, 0, 100.f, 0.25f, false);
    const int midFade  = SpawnSprite(sprites, pool, kLightTex, 0, 100.f, 0.60f, false);

    SpritePass::AdvanceSprites(sprites.data(), pool, 1.0f);
    Require(ApproxEqual(sprites[growing].AnimationFrame, 1.0f), "visible sprite clamps at 1.0");
    Require(ApproxEqual(sprites[fading].AnimationFrame, 0.2f), "hidden sprite clamps at 0.2");
    Require(ApproxEqual(sprites[midFade].AnimationFrame, 0.5f), "hidden sprite steps down by 0.1");

    // Repeated renders after MoveSprites do not advance AnimationFrame again.
    std::array<JointTrail::Draw, kCapacity> order{};
    for (int i = 0; i < 4; ++i)
    {
        SpritePass::BuildDrawOrder(sprites.data(), pool, 0, kFormationMark, false, order.data());
    }
    Require(ApproxEqual(sprites[midFade].AnimationFrame, 0.5f), "renders never mutate AnimationFrame");
}

void TestDepthMaskGuardContract()
{
    struct MockGlState
    {
        bool depthMaskEnabled = false;
        int  enableAlphaCalls = 0;
        int  disableMaskCalls = 0;

        void EnableAlphaTest(bool depthMask = true)
        {
            ++enableAlphaCalls;
            if (depthMask)
            {
                depthMaskEnabled = true;
            }
        }

        void DisableDepthMask()
        {
            ++disableMaskCalls;
            depthMaskEnabled = false;
        }
    };

    MockGlState gl;
    struct Case
    {
        int  type;
        int  subType;
        bool expectDepthMaskDuringDraw;
    };
    const std::array<Case, 5> cases = {{
        {kLightTex, 0, false},
        {kFormationMark, 0, true},
        {kLightTex, 1, false},
        {kLightTex, 2, true},
        {kLightTex, 3, false},
    }};

    for (const auto& c : cases)
    {
        const bool needsMask = SpritePass::NeedsDepthMaskedAlphaTest(c.type, c.subType, kFormationMark);
        Require(needsMask == c.expectDepthMaskDuringDraw, "depth-mask classification matches contract");
        {
            SpritePass::ScopedDepthMaskAlphaTest guard(
                needsMask, [&gl]() { gl.EnableAlphaTest(true); }, [&gl]() { gl.DisableDepthMask(); });
            Require(gl.depthMaskEnabled == c.expectDepthMaskDuringDraw, "depth mask state during draw");
        }
        Require(!gl.depthMaskEnabled, "depth mask is disabled immediately after sprite draw");
    }

    Require(gl.enableAlphaCalls == 2 && gl.disableMaskCalls == 2, "only formation mark and SubType==2 toggle mask");

    // Simulate RenderParticles calling EnableAlphaTest(false) right after RenderSprites.
    gl.EnableAlphaTest(false);
    Require(!gl.depthMaskEnabled, "depth mask stays disabled when RenderParticles begins");
}
}  // namespace

int main()
{
    TestWaterPassThresholds();
    TestRedrawPurityAndWaterTwoPass();
    TestAdditiveGroupingPreserved();
    TestMoveSpritesClamping();
    TestDepthMaskGuardContract();
    std::cout << "PASS: sprite water-pass purity and depth-mask contract verified\n";
    return 0;
}
