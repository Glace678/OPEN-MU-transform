// Purpose: Persistent shelf-allocated RGBA8 GPU glyph atlas implementation.
// Entry points: GlyphAtlas::Acquire, BeginFrame, Destroy, and SharedGlyphAtlas.
// Collaborators: Core::Text::RasterizeGlyph, RHI texture API, and IR::Flush.
// Invariant: Every uploaded glyph has a 1px transparent border and flushes IR before slot reuse.
#include "Render/Textures/GlyphAtlas.h"
#ifndef MU_GLYPH_ATLAS_HEADLESS
#include "Render/Core/ImmediateRenderer.h"
#endif
#include <algorithm>
#include <cstring>
#include <limits>

#ifndef MU_GLYPH_ATLAS_HEADLESS
extern int CachTexture;
#endif

namespace Render::Text
{
namespace
{
constexpr int kMinAtlasSizePx       = 64;
constexpr int kShelfHeightAlignPx   = 4;
constexpr int kMaxShelfHeightWaste  = 8;

#ifndef MU_GLYPH_ATLAS_HEADLESS
AtlasOps DefaultRhiOps()
{
    AtlasOps ops;
    ops.maxTextureSize = []() { return RHI::GetCaps().maxTextureSize; };
    ops.createTexture  = [](const RHI::TextureDesc& desc, const void* pixels) {
        InvalidateAtlasTextureCache();
        return RHI::CreateTexture(desc, pixels);
    };
    ops.updateTexture = [](RHI::TextureHandle h, int x, int y, int w, int hPx, const void* pixels) {
        InvalidateAtlasTextureCache();
        RHI::UpdateTexture(h, x, y, w, hPx, pixels);
    };
    ops.destroyTexture = [](RHI::TextureHandle h) {
        InvalidateAtlasTextureCache();
        RHI::DestroyTexture(h);
    };
    ops.flushBatches   = []() { IR::Flush(IR::FlushCause::Texture); };
    return ops;
}
#endif

int RoundUpShelfHeight(int slotHeightPx, int remainingHeightPx)
{
    const int aligned = ((slotHeightPx + kShelfHeightAlignPx - 1) / kShelfHeightAlignPx) * kShelfHeightAlignPx;
    return std::min(aligned, remainingHeightPx);
}
}  // namespace

#ifndef MU_GLYPH_ATLAS_HEADLESS
GlyphAtlas::GlyphAtlas(int targetSizePx) : GlyphAtlas(targetSizePx, DefaultRhiOps()) {}
#endif

GlyphAtlas::GlyphAtlas(int targetSizePx, AtlasOps ops)
    : m_targetSizePx(std::max(targetSizePx, kMinAtlasSizePx)), m_ops(std::move(ops))
{
}

GlyphAtlas::~GlyphAtlas()
{
    Destroy();
}

int GlyphAtlas::MaxGlyphDimPx() const
{
    const int limitByTarget = std::max(0, m_targetSizePx - 2 * kPaddingPx);
    const int limitByAtlas  = m_atlasWidthPx > 0 ? std::min(m_atlasWidthPx, m_atlasHeightPx) - 2 * kPaddingPx
                                                 : limitByTarget;
    return std::min(kMaxGlyphDimPx, std::max(0, limitByAtlas));
}

void GlyphAtlas::BeginFrame()
{
    ++m_generation;
}

void GlyphAtlas::Destroy()
{
    if (m_texture.IsValid() && m_ops.destroyTexture)
        m_ops.destroyTexture(m_texture);
    m_texture       = {};
    m_atlasWidthPx  = 0;
    m_atlasHeightPx = 0;
    m_nextShelfYPx  = 0;
    m_shelves.clear();
    m_entries.clear();
}

bool GlyphAtlas::EnsureTexture()
{
    if (m_texture.IsValid())
        return true;
    if (!m_ops.createTexture)
        return false;

    const int maxTexSizePx = m_ops.maxTextureSize ? m_ops.maxTextureSize() : 0;
    if (maxTexSizePx > 0 && maxTexSizePx < kMinAtlasSizePx)
        return false;

    const int atlasSizePx = maxTexSizePx > 0 ? std::min(m_targetSizePx, maxTexSizePx) : m_targetSizePx;
    std::vector<std::uint8_t> zeroPixels(static_cast<std::size_t>(atlasSizePx) * atlasSizePx * 4u, 0u);

    RHI::TextureDesc desc{};
    desc.width  = atlasSizePx;
    desc.height = atlasSizePx;
    desc.filter = RHI::TexFilter::Nearest;
    desc.wrap   = RHI::TexWrap::Clamp;

    m_texture = m_ops.createTexture(desc, zeroPixels.data());
    if (!m_texture.IsValid())
        return false;

    m_atlasWidthPx  = atlasSizePx;
    m_atlasHeightPx = atlasSizePx;
    m_nextShelfYPx  = 0;
    m_shelves.clear();
    m_entries.clear();
    return true;
}

GlyphAtlas::Allocation GlyphAtlas::AllocateShelfSlot(int slotWidthPx, int slotHeightPx)
{
    int bestShelf = -1;
    int bestWaste = std::numeric_limits<int>::max();
    const int maxWaste = std::max(kMaxShelfHeightWaste, slotHeightPx / 2);

    for (std::size_t i = 0; i < m_shelves.size(); ++i)
    {
        const auto& shelf = m_shelves[i];
        const int   waste = shelf.heightPx - slotHeightPx;
        if (waste < 0 || waste > maxWaste || shelf.cursorXPx + slotWidthPx > m_atlasWidthPx)
            continue;
        if (waste < bestWaste)
        {
            bestWaste = waste;
            bestShelf = static_cast<int>(i);
        }
    }

    if (bestShelf >= 0)
    {
        auto& shelf = m_shelves[static_cast<std::size_t>(bestShelf)];
        const Allocation alloc{shelf.cursorXPx, shelf.yPx, slotWidthPx, slotHeightPx, true};
        shelf.cursorXPx += slotWidthPx;
        return alloc;
    }

    const int remainingHeightPx = m_atlasHeightPx - m_nextShelfYPx;
    if (slotWidthPx > m_atlasWidthPx || slotHeightPx > remainingHeightPx)
        return {};

    const int shelfHeightPx = RoundUpShelfHeight(slotHeightPx, remainingHeightPx);
    m_shelves.push_back(Shelf{m_nextShelfYPx, shelfHeightPx, slotWidthPx});
    const Allocation alloc{0, m_nextShelfYPx, slotWidthPx, slotHeightPx, true};
    m_nextShelfYPx += shelfHeightPx;
    return alloc;
}

GlyphAtlas::Allocation GlyphAtlas::TryEvictUnusedSlot(int slotWidthPx, int slotHeightPx)
{
    auto bestIt    = m_entries.end();
    int  bestArea  = std::numeric_limits<int>::max();
    for (auto it = m_entries.begin(); it != m_entries.end(); ++it)
    {
        const auto& slot = it->second;
        if (slot.lastUsedGeneration >= m_generation)
            continue;
        const int availW = slot.slotWidthPx > 0 ? slot.slotWidthPx : (slot.widthPx + 2 * kPaddingPx);
        const int availH = slot.slotHeightPx > 0 ? slot.slotHeightPx : (slot.heightPx + 2 * kPaddingPx);
        if (availW < slotWidthPx || availH < slotHeightPx)
            continue;
        const int area = availW * availH;
        if (area < bestArea)
        {
            bestArea = area;
            bestIt   = it;
        }
    }
    if (bestIt == m_entries.end())
        return {};

    if (m_ops.flushBatches)
        m_ops.flushBatches();
    const int        evictedW = bestIt->second.slotWidthPx > 0
                                    ? bestIt->second.slotWidthPx
                                    : (bestIt->second.widthPx + 2 * kPaddingPx);
    const int        evictedH = bestIt->second.slotHeightPx > 0
                                    ? bestIt->second.slotHeightPx
                                    : (bestIt->second.heightPx + 2 * kPaddingPx);
    const Allocation alloc{bestIt->second.xPx - kPaddingPx, bestIt->second.yPx - kPaddingPx, evictedW, evictedH, true};
    m_entries.erase(bestIt);
    ++m_evictionCount;
    return alloc;
}

void GlyphAtlas::ResetContents()
{
    if (m_ops.flushBatches)
        m_ops.flushBatches();
    m_entries.clear();
    m_shelves.clear();
    m_nextShelfYPx = 0;
    ++m_resetCount;
}

void GlyphAtlas::UploadPaddedGlyph(int slotXPx, int slotYPx, int glyphWidthPx, int glyphHeightPx,
                                   const std::vector<std::uint8_t>& coverage)
{
    const int uploadW = glyphWidthPx + 2 * kPaddingPx;
    const int uploadH = glyphHeightPx + 2 * kPaddingPx;
    m_rgbaScratch.resize(static_cast<std::size_t>(uploadW) * uploadH * 4u);

    // Fill with white RGB and zero alpha so the 1px border stays transparent under any sampling.
    for (std::size_t i = 0; i < m_rgbaScratch.size(); i += 4u)
    {
        m_rgbaScratch[i + 0u] = 255u;
        m_rgbaScratch[i + 1u] = 255u;
        m_rgbaScratch[i + 2u] = 255u;
        m_rgbaScratch[i + 3u] = 0u;
    }

    for (int y = 0; y < glyphHeightPx; ++y)
    {
        const std::size_t srcRow = static_cast<std::size_t>(y) * glyphWidthPx;
        const std::size_t dstRow = (static_cast<std::size_t>(y + kPaddingPx) * uploadW + kPaddingPx) * 4u;
        for (int x = 0; x < glyphWidthPx; ++x)
            m_rgbaScratch[dstRow + static_cast<std::size_t>(x) * 4u + 3u] = coverage[srcRow + x];
    }

    if (m_ops.updateTexture)
        m_ops.updateTexture(m_texture, slotXPx, slotYPx, uploadW, uploadH, m_rgbaScratch.data());
    ++m_uploadCount;
}

const AtlasGlyphSlot* GlyphAtlas::Acquire(const Core::Text::GlyphKey& key, int expectedWidthPx, int expectedHeightPx)
{
    if (expectedWidthPx <= 0 || expectedHeightPx <= 0)
        return nullptr;

    if (auto it = m_entries.find(key); it != m_entries.end())
    {
        it->second.lastUsedGeneration = m_generation;
        return &it->second;
    }

    if (!EnsureTexture())
        return nullptr;

    const int maxDimPx = MaxGlyphDimPx();
    if (expectedWidthPx > maxDimPx || expectedHeightPx > maxDimPx)
        return nullptr;

    int glyphWidthPx  = 0;
    int glyphHeightPx = 0;
    if (!Core::Text::RasterizeGlyph(key, m_coverageScratch, glyphWidthPx, glyphHeightPx))
        return nullptr;
    if (glyphWidthPx <= 0 || glyphHeightPx <= 0 || glyphWidthPx > maxDimPx || glyphHeightPx > maxDimPx)
        return nullptr;

    const int slotW = glyphWidthPx + 2 * kPaddingPx;
    const int slotH = glyphHeightPx + 2 * kPaddingPx;
    Allocation alloc = AllocateShelfSlot(slotW, slotH);
    if (!alloc.valid)
        alloc = TryEvictUnusedSlot(slotW, slotH);
    if (!alloc.valid)
    {
        ResetContents();
        alloc = AllocateShelfSlot(slotW, slotH);
    }
    if (!alloc.valid)
        return nullptr;

    UploadPaddedGlyph(alloc.slotXPx, alloc.slotYPx, glyphWidthPx, glyphHeightPx, m_coverageScratch);
    const AtlasGlyphSlot slot{alloc.slotXPx + kPaddingPx, alloc.slotYPx + kPaddingPx, glyphWidthPx, glyphHeightPx,
                              alloc.slotWidthPx,          alloc.slotHeightPx,         m_generation};
    auto [inserted, _] = m_entries.emplace(key, slot);
    return &inserted->second;
}

#ifndef MU_GLYPH_ATLAS_HEADLESS
GlyphAtlas& SharedGlyphAtlas()
{
    static GlyphAtlas s_atlas;
    return s_atlas;
}

void BindAtlasTexture(RHI::TextureHandle handle)
{
    if (!handle.IsValid())
        return;
    // Negative keys <= -2 stay disjoint from the -1 invalidation sentinel and non-negative BITMAP_* indices.
    // Always invoke RHI::BindTexture so BindState detects unit-0 clobbers from paths that bypass CachTexture.
    const int cacheKey = -1 - static_cast<int>(handle.id);
    if (CachTexture != cacheKey)
    {
        IR::Flush(IR::FlushCause::Texture);
        CachTexture = cacheKey;
    }
    RHI::BindTexture(handle, 0);
}

void InvalidateAtlasTextureCache()
{
    CachTexture = -1;
}
#endif

}  // namespace Render::Text
