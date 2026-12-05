// Validate bundled model/texture files through the same loader code as Main.
#include "stdafx.h"
#include "Core/Platform/WinNls.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/HD/HDClientAsset.h"
#include "Render/RHI/RHI.h"
#include "Render/Sprites/GlobalBitmap.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cctype>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#include <unistd.h>

namespace
{
namespace fs = std::filesystem;
constexpr int kContextSize = 32;
constexpr std::array kCategories{"Player", "Monster", "NPC"};
constexpr GLuint kProbeBitmapIndex = 1;  // one asset lives in the cache at a time

// The game's .NET bridge can write a wide diagnostic before main. With
// libstdc++ this can leave narrow std::cout silent even after unsyncing it.
// Keep the probe's machine-readable output independent of C stream orientation.
class ProbeOutputBuffer final : public std::streambuf
{
protected:
    std::streamsize xsputn(const char* data, std::streamsize size) override
    {
        std::streamsize written = 0;
        while (written < size)
        {
            const auto n = ::write(STDOUT_FILENO, data + written, static_cast<std::size_t>(size - written));
            if (n < 0 && errno == EINTR)
                continue;
            if (n <= 0)
                break;
            written += n;
        }
        return written;
    }

    int_type overflow(int_type value) override
    {
        if (traits_type::eq_int_type(value, traits_type::eof()))
            return traits_type::not_eof(value);
        const char c = traits_type::to_char_type(value);
        return xsputn(&c, 1) == 1 ? value : traits_type::eof();
    }
};

std::ostream& ProbeOutput()
{
    static ProbeOutputBuffer buffer;
    static std::ostream output(&buffer);
    return output;
}

class HeadlessContext
{
public:
    bool Start()
    {
        if (!SDL_Init(SDL_INIT_VIDEO))
            return false;
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        window = SDL_CreateWindow("MuMain HD asset probe", kContextSize, kContextSize,
                                  SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        if (!window)
            return false;
        context = SDL_GL_CreateContext(window);
        if (!context || !SDL_GL_MakeCurrent(window, context))
            return false;

        g_CoreProfile = true;
        initialized = RHI::Init(nullptr, kContextSize, kContextSize);
        return initialized && RHI::GetCaps().maxTextureSize > 0;
    }

    ~HeadlessContext()
    {
        if (initialized)
            RHI::Shutdown();
        if (context)
            SDL_GL_DestroyContext(context);
        if (window)
            SDL_DestroyWindow(window);
        SDL_Quit();
    }

private:
    SDL_Window* window = nullptr;
    SDL_GLContext context = nullptr;
    bool initialized = false;
};

std::string Lower(std::string value)
{
    for (char& c : value)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

std::wstring WidePath(const fs::path& path)
{
    const auto& utf8 = path.native();
    const int length = static_cast<int>(utf8.size());
    const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), length, nullptr, 0);
    if (needed <= 0)
        throw std::runtime_error("cannot decode UTF-8 asset path: " + utf8);

    std::wstring result(static_cast<size_t>(needed), L'\0');
    if (MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), length, result.data(), needed) != needed)
        throw std::runtime_error("cannot convert UTF-8 asset path: " + utf8);
    return result;
}

fs::path FindCategory(const fs::path& root, std::string_view category)
{
    fs::path result;
    for (const auto& entry : fs::directory_iterator(root))
    {
        if (!entry.is_directory() || Lower(entry.path().filename().string()) != category)
            continue;
        if (!result.empty())
            throw std::runtime_error("case-colliding asset directories");
        result = entry.path();
    }
    if (result.empty())
        throw std::runtime_error("missing asset directory: " + std::string(category));
    return result;
}

bool Finite(const float* value, int count)
{
    return std::all_of(value, value + count, [](float x) { return std::isfinite(x); });
}

bool FaceValid(const Triangle_t& face, const Mesh_t& mesh)
{
    // The legacy loader also supports quads. Accept them here so this probe
    // can run on the pristine source tree; the remaster validator requires
    // triangles on transformed assets and checks degeneracy in world space.
    if (face.Polygon != 3 && face.Polygon != 4)
        return false;
    for (int i = 0; i < face.Polygon; ++i)
    {
        if (face.VertexIndex[i] < 0 || face.VertexIndex[i] >= mesh.NumVertices ||
            face.NormalIndex[i] < 0 || face.NormalIndex[i] >= mesh.NumNormals ||
            face.TexCoordIndex[i] < 0 || face.TexCoordIndex[i] >= mesh.NumTexCoords)
            return false;
    }
    return true;
}

bool MeshValid(const Mesh_t& mesh, int meshCount)
{
    if (mesh.Texture < 0 || mesh.Texture >= meshCount)
        return false;
    for (int i = 0; i < mesh.NumVertices; ++i)
    {
        if (mesh.Vertices[i].Node < 0 || mesh.Vertices[i].Node >= MAX_BONES ||
            !Finite(mesh.Vertices[i].Position, 3))
            return false;
    }
    for (int i = 0; i < mesh.NumNormals; ++i)
    {
        const auto& normal = mesh.Normals[i];
        if (normal.Node < 0 || normal.Node >= MAX_BONES || normal.BindVertex < 0 ||
            normal.BindVertex >= mesh.NumVertices || !Finite(normal.Normal, 3))
            return false;
    }
    for (int i = 0; i < mesh.NumTexCoords; ++i)
    {
        if (!std::isfinite(mesh.TexCoords[i].TexCoordU) || !std::isfinite(mesh.TexCoords[i].TexCoordV))
            return false;
    }
    for (int i = 0; i < mesh.NumTriangles; ++i)
    {
        if (!FaceValid(mesh.Triangles[i], mesh))
            return false;
    }
    return true;
}

bool ProbeModel(const fs::path& path, bool details)
{
    BMD model;
    const std::wstring dir = WidePath(path.parent_path()) + L"/";
    if (!model.Open2(dir.c_str(), WidePath(path.filename()).c_str(), true))
        return false;
    for (int mesh = 0; mesh < model.NumMeshs; ++mesh)
    {
        if (!MeshValid(model.Meshs[mesh], model.NumMeshs))
            return false;
    }
    if (details)
    {
        int triangles = 0;
        for (int mesh = 0; mesh < model.NumMeshs; ++mesh)
            triangles += model.Meshs[mesh].NumTriangles;
        ProbeOutput() << "meshes=" << model.NumMeshs << " triangles=" << triangles << ' ';
    }
    return true;
}

bool ProbeTexture(fs::path path, const std::string& extension, bool details)
{
    const bool rgb = (extension == ".ozj");
    path.replace_extension(rgb ? ".jpg" : ".tga");
    if (!Bitmaps.LoadImage(kProbeBitmapIndex, WidePath(path), GL_LINEAR, GL_CLAMP_TO_EDGE))
        return false;

    const BITMAP_t* texture = Bitmaps.FindTexture(kProbeBitmapIndex);
    const auto gpuWidth = texture ? texture->GpuPixelWidth() : 0;
    const auto gpuHeight = texture ? texture->GpuPixelHeight() : 0;
    bool valid = texture && texture->TextureNumber != 0 && texture->Components == (rgb ? 3 : 4) &&
                 texture->Width > 0.0f && texture->Height > 0.0f &&
                 gpuWidth >= texture->Width && gpuHeight >= texture->Height &&
                 static_cast<std::uint64_t>(gpuWidth) * gpuHeight * 4 == texture->BufferStorage.size() &&
                 Bitmaps.GetUsedTextureMemory() == texture->BufferStorage.size();
    if (valid)
    {
        GLint realWidth = 0, realHeight = 0;
        RHI::BindTexture(RHI::TextureHandle{texture->TextureNumber}, 0);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &realWidth);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &realHeight);
        valid = (realWidth == gpuWidth && realHeight == gpuHeight);
        if (valid && details)
        {
            GLint filter = 0, mipWidth = 0;
            glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &filter);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 1, GL_TEXTURE_WIDTH, &mipWidth);
            ProbeOutput() << "width=" << realWidth << " height=" << realHeight
                          << " mip=" << mipWidth << " trilinear=" << (filter == GL_LINEAR_MIPMAP_LINEAR)
                          << " logical=" << texture->Width << 'x' << texture->Height << ' ';
        }
    }
    Bitmaps.UnloadImage(kProbeBitmapIndex, true);
    return valid && Bitmaps.GetUsedTextureMemory() == 0 && Bitmaps.GetNumberOfTexture() == 0;
}

bool ProbeFile(const fs::path& asset, const std::string& extension, bool details = false)
{
    const bool loaded = (extension == ".bmd") ? ProbeModel(asset, details) : ProbeTexture(asset, extension, details);
    const GLenum error = glGetError();
    if (error != GL_NO_ERROR)
        std::cerr << "OpenGL error " << error << " while loading " << asset << '\n';
    return loaded && error == GL_NO_ERROR;
}

bool ProbeCategory(const fs::path& category)
{
    std::vector<fs::path> assets;
    for (const auto& entry : fs::recursive_directory_iterator(category))
    {
        if (!entry.is_regular_file())
            continue;
        const std::string ext = Lower(entry.path().extension().string());
        if (ext == ".bmd" || ext == ".ozj" || ext == ".ozt")
            assets.push_back(entry.path());
    }
    std::sort(assets.begin(), assets.end());

    unsigned models = 0;
    unsigned textures = 0;
    unsigned failures = 0;
    for (const auto& asset : assets)
    {
        const auto ext = Lower(asset.extension().string());
        (ext == ".bmd" ? models : textures)++;
        if (!ProbeFile(asset, ext))
        {
            std::cerr << "FAIL " << asset << '\n';
            ++failures;
        }
    }
    ProbeOutput() << category.filename() << ": " << models << " models, " << textures << " textures, "
              << failures << " failures\n";
    return models > 0 && textures > 0 && failures == 0;
}
bool ProbePrewarm(const fs::path& root, std::uint64_t expected)
{
    if (!g_HDRemaster || !g_HDRemasterPrewarm || expected == 0)
        return false;

    using namespace std::chrono_literals;
    mu::hd::StartBackgroundWarmup(root, Render::HD::DeviceOptions());
    const auto deadline = std::chrono::steady_clock::now() + 12s;
    while (mu::hd::GetCacheStats().writes < expected && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(15ms);
    mu::hd::StopBackgroundWarmup();
    return mu::hd::GetCacheStats().writes == expected;
}

}

int main(int argc, char** argv)
{
    int arg = 1;
    const bool stock = arg < argc && std::string_view(argv[arg]) == "--stock";
    if (stock)
        ++arg;

    std::string_view cacheAssertion;
    if (arg + 1 < argc && std::string_view(argv[arg]) == "--assert-cache")
    {
        cacheAssertion = argv[arg + 1];
        arg += 2;
        if (cacheAssertion != "cold" && cacheAssertion != "warm" && cacheAssertion != "off")
            return 2;
    }
    if (arg >= argc)
    {
        std::cerr << "Usage: mu_hd_asset_probe [--stock] [--assert-cache cold|warm|off] "
                     "<Data> | --files <asset> [asset...] | --prewarm-test <Data> <count>\n";
        return 2;
    }

    try
    {
        InitRenderConfig();
        if (stock)
            g_HDRemaster = false;

        HeadlessContext device;
        if (!device.Start())
        {
            std::cerr << "Could not start SDL/OpenGL: " << SDL_GetError() << '\n';
            return 2;
        }

        bool ok = true;
        if (std::string_view(argv[arg]) == "--prewarm-test")
        {
            if (arg + 2 != argc - 1)
                return 2;
            ok = ProbePrewarm(fs::absolute(argv[arg + 1]), std::stoull(argv[arg + 2]));
        }
        else if (std::string_view(argv[arg]) == "--files")
        {
            if (++arg >= argc)
                return 2;
            for (; arg < argc; ++arg)
            {
                const fs::path asset = fs::absolute(fs::path(argv[arg]));
                const auto ext = Lower(asset.extension().string());
                const bool supported = ext == ".bmd" || ext == ".ozj" || ext == ".ozt";
                const bool passed = supported && ProbeFile(asset, ext, true);
                ProbeOutput() << (passed ? "PASS " : "FAIL ") << asset << '\n';
                ok = passed && ok;
            }
        }
        else
        {
            for (const char* category : kCategories)
                ok = ProbeCategory(FindCategory(fs::absolute(fs::path(argv[arg])), Lower(category))) && ok;
        }

        const auto stats = mu::hd::GetCacheStats();
        ProbeOutput() << "cache hits=" << stats.hits << " builds=" << stats.builds << " writes=" << stats.writes
                  << " fallbacks=" << stats.fallbacks << " hd=" << g_HDRemaster << '\n';
        if (cacheAssertion == "cold")
            ok = (stats.builds > 0 && stats.writes > 0 && stats.hits == 0) && ok;
        else if (cacheAssertion == "warm")
            ok = (stats.hits > 0 && stats.builds == 0 && stats.writes == 0) && ok;
        else if (cacheAssertion == "off")
            ok = (stats.hits == 0 && stats.builds == 0 && stats.writes == 0 && stats.fallbacks == 0) && ok;

        return ok ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
