// Purpose: replace only file bytes, GPU uploads, error UI and terrain I/O in headless contracts.
// Entry points: the production bitmap loader and Crywolf transition.
// Invariant: bitmap decode, cache lookup, reference acquisition and release are production code.
#include "stdafx.h"
#include "WorldLifecycleTestBackend.h"

#include "Render/HD/HDClientAsset.h"
#include "Render/RHI/RHI.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Sprites/SpriteTextureBinding.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Events/NewUICryWolf.h"
#include "Core/Text/GamePixelFont.h"
#include "turbojpeg.h"
#include <cstdlib>
#include <unordered_set>

namespace World::Maps::TestBackend
{
std::vector<std::wstring> bitmapLoads;
std::vector<std::wstring> terrainLoads;
bool failFirstLeaf = false;

namespace
{
GLuint nextTexture = 1;
std::unordered_set<GLuint> liveTextures;

std::vector<std::uint8_t> TinyJpeg()
{
    const unsigned char pixels[]{20, 40, 60};
    auto encoder = tjInitCompress();
    unsigned char* jpeg = nullptr;
    unsigned long size = 0;
    if (!encoder || tjCompress2(encoder, pixels, 1, 0, 1, TJPF_RGB, &jpeg, &size, TJSAMP_444, 90, 0))
        std::abort();
    std::vector<std::uint8_t> container(24, 0);
    container.insert(container.end(), jpeg, jpeg + size);
    tjFree(jpeg);
    tjDestroy(encoder);
    return container;
}

std::vector<std::uint8_t> TinyTga()
{
    std::vector<std::uint8_t> container(26, 0);
    container[16] = container[18] = 1;
    container[20] = 32;
    container[22] = 20;
    container[23] = 40;
    container[24] = 60;
    container[25] = 255;
    return container;
}
}

void Reset()
{
    bitmapLoads.clear();
    terrainLoads.clear();
    failFirstLeaf = false;
}
}

CGlobalBitmap Bitmaps;
bool g_CoreProfile = true;
CErrorReport g_ErrorReport;
CErrorReport::CErrorReport() : m_hFile(nullptr), m_iKey(0) {}
CErrorReport::~CErrorReport() = default;
void CErrorReport::Write(const wchar_t*) { std::abort(); }
void CErrorReport::WriteFormatted(const wchar_t*, ...) { std::abort(); }

namespace RHI
{
const Caps& GetCaps()
{
    static const Caps caps = [] { Caps result; result.maxTextureSize = 4096; return result; }();
    return caps;
}

TextureHandle CreateTexture(const TextureDesc& desc, const void* pixels)
{
    if (desc.width != 1 || desc.height != 1 || !pixels)
        std::abort();
    const auto id = World::Maps::TestBackend::nextTexture++;
    World::Maps::TestBackend::liveTextures.insert(id);
    return TextureHandle{id};
}

void DestroyTexture(TextureHandle handle)
{
    if (World::Maps::TestBackend::liveTextures.erase(handle.id) != 1)
        std::abort();
}
}

namespace Render::HD
{
std::filesystem::path SourcePath(const std::wstring& path) { return std::filesystem::path(path); }

std::vector<std::uint8_t> ReadOriginal(const std::filesystem::path& path)
{
    if (World::Maps::TestBackend::failFirstLeaf && path.wstring().find(L"leaf01.") != std::wstring::npos)
        return {};
    return path.extension() == L".OZT" ? World::Maps::TestBackend::TinyTga()
                                       : World::Maps::TestBackend::TinyJpeg();
}

std::optional<std::vector<std::uint8_t>> TryRemaster(mu::hd::AssetKind, const std::filesystem::path&,
                                                    std::span<const std::uint8_t>)
{
    return std::nullopt;
}
}

#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
bool LoadBitmap(const wchar_t* path, GLuint slot, GLuint filter, GLuint wrap, bool checked, bool /*fullPath*/)
#else
bool LoadBitmap(const wchar_t* path, GLuint slot, GLuint filter, GLuint wrap, bool checked)
#endif
{
    World::Maps::TestBackend::bitmapLoads.emplace_back(path);
    const bool loaded = Bitmaps.LoadImage(slot, std::wstring(L"Data\\") + path, filter, wrap);
    if (!loaded && checked)
        std::abort();
    return loaded;
}

void DeleteBitmap(GLuint slot, bool force)
{
    if (force)
        std::abort();
    Bitmaps.UnloadImage(slot, false);
}

void OpenTerrainLight(wchar_t* path) { World::Maps::TestBackend::terrainLoads.emplace_back(path); }
int OpenTerrainAttribute(wchar_t* path)
{
    World::Maps::TestBackend::terrainLoads.emplace_back(path);
    return 0;
}

SEASON3B::CNewUISystem* SEASON3B::CNewUISystem::GetInstance() { std::abort(); }
void SEASON3B::CNewUISystem::Show(DWORD) { std::abort(); }
SEASON3B::CNewUICryWolf* SEASON3B::CNewUISystem::GetUI_NewCryWolfInterface() const { std::abort(); }
void SEASON3B::CNewUICryWolf::InitTime() { std::abort(); }

// These texture slots never request a font; stop if the test accidentally enters that backend.
namespace mu::pixel
{
const Atlas& GameAtlas() { std::abort(); }
void ApplyDigitStrip(const Atlas&, std::span<std::uint8_t>, int, int) { std::abort(); }
}

// This weather-lifecycle test never constructs CSprite instances, so detaching sprites is a no-op.
namespace Render::Sprites
{
void DetachSpriteTexture(const CGlobalBitmap&, const BITMAP_t&) noexcept {}
void DetachAllSpriteTextures(const CGlobalBitmap&) noexcept {}
}

// This weather-lifecycle test does not link TerrainWind.cpp; grass padding cache invalidation is a no-op.
namespace Render::Terrain
{
void InvalidateGrassPaddingCache() {}
}
