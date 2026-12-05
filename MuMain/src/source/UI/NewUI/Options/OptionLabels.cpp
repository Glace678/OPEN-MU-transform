// 设置面板显示的选项标题，独立于焦点、布局、存储与输入绑定。
// Caption 的参数是 OptionsLayout 定义的 Control，返回当前语言的借用文本。
// 标签在每次查询时读取，不跨语言切换缓存 I18N 指针。
// 无法识别的枚举沿用空字符串，不偷偷选用另外一项设置。
// 移动与桌面用同一组字段，控件是否可见由调用方决定。
#include "stdafx.h"
#include "UI/NewUI/Options/OptionLabels.h"
#include "UI/NewUI/Options/OptionsLayout.h"
#include "I18N/All.h"

namespace UI::Options
{
const wchar_t* Caption(Control id)
{
    switch (id)
    {
        case Control::Resolution:
            return I18N::Game::Resolution;
        case Control::FrameLimit:
            return I18N::Game::FrameRate;
        case Control::VSync:
            return I18N::Game::VerticalSync;
        case Control::Windowed:
            return I18N::Game::WindowedMode;
        case Control::Effects:
            return I18N::Game::EffectLimitation;
        case Control::AllEffects:
            return I18N::Game::RenderFullEffects;
        case Control::Language:
            return I18N::Game::Language;
        case Control::Font:
            return I18N::Game::OptionsFontSize;
        case Control::Sound:
            return I18N::Game::SoundVolume;
        case Control::Music:
            return I18N::Game::MusicVolume;
        case Control::AutoAttack:
            return I18N::Game::AutomaticAttack;
        case Control::Whisper:
            return I18N::Game::BeepSoundForWhispering;
        case Control::SlideHelp:
            return I18N::Game::SlideHelp;
        case Control::Pad:
            return I18N::Game::GamepadEnabled;
        case Control::Stick:
            return I18N::Game::StickDeadZone;
        case Control::Trigger:
            return I18N::Game::TriggerDeadZone;
        case Control::Speed:
            return I18N::Game::PointerSpeed;
        case Control::Invert:
            return I18N::Game::InvertPointerY;
        case Control::Haptic:
            return I18N::Game::Haptics;
        case Control::Intensity:
            return I18N::Game::HapticIntensity;
        case Control::Combat:
            return I18N::Game::CombatHaptics;
        case Control::UIHaptic:
            return I18N::Game::UIHaptics;
        case Control::Trade:
            return I18N::Game::TransactionHaptics;
        case Control::ShortTest:
            return I18N::Game::ShortRumbleTest;
        case Control::LongTest:
            return I18N::Game::LongRumbleTest;
        case Control::Reset:
            return I18N::Game::RestoreDefaultMapping;
        case Control::Close:
            return I18N::Game::Close388;
        case Control::Keep:
            return I18N::Game::KeepDisplaySettings;
        case Control::Revert:
            return I18N::Game::RevertDisplaySettings;
        case Control::Restart:
            return I18N::Game::Yes;
        case Control::Later:
            return I18N::Game::No;
        default:
            return L"";
    }
}
}
