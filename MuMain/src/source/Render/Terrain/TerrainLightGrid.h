// 职责：按行和瓦片组记录精确的脏顶点，支持合并提交范围。
// 入口：Mark、MarkAll、Consume 与 Paint。
// 上游：地图光照、特效及两个交替使用的顶点缓冲。
// 下游：TerrainLighting 与地形 GL 上传。
// 不变量：未提交的离屏修改不得清除；坐标在 256 见方网格周期回绕。
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace Render::Terrain::Lighting
{
// Exact dirty vertices; the two summaries skip clean rows and whole 16-column groups.
// The CPU restore queue and each alternating GPU buffer own a separate instance.
class DirtyGrid
{
public:
    static constexpr int Side = 256, Chunk = 16, Groups = Side / Chunk;

    void MarkAll()
    {
        rows.fill(0xffffu);
        groups.fill(0xffffu);
        bits.fill(0xffffu);
    }

    // One consecutive span in unwrapped world coordinates (both grid axes wrap).
    void Mark(int y, int x, int count)
    {
        if (count <= 0) return;
        y &= Side - 1;
        x &= Side - 1;
        count = std::min(count, Side);
        rows[y / Chunk] |= static_cast<std::uint16_t>(1u << (y % Chunk));
        while (count > 0)
        {
            const int g = x / Chunk, low = x % Chunk;
            const int n = std::min(count, Chunk - low);
            groups[y] |= static_cast<std::uint16_t>(1u << g);
            bits[y * Groups + g] |= static_cast<std::uint16_t>(((1u << n) - 1u) << low);
            count -= n;
            x = (x + n) & (Side - 1);
        }
    }

    // Clears only ranges actually submitted. Invisible GPU data remains pending
    // independently on both buffers, including changes from many frames earlier.
    // Adjacent rows or short gaps can share a single contiguous transfer.
    template<class Visible, class Emit>
    void Consume(Visible visible, Emit emit, int maxGap = 0)
    {
        int first = -1, end = 0;
        auto append = [&](int start, int n) {
            if (first >= 0 && start - end > maxGap)
            {
                emit(first, end - first);
                first = -1;
            }
            if (first < 0) first = start;
            end = start + n;
        };
        for (int band = 0; band < Groups; ++band)
            ConsumeBand(band, visible, append);
        if (first >= 0)
            emit(first, end - first);
    }

private:
    template<class Visible, class Append>
    void ConsumeBand(int band, Visible& visible, Append& append)
    {
        unsigned dirtyRows = rows[band];
        unsigned checked = 0;
        unsigned allowed = 0;
        while (dirtyRows)
        {
            const int rowInBand = std::countr_zero(dirtyRows);
            dirtyRows &= dirtyRows - 1;
            const int y = band * Chunk + rowInBand;
            for (unsigned todo = groups[y] & ~checked; todo; todo &= todo - 1)
            {
                const int group = std::countr_zero(todo);
                checked |= 1u << group;
                if (visible(group, band))
                    allowed |= 1u << group;
            }
            ConsumeRow(y, allowed, append);
            if (!groups[y])
                rows[band] &= static_cast<std::uint16_t>(~(1u << rowInBand));
        }
    }

    template<class Append>
    void ConsumeRow(int y, unsigned allowed, Append& append)
    {
        unsigned pendingGroups = groups[y] & allowed;
        groups[y] &= static_cast<std::uint16_t>(~pendingGroups);
        while (pendingGroups)
        {
            const int group = std::countr_zero(pendingGroups);
            pendingGroups &= pendingGroups - 1;
            auto& mask = bits[y * Groups + group];
            unsigned pendingVertices = mask;
            mask = 0;
            while (pendingVertices)
            {
                const int firstColumn = std::countr_zero(pendingVertices);
                const int count = std::countr_one(pendingVertices >> firstColumn);
                const int start = y * Side + group * Chunk + firstColumn;
                append(start, count);
                pendingVertices &= ~(((1u << count) - 1u) << firstColumn);
            }
        }
    }

    std::array<std::uint16_t, Groups> rows{};
    std::array<std::uint16_t, Side> groups{};
    std::array<std::uint16_t, Side * Groups> bits{};
};

inline constexpr auto AllChunks = [](int, int) { return true; };

enum class Clamp { None, Positive, Unit };

// Row spans are marked only if a value actually changed. Reject square corners
// before taking sqrt; preserve the legacy linear-in-distance attenuation inside.
template<class Mark>
void Paint(float tileX, float tileY, const float rgb[3], int radius,
           float (*buffer)[3], Clamp mode, Mark mark)
{
    if (!buffer || radius <= 0 || radius > DirtyGrid::Side ||
        !std::isfinite(tileX) || !std::isfinite(tileY) ||
        !std::isfinite(rgb[0]) || !std::isfinite(rgb[1]) || !std::isfinite(rgb[2])) return;
    // Avoid a float-to-int overflow on an invalid world position. The grid is periodic.
    if (std::abs(tileX) >= 32768.f) tileX = std::fmod(tileX, float(DirtyGrid::Side));
    if (std::abs(tileY) >= 32768.f) tileY = std::fmod(tileY, float(DirtyGrid::Side));
    const int cx = static_cast<int>(tileX), cy = static_cast<int>(tileY);
    const float r = static_cast<float>(radius), r2 = r * r;
    for (int y = cy - radius; y <= cy + radius; ++y)
    {
        const float dy = tileY - static_cast<float>(y), dy2 = dy * dy;
        int first = cx + radius + 1, last = first - 1;
        for (int x = cx - radius; x <= cx + radius; ++x)
        {
            const float dx = tileX - static_cast<float>(x), d2 = dx * dx + dy2;
            if (d2 >= r2) continue;
            const float weight = (r - std::sqrt(d2)) / r;
            float* color = buffer[(y & 255) * 256 + (x & 255)];
            bool changed = false;
            for (int c = 0; c < 3; ++c)
            {
                float next = color[c] + rgb[c] * weight;
                if (mode != Clamp::None) next = std::max(0.f, next);
                if (mode == Clamp::Unit) next = std::min(1.f, next);
                changed |= next != color[c];
                color[c] = next;
            }
            if (changed)
            {
                first = std::min(first, x);
                last = x;
            }
        }
        if (last >= first) mark(y, first, last - first + 1);
    }
}
}
