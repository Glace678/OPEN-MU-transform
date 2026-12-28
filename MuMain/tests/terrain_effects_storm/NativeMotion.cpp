// Standalone probe linked in place of the opt-in Main framebuffer test object.
#include "stdafx.h"
#include <SDL3/SDL.h>

#include "App/Platform/Windows/Winmain.h"
#include "Camera/CameraState.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/RHI/RHI.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Scenes/SceneConstants.h"
#include "World/MapInfra/MapManager.h"
#include "UI/NewUI/Options/NewUIOptionWindow.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

extern EGameScene SceneFlag;
extern bool ActiveTerrain;

extern "C" SEASON3B::CNewUIOptionWindow* __wrap__ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv(const void*)
{
    static SEASON3B::CNewUIOptionWindow option;
    return &option;
}

namespace
{
bool countRibbonDraw{};
int indexedRibbonDraws{};
}

extern "C" void __real_glDrawElements(GLenum, GLsizei, GLenum, const void*);
extern "C" void __wrap_glDrawElements(GLenum mode, GLsizei n, GLenum type, const void* indices)
{
    if (countRibbonDraw && mode == GL_TRIANGLES && type == GL_UNSIGNED_SHORT && n > 0) ++indexedRibbonDraws;
    __real_glDrawElements(mode, n, type, indices);
}

namespace
{
constexpr int Texture = BITMAP_LIGHT;
constexpr double Origin = 1000.;
constexpr float FocusX = 12800.f, FocusY = 12800.f;
vec3_t pos{FocusX, FocusY, 160.f}, angle{}, color{0.43f, 0.49f, 0.61f};

int Fail(int line)
{
    std::fprintf(stderr, "motion fixture invariant failed at line %d\n", line);
    return 88;
}
#define VERIFY(x) do { if (!(x)) return Fail(__LINE__); } while (false)

void Setup()
{
    g_bWndActive = true;
    FogEnable = false;
    gMapManager.WorldActive = WD_0LORENCIA;
    SceneFlag = LOG_IN_SCENE;
    FPS = 25.;
    FPS_ANIMATION_FACTOR = 1.f;
    WorldTime = Origin;
    ActiveTerrain = true;
    CreateTerrainNormal();
    CreateTerrainLight();
    Vector(FocusX, FocusY, 1300.f, g_Camera.Position);
    Vector(0.f, 0.f, 0.f, g_Camera.Angle);
    g_Camera.FOV = 55.f;
    g_Camera.ViewNear = 50.f;
    g_Camera.ViewFar = 3300.f;
    g_Camera.TopViewEnable = true;
}

int FindParticle(int type, int subtype)
{
    for (int i = 0; i < MAX_PARTICLES; ++i)
        if (Particles[i].Live && Particles[i].Type == type && Particles[i].SubType == subtype) return i;
    return -1;
}

int SpriteCount()
{
    int count = 0;
    for (int i = 0; i < MAX_SPRITES; ++i)
        count += Sprites[i].Live && Sprites[i].Type == BITMAP_LIGHT;
    return count;
}

int VisiblePixelCount(int side = 120, const char* label = nullptr)
{
    IR::Flush();
    std::vector<unsigned char> pixels(side*side*3);
    if (!RHI::ReadColorFramebuffer(WindowWidth/2-side/2, WindowHeight/2-side/2, side, side, pixels.data()))
        return -1;
    int count = 0;
    for (std::size_t i = 0; i < pixels.size(); i += 3) count += pixels[i] || pixels[i+1] || pixels[i+2];
    if (label && std::getenv("MU_NATIVE_MOTION_FRAME_BYTES"))
    {
        std::uint64_t hash = 14695981039346656037ULL;
        for (unsigned char b : pixels) { hash ^= b; hash *= 1099511628211ULL; }
        std::printf("MOTION_FRAME_HASH,%s,%016llx\n", label, static_cast<unsigned long long>(hash));
    }
    return count;
}

void Snapshot(int mark, int moving, int reused, int pixels, int jointPixels)
{
    const auto& p = Particles[moving];
    const auto& j = Joints[0];
    vec3_t light{};
    RequestTerrainLight(FocusX, FocusY, light);
    std::printf("MOTION,%d,%.8f,%.8f,%.8f,%.8f,%.8f,%d,"
                    "%.8f,%.8f,%.8f,%.8f,%.8f,%d,%d,%.8f,%.8f,%.8f,%d,%d,%d,%d\n",
                mark, p.Position[0],p.Position[1],p.Position[2],p.Scale,p.LifeTime,int(p.Live),
                j.Position[0],j.Position[1],j.Position[2],j.LifeTime,j.Light[2],j.NumTails,int(j.Live),
                light[0],light[1],light[2],SpriteCount(),reused,pixels,jointPixels);
}
}

int RunOptionsRenderProof()
{
    Setup();
    VERIFY(Bitmaps.LoadImage(Texture,L"motion.tga",GL_NEAREST,GL_CLAMP_TO_EDGE));
    VERIFY(Bitmaps.LoadImage(BITMAP_JOINT_THUNDER,L"ribbon.tga",GL_NEAREST,GL_REPEAT));
    std::srand(9173);
    const int moving = CreateParticle(BITMAP_LIGHT,pos,angle,color,9,3.f);
    const int shortLived = CreateParticle(BITMAP_LIGHT,pos,angle,color,1,2.f);
    const int glow = CreateParticle(BITMAP_LIGHTNING + 1,pos,angle,color,0,2.f);
    const int emitter = CreateParticle(BITMAP_SHINY,pos,angle,color,2,2.f);
    VERIFY(moving == 0 && shortLived == 1 && glow == 2 && emitter == 3);
    Particles[moving].Velocity[0] = 0.9f;
    Particles[moving].Velocity[1] = -0.4f;
    Particles[shortLived].LifeTime = 4.f;
    Particles[shortLived].iNumBone = 1234;
    Particles[shortLived].TurningForce[0] = 99.f;
    Particles[glow].LifeTime = 47.f;
    Particles[emitter].LifeTime = 48.f;
    vec3_t target{FocusX + 500.f, FocusY + 100.f, pos[2]};
    CreateJoint(BITMAP_JOINT_THUNDER + 1,pos,target,angle,0,nullptr,24.f,-1,0,0,-1,color);
    VERIFY(Joints[0].Live);
    // Retain the production movement, fade and tail code while keeping a ribbon
    // alive across the two-second contract (the stock subclass is shorter).
    Joints[0].LifeTime = 61.f;
    Joints[0].MaxTails = 36;
    const bool baseline = std::getenv("MU_NATIVE_MOTION_BASELINE") != nullptr;
    bool variable = false;
    int rate = 60;
    if (const char* arg = std::getenv("MU_NATIVE_MOTION_RATE"))
    {
        variable = arg[0] == 'v';
        if (!variable) rate = std::atoi(arg);
    }
    VERIFY(rate == 30 || rate == 60 || rate == 144 || rate == 240);

    // Initialize fixed clocks at t=0, then feed ordered rational timestamps.
    InitTerrainLight(); MoveJoints(); MoveParticles();
    double elapsed = 0.;
    int reused = -1, nonTickLightFrames = 0, spriteReplayFrames = 0, restoredFrames = 0;
    int frame = 0, expectedReplay = 0;
    constexpr std::array variableSteps{4.3, 8.1, 34.2, 11.9, 17.2, 29.1, 5.6};
    while (elapsed < 2000. - 1.e-7)
    {
        const double prior = elapsed;
        const double nextMark = prior < 1000. - 1.e-7 ? 1000. : 2000.;
        ++frame;
        elapsed = variable ? std::min(nextMark, prior + variableSteps[(frame-1)%variableSteps.size()])
                           : 1000.*frame/rate;
        const double dt = elapsed-prior;
        WorldTime = Origin + elapsed;
        FPS = 1000./dt;
        FPS_ANIMATION_FACTOR = static_cast<float>(std::min(dt/40.,1.));
        InitTerrainLight();
        MoveJoints();
        MoveParticles();
        MoveSprites();
        if (std::abs(elapsed-1000.) < 1.e-7)
        {
            VERIFY(!Particles[shortLived].Live);
            reused = CreateParticle(BITMAP_LIGHT,pos,angle,color,1,2.f);
            VERIFY(reused == shortLived && Particles[reused].Live);
            if (!baseline)
                VERIFY(Particles[reused].iNumBone == 0 && Particles[reused].TurningForce[0] == 0.f);
            Particles[reused].LifeTime = 4.f;
        }
        vec3_t current{};
        RequestTerrainLight(FocusX,FocusY,current);
        const bool between = std::floor((prior+1.e-6)/40.) == std::floor((elapsed+1.e-6)/40.);
        if (between && elapsed > 80. && elapsed < 1800.)
        {
            ++expectedReplay;
            nonTickLightFrames += current[0] > 0.05f;
            spriteReplayFrames += SpriteCount() > 0;
        }
        if (elapsed > 1920.) restoredFrames += current[0] == 0.f && SpriteCount() == 0;

        const bool checkpoint = std::abs(elapsed-1000.) < 1.e-7 || std::abs(elapsed-2000.) < 1.e-7;
        // Exercise the real sprite render and retirement every frame. Pixel
        // checks are for non-empty geometry, not an assertion of same sampling
        // phases across every render timestamp.
        RHI::BeginFrame();
        glClearColor(0.f,0.f,0.f,1.f);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        BeginOpengl();
        ResetFrustrumBoundsFullTerrain();
        BeginSprite();
        if (checkpoint)
        {
            RenderParticles();
            EndSprite();
            const int pixels = VisiblePixelCount(120,"particle");
            VERIFY(pixels > 0);
            glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            countRibbonDraw = true;
            // Snapshot UV scroll at nonzero phase, not only at multiples of one second.
            const double sampleTime = WorldTime;
            WorldTime += 123.0;
            RenderJoints();
            WorldTime = sampleTime;
            countRibbonDraw = false;
            const int ribbonPixels = VisiblePixelCount(480,"ribbon");
            VERIFY(ribbonPixels > 0 || baseline);
            Snapshot(static_cast<int>(std::lround(elapsed)),moving,reused,pixels,ribbonPixels);
            BeginSprite();
        }
        RenderSprites();
        RetireSprites();
        EndSprite();
        IR::Flush();
        RHI::EndFrame();
        VERIFY(SpriteCount() == 0);
    }
    std::printf("MOTION_REPLAY,%d,%d,%d\n", nonTickLightFrames,spriteReplayFrames,restoredFrames);
    VERIFY(FindParticle(BITMAP_LIGHT,9) == moving);
    std::printf("MOTION_INDEXED_DRAWS,%d\n", indexedRibbonDraws);
    if (std::getenv("MU_NATIVE_MOTION_REQUIRE_INDEXED"))
        VERIFY(indexedRibbonDraws == 2);
    else if (std::getenv("MU_LEGACY_JOINT_STREAM"))
        VERIFY(indexedRibbonDraws == 0);
    if (!baseline)
    {
        VERIFY(nonTickLightFrames == expectedReplay && spriteReplayFrames == expectedReplay && restoredFrames > 0);
        VERIFY(!Particles[shortLived].Live && !Particles[glow].Live && !Particles[emitter].Live);
        // An owner can die/rebirth at the same address with the same Type
        // between updates. Only the old dependent must be retired.
        constexpr int ownerType = BITMAP_LIGHT;
        CreateEffect(ownerType,pos,angle,color);
        VERIFY(Effects[0].Live && Effects[0].Type == ownerType);
        const int oldChild = CreateParticle(BITMAP_LIGHT,pos,angle,color,1,2.f,&Effects[0]);
        VERIFY(oldChild > 0 && Particles[oldChild].Live);
        Particles[oldChild].LifeTime = 100.f;
        DeleteEffect(ownerType);
        VERIFY(!Effects[0].Live);
        CreateEffect(ownerType,pos,angle,color);
        VERIFY(Effects[0].Live && Effects[0].Type == ownerType);
        const int newChild = CreateParticle(BITMAP_LIGHT,pos,angle,color,1,2.f,&Effects[0]);
        VERIFY(newChild > 0 && newChild != oldChild && Particles[newChild].Live);
        Particles[newChild].LifeTime = 100.f;
        WorldTime += 40.;
        InitTerrainLight();
        MoveParticles();
        VERIFY(!Particles[oldChild].Live && Particles[newChild].Live);
        std::puts("MOTION_OWNER_LEASE,old_retired,new_live");
        // Reuse the retired 35-segment joint at a distant position. The new
        // birth has a single seed, not a line connecting old and new worlds.
        DeleteJoint(BITMAP_JOINT_THUNDER+1,nullptr);
        vec3_t far{FocusX+9000.f,FocusY+9000.f,pos[2]};
        CreateJoint(BITMAP_JOINT_THUNDER+1,far,far,angle,0,nullptr,24.f,-1,0,0,-1,color);
        VERIFY(Joints[0].Live && Joints[0].NumTails <= 0);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        RenderJoints();
        VERIFY(VisiblePixelCount(480) == 0);
    }
    return 0;
}
