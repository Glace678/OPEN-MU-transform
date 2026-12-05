// Opt-in evidence harness. It runs the production MuMain loaders, animation,
// shaders, drawing and RHI readback, but it is not a networked gameplay scene.
#include "stdafx.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/SceneUBO.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/BMDMeshShader.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include <SDL3/SDL.h>
#include <clocale>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
namespace
{
constexpr float Background[] = {34.f / 255, 37.f / 255, 43.f / 255, 1.f};

bool OpenModel(BMD& model, const fs::path& path)
{
    const auto parent = path.parent_path().wstring() + L"/";
    return model.Open2(parent.c_str(), path.filename().wstring().c_str(), true);
}

bool LoadTexture(GLuint index, fs::path path, GLuint wrap)
{
    auto ext = path.extension().string();
    for (auto& c : ext)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    if (ext != ".ozj" && ext != ".ozt") return false;
    path.replace_extension(ext == ".ozj" ? ".jpg" : ".tga");
    if (!Bitmaps.LoadImage(index, path.wstring(), GL_LINEAR, wrap)) return false;
    const auto& bitmap = Bitmaps[index];
    RHI::BindTexture(RHI::TextureHandle{bitmap.TextureNumber}, 0);
    GLint width = 0, height = 0, mipWidth = 0, wrapS = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 1, GL_TEXTURE_WIDTH, &mipWidth);
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &wrapS);
    std::cerr << "FRAME_TEXTURE " << index << ' ' << bitmap.Width << ' ' << bitmap.Height << ' '
              << width << ' ' << height << ' ' << mipWidth << ' ' << wrapS << ' '
              << static_cast<unsigned>(bitmap.Components) << '\n';
    return true;
}

void SaveFramebuffer(const char* dest, int w, int h)
{
    IR::Flush();
    std::vector<unsigned char> rgb(static_cast<std::size_t>(w) * h * 3u);
    if (!RHI::ReadColorFramebuffer(0, 0, w, h, rgb.data()) || glGetError() != GL_NO_ERROR)
        throw std::runtime_error("OpenGL framebuffer readback failed");
    std::ofstream out(dest, std::ios::binary);
    out << "P6\n" << w << ' ' << h << "\n255\n";
    out.write(reinterpret_cast<const char*>(rgb.data()), static_cast<std::streamsize>(rgb.size()));
    if (!out) throw std::runtime_error("could not save native framebuffer");
}

void RenderStudio(std::istream& scene)
{
    std::string rigPath;
    int action = 0, frame = 0, count = 0;
    float projection[16]{};
    if (!(scene >> std::quoted(rigPath) >> action >> frame))
        throw std::runtime_error("malformed scene rig");
    for (float& value : projection)
        if (!(scene >> value) || !std::isfinite(value))
            throw std::runtime_error("invalid projection matrix");
    if (!(scene >> count) || count < 1 || count > 8)
        throw std::runtime_error("invalid scene model count");

    BMD rig;
    if (!OpenModel(rig, fs::path(rigPath)) || action < 0 || frame < 0 ||
        (rig.NumActions == 0 && (action != 0 || frame != 0)) ||
        (rig.NumActions > 0 && (action >= rig.NumActions || (frame != 0 && frame >= rig.Actions[action].NumAnimationKeys))))
        throw std::runtime_error("could not load model rig/pose: " + rigPath);
    float palette[MAX_BONES][3][4]{};
    for (auto& m : palette) m[0][0] = m[1][1] = m[2][2] = 1.f;
    vec3_t zero{};
    if (rig.NumActions > 0 && rig.Actions[action].NumAnimationKeys > 0)
        rig.Animation(palette, static_cast<float>(frame), static_cast<float>(frame),
                      static_cast<unsigned short>(action), zero, zero, false, false,
                      nullptr, static_cast<short>(action), MAX_BONES);
    GlobalUBO::Instance().SetProj(projection);
    glEnable(GL_DEPTH_TEST);
    GLuint textureId = 1;
    for (int part = 0; part < count; ++part)
    {
        std::string modelPath;
        int slots = 0;
        if (!(scene >> std::quoted(modelPath) >> slots))
            throw std::runtime_error("malformed mesh path");
        BMD model;
        if (!OpenModel(model, fs::path(modelPath)) || slots != model.NumMeshs)
            throw std::runtime_error("could not load model or slot count changed: " + modelPath);
        std::size_t vertices = 0, polygons = 0;
        for (int i = 0; i < slots; ++i)
        {
            vertices += model.Meshs[i].NumVertices;
            polygons += model.Meshs[i].NumTriangles;
        }
        std::cerr << "FRAME_MODEL " << part << ' ' << slots << ' ' << vertices << ' ' << polygons << '\n';
        for (int i = 0; i < slots; ++i)
        {
            std::string path;
            if (!(scene >> std::quoted(path))) throw std::runtime_error("malformed texture path");
            if (path == "-")
            {
                model.IndexTexture[i] = BITMAP_HIDE;
                continue;
            }
            if (!LoadTexture(textureId, fs::path(path), GL_REPEAT))
                throw std::runtime_error("could not load native texture: " + path);
            model.IndexTexture[i] = textureId++;
        }
        OBB_t bounds{};
        model.StreamMesh = -1;
        model.LightEnable = false;
        model.BoneHead = -1;
        model.BodyScale = 1.f;
        model.BodyLight[0] = model.BodyLight[1] = model.BodyLight[2] = 1.f;
        model.Transform(palette, zero, zero, &bounds, false);
        for (int i = 0; i < slots; ++i)
            model.RenderMesh(i, RENDER_TEXTURE, 1.f, -1, 1.f, 0.f, 0.f);
        IR::Flush();
    }
}

void RenderTextureContract(std::istream& scene, int w, int h)
{
    std::string role, image;
    if (!(scene >> role >> std::quoted(image)) || (role != "ui" && role != "tile" && role != "additive"))
        throw std::runtime_error("invalid texture contract scene");
    if (!LoadTexture(1, fs::path(image), role == "tile" ? GL_REPEAT : GL_CLAMP_TO_EDGE))
        throw std::runtime_error("native texture contract load failed");
    const auto& bitmap = Bitmaps[1];
    WindowWidth = w;
    WindowHeight = h;
    BeginBitmap();
    if (role == "additive") EnableAlphaBlend();
    else DisableAlphaBlend();
    glColor4f(1.f, 1.f, 1.f, 1.f);
    if (role == "tile")
        RenderBitmap(1, 0.f, 0.f, static_cast<float>(w), static_cast<float>(h),
                     0.f, 0.f, 4.f, 3.f, false, false, 1.f);
    else
        // Exercise real RenderBitmap size and atlas-crop semantics. With the
        // same source-space rectangle, HD must not grow or shift the widget.
        RenderBitmap(1, 24.f, 16.f, bitmap.Width * 2.f, bitmap.Height * 2.f,
                     0.f, 0.f, 0.75f, 0.75f, false, false, 1.f);
    IR::Flush();
    EndBitmap();
}
}

int main(int argc, char** argv)
{
    std::setlocale(LC_ALL, "");
    if (argc != 7) return 2;  // stock|overlay studio|fixture manifest ppm width height
    const std::string mode = argv[1], kind = argv[2];
    if ((mode != "stock" && mode != "overlay") || (kind != "studio" && kind != "fixture")) return 2;
    int w = 0, h = 0;
    try { w = std::stoi(argv[5]); h = std::stoi(argv[6]); }
    catch (const std::exception&) { return 2; }
    if (w < 64 || h < 64 || w > 2560 || h > 1440) return 2;
    std::ifstream scene(argv[3]);
    if (!scene || !SDL_Init(SDL_INIT_VIDEO))
    {
        std::cerr << "SDL Init: " << SDL_GetError() << '\n';
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_Window* window = SDL_CreateWindow("MuMain HD art proof", w, h, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!window)
    {
        std::cerr << "SDL window: " << SDL_GetError() << '\n';
        SDL_Quit();
        return 1;
    }
    int framebufferWidth = 0, framebufferHeight = 0;
    if (!SDL_GetWindowSizeInPixels(window, &framebufferWidth, &framebufferHeight) ||
        framebufferWidth != w || framebufferHeight != h)
    {
        std::cerr << "unexpected offscreen framebuffer size "
                  << framebufferWidth << 'x' << framebufferHeight << '\n';
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    const auto context = SDL_GL_CreateContext(window);
    if (!context || !SDL_GL_MakeCurrent(window, context))
    {
        std::cerr << "SDL OpenGL: " << SDL_GetError() << '\n';
        if (context) SDL_GL_DestroyContext(context);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    InitRenderConfig();
    g_CoreProfile = true;
    g_HDRemaster = mode == "overlay";
    int rc = 1;
    if (RHI::Init(nullptr, w, h))
    {
        std::cerr << "FRAME_GL " << glGetString(GL_RENDERER) << '\n';
        GlobalUBO::Instance().Create();
        SceneUBO::Instance().Create();
        PassthroughShader::Instance().Create();
        BMDMeshShader::Instance().Create();
        IR::Create();
        try
        {
            RHI::SetViewport(0, 0, w, h);
            RHI::Clear(true, true, Background[0], Background[1], Background[2], Background[3]);
            if (kind == "studio") RenderStudio(scene);
            else RenderTextureContract(scene, w, h);
            SaveFramebuffer(argv[4], w, h);
            rc = 0;
        }
        catch (const std::exception& e) { std::cerr << e.what() << '\n'; rc = 5; }
        Bitmaps.UnloadAllImages();
        IR::Destroy();
        BMDMeshShader::Instance().Destroy();
        PassthroughShader::Instance().Destroy();
        SceneUBO::Instance().Destroy();
        GlobalUBO::Instance().Destroy();
        RHI::Shutdown();
    }
    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return rc;
}
