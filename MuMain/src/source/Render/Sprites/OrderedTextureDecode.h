// 职责：将有限窗口内的 CPU 预解码与调用线程上的有序上传重叠。
// 契约：线程只处理自己的槽，解码异常和错误按原请求顺序生效；退出先唤醒再回收所有线程。
#pragma once

#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstddef>
#include <exception>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace Render::Sprites
{
inline constexpr unsigned MaxTextureWorkers = 4;

template<class Pixels> class DecodeWindow
{
    struct Slot
    {
        Pixels pixels{};
        std::exception_ptr error;
        bool ready = false;
    };

    std::mutex mutex;
    std::condition_variable changed;
    std::vector<std::thread> threads;
    std::array<Slot, MaxTextureWorkers> slots;
    std::size_t next = 0, consumed = 0, count;
    unsigned limit;
    bool stopping = false;

    bool Claim(std::size_t& index)
    {
        std::unique_lock guard(mutex);
        changed.wait(guard, [&] { return stopping || next == count || next - consumed < limit; });
        if (stopping || next == count)
            return false;
        index = next++;
        return true;
    }

    template<class Decode> void Worker(Decode& decode)
    {
        std::size_t i;
        while (Claim(i))
        {
            Slot result;
            try { result.pixels = decode(i); }
            catch (...) { result.error = std::current_exception(); }
            result.ready = true;
            {
                std::lock_guard guard(mutex);
                slots[i % limit] = std::move(result);
            }
            changed.notify_all();
        }
    }

public:
    DecodeWindow(std::size_t total, unsigned workers) : count(total), limit(workers) {}

    ~DecodeWindow()
    {
        {
            std::lock_guard guard(mutex);
            stopping = true;
        }
        changed.notify_all();
        for (auto& thread : threads)
            thread.join();
    }

    template<class Decode> bool Start(Decode& decode)
    {
        threads.reserve(limit);
        try
        {
            for (unsigned i = 0; i < limit; ++i)
                threads.emplace_back([&] { Worker(decode); });
        }
        catch (const std::system_error&)
        {
            // Already started workers can finish all indexes; no worker means caller fallback.
        }
        return !threads.empty();
    }

    Pixels Take(std::size_t i)
    {
        std::unique_lock guard(mutex);
        auto& entry = slots[i % limit];
        changed.wait(guard, [&] { return entry.ready; });
        auto ready = std::exchange(entry, Slot{});
        ++consumed;
        guard.unlock();
        changed.notify_all();
        if (ready.error)
            std::rethrow_exception(ready.error);
        return std::move(ready.pixels);
    }
};

template<class Pixels, class Decode, class Upload>
std::size_t DecodeInOrder(std::size_t count, unsigned workers, Decode decode, Upload upload)
{
    const auto available = workers ? workers : std::thread::hardware_concurrency();
    const auto requested = std::clamp(available, 1u, MaxTextureWorkers);
    const auto limit = static_cast<unsigned>(std::min<std::size_t>(requested, count));
    DecodeWindow<Pixels> window(count, limit);
    const bool parallel = limit > 1 && window.Start(decode);
    for (std::size_t i = 0; i < count; ++i)
    {
        auto pixels = parallel ? window.Take(i) : decode(i);
        if (!upload(i, std::move(pixels)))
            return i;
    }
    return count;
}
}
