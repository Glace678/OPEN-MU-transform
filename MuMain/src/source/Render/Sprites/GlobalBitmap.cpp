// 职责：解码、登记与回收旧式位图和 HD 替代纹理。
// 入口：LoadImage/LoadImages 按序提交，PrepareBitmap 在 CPU 端解码，RegisterTexture 负责上传。
// 上游：素材路径解析与 HD 层提供编码字节。
// 下游：TurboJPEG 解码，RHI 上传 RGBA8。
// 不变量：JPEG 上传四通道但仍标记 Components=3，保留加色混合分支。

#include "stdafx.h"
#include "Core/Platform/BundledFonts.h"
#include "turbojpeg.h"
#include "Render/Sprites/OrderedTextureDecode.h"
#include "Render/Sprites/TextureBatchCost.h"
#include <set>
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Sprites/SpriteTextureBinding.h"
#include "Render/RHI/RHI.h"
#include "Render/HD/HDClientAsset.h"
#include "Render/Sprites/TextureHDRemaster.h"
#include "Core/Platform/PathResolve.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <codecvt>
#include <cstring>
#include <fstream>
#include <iterator>
#include <locale>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

CBitmapCache::CBitmapCache() = default;
CBitmapCache::~CBitmapCache()
{
    Release();
}

namespace
{
constexpr std::uint32_t RangeFor(std::uint32_t begin, std::uint32_t end)
{
    return (end > begin) ? (end - begin) : 0;
}

class TurboJpegHandle
{
public:
    TurboJpegHandle() : handle(tjInitDecompress()) {}
    ~TurboJpegHandle()
    {
        if (handle != nullptr)
        {
            tjDestroy(handle);
        }
    }

    tjhandle get() const { return handle; }
    bool     valid() const { return handle != nullptr; }

private:
    tjhandle handle;
};

int PaddedTextureDimension(int value, int softwareLimit)
{
    const int limit = std::min(softwareLimit, RHI::GetCaps().maxTextureSize);
    if (value <= 0 || value > limit)
        return 0;

    int padded = 1;
    while (padded < value)
        padded *= 2;

    // Do not crop an NPOT image if its padded size exceeds the device limit.
    return (padded <= limit) ? padded : 0;
}

struct TextureDimensions
{
    int width = 0, height = 0;
};

TextureDimensions JpegDimensions(tjhandle decoder, std::span<const std::uint8_t> bytes)
{
    if (bytes.size() <= 24)
        return {};
    int width = 0, height = 0, subsamp = TJSAMP_444, colorspace = TJCS_RGB;
    if (tjDecompressHeader3(decoder, bytes.data() + 24, static_cast<unsigned long>(bytes.size() - 24),
                           &width, &height, &subsamp, &colorspace) != 0)
        return {};
    return {width, height};
}

TextureDimensions TgaDimensions(std::span<const std::uint8_t> bytes)
{
    if (bytes.size() < 22 || bytes[20] != 32)
        return {};
    const int width = bytes[16] | (static_cast<int>(bytes[17]) << 8);
    const int height = bytes[18] | (static_cast<int>(bytes[19]) << 8);
    if (width <= 0 || height <= 0 || static_cast<std::uint64_t>(width) * height * 4u > bytes.size() - 22)
        return {};
    return {width, height};
}

TextureDimensions PaddedDimensions(TextureDimensions size)
{
    return {PaddedTextureDimension(size.width, Render::HD::kMaxTextureDimension),
            PaddedTextureDimension(size.height, Render::HD::kMaxTextureDimension)};
}

constexpr bool PreservesTextureLayout(TextureDimensions original, TextureDimensions physical,
                                      TextureDimensions logical, TextureDimensions padded, bool requiresFullPeriod)
{
    if (!logical.width || !logical.height || !padded.width || !padded.height)
        return false;
    const int scale = physical.width / original.width;
    // v1 painter overlays may only improve a texture without resizing it.
    // V2 imposes upscaling at its record gate, independently of layout.
    if (scale < 1 || !std::has_single_bit(static_cast<unsigned>(scale)) ||
        physical.width != original.width * scale || physical.height != original.height * scale ||
        padded.width != logical.width * scale || padded.height != logical.height * scale)
        return false;

    // A toroidally baked world tile can repeat only if its real content spans
    // the period sampled by GL. Standard BMD and UI atlases often also pass
    // GL_REPEAT despite using a subrectangle, so retain proportional legacy
    // padding for those non-tile domains.
    return !requiresFullPeriod || (original.width == logical.width && original.height == logical.height);
}

// The 13×9 sprite occupies exactly the same fraction of its legacy 16×16
// atlas when rebuilt as 52×36 inside a 64×64 backing. Terrain cannot tile
// this texture over a full period, and a one-pixel aspect drift is invalid.
static_assert(PreservesTextureLayout({13, 9}, {52, 36}, {16, 16}, {64, 64}, false));
static_assert(!PreservesTextureLayout({13, 9}, {52, 36}, {16, 16}, {64, 64}, true));
static_assert(!PreservesTextureLayout({13, 9}, {52, 37}, {16, 16}, {64, 64}, false));
static_assert(PreservesTextureLayout({16, 8}, {64, 32}, {16, 8}, {64, 32}, true));

bool IsMutableBitmap(GLuint index)
{
    // These clients write Buffer as tightly packed logical RGBA rows and
    // directly update the corresponding region. Font+1 is a code-drawn strip.
    return index == BITMAP_FONT || index == BITMAP_FONT + 1 || index == BITMAP_GUILD ||
           index == BITMAP_INTERFACE_MAP;
}

enum class HDTextureClass { Sprite, Model, World };

HDTextureClass HDClass(const std::wstring& filename)
{
    std::wstring path = filename;
    std::replace(path.begin(), path.end(), L'\\', L'/');
    for (auto& c : path)
        if (c >= L'A' && c <= L'Z')
            c += L'a' - L'A';
    const auto data = path.rfind(L"/data/");
    std::wstring_view relative(path);
    if (data != std::wstring::npos)
        relative.remove_prefix(data + std::wstring_view(L"/data/").size());
    else if (path.starts_with(L"data/"))
        relative.remove_prefix(std::wstring_view(L"data/").size());
    const auto separator = relative.find(L'/');
    if (separator == std::wstring_view::npos)
        return HDTextureClass::Sprite;
    const auto domain = relative.substr(0, separator);
    if (domain.starts_with(L"world") || domain.starts_with(L"object"))
        return HDTextureClass::World;
    if (domain == L"player" || domain == L"npc" || domain == L"item" || domain == L"monster")
        return HDTextureClass::Model;
    return HDTextureClass::Sprite;
}

std::string NarrowPath(const std::wstring& wide)
{
    std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> conv;
#ifdef _WIN32
    return conv.to_bytes(wide);
#else
    // Asset paths are Windows-spelled (backslashes, mixed case); resolve
    // them against the case-sensitive filesystem.
    return MuResolvePath(conv.to_bytes(wide).c_str());
#endif
}
}

bool CBitmapCache::Create()
{
    Release();

    auto configureCache = [](QUICK_CACHE& cache, std::uint32_t minIndex, std::uint32_t maxIndex) {
        cache.dwBitmapIndexMin = minIndex;
        cache.dwBitmapIndexMax = maxIndex;
        cache.bitmaps.assign(RangeFor(minIndex, maxIndex), nullptr);
    };

    configureCache(m_QuickCache[QUICK_CACHE_MAPTILE], BITMAP_MAPTILE_BEGIN, BITMAP_MAPTILE_END);
    configureCache(m_QuickCache[QUICK_CACHE_MAPGRASS], BITMAP_MAPGRASS_BEGIN, BITMAP_MAPGRASS_END);
    configureCache(m_QuickCache[QUICK_CACHE_WATER], BITMAP_WATER_BEGIN, BITMAP_WATER_END);
    configureCache(m_QuickCache[QUICK_CACHE_CURSOR], BITMAP_CURSOR_BEGIN, BITMAP_CURSOR_END);
    configureCache(m_QuickCache[QUICK_CACHE_FONT], BITMAP_FONT_BEGIN, BITMAP_FONT_END);
    configureCache(m_QuickCache[QUICK_CACHE_MAINFRAME], BITMAP_INTERFACE_NEW_MAINFRAME_BEGIN,
                   BITMAP_INTERFACE_NEW_MAINFRAME_END);
    configureCache(m_QuickCache[QUICK_CACHE_SKILLICON], BITMAP_INTERFACE_NEW_SKILLICON_BEGIN,
                   BITMAP_INTERFACE_NEW_SKILLICON_END);
    configureCache(m_QuickCache[QUICK_CACHE_PLAYER], BITMAP_PLAYER_TEXTURE_BEGIN, BITMAP_PLAYER_TEXTURE_END);

    m_pNullBitmap  = new BITMAP_t;
    *m_pNullBitmap = {};

    m_ManageTimer.SetTimer(1500);

    return true;
}
void CBitmapCache::Release()
{
    SafeDelete(m_pNullBitmap);

    RemoveAll();
    for (auto& cache : m_QuickCache)
    {
        cache.bitmaps.clear();
    }
}

void CBitmapCache::Add(GLuint uiBitmapIndex, BITMAP_t* pBitmap)
{
    for (auto& cache : m_QuickCache)
    {
        if (uiBitmapIndex >= cache.dwBitmapIndexMin && uiBitmapIndex < cache.dwBitmapIndexMax)
        {
            const auto index     = static_cast<std::size_t>(uiBitmapIndex - cache.dwBitmapIndexMin);
            cache.bitmaps[index] = pBitmap ? pBitmap : m_pNullBitmap;
            return;
        }
    }

    if (pBitmap)
    {
        if (BITMAP_PLAYER_TEXTURE_BEGIN <= uiBitmapIndex && BITMAP_PLAYER_TEXTURE_END >= uiBitmapIndex)
            m_mapCachePlayer.insert(type_cache_map::value_type(uiBitmapIndex, pBitmap));
        else if (BITMAP_INTERFACE_TEXTURE_BEGIN <= uiBitmapIndex && BITMAP_INTERFACE_TEXTURE_END >= uiBitmapIndex)
            m_mapCacheInterface.insert(type_cache_map::value_type(uiBitmapIndex, pBitmap));
        else if (BITMAP_EFFECT_TEXTURE_BEGIN <= uiBitmapIndex && BITMAP_EFFECT_TEXTURE_END >= uiBitmapIndex)
            m_mapCacheEffect.insert(type_cache_map::value_type(uiBitmapIndex, pBitmap));
        else
            m_mapCacheMain.insert(type_cache_map::value_type(uiBitmapIndex, pBitmap));
    }
}
void CBitmapCache::Remove(GLuint uiBitmapIndex)
{
    for (int i = 0; i < NUMBER_OF_QUICK_CACHE; i++)
    {
        if (uiBitmapIndex >= m_QuickCache[i].dwBitmapIndexMin && uiBitmapIndex < m_QuickCache[i].dwBitmapIndexMax)
        {
            const auto dwVI               = static_cast<std::size_t>(uiBitmapIndex - m_QuickCache[i].dwBitmapIndexMin);
            m_QuickCache[i].bitmaps[dwVI] = nullptr;
            return;
        }
    }

    if (BITMAP_PLAYER_TEXTURE_BEGIN <= uiBitmapIndex && BITMAP_PLAYER_TEXTURE_END >= uiBitmapIndex)
    {
        auto mi = m_mapCachePlayer.find(uiBitmapIndex);
        if (mi != m_mapCachePlayer.end())
            m_mapCachePlayer.erase(mi);
    }
    else if (BITMAP_INTERFACE_TEXTURE_BEGIN <= uiBitmapIndex && BITMAP_INTERFACE_TEXTURE_END >= uiBitmapIndex)
    {
        auto mi = m_mapCacheInterface.find(uiBitmapIndex);
        if (mi != m_mapCacheInterface.end())
            m_mapCacheInterface.erase(mi);
    }
    else if (BITMAP_EFFECT_TEXTURE_BEGIN <= uiBitmapIndex && BITMAP_EFFECT_TEXTURE_END >= uiBitmapIndex)
    {
        auto mi = m_mapCacheEffect.find(uiBitmapIndex);
        if (mi != m_mapCacheEffect.end())
            m_mapCacheEffect.erase(mi);
    }
    else
    {
        auto mi = m_mapCacheMain.find(uiBitmapIndex);
        if (mi != m_mapCacheMain.end())
            m_mapCacheMain.erase(mi);
    }
}
void CBitmapCache::RemoveAll()
{
    for (int i = 0; i < NUMBER_OF_QUICK_CACHE; i++)
    {
        std::fill(m_QuickCache[i].bitmaps.begin(), m_QuickCache[i].bitmaps.end(), nullptr);
    }
    m_mapCacheMain.clear();
    m_mapCachePlayer.clear();
    m_mapCacheInterface.clear();
    m_mapCacheEffect.clear();
}

size_t CBitmapCache::GetCacheSize()
{
    return m_mapCacheMain.size() + m_mapCachePlayer.size() + m_mapCacheInterface.size() + m_mapCacheEffect.size();
}

void CBitmapCache::Update()
{
    m_ManageTimer.UpdateTime();

    if (m_ManageTimer.IsTime())
    {
        auto mi = m_mapCacheMain.begin();
        for (; mi != m_mapCacheMain.end();)
        {
            BITMAP_t* pBitmap = (*mi).second;
            if (pBitmap->dwCallCount > 0)
            {
                pBitmap->dwCallCount = 0;
                mi++;
            }
            else
            {
                mi = m_mapCacheMain.erase(mi);
            }
        }

        mi = m_mapCachePlayer.begin();
        for (; mi != m_mapCachePlayer.end();)
        {
            BITMAP_t* pBitmap = (*mi).second;

            if (pBitmap->dwCallCount > 0)
            {
                pBitmap->dwCallCount = 0;
                mi++;
            }
            else
            {
                mi = m_mapCachePlayer.erase(mi);
            }
        }

        mi = m_mapCacheInterface.begin();
        for (; mi != m_mapCacheInterface.end();)
        {
            BITMAP_t* pBitmap = (*mi).second;
            if (pBitmap->dwCallCount > 0)
            {
                pBitmap->dwCallCount = 0;
                mi++;
            }
            else
            {
                mi = m_mapCacheInterface.erase(mi);
            }
        }

        mi = m_mapCacheEffect.begin();
        for (; mi != m_mapCacheEffect.end();)
        {
            BITMAP_t* pBitmap = (*mi).second;
            if (pBitmap->dwCallCount > 0)
            {
                pBitmap->dwCallCount = 0;
                mi++;
            }
            else
            {
                mi = m_mapCacheEffect.erase(mi);
            }
        }

#ifdef DEBUG_BITMAP_CACHE
        g_ConsoleDebug->Write(MCD_NORMAL, L"M,P,I,E : (%d, %d, %d, %d)", m_mapCacheMain.size(), m_mapCachePlayer.size(),
                              m_mapCacheInterface.size(), m_mapCacheEffect.size());
#endif  // DEBUG_BITMAP_CACHE
    }
}

bool CBitmapCache::Find(GLuint uiBitmapIndex, BITMAP_t** ppBitmap)
{
    for (int i = 0; i < NUMBER_OF_QUICK_CACHE; i++)
    {
        if (uiBitmapIndex >= m_QuickCache[i].dwBitmapIndexMin && uiBitmapIndex < m_QuickCache[i].dwBitmapIndexMax)
        {
            const auto dwVI   = static_cast<std::size_t>(uiBitmapIndex - m_QuickCache[i].dwBitmapIndexMin);
            BITMAP_t*  cached = m_QuickCache[i].bitmaps[dwVI];
            if (cached != nullptr)
            {
                *ppBitmap = (cached == m_pNullBitmap) ? nullptr : cached;
                return true;
            }
            return false;
        }
    }

    if (BITMAP_PLAYER_TEXTURE_BEGIN <= uiBitmapIndex && BITMAP_PLAYER_TEXTURE_END >= uiBitmapIndex)
    {
        auto mi = m_mapCachePlayer.find(uiBitmapIndex);
        if (mi != m_mapCachePlayer.end())
        {
            *ppBitmap = (*mi).second;
            (*ppBitmap)->dwCallCount++;
            return true;
        }
    }
    else if (BITMAP_INTERFACE_TEXTURE_BEGIN <= uiBitmapIndex && BITMAP_INTERFACE_TEXTURE_END >= uiBitmapIndex)
    {
        auto mi = m_mapCacheInterface.find(uiBitmapIndex);
        if (mi != m_mapCacheInterface.end())
        {
            *ppBitmap = (*mi).second;
            (*ppBitmap)->dwCallCount++;
            return true;
        }
    }
    else if (BITMAP_EFFECT_TEXTURE_BEGIN <= uiBitmapIndex && BITMAP_EFFECT_TEXTURE_END >= uiBitmapIndex)
    {
        auto mi = m_mapCacheEffect.find(uiBitmapIndex);
        if (mi != m_mapCacheEffect.end())
        {
            *ppBitmap = (*mi).second;
            (*ppBitmap)->dwCallCount++;
            return true;
        }
    }
    else
    {
        auto mi = m_mapCacheMain.find(uiBitmapIndex);
        if (mi != m_mapCacheMain.end())
        {
            *ppBitmap = (*mi).second;
            (*ppBitmap)->dwCallCount++;
            return true;
        }
    }
    return false;
}

CGlobalBitmap::CGlobalBitmap()
{
    Init();
    m_BitmapCache.Create();

#ifdef DEBUG_BITMAP_CACHE
    m_DebugOutputTimer.SetTimer(5000);
#endif  // DEBUG_BITMAP_CACHE
}
CGlobalBitmap::~CGlobalBitmap()
{
    UnloadAllImages();
}
void CGlobalBitmap::Init()
{
    m_uiAlternate          = 0;
    m_uiTextureIndexStream = BITMAP_NONAMED_TEXTURES_BEGIN;
}

GLuint CGlobalBitmap::LoadImage(const std::wstring& filename, GLuint uiFilter, GLuint uiWrapMode)
{
    BITMAP_t* pBitmap = FindTexture(filename);
    if (pBitmap)
    {
        if (pBitmap->Ref > 0)
        {
            if (0 == _wcsicmp(pBitmap->FileName, filename.c_str()))
            {
                pBitmap->Ref++;

                return pBitmap->BitmapIndex;
            }
        }
    }
    else
    {
        GLuint uiNewTextureIndex = GenerateTextureIndex();
        if (true == LoadImage(uiNewTextureIndex, filename, uiFilter, uiWrapMode))
        {
            m_listNonamedIndex.push_back(uiNewTextureIndex);

            return uiNewTextureIndex;
        }
    }
    return BITMAP_UNKNOWN;
}
bool CGlobalBitmap::LoadImage(GLuint uiBitmapIndex, const std::wstring& filename, GLuint uiFilter, GLuint uiWrapMode)
{
    BitmapLoadRequest request{uiBitmapIndex, filename, uiFilter, uiWrapMode};
    if (PrepareSlot(request) == SlotState::Reused)
        return true;
    return UploadPrepared(request, PrepareBitmap(request, true));
}

CGlobalBitmap::SlotState CGlobalBitmap::PrepareSlot(const BitmapLoadRequest& request)
{
    const auto slot = m_mapBitmap.find(request.index);
    if (slot == m_mapBitmap.end() || slot->second->Ref == 0)
        return SlotState::NeedsPixels;

    auto& bitmap = *slot->second;
    if (_wcsicmp(bitmap.FileName, request.filename.c_str()) == 0)
    {
        ++bitmap.Ref;
        return SlotState::Reused;
    }

    g_ErrorReport.Write(L"File not found %ls (%d)->%ls\r\n", bitmap.FileName, request.index, request.filename.c_str());
    UnloadImage(request.index, true);
    return SlotState::NeedsPixels;
}

std::size_t CGlobalBitmap::LoadImages(std::span<const BitmapLoadRequest> requests, unsigned workers)
{
    // Shared indexes can replace each other or increment a reference. Do not speculate across them.
    std::set<GLuint> indexes;
    bool repeated = false;
    std::vector<bool> reuse(requests.size());
    std::size_t coldCount = 0;
    for (std::size_t i = 0; i < requests.size(); ++i)
    {
        const auto& request = requests[i];
        repeated |= !indexes.insert(request.index).second;
        const auto slot = m_mapBitmap.find(request.index);
        reuse[i] = slot != m_mapBitmap.end() && slot->second->Ref > 0 &&
                   _wcsicmp(slot->second->FileName, request.filename.c_str()) == 0;
        coldCount += !reuse[i];
    }
    const auto cold = [&](std::size_t i) { return !reuse[i]; };
    if (repeated || !Render::Sprites::WorthParallelDecode(requests, cold, coldCount, workers))
    {
        for (std::size_t i = 0; i < requests.size(); ++i)
        {
            const auto& r = requests[i];
            if (!LoadImage(r.index, r.filename, r.filter, r.wrap))
                return i;
        }
        return requests.size();
    }

    // Device caps and HD configuration stay unchanged until the owner joins all workers.
    auto decode = [&](std::size_t i) { return reuse[i] ? BitmapPtr{} : PrepareBitmap(requests[i], true); };
    auto upload = [&](std::size_t i, BitmapPtr pixels) {
        return PrepareSlot(requests[i]) == SlotState::Reused || UploadPrepared(requests[i], std::move(pixels));
    };
    return Render::Sprites::DecodeInOrder<BitmapPtr>(requests.size(), workers, decode, upload);
}
void CGlobalBitmap::UnloadImage(GLuint uiBitmapIndex, bool bForce)
{
    const auto slot = m_mapBitmap.find(uiBitmapIndex);
    if (slot == m_mapBitmap.end())
        return;

    auto& bitmap = *slot->second;
    if (!bForce && bitmap.Ref > 1)
    {
        --bitmap.Ref;
        return;
    }

    bitmap.Ref = 0;
    Render::Sprites::DetachSpriteTexture(*this, bitmap);
    // RHI also invalidates its cached bindings to the retired texture.
    RHI::DestroyTexture(RHI::TextureHandle{bitmap.TextureNumber});
    m_mapBitmap.erase(slot);
    if (uiBitmapIndex >= BITMAP_NONAMED_TEXTURES_BEGIN && uiBitmapIndex <= BITMAP_NONAMED_TEXTURES_END)
        m_listNonamedIndex.remove(uiBitmapIndex);
    m_BitmapCache.Remove(uiBitmapIndex);
}
void CGlobalBitmap::UnloadAllImages()
{
    Render::Sprites::DetachAllSpriteTextures(*this);
#ifdef _DEBUG
    if (!m_mapBitmap.empty())
        g_ErrorReport.Write(L"Unload Images\r\n");
#endif  // _DEBUG

    for (auto& pair : m_mapBitmap)
    {
        BITMAP_t* pBitmap = pair.second.get();
        if (pBitmap == nullptr)
        {
            continue;
        }

#ifdef _DEBUG
        if (pBitmap->Ref > 1)
        {
            g_ErrorReport.Write(L"Bitmap %ls(RefCount= %d)\r\n", pBitmap->FileName, pBitmap->Ref);
        }
#endif  // _DEBUG

        if (pBitmap->TextureNumber != 0)
        {
            RHI::DestroyTexture(RHI::TextureHandle{pBitmap->TextureNumber});
        }
    }

    m_mapBitmap.clear();
    m_listNonamedIndex.clear();
    m_BitmapCache.RemoveAll();

    Init();
}

BITMAP_t* CGlobalBitmap::GetTexture(GLuint uiBitmapIndex)
{
    BITMAP_t* pBitmap = nullptr;
    if (false == m_BitmapCache.Find(uiBitmapIndex, &pBitmap))
    {
        auto mi = m_mapBitmap.find(uiBitmapIndex);
        if (mi != m_mapBitmap.end())
            pBitmap = mi->second.get();
        m_BitmapCache.Add(uiBitmapIndex, pBitmap);
    }
    if (nullptr == pBitmap)
    {
        // BITMAP_t holds a std::vector (BufferStorage); memset over it would
        // destroy the vector's invariants. Value-initialize instead, which
        // zeroes every scalar member and leaves the vector empty.
        static BITMAP_t s_Error;
        s_Error = BITMAP_t{};
        wcscpy(s_Error.FileName, L"CGlobalBitmap::GetTexture Error!!!");
        pBitmap = &s_Error;
    }
    return pBitmap;
}
BITMAP_t* CGlobalBitmap::FindTexture(GLuint uiBitmapIndex)
{
    BITMAP_t* pBitmap = nullptr;
    if (false == m_BitmapCache.Find(uiBitmapIndex, &pBitmap))
    {
        auto mi = m_mapBitmap.find(uiBitmapIndex);
        if (mi != m_mapBitmap.end())
            pBitmap = mi->second.get();
        if (pBitmap != nullptr)
            m_BitmapCache.Add(uiBitmapIndex, pBitmap);
    }
    return pBitmap;
}

BITMAP_t* CGlobalBitmap::FindTexture(const std::wstring& filename)
{
    for (auto& pair : m_mapBitmap)
    {
        BITMAP_t* pBitmap = pair.second.get();
        if (0 == wcsicmp(filename.c_str(), pBitmap->FileName))
            return pBitmap;
    }
    return nullptr;
}

BITMAP_t* CGlobalBitmap::FindTextureByName(const std::wstring& name)
{
    for (auto& pair : m_mapBitmap)
    {
        BITMAP_t*    pBitmap = pair.second.get();
        std::wstring texname;
        SplitFileName(pBitmap->FileName, texname, true);
        if (0 == wcsicmp(texname.c_str(), name.c_str()))
            return pBitmap;
    }
    return nullptr;
}

std::uint64_t CGlobalBitmap::GetUsedTextureMemory() const
{
    // The font atlas owner may grow its backing after upload.
    std::uint64_t bytes = 0;
    for (const auto& entry : m_mapBitmap)
        bytes += entry.second->BufferStorage.size();
    return bytes;
}
size_t CGlobalBitmap::GetNumberOfTexture() const
{
    return m_mapBitmap.size();
}

void CGlobalBitmap::Manage()
{
#ifdef DEBUG_BITMAP_CACHE
    m_DebugOutputTimer.UpdateTime();
    if (m_DebugOutputTimer.IsTime())
    {
        g_ConsoleDebug->Write(MCD_NORMAL, L"CacheSize=%d(NumberOfTexture=%d)", m_BitmapCache.GetCacheSize(),
                              GetNumberOfTexture());
    }
#endif  // DEBUG_BITMAP_CACHE
    m_BitmapCache.Update();
}

GLuint CGlobalBitmap::GenerateTextureIndex()
{
    GLuint uiAvailableTextureIndex = FindAvailableTextureIndex(m_uiTextureIndexStream);
    if (uiAvailableTextureIndex >= BITMAP_NONAMED_TEXTURES_END)
    {
        m_uiAlternate++;
        m_uiTextureIndexStream  = BITMAP_NONAMED_TEXTURES_BEGIN;
        uiAvailableTextureIndex = FindAvailableTextureIndex(m_uiTextureIndexStream);
    }
    return m_uiTextureIndexStream = uiAvailableTextureIndex;
}
GLuint CGlobalBitmap::FindAvailableTextureIndex(GLuint uiSeed)
{
    if (m_uiAlternate > 0)
    {
        auto li = std::find(m_listNonamedIndex.begin(), m_listNonamedIndex.end(), uiSeed + 1);
        if (li != m_listNonamedIndex.end())
            return FindAvailableTextureIndex(uiSeed + 1);
    }
    return uiSeed + 1;
}

CGlobalBitmap::BitmapPtr CGlobalBitmap::PrepareBitmap(const BitmapLoadRequest& request, bool allowHd)
{
    const auto& filename = request.filename;
    const auto dot = filename.find_last_of(L'.');
    const auto separator = filename.find_last_of(L"/\\");
    if (dot == std::wstring::npos || (separator != std::wstring::npos && dot < separator))
        return {};
    const bool jpeg = _wcsicmp(filename.c_str() + dot, L".jpg") == 0;
    if (!jpeg && _wcsicmp(filename.c_str() + dot, L".tga") != 0)
        return {};
    const auto containerName = filename.substr(0, dot) + (jpeg ? L".OZJ" : L".OZT");
    const auto source = Render::HD::SourcePath(containerName);
    const auto original = Render::HD::ReadOriginal(source);
    if (original.empty())
        return {};

    const auto kind = jpeg ? mu::hd::AssetKind::Ozj : mu::hd::AssetKind::Ozt;
    auto decode = [&](std::span<const std::uint8_t> bytes, bool remastered) {
        return jpeg ? DecodeJpeg(request.index, filename, request.wrap, bytes, original, remastered)
                    : DecodeTga(request.index, filename, request.wrap, bytes, original, remastered);
    };
    if (allowHd && !IsMutableBitmap(request.index))
    {
        if (const auto hd = Render::HD::TryRemaster(kind, source, original))
        {
            try
            {
                if (auto pixels = decode(*hd, true))
                    return pixels;
            }
            catch (const std::bad_alloc&)
            {
                // A device under memory pressure can still load the smaller image.
            }
        }
    }
    return decode(original, false);
}

namespace
{
// RHI expects RGBA8; keep the separate Components=3 marker so additive
// JPEG effects do not become alpha-blended just because of the upload format.
void FillJpegTextureStorage(BITMAP_t& bitmap, const std::vector<unsigned char>& rgb,
    TextureDimensions jpeg, TextureDimensions texture)
{
    const auto textureBufferSize = static_cast<std::size_t>(texture.width) * texture.height * 4u;
    bitmap.BufferStorage.resize(textureBufferSize);
    bitmap.Buffer = bitmap.BufferStorage.data();
    // Check the padded dimensions before decoding; untouched padding remains zero.
    for (int row = 0; row < jpeg.height; ++row)
    {
        const unsigned char* srcRow = &rgb[static_cast<std::size_t>(row) * jpeg.width * 3u];
        unsigned char*       dstRow = &bitmap.Buffer[static_cast<std::size_t>(row) * texture.width * 4u];
        for (int col = 0; col < jpeg.width; ++col)
        {
            dstRow[col * 4 + 0] = srcRow[col * 3 + 0];
            dstRow[col * 4 + 1] = srcRow[col * 3 + 1];
            dstRow[col * 4 + 2] = srcRow[col * 3 + 2];
            dstRow[col * 4 + 3] = 255;
        }
    }
}

constexpr std::size_t MaxRetainedJpegRgbBytes = 4u * 1024u * 1024u;
struct BoundedThreadBufferGuard {
    std::vector<unsigned char>& buffer;
    ~BoundedThreadBufferGuard() {
        if (buffer.capacity() > MaxRetainedJpegRgbBytes)
            std::vector<unsigned char>().swap(buffer);
    }
};
}

CGlobalBitmap::BitmapPtr CGlobalBitmap::DecodeJpeg(GLuint uiBitmapIndex, const std::wstring& filename,
    GLuint uiWrapMode, std::span<const std::uint8_t> jpegBuf, std::span<const std::uint8_t> original, bool hd)
{
    thread_local TurboJpegHandle tjHandle;
    if (!tjHandle.valid())
        return {};
    const auto originalSize = hd ? JpegDimensions(tjHandle.get(), original) : TextureDimensions{};
    const auto decoded = JpegDimensions(tjHandle.get(), jpegBuf);
    const auto physical = PaddedDimensions(decoded);
    const auto logical = hd ? PaddedDimensions(originalSize) : physical;
    const auto textureClass = hd ? HDClass(filename) : HDTextureClass::Sprite;
    const bool fullPeriod = textureClass == HDTextureClass::World && uiWrapMode == GL_REPEAT;
    if (!physical.width || !physical.height ||
        (hd && !PreservesTextureLayout(originalSize, decoded, logical, physical, fullPeriod)))
        return {};

    // Packed OZJ starts with a 24-byte wrapper followed by the JPEG stream.
    const unsigned char* jpegData = jpegBuf.data() + 24;
    const auto jpegSize = static_cast<unsigned long>(jpegBuf.size() - 24);
    const auto [jpegWidth, jpegHeight] = decoded;
    const auto [textureWidth, textureHeight] = physical;
    auto pNewBitmap = std::make_unique<BITMAP_t>();
    pNewBitmap->BitmapIndex = uiBitmapIndex;
    wcsncpy(pNewBitmap->FileName, filename.c_str(), MAX_BITMAP_FILE_NAME - 1);
    pNewBitmap->FileName[MAX_BITMAP_FILE_NAME - 1] = L'\0';
    pNewBitmap->Width      = static_cast<float>(logical.width);
    pNewBitmap->Height     = static_cast<float>(logical.height);
    pNewBitmap->m_hdWidth  = hd ? textureWidth : 0;
    pNewBitmap->m_hdHeight = hd ? textureHeight : 0;
    pNewBitmap->Components = 3;
    pNewBitmap->Ref = 1;
    const int flags = hd ? TJFLAG_ACCURATEDCT : TJFLAG_FASTDCT;
    if (hd)
    {
        // Restore exact black source texels before RGBA expansion; release >4 MiB
        // scratch buffers (e.g. 4096x4096 = 48 MiB) on every exit path.
        thread_local std::vector<unsigned char> rgb;
        const BoundedThreadBufferGuard rgbCap{rgb};
        rgb.resize(static_cast<std::size_t>(jpegWidth) * jpegHeight * 3);
        if (tjDecompress2(tjHandle.get(), jpegData, jpegSize, rgb.data(), jpegWidth, 0, jpegHeight, TJPF_RGB, flags))
            return {};
        mu::hd::RestoreAdditiveBlackFromSource(original, rgb, jpegWidth, jpegHeight);
        FillJpegTextureStorage(*pNewBitmap, rgb, decoded, physical);
    }
    else
    {
        // TurboJPEG writes opaque alpha directly; the POT border remains zero.
        pNewBitmap->BufferStorage.resize(static_cast<std::size_t>(textureWidth) * textureHeight * 4);
        pNewBitmap->Buffer = pNewBitmap->BufferStorage.data();
        if (tjDecompress2(tjHandle.get(), jpegData, jpegSize, pNewBitmap->Buffer, jpegWidth,
                          textureWidth * 4, jpegHeight, TJPF_RGBA, flags))
            return {};
    }
    return pNewBitmap;
}

bool CGlobalBitmap::UploadPrepared(const BitmapLoadRequest& request, BitmapPtr bitmap)
{
    if (!bitmap)
        return false;
    const bool hd = bitmap->m_hdWidth != 0;
    const bool tga = bitmap->Components == 4;
    const bool mipmaps = hd && HDClass(request.filename) != HDTextureClass::Sprite;
    const auto filter = hd ? GL_LINEAR : request.filter;
    if (!RegisterTexture(request.index, std::move(bitmap), filter, request.wrap, mipmaps))
    {
        // If the remaster exceeded actual device memory, retry its original once.
        return hd && UploadPrepared(request, PrepareBitmap(request, false));
    }
    if (tga && !g_CoreProfile)
        glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    return true;
}

bool CGlobalBitmap::RegisterTexture(GLuint index, std::unique_ptr<BITMAP_t> bitmap, GLuint filter, GLuint wrapMode,
                                   bool mipmaps)
{
    RHI::TextureDesc desc;
    desc.width  = bitmap->GpuPixelWidth();
    desc.height = bitmap->GpuPixelHeight();
    desc.filter = (filter == GL_LINEAR) ? RHI::TexFilter::Linear : RHI::TexFilter::Nearest;
    desc.wrap   = (wrapMode == GL_REPEAT) ? RHI::TexWrap::Repeat : RHI::TexWrap::Clamp;
    desc.mipmaps = mipmaps;

    auto [slot, inserted] = m_mapBitmap.try_emplace(index, std::move(bitmap));
    if (!inserted)
        return false;

    const auto uploaded = RHI::CreateTexture(desc, slot->second->Buffer);
    if (!uploaded.IsValid())
    {
        m_mapBitmap.erase(slot);
        return false;
    }

    slot->second->TextureNumber = uploaded.id;
    // Raw/out-of-enum indexes are used by tools and extensions for CPU readback.
    if (index > BITMAP_UNKNOWN && index <= BITMAP_NONAMED_TEXTURES_END && !IsMutableBitmap(index))
    {
        slot->second->Buffer = nullptr;
        std::vector<std::uint8_t>().swap(slot->second->BufferStorage);
    }
    return true;
}

CGlobalBitmap::BitmapPtr CGlobalBitmap::DecodeTga(GLuint uiBitmapIndex, const std::wstring& filename,
                             GLuint uiWrapMode,
                             std::span<const std::uint8_t> pakBuffer, std::span<const std::uint8_t> original,
                             bool hd)
{
    const auto decoded = TgaDimensions(pakBuffer);
    const auto physical = PaddedDimensions(decoded);
    const auto originalSize = hd ? TgaDimensions(original) : decoded;
    const auto logical = hd ? PaddedDimensions(originalSize) : physical;
    const auto textureClass = hd ? HDClass(filename) : HDTextureClass::Sprite;
    const bool fullPeriod = textureClass == HDTextureClass::World && uiWrapMode == GL_REPEAT;
    if (!physical.width || !physical.height ||
        (hd && !PreservesTextureLayout(originalSize, decoded, logical, physical, fullPeriod)))
        return {};

    const auto [nx, ny] = decoded;
    const auto [width, height] = physical;
    std::size_t index = 22; // validated OZT header length above

    auto pNewBitmap = std::make_unique<BITMAP_t>();

    pNewBitmap->BitmapIndex = uiBitmapIndex;

    wcsncpy(pNewBitmap->FileName, filename.c_str(), MAX_BITMAP_FILE_NAME - 1);
    pNewBitmap->FileName[MAX_BITMAP_FILE_NAME - 1] = L'\0';

    pNewBitmap->Width      = static_cast<float>(logical.width);
    pNewBitmap->Height     = static_cast<float>(logical.height);
    pNewBitmap->m_hdWidth  = hd ? width : 0;
    pNewBitmap->m_hdHeight = hd ? height : 0;
    pNewBitmap->Components = 4;
    pNewBitmap->Ref        = 1;

    const std::size_t BufferSize = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
    pNewBitmap->BufferStorage.resize(BufferSize);
    pNewBitmap->Buffer = pNewBitmap->BufferStorage.data();

    for (int y = 0; y < ny; y++)
    {
        const unsigned char* src = &pakBuffer[index];
        index += nx * 4;
        unsigned char* dst = &pNewBitmap->Buffer[(ny - 1 - y) * width * pNewBitmap->Components];

        for (int x = 0; x < nx; x++)
        {
            dst[0] = src[2];
            dst[1] = src[1];
            dst[2] = src[0];
            dst[3] = src[3];
            src += 4;
            dst += pNewBitmap->Components;
        }
    }

    if (uiBitmapIndex == BITMAP_FONT + 1)
        mu::pixel::ApplyDigitStrip(mu::pixel::GameAtlas(), pNewBitmap->BufferStorage, width, height);

    return pNewBitmap;
}

void CGlobalBitmap::SplitFileName(IN const std::wstring& filepath, OUT std::wstring& filename, bool bIncludeExt)
{
    wchar_t __fname[_MAX_FNAME] = {
        0,
    };
    wchar_t __ext[_MAX_EXT] = {
        0,
    };
    _wsplitpath(filepath.c_str(), NULL, NULL, __fname, __ext);
    filename = __fname;
    if (bIncludeExt)
        filename += __ext;
}
void CGlobalBitmap::SplitExt(IN const std::wstring& filepath, OUT std::wstring& ext, bool bIncludeDot)
{
    wchar_t __ext[_MAX_EXT] = {
        0,
    };
    _wsplitpath(filepath.c_str(), NULL, NULL, NULL, __ext);
    if (bIncludeDot)
    {
        ext = __ext;
    }
    else
    {
        if ((__ext[0] == '.') && __ext[1])
            ext = __ext + 1;
    }
}
void CGlobalBitmap::ExchangeExt(IN const std::wstring& in_filepath, IN const std::wstring& ext,
                                OUT std::wstring& out_filepath)
{
    wchar_t __drive[_MAX_DRIVE] = {
        0,
    };
    wchar_t __dir[_MAX_DIR] = {
        0,
    };
    wchar_t __fname[_MAX_FNAME] = {
        0,
    };
    _wsplitpath(in_filepath.c_str(), __drive, __dir, __fname, NULL);

    out_filepath = __drive;
    out_filepath += __dir;
    out_filepath += __fname;
    out_filepath += '.';
    out_filepath += ext;
}

bool CGlobalBitmap::Convert_Format(const std::wstring& filename)
{
    wchar_t drive[_MAX_DRIVE];
    wchar_t dir[_MAX_DIR];
    wchar_t fname[_MAX_FNAME];
    wchar_t ext[_MAX_EXT];

    ::_wsplitpath(filename.c_str(), drive, dir, fname, ext);

    std::wstring strPath = drive;
    strPath += dir;
    std::wstring strName = fname;

    if (_wcsicmp(ext, L".jpg") == 0)
    {
        auto strSaveName = strPath + strName + L".OZJ";
        return Save_Image(filename, strSaveName.c_str(), 24);
    }
    else if (_wcsicmp(ext, L".tga") == 0)
    {
        auto strSaveName = strPath + strName + L".OZT";
        return Save_Image(filename, strSaveName.c_str(), 4);
    }
    else if (_wcsicmp(ext, L".bmp") == 0)
    {
        auto strSaveName = strPath + strName + L".OZB";
        return Save_Image(filename, strSaveName.c_str(), 4);
    }
    else
    {
    }

    return false;
}

bool CGlobalBitmap::Save_Image(const std::wstring& src, const std::wstring& dest, int cDumpHeader)
{
    const auto srcPath  = NarrowPath(src);
    const auto destPath = NarrowPath(dest);

    std::ifstream input(srcPath, std::ios::binary);
    if (!input)
    {
        return false;
    }

    std::vector<char> buffer((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    input.close();

    if (buffer.empty())
    {
        return false;
    }

    const auto headerBytes = static_cast<std::size_t>(std::max<int>(0, cDumpHeader));
    const auto headerCount = std::min<std::size_t>(headerBytes, buffer.size());

    std::ofstream output(destPath, std::ios::binary);
    if (!output)
    {
        return false;
    }

    output.write(buffer.data(), static_cast<std::streamsize>(headerCount));
    output.write(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    output.flush();

    return output.good();
}
