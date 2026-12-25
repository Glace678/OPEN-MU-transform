// Link only the real Core/SDL input path: no UI manager, scene, or PCH supplies key queries.
#include "doctest.h"
#include "Core/Input/ImeHost.h"
#include "Core/Input/ImeInput.h"
#include "Core/Input/Input.h"
#include <array>
#include <cstdlib>

namespace
{
struct UserFrame
{
    std::array<int, 256> phases{};
    double nowMs{};
    int statusWrites{};
} frame;

struct IsolatedHost
{
    IsolatedHost()
    {
        frame = {};
        Core::Input::FrameKeySource() = {};
        Input::IME::RegisterHost({});
#ifndef _WIN32
        unsetenv("MU_VIRTUAL_GAMEPAD_FORCE_FOCUS");
#endif
    }
    ~IsolatedHost()
    {
        Core::Input::FrameKeySource() = {};
        Input::IME::RegisterHost({});
#ifndef _WIN32
        unsetenv("MU_VIRTUAL_GAMEPAD_FORCE_FOCUS");
#endif
    }
};
}

TEST_CASE("IME and input can be called without an installed UI")
{
    IsolatedHost reset;
    Input::IME::SetCompositionWindow(12, 20);
    Input::IME::SaveStatus();
    Input::IME::SetStatus(true);
    CHECK_FALSE(Input::IME::CheckStatus(true, Input::IME::RememberSentence));
    Input::IME::RenderStatus();
    auto& input = CInput::Instance();
    input.SetTextEditMode(false);
    CHECK_FALSE(input.IsKeyDown('A'));
    CHECK_FALSE(input.IsKeyHeldDown('A'));
    CHECK(frame.statusWrites == 0);
}

TEST_CASE("Registered frame edges retain physical double clicks and do not generate repeated releases")
{
    IsolatedHost reset;
    Core::Input::FrameKeySource() = {
        [](int key) { return frame.phases.at(key) == 1; }, [](int key) { return frame.phases.at(key) == 2; },
        [](int key) { return frame.phases.at(key) == 0; }, [](int key) { return frame.phases.at(key) == 3; },
        [] { return frame.nowMs; }
    };
    bool down{}, held{}, up{}, twice{}, previous{};
    double lastMs{};
    const Core::Input::MouseButtonEdges edges{down, held, up, twice, previous, lastMs};
    frame.phases.at(5) = 1;
    frame.nowMs = 150;
    Core::Input::AdvanceMouseButton(5, edges, 500);
    CHECK(down);
    CHECK(held);
    CHECK_FALSE(up);
    CHECK_FALSE(twice);
    CHECK(lastMs == 150);
    frame.phases.at(5) = 2;
    Core::Input::AdvanceMouseButton(5, edges, 500);
    CHECK_FALSE(down);
    CHECK_FALSE(held);
    CHECK(up);
    up = false;
    Core::Input::AdvanceMouseButton(5, edges, 500);
    CHECK_FALSE(up);
    frame.phases.at(5) = 1;
    frame.nowMs = 650; // equality at the user's double-click interval is a double click
    Core::Input::AdvanceMouseButton(5, edges, 500);
    CHECK(twice);
    CHECK_FALSE(previous);
    frame.phases.at('A') = 3;
    auto& input = CInput::Instance();
    input.SetTextEditMode(false);
    CHECK(input.IsKeyHeldDown('A'));
    CHECK_FALSE(input.IsKeyDown('A'));
    input.SetTextEditMode(true);
    CHECK_FALSE(input.IsKeyHeldDown('A'));
    input.SetTextEditMode(false);
}

#ifndef _WIN32
TEST_CASE("Unfocused CInput frames ignore button presses and clear held drag and double-click state")
{
    IsolatedHost reset;
    Core::Input::FrameKeySource() = {
        [](int key) { return frame.phases.at(key) == 1; }, [](int key) { return frame.phases.at(key) == 2; },
        [](int key) { return frame.phases.at(key) == 0; }, nullptr, [] { return frame.nowMs; }
    };
    auto& input = CInput::Instance();
    REQUIRE(input.Create(nullptr, 640, 480));
    input.SetLeftHandMode(false);

    // Unfocused frame with pressed mouse buttons must not latch held state or consume presses.
    frame.phases[VK_LBUTTON] = 1;
    frame.phases[VK_RBUTTON] = 1;
    frame.phases[VK_MBUTTON] = 1;
    frame.nowMs = 10;
    input.OverrideCursorPositionForNextUpdate(42, 24);
    input.Update();
    CHECK_FALSE(input.IsLBtnDn());
    CHECK_FALSE(input.IsRBtnDn());
    CHECK_FALSE(input.IsMBtnDn());
    CHECK_FALSE(input.IsLBtnHeldDn());
    CHECK_FALSE(input.IsRBtnHeldDn());
    CHECK_FALSE(input.IsMBtnHeldDn());
    CHECK(input.GetCursorX() == 0);
    CHECK(input.GetCursorY() == 0);
    CHECK(input.GetDX() == 0);
    CHECK(input.GetDY() == 0);

    // Focused press latches held state and double-click history.
    REQUIRE(setenv("MU_VIRTUAL_GAMEPAD_FORCE_FOCUS", "1", 1) == 0);
    frame.nowMs = 100;
    input.OverrideCursorPositionForNextUpdate(30, 40);
    input.Update();
    CHECK(input.IsLBtnHeldDn());
    CHECK(input.IsRBtnHeldDn());
    CHECK(input.IsMBtnHeldDn());
    CHECK(input.GetCursorX() == 30);
    CHECK(input.GetCursorY() == 40);

    // Losing focus clears held drag state, cursor override, and double-click history.
    REQUIRE(unsetenv("MU_VIRTUAL_GAMEPAD_FORCE_FOCUS") == 0);
    frame.nowMs = 150;
    input.OverrideCursorPositionForNextUpdate(99, 88);
    input.Update();
    CHECK_FALSE(input.IsLBtnHeldDn());
    CHECK_FALSE(input.IsRBtnHeldDn());
    CHECK_FALSE(input.IsMBtnHeldDn());
    CHECK(input.GetCursorX() == 0);
    CHECK(input.GetCursorY() == 0);
    CHECK(input.GetDX() == 0);
    CHECK(input.GetDY() == 0);

    // Refocusing within the double-click window must not fire a stale double-click or cursor override.
    REQUIRE(setenv("MU_VIRTUAL_GAMEPAD_FORCE_FOCUS", "1", 1) == 0);
    frame.nowMs = 200;
    input.Update();
    CHECK(input.IsLBtnDn());
    CHECK(input.IsLBtnHeldDn());
    CHECK_FALSE(input.IsLBtnDbl());
    CHECK_FALSE(input.IsRBtnDbl());
    CHECK_FALSE(input.IsMBtnDbl());
    CHECK(input.GetCursorX() != 99);
    CHECK(input.GetCursorY() != 88);
}

TEST_CASE("Actual left-handed CInput frames swap actions but retain per-physical-button history")
{
    IsolatedHost reset;
    REQUIRE(setenv("MU_VIRTUAL_GAMEPAD_FORCE_FOCUS", "1", 1) == 0);
    Core::Input::FrameKeySource() = {
        [](int key) { return frame.phases.at(key) == 1; }, [](int key) { return frame.phases.at(key) == 2; },
        [](int key) { return frame.phases.at(key) == 0; }, nullptr, [] { return frame.nowMs; }
    };
    auto& input = CInput::Instance();
    REQUIRE(input.Create(nullptr, 640, 480));
    input.SetLeftHandMode(true);
    auto update = [&] {
        input.OverrideCursorPositionForNextUpdate(10, 10);
        input.Update();
    };
    frame.phases[VK_LBUTTON] = 1;
    frame.nowMs = 10;
    update();
    CHECK(input.IsRBtnDn());
    CHECK_FALSE(input.IsLBtnDn());
    frame.phases[VK_LBUTTON] = 2;
    frame.phases[VK_RBUTTON] = 1;
    frame.nowMs = 100;
    update();
    CHECK(input.IsRBtnUp());
    CHECK(input.IsLBtnDn());
    CHECK_FALSE(input.IsLBtnDbl());
    frame.phases[VK_LBUTTON] = 1;
    frame.phases[VK_RBUTTON] = 0;
    frame.nowMs = 510;
    update();
    CHECK(input.IsRBtnDbl());
    CHECK(input.IsLBtnUp());
    input.SetLeftHandMode(false);
}

TEST_CASE("Portable IME reports the SDL IMM shim state only to the registered overlay")
{
    IsolatedHost reset;
    Input::IME::RegisterHost({
        [] { return Input::IME::WindowState{nullptr, 800, 600, 640, 480, false}; },
        [](DWORD sentence, DWORD saved) {
            CHECK(sentence == 0);
            CHECK(saved == 0);
            ++frame.statusWrites;
        }
    });
    Input::IME::SetCompositionWindow(100, 80);
    Input::IME::SaveStatus();
    Input::IME::RenderStatus();
    CHECK(frame.statusWrites == 1);
    Input::IME::RegisterHost({});
    Input::IME::RenderStatus();
    CHECK(frame.statusWrites == 1);
}
#endif
