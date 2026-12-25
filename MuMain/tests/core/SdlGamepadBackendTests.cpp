#include <doctest.h>

#include "Core/Input/SdlGamepadBackend.h"
#include "Core/Input/GamepadService.h"
#include "Core/Haptics/CombatScore.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <utility>

using namespace Core::Input;

namespace
{
struct RumbleState
{
    std::uint16_t low   = 0;
    std::uint16_t high  = 0;
    int           calls = 0;
    bool          accept = true;
};

bool SDLCALL RecordRumble(void* userdata, Uint16 low, Uint16 high)
{
    auto& state = *static_cast<RumbleState*>(userdata);
    state.low   = low;
    state.high  = high;
    ++state.calls;
    return state.accept;
}

class SdlGamepadSubsystem
{
public:
    SdlGamepadSubsystem() : initialized(SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {}

    ~SdlGamepadSubsystem()
    {
        if (initialized)
            SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    }

    bool initialized = false;
};

class VirtualGamepad
{
public:
    explicit VirtualGamepad(std::string name) : m_name(std::move(name))
    {
        SDL_INIT_INTERFACE(&m_description);
        m_description.type        = SDL_JOYSTICK_TYPE_GAMEPAD;
        m_description.vendor_id   = 0xffff;
        m_description.product_id  = 0x0001;
        m_description.naxes       = SDL_GAMEPAD_AXIS_COUNT;
        m_description.nbuttons    = SDL_GAMEPAD_BUTTON_COUNT;
        m_description.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1u;
        m_description.axis_mask   = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1u;
        m_description.name        = m_name.c_str();
        m_description.userdata    = &rumble;
        m_description.Rumble      = RecordRumble;

        id = SDL_AttachVirtualJoystick(&m_description);
        if (id != 0)
            joystick = SDL_OpenJoystick(id);
    }

    ~VirtualGamepad() { Detach(); }

    void Detach()
    {
        if (joystick != nullptr)
        {
            SDL_CloseJoystick(joystick);
            joystick = nullptr;
        }
        if (id != 0)
        {
            SDL_DetachVirtualJoystick(id);
            id = 0;
        }
    }

    SDL_JoystickID id       = 0;
    SDL_Joystick*  joystick = nullptr;
    RumbleState    rumble;

private:
    std::string             m_name;
    SDL_VirtualJoystickDesc m_description{};
};

SDL_Event GamepadButtonEvent(SDL_JoystickID deviceId)
{
    SDL_Event event{};
    event.type           = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    event.gbutton.which  = deviceId;
    event.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
    return event;
}
}

TEST_CASE("SDL backend handles virtual input active-device switching and disconnect")
{
    SdlGamepadSubsystem subsystem;
    REQUIRE(subsystem.initialized);
    VirtualGamepad first("MuMain SDL backend test one");
    VirtualGamepad second("MuMain SDL backend test two");
    REQUIRE(first.id != 0);
    REQUIRE(second.id != 0);
    REQUIRE(first.joystick != nullptr);
    REQUIRE(second.joystick != nullptr);

    SdlGamepadBackend backend;
    REQUIRE(backend.Initialize());

    backend.HandleEvent(GamepadButtonEvent(second.id));
    REQUIRE(backend.GetActiveDeviceId() == second.id);
    REQUIRE(SDL_SetJoystickVirtualButton(second.joystick, SDL_GAMEPAD_BUTTON_SOUTH, true));
    REQUIRE(SDL_SetJoystickVirtualAxis(second.joystick, SDL_GAMEPAD_AXIS_LEFTX, 16384));
    REQUIRE(SDL_SetJoystickVirtualAxis(second.joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MAX));
    SDL_UpdateJoysticks();

    const GamepadSnapshot snapshot = backend.Poll();
    CHECK(snapshot.connected);
    CHECK(snapshot.buttons[static_cast<std::size_t>(GamepadButton::South)]);
    CHECK(snapshot.leftX == doctest::Approx(0.5f).epsilon(0.001));
    CHECK(snapshot.rightTrigger == doctest::Approx(1.0f));
    CHECK(backend.SupportsRumble());

    backend.Play(1234, 5678, 80);
    SDL_UpdateJoysticks();
    CHECK(second.rumble.calls > 0);
    CHECK(second.rumble.low == 1234);
    CHECK(second.rumble.high == 5678);

    const int secondRumbleCalls = second.rumble.calls;
    backend.HandleEvent(GamepadButtonEvent(first.id));
    CHECK(backend.GetActiveDeviceId() == first.id);
    CHECK(second.rumble.calls > secondRumbleCalls);
    CHECK(second.rumble.low == 0);
    CHECK(second.rumble.high == 0);

    const SDL_JoystickID removedId = first.id;
    first.Detach();
    SDL_Event removed{};
    removed.type          = SDL_EVENT_GAMEPAD_REMOVED;
    removed.gdevice.which = removedId;
    backend.HandleEvent(removed);
    CHECK(backend.GetActiveDeviceId() != removedId);

    backend.HandleEvent(GamepadButtonEvent(second.id));
    CHECK(backend.GetActiveDeviceId() == second.id);
    backend.Shutdown();
    second.Detach();
}

TEST_CASE("Every mapped button trigger and stick activation has input rumble")
{
    SdlGamepadSubsystem subsystem;
    REQUIRE(subsystem.initialized);
    VirtualGamepad gamepad("MuMain complete input rumble test");
    REQUIRE(gamepad.joystick != nullptr);
    auto& service = GamepadService::Instance();
    service.Shutdown();
    REQUIRE(service.Initialize(GamepadSettings{}, Core::Haptics::HapticSettings{}));
    service.OnFocusChanged(true);
    service.HandleEvent(GamepadButtonEvent(gamepad.id));
    double now = 100;
    service.Update(InputContext::World, now, 640, 480, true);
    for (int button = SDL_GAMEPAD_BUTTON_SOUTH; button <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT; ++button)
    {
        if (button == SDL_GAMEPAD_BUTTON_GUIDE)
            continue;
        REQUIRE(SDL_SetJoystickVirtualButton(gamepad.joystick, button, true));
        SDL_UpdateJoysticks();
        service.Update(InputContext::World, now += 100, 640, 480, true);
        service.Update(InputContext::World, now + 22, 640, 480, true);
        CHECK(gamepad.rumble.low > 0);
        CHECK(gamepad.rumble.high > 0);
        REQUIRE(SDL_SetJoystickVirtualButton(gamepad.joystick, button, false));
        SDL_UpdateJoysticks();
        service.Update(InputContext::World, now += 100, 640, 480, true);
    }
    for (int axis : {SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
                     SDL_GAMEPAD_AXIS_RIGHT_TRIGGER})
    {
        REQUIRE(SDL_SetJoystickVirtualAxis(gamepad.joystick, axis, SDL_JOYSTICK_AXIS_MAX));
        SDL_UpdateJoysticks();
        service.Update(InputContext::World, now += 100, 640, 480, true);
        service.Update(InputContext::World, now + 22, 640, 480, true);
        CHECK(gamepad.rumble.high > 0);
        REQUIRE(SDL_SetJoystickVirtualAxis(gamepad.joystick, axis,
                                           axis >= SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? SDL_JOYSTICK_AXIS_MIN : 0));
        SDL_UpdateJoysticks();
        service.Update(InputContext::World, now += 100, 640, 480, true);
    }
    service.OnFocusChanged(false);
    CHECK(gamepad.rumble.low == 0);
    CHECK(gamepad.rumble.high == 0);
    service.OnFocusChanged(true);
    service.Shutdown();
}

TEST_CASE("Gamepad service reports device ownership changes exactly once")
{
    SdlGamepadSubsystem subsystem;
    REQUIRE(subsystem.initialized);
    VirtualGamepad first("MuMain gamepad service test one");
    VirtualGamepad second("MuMain gamepad service test two");
    REQUIRE(first.id != 0);
    REQUIRE(second.id != 0);

    auto& service = GamepadService::Instance();
    service.Shutdown();
    REQUIRE(service.Initialize(GamepadSettings{}, Core::Haptics::HapticSettings{}));
    CHECK_FALSE(service.ConsumeInputOwnershipChanged());

    service.SetPointerPosition(321.0f, 123.0f);
    service.RequireNeutralInput();

    service.HandleEvent(GamepadButtonEvent(first.id));
    const bool changedToFirst = service.ConsumeInputOwnershipChanged();
    CHECK_FALSE(service.ConsumeInputOwnershipChanged());

    const auto& firstFrame = service.Update(InputContext::UserInterface, 10.0, 640.0f, 480.0f, true);
    CHECK(firstFrame.pointer.x == doctest::Approx(321.0f));
    CHECK(firstFrame.pointer.y == doctest::Approx(123.0f));

    service.HandleEvent(GamepadButtonEvent(second.id));
    const bool changedToSecond = service.ConsumeInputOwnershipChanged();
    CHECK((changedToFirst || changedToSecond));
    CHECK_FALSE(service.ConsumeInputOwnershipChanged());
    const auto& secondFrame = service.Update(InputContext::UserInterface, 20.0, 640.0f, 480.0f, true);
    CHECK(secondFrame.pointer.x == doctest::Approx(321.0f));
    CHECK(secondFrame.pointer.y == doctest::Approx(123.0f));

    service.Shutdown();
}

TEST_CASE("Gamepad service suppresses held input until a fresh post-neutral press")
{
    SdlGamepadSubsystem subsystem;
    REQUIRE(subsystem.initialized);
    VirtualGamepad gamepad("MuMain neutral input suppression test");
    REQUIRE(gamepad.id != 0);
    REQUIRE(gamepad.joystick != nullptr);

    auto& service = GamepadService::Instance();
    service.Shutdown();
    REQUIRE(service.Initialize(GamepadSettings{}, Core::Haptics::HapticSettings{}));
    service.HandleEvent(GamepadButtonEvent(gamepad.id));

    const auto mapIndex = static_cast<std::size_t>(InputAction::Map);
    service.SetPointerPosition(222.0f, 111.0f);
    service.RequireNeutralInput();
    const auto& initialNeutral = service.Update(InputContext::UserInterface, 10.0, 640.0f, 480.0f, true);
    CHECK(initialNeutral.pointer.x == doctest::Approx(222.0f));
    CHECK(initialNeutral.pointer.y == doctest::Approx(111.0f));
    REQUIRE(SDL_SetJoystickVirtualButton(gamepad.joystick, SDL_GAMEPAD_BUTTON_BACK, true));
    SDL_UpdateJoysticks();
    const auto& initialPress = service.Update(InputContext::UserInterface, 20.0, 640.0f, 480.0f, true);
    REQUIRE(initialPress.actions[mapIndex].pressed);

    service.RequireNeutralInput();
    const auto& held = service.Update(InputContext::UserInterface, 30.0, 640.0f, 480.0f, true);
    CHECK_FALSE(held.actions[mapIndex].down);
    CHECK_FALSE(held.actions[mapIndex].pressed);
    CHECK_FALSE(held.actions[mapIndex].released);

    REQUIRE(SDL_SetJoystickVirtualButton(gamepad.joystick, SDL_GAMEPAD_BUTTON_BACK, false));
    SDL_UpdateJoysticks();
    const auto& neutral = service.Update(InputContext::UserInterface, 40.0, 640.0f, 480.0f, true);
    CHECK_FALSE(neutral.actions[mapIndex].down);
    CHECK_FALSE(neutral.actions[mapIndex].pressed);
    CHECK_FALSE(neutral.actions[mapIndex].released);

    REQUIRE(SDL_SetJoystickVirtualButton(gamepad.joystick, SDL_GAMEPAD_BUTTON_BACK, true));
    SDL_UpdateJoysticks();
    const auto& freshPress = service.Update(InputContext::UserInterface, 50.0, 640.0f, 480.0f, true);
    CHECK(freshPress.actions[mapIndex].down);
    CHECK(freshPress.actions[mapIndex].pressed);
    CHECK_FALSE(freshPress.actions[mapIndex].released);

    service.Shutdown();
}

TEST_CASE("Gamepad setting ownership changes suppress held controls without release edges")
{
    SdlGamepadSubsystem subsystem;
    REQUIRE(subsystem.initialized);
    VirtualGamepad gamepad("MuMain settings ownership test");
    REQUIRE(gamepad.id != 0);
    REQUIRE(gamepad.joystick != nullptr);

    GamepadSettings settings;
    auto&           service = GamepadService::Instance();
    service.Shutdown();
    REQUIRE(service.Initialize(settings, Core::Haptics::HapticSettings{}));
    service.HandleEvent(GamepadButtonEvent(gamepad.id));
    (void)service.ConsumeInputOwnershipChanged();
    service.Update(InputContext::UserInterface, 10.0, 640.0f, 480.0f, true);

    REQUIRE(SDL_SetJoystickVirtualButton(gamepad.joystick, SDL_GAMEPAD_BUTTON_SOUTH, true));
    SDL_UpdateJoysticks();
    const auto& confirm      = service.Update(InputContext::UserInterface, 20.0, 640.0f, 480.0f, true);
    const auto  confirmIndex = static_cast<std::size_t>(InputAction::Confirm);
    const auto  cancelIndex  = static_cast<std::size_t>(InputAction::Cancel);
    REQUIRE(confirm.actions[confirmIndex].pressed);

    settings.pointerSpeed += 10.0f;
    service.SetGamepadSettings(settings);
    CHECK_FALSE(service.ConsumeInputOwnershipChanged());

    REQUIRE(RebindGamepadAction(settings.bindings, RemappableGamepadAction::Confirm, GamepadControl::East));
    service.SetGamepadSettings(settings);
    CHECK(service.ConsumeInputOwnershipChanged());
    CHECK_FALSE(service.ConsumeInputOwnershipChanged());
    const auto& heldAfterRebind = service.Update(InputContext::UserInterface, 30.0, 640.0f, 480.0f, true);
    CHECK_FALSE(heldAfterRebind.actions[confirmIndex].down);
    CHECK_FALSE(heldAfterRebind.actions[confirmIndex].released);
    CHECK_FALSE(heldAfterRebind.actions[cancelIndex].down);
    CHECK_FALSE(heldAfterRebind.actions[cancelIndex].pressed);

    REQUIRE(SDL_SetJoystickVirtualButton(gamepad.joystick, SDL_GAMEPAD_BUTTON_SOUTH, false));
    SDL_UpdateJoysticks();
    service.Update(InputContext::UserInterface, 40.0, 640.0f, 480.0f, true);
    REQUIRE(SDL_SetJoystickVirtualButton(gamepad.joystick, SDL_GAMEPAD_BUTTON_SOUTH, true));
    SDL_UpdateJoysticks();
    const auto& freshCancel = service.Update(InputContext::UserInterface, 50.0, 640.0f, 480.0f, true);
    REQUIRE(freshCancel.actions[cancelIndex].pressed);

    settings.enabled = false;
    service.SetGamepadSettings(settings);
    CHECK(service.ConsumeInputOwnershipChanged());
    CHECK_FALSE(service.IsInputEnabled());
    const auto& disabled = service.Update(InputContext::UserInterface, 60.0, 640.0f, 480.0f, true);
    CHECK_FALSE(disabled.actions[cancelIndex].down);
    CHECK_FALSE(disabled.actions[cancelIndex].released);
    CHECK_FALSE(disabled.pointer.leftReleased);

    service.Shutdown();
}

TEST_CASE("Real SDL virtual rumble delivers the boss downbeat and rests; focus prevents a stale final beat")
{
    using Cue = Core::Haptics::HapticEvent;
    SdlGamepadSubsystem subsystem;
    REQUIRE(subsystem.initialized);
    VirtualGamepad pad("MuMain haptic score virtual test");
    REQUIRE(pad.joystick != nullptr);
    auto& service = GamepadService::Instance();
    service.Shutdown();
    REQUIRE(service.Initialize(GamepadSettings{}, Core::Haptics::HapticSettings{}));
    service.OnFocusChanged(true);
    service.HandleEvent(GamepadButtonEvent(pad.id));
    constexpr double t = 60000;
    REQUIRE(service.PublishHaptic(Cue::BossDefeated, t));
    CHECK(pad.rumble.low > pad.rumble.high);
    CHECK(pad.rumble.high > 0);
    service.Update(InputContext::World, t + 106, 640, 480, true);
    CHECK(pad.rumble.low == 0);
    CHECK(pad.rumble.high == 0);
    CHECK_FALSE(service.PublishHaptic(Cue::NormalHit, t + 115)); // a deliberate rest
    service.Update(InputContext::World, t + 181, 640, 480, true);
    CHECK(pad.rumble.low > 0);
    CHECK(pad.rumble.high > 0);
    service.OnFocusChanged(false);
    CHECK(pad.rumble.low == 0);
    CHECK(pad.rumble.high == 0);
    CHECK_FALSE(service.PublishHaptic(Cue::PurchaseSucceeded, t + 343));
    service.OnFocusChanged(true);
    service.Update(InputContext::World, t + 347, 640, 480, true);
    CHECK(pad.rumble.high == 0);
    Core::Haptics::HapticSettings settings;
    settings.enabled = false;
    service.SetHapticSettings(settings);
    CHECK_FALSE(service.PublishHaptic(Cue::CriticalHit, t + 1000));
    service.Shutdown();
}

TEST_CASE("Rejected SDL rumble disables that device until replaced without affecting the next one")
{
    SdlGamepadSubsystem subsystem;
    REQUIRE(subsystem.initialized);
    VirtualGamepad first("MuMain haptic rejected");
    VirtualGamepad second("MuMain haptic supported");
    REQUIRE(first.joystick != nullptr);
    REQUIRE(second.joystick != nullptr);
    SdlGamepadBackend b;
    REQUIRE(b.Initialize());
    b.HandleEvent(GamepadButtonEvent(first.id));
    REQUIRE(b.SupportsRumble());
    first.rumble.accept = false;
    b.Play(1000, 2000, 40);
    CHECK_FALSE(b.SupportsRumble());
    const int failedCalls = first.rumble.calls;
    b.Play(2000, 5000, 30);
    b.Stop();
    CHECK(first.rumble.calls == failedCalls);
    b.HandleEvent(GamepadButtonEvent(second.id));
    REQUIRE(b.SupportsRumble());
    b.Play(320, 900, 40);
    CHECK(second.rumble.low == 320);
    CHECK(second.rumble.high == 900);
    b.Shutdown();
}

TEST_CASE("Virtual hardware receives different pulses for the same spell on two classes")
{
    using namespace Core::Haptics::Combat;
    SdlGamepadSubsystem subsystem;
    REQUIRE(subsystem.initialized);
    VirtualGamepad pad("MuMain class-specific motor test");
    REQUIRE(pad.joystick != nullptr);
    auto& service = GamepadService::Instance();
    service.Shutdown();
    REQUIRE(service.Initialize(GamepadSettings{}, Core::Haptics::HapticSettings{}));
    service.OnFocusChanged(true);
    service.HandleEvent(GamepadButtonEvent(pad.id));
    constexpr double start = 90000;
    const auto wizard = SkillPhrase(CLASS_WIZARD, 4, Phase::Cast);
    const auto summoner = SkillPhrase(CLASS_SUMMONER, 4, Phase::Cast);
    REQUIRE(service.PublishCombatHaptic(wizard, start));
    const auto wizardFirst = pad.rumble;
    CHECK(wizardFirst.low > 0);
    CHECK(wizardFirst.high > 0);
    service.OnFocusChanged(false);
    CHECK(pad.rumble.low == 0);
    CHECK(pad.rumble.high == 0);
    service.OnFocusChanged(true);
    REQUIRE(service.PublishCombatHaptic(summoner, start + 1000));
    CHECK(pad.rumble.low != wizardFirst.low);
    CHECK(pad.rumble.high != wizardFirst.high);
    service.Shutdown();
}

TEST_CASE("Control capture cancels on focus loss, disable, disconnect, hot-swap, and shutdown")
{
    SdlGamepadSubsystem subsystem;
    REQUIRE(subsystem.initialized);
    VirtualGamepad first("MuMain capture lifecycle one");
    VirtualGamepad second("MuMain capture lifecycle two");
    REQUIRE(first.id != 0);
    REQUIRE(second.id != 0);

    auto& service = GamepadService::Instance();
    service.Shutdown();
    REQUIRE(service.Initialize(GamepadSettings{}, Core::Haptics::HapticSettings{}));
    service.HandleEvent(GamepadButtonEvent(first.id));
    service.Update(InputContext::UserInterface, 10.0, 640.0f, 480.0f, true);

    // Physical pointer input must not cancel an armed capture.
    service.BeginControlCapture(GamepadControl::East);
    REQUIRE(service.IsCapturingControl());
    service.OnPhysicalPointerInput(120.0f, 80.0f);
    CHECK(service.IsCapturingControl());

    // Focus loss cancels capture.
    service.OnFocusChanged(false);
    CHECK_FALSE(service.IsCapturingControl());
    CHECK_FALSE(service.ConsumeCapturedControl().has_value());
    service.OnFocusChanged(true);

    // Disabling gamepad cancels capture.
    service.BeginControlCapture(GamepadControl::East);
    REQUIRE(service.IsCapturingControl());
    GamepadSettings disabledSettings;
    disabledSettings.enabled = false;
    service.SetGamepadSettings(disabledSettings);
    CHECK_FALSE(service.IsCapturingControl());
    service.SetGamepadSettings(GamepadSettings{});

    // Hot-swapping to another controller cancels capture.
    service.BeginControlCapture(GamepadControl::East);
    REQUIRE(service.IsCapturingControl());
    service.HandleEvent(GamepadButtonEvent(second.id));
    CHECK_FALSE(service.IsCapturingControl());

    // Disconnecting the active controller via SDL event cancels capture.
    service.BeginControlCapture(GamepadControl::East);
    REQUIRE(service.IsCapturingControl());
    const SDL_JoystickID secondId = second.id;
    second.Detach();
    SDL_Event removed{};
    removed.type          = SDL_EVENT_GAMEPAD_REMOVED;
    removed.gdevice.which = secondId;
    service.HandleEvent(removed);
    CHECK_FALSE(service.IsCapturingControl());

    // Disconnecting the last controller detected on Update() cancels capture.
    service.HandleEvent(GamepadButtonEvent(first.id));
    service.Update(InputContext::UserInterface, 20.0, 640.0f, 480.0f, true);
    service.BeginControlCapture(GamepadControl::East);
    REQUIRE(service.IsCapturingControl());
    first.Detach();
    SDL_UpdateJoysticks();
    service.Update(InputContext::UserInterface, 30.0, 640.0f, 480.0f, true);
    CHECK_FALSE(service.IsCapturingControl());

    // Starting capture while no controller is connected cancels on Update().
    service.BeginControlCapture(GamepadControl::East);
    REQUIRE(service.IsCapturingControl());
    service.Update(InputContext::UserInterface, 40.0, 640.0f, 480.0f, true);
    CHECK_FALSE(service.IsCapturingControl());

    // Shutdown cancels capture.
    service.BeginControlCapture(GamepadControl::East);
    REQUIRE(service.IsCapturingControl());
    service.Shutdown();
    CHECK_FALSE(service.IsCapturingControl());
}

TEST_CASE("Shutdown resets focus state so a subsequent Initialize accepts button input")
{
    SdlGamepadSubsystem subsystem;
    REQUIRE(subsystem.initialized);
    VirtualGamepad gamepad("MuMain shutdown focus reset test");
    REQUIRE(gamepad.id != 0);
    REQUIRE(gamepad.joystick != nullptr);

    auto& service = GamepadService::Instance();
    service.Shutdown();
    REQUIRE(service.Initialize(GamepadSettings{}, Core::Haptics::HapticSettings{}));
    service.OnFocusChanged(false);
    service.Shutdown();

    // Re-initialize without sending a new focus event; input must be accepted.
    REQUIRE(service.Initialize(GamepadSettings{}, Core::Haptics::HapticSettings{}));
    service.HandleEvent(GamepadButtonEvent(gamepad.id));
    service.Update(InputContext::UserInterface, 10.0, 640.0f, 480.0f, true);

    REQUIRE(SDL_SetJoystickVirtualButton(gamepad.joystick, SDL_GAMEPAD_BUTTON_SOUTH, true));
    SDL_UpdateJoysticks();
    const auto& frame        = service.Update(InputContext::UserInterface, 20.0, 640.0f, 480.0f, true);
    const auto  confirmIndex = static_cast<std::size_t>(InputAction::Confirm);
    CHECK(frame.actions[confirmIndex].down);
    CHECK(frame.actions[confirmIndex].pressed);

    service.Shutdown();
}
