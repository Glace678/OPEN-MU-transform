#pragma once

// Native Linux probe, linked into one TU per test executable, never into the client.
// GNU ld wraps undefined references from the actual static client, not calls inside the graphics driver.
#include "Render/RHI/RHI.h"
#include <cstddef>
#include <cstdlib>
#include <new>

namespace IRMeter
{
inline thread_local std::size_t uploadedBytes{};
inline thread_local std::size_t heapCalls{};
inline thread_local std::size_t uboUpdates{};
inline thread_local bool counting{};
inline void Allocation(bool success)
{
    if (success && counting)
        ++heapCalls;
}
inline void Begin()
{
    uploadedBytes = 0;
    heapCalls = 0;
    uboUpdates = 0;
    counting = true;
}
inline void End() { counting = false; }
}

// GCC/Clang's Linux ABI encodes size_t as unsigned long (LP64) or unsigned int (ILP32).
#if __SIZEOF_SIZE_T__ == 8
#define IR_APPEND_LINK_NAME "_ZN3RHI12AppendBufferENS_6HandleINS_9BufferTagEEEPKvm"
#define IR_UBO_UPDATE_LINK_NAME "_ZN3RHI18UpdateUniformBlockENS_6HandleINS_9BufferTagEEEPKvm"
#else
#define IR_APPEND_LINK_NAME "_ZN3RHI12AppendBufferENS_6HandleINS_9BufferTagEEEPKvj"
#define IR_UBO_UPDATE_LINK_NAME "_ZN3RHI18UpdateUniformBlockENS_6HandleINS_9BufferTagEEEPKvj"
#endif
extern "C" std::size_t RealRhiAppend(RHI::BufferHandle, const void*, std::size_t) asm("__real_" IR_APPEND_LINK_NAME);
extern "C" std::size_t MeterRhiAppend(RHI::BufferHandle, const void*, std::size_t) asm("__wrap_" IR_APPEND_LINK_NAME);
extern "C" void RealRhiUpdateUniformBlock(RHI::BufferHandle, const void*, std::size_t)
    asm("__real_" IR_UBO_UPDATE_LINK_NAME);
extern "C" void MeterRhiUpdateUniformBlock(RHI::BufferHandle, const void*, std::size_t)
    asm("__wrap_" IR_UBO_UPDATE_LINK_NAME);
#undef IR_APPEND_LINK_NAME
#undef IR_UBO_UPDATE_LINK_NAME

extern "C" std::size_t MeterRhiAppend(RHI::BufferHandle handle, const void* data, std::size_t bytes)
{
    if (IRMeter::counting)
        IRMeter::uploadedBytes += bytes;
    return RealRhiAppend(handle, data, bytes);
}

extern "C" void MeterRhiUpdateUniformBlock(RHI::BufferHandle handle, const void* data, std::size_t bytes)
{
    if (IRMeter::counting)
        ++IRMeter::uboUpdates;
    RealRhiUpdateUniformBlock(handle, data, bytes);
}

extern "C" void* __real_malloc(std::size_t);
extern "C" void* __real_calloc(std::size_t, std::size_t);
extern "C" void* __real_realloc(void*, std::size_t);
extern "C" void* __real_aligned_alloc(std::size_t, std::size_t);
extern "C" int __real_posix_memalign(void**, std::size_t, std::size_t);

extern "C" void* __wrap_malloc(std::size_t bytes)
{
    void* p = __real_malloc(bytes);
    IRMeter::Allocation(p != nullptr);
    return p;
}
extern "C" void* __wrap_calloc(std::size_t count, std::size_t bytes)
{
    void* p = __real_calloc(count, bytes);
    IRMeter::Allocation(p != nullptr);
    return p;
}
extern "C" void* __wrap_realloc(void* old, std::size_t bytes)
{
    void* p = __real_realloc(old, bytes);
    IRMeter::Allocation(p != nullptr);
    return p;
}
extern "C" void* __wrap_aligned_alloc(std::size_t alignment, std::size_t bytes)
{
    void* p = __real_aligned_alloc(alignment, bytes);
    IRMeter::Allocation(p != nullptr);
    return p;
}
extern "C" int __wrap_posix_memalign(void** address, std::size_t alignment, std::size_t bytes)
{
    const int result = __real_posix_memalign(address, alignment, bytes);
    IRMeter::Allocation(result == 0);
    return result;
}

void* operator new(std::size_t bytes)
{
    if (void* p = __wrap_malloc(bytes ? bytes : 1))
        return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t bytes) { return ::operator new(bytes); }
void* operator new(std::size_t bytes, std::align_val_t alignment)
{
    void* result{};
    const auto requested = static_cast<std::size_t>(alignment);
    const auto effective = requested < sizeof(void*) ? sizeof(void*) : requested;
    if (__wrap_posix_memalign(&result, effective, bytes ? bytes : 1) == 0)
        return result;
    throw std::bad_alloc();
}
void* operator new[](std::size_t bytes, std::align_val_t alignment) { return ::operator new(bytes, alignment); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept { std::free(p); }
void operator delete[](void* p, std::align_val_t) noexcept { std::free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { std::free(p); }

namespace IRMeter
{
inline bool VerifyAllocationMeter()
{
    Begin();
    void* (*volatile allocate)(std::size_t) = &std::malloc;
    void* plain = allocate(8);
    void* aligned = ::operator new(32, std::align_val_t{32});
    End();
    const bool works = plain && aligned && heapCalls == 2;
    std::free(plain);
    ::operator delete(aligned, std::align_val_t{32});
    return works;
}
}
