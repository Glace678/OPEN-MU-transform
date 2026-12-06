// 职责：将创建期边按求解阶段分组，使四条独立距离运算连续读取。
// 不变量：分组只改变读位置的批次；对共享顶点的写入仍保持原索引顺序。
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace mu::physics
{
struct alignas(16) EdgeBlock
{
    std::array<float, 4> rest{}, cutoffSquared{};
    std::array<std::uint16_t, 4> from{}, to{};
    int used{};
};

struct ClothTopology
{
    std::vector<EdgeBlock> springs, loose;
    std::vector<unsigned> strict;

    static void Append(std::vector<EdgeBlock>& blocks, int from, int to, float length)
    {
        if (blocks.empty() || blocks.back().used == 4) blocks.emplace_back();
        auto& block = blocks.back();
        const int lane = block.used++;
        block.from[lane] = static_cast<std::uint16_t>(from);
        block.to[lane] = static_cast<std::uint16_t>(to);
        block.rest[lane] = length;
        const float cutoff = length + 0.01f;
        block.cutoffSquared[lane] = cutoff * cutoff;
    }
};
}
