#include "doctest.h"

#include "Render/Effects/DepthTestGuard.h"

namespace
{
struct FakeDepthTestState
{
    bool enabled = false;
    int disableCalls = 0;
    int enableCalls = 0;

    void Disable()
    {
        ++disableCalls;
        enabled = false;
    }

    void Enable()
    {
        ++enableCalls;
        enabled = true;
    }
};
}  // namespace

TEST_CASE("test_render_points_depth_guard: disables inside scope and restores when initially enabled")
{
    FakeDepthTestState state{true, 0, 0};

    {
        const Render::Effects::ScopedDisableDepthTest guard(
            state.enabled,
            [&state]() { state.Disable(); },
            [&state]() { state.Enable(); });

        CHECK_FALSE(state.enabled);
        CHECK(state.disableCalls == 1);
        CHECK(state.enableCalls == 0);
    }

    CHECK(state.enabled);
    CHECK(state.disableCalls == 1);
    CHECK(state.enableCalls == 1);
}

TEST_CASE("test_render_points_depth_guard: preserves disabled state and skips restore when initially disabled")
{
    FakeDepthTestState state{false, 0, 0};

    {
        const Render::Effects::ScopedDisableDepthTest guard(
            state.enabled,
            [&state]() { state.Disable(); },
            [&state]() { state.Enable(); });

        CHECK_FALSE(state.enabled);
        CHECK(state.disableCalls == 1);
        CHECK(state.enableCalls == 0);
    }

    CHECK_FALSE(state.enabled);
    CHECK(state.disableCalls == 1);
    CHECK(state.enableCalls == 0);
}
