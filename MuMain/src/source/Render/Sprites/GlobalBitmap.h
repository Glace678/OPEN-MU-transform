// GlobalBitmap.h: interface for the CGlobalBitmap class.
//
//////////////////////////////////////////////////////////////////////
#pragma once

#pragma warning(disable : 4786)

#include <array>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <setjmp.h>
#include <cstdint>
#include <cwctype>
#include "Core/Time/Timer.h"

#define MAX_BITMAP_FILE_NAME 256

#pragma pack(push, 1)
struct BITMAP_t
{
    GLuint                    BitmapIndex   = 0;
    wchar_t                   FileName[MAX_BITMAP_FILE_NAME]{};
    // Legacy logical art space: size of the original padded texture, also
    // the denominator used for atlas UVs. Never scale these for installed HD.
    float                     Width         = 0.0f;
    float                     Height        = 0.0f;
    char                      Components    = 0;
    GLuint                    TextureNumber = 0;
    std::uint8_t              Ref           = 0;
    bool                      IsSkin        = false;
    bool                      IsHair        = false;
    BYTE*                     Buffer        = nullptr;
    std::vector<std::uint8_t> BufferStorage;

    // Real backing size; an unscaled texture (including runtime-mutated
    // font/emblem buffers) follows its current logical size.
    int GpuPixelWidth() const noexcept { return m_hdWidth != 0 ? m_hdWidth : static_cast<int>(Width); }
    int GpuPixelHeight() const noexcept { return m_hdHeight != 0 ? m_hdHeight : static_cast<int>(Height); }

private:
    friend class CGlobalBitmap;
    int m_hdWidth  = 0;
    int m_hdHeight = 0;
    friend class CBitmapCache;
    std::uint32_t dwCallCount = 0;
};
#pragma pack(pop)

class CBitmapCache
{
    enum
    {
        QUICK_CACHE_MAPTILE = 0,
        QUICK_CACHE_MAPGRASS,
        QUICK_CACHE_WATER,
        QUICK_CACHE_CURSOR,
        QUICK_CACHE_FONT,
        QUICK_CACHE_MAINFRAME,
        QUICK_CACHE_SKILLICON,
        QUICK_CACHE_PLAYER,

        NUMBER_OF_QUICK_CACHE,
    };

    struct QUICK_CACHE
    {
        std::uint32_t          dwBitmapIndexMin = 0;
        std::uint32_t          dwBitmapIndexMax = 0;
        std::vector<BITMAP_t*> bitmaps;
    };
    using type_cache_map = std::map<GLuint, BITMAP_t*>;

    type_cache_map m_mapCacheMain;
    type_cache_map m_mapCachePlayer;
    type_cache_map m_mapCacheInterface;
    type_cache_map m_mapCacheEffect;

    QUICK_CACHE m_QuickCache[NUMBER_OF_QUICK_CACHE];
    BITMAP_t*   m_pNullBitmap = nullptr;

    CTimer2 m_ManageTimer;

public:
    CBitmapCache();
    ~CBitmapCache();

    bool Create();
    void Release();

    void Add(GLuint uiBitmapIndex, BITMAP_t* pBitmap);
    void Remove(GLuint uiBitmapIndex);
    void RemoveAll();

    size_t GetCacheSize();

    void Update();

    bool Find(GLuint uiBitmapIndex, BITMAP_t** ppBitmap);
};

// 有名资源沿调用顺序提交。并行阶段不接触缓存或 OpenGL。
struct BitmapLoadRequest
{
    GLuint index;
    std::wstring filename;
    GLuint filter = GL_NEAREST;
    GLuint wrap = GL_CLAMP_TO_EDGE;
};

// A false read flag represents a hidden, empty or unsupported mesh slot. It still receives an ordered callback.
struct ModelBitmapRequest
{
    std::wstring filename;
    GLuint filter = GL_NEAREST;
    GLuint wrap = GL_REPEAT;
    bool read = true;
};

class CGlobalBitmap
{
    using BitmapPtr         = std::unique_ptr<BITMAP_t>;
    using type_bitmap_map   = std::map<GLuint, BitmapPtr>;
    using type_index_set    = std::unordered_set<GLuint>;
    using type_filename_map = std::unordered_map<std::wstring, GLuint>;

    type_bitmap_map   m_mapBitmap;
    type_index_set    m_setNonamedIndex;
    type_filename_map m_mapFilenameIndex;

    GLuint        m_uiAlternate, m_uiTextureIndexStream;

    CBitmapCache m_BitmapCache;
#ifdef DEBUG_BITMAP_CACHE
    CTimer2 m_DebugOutputTimer;
#endif  // DEBUG_BITMAP_CACHE

    void Init();

public:
    CGlobalBitmap();
    virtual ~CGlobalBitmap();

    GLuint LoadImage(const std::wstring& filename, GLuint uiFilter = GL_NEAREST, GLuint uiWrapMode = GL_CLAMP_TO_EDGE);
    bool   LoadImage(GLuint uiBitmapIndex, const std::wstring& filename, GLuint uiFilter = GL_NEAREST,
                     GLuint uiWrapMode = GL_CLAMP_TO_EDGE);
    // Returns the first failed position (or requests.size()); every earlier request is committed.
    std::size_t LoadImages(std::span<const BitmapLoadRequest> requests, unsigned workers = 0);
    // Resolves dynamic IDs in mesh order; the callback and all registry/GL work stay on the owning thread.
    using ModelBitmapReady = std::function<void(std::size_t, GLuint)>;
    void LoadModelImages(std::span<const ModelBitmapRequest> requests, const ModelBitmapReady& ready,
                         unsigned workers = 0);
    void   UnloadImage(GLuint uiBitmapIndex, bool bForce = false);
    void   UnloadAllImages();

    BITMAP_t* GetTexture(GLuint uiBitmapIndex);
    BITMAP_t* FindTexture(GLuint uiBitmapIndex);
    BITMAP_t* FindTexture(const std::wstring& filename);
    BITMAP_t* FindTextureByName(const std::wstring& name);

    // CPU-resident RGBA base levels; GPU copies/mip chains/driver overhead are not included.
    std::uint64_t GetUsedTextureMemory() const;
    size_t        GetNumberOfTexture() const;

    bool Convert_Format(const std::wstring& filename);

    void Manage();

    inline BITMAP_t& operator[](GLuint uiBitmapIndex) { return *GetTexture(uiBitmapIndex); }

protected:
    GLuint m_uiNonamedIndexEnd = BITMAP_NONAMED_TEXTURES_END;

    static std::wstring FoldFilename(std::wstring_view filename)
    {
        std::wstring folded;
        folded.reserve(filename.size());
        for (wchar_t ch : filename)
        {
            if (ch >= L'A' && ch <= L'Z')
                folded.push_back(static_cast<wchar_t>(ch + (L'a' - L'A')));
            else
                folded.push_back(static_cast<wchar_t>(std::towlower(static_cast<std::wint_t>(ch))));
        }
        return folded;
    }
    GLuint GenerateTextureIndex();
    GLuint FindAvailableTextureIndex(GLuint uiSeed);

    bool RegisterTexture(GLuint index, std::unique_ptr<BITMAP_t> bitmap, GLuint filter, GLuint wrapMode, bool mipmaps);
    enum class SlotState { NeedsPixels, Reused };
    SlotState PrepareSlot(const BitmapLoadRequest& request);
    GLuint AdoptModelImage(const ModelBitmapRequest& request, BitmapPtr pixels, bool prepared);
    static BitmapPtr PrepareBitmap(const BitmapLoadRequest& request, bool allowHd);
    static BitmapPtr DecodeJpeg(GLuint index, const std::wstring& filename, GLuint wrap,
                                std::span<const std::uint8_t> bytes, std::span<const std::uint8_t> original, bool hd);
    static BitmapPtr DecodeTga(GLuint index, const std::wstring& filename, GLuint wrap,
                               std::span<const std::uint8_t> bytes, std::span<const std::uint8_t> original, bool hd);
    bool UploadPrepared(const BitmapLoadRequest& request, BitmapPtr bitmap);
    void SplitFileName(IN const std::wstring& filepath, OUT std::wstring& filename, bool bIncludeExt);
    void SplitExt(IN const std::wstring& filepath, OUT std::wstring& ext, bool bIncludeDot);
    void ExchangeExt(IN const std::wstring& in_filepath, IN const std::wstring& ext, OUT std::wstring& out_filepath);

    bool Save_Image(const std::wstring& src, const std::wstring& dest, int cDumpHeader);
};

extern CGlobalBitmap Bitmaps;
