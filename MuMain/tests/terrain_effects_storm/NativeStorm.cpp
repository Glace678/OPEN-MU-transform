// Benchmark-only replacement for the opt-in native Main framebuffer probe.
// It uses native SDL/GL, real client terrain/particle/joint entry points and
// procedurally generated fixture assets. Not linked into the shipped client.
#include "stdafx.h"
#include <GL/glext.h>
#include <SDL3/SDL.h>

#include "App/Platform/Windows/Winmain.h"
#include "Camera/CameraState.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/TerrainShader.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Scenes/SceneConstants.h"
#include "World/MapInfra/MapManager.h"
#include "UI/NewUI/Options/NewUIOptionWindow.h"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <csignal>
#include <execinfo.h>

extern EGameScene SceneFlag;
extern bool TerrainGrassEnable;
extern bool ActiveTerrain;

namespace
{
using Clock = std::chrono::steady_clock;
using Counter = FrameProfiler::Counter;
constexpr int ParticleCount = 3000;
constexpr int JointCount = 500;
constexpr int LightCount = 32;
constexpr int RibbonTextures = 8;
constexpr int TextureFirst = BITMAP_MAPTILE + 12;
constexpr int WarmupFrames = 20;
constexpr std::array<double, 8> VrrRates{144., 119., 237., 61., 96., 58., 163., 190.};
static_assert(ParticleCount == MAX_PARTICLES && JointCount == MAX_JOINTS);

PFNGLBINDBUFFERPROC realBindBuffer;
PFNGLBUFFERDATAPROC realBufferData;
PFNGLBUFFERSUBDATAPROC realBufferSubData;
PFNGLMAPBUFFERRANGEPROC realMapBufferRange;
GLuint boundArrayBuffer;
bool measuring;
std::uint64_t uploadBytes;
std::uint64_t terrainBytes;
std::uint64_t effectsBytes;
std::uint64_t lightBytes;
int lightUploads;
std::uint64_t terrainIndices;
std::uint64_t retainedJointIndices;

void RecordUpload(GLenum target, GLsizeiptr bytes)
{
    if (!measuring || bytes <= 0)
        return;
    const auto amount = static_cast<std::uint64_t>(bytes);
    uploadBytes += amount;
    using Pass = FrameProfiler::Pass;
    const auto pass = FrameProfiler::CurrentPass();
    if (pass == Pass::Terrain)
        terrainBytes += amount;
    if (pass == Pass::Particles || pass == Pass::Joints)
        effectsBytes += amount;
    if (target == GL_ARRAY_BUFFER &&
        (boundArrayBuffer == g_VBO_TerrainLight[0] || boundArrayBuffer == g_VBO_TerrainLight[1]))
    {
        lightBytes += static_cast<std::uint64_t>(bytes);
        ++lightUploads;
    }
}

void APIENTRY BindBufferProbe(GLenum target, GLuint buffer)
{
    if (target == GL_ARRAY_BUFFER)
        boundArrayBuffer = buffer;
    realBindBuffer(target, buffer);
}

void APIENTRY BufferDataProbe(GLenum target, GLsizeiptr size, const void* data, GLenum usage)
{
    if (data)
        RecordUpload(target, size);
    realBufferData(target, size, data, usage);
}

void APIENTRY BufferSubDataProbe(GLenum target, GLintptr offset, GLsizeiptr size, const void* data)
{
    if (data)
        RecordUpload(target, size);
    realBufferSubData(target, offset, size, data);
}

void* APIENTRY MapBufferRangeProbe(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access)
{
    auto* pointer = realMapBufferRange(target, offset, length, access);
    if (pointer && (access & GL_MAP_WRITE_BIT))
        RecordUpload(target, length);
    return pointer;
}

bool FixtureAssets()
{
    // Terrain uses a single identical texture. Joint/particle materials use
    // eight real textures in alternating slot order (same dimensions, different RGBAs).
    const bool mixed = std::getenv("MU_NATIVE_STORM_MIXED") != nullptr;
    for (int i = 0; i <= RibbonTextures; ++i)
    {
        const bool rgb = mixed && i >= 1 && i <= 6;
        wchar_t path[32];
        std::swprintf(path, std::size(path), L"storm-%d.%ls", i, rgb ? L"jpg" : L"tga");
        if (!Bitmaps.LoadImage(i ? TextureFirst + i - 1 : BITMAP_MAPTILE, path, GL_NEAREST, GL_REPEAT))
            return false;
    }
    return true;
}

void PopulateTerrain()
{
    for (int y = 0; y < TERRAIN_SIZE; ++y)
        for (int x = 0; x < TERRAIN_SIZE; ++x)
        {
            const int i = TERRAIN_INDEX(x, y);
            BackTerrainHeight[i] = static_cast<float>(std::sin(x * 0.04) * 48. + std::cos(y * 0.05) * 34.);
            TerrainMappingLayer1[i] = TerrainMappingLayer2[i] = 0;
            TerrainMappingAlpha[i] = 0.f;
            TerrainWall[i] = 0;
            Vector(0.19f, 0.22f, 0.26f, TerrainLight[i]);
        }
    ActiveTerrain = true;
    TerrainGrassEnable = false;
    CreateTerrainNormal();
    CreateTerrainLight();
    CreateTerrainVBO();
}

bool PopulateStorm()
{
    const bool mixed = std::getenv("MU_NATIVE_STORM_MIXED") != nullptr;
    std::srand(18539);
    for (int i = 0; i < ParticleCount; ++i)
    {
        vec3_t pos = {12200.f + static_cast<float>((i * 37) % 1600),
                      12400.f + static_cast<float>((i * 73) % 1250),
                      50.f + static_cast<float>((i * 31) % 230)};
        vec3_t angle{};
        vec3_t light{0.08f, 0.11f, 0.22f};
        const int index = CreateParticle(BITMAP_LIGHT, pos, angle, light, 1, 2.0f);
        if (index < 0 || index >= MAX_PARTICLES || !Particles[index].Live)
            return false;
        auto& particle = Particles[index];
        const int texture = mixed ? (i % 48 < 40 ? i % 6 : 6 + i % 2) : i % RibbonTextures;
        particle.TexType = TextureFirst + texture;
        particle.LifeTime = 5000.f;
        particle.Velocity[0] = float((i % 9) - 4) * 0.2f;
    }
    for (int i = 0; i < JointCount; ++i)
    {
        vec3_t pos = {12200.f + static_cast<float>((i * 43) % 1500),
                      12400.f + static_cast<float>((i * 37) % 1200),
                      90.f + static_cast<float>((i * 19) % 160)};
        vec3_t target{pos[0] + 650.f, pos[1] + 100.f, pos[2]};
        vec3_t angle{0.f, 0.f, 75.f};
        vec3_t light{0.1f, 0.13f, 0.25f};
        CreateJoint(BITMAP_JOINT_THUNDER + 1, pos, target, angle, 0, nullptr, 24.f, -1, 0, 0, -1, light);
        auto& joint = Joints[i];
        if (!joint.Live)
            return false;
        joint.TexType = TextureFirst + (i % RibbonTextures);
        joint.LifeTime = 5000.f;  // long-lived stress fixture, not a production skill lifetime
        joint.Velocity = 18.f;
        joint.MaxTails = 46;
        joint.Light[2] = static_cast<float>(joint.MaxTails);
    }
    return true;
}

void Add32MovingLights()
{
    for (int i = 0; i < LightCount; ++i)
    {
        const double phase = WorldTime * 0.0035 + i * 0.59;
        const float x = 12800.f + 350.f * static_cast<float>(std::sin(phase)) + 70.f * (i % 5);
        const float y = 13000.f + 300.f * static_cast<float>(std::cos(phase * 0.9)) + 50.f * (i % 7);
        vec3_t light{0.048f, 0.037f, 0.069f};
        AddTerrainLight(x, y, light, 3, PrimaryTerrainLight);
    }
}

void View(bool regular)
{
    constexpr float flatFocus = 13000.f;
    Vector(flatFocus, regular ? 14400.f : flatFocus, 1800.f, g_Camera.Position);
    Vector(regular ? 38.f : 0.f, 0.f, 0.f, g_Camera.Angle);
    g_Camera.FOV = 55.f;
    g_Camera.ViewNear = 50.f;
    g_Camera.ViewFar = 3900.f;
    g_Camera.TopViewEnable = !regular;
    BeginOpengl();
    if (regular)
        CreateFrustrum(float(WindowWidth) / REFERENCE_WIDTH, float(WindowHeight) / REFERENCE_HEIGHT, g_Camera.Position);
    else
        ResetFrustrumBoundsFullTerrain();
}

double Milliseconds(Clock::time_point a, Clock::time_point b)
{
    return std::chrono::duration<double, std::milli>(b - a).count();
}

bool CaptureFramebuffer(const char* path)
{
    std::vector<unsigned char> rgb(static_cast<std::size_t>(WindowWidth) * WindowHeight * 3);
    if (!RHI::ReadWindowBackbuffer(WindowWidth, WindowHeight, rgb.data()))
        return false;
    std::FILE* file = std::fopen(path, "wb");
    if (!file)
        return false;
    std::fprintf(file, "P6\n%u %u\n255\n", WindowWidth, WindowHeight);
    const auto written = std::fwrite(rgb.data(), 1, rgb.size(), file);
    const int closed = std::fclose(file);
    return written == rgb.size() && closed == 0;
}

struct Roster
{
    int particles = 0;
    int joints = 0;
    int jointSegments = 0;
};

Roster CountRoster()
{
    Roster roster;
    for (int i = 0; i < ParticleCount; ++i)
        roster.particles += Particles[i].Live;
    for (int i = 0; i < JointCount; ++i)
    {
        roster.joints += Joints[i].Live && Joints[i].NumTails > 1;
        if (Joints[i].Live)
            roster.jointSegments += std::max(0, Joints[i].NumTails);
    }
    return roster;
}
}

// The early acceptance hook runs before the scene constructs UI windows.
// Supply only its real options object; particle settings/rendering are unchanged.
extern "C" SEASON3B::CNewUIOptionWindow* __wrap__ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv(const void*)
{
    static SEASON3B::CNewUIOptionWindow option;
    return &option;
}

extern "C" void APIENTRY __real_glDrawElements(GLenum, GLsizei, GLenum, const void*);
extern "C" void APIENTRY __wrap_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices)
{
    if (measuring && mode == GL_TRIANGLES)
    {
        if (FrameProfiler::CurrentPass() == FrameProfiler::Pass::Terrain)
            terrainIndices += static_cast<std::uint64_t>(count);
        else if (FrameProfiler::CurrentPass() == FrameProfiler::Pass::Joints)
            retainedJointIndices += static_cast<std::uint64_t>(count);
    }
    __real_glDrawElements(mode, count, type, indices);
}

extern "C" SDL_FunctionPointer __real_SDL_GL_GetProcAddress(const char*);
extern "C" SDL_FunctionPointer __wrap_SDL_GL_GetProcAddress(const char* name)
{
    auto fn = __real_SDL_GL_GetProcAddress(name);
    if (!fn)
        return fn;
    if (std::strcmp(name, "glBindBuffer") == 0)
    {
        realBindBuffer = reinterpret_cast<PFNGLBINDBUFFERPROC>(fn);
        return reinterpret_cast<SDL_FunctionPointer>(&BindBufferProbe);
    }
    if (std::strcmp(name, "glBufferData") == 0)
    {
        realBufferData = reinterpret_cast<PFNGLBUFFERDATAPROC>(fn);
        return reinterpret_cast<SDL_FunctionPointer>(&BufferDataProbe);
    }
    if (std::strcmp(name, "glBufferSubData") == 0)
    {
        realBufferSubData = reinterpret_cast<PFNGLBUFFERSUBDATAPROC>(fn);
        return reinterpret_cast<SDL_FunctionPointer>(&BufferSubDataProbe);
    }
    if (std::strcmp(name, "glMapBufferRange") == 0)
    {
        realMapBufferRange = reinterpret_cast<PFNGLMAPBUFFERRANGEPROC>(fn);
        return reinterpret_cast<SDL_FunctionPointer>(&MapBufferRangeProbe);
    }
    return fn;
}

int RunOptionsRenderProof()
{
    if (std::getenv("MU_NATIVE_STORM_DEBUG"))
        std::signal(SIGSEGV, [](int) {
            void* frames[24];
            backtrace_symbols_fd(frames, backtrace(frames, 24), 2);
            std::_Exit(139);
        });
    const bool regular = std::getenv("MU_NATIVE_STORM_REGULAR") != nullptr;
    const char* requestedFrames = std::getenv("MU_NATIVE_STORM_FRAMES");
    const char* requestedRate = std::getenv("MU_NATIVE_STORM_RATE");
    const int frames = requestedFrames ? std::atoi(requestedFrames) : 36;
    const int rate = requestedRate ? std::atoi(requestedRate) : 25;
    if (frames < 1 || (rate != 0 && rate < 25) || !TerrainShader::Instance().IsCreated() || !FixtureAssets())
        return 42;
    g_bWndActive = true;
    FogEnable = false;
    gMapManager.WorldActive = WD_0LORENCIA;
    SceneFlag = regular ? MAIN_SCENE : LOG_IN_SCENE;
    FPS = 25.;
    FPS_ANIMATION_FACTOR = 1.f;
    WorldTime = 1000.;

    PopulateTerrain();
    if (!g_VBO_TerrainLight[0] || !g_VBO_TerrainLight[1] || !PopulateStorm())
        return 43;
    using FrameProfiler::CounterValue;
    using FrameProfiler::Pass;
    FrameProfiler::g_CountersEnabled = true;
    std::printf("STORM_DRIVER,%s,%s,%ux%u\n", glGetString(GL_RENDERER), glGetString(GL_VERSION), WindowWidth,
                WindowHeight);
    for (int n = 0; n < WarmupFrames + frames; ++n)
    {
        // Saturate both histories at the same legacy reference rate first.
        FPS = n < WarmupFrames ? 25. : rate != 0 ? rate : VrrRates[(n - WarmupFrames) % VrrRates.size()];
        FPS_ANIMATION_FACTOR = static_cast<float>(25. / FPS);
        WorldTime += 1000. / FPS;
        RHI::BeginFrame();
        glClearColor(0.02f, 0.03f, 0.05f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        View(regular);
        FrameProfiler::ResetCounters();
        uploadBytes = terrainBytes = effectsBytes = lightBytes = 0;
        lightUploads = 0;
        terrainIndices = retainedJointIndices = 0;
        measuring = true;
        const auto start = Clock::now();
        InitTerrainLight();
        Add32MovingLights();
        MoveJoints();
        MoveParticles();
        const auto update = Clock::now();
        {
            FRAME_PROFILE(Terrain);
            RenderTerrain(false);
            IR::Flush();
        }
        {
            FRAME_PROFILE(Joints);
            RenderJoints();
            IR::Flush();
        }
        if (n == WarmupFrames)
            if (const char* proof = std::getenv("MU_NATIVE_STORM_PIXEL_PROOF"))
                if (!CaptureFramebuffer(proof))
                    return 47;
        {
            FRAME_PROFILE(Particles);
            RenderParticles();
            IR::Flush();
        }
        const auto submitted = Clock::now();
        measuring = false;
        glFinish();
        const auto drained = Clock::now();
        if (n >= WarmupFrames)
        {
            const auto roster = CountRoster();
            if (roster.particles != ParticleCount || roster.joints != JointCount ||
                !CounterValue(Pass::Joints, Counter::DrawCalls) || !CounterValue(Pass::Particles, Counter::DrawCalls) ||
                !terrainIndices || terrainIndices % 6 != 0)
                return 44;
            std::printf("STORM_FRAME,%d,%.6f,%.6f,%.6f,%llu,%llu,%llu,%llu,%d,%u,%u,%u,%u,%u,%u,%u,%u,%d,%d,%d,%llu,%llu\n", n - WarmupFrames,
                        Milliseconds(start, update), Milliseconds(update, submitted), Milliseconds(submitted, drained),
                        static_cast<unsigned long long>(lightBytes), static_cast<unsigned long long>(uploadBytes),
                        static_cast<unsigned long long>(terrainBytes), static_cast<unsigned long long>(effectsBytes),
                        lightUploads, CounterValue(Counter::DrawCalls), CounterValue(Counter::IRDraws),
                        CounterValue(Pass::Joints, Counter::DrawCalls), CounterValue(Pass::Particles, Counter::DrawCalls),
                        CounterValue(Pass::Joints, Counter::IRDraws), CounterValue(Pass::Particles, Counter::IRDraws),
                        CounterValue(Counter::IRVertices), CounterValue(Pass::Joints, Counter::IRVertices),
                        roster.particles, roster.joints, roster.jointSegments,
                        static_cast<unsigned long long>(terrainIndices / 6),
                        static_cast<unsigned long long>(retainedJointIndices));
            if (n == WarmupFrames)
            {
                std::vector<unsigned char> rgb(static_cast<std::size_t>(WindowWidth) * WindowHeight * 3);
                if (!RHI::ReadWindowBackbuffer(WindowWidth, WindowHeight, rgb.data()))
                    return 45;
                std::size_t shaded = 0;
                for (std::size_t i = 0; i < rgb.size(); i += 3)
                    shaded += rgb[i] > 10 || rgb[i + 1] > 12 || rgb[i + 2] > 18;
                if (shaded < rgb.size() / 15)
                    return 46;
                std::printf("STORM_SHADED_PIXELS,%zu\n", shaded);
            }
        }
        EndOpengl();
        RHI::EndFrame();
    }
    return 0;
}
