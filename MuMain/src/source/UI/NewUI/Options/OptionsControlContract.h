// Purpose: Enumerate controls on each option page.
// Entry points: OptionItems, OnTab and controller identifiers.
// Collaborators: Option rendering, event routing and focus registration.
// Invariant: Platform visibility and row ordering have a single definition.
#pragma once

#include "UI/NewUI/Options/OptionsLayout.h"

namespace UI::Options
{
inline constexpr bool Touch    = MU_PLATFORM_MOBILE != 0;
inline constexpr int  TabCount = Touch ? 3 : 4;
inline constexpr int  TabBase = 100, BindingBase = 200, ChoiceBase = 300;
inline constexpr int  Select(Control c)
{
    return 1 + static_cast<int>(c);
}
enum class Kind
{
    Check,
    Slider,
    Combo
};
struct Item
{
    Control id;
    Tab     tab;
    int     index;
    Kind    kind;
};
inline constexpr Item OptionItems[] = {{Control::Resolution, Tab::Display, 0, Kind::Combo},
                                {Control::FrameLimit, Tab::Display, 1, Touch ? Kind::Slider : Kind::Combo},
                                {Control::VSync, Tab::Display, 2, Kind::Check},
                                {Control::Windowed, Tab::Display, 3, Kind::Check},
                                {Control::Effects, Tab::Display, 4, Kind::Slider},
                                {Control::AllEffects, Tab::Display, 5, Kind::Check},
                                {Control::Language, Tab::Interface, 0, Kind::Combo},
                                {Control::Font, Tab::Interface, 1, Kind::Combo},
                                {Control::Sound, Tab::Interface, 2, Kind::Slider},
                                {Control::Music, Tab::Interface, 3, Kind::Slider},
                                {Control::AutoAttack, Tab::Interface, 4, Kind::Check},
                                {Control::Whisper, Tab::Interface, 5, Kind::Check},
                                {Control::SlideHelp, Tab::Interface, 6, Kind::Check},
                                {Control::Pad, Tab::Controller, 0, Kind::Check},
                                {Control::Stick, Tab::Controller, 1, Kind::Slider},
                                {Control::Trigger, Tab::Controller, 2, Kind::Slider},
                                {Control::Speed, Tab::Controller, 3, Kind::Slider},
                                {Control::Invert, Tab::Controller, 4, Kind::Check},
                                {Control::Haptic, Tab::Controller, Touch ? 0 : 5, Kind::Check},
                                {Control::Intensity, Tab::Controller, Touch ? 1 : 6, Kind::Slider},
                                {Control::Combat, Tab::Controller, Touch ? 2 : 7, Kind::Check},
                                {Control::UIHaptic, Tab::Controller, Touch ? 3 : 8, Kind::Check},
                                {Control::Trade, Tab::Controller, Touch ? 4 : 9, Kind::Check}};
inline bool OnTab(const Item& item, Tab current)
{
    return item.tab == current && !(Touch && item.id >= Control::Pad && item.id <= Control::Invert);
}
inline constexpr Rect choice(int index)
{
    return {41 + (index % 4) * 90, 134 + (index / 4) * 31, 84, 26};
}
inline constexpr int ConfirmationMs = 10000;
}
