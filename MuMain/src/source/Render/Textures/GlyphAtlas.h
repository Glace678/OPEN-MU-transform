// Purpose: Persistent shelf-allocated RGBA8 GPU glyph atlas for UI and nameplate text.
// Entry points: GlyphAtlas::Acquire, BeginFrame, Destroy, and SharedGlyphAtlas.
// Collaborators: Core::Text::OutlineText, RHI texture API, and ImmediateRenderer flush hook.
// Invariant: Pending IR batches are always flushed before any occupied atlas slot is reused.
#pragma once

#include "Core/Text/OutlineText.h"
#include "Render/RHI/RHI.h"
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace Render::Text
{

struct AtlasOps
{
    std::function<int()>                                                       maxTextureSize;
    std::function<RHI::TextureHandle(const RHI::TextureDesc&, const void*)>    createTexture;
    std::function<void(RHI::TextureHandle, int, int, int, int, const void*)>   updateTexture;
    std::function<void(RHI::TextureHandle)>                                    destroyTexture;
    std::function<void()>                                                      flushBatches;
};

struct AtlasGlyphSlot
{
    int           xPx{};
    int           yPx{};
    int           widthPx{};
    int           heightPx{};
    int           slotWidthPx{};
    int           slotHeightPx{};
    std::uint64_t lastUsedGeneration{};
};

class GlyphAtlas
{
public:
    static constexpr int kDefaultSizePx  = 1024;
    static constexpr int kPaddingPx      = 1;
    static constexpr int kMaxGlyphDimPx  = 128;

    explicit GlyphAtlas(int targetSizePx = kDefaultSizePx);
    GlyphAtlas(int targetSizePx, AtlasOps ops);
    ~GlyphAtlas();

    GlyphAtlas(const GlyphAtlas&)            = delete;
    GlyphAtlas& operator=(const GlyphAtlas&) = delete;

    // Ensures the glyph is resident in the atlas; uploads on miss. Returns nullptr if oversized or unavailable.
    const AtlasGlyphSlot* Acquire(const Core::Text::GlyphKey& key, int expectedWidthPx, int expectedHeightPx);

    void BeginFrame();
    void Destroy();

    RHI::TextureHandle Texture() const { return m_texture; }
    int                WidthPx() const { return m_atlasWidthPx; }
    int                HeightPx() const { return m_atlasHeightPx; }
    int                MaxGlyphDimPx() const;
    std::size_t        CachedGlyphCount() const { return m_entries.size(); }
    std::uint64_t      UploadCount() const { return m_uploadCount; }
    std::uint64_t      ResetCount() const { return m_resetCount; }
    std::uint64_t      EvictionCount() const { return m_evictionCount; }
    std::uint64_t      Generation() const { return m_generation; }

private:
    struct Shelf
    {
        int yPx{};
        int heightPx{};
        int cursorXPx{};
    };

    struct Allocation
    {
        int  slotXPx{};
        int  slotYPx{};
        int  slotWidthPx{};
        int  slotHeightPx{};
        bool valid{};
    };

    bool       EnsureTexture();
    Allocation AllocateShelfSlot(int slotWidthPx, int slotHeightPx);
    Allocation TryEvictUnusedSlot(int slotWidthPx, int slotHeightPx);
    void       ResetContents();
    void       UploadPaddedGlyph(int slotXPx, int slotYPx, int glyphWidthPx, int glyphHeightPx,
                                 const std::vector<std::uint8_t>& coverage);

    int                                                                          m_targetSizePx{kDefaultSizePx};
    AtlasOps                                                                     m_ops;
    RHI::TextureHandle                                                           m_texture{};
    int                                                                          m_atlasWidthPx{};
    int                                                                          m_atlasHeightPx{};
    int                                                                          m_nextShelfYPx{};
    std::uint64_t                                                                m_generation{1};
    std::uint64_t                                                                m_uploadCount{};
    std::uint64_t                                                                m_resetCount{};
    std::uint64_t                                                                m_evictionCount{};
    std::vector<Shelf>                                                           m_shelves;
    std::unordered_map<Core::Text::GlyphKey, AtlasGlyphSlot, Core::Text::GlyphKeyHash> m_entries;
    std::vector<std::uint8_t>                                                    m_coverageScratch;
    std::vector<std::uint8_t>                                                    m_rgbaScratch;
};

GlyphAtlas& SharedGlyphAtlas();
void        BindAtlasTexture(RHI::TextureHandle handle);
void        InvalidateAtlasTextureCache();

}  // namespace Render::Text
