// 职责：用有界插值与结构张量沿边重制 OZJ/OZT 纹理。
// 入口：RemasterTexture、RestoreAdditiveBlackFromSource。
// 上游：HDAssetCache 与离线烘焙器。
// 下游：TurboJPEG 和原格式编码；不会创建 GL 纹理。
// 不变量：RGB 邻域边界、透明边缘与加色纹理黑色均保留原规则。
#include "TextureHDRemaster.h"

#include "turbojpeg.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdlib>
#include <deque>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>

namespace mu::hd
{
namespace
{
using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;
constexpr int MaxDimension = 4096;
constexpr std::size_t MaxFile = 4u * MaxDimension * MaxDimension + 1024 * 1024;

struct Image
{
    int width = 0;
    int height = 0;
    int channels = 0;
    Bytes pixels;
};

std::size_t Offset(int x, int y, int width, int channels)
{
    return (static_cast<std::size_t>(y) * width + x) * channels;
}

int Read16(std::span<const Byte> in, std::size_t offset)
{
    return in[offset] | (in[offset + 1] << 8);
}

bool ValidSize(int w, int h)
{
    return w > 0 && h > 0 && w <= MaxDimension && h <= MaxDimension;
}

std::string_view Suffix(std::string_view relative)
{
    const auto dot = relative.find_last_of('.');
    return dot == std::string_view::npos ? std::string_view{} : relative.substr(dot);
}

bool ExtensionIs(std::string_view suffix, std::string_view lower)
{
    if (suffix.size() != lower.size())
        return false;
    for (std::size_t i = 0; i < lower.size(); ++i)
    {
        const char c = suffix[i] >= 'A' && suffix[i] <= 'Z' ? static_cast<char>(suffix[i] + 'a' - 'A') : suffix[i];
        if (c != lower[i])
            return false;
    }
    return true;
}

struct Turbo
{
    explicit Turbo(tjhandle raw) : handle(raw) {}
    Turbo(const Turbo&) = delete;
    Turbo& operator=(const Turbo&) = delete;
    ~Turbo()
    {
        if (handle)
            tjDestroy(handle);
    }
    tjhandle handle;
};

Image DecodeJpeg(std::span<const Byte> src)
{
    if (src.size() <= 26 || src[24] != 0xff || src[25] != 0xd8 || src[26] != 0xff)
        throw std::runtime_error("OZJ JPEG must start at byte 24");
    const Turbo tj(tjInitDecompress());
    const auto len = static_cast<unsigned long>(src.size() - 24);
    int w = 0, h = 0, sampling = 0, space = 0;
    if (!tj.handle || tjDecompressHeader3(tj.handle, src.data() + 24, len, &w, &h, &sampling, &space) != 0
        || !ValidSize(w, h) || (space != TJCS_RGB && space != TJCS_YCbCr && space != TJCS_GRAY))
        throw std::runtime_error("invalid or over-budget RGB OZJ dimensions or color space");
    Image decoded{w, h, 3, Bytes(Offset(0, h, w, 3))};
    if (tjDecompress2(tj.handle, src.data() + 24, len, decoded.pixels.data(), w, 0, h, TJPF_RGB, TJFLAG_FASTDCT) != 0)
        throw std::runtime_error("truncated or invalid OZJ JPEG payload");
    return decoded;
}

Image DecodeTga(std::span<const Byte> src)
{
    if (src.size() < 22 || src[4] != 0 || src[5] != 0 || (src[6] != 0 && src[6] != 2)
        || src[7] || src[8] || src[9] || src[10] || src[11] || src[20] != 32 || (src[21] != 0 && src[21] != 8))
        throw std::runtime_error("OZT must be raw bottom-left 32-bit BGRA without ID or color map");
    const int w = Read16(src, 16), h = Read16(src, 18);
    if (!ValidSize(w, h))
        throw std::runtime_error("invalid or over-budget OZT dimensions");
    const auto expected = 22 + Offset(0, h, w, 4);
    constexpr std::string_view footer("TRUEVISION-XFILE.\0", 18);
    if (src.size() != expected &&
        (src.size() < expected + 26 ||
         !std::equal(footer.begin(), footer.end(), src.end() - footer.size())))
        throw std::runtime_error("wrong OZT pixel payload length");
    Image decoded{w, h, 4, Bytes(expected - 22)};
    for (int y = 0; y < h; ++y)
    {
        const Byte* srcRow = src.data() + 22 + Offset(0, h - 1 - y, w, 4);
        Byte* dst = decoded.pixels.data() + Offset(0, y, w, 4);
        for (int x = 0; x < w; ++x, srcRow += 4, dst += 4)
        {
            dst[0] = srcRow[2]; dst[1] = srcRow[1]; dst[2] = srcRow[0]; dst[3] = srcRow[3];
        }
    }
    return decoded;
}

bool NeutralDark(const Byte* c, int peak)
{
    const auto lo = std::min({c[0], c[1], c[2]});
    const auto hi = std::max({c[0], c[1], c[2]});
    return hi <= peak && hi - lo <= 3;
}

bool SeedBlack(const Byte* c)
{
    return std::max({c[0], c[1], c[2]}) <= 1;
}

void CleanBlack(std::span<Byte> rgb, int width, int height, int threshold)
{
    if (!ValidSize(width, height) || rgb.size() != Offset(0, height, width, 3))
        return;
    // Queue only nonzero dark pixels. Exact-flat black areas require neither
    // frontier allocations nor per-pixel BFS storage on every HD load.
    const int n = width * height;
    constexpr std::array<int, 4> dx{1, 0, -1, 0};
    constexpr std::array<int, 4> dy{0, 1, 0, -1};
    std::deque<int> queue;
    for (int i = 0; i < n; ++i)
    {
        Byte* c = rgb.data() + 3 * i;
        if (!NeutralDark(c, threshold) || !(c[0] || c[1] || c[2]))
            continue;
        const int x = i % width, y = i / width;
        bool seeded = SeedBlack(c);
        for (std::size_t d = 0; d < dx.size() && !seeded; ++d)
        {
            const int nx = x + dx[d], ny = y + dy[d];
            if (nx >= 0 && nx < width && ny >= 0 && ny < height)
                seeded = SeedBlack(rgb.data() + Offset(nx, ny, width, 3));
        }
        if (seeded)
        {
            queue.push_back(i);
            c[0] = c[1] = c[2] = 0;
        }
    }
    while (!queue.empty())
    {
        const int i = queue.front();
        queue.pop_front();
        const int x = i % width, y = i / width;
        for (std::size_t d = 0; d < dx.size(); ++d)
        {
            const int nx = x + dx[d], ny = y + dy[d];
            if (nx < 0 || nx >= width || ny < 0 || ny >= height)
                continue;
            Byte* v = rgb.data() + Offset(nx, ny, width, 3);
            if ((v[0] || v[1] || v[2]) && NeutralDark(v, threshold))
            {
                queue.push_back(ny * width + nx);
                v[0] = v[1] = v[2] = 0;
            }
        }
    }
}

void Deblock(Image& im)
{
    // Analyze both sides of each 8×8 line; align RGB changes and avoid true
    // chromatic/contrast edges and additive-black neighborhoods.
    const auto native = im.pixels;
    for (const bool row : {false, true})
    {
        const int outer = row ? im.height : im.width;
        const int inner = row ? im.width : im.height;
        const int stride = row ? im.width * 3 : 3;
        for (int k = 8; k + 1 < outer; k += 8)
        {
            for (int j = 0; j < inner; ++j)
            {
                const auto index = Offset(row ? j : k, row ? k : j, im.width, 3);
                const Byte* c = native.data() + index;
                const Byte* a = c - 2 * stride;
                const Byte* b = c - stride;
                const Byte* d = c + stride;
                if (NeutralDark(b, 6) || NeutralDark(c, 6))
                    continue;
                int gap = 0, roughness = 0;
                for (int channel = 0; channel < 3; ++channel)
                {
                    gap = std::max(gap, std::abs(c[channel] - b[channel]));
                    roughness = std::max({roughness, std::abs(b[channel] - a[channel]),
                                           std::abs(d[channel] - c[channel])});
                }
                if (gap < 2 || gap > 12 || roughness > 3)
                    continue;
                for (int channel = 0; channel < 3; ++channel)
                {
                    const int diff = c[channel] - b[channel];
                    const int delta = (diff < 0 ? -1 : 1) * ((std::abs(diff) + 2) / 4);
                    im.pixels[index - stride + channel] = static_cast<Byte>(b[channel] + delta);
                    im.pixels[index + channel] = static_cast<Byte>(c[channel] - delta);
                }
            }
        }
    }
}

struct Axis
{
    int a, b, factor;
};

std::vector<Axis> Coordinates(int source, int scale)
{
    std::vector<Axis> coordinates(static_cast<std::size_t>(source) * scale);
    for (int i = 0; i < source * scale; ++i)
    {
        const int numer = 2 * i + 1 - scale;
        const int den = 2 * scale;
        const int a = numer < 0 ? -1 : numer / den;
        coordinates[i] = {std::clamp(a, 0, source - 1), std::clamp(a + 1, 0, source - 1), numer - a * den};
    }
    return coordinates;
}

// Compute a coarse oriented structure tensor on the source grid. The signed
// integer key chooses a diagonal along the structure's tangent; its magnitude
// controls how much bounded piecewise-linear interpolation replaces bilinear.
struct SignalGradient
{
    int x;
    int y;
};

SignalGradient Gradient(const Bytes& signal, int x, int y, int width, int height, int stride, int channel)
{
    const auto right = Offset(std::min(x + 1, width - 1), y, width, stride);
    const auto left = Offset(std::max(x - 1, 0), y, width, stride);
    const auto below = Offset(x, std::min(y + 1, height - 1), width, stride);
    const auto above = Offset(x, std::max(y - 1, 0), width, stride);
    return {signal[right + channel] - signal[left + channel],
            signal[below + channel] - signal[above + channel]};
}

template <bool rgba>
std::int8_t TensorDiagonal(const Image& im, const Bytes& luminance, int x, int y)
{
    constexpr int minEdgeEnergy = 256;
    constexpr int maxDiagonalInfluence = 7;
    constexpr int directionalScale = 16;
    constexpr int alphaChannel = 3;
    int xx = 0;
    int yy = 0;
    int xy = 0;
    for (int dy = 0; dy < 2; ++dy)
    {
        for (int dx = 0; dx < 2; ++dx)
        {
            const auto signal = Gradient(luminance, x + dx, y + dy, im.width, im.height, 1, 0);
            SignalGradient alpha{};
            if constexpr (rgba)
                alpha = Gradient(im.pixels, x + dx, y + dy, im.width, im.height, 4, alphaChannel);
            xx += signal.x * signal.x + alpha.x * alpha.x;
            yy += signal.y * signal.y + alpha.y * alpha.y;
            xy += signal.x * signal.y + alpha.x * alpha.y;
        }
    }
    const int energy = xx + yy;
    if (energy < minEdgeEnergy)
        return 0;
    const int influence = std::min(maxDiagonalInfluence, directionalScale * std::abs(xy) / energy);
    return static_cast<std::int8_t>(xy > 0 ? -influence : influence);
}

enum class SignalChannels { Rgb, Rgba };

template <SignalChannels mode>
std::vector<std::int8_t> Diagonals(const Image& im)
{
    constexpr int redLumaWeight = 77;
    constexpr int greenLumaWeight = 150;
    constexpr int blueLumaWeight = 29;
    constexpr int lumaRounding = 128;
    constexpr int channelMax = 255;
    constexpr bool rgba = mode == SignalChannels::Rgba;
    const int pixelStride = rgba ? 4 : 3;

    Bytes signal(static_cast<std::size_t>(im.width) * im.height);
    for (std::size_t i = 0; i < signal.size(); ++i)
    {
        const auto* pixel = im.pixels.data() + i * pixelStride;
        const int weighted = redLumaWeight * pixel[0] + greenLumaWeight * pixel[1] + blueLumaWeight * pixel[2];
        const int luma = (weighted + lumaRounding) >> 8;
        signal[i] = static_cast<Byte>(rgba ? (luma * pixel[3] + channelMax / 2) / channelMax : luma);
    }

    std::vector<std::int8_t> diagonals(signal.size(), 0);
    for (int y = 0; y + 1 < im.height; ++y)
        for (int x = 0; x + 1 < im.width; ++x)
            diagonals[Offset(x, y, im.width, 1)] = TensorDiagonal<rgba>(im, signal, x, y);
    return diagonals;
}

std::array<int, 4> InterpolationWeights(int rawX, int rawY, int den, int diagonal, bool steepen = true)
{
    auto curve = [&](int f) {
        if (!steepen || f <= 0 || f >= den)
            return f;
        // Blend 55% cubic smoothstep (3u^2 - 2u^3) with 45% linear to tighten 4x edges without stair-stepping.
        const int num = f * f * (3 * den - 2 * f);
        const int smooth = (num + (den * den) / 2) / (den * den);
        return std::clamp((11 * smooth + 9 * f + 10) / 20, 0, den);
    };
    const int x = curve(rawX), y = curve(rawY);
    const int alpha = std::abs(diagonal);
    std::array<int, 4> weight{(den - x) * (den - y), x * (den - y), (den - x) * y, x * y};
    if (alpha == 0)
    {
        for (int& k : weight)
            k *= 16;
        return weight;
    }
    std::array<int, 4> oriented{};
    if (diagonal > 0)
        oriented = y <= x ? std::array<int, 4>{den - x, x - y, 0, y}
                          : std::array<int, 4>{den - y, 0, y - x, x};
    else
        oriented = x + y <= den ? std::array<int, 4>{den - x - y, x, y, 0}
                                : std::array<int, 4>{0, den - y, den - x, x + y - den};
    for (std::size_t k = 0; k < weight.size(); ++k)
        weight[k] = weight[k] * (16 - alpha) + oriented[k] * den * alpha;
    return weight;
}

template <int Channels>
void SumHorizontalRow(const Byte* row, int width, std::uint16_t* outRow)
{
    constexpr int rgbChannels = 3;
    if (width < 5)
    {
        for (int x = 0; x < width; ++x)
        {
            const std::array<int, 5> xs{std::max(0, x - 2), std::max(0, x - 1), x,
                                        std::min(width - 1, x + 1), std::min(width - 1, x + 2)};
            for (int c = 0; c < rgbChannels; ++c)
            {
                const int sum = row[xs[0] * Channels + c] + row[xs[1] * Channels + c] + row[xs[2] * Channels + c]
                    + row[xs[3] * Channels + c] + row[xs[4] * Channels + c];
                outRow[static_cast<std::size_t>(x) * rgbChannels + c] = static_cast<std::uint16_t>(sum);
            }
        }
        return;
    }

    const auto sumTaps = [&](int x, int x0, int x1, int x2, int x3, int x4) {
        const auto dst = static_cast<std::size_t>(x) * rgbChannels;
        for (int c = 0; c < rgbChannels; ++c)
        {
            const int sum = row[x0 * Channels + c] + row[x1 * Channels + c] + row[x2 * Channels + c]
                + row[x3 * Channels + c] + row[x4 * Channels + c];
            outRow[dst + c] = static_cast<std::uint16_t>(sum);
        }
    };
    sumTaps(0, 0, 0, 0, 1, 2);
    sumTaps(1, 0, 0, 1, 2, 3);
    for (int x = 2; x < width - 2; ++x)
    {
        const auto dst = static_cast<std::size_t>(x) * rgbChannels;
        const Byte* center = row + static_cast<std::size_t>(x) * Channels;
        for (int c = 0; c < rgbChannels; ++c)
        {
            const int sum = center[-2 * Channels + c] + center[-Channels + c] + center[c]
                + center[Channels + c] + center[2 * Channels + c];
            outRow[dst + c] = static_cast<std::uint16_t>(sum);
        }
    }
    sumTaps(width - 2, width - 4, width - 3, width - 2, width - 1, width - 1);
    sumTaps(width - 1, width - 3, width - 2, width - 1, width - 1, width - 1);
}

template <int Channels>
void SharpenRow(const std::array<const std::uint16_t*, 5>& rows, const Byte* minRow, const Byte* maxRow,
                const Byte* maskRow, Byte* outRow, int width)
{
    constexpr int rgbChannels = 3;
    for (int x = 0; x < width; ++x)
    {
        if (maskRow && !maskRow[x])
            continue;
        const auto hOffset = static_cast<std::size_t>(x) * rgbChannels;
        Byte* pixel = outRow + static_cast<std::size_t>(x) * Channels;
        for (int c = 0; c < rgbChannels; ++c)
        {
            const auto hIdx = hOffset + c;
            const int sum25 = rows[0][hIdx] + rows[1][hIdx] + rows[2][hIdx] + rows[3][hIdx] + rows[4][hIdx];
            const int center = pixel[c];
            const int detail = 25 * center - sum25;
            const int sharpened = center + (detail * 3 + (detail >= 0 ? 32 : -32)) / 64;
            pixel[c] = static_cast<Byte>(std::clamp(sharpened, static_cast<int>(minRow[hIdx]),
                                                    static_cast<int>(maxRow[hIdx])));
        }
    }
}

template <int Channels>
void SharpenBounded(Bytes& pixels, const Bytes& minBound, const Bytes& maxBound,
                    int width, int height, const Bytes* mask = nullptr)
{
    if (width <= 0 || height <= 0)
        return;
    // Separable 5x5 box sum stored in a 5-row uint16_t ring buffer (max 5*255=1275).
    // Each row's horizontal sum is computed strictly before that row is sharpened in-place.
    constexpr int ringRows = 5;
    const auto rowSums = static_cast<std::size_t>(width) * 3;
    const auto rowBytes = static_cast<std::size_t>(width) * Channels;
    std::vector<std::uint16_t> ring(static_cast<std::size_t>(ringRows) * rowSums);
    const auto slotPtr = [&](int row) { return ring.data() + static_cast<std::size_t>(row % ringRows) * rowSums; };
    const int preloadRows = std::min(height, 2);
    for (int row = 0; row < preloadRows; ++row)
        SumHorizontalRow<Channels>(pixels.data() + static_cast<std::size_t>(row) * rowBytes, width, slotPtr(row));

    for (int y = 0; y < height; ++y)
    {
        if (y + 2 < height)
        {
            const int nextRow = y + 2;
            SumHorizontalRow<Channels>(pixels.data() + static_cast<std::size_t>(nextRow) * rowBytes,
                                       width, slotPtr(nextRow));
        }
        const std::array<const std::uint16_t*, 5> rows{
            slotPtr(std::max(0, y - 2)), slotPtr(std::max(0, y - 1)), slotPtr(y),
            slotPtr(std::min(height - 1, y + 1)), slotPtr(std::min(height - 1, y + 2))};
        const auto rowOffset = static_cast<std::size_t>(y) * width;
        const Byte* maskRow = mask ? mask->data() + rowOffset : nullptr;
        SharpenRow<Channels>(rows, minBound.data() + rowOffset * 3, maxBound.data() + rowOffset * 3,
                             maskRow, pixels.data() + rowOffset * Channels, width);
    }
}

struct RgbBounds
{
    Bytes low;
    Bytes high;
};

void MeasureRgbPixel(const Image& im, std::span<const Byte> original, int x, int y, RgbBounds& bounds)
{
    constexpr int channels = 3;
    constexpr Byte maxIntensity = 255;
    const auto pixel = Offset(x, y, im.width, channels);
    for (int channel = 0; channel < channels; ++channel)
        bounds.low[pixel + channel] = maxIntensity;

    const int left = std::max(0, x - 1);
    const int right = std::min(im.width - 1, x + 1);
    const int top = std::max(0, y - 1);
    const int bottom = std::min(im.height - 1, y + 1);
    for (int sampleY = top; sampleY <= bottom; ++sampleY)
    {
        for (int sampleX = left; sampleX <= right; ++sampleX)
        {
            const auto sampleOffset = Offset(sampleX, sampleY, im.width, channels);
            for (int channel = 0; channel < channels; ++channel)
            {
                const auto sample = original[sampleOffset + channel];
                bounds.low[pixel + channel] = std::min(bounds.low[pixel + channel], sample);
                bounds.high[pixel + channel] = std::max(bounds.high[pixel + channel], sample);
            }
        }
    }
}

RgbBounds MeasureRgbNeighborhood(const Image& im, std::span<const Byte> original)
{
    RgbBounds bounds{Bytes(im.pixels.size()), Bytes(im.pixels.size())};
    for (int y = 0; y < im.height; ++y)
        for (int x = 0; x < im.width; ++x)
            MeasureRgbPixel(im, original, x, y, bounds);
    return bounds;
}

struct RgbaSample
{
    std::int64_t alpha = 0;
    std::array<std::int64_t, 3> premultiplied{};
    bool allOpaque = true;
};

RgbaSample BlendRgba(const Image& image, const std::array<std::size_t, 4>& taps,
    const std::array<int, 4>& weights, Byte* minimum, Byte* maximum)
{
    constexpr int alphaChannel = 3;
    constexpr Byte opaque = 255;
    RgbaSample output;
    for (std::size_t tap = 0; tap < taps.size(); ++tap)
    {
        const auto* pixel = image.pixels.data() + taps[tap];
        const Byte sourceAlpha = pixel[alphaChannel];
        output.allOpaque = output.allOpaque && (sourceAlpha == opaque);
        const auto alpha = static_cast<std::int64_t>(sourceAlpha) * weights[tap];
        output.alpha += alpha;
        for (int channel = 0; channel < alphaChannel; ++channel)
        {
            output.premultiplied[channel] += static_cast<std::int64_t>(pixel[channel]) * alpha;
            if (sourceAlpha)
            {
                minimum[channel] = std::min(minimum[channel], pixel[channel]);
                maximum[channel] = std::max(maximum[channel], pixel[channel]);
            }
        }
    }
    return output;
}

void UpscaleRgb(const Image& im, std::span<const Byte> original, Image& out, int scale)
{
    const auto x = Coordinates(im.width, scale), y = Coordinates(im.height, scale);
    const auto slopes = Diagonals<SignalChannels::Rgb>(im);
    const int den = 2 * scale, divisor = 16 * den * den;
    const auto bounds = MeasureRgbNeighborhood(im, original);
    Bytes minBound(out.pixels.size()), maxBound(out.pixels.size());
    for (int oy = 0; oy < out.height; ++oy)
    {
        const auto [ya, yb, fy] = y[oy];
        for (int ox = 0; ox < out.width; ++ox)
        {
            const auto [xa, xb, fx] = x[ox];
            const std::array<std::size_t, 4> p{Offset(xa, ya, im.width, 3), Offset(xb, ya, im.width, 3),
                                               Offset(xa, yb, im.width, 3), Offset(xb, yb, im.width, 3)};
            const int diag = xa != xb && ya != yb ? slopes[p[0] / 3] : 0;
            const auto weights = InterpolationWeights(fx, fy, den, diag);
            const auto dst = Offset(ox, oy, out.width, 3);
            bool allBlack = true;
            for (auto tap : p)
                allBlack = allBlack && !(original[tap] | original[tap + 1] | original[tap + 2]);
            for (int c = 0; c < 3; ++c)
            {
                int sum = 0;
                for (std::size_t k = 0; k < p.size(); ++k)
                    sum += im.pixels[p[k] + c] * weights[k];
                minBound[dst + c] = allBlack ? 0 : bounds.low[p[0] + c];
                maxBound[dst + c] = allBlack ? 0 : bounds.high[p[0] + c];
                out.pixels[dst + c] = static_cast<Byte>(std::clamp((sum + divisor / 2) / divisor,
                    static_cast<int>(minBound[dst + c]), static_cast<int>(maxBound[dst + c])));
            }
        }
    }
    SharpenBounded<3>(out.pixels, minBound, maxBound, out.width, out.height);
}

void UpscaleRgba(const Image& im, Image& out, int scale)
{
    const auto x = Coordinates(im.width, scale), y = Coordinates(im.height, scale);
    const auto slopes = Diagonals<SignalChannels::Rgba>(im);
    const int den = 2 * scale, divisor = 16 * den * den;
    const std::size_t totalPixels = static_cast<std::size_t>(out.width) * out.height;
    Bytes minBound(totalPixels * 3, 255), maxBound(totalPixels * 3, 0), opaqueMask(totalPixels, 0);
    for (int oy = 0; oy < out.height; ++oy)
    {
        const auto [ya, yb, fy] = y[oy];
        for (int ox = 0; ox < out.width; ++ox)
        {
            const auto [xa, xb, fx] = x[ox];
            const std::array<std::size_t, 4> p{Offset(xa, ya, im.width, 4), Offset(xb, ya, im.width, 4),
                                               Offset(xa, yb, im.width, 4), Offset(xb, yb, im.width, 4)};
            const int diag = xa != xb && ya != yb ? slopes[p[0] / 4] : 0;
            const auto w = InterpolationWeights(fx, fy, den, diag);
            const std::size_t pixIdx = static_cast<std::size_t>(oy) * out.width + ox;
            const auto dst = pixIdx * 4;
            const auto bound = pixIdx * 3;
            const auto sample = BlendRgba(im, p, w, minBound.data() + bound, maxBound.data() + bound);
            const auto alpha = sample.alpha;
            out.pixels[dst + 3] = static_cast<Byte>((alpha + divisor / 2) / divisor);
            if (!alpha || !out.pixels[dst + 3])
                continue;
            for (int c = 0; c < 3; ++c)
                out.pixels[dst + c] = static_cast<Byte>((sample.premultiplied[c] + alpha / 2) / alpha);
            opaqueMask[pixIdx] = sample.allOpaque ? 1 : 0;
        }
    }
    SharpenBounded<4>(out.pixels, minBound, maxBound, out.width, out.height, &opaqueMask);
}

void ExtendTransparentRGB(Image& im, int radius)
{
    const int w = im.width, h = im.height, n = w * h;
    int visible = 0;
    for (int i = 0; i < n; ++i)
        visible += im.pixels[i * 4 + 3] != 0;
    if (visible == 0 || visible == n)
        return;
    Bytes filled(static_cast<std::size_t>(n), 0);
    std::vector<int> frontier;
    constexpr std::array<int, 8> dx{1, 0, -1, 0, 1, -1, -1, 1};
    constexpr std::array<int, 8> dy{0, 1, 0, -1, 1, 1, -1, -1};
    const auto expand = [&](int i)
    {
        const int x = i % w, y = i / w;
        const Byte* from = im.pixels.data() + i * 4;
        for (std::size_t d = 0; d < dx.size(); ++d)
        {
            const int nx = x + dx[d], ny = y + dy[d];
            if (nx < 0 || nx >= w || ny < 0 || ny >= h)
                continue;
            const int next = ny * w + nx;
            Byte* to = im.pixels.data() + next * 4;
            if (!to[3] && !filled[next])
            {
                filled[next] = 1;
                std::copy_n(from, 3, to);
                frontier.push_back(next);
            }
        }
    };
    for (int i = 0; i < n; ++i)
        if (im.pixels[i * 4 + 3])
            expand(i);
    for (std::size_t first = 0, depth = 1; first < frontier.size() && depth < static_cast<std::size_t>(radius); ++depth)
    {
        const auto last = frontier.size();
        while (first < last)
            expand(frontier[first++]);
    }
}

void EncodeJpeg(const Image& hd, std::span<const Byte> original, Bytes& bytes)
{
    const Turbo tj(tjInitCompress());
    if (!tj.handle)
        throw std::runtime_error("unable to initialize the TurboJPEG encoder");
    Byte* raw = nullptr;
    unsigned long size = 0;
    const auto status = tjCompress2(tj.handle, hd.pixels.data(), hd.width, 0, hd.height, TJPF_RGB,
                                    &raw, &size, TJSAMP_444, 96, 0);
    const std::unique_ptr<Byte, decltype(&tjFree)> jpeg(raw, &tjFree);
    if (status != 0 || !jpeg || size > MaxFile - 24)
        throw std::runtime_error("unable to encode bounded 4:4:4 OZJ JPEG");
    bytes.reserve(24 + size);
    bytes.assign(original.begin(), original.begin() + 24);
    bytes.insert(bytes.end(), jpeg.get(), jpeg.get() + size);
}

void EncodeTga(const Image& hd, std::span<const Byte> original, Bytes& bytes)
{
    bytes.resize(22 + hd.pixels.size());
    std::copy_n(original.begin(), 4, bytes.begin());
    bytes[6] = 2;
    std::copy_n(original.begin() + 12, 4, bytes.begin() + 12);
    bytes[16] = static_cast<Byte>(hd.width);
    bytes[17] = static_cast<Byte>(hd.width >> 8);
    bytes[18] = static_cast<Byte>(hd.height);
    bytes[19] = static_cast<Byte>(hd.height >> 8);
    bytes[20] = 32;
    bytes[21] = 8;
    for (int y = 0; y < hd.height; ++y)
    {
        const Byte* from = hd.pixels.data() + Offset(0, y, hd.width, 4);
        Byte* to = bytes.data() + 22 + Offset(0, hd.height - 1 - y, hd.width, 4);
        for (int x = 0; x < hd.width; ++x, from += 4, to += 4)
        {
            to[0] = from[2]; to[1] = from[1]; to[2] = from[0]; to[3] = from[3];
        }
    }
}

void ApplyBlackMask(const Bytes& black, const Image& native, int scale, std::span<Byte> hdRgb,
    int width, int height)
{
    const auto x = Coordinates(native.width, scale), y = Coordinates(native.height, scale);
    for (int oy = 0; oy < height; ++oy)
    {
        const auto top = Offset(0, y[oy].a, native.width, 1);
        const auto bottom = Offset(0, y[oy].b, native.width, 1);
        for (int ox = 0; ox < width; ++ox)
        {
            const auto a = x[ox].a, b = x[ox].b;
            if (black[top + a] && black[top + b] && black[bottom + a] && black[bottom + b])
            {
                const auto i = Offset(ox, oy, width, 3);
                hdRgb[i] = hdRgb[i + 1] = hdRgb[i + 2] = 0;
            }
        }
    }
}
}

bool RestoreAdditiveBlackFromSource(std::span<const Byte> source, std::span<Byte> hdRgb,
                                   int width, int height) noexcept
{
    try
    {
        if (source.size() > MaxFile || !ValidSize(width, height) || hdRgb.size() != Offset(0, height, width, 3))
            return false;
        Image native = DecodeJpeg(source);
        const int scale = width / native.width;
        if ((scale != 2 && scale != 4) || width != scale * native.width || height != scale * native.height)
            return false;
        Bytes black(static_cast<std::size_t>(native.width) * native.height);
        bool hasBlack = false;
        for (std::size_t p = 0; p < black.size(); ++p)
        {
            black[p] = (native.pixels[3 * p] | native.pixels[3 * p + 1] | native.pixels[3 * p + 2]) == 0;
            hasBlack = hasBlack || black[p] != 0;
        }
        if (!hasBlack)
            return true;
        ApplyBlackMask(black, native, scale, hdRgb, width, height);
        return true;
    }
    catch (const std::exception&)
    {
        return false;
    }
}

void CleanAdditiveBlack(std::span<Byte> rgb, int width, int height) noexcept
{
    try
    {
        CleanBlack(rgb, width, height, 4);
    }
    catch (const std::bad_alloc&)
    {
        // Partial black cleanup is safe if allocation fails.
    }
}

bool RemasterTexture(std::span<const Byte> source, std::string_view relative, int scale, int maxSize,
                     Bytes& out, std::string& error)
{
    error.clear();
    try
    {
        if ((scale != 2 && scale != 4) || maxSize <= 0 || maxSize > MaxDimension || source.size() > MaxFile)
            throw std::runtime_error("invalid scale or texture budget");
        const auto ext = Suffix(relative);
        const bool jpeg = ExtensionIs(ext, ".ozj");
        if (!jpeg && !ExtensionIs(ext, ".ozt"))
            throw std::runtime_error("expected .OZJ or .OZT path");
        Image native = jpeg ? DecodeJpeg(source) : DecodeTga(source);
        const auto peak = std::bit_ceil(static_cast<unsigned>(std::max(native.width, native.height)));
        if (peak > static_cast<unsigned>(maxSize))
            throw std::runtime_error("source padded GPU size exceeds the selected cap");
        while (peak * static_cast<unsigned>(scale) > static_cast<unsigned>(maxSize))
            scale /= 2;
        Bytes encoded;
        if (scale == 1)
            encoded.assign(source.begin(), source.end()); // Also supports in-place ABI callers.
        else
        {
            Image hd{native.width * scale, native.height * scale, native.channels,
                     Bytes(Offset(0, native.height * scale, native.width * scale, native.channels))};
            if (jpeg)
            {
                CleanBlack(native.pixels, native.width, native.height, 3);
                const Bytes protectedOriginal = native.pixels;
                Deblock(native);
                UpscaleRgb(native, protectedOriginal, hd, scale);
                EncodeJpeg(hd, source, encoded);
            }
            else
            {
                // Propagate colors through transparent source texels before
                // interpolation (4 native texels at 2x, 8 at 4x). Premultiplying
                // keeps that invisible bleed from introducing a fringe. Fill
                // straight-alpha output colors as well for GPU bilinear sampling.
                ExtendTransparentRGB(native, scale * 2);
                UpscaleRgba(native, hd, scale);
                ExtendTransparentRGB(hd, scale * 2);
                EncodeTga(hd, source, encoded);
            }
        }
        out = std::move(encoded);
        return true;
    }
    catch (const std::exception& ex)
    {
        out.clear();
        error = ex.what();
        return false;
    }
}
}
