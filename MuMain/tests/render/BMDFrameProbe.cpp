// Production BMD::Animation/Transform/RenderBody + real SDL/OpenGL framebuffer. This
// file deliberately also compiles against main: the baseline is NOT a simulated path.
#include "stdafx.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Core/BoneUBO.h"
#include "Render/Core/SceneUBO.h"
#include "Render/Core/RenderConfig.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/BMDMeshShader.h"
#include "Render/Shaders/PlanarShadowShader.h"
#include "Render/Shaders/ItemSpecularShader.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Engine/Object/ZzzObject.h"
#include "Core/Utilities/FrameProfiler.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
std::atomic<unsigned long> newCount{};
std::atomic<bool>          counting{};
}
void* operator new(std::size_t n)
{
    void* p = std::malloc(std::max<size_t>(1, n));
    if (!p)
        throw std::bad_alloc();
    if (counting.load(std::memory_order_relaxed))
        ++newCount;
    return p;
}
void* operator new[](std::size_t n)
{
    return ::operator new(n);
}
void operator delete(void* p) noexcept
{
    std::free(p);
}
void operator delete[](void* p) noexcept
{
    std::free(p);
}
void operator delete(void* p, std::size_t) noexcept
{
    std::free(p);
}
void operator delete[](void* p, std::size_t) noexcept
{
    std::free(p);
}

namespace
{
namespace fs          = std::filesystem;
using Clock           = std::chrono::steady_clock;
constexpr int    Size = 256, Parts = 8, Bones = 32, Entities = 160, Lat = 20, Lon = 24;
constexpr GLuint BaseTex = 4;
using Matrix             = float[3][4];
struct Part
{
    float x, y, rx, ry, rz;
};
// Head, breastplate, hands, boots, wings. A rigged high-poly fixture (not licensed MU art).
constexpr Part shapes[Parts] = {{0, .63f, .25f, .23f, .24f},      {0, .14f, .34f, .36f, .22f},
                                {-.46f, .12f, .13f, .32f, .14f},  {.46f, .12f, .13f, .32f, .14f},
                                {-.18f, -.47f, .14f, .35f, .17f}, {.18f, -.47f, .14f, .35f, .17f},
                                {-.52f, .39f, .32f, .1f, .12f},   {.52f, .39f, .32f, .1f, .12f}};

void MakeGeometry(Mesh_t& mesh, int part, int variant)
{
    constexpr int columns = Lon + 1;
    mesh.NumVertices = mesh.NumNormals = mesh.NumTexCoords = (Lat + 1) * columns;
    mesh.NumTriangles                                      = (Lat - 1) * Lon * 2;
    mesh.Texture                                           = part / 4;
    mesh.Vertices                                          = new Vertex_t[mesh.NumVertices]{};
    mesh.Normals                                           = new Normal_t[mesh.NumNormals]{};
    mesh.TexCoords                                         = new TexCoord_t[mesh.NumTexCoords]{};
    mesh.Triangles                                         = new Triangle_t[mesh.NumTriangles]{};
    const auto& p                                          = shapes[part];
    for (int lat = 0; lat <= Lat; ++lat)
        for (int lon = 0; lon <= Lon; ++lon)
        {
            int         i = lat * columns + lon;
            float       u = float(lon) / Lon, v = float(lat) / Lat;
            double      phi = std::numbers::pi * v, theta = 2 * std::numbers::pi * u;
            const float nx = float(std::sin(phi) * std::cos(theta)), ny = float(std::cos(phi)),
                        nz    = float(std::sin(phi) * std::sin(theta));
            auto& point       = mesh.Vertices[i];
            point.Node        = short(part == 7 ? Bones - 1 : part + 1);
            point.Position[0] = (p.x + p.rx * nx) * (1.f + .06f * variant);
            point.Position[1] = p.y + p.ry * ny;
            point.Position[2] = p.rz * nz + (part >= 6 ? .23f : 0.f);
            auto& normal      = mesh.Normals[i];
            normal.Node       = short((part + 3) % Bones);
            normal.Normal[0]  = nx;
            normal.Normal[1]  = ny;
            normal.Normal[2]  = nz;
            normal.BindVertex = short(i);
            mesh.TexCoords[i] = {u, v};
        }
    int  face     = 0;
    auto triangle = [&](int a, int b, int c) {
        auto& t          = mesh.Triangles[face++];
        t.Polygon        = 3;
        const int keys[] = {a, b, c};
        for (int k = 0; k < 3; ++k)
            t.VertexIndex[k] = t.NormalIndex[k] = t.TexCoordIndex[k] = static_cast<short>(keys[k]);
    };
    for (int y = 0; y < Lat; ++y)
        for (int x = 0; x < Lon; ++x)
        {
            const int a = y * columns + x, b = a + 1, c = a + columns, d = c + 1;
            if (y != 0)
                triangle(a, b, c);
            if (y != Lat - 1)
                triangle(b, d, c);
        }
}

template <class Model> void PrepareLoadedModel(Model& model)
{
    if constexpr (requires { model.PrepareSkinStorage(); })
        model.PrepareSkinStorage();
}
void MakeModel(BMD& m, int variant, bool legacyControl)
{
    m.NumActions                  = 1;
    m.Actions                     = new Action_t[1]{};
    m.Actions[0].NumAnimationKeys = 2;
    m.NumBones                    = Bones;
    m.Bones                       = new Bone_t[Bones]{};
    for (int i = 0; i < Bones; ++i)
    {
        auto& b  = m.Bones[i];
        b.Parent = (i == 0 ? -1 : 0);
        b.Dummy  = (i == Bones - 1);
        if (b.Dummy)
            continue;
        b.BoneMatrixes = new BoneMatrix_t[1]{};
        auto& t        = b.BoneMatrixes[0];
        t.Quaternion   = new vec4_t[2]{};
        t.Position     = new vec3_t[2]{};
        t.Rotation     = new vec3_t[2]{};
        for (int k = 0; k < 2; ++k)
        {
            float angle        = (!legacyControl && i ? ((i % 3) - 1) * (.064f + .1f * k) : 0.f);
            t.Quaternion[k][2] = std::sin(angle);
            t.Quaternion[k][3] = std::cos(angle);
            t.Position[k][1]   = !legacyControl && i && k ? .018f : 0.f;
        }
    }
    m.NumMeshs     = Parts;
    m.Meshs        = new Mesh_t[Parts]{};
    m.IndexTexture = new GLuint[Parts]{};
    for (int i = 0; i < Parts; ++i)
    {
        m.IndexTexture[i] = BaseTex + (i % 2);
        MakeGeometry(m.Meshs[i], i, variant);
        if (legacyControl)
            for (int j = 0; j < m.Meshs[i].NumNormals; ++j)
                m.Meshs[i].Normals[j].Node = m.Meshs[i].Vertices[j].Node;
    }
    m.LightEnable  = !legacyControl;
    m.BodyLight[0] = .75f;
    m.BodyLight[1] = .625f;
    m.BodyLight[2] = .5f;
    PrepareLoadedModel(m);
    m.UploadStaticVBOs();
}

void MakeTexture(GLuint id, int seed, bool cutout)
{
    const auto    path = fs::absolute("skin-fixture-" + std::to_string(seed));
    constexpr int side = 8;
    unsigned char h[22]{};
    h[6]  = 2;
    h[16] = side;
    h[18] = side;
    h[20] = 32;
    h[21] = 8;
    std::ofstream out(path.string() + ".OZT", std::ios::binary);
    out.write((char*)h, sizeof(h));
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++)
        {
            unsigned char px[] = {static_cast<unsigned char>(30 + ((x * 17 + seed * 11) % 140)),
                                  static_cast<unsigned char>(65 + ((y * 13 + seed * 5) % 140)),
                                  static_cast<unsigned char>(50 + (((x ^ y) * 17 + seed * 3) % 140)),
                                  static_cast<unsigned char>(cutout && ((x ^ y) & 2) ? 0 : 255)};
            out.write((char*)px, 4);
        }
    out.close();
    // Linux loader accepts lowercase paths; don't rely on a case-folding filesystem.
    fs::rename(path.string() + ".OZT", path.string() + ".ozt");
    if (!Bitmaps.LoadImage(id, path.wstring() + L".tga", GL_NEAREST, GL_REPEAT))
        throw std::runtime_error("load texture " + path.string());
    if (!cutout)
        Bitmaps.GetTexture(id)->Components = 3;
}

class Context
{
public:
    Context()
    {
        InitRenderConfig();
        g_HDRemaster = false;
        if (!SDL_Init(SDL_INIT_VIDEO))
            throw std::runtime_error(SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);
        w = SDL_CreateWindow("BMD contract", Size, Size, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        c = w ? SDL_GL_CreateContext(w) : nullptr;
        if (!c || !SDL_GL_MakeCurrent(w, c))
            throw std::runtime_error(SDL_GetError());
        g_CoreProfile = true;
        if (!RHI::Init(nullptr, Size, Size))
            throw std::runtime_error("RHI init");
        RHI::SetViewport(0, 0, Size, Size);
        GlobalUBO::Instance().Create();
        const float projection[16] = {1.f, 0, 0,    0, 0, 1.f, 0, 0,
                                      0,   0, .05f, 0, 0, 0,   0, 1.f};  // includes the game's z+5 ground bias
        GlobalUBO::Instance().SetProj(projection);
        SceneUBO::Instance().Create();
        BoneUBO::Instance().Create();
        BMDMeshShader::Instance().Create();
        CItemSpecularShader::Instance().Init();
        if (!CPlanarShadowShader::Instance().Init() || !BMDMeshShader::Instance().IsCreated())
            throw std::runtime_error("production shader init");
        GLuint ids[] = {BaseTex, BaseTex + 1, BITMAP_CHROME, BITMAP_CHROME2, BITMAP_CHROME6, BITMAP_SHINY};
        int    seed  = 0;
        for (auto id : ids)
            MakeTexture(id, ++seed, id == BaseTex + 1);
        glDepthFunc(GL_LEQUAL);
        FrameProfiler::g_CountersEnabled = true;
    }
    ~Context()
    {
        Bitmaps.UnloadAllImages();
        CPlanarShadowShader::Instance().Shutdown();
        BMDMeshShader::Instance().Destroy();
        BoneUBO::Instance().Destroy();
        SceneUBO::Instance().Destroy();
        GlobalUBO::Instance().Destroy();
        RHI::Shutdown();
        SDL_GL_DestroyContext(c);
        SDL_DestroyWindow(w);
        SDL_Quit();
    }

private:
    SDL_Window*   w{};
    SDL_GLContext c{};
};

auto Millis(Clock::time_point t)
{
    return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}
struct Sample
{
    double        frame, submission, skin;
    unsigned      calls;
    unsigned long alloc;
};
Sample Frame(BMD* models, int number, int f, int state, bool prepare)
{
    FrameProfiler::ResetCounters();
    newCount     = 0;
    counting     = true;
    auto   start = Clock::now();
    double skin  = 0;
    RHI::BeginFrame();
    RHI::SetDepthWriteEnabled(true);
    RHI::SetDepthTestEnabled(true);
    glClearColor(.0625f, .125f, .25f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    WorldTime = 1024.f + f * 16.f;
    vec3_t zero{}, low = {-1, -1, -1}, high = {1, 1, 1};
    OBB_t  box{};
    Matrix palette[MAX_BONES];
    vec3_t attachment[MAX_BONES];
    OBJECT actor;
    // OBJECT creates no game assets here and remains outside the entity loop.
    for (int i = 0; i < number; ++i)
    {
        BMD&        m    = models[i % 3];
        const float time = .25f * ((i + f) % 8);
        m.BodyScale      = number == 1 ? .9f : .059f;
        m.BodyOrigin[0]  = number == 1 ? 0.f : (float(i % 16) + .5f) / 8.f - 1.f;
        m.BodyOrigin[1]  = number == 1 ? 0.f : (float(i / 16) + .5f) / 5.f - 1.f;
        m.BodyOrigin[2]  = 0.f;
        auto ts          = Clock::now();
        m.Animation(palette, time, 0.f, 0, zero, zero, false, false);
        actor.AnimationFrame      = time;
        actor.PriorAnimationFrame = 0.f;
        actor.Scale               = m.BodyScale;
        m.AnimationTransformOnlySelf(attachment, &actor);  // real attachment-query helper, once per visible entity
        m.Transform(palette, low, high, &box, true, state == 13 ? .875f : 0.f);
        if (prepare)
        {
            m.EnsureCpuVertices();
            m.EnsureCpuNormals();
        }
        skin += Millis(ts);
        if (state == 6)
        {
            m.RenderBodyShadow(-1, -1);
            continue;
        }
        int   flags = RENDER_TEXTURE;
        float alpha = 1.f;
        if (state == 1)
            alpha = .5f;
        if (state == 2)
            flags |= RENDER_BRIGHT;
        if (state == 3)
            flags = RENDER_CHROME4 | RENDER_BRIGHT;
        if (state == 4)
            flags = RENDER_METAL;
        if (state == 5)
            flags = RENDER_OIL;
        if (state == 11)
            flags = RENDER_COLOR;
        if (state >= 7 && state <= 10)
        {
            float tint[] = {.65f, .57f, .75f};
            CItemSpecularShader::Instance().Begin(static_cast<EShaderVariant>(state - 6), 0, 0, 0, 0, m.BodyLight,
                                                  tint);
        }
        m.RenderBody(flags, alpha, -1, 1.f, 0, 0, state == 12 ? 1 : -1);
        if (state >= 7 && state <= 10)
            CItemSpecularShader::Instance().End();
        if (state == 14)
        {
            m.RenderBody(RENDER_CHROME | RENDER_BRIGHT, .5f);
            m.RenderBody(RENDER_METAL | RENDER_BRIGHT, .75f);
        }
    }
    auto submission = Millis(start);
    glFinish();
    auto frame = Millis(start);
    counting   = false;
    auto error = glGetError();
    if (error != GL_NO_ERROR)
        throw std::runtime_error("GL error=" + std::to_string(error));
    return {frame, submission, skin, FrameProfiler::CounterValue(FrameProfiler::Counter::DrawCalls), newCount.load()};
}

void PixelCases(BMD* models, const fs::path& path, bool legacyControl)
{
    std::array<unsigned char, Size * Size * 4> rgba{};
    for (int state = 0; state < 15; ++state)
    {
        // Controls cover unchanged classic behavior. Mixed-node lighting and repaired
        // chrome bindings intentionally differ from main and have a scalar oracle instead.
        if (legacyControl && state != 0 && state != 1 && state != 2 && state != 12)
            continue;
        Frame(models, 1, 1, state, false);
        glReadPixels(0, 0, Size, Size, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        std::ofstream image(path / ("pass" + std::to_string(state) + ".rgba"), std::ios::binary);
        image.write((char*)rgba.data(), rgba.size());
    }
}
void Bench(BMD* models, const fs::path& path, int frames, bool cpu)
{
    std::ofstream file(path / "frames.csv");
    file << "frame_ms,submission_ms,skin_ms,draw_calls,cpp_new_calls\n";
    for (int i = -8; i < frames; ++i)
    {
        auto s = Frame(models, Entities, i + 8, 0, cpu);
        if (i >= 0)
            file << s.frame << ',' << s.submission << ',' << s.skin << ',' << s.calls << ',' << s.alloc << '\n';
    }
}
}
int main(int argc, char** argv)
{
    try
    {
        if (argc < 3)
            return 2;
        auto dir = fs::absolute(argv[2]);
        fs::create_directories(dir);
        fs::current_path(dir);
        const bool legacyControl = std::string(argv[1]) == "classic-control";
        Context    context;
        BMD        models[3];
        for (int i = 0; i < 3; ++i)
            MakeModel(models[i], i, legacyControl);
        std::ofstream info(dir / "driver.txt");
        info << glGetString(GL_RENDERER) << " | " << glGetString(GL_VERSION) << '\n';
        if (std::string(argv[1]) == "pixels" || legacyControl)
            PixelCases(models, dir, legacyControl);
        else
            Bench(models, dir, argc > 3 ? std::stoi(argv[3]) : 40, std::getenv("OPENMU_BMD_CPU_SKINNING") != nullptr);
        return 0;
    }
    catch (const std::exception& e)
    {
        std::ofstream("probe-error.txt") << e.what() << '\n';
        return 1;
    }
}
