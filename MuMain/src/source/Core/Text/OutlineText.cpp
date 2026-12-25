// 轮廓字体的字符选择、度量、栅格与混合。
// 按区域选择 CJK 字形，缺字才回退；度量阶段不栅格化。
// Measure 与 Paint 共享同一套推进和基线，字宽使用 1/64 像素。
// 每线程的有界缓存只留字形，不留玩家文字。
// 字体集来自 OutlinePackage；布局层最终使用设备像素。
#include "Core/Text/OutlineText.h"
#include "Core/Text/UnicodeScalar.h"
#include "Core/Platform/BundledFonts.h"
#include "Core/Platform/OutlinePackage.h"

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

namespace Core::Text
{
namespace
{
using Region            = mu::pixel::Region;
constexpr int MaxCell   = 256;
constexpr int Subpixels = 64;
constexpr int MaxWidth  = 0x3fffffff;

struct Face
{
    stbtt_fontinfo info{};
    bool           valid{};
    Face(OutlineFile file, int index)
    {
        const auto data = OutlineBytes(file);
        if (data.empty())
            return;
        const int offset = stbtt_GetFontOffsetForIndex(data.data(), index);
        valid =
            offset >= 0 && static_cast<std::size_t>(offset) < data.size() && stbtt_InitFont(&info, data.data(), offset);
    }
};

struct Family
{
    Face latin, jp, kr, sc, tc;
    Family(OutlineFile cjk, OutlineFile western) : latin(western, 0), jp(cjk, 0), kr(cjk, 1), sc(cjk, 2), tc(cjk, 3) {}
    const Face& han(Region r) const
    {
        if (r == Region::Japanese)
            return jp;
        if (r == Region::Traditional)
            return tc;
        if (r == Region::Korean)
            return kr;
        return sc;
    }
};
const Family& family(bool bold)
{
    if (bold)
    {
        static const Family strong(OutlineFile::CjkBold, OutlineFile::LatinBold);
        return strong;
    }
    static const Family regular(OutlineFile::CjkRegular, OutlineFile::LatinRegular);
    return regular;
}

struct Selection
{
    const Face* face{};
    int         id{};
};
Selection lookup(char32_t cp, bool bold, Region region)
{
    const auto& f         = family(bold);
    const Face* choices[] = {&f.latin, &f.han(region)};
    if (cp >= 0x2e80)
        std::swap(choices[0], choices[1]);
    for (auto* face : choices)
    {
        const int id = face->valid ? stbtt_FindGlyphIndex(&face->info, cp) : 0;
        if (id != 0)
            return {face, id};
    }
    return {};
}
Selection select(char32_t cp, bool bold, Region region)
{
    struct Entry
    {
        char32_t  scalar{0xffffffff};
        bool      bold{};
        Region    region{};
        Selection glyph{};
    };
    static thread_local std::array<Entry, 512> cache;
    const auto regionHash = static_cast<unsigned>(region) * 7u;
    const auto scalarHash = static_cast<unsigned>(cp) * 31u;
    const auto bucket = (scalarHash + regionHash + unsigned(bold)) % cache.size();
    auto& entry = cache[bucket];
    if (entry.scalar != cp || entry.bold != bold || entry.region != region)
        entry = {cp, bold, region, lookup(cp, bold, region)};
    return entry.glyph;
}
bool noOutlines(bool bold, Region region)
{
    const auto& f = family(bold);
    return !f.latin.valid && !f.han(region).valid;
}
bool invisible(char32_t c)
{
    return c < 32 || (c >= 0x7f && c < 0xa0) || (c >= 0x200b && c <= 0x200f) || c == 0xfeff || IsVariation(c);
}
struct Cell
{
    Selection                 glyph{};
    int                       height{}, advance{}, left{}, top{}, width{}, rows{};
    float                     scale{};
    bool                      rasterized{};
    std::vector<std::uint8_t> coverage;
};
// Cache metrics separately from first paint: chat line breaking must not rasterize characters.
Cell& cell(Selection glyph, int height)
{
    static thread_local std::array<Cell, 512> cache;
    const auto                                hash =
        (reinterpret_cast<std::uintptr_t>(glyph.face) >> 4) + unsigned(glyph.id) * 31u + unsigned(height) * 131u;
    auto& c = cache[hash % cache.size()];
    if (c.glyph.face == glyph.face && c.glyph.id == glyph.id && c.height == height)
        return c;

    c.glyph              = glyph;
    c.height             = height;
    c.rasterized         = false;
    const auto* f        = &glyph.face->info;
    constexpr float baselineRatio = .79f;
    constexpr float emHeightRatio = .84f;
    const int baseline = std::clamp(int(std::lround(height * baselineRatio)), 1, height);
    int         x0{}, y0{}, x1{}, y1{}, advance{}, bearing{};
    stbtt_GetGlyphBox(f, glyph.id, &x0, &y0, &x1, &y1);
    // Same baseline for both families; retain tall accents/descenders inside the line box.
    c.scale = stbtt_ScaleForMappingEmToPixels(f, height * emHeightRatio);
    if (y1 > 0)
        c.scale = std::min(c.scale, float(baseline) / y1);
    if (y0 < 0 && height > 1)
        c.scale = std::min(c.scale, float(height - baseline) / -y0);
    stbtt_GetGlyphHMetrics(f, glyph.id, &advance, &bearing);
    c.advance = int(std::lround(advance * c.scale * Subpixels));
    stbtt_GetGlyphBitmapBox(f, glyph.id, c.scale, c.scale, &x0, &y0, &x1, &y1);
    c.left  = x0;
    c.top   = baseline + y0;
    c.width = x1 - x0;
    c.rows  = y1 - y0;
    return c;
}
void rasterize(Cell& c)
{
    if (c.rasterized || c.width <= 0 || c.rows <= 0)
        return;
    c.coverage.resize(static_cast<std::size_t>(c.width) * c.rows);
    stbtt_MakeGlyphBitmap(&c.glyph.face->info, c.coverage.data(), c.width, c.rows, c.width, c.scale, c.scale,
                          c.glyph.id);
    c.rasterized = true;
}

struct Bounds
{
    int left{}, right{};
};
int roundPen(std::int64_t n)
{
    return static_cast<int>((n + Subpixels / 2) / Subpixels);
}
template <class Emit> Bounds layout(std::wstring_view text, LabelFont font, Region region, Emit emit)
{
    std::int64_t pen            = 0;
    int          previousCenter = 0;
    Selection    prev{};
    Bounds       bounds{};
    for (std::size_t i = 0; i < text.size();)
    {
        const auto start = i;
        const auto cp    = NextScalar(text, i);
        if (cp == U'\t')
        {
            const auto tab = std::max(1, font.height * 2) * Subpixels;
            pen            = (pen / tab + 1) * tab;
            prev           = {};
            continue;
        }
        if (invisible(cp))
            continue;
        const auto g = select(cp, font.bold, region);
        if (!g.face)
        {
            const auto part  = text.substr(start, i - start);
            const int  width = mu::pixel::Measure(mu::pixel::GameAtlas(), region, part, font.height);
            emit(nullptr, roundPen(pen), part);
            previousCenter = roundPen(pen) + width / 2;
            pen += std::int64_t(width) * Subpixels;
            prev = {};
        }
        else
        {
            auto&      c    = cell(g, font.height);
            const bool mark = IsTextModifier(cp);
            if (!mark && prev.face == g.face)
                pen += std::lround(stbtt_GetGlyphKernAdvance(&g.face->info, prev.id, g.id) * c.scale * Subpixels);
            int origin = roundPen(pen);
            if (mark)
                origin = previousCenter - c.width / 2 - c.left;
            bounds.left  = std::min(bounds.left, origin + c.left);
            bounds.right = std::max(bounds.right, origin + c.left + c.width);
            emit(&c, origin, {});
            if (!mark)
            {
                previousCenter = origin + roundPen(c.advance) / 2;
                pen += c.advance;
                prev = g;
            }
        }
        if (pen >= std::int64_t(MaxWidth - MaxCell * 2) * Subpixels)
            break;
    }
    bounds.right = std::max(bounds.right, roundPen(pen));
    return bounds;
}
Bounds measure(std::wstring_view text, LabelFont font, Region region)
{
    return layout(text, font, region, [](Cell*, int, std::wstring_view) {});
}
int clip(std::int64_t n, int end)
{
    return int(std::clamp<std::int64_t>(n, 0, end));
}
void draw(Cell& c, mu::pixel::Surface dst, std::int64_t x, std::int64_t y, mu::pixel::Color ink)
{
    x += c.left;
    y += c.top;
    const int l = clip(x, dst.width), r = clip(x + c.width, dst.width);
    const int t = clip(y, dst.height), b = clip(y + c.rows, dst.height);
    if (l >= r || t >= b)
        return;
    rasterize(c);
    for (int row = t; row < b; ++row)
    {
        auto* pixel = dst.data + std::ptrdiff_t(row) * dst.stride + l * 3;
        auto* mask  = c.coverage.data() + (row - y) * c.width + l - x;
        for (int col = l; col < r; ++col, pixel += 3, ++mask)
            for (unsigned k = 0; k < 3; ++k)
                pixel[k] = static_cast<std::uint8_t>((pixel[k] * (255u - *mask) + ink[k] * *mask + 127u) / 255u);
    }
}
constexpr std::uint8_t PixelFallbackKind(bool bold, int glyphWidth)
{
    return static_cast<std::uint8_t>(1u | (bold ? 2u : 0u) | (glyphWidth == 16 ? 4u : 0u));
}

GlyphKey MakeOutlineKey(const Cell& c)
{
    return GlyphKey{reinterpret_cast<std::uintptr_t>(c.glyph.face), static_cast<std::uint32_t>(c.glyph.id),
                    static_cast<std::uint16_t>(c.height), 0u};
}

GlyphKey MakePixelKey(mu::pixel::Glyph g, int scaledWidth, int height, bool bold)
{
    return GlyphKey{reinterpret_cast<std::uintptr_t>(g.rows), static_cast<std::uint32_t>(scaledWidth),
                    static_cast<std::uint16_t>(height), PixelFallbackKind(bold, g.width)};
}

bool RectsOverlap(const PositionedGlyph& a, const PositionedGlyph& b)
{
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
}

bool HasAnyOverlap(const std::vector<PositionedGlyph>& glyphs)
{
    for (std::size_t i = 0; i < glyphs.size(); ++i)
    {
        if (glyphs[i].isMark)
            return true;
        for (std::size_t j = 0; j < i; ++j)
            if (RectsOverlap(glyphs[j], glyphs[i]))
                return true;
    }
    return false;
}

void AppendPixelFallback(std::wstring_view part, int originX, LabelFont font, Region region,
                         std::vector<mu::pixel::PositionedGlyph>& scratch, std::vector<PositionedGlyph>& out)
{
    mu::pixel::LayoutGlyphs(mu::pixel::GameAtlas(), region, part, font.height, scratch);
    for (const auto& pg : scratch)
    {
        if (pg.width <= 0 || font.height <= 0 || !pg.glyph.rows)
            continue;
        out.push_back(PositionedGlyph{MakePixelKey(pg.glyph, pg.width, font.height, font.bold), originX + pg.x, 0,
                                      pg.width, font.height, pg.glyph.mark});
    }
}
}
bool HasOutline(char32_t cp, bool bold, Region region)
{
    return select(cp, bold, region).face != nullptr;
}
int MeasureLabel(std::wstring_view text, LabelFont font)
{
    font.height       = std::clamp(font.height, 1, MaxCell);
    const auto region = mu::pixel::ActiveRegion();
    if (noOutlines(font.bold, region))
        return mu::pixel::Measure(mu::pixel::GameAtlas(), region, text, font.height);
    const auto b = measure(text, font, region);
    return b.right - b.left;
}
void LayoutLabel(std::wstring_view text, LabelFont font, LabelLayout& outLayout)
{
    font.height          = std::clamp(font.height, 1, MaxCell);
    outLayout.widthPx    = 0;
    outLayout.heightPx   = font.height;
    outLayout.boundsLeft = 0;
    outLayout.hasOverlap = false;
    outLayout.glyphs.clear();
    if (text.empty())
        return;

    const auto region = mu::pixel::ActiveRegion();
    std::vector<mu::pixel::PositionedGlyph> pixelScratch;
    if (noOutlines(font.bold, region))
    {
        outLayout.widthPx = mu::pixel::LayoutGlyphs(mu::pixel::GameAtlas(), region, text, font.height, pixelScratch);
        outLayout.glyphs.reserve(pixelScratch.size());
        for (const auto& pg : pixelScratch)
        {
            if (pg.width <= 0 || !pg.glyph.rows)
                continue;
            outLayout.glyphs.push_back(PositionedGlyph{MakePixelKey(pg.glyph, pg.width, font.height, font.bold), pg.x,
                                                       0, pg.width, font.height, pg.glyph.mark});
        }
        outLayout.hasOverlap = HasAnyOverlap(outLayout.glyphs);
        return;
    }

    const auto bounds = layout(text, font, region, [&](Cell* c, int origin, std::wstring_view fallback) {
        if (!c)
        {
            AppendPixelFallback(fallback, origin, font, region, pixelScratch, outLayout.glyphs);
            return;
        }
        if (c->width <= 0 || c->rows <= 0)
            return;
        const bool isMark = c->advance == 0;
        outLayout.glyphs.push_back(
            PositionedGlyph{MakeOutlineKey(*c), origin + c->left, c->top, c->width, c->rows, isMark});
    });
    for (auto& g : outLayout.glyphs)
        g.x -= bounds.left;
    outLayout.boundsLeft = bounds.left;
    outLayout.widthPx    = bounds.right - bounds.left;
    outLayout.hasOverlap = HasAnyOverlap(outLayout.glyphs);
}
bool RasterizeGlyph(const GlyphKey& key, std::vector<std::uint8_t>& outCoverage, int& outWidth, int& outHeight)
{
    outCoverage.clear();
    outWidth  = 0;
    outHeight = 0;
    if (!key.source || key.height == 0 || key.height > MaxCell)
        return false;

    if (key.kind == 0u)
    {
        const auto* face = reinterpret_cast<const Face*>(key.source);
        if (!face->valid)
            return false;
        Cell& c = cell({face, static_cast<int>(key.id)}, static_cast<int>(key.height));
        if (c.width <= 0 || c.rows <= 0)
            return false;
        rasterize(c);
        outWidth  = c.width;
        outHeight = c.rows;
        outCoverage.assign(c.coverage.begin(), c.coverage.end());
        return true;
    }

    const auto* rows       = reinterpret_cast<const std::uint8_t*>(key.source);
    const bool  bold       = (key.kind & 2u) != 0u;
    const int   glyphWidth = (key.kind & 4u) != 0u ? 16 : 8;
    const int   scaledW    = static_cast<int>(key.id);
    if (!mu::pixel::RasterizeGlyph({rows, glyphWidth, 0, false}, scaledW, key.height, bold, outCoverage))
        return false;
    outWidth  = scaledW;
    outHeight = key.height;
    return true;
}
LabelFont FitLabel(std::wstring_view text, LabelFont font, int maxWidth, int maxHeight)
{
    const int limit = std::clamp(std::min(font.height, maxHeight), 1, MaxCell);
    if (MeasureLabel(text, {limit, font.bold}) <= maxWidth)
        return {limit, font.bold};
    int lo = 1, hi = limit;
    while (lo < hi)
    {
        const int mid = (lo + hi + 1) / 2;
        if (MeasureLabel(text, {mid, font.bold}) <= maxWidth)
            lo = mid;
        else
            hi = mid - 1;
    }
    return {lo, font.bold};
}
void PaintLabel(std::wstring_view text, LabelFont font, mu::pixel::Surface dst, int x, int y, mu::pixel::Color ink,
                mu::pixel::Color paper)
{
    font.height = std::clamp(font.height, 1, MaxCell);
    if (!dst.data || dst.width <= 0 || dst.height <= 0 || !dst.stride || y >= dst.height ||
        std::int64_t(y) + font.height <= 0)
        return;
    const auto region = mu::pixel::ActiveRegion();
    if (noOutlines(font.bold, region))
    {
        mu::pixel::Paint(mu::pixel::GameAtlas(), region, text, font.height, font.bold, dst, x, y, ink, paper);
        return;
    }
    const auto bounds = measure(text, font, region);
    const int  left = clip(x, dst.width), right = clip(std::int64_t(x) + bounds.right - bounds.left, dst.width);
    if (left >= right)
        return;
    for (int row = clip(y, dst.height); row < clip(std::int64_t(y) + font.height, dst.height); ++row)
    {
        auto* p = dst.data + std::ptrdiff_t(row) * dst.stride + left * 3;
        for (int col = left; col < right; ++col, p += 3)
            std::memcpy(p, paper.data(), 3);
    }
    layout(text, font, region, [&](Cell* c, int origin, std::wstring_view fallback) {
        const std::int64_t ox = std::int64_t(x) + origin - bounds.left;
        if (c)
            draw(*c, dst, ox, y, ink);
        else if (ox < dst.width && ox >= -MaxCell)
            mu::pixel::Paint(mu::pixel::GameAtlas(), region, fallback, font.height, font.bold, dst,
                             static_cast<int>(ox), y, ink, paper);
    });
}
}
