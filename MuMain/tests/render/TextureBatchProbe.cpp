// 生产位图加载和真实离屏 GL：在计时之外核对 GPU 像素、驻留字节、索引顺序、逻辑尺寸与清理。
// 定义 MU_BITMAP_SCALAR_REFERENCE 可用同一驱动链接未修改的基线，比较原始串行入口。
#include "stdafx.h"
#include "Render/Core/RenderConfig.h"
#include "Render/RHI/RHI.h"
#include "Render/Sprites/GlobalBitmap.h"
#include <SDL3/SDL.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
struct Context
{
    SDL_Window* window{};
    SDL_GLContext gl{};
    bool initialized{};
    bool Start()
    {
        if (!SDL_Init(SDL_INIT_VIDEO))
            return false;
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        window = SDL_CreateWindow("ordered texture probe", 32, 32, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        if (!window || !(gl = SDL_GL_CreateContext(window)) || !SDL_GL_MakeCurrent(window, gl))
            return false;
        g_CoreProfile = true;
        g_HDRemaster = false; // input files are already full-size HD; the separate HdAssetProbe exercises HDCache.
        initialized = RHI::Init(nullptr, 32, 32);
        return initialized;
    }
    ~Context()
    {
        Bitmaps.UnloadAllImages();
        if (initialized) RHI::Shutdown();
        if (gl) SDL_GL_DestroyContext(gl);
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
    }
};

#ifdef MU_BITMAP_SCALAR_REFERENCE
struct Request { GLuint index; std::wstring filename; GLuint filter; GLuint wrap; };
#else
using Request = BitmapLoadRequest;
#endif

std::vector<Request> BuildRequests(const std::filesystem::path& root, unsigned count)
{
    std::vector<Request> requests;
    for (unsigned i = 0; i < count; ++i)
    {
        const auto suffix = (i % 4 == 3) ? ".tga" : ".jpg";
        const auto path = root / ("tile" + std::to_string(i) + suffix);
        requests.push_back({BITMAP_NONAMED_TEXTURES_BEGIN + i + 1, path.wstring(), GL_LINEAR, GL_CLAMP_TO_EDGE});
    }
    for (const auto index : {BITMAP_FONT, BITMAP_GUILD})
        requests.push_back({static_cast<GLuint>(index), (root / "mutable.tga").wstring(), GL_NEAREST, GL_CLAMP_TO_EDGE});
    return requests;
}

std::size_t Load(const std::vector<Request>& requests, unsigned workers)
{
#ifdef MU_BITMAP_SCALAR_REFERENCE
    (void)workers;
    for (std::size_t i = 0; i < requests.size(); ++i)
    {
        const auto& r = requests[i];
        if (!Bitmaps.LoadImage(r.index, r.filename, r.filter, r.wrap))
            return i;
    }
    return requests.size();
#else
    return Bitmaps.LoadImages(requests, workers);
#endif
}

struct Results
{
    std::uint64_t staticResident{}, mutableResident{};
    std::uint64_t checksum = 14695981039346656037ull;
    std::vector<GLuint> uploadOrder;
};

void Check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

Results Inspect(const std::vector<Request>& requests, unsigned size)
{
    Results out;
    std::vector<std::uint8_t> pixels;
    for (const auto& r : requests)
    {
        const bool mutableSlot = r.index == BITMAP_FONT || r.index == BITMAP_GUILD;
        const auto* b = Bitmaps.FindTexture(r.index);
        const auto expected = mutableSlot ? 32u : size;
        Check(b && b->Ref == 1 && b->TextureNumber && b->Width == expected && b->Height == expected, "logical size");
        Check(b->GpuPixelWidth() == static_cast<int>(expected) && b->GpuPixelHeight() == static_cast<int>(expected),
              "physical size");
        Check(b->Components == (r.filename.ends_with(L".tga") ? 4 : 3), "blend semantics");
        if (mutableSlot)
        {
            Check(b->Buffer && b->BufferStorage.size() == expected * expected * 4, "missing mutable pixels");
            const auto old = b->Buffer[0];
            b->Buffer[0] ^= 0xff;
            Check(b->Buffer[0] != old, "non-writable retained pixels");
            b->Buffer[0] = old;
            out.mutableResident += b->BufferStorage.size();
        }
        else
        {
#ifndef MU_BITMAP_SCALAR_REFERENCE
            Check(!b->Buffer && b->BufferStorage.capacity() == 0, "static RGBA allocation not released");
#endif
            out.staticResident += b->BufferStorage.size();
        }
        out.uploadOrder.push_back(b->TextureNumber);
        RHI::BindTexture({b->TextureNumber}, 0);
        pixels.resize(expected * expected * 4);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        Check(glGetError() == GL_NO_ERROR, "readback");
        for (const auto byte : pixels)
            out.checksum = (out.checksum ^ byte) * 1099511628211ull;
    }
    Check(Bitmaps.GetUsedTextureMemory() == out.staticResident + out.mutableResident, "residency accounting");
    return out;
}

void CheckOtherMutableSlots(const std::filesystem::path& root)
{
    std::vector<Request> requests;
    for (const GLuint index : {static_cast<GLuint>(BITMAP_FONT + 1), static_cast<GLuint>(BITMAP_INTERFACE_MAP)})
        requests.push_back({index, (root / "mutable.tga").wstring(), GL_NEAREST, GL_CLAMP_TO_EDGE});
    Check(Load(requests, 4) == requests.size(), "optional mutable slots");
    for (const auto& request : requests)
    {
        auto* b = Bitmaps.FindTexture(request.index);
        Check(b && b->Buffer && b->BufferStorage.size() == 32 * 32 * 4, "digit-strip or castle-mark backup dropped");
        const auto old = b->Buffer[0];
        b->Buffer[0] ^= 0xff;
        Check(b->BufferStorage.front() != old, "unwritable digit-strip or castle-mark backup");
        b->Buffer[0] = old;
    }
    Bitmaps.UnloadAllImages();
}

void CheckFailedPrefix(const std::filesystem::path& root)
{
    auto requests = BuildRequests(root, 4);
    requests[1].filename = (root / "does-not-exist.jpg").wstring();
    Check(Load(requests, 4) == 1, "wrong failed index");
    Check(Bitmaps.GetNumberOfTexture() == 1 && Bitmaps.FindTexture(requests[0].index), "unordered commit");
    requests[1] = requests[0];
    requests.resize(2);
    Check(Load(requests, 4) == 2 && Bitmaps.FindTexture(requests[0].index)->Ref == 3, "duplicate reference");
    Bitmaps.UnloadAllImages();
}
}

int main(int argc, char** argv)
{
    if (argc != 6) return 2;
    Context context;
    if (!context.Start()) return 2;
    std::ofstream out(argv[5]);
    try
    {
        const auto count = static_cast<unsigned>(std::stoul(argv[2]));
        const auto size = static_cast<unsigned>(std::stoul(argv[3]));
        const auto workers = static_cast<unsigned>(std::stoul(argv[4]));
        const std::filesystem::path root(argv[1]);
        const auto requests = BuildRequests(root, count);
        const auto start = std::chrono::steady_clock::now();
        Check(Load(requests, workers) == requests.size(), "load");
        glFinish(); // measure completed GPU work, not only queued uploads
        const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start);
        auto measured = Inspect(requests, size);
        Bitmaps.UnloadAllImages();
        Check(Bitmaps.GetUsedTextureMemory() == 0 && Bitmaps.GetNumberOfTexture() == 0, "unload");
        CheckFailedPrefix(root);
        CheckOtherMutableSlots(root);
        out << elapsed.count() << ' ' << measured.staticResident << ' ' << measured.mutableResident
            << ' ' << measured.checksum << '\n';
        for (const auto id : measured.uploadOrder) out << id << ' ';
        out << '\n';
        return out.good() ? 0 : 2;
    }
    catch (const std::exception& e)
    {
        out << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
