// Scene-thread transaction for one loading pass. Nested entry cannot own or reset an outer pass.
// Commit keeps legacy readiness and the requested world; an unsuccessful pass rolls them both back.
#pragma once

namespace Scenes::Loading
{
class LoadingSceneAttempt
{
public:
    LoadingSceneAttempt(bool& initialized, int& loadingWorld, int pendingWorld) noexcept
        : loadingWorld_(loadingWorld), previousWorld_(loadingWorld)
    {
        if (initialized)
            return;
        initialized = true;
        rollback_ = &initialized;
        loadingWorld_ = pendingWorld;
    }

    ~LoadingSceneAttempt()
    {
        if (!rollback_)
            return;
        loadingWorld_ = previousWorld_;
        *rollback_ = false;
    }

    LoadingSceneAttempt(const LoadingSceneAttempt&) = delete;
    LoadingSceneAttempt& operator=(const LoadingSceneAttempt&) = delete;

    explicit operator bool() const noexcept { return rollback_ != nullptr; }
    void Commit() noexcept { rollback_ = nullptr; }

private:
    int& loadingWorld_;
    const int previousWorld_;
    bool* rollback_ = nullptr;
};
}
