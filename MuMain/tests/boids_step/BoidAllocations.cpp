// 职责：原生 Release 基准统计当前主线程热循环的常用堆分配入口。
// 不变量：计数开关保留在线程本地，不把别的库的后台任务归入运动运算。
#include <cstddef>

namespace
{
thread_local bool counting{};
thread_local std::size_t allocations{};

void OnAllocation()
{
    if (counting)
        ++allocations;
}
}

std::size_t BoidCountedAllocations() { return allocations; }
void BoidBeginAllocationCount() { allocations = 0; counting = true; }
void BoidEndAllocationCount() { counting = false; }

extern "C"
{
void* __real__Znwm(std::size_t);
void* __real__Znam(std::size_t);
void* __real_malloc(std::size_t);
void* __real_calloc(std::size_t, std::size_t);
void* __real_realloc(void*, std::size_t);
void* __real_aligned_alloc(std::size_t, std::size_t);

void* __wrap__Znwm(std::size_t bytes)
{
    OnAllocation();
    return __real__Znwm(bytes);
}
void* __wrap__Znam(std::size_t bytes)
{
    OnAllocation();
    return __real__Znam(bytes);
}
void* __wrap_malloc(std::size_t bytes)
{
    OnAllocation();
    return __real_malloc(bytes);
}
void* __wrap_calloc(std::size_t count, std::size_t bytes)
{
    OnAllocation();
    return __real_calloc(count, bytes);
}
void* __wrap_realloc(void* memory, std::size_t bytes)
{
    OnAllocation();
    return __real_realloc(memory, bytes);
}
void* __wrap_aligned_alloc(std::size_t alignment, std::size_t bytes)
{
    OnAllocation();
    return __real_aligned_alloc(alignment, bytes);
}
}
