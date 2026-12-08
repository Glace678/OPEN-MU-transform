#include <doctest.h>

#include <SDL3/SDL.h>

#include "Core/Input/KeyState.h"

TEST_CASE("quick keyboard taps survive an event pump until a game frame consumes them")
{
    Core::Input::ClearKeyboardPresses();
    Core::Input::ClearVirtualKeys();
    Core::Input::RecordKeyboardPress(SDL_SCANCODE_I);
    CHECK(Core::Input::IsKeyDown('I'));
    CHECK(Core::Input::IsKeyDown('I'));  // More than one input consumer in a frame.
    Core::Input::ClearKeyboardPresses();
    CHECK_FALSE(Core::Input::IsKeyDown('I'));
}

TEST_CASE("same-pump touch press and release stay visible across an unsampled pump and clear after one sampled frame")
{
    Core::Input::ResetTouchMouseButtons();
    Core::Input::SetTouchMouseButtonDown(VK_RBUTTON, true);
    Core::Input::SetTouchMouseButtonDown(VK_RBUTTON, false);

    // Sampled during the active frame: all consumers see down, then frame end releases.
    CHECK(Core::Input::IsTouchMouseButtonDown(VK_RBUTTON));
    CHECK(Core::Input::IsKeyDown(VK_RBUTTON));
    Core::Input::ClearTouchMousePresses();
    CHECK_FALSE(Core::Input::IsTouchMouseButtonDown(VK_RBUTTON));

    // Unsampled pump before ClearTouchMousePresses promotes to a one-frame grace window.
    Core::Input::SetTouchMouseButtonDown(VK_RBUTTON, true);
    Core::Input::SetTouchMouseButtonDown(VK_RBUTTON, false);
    Core::Input::ClearTouchMousePresses();
    CHECK(Core::Input::IsTouchMouseButtonDown(VK_RBUTTON));
    CHECK(Core::Input::IsKeyDown(VK_RBUTTON));
    Core::Input::ClearTouchMousePresses();
    CHECK_FALSE(Core::Input::IsTouchMouseButtonDown(VK_RBUTTON));

    // Explicit cancellation immediately drops any armed or grace-frame latch.
    Core::Input::SetTouchMouseButtonDown(VK_LBUTTON, true);
    Core::Input::SetTouchMouseButtonDown(VK_LBUTTON, false);
    Core::Input::ClearTouchMousePresses();
    Core::Input::CancelTouchMouseButton(VK_LBUTTON);
    CHECK_FALSE(Core::Input::IsTouchMouseButtonDown(VK_LBUTTON));
}
