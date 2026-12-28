// 职责：封装 GPU 刀光上下文代次判定、容量孤立上传与索引缓存失效的纯状态规则。
// 入口：EvaluateContext、NextBufferCapacity、StreamOrphanUpload、UploadGeometry。
// 上游：JointRibbonGpu 与离线契约测试 test_joint_ribbon_mesh。
// 下游：无 OpenGL/SDL 依赖，仅依赖 C++ 标准库。
// 不变量：不同上下文/代次绝不触发跨上下文删除；EBO 上传失败后缓存必须清空。
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Render::Effects::Ribbon
{
struct ContextStamp
{
    const void*   context{};
    const void*   window{};
    std::uint64_t epoch{};
    std::uint32_t standardProgram{};

    bool SameContext(const ContextStamp& other) const
    {
        return context != nullptr && context == other.context && window == other.window && epoch == other.epoch;
    }

    bool Matches(const ContextStamp& other) const
    {
        return SameContext(other) && standardProgram != 0 && standardProgram == other.standardProgram;
    }
};

enum class ContextAction
{
    Keep,
    RebuildSameContext,
    RebuildNewContext,
};

inline ContextAction EvaluateContext(const ContextStamp& bound, const ContextStamp& current)
{
    if (current.Matches(bound))
        return ContextAction::Keep;
    return current.SameContext(bound) ? ContextAction::RebuildSameContext
                                      : ContextAction::RebuildNewContext;
}

inline std::size_t NextBufferCapacity(std::size_t currentCapacity, std::size_t requiredBytes, std::size_t maxBytes)
{
    if (requiredBytes <= currentCapacity)
        return currentCapacity;
    if (requiredBytes > maxBytes / 2)
        return requiredBytes;
    return requiredBytes * 2;
}

template <class Orphan, class SubData>
bool StreamOrphanUpload(std::size_t& capacity, std::size_t bytes, std::size_t maxBytes,
                        Orphan&& orphan, SubData&& subData)
{
    if (bytes > maxBytes)
        return false;
    if (bytes == 0)
        return true;
    const std::size_t nextCapacity = NextBufferCapacity(capacity, bytes, maxBytes);
    if (!orphan(nextCapacity))
    {
        capacity = 0;
        return false;
    }
    capacity = nextCapacity;
    return subData(bytes);
}

template <class UploadVbo, class UploadEbo>
bool UploadGeometry(std::vector<std::uint16_t>& cachedIndices,
                    const std::vector<std::uint16_t>& meshIndices,
                    UploadVbo&& uploadVbo, UploadEbo&& uploadEbo)
{
    if (!uploadVbo())
        return false;
    if (cachedIndices != meshIndices)
    {
        // Invalidate before attempting the EBO upload so any failure never leaves
        // stale indices matching a future upload and skipping the GPU write.
        cachedIndices.clear();
        if (!uploadEbo())
            return false;
        cachedIndices = meshIndices;
    }
    return true;
}
} // namespace Render::Effects::Ribbon
