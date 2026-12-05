// Purpose: send haptic events associated with accepted or rejected inbound packets.
// Entry point: PublishHaptic, shared by combat, inventory and guild packet handlers.
// Callers keep their original policy for deciding which event applies.
// Invariant: use the same gamepad service and event time source as packet dispatch.
// SDL_GetTicks provides the event timestamp in milliseconds.

#pragma once

#include "Core/Haptics/CombatFeedback.h"
#include "Core/Input/GamepadService.h"

namespace Network::Server
{
inline void PublishHaptic(Core::Haptics::HapticEvent event)
{
    Core::Input::GamepadService::Instance().PublishHaptic(event, static_cast<double>(SDL_GetTicks()));
}
}
