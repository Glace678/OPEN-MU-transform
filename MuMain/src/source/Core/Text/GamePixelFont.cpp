// 解码 MUF1 位图字体，供无轮廓字体时与数字条使用。
// Atlas::open 校验目录边界，find 选择语区或替代字形。
// Measure 与 Paint 共用布局循环，不能让测量和显示的宽度分叉。
// 输入可以是 UTF-16 或 UTF-32；组合标记不推进基线。
// 只缓存栅格后的单字，降采样保留细笔画的覆盖率。
#include "Core/Text/GamePixelFont.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <vector>

namespace mu::pixel
{
namespace
{
std::uint32_t u32(const std::uint8_t* p)
{
    const auto low = std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8);
    const auto high = std::uint32_t(p[2]) | (std::uint32_t(p[3]) << 8);
    return low | (high << 16);
}
bool invisible(std::uint32_t c)
{
    return c < 32 || (c >= 0x7f && c < 0xa0) || c == 0x200b || c == 0x200c || c == 0x200d || c == 0xfeff ||
           (c >= 0xfe00 && c <= 0xfe0f) || (c >= 0xe0100 && c <= 0xe01ef);
}
// Accept both native UTF-32 wchar_t and the UTF-16 text network/Win32 paths deliver.
std::uint32_t next(std::wstring_view s, std::size_t& i)
{
    auto cp = static_cast<std::uint32_t>(s[i++]);
    if (cp >= 0xd800 && cp <= 0xdbff && i < s.size())
    {
        auto low = static_cast<std::uint32_t>(s[i]);
        if (low >= 0xdc00 && low <= 0xdfff)
        {
            ++i;
            return 0x10000 + ((cp - 0xd800) << 10) + low - 0xdc00;
        }
    }
    return cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff) ? 0xfffd : cp;
}
int px(std::int64_t units, int height)
{
    return static_cast<int>(std::clamp<std::int64_t>((units * height + 8) / 16, 0, 0x3fffffff));
}
template <class F> int layout(const Atlas& a, Region r, std::wstring_view s, int height, F emit)
{
    std::int64_t pen = 0;
    for (std::size_t i = 0; i < s.size();)
    {
        const auto cp = next(s, i);
        if (cp == '\t')
        {
            pen = ((pen / 32) + 1) * 32;
            continue;
        }
        if (invisible(cp))
            continue;
        const auto g = a.find(cp, r);
        if (!g.rows)
            continue;
        const auto left = (std::max)(std::int64_t(0), pen - g.back);
        const int  x0 = px(left, height), x1 = px(left + g.width, height);
        emit(g, x0, (std::max)(1, x1 - x0));
        if (!g.mark)
            pen += g.width;
    }
    return px(pen, height);
}
bool bit(Glyph g, int x, int y)
{
    return (g.rows[y * (g.width / 8) + x / 8] & (128 >> (x % 8))) != 0;
}
std::uint8_t sample(Glyph g, int dx, int dy, int w, int h)
{
    // Larger cells stay deliberately square. Below the design size, area sampling
    // preserves a fraction of a thin Han stroke instead of dropping the whole row.
    if (w >= g.width && h >= 16)
        return bit(g, ((2 * dx + 1) * g.width) / (2 * w), ((2 * dy + 1) * 16) / (2 * h)) ? 255 : 0;
    int x0 = dx * g.width, x1 = x0 + g.width, y0 = dy * 16, y1 = y0 + 16, area = 0;
    for (int sy = y0 / h; sy <= (y1 - 1) / h; ++sy)
    {
        int cy = (std::min)(y1, (sy + 1) * h) - (std::max)(y0, sy * h);
        for (int sx = x0 / w; sx <= (x1 - 1) / w; ++sx)
        {
            if (bit(g, sx, sy))
                area += cy * ((std::min)(x1, (sx + 1) * w) - (std::max)(x0, sx * w));
        }
    }
    return static_cast<std::uint8_t>((area * 255 + 8 * g.width) / (16 * g.width));
}
std::uint32_t splitMix32(std::uint32_t value) noexcept
{
    value += 0x9e3779b9u;
    value = (value ^ (value >> 16)) * 0x85ebca6bu;
    value = (value ^ (value >> 13)) * 0xc2b2ae35u;
    return value ^ (value >> 16);
}
struct Cell
{
    const std::uint8_t*       glyph{};
    int                       w{}, h{};
    bool                      bold{};
    std::uint64_t             lastUsedTick{};
    std::vector<std::uint8_t> alpha;
};
struct RasterCache
{
    std::array<std::array<Cell, detail::kRasterCacheWays>, detail::kRasterCacheSets> sets{};
    std::uint64_t                                                                    tick{};
};
void fillGlyphAlpha(Glyph g, int widthPx, int heightPx, bool bold, std::vector<std::uint8_t>& alpha)
{
    alpha.resize(static_cast<std::size_t>(widthPx) * static_cast<std::size_t>(heightPx));
    const int shoulderWeight = g.width == 16 ? 105 : 155;
    for (int y = 0; y < heightPx; ++y)
    {
        int preceding = 0;
        for (int x = 0; x < widthPx; ++x)
        {
            const int sampleAlpha = sample(g, x, y, widthPx, heightPx);
            // A light one-pixel shoulder, not a second entire glyph (dense CJK counters stay open).
            const int shoulderAlpha = preceding * shoulderWeight / 255;
            const int outputAlpha   = bold ? (std::max)(sampleAlpha, shoulderAlpha) : sampleAlpha;
            alpha[static_cast<std::size_t>(y) * static_cast<std::size_t>(widthPx) + static_cast<std::size_t>(x)] =
                static_cast<std::uint8_t>(outputAlpha);
            preceding = sampleAlpha;
        }
    }
}
const Cell& raster(Glyph g, int widthPx, int heightPx, bool bold)
{
    // 128-set x 4-way LRU cache, per rendering thread. Bound both slot count and maximum
    // cell size; never retain a composited sentence, dynamic player text or server strings.
    if (!g.rows || g.width <= 0 || widthPx <= 0 || heightPx <= 0)
    {
        static const Cell emptyCell{};
        return emptyCell;
    }
    static thread_local RasterCache cache;
    const std::size_t               setIndex = detail::RasterCacheSet(g.rows, widthPx, heightPx, bold);
    auto&                           set      = cache.sets[setIndex];
    Cell*                           victim   = &set[0];
    for (auto& slot : set)
    {
        if (slot.glyph == g.rows && slot.w == widthPx && slot.h == heightPx && slot.bold == bold)
        {
            slot.lastUsedTick = ++cache.tick;
            return slot;
        }
        if (slot.lastUsedTick < victim->lastUsedTick)
            victim = &slot;
    }
    // Reuse victim->alpha capacity in place instead of replacing the vector on every miss.
    Cell& out        = *victim;
    out.glyph        = g.rows;
    out.w            = widthPx;
    out.h            = heightPx;
    out.bold         = bold;
    out.lastUsedTick = ++cache.tick;
    fillGlyphAlpha(g, widthPx, heightPx, bold, out.alpha);
    return out;
}
}  // namespace

namespace detail
{
std::size_t RasterCacheSet(const std::uint8_t* rows, int widthPx, int heightPx, bool bold) noexcept
{
    const auto          ptr64   = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(rows));
    const auto          ptrLow  = static_cast<std::uint32_t>(ptr64);
    const auto          ptrHigh = static_cast<std::uint32_t>(ptr64 >> 32);
    const std::uint32_t style =
        static_cast<std::uint32_t>(widthPx) * 31u + static_cast<std::uint32_t>(heightPx) * 97u +
        static_cast<std::uint32_t>(bold) * 17u;
    const std::uint32_t mixed = splitMix32(splitMix32(ptrLow ^ splitMix32(ptrHigh)) ^ style);
    return static_cast<std::size_t>(mixed & (kRasterCacheSets - 1));
}
}  // namespace detail

bool Atlas::open(std::span<const std::uint8_t> bytes)
{
    *this = Atlas{};
    if (bytes.size() < 20 || std::memcmp(bytes.data(), "MUF1", 4) != 0)
        return false;
    const auto*       data     = bytes.data();
    std::size_t       off      = 20;
    const std::size_t poolSize = u32(data + 16);
    for (unsigned t = 0; t < 3; ++t)
    {
        counts[t] = u32(data + 4 + 4 * t);
        if (counts[t] > (bytes.size() - off) / 8)
            return false;
        directories[t] = data + off;
        off += counts[t] * 8;
    }
    if (!counts[0] || poolSize > bytes.size() - off)
        return false;
    for (unsigned t = 0; t < 3; ++t)
    {
        std::uint32_t prev = 0;
        for (std::size_t i = 0; i < counts[t]; ++i)
        {
            const auto* p  = directories[t] + i * 8;
            auto        cp = u32(p), d = u32(p + 4), offset = d & 0xffffff;
            if ((i && cp <= prev) || cp > 0x10ffff || offset > poolSize ||
                (d & 0x1000000 ? 32u : 16u) > poolSize - offset)
                return false;
            prev = cp;
        }
    }
    pool = data + off;
    if (!lookup(0xfffd, 0).rows)
    {
        pool = nullptr;
        return false;
    }
    return true;
}
Glyph Atlas::lookup(std::uint32_t cp, unsigned t) const
{
    std::size_t lo = 0, hi = counts[t];
    while (lo < hi)
    {
        const auto m = lo + (hi - lo) / 2;
        if (u32(directories[t] + m * 8) < cp)
            lo = m + 1;
        else
            hi = m;
    }
    if (lo == counts[t] || u32(directories[t] + lo * 8) != cp)
        return {};
    const auto d = u32(directories[t] + lo * 8 + 4);
    return {pool + (d & 0xffffff), d & 0x1000000 ? 16 : 8, static_cast<int>((d >> 26) & 31), bool(d & 0x2000000)};
}
bool Atlas::contains(std::uint32_t c, Region r) const
{
    if (!valid())
        return false;
    const bool hasRegionalDirectory = r == Region::Traditional || r == Region::Japanese;
    if (hasRegionalDirectory && lookup(c, static_cast<unsigned>(r)).rows)
        return true;
    return lookup(c, 0).rows != nullptr;
}
Glyph Atlas::find(std::uint32_t c, Region r) const
{
    if (!valid())
        return {};
    if ((r == Region::Traditional || r == Region::Japanese))
        if (auto g = lookup(c, static_cast<unsigned>(r)); g.rows)
            return g;
    if (auto g = lookup(c, 0); g.rows)
        return g;
    return lookup(0xfffd, 0);
}
void ApplyDigitStrip(const Atlas& atlas, std::span<std::uint8_t> rgba, int width, int height)
{
    if (!atlas.valid() || width != 256 || height < 32 || rgba.size() / 4 / std::size_t(width) < 16)
        return;
    for (int digit = 0; digit < 10; ++digit)
    {
        auto g = atlas.find('0' + digit, Region::Common);
        if (!g.rows || g.width != 8)
            continue;
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x)
            {
                auto*     out = rgba.data() + 4 * (y * width + digit * 16 + x);
                const int src = (x - 2) * 8 / 12;
                bool      lit = x >= 2 && x < 14 && bit(g, src, y);
                out[0] = out[1] = out[2] = 255;
                out[3]                   = lit ? 255 : 0;
            }
    }
}
int Measure(const Atlas& a, Region r, std::wstring_view s, int height)
{
    return layout(a, r, s, std::clamp(height, 1, 256), [](Glyph, int, int) {});
}
void Paint(const Atlas& a, Region r, std::wstring_view s, int height, bool bold, Surface dst, int x, int y, Color ink,
           Color paper)
{
    height = std::clamp(height, 1, 256);
    if (!a.valid() || !dst.data || dst.width <= 0 || dst.height <= 0 || !dst.stride)
        return;
    if (y >= dst.height || std::int64_t(y) + height <= 0)
        return;
    const int width = Measure(a, r, s, height);
    auto      clip  = [](std::int64_t n, int end) { return int(std::clamp<std::int64_t>(n, 0, end)); };
    int       top = clip(y, dst.height), bottom = clip(std::int64_t(y) + height, dst.height);
    int       left = clip(x, dst.width), right = clip(std::int64_t(x) + width, dst.width);
    for (int i = top; i < bottom; ++i)
    {
        auto* row = dst.data + std::ptrdiff_t(i) * dst.stride;
        for (int j = left; j < right; ++j)
            std::memcpy(row + std::ptrdiff_t(j) * 3, paper.data(), 3);
    }
    layout(a, r, s, height, [&](Glyph g, int localX, int w) {
        const std::int64_t origin = std::int64_t(x) + localX;
        const int          l = clip(origin, dst.width), rr = clip(origin + w, dst.width);
        if (l >= rr)
            return;
        const auto& cell = raster(g, w, height, bold);
        if (cell.alpha.empty())
            return;
        for (int i = top; i < bottom; ++i)
        {
            auto* row = dst.data + std::ptrdiff_t(i) * dst.stride;
            for (int j = l; j < rr; ++j)
            {
                const auto alpha = cell.alpha[static_cast<std::size_t>(i - y) * w + std::size_t(j - origin)];
                if (!alpha)
                    continue;
                auto* p = row + std::ptrdiff_t(j) * 3;
                for (unsigned k = 0; k < 3; ++k)
                    p[k] = static_cast<std::uint8_t>((p[k] * (255u - alpha) + ink[k] * alpha + 127u) / 255u);
            }
        }
    });
}
}  // namespace mu::pixel
