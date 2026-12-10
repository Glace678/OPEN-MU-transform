// Owns one successful, thread-affine COM initialization while the caller holds the audio lifecycle lock.
// Positive HRESULTs (including S_FALSE) are successful acquisitions; failures own no COM cleanup.
#pragma once

#include <thread>
#include <type_traits>

namespace Audio
{
class ComInitialization
{
public:
    ComInitialization() = default;
    ComInitialization(const ComInitialization&) = delete;
    ComInitialization& operator=(const ComInitialization&) = delete;

    template<typename Initialize>
    bool Acquire(Initialize initialize)
    {
        const auto thread = std::this_thread::get_id();
        if (owner_ != std::thread::id{})
            return owner_ == thread;
        const auto result = initialize();
        static_assert(std::is_signed_v<decltype(result)>, "HRESULT must be interpreted as a signed result");
        if (result < 0)
            return false;
        owner_ = thread;
        return true;
    }

    template<typename Uninitialize>
    bool Release(Uninitialize uninitialize)
    {
        if (owner_ != std::this_thread::get_id())
            return false;
        owner_ = {};
        uninitialize();
        return true;
    }

private:
    std::thread::id owner_;
};
}
