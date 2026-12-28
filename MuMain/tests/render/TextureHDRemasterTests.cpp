#include "Render/Sprites/TextureHDRemaster.h"

#include "turbojpeg.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;

void Require(bool condition, const char* description)
{
    if (!condition)
        throw std::runtime_error(description);
}

void PushPixel(Bytes& source, std::array<Byte, 4> rgba)
{
    source.insert(source.end(), {rgba[2], rgba[1], rgba[0], rgba[3]});
}

Bytes Tga(int w, int h)
{
    Bytes file(22);
    file[0] = 0x2b;
    file[6] = 2;
    file[16] = static_cast<Byte>(w);
    file[17] = static_cast<Byte>(w >> 8);
    file[18] = static_cast<Byte>(h);
    file[19] = static_cast<Byte>(h >> 8);
    file[20] = 32;
    file[21] = 8;
    for (int y = h - 1; y >= 0; --y)
        for (int x = 0; x < w; ++x)
            PushPixel(file, x >= 2 && x <= 4 ? (y < h / 2 ? std::array<Byte, 4>{201, 3, 9, 255}
                                                          : std::array<Byte, 4>{1, 11, 203, 255})
                                            : std::array<Byte, 4>{255, 255, 255, 0});
    return file;
}

std::array<Byte, 4> TgaAt(const Bytes& bytes, int w, int h, int x, int y)
{
    const auto start = 22 + ((h - y - 1) * w + x) * 4;
    return {bytes[start + 2], bytes[start + 1], bytes[start], bytes[start + 3]};
}

Bytes Jpeg(int w, int h)
{
    Bytes rgb(static_cast<std::size_t>(w) * h * 3);
    for (int y = h / 3; y < 2 * h / 3; ++y)
        for (int x = w / 3; x < 2 * w / 3; ++x)
        {
            auto pixel = rgb.begin() + (y * w + x) * 3;
            std::copy_n(std::array<Byte, 3>{230, 91, 21}.begin(), 3, pixel);
        }
    auto encoder = tjInitCompress();
    Require(encoder != nullptr, "TurboJPEG encoder");
    Byte* data = nullptr;
    unsigned long size = 0;
    const auto result = tjCompress2(encoder, rgb.data(), w, 0, h, TJPF_RGB, &data, &size, TJSAMP_420, 90, 0);
    Bytes wrapped(24, 0x37);
    if (data)
    {
        wrapped.insert(wrapped.end(), data, data + size);
        tjFree(data);
    }
    tjDestroy(encoder);
    Require(result == 0, "fixture JPEG encoding");
    return wrapped;
}

void RgbaTests()
{
    const auto original = Tga(11, 7);
    Bytes converted, repeat;
    std::string error;
    Require(mu::hd::RemasterTexture(original, "NPC/Testing.OzT", 4, 4096, converted, error), "OZT succeeds");
    Require(mu::hd::RemasterTexture(original, "NPC/Testing.ozt", 4, 4096, repeat, error) && repeat == converted,
            "OZT deterministic");
    Require(converted.size() == 22 + 44 * 28 * 4 && converted[0] == 0x2b && converted[6] == 2
            && converted[16] == 44 && converted[18] == 28 && converted[20] == 32 && converted[21] == 8,
            "NPOT dimensions keep exact ratio and bottom-left raw wrapper");
    Require(TgaAt(converted, 44, 28, 10, 1) == std::array<Byte, 4>{201, 3, 9, 255}, "top color and alpha");
    Require(TgaAt(converted, 44, 28, 10, 27) == std::array<Byte, 4>{1, 11, 203, 255}, "bottom color and alpha");
    Require(TgaAt(converted, 44, 28, 5, 1) == std::array<Byte, 4>{201, 3, 9, 0}, "alpha-zero edge color extended");
    Require(TgaAt(converted, 44, 28, 25, 1) == std::array<Byte, 4>{201, 3, 9, 0}, "extension across multiple texels");
    Require(TgaAt(converted, 44, 28, 43, 1) == std::array<Byte, 4>{0, 0, 0, 0}, "alpha-zero far field untouched");
    const auto edge = TgaAt(converted, 44, 28, 7, 1);
    Require(edge[0] == 201 && edge[1] == 3 && edge[2] == 9 && edge[3] > 0 && edge[3] < 255,
            "premultiplied interpolation avoids white fringe");
    // Visible RGB cannot overshoot the original local extrema even at
    // the meeting point of differently colored and fully transparent taps.
    for (int y = 0; y < 28; ++y)
    {
        for (int x = 0; x < 44; ++x)
        {
            const auto rgba = TgaAt(converted, 44, 28, x, y);
            if (!rgba[3])
                continue;
            const int sourceX = static_cast<int>(std::floor((x + .5) / 4 - .5));
            const int sourceY = static_cast<int>(std::floor((y + .5) / 4 - .5));
            std::array<int, 3> lo{255, 255, 255}, hi{};
            for (int m = 0; m <= 1; ++m)
                for (int n = 0; n <= 1; ++n)
                {
                    const auto v = TgaAt(original, 11, 7, std::clamp(sourceX + m, 0, 10),
                                          std::clamp(sourceY + n, 0, 6));
                    if (v[3])
                        for (int c = 0; c < 3; ++c)
                        {
                            lo[c] = std::min(lo[c], static_cast<int>(v[c]));
                            hi[c] = std::max(hi[c], static_cast<int>(v[c]));
                        }
                }
            for (int c = 0; c < 3; ++c)
                Require(rgba[c] >= lo[c] && rgba[c] <= hi[c], "RGBA local visible source extrema");
        }
    }
    Bytes capped;
    Require(mu::hd::RemasterTexture(converted, "already.OZT", 4, 64, capped, error) && capped == converted,
            "HD OZT at cap is not wrapped or rewritten a second time");
    Bytes bad = original;
    bad[21] = 0x28;
    Require(!mu::hd::RemasterTexture(bad, "bad.ozt", 2, 4096, converted, error) && converted.empty(),
            "reject top-origin TGA");
    bad = original;
    bad[6] = 10;
    Require(!mu::hd::RemasterTexture(bad, "bad.OZT", 2, 4096, converted, error), "reject RLE TGA");
    Require(!mu::hd::RemasterTexture(std::span(original).first(original.size() - 1), "bad.ozt", 2, 4096, converted, error),
            "reject truncated TGA");
    Require(!mu::hd::RemasterTexture(original, "bad.tga", 2, 4096, converted, error), "reject loose TGA");
    bad = original;
    Require(mu::hd::RemasterTexture(bad, "same.OZT", 4, 16, bad, error) && bad == original,
            "in-place caller remains safe and budget downgrade copies exact original");
    // A distribution may include an original flagless TGA or standard v2
    // footer. If the target can't increase resolution, retain those bytes too.
    bad = original;
    bad[6] = bad[21] = 0;
    bad.insert(bad.end(), 8, 0);
    constexpr std::string_view footer("TRUEVISION-XFILE.\0", 18);
    bad.insert(bad.end(), footer.begin(), footer.end());
    Require(mu::hd::RemasterTexture(bad, "legacy.OZT", 4, 16, capped, error) && capped == bad,
            "legacy input no-op preserves its original wrapper and TGA footer");

}

void JpegTests()
{
    const auto original = Jpeg(33, 61);
    Bytes converted, repeat;
    std::string error;
    Require(mu::hd::RemasterTexture(original, "Monster/sample.OZJ", 2, 4096, converted, error), "OZJ succeeds");
    Require(mu::hd::RemasterTexture(original, "Monster/sample.ozj", 2, 4096, repeat, error) && repeat == converted,
            "OZJ deterministic");
    Require(std::equal(original.begin(), original.begin() + 24, converted.begin()), "OZJ wrapper preserved");
    auto decoder = tjInitDecompress();
    Require(decoder != nullptr, "TurboJPEG decoder");
    int w = 0, h = 0, sampling = -1, space = 0;
    const auto size = static_cast<unsigned long>(converted.size() - 24);
    const auto header = tjDecompressHeader3(decoder, converted.data() + 24, size, &w, &h, &sampling, &space);
    Require(header == 0 && w == 66 && h == 122 && sampling == TJSAMP_444, "native JPEG header, 4:4:4 and exact doubling");
    Bytes decoded(static_cast<std::size_t>(w) * h * 3);
    const auto pixels = tjDecompress2(decoder, converted.data() + 24, size, decoded.data(), w, 0, h, TJPF_RGB, TJFLAG_FASTDCT);
    tjDestroy(decoder);
    Require(pixels == 0, "round-trip HD JPEG load");
    mu::hd::CleanAdditiveBlack(decoded, w, h);
    for (int y = 0; y < 12; ++y)
        for (int x = 0; x < 12; ++x)
        {
            auto pixel = decoded.begin() + (y * w + x) * 3;
            Require(std::all_of(pixel, pixel + 3, [](Byte value) { return value == 0; }), "deep additive background exactly black");
        }
    Bytes capped;
    Require(mu::hd::RemasterTexture(converted, "already.OZJ", 4, 128, capped, error) && capped == converted,
            "HD JPEG at cap is not wrapped or recompressed a second time");
    Require(mu::hd::RemasterTexture(original, "already.OZJ", 4, 64, capped, error) && capped == original,
            "native JPEG no-op preserves its original 4:2:0 stream and wrapper byte-for-byte");
    const auto mid = decoded.begin() + (60 * w + 33) * 3;
    Require(mid[0] >= 220 && mid[1] >= 85 && mid[2] < 35, "bright source region preserved");
    const auto saved = std::array<Byte, 3>{mid[0], mid[1], mid[2]};
    decoded[0] = 41; decoded[1] = 5; decoded[2] = 23; // beyond fallback cutoff and visibly non-neutral
    Require(mu::hd::RestoreAdditiveBlackFromSource(original, decoded, w, h)
            && decoded[0] == 0 && decoded[1] == 0 && decoded[2] == 0, "original source mask restores exact black despite ringing");
    Require(std::equal(saved.begin(), saved.end(), mid), "source mask preserves visible colors");
    Require(!mu::hd::RestoreAdditiveBlackFromSource(original, decoded, w, h - 1), "source mask rejects incompatible output");

    // Same-size (scale == 1) v1 overlays must restore exact black 1-to-1 and still reject mismatches.
    auto sameDecoder = tjInitDecompress();
    Require(sameDecoder != nullptr, "TurboJPEG decoder for scale=1");
    Bytes sameSize(static_cast<std::size_t>(33) * 61 * 3);
    const auto samePixels = tjDecompress2(sameDecoder, original.data() + 24,
                                          static_cast<unsigned long>(original.size() - 24),
                                          sameSize.data(), 33, 0, 61, TJPF_RGB, TJFLAG_FASTDCT);
    tjDestroy(sameDecoder);
    Require(samePixels == 0, "decode original OZJ for scale=1 test");
    const auto sameMidOffset = (30 * 33 + 16) * 3;
    const std::array<Byte, 3> sameMidSaved{sameSize[sameMidOffset], sameSize[sameMidOffset + 1],
                                           sameSize[sameMidOffset + 2]};
    // Find a pure-black source pixel immediately left of a non-black pixel to verify 1-to-1 mapping.
    int edgeBlackX = -1, edgeBlackY = -1;
    for (int y = 0; y < 61 && edgeBlackX < 0; ++y)
    {
        for (int x = 0; x + 1 < 33; ++x)
        {
            const auto i = (y * 33 + x) * 3;
            const auto next = (y * 33 + x + 1) * 3;
            if ((sameSize[i] | sameSize[i + 1] | sameSize[i + 2]) == 0
                && (sameSize[next] | sameSize[next + 1] | sameSize[next + 2]) != 0)
            {
                edgeBlackX = x;
                edgeBlackY = y;
                break;
            }
        }
    }
    Require(edgeBlackX >= 0, "locate exact-black pixel adjacent to non-black pixel");
    sameSize[0] = 41; sameSize[1] = 5; sameSize[2] = 23;
    const auto edgeBlackOffset = (edgeBlackY * 33 + edgeBlackX) * 3;
    sameSize[edgeBlackOffset] = 19; sameSize[edgeBlackOffset + 1] = 7; sameSize[edgeBlackOffset + 2] = 13;
    Require(mu::hd::RestoreAdditiveBlackFromSource(original, sameSize, 33, 61)
            && sameSize[0] == 0 && sameSize[1] == 0 && sameSize[2] == 0
            && sameSize[edgeBlackOffset] == 0 && sameSize[edgeBlackOffset + 1] == 0
            && sameSize[edgeBlackOffset + 2] == 0,
            "scale=1 source mask restores exact black 1-to-1 including pixels adjacent to non-black");
    Require(sameSize[sameMidOffset] == sameMidSaved[0] && sameSize[sameMidOffset + 1] == sameMidSaved[1]
            && sameSize[sameMidOffset + 2] == sameMidSaved[2],
            "scale=1 source mask preserves visible colors");
    Bytes wrongDim(static_cast<std::size_t>(33) * 60 * 3, 12);
    Require(!mu::hd::RestoreAdditiveBlackFromSource(original, wrongDim, 33, 60),
            "scale=1 source mask rejects mismatched height");
    Bytes scale3(static_cast<std::size_t>(99) * 183 * 3, 12);
    Require(!mu::hd::RestoreAdditiveBlackFromSource(original, scale3, 99, 183),
            "source mask rejects unsupported scale=3");
    Bytes scan{0, 0, 0, 3, 2, 4, 4, 4, 4, 7, 7, 7, 4, 4, 4, 4, 0, 0};
    mu::hd::CleanAdditiveBlack(scan, 6, 1);
    Require(scan == Bytes({0, 0, 0, 0, 0, 0, 0, 0, 0, 7, 7, 7, 4, 4, 4, 4, 0, 0}),
            "connected anti-ringing clamp preserves disjoint dark fringe and hue");
    Require(!mu::hd::RemasterTexture(std::span(original).first(30), "bad.ozj", 2, 4096, converted, error), "truncated JPEG fails");
    Require(!mu::hd::RemasterTexture(original, "bad.ozj", 3, 4096, converted, error), "invalid scale fails");

    // Reusing per-thread TurboJPEG handles must stay healthy after decode errors and across threads.
    Bytes afterError;
    Require(mu::hd::RemasterTexture(original, "Monster/after_error.ozj", 2, 4096, afterError, error)
            && afterError == repeat, "thread-local TurboJPEG handle recovers cleanly after decode failure");
    constexpr int workerCount = 4;
    std::array<Bytes, workerCount> workerOutputs;
    std::array<bool, workerCount> workerOk{};
    std::array<std::thread, workerCount> workers;
    for (int i = 0; i < workerCount; ++i)
    {
        workers[i] = std::thread([&, i] {
            std::string threadError;
            Bytes local;
            bool ok = true;
            for (int iter = 0; iter < 3 && ok; ++iter)
            {
                ok = mu::hd::RemasterTexture(original, "Monster/threaded.ozj", 2, 4096, local, threadError)
                    && local == repeat;
            }
            workerOk[i] = ok;
            workerOutputs[i] = std::move(local);
        });
    }
    for (auto& worker : workers)
        worker.join();
    for (int i = 0; i < workerCount; ++i)
        Require(workerOk[i] && workerOutputs[i] == repeat, "multi-threaded OZJ remaster matches deterministic output");

    // Verify bounded unsharp detail enhancement actually steepens an opaque OZT step edge without halo overshoot.
    Bytes step(22);
    step[0] = 0x2b; step[6] = 2; step[16] = 8; step[18] = 8; step[20] = 32; step[21] = 8;
    for (int y = 7; y >= 0; --y)
        for (int x = 0; x < 8; ++x)
            PushPixel(step, x < 4 ? std::array<Byte, 4>{40, 40, 40, 255} : std::array<Byte, 4>{200, 200, 200, 255});
    Bytes stepOut;
    Require(mu::hd::RemasterTexture(step, "Player/ArmorStep.OZT", 4, 4096, stepOut, error), "opaque step OZT succeeds");
    const auto leftEdge  = TgaAt(stepOut, 32, 32, 15, 16)[0];
    const auto rightEdge = TgaAt(stepOut, 32, 32, 16, 16)[0];
    // Plain 4x bilinear at x=15,16 between 40 and 200 is (100, 140) -> gap=40; bounded sharpening must widen the gap while staying in [40, 200].
    Require(leftEdge >= 40 && rightEdge <= 200 && (rightEdge - leftEdge) > 48,
            "bounded sharpening must steepen edge contrast without overshoot");
}

int main()
{
    try
    {
        RgbaTests();
        JpegTests();
        std::cout << "C++ native HD texture wire and visual-preservation fixtures passed\n";
        return 0;
    }
    catch (const std::exception& ex)
    {
        std::cerr << ex.what() << '\n';
        return 1;
    }
}
