// 职责：提供单调递增的 64 位 OpenGL 上下文代次计数，避免仅凭指针比较漏检上下文重建。
// 入口：Current、Advance。
// 上游：Winmain 上下文创建/销毁与 RHI_GL::Init/Shutdown。
// 下游：JointRibbonGpu 等按上下文持有 GL 对象名的渲染器。
// 不变量：代次严格单调递增，永不回绕为 0。
#pragma once

#include <atomic>
#include <cstdint>

namespace MuGL::ContextEpoch
{
inline std::atomic<std::uint64_t>& Counter()
{
    static std::atomic<std::uint64_t> epoch{0};
    return epoch;
}

inline std::uint64_t Current()
{
    return Counter().load(std::memory_order_acquire);
}

inline std::uint64_t Advance()
{
    return Counter().fetch_add(1, std::memory_order_acq_rel) + 1;
}
} // namespace MuGL::ContextEpoch
