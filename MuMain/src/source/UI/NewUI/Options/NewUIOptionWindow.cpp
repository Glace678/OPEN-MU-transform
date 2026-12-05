// NewUIOptionWindow.cpp: implementation of the CNewUIOptionWindow class.
//
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "Core/Platform/BundledFonts.h"
#include "UI/NewUI/Options/OptionsSkin.h"
#include "Core/Time/DisplayFrameRates.h"
#include "Core/Platform/PlatformDetect.h"
#include "UI/NewUI/Options/NewUIOptionWindow.h"
#include "UI/NewUI/NewUISystem.h"
#include "Render/Textures/ZzzTexture.h"
#include "Audio/DSPlaySound.h"
#include "Data/GameConfig/GameConfig.h"
#include "Audio/AudioPlayer.h"
#include "App/Platform/Windows/Winmain.h"
#include "Core/Platform/NativeModal.h"
#include "Core/Input/FocusNavigator.h"
#include "Core/Input/GamepadService.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Scenes/SceneManager.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cwchar>
#include "I18N/All.h"

extern int          m_MusicOnOff;
extern int          m_SoundOnOff;
extern unsigned int WindowWidth, WindowHeight;
extern BOOL         g_bUseWindowMode;
void                ReinitializeFonts();
void                MuApplyWindowResolution(unsigned int width, unsigned int height, bool windowed);
float               ConvertX(float x);
float               ConvertY(float y);

using namespace SEASON3B;

static const struct
{
    int            width;
    int            height;
    const wchar_t* label;
} s_Resolutions[] = {
    {640, 480, L"640 x 480"},     {800, 600, L"800 x 600"},     {1024, 768, L"1024 x 768"},
    {1280, 720, L"1280 x 720"},   {1280, 1024, L"1280 x 1024"}, {1600, 900, L"1600 x 900"},
    {1600, 1200, L"1600 x 1200"}, {1680, 1050, L"1680 x 1050"}, {1920, 1080, L"1920 x 1080"},
    {2560, 1440, L"2560 x 1440"}, {3840, 2160, L"3840 x 2160"},
};
static const int s_NumResolutions         = sizeof(s_Resolutions) / sizeof(s_Resolutions[0]);
static const int s_DefaultResolutionIndex = 8;  // the 1920 x 1080 entry above

// Index into s_Resolutions of an exact size match, or -1 when the size is not
// a listed mode (e.g. borderless desktop on an unlisted display size).
static int FindListedResolutionIndex(int width, int height)
{
    for (int i = 0; i < s_NumResolutions; ++i)
    {
        if (s_Resolutions[i].width == width && s_Resolutions[i].height == height)
            return i;
    }
    return -1;
}

// I18N locale codes (ASCII) paired with the language's display name in that
// language. The set mirrors what ResxGen emits and what I18N::GetAvailableLocales()
// returns at runtime; held here as wide strings so the CNewUIComboBox can show
// them without per-frame UTF-8 -> wide conversions.
// dataDir names the Data\Local\<dir> folder whose BMD game data (NPC names,
// quests, items, skills, ...) is loaded for the locale at process startup.
// Switching it only takes effect after a restart, which ApplyLanguage() offers.
static const struct
{
    const char*    code;
    const wchar_t* label;
    const wchar_t* dataDir;
} s_Languages[] = {
    {"en", L"English", L"Eng"},
    // Non-ASCII characters use universal-character-name escapes so MSVC reads
    // the wide-string literals correctly regardless of source charset.
    {"de", L"Deutsch", L"Ger"},
    {"es", L"Espa\u00f1ol", L"Spn"},  // Español
    // These UI locales intentionally reuse the English Data/Local package
    // until language-specific BMD data is shipped. ResxGen still exposes the
    // locale, while missing resource values fall back to English.
    {"fr", L"Fran\u00e7ais", L"Eng"},  // Français
    {"id", L"Bahasa Indonesia", L"Ind"},
    {"ja", L"\u65E5\u672C\u8A9E", L"Jpn"},  // 日本語
    {"ko", L"\ud55c\uad6d\uc5b4", L"Eng"},  // 한국어 (Data/Local fallback)
    {"pl", L"Polski", L"Pol"},
    {"pt", L"Portugu\u00eas", L"Por"},                              // Português
    {"ru", L"\u0420\u0443\u0441\u0441\u043a\u0438\u0439", L"Rus"},  // Русский
    {"tl", L"Tagalog", L"Tgl"},
    {"uk", L"\u0423\u043a\u0440\u0430\u0457\u043d\u0441\u044c\u043a\u0430", L"Ukr"},  // Українська
    {"vi", L"Ti\u1ebfng Vi\u1ec7t", L"Eng"},         // Tiếng Việt (Data/Local fallback)
    {"zh-CN", L"\u7b80\u4f53\u4e2d\u6587", L"Chs"},  // 简体中文
    {"zh-TW", L"\u7e41\u9ad4\u4e2d\u6587", L"Cht"},  // 繁體中文
};
static const int s_NumLanguages = sizeof(s_Languages) / sizeof(s_Languages[0]);

// Label pointer array for the resolution combo box. Built once on first use
// from s_Resolutions so the combo can consume a plain `const wchar_t* const*`.
static const wchar_t* const* GetResolutionLabels()
{
    static const wchar_t* labels[s_NumResolutions] = {};
    static bool           initialized              = false;
    if (!initialized)
    {
        for (int i = 0; i < s_NumResolutions; i++)
            labels[i] = s_Resolutions[i].label;
        initialized = true;
    }
    return labels;
}

static const wchar_t* const* GetLanguageLabels()
{
    static const wchar_t* labels[s_NumLanguages] = {};
    static bool           initialized            = false;
    if (!initialized)
    {
        for (int i = 0; i < s_NumLanguages; i++)
            labels[i] = s_Languages[i].label;
        initialized = true;
    }
    return labels;
}

static const wchar_t* const* GetGamepadActionLabels()
{
    static const wchar_t* labels[static_cast<std::size_t>(Core::Input::RemappableGamepadAction::Count)] = {};
    labels[0]  = I18N::Game::GamepadActionConfirm;
    labels[1]  = I18N::Game::GamepadActionCancel;
    labels[2]  = I18N::Game::GamepadActionPrimaryAttack;
    labels[3]  = I18N::Game::GamepadActionContext;
    labels[4]  = I18N::Game::GamepadActionUseSkill;
    labels[5]  = I18N::Game::GamepadActionLockTarget;
    labels[6]  = I18N::Game::GamepadActionPreviousSkill;
    labels[7]  = I18N::Game::GamepadActionNextSkill;
    labels[8]  = I18N::Game::GamepadActionQuickItem1;
    labels[9]  = I18N::Game::GamepadActionQuickItem2;
    labels[10] = I18N::Game::GamepadActionQuickItem3;
    labels[11] = I18N::Game::GamepadActionQuickItem4;
    labels[12] = I18N::Game::GamepadActionMap;
    labels[13] = I18N::Game::GamepadActionMenu;
    labels[14] = I18N::Game::GamepadActionHelper;
    labels[15] = I18N::Game::GamepadActionNextTarget;
    return labels;
}

using namespace UI::Options;
using namespace Core::Input;
namespace
{
constexpr bool Touch    = MU_PLATFORM_MOBILE != 0;
constexpr int  TabCount = Touch ? 3 : 4;
constexpr int  TabBase = 100, BindingBase = 200, ChoiceBase = 300;
constexpr int  Select(Control c)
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
constexpr Item OptionItems[] = {{Control::Resolution, Tab::Display, 0, Kind::Combo},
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
bool           OnTab(const Item& item, Tab current)
{
    return item.tab == current && !(Touch && item.id >= Control::Pad && item.id <= Control::Invert);
}
const wchar_t* Caption(Control id)
{
    using namespace I18N::Game;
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
const wchar_t* TabCaption(int i)
{
    const wchar_t* names[] = {I18N::Game::OptionsDisplay, I18N::Game::OptionsInterface,
                              Touch ? static_cast<const wchar_t*>(I18N::Game::Haptics)
                                    : static_cast<const wchar_t*>(I18N::Game::OptionsController),
                              I18N::Game::OptionsBindings};
    return names[i];
}
const wchar_t* Badge(GamepadControl c)
{
    using namespace I18N::Game;
    constexpr const wchar_t* xbox[] = {L"A",  L"B",  L"X", L"Y", L"View", L"Menu", L"LS", L"RS",
                                       L"LB", L"RB", L"↑", L"↓", L"←",    L"→",    L"LT", L"RT"};
    constexpr const wchar_t* ps[]   = {L"×",  L"○",  L"□", L"△", L"Share", L"Options", L"L3", L"R3",
                                       L"L1", L"R1", L"↑", L"↓", L"←",     L"→",       L"L2", L"R2"};
    constexpr const wchar_t* nin[]  = {L"B", L"A", L"Y", L"X", L"−", L"+", L"LS", L"RS",
                                       L"L", L"R", L"↑", L"↓", L"←", L"→", L"ZL", L"ZR"};
    const wchar_t* generic[]        = {GamepadCtrlShortSouth,         GamepadCtrlShortEast,       GamepadCtrlShortWest,
                                       GamepadCtrlShortNorth,         GamepadCtrlShortBack,       GamepadCtrlShortStart,
                                       GamepadCtrlShortLeftStick,     GamepadCtrlShortRightStick, GamepadCtrlShortLeftShoulder,
                                       GamepadCtrlShortRightShoulder, GamepadCtrlShortDpadUp,     GamepadCtrlShortDpadDown,
                                       GamepadCtrlShortDpadLeft,      GamepadCtrlShortDpadRight,  GamepadCtrlShortLeftTrigger,
                                       GamepadCtrlShortRightTrigger};
    static_assert(std::size(xbox) == static_cast<size_t>(GamepadControl::Count));
    const size_t i = static_cast<size_t>(c);
    if (i >= std::size(xbox))
        return L"?";
    switch (GamepadService::Instance().GetIconFamily())
    {
        case GamepadIconFamily::Xbox:
            return xbox[i];
        case GamepadIconFamily::PlayStation:
            return ps[i];
        case GamepadIconFamily::Nintendo:
            return nin[i];
        default:
            return generic[i];
    }
}
Rect choice(int index)
{
    return {41 + (index % 4) * 90, 134 + (index / 4) * 31, 84, 26};
}
constexpr int ConfirmationMs = 10000;
}

CNewUIOptionWindow::CNewUIOptionWindow()
{
    const auto& cfg     = GameConfig::GetInstance();
    m_iVolumeLevel      = cfg.GetSoundVolume();
    m_iMusicLevel       = cfg.GetMusicVolume();
    m_iRenderLevel      = cfg.GetRenderLevel();
    m_bRenderAllEffects = cfg.GetRenderAllEffects();
}
CNewUIOptionWindow::~CNewUIOptionWindow()
{
    Release();
}
bool CNewUIOptionWindow::Create(CNewUIManager* manager, int x, int y)
{
    if (!manager)
        return false;
    m_pNewUIMng = manager;
    manager->AddUIObj(INTERFACE_OPTION, this);
    SetPos(x, y);
    LoadImages();
    Show(false);
    return true;
}
void CNewUIOptionWindow::Release()
{
    if (!m_pNewUIMng)
        return;
    UnloadImages();
    m_pNewUIMng->RemoveUIObj(this);
    m_pNewUIMng = nullptr;
}
void CNewUIOptionWindow::SetPos(int x, int y)
{
    m_Pos.x = x;
    m_Pos.y = y;
}
Rect CNewUIOptionWindow::at(Rect r) const
{
    const auto canvas = UI::Layout::PanelCanvas::ForRates(g_fScreenRate_x, g_fScreenRate_y);
    return ScreenRect(r, m_Pos.x, m_Pos.y, canvas);
}

void CNewUIOptionWindow::PlaceCombos()
{
    const auto place = [this](CNewUIComboBox& combo, int rowIndex) {
        const auto r = at(value(row(rowIndex)));
        combo.SetPos(r.x, r.y);
        combo.SetWidth(r.w);
    };
    place(m_ResolutionCombo, 0);
    place(m_FrameRateCombo, 1);
    place(m_LanguageCombo, 0);
    place(m_FontCombo, 1);
}

bool CNewUIOptionWindow::hit(Rect r) const
{
    return at(r).contains(MouseX, MouseY);
}
void CNewUIOptionWindow::InitCombos()
{
    m_fontLabels = {I18N::Game::OptionsCompact, I18N::Game::OptionsStandard, I18N::Game::OptionsLarge};
    auto setup   = [this](CNewUIComboBox& combo, int index, const wchar_t* const* labels, int count, int selected) {
        const auto r = at(value(row(index)));
        combo.Setup(r.x, r.y, r.w, r.h, labels, count, selected, 5);
    };
    setup(m_ResolutionCombo, 0, GetResolutionLabels(), s_NumResolutions, m_iResolutionIndex);
    setup(m_LanguageCombo, 0, GetLanguageLabels(), s_NumLanguages, m_iLanguageIndex);
    setup(m_FontCombo, 1, m_fontLabels.data(), 3, m_iFontIndex);
    RefreshRates(true);
}

void CNewUIOptionWindow::RefreshRates(bool force)
{
    const int maximum = Core::Time::NominalRefresh(GetEffectiveFramePolicy().maximumRefreshRate);
    if (!force && maximum == m_maxFps)
        return;
    m_maxFps             = maximum;
    const auto& settings = GameConfig::GetInstance().GetFrameTimingSettings();
    const int   saved    = settings.mode == Core::Time::FrameRateMode::Fixed
                               ? std::clamp(static_cast<int>(std::lround(settings.fixedFrameRate)), 1, maximum)
                               : 0;
    m_sliderFps          = saved ? saved : maximum;
    m_rates              = Core::Time::DisplayFrameRates(maximum, saved);
    m_rateText.clear();
    m_rateLabels.clear();
    m_rateText.reserve(m_rates.size() + 2);
    m_rateText.emplace_back(static_cast<const wchar_t*>(I18N::Game::FollowDisplay));
    for (int fps : m_rates)
        m_rateText.push_back(std::to_wstring(fps) + L" FPS");
    m_rateText.emplace_back(static_cast<const wchar_t*>(I18N::Game::DisplayNativeMaximum));
    for (const auto& s : m_rateText)
        m_rateLabels.push_back(s.c_str());
    m_iFrameRateIndex =
        settings.mode == Core::Time::FrameRateMode::FollowDisplay ? 0 : static_cast<int>(m_rates.size() + 1);
    if (saved)
        m_iFrameRateIndex = 1 + static_cast<int>(std::find(m_rates.begin(), m_rates.end(), saved) - m_rates.begin());
    const auto r = at(value(row(1)));
    m_FrameRateCombo.Setup(r.x, r.y, r.w, r.h, m_rateLabels.data(), static_cast<int>(m_rateLabels.size()),
                           m_iFrameRateIndex, 5);
}
void CNewUIOptionWindow::OpenningProcess()
{
    const auto& cfg     = GameConfig::GetInstance();
    m_iResolutionIndex  = FindCurrentResolutionIndex();
    m_bWindowedMode     = g_bUseWindowMode != FALSE;
    m_iLanguageIndex    = FindCurrentLanguageIndex();
    m_iFontIndex        = cfg.GetUIFontSize();
    m_iRenderLevel      = cfg.GetRenderLevel();
    m_bRenderAllEffects = cfg.GetRenderAllEffects();
    m_iVolumeLevel      = cfg.GetSoundVolume();
    m_iMusicLevel       = cfg.GetMusicVolume();
    m_list              = {};
    m_tab               = Tab::Display;
    m_focusNext         = TabBase;
    InitCombos();
}
void CNewUIOptionWindow::FinishEdit()
{
    const bool applyRate    = m_drag == Control::FrameLimit && m_commit.dirty;
    m_drag                  = Control::Count;
    m_draggingBindingScroll = false;
    if (applyRate)
        ApplyFrameTimingConfiguration();
    m_commit.finish(false, [] { GameConfig::GetInstance().Save(); });
}
void CNewUIOptionWindow::OnFocusLost()
{
    FinishEdit();
    if (m_list.capture >= 0)
        CancelBinding();
}
void CNewUIOptionWindow::ClosingProcess()
{
    if (m_bDisplayChangePending)
        RevertDisplayChange();
    FinishEdit();
    if (auto* combo = FindOpenCombo())
        combo->Close();
    CancelBinding();
    m_bRestartPromptPending = false;
    m_focusNext             = -1;
    m_swapUntil             = 0;
}
void CNewUIOptionWindow::ChooseTab(Tab tab)
{
    if (auto* combo = FindOpenCombo())
        combo->Close();
    FinishEdit();
    CancelBinding();
    m_tab       = tab;
    m_focusNext = TabBase + static_cast<int>(tab);
}
void CNewUIOptionWindow::PublishSettingHaptic()
{
    const auto now = SDL_GetTicks();
    if (now < m_nextFeedback)
        return;
    m_nextFeedback = now + 140;
    GamepadService::Instance().PublishHaptic(Core::Haptics::HapticEvent::SettingChanged, static_cast<double>(now));
}

CNewUIComboBox* CNewUIOptionWindow::Combo(Control id)
{
    switch (id)
    {
        case Control::Resolution:
            return &m_ResolutionCombo;
        case Control::Language:
            return &m_LanguageCombo;
        case Control::Font:
            return &m_FontCombo;
        case Control::FrameLimit:
            return &m_FrameRateCombo;
        default:
            return nullptr;
    }
}
CNewUIComboBox* CNewUIOptionWindow::FindOpenCombo()
{
    for (auto& item : OptionItems)
        if (OnTab(item, m_tab) && item.kind == Kind::Combo && Combo(item.id)->IsOpen())
            return Combo(item.id);
    return nullptr;
}
void CNewUIOptionWindow::SubmitFrameRate(Core::Time::FrameRateMode mode, int fixed)
{
    auto& cfg      = GameConfig::GetInstance();
    auto  settings = cfg.GetFrameTimingSettings();
    settings.mode  = mode;
    if (mode == Core::Time::FrameRateMode::Fixed)
        settings.fixedFrameRate = fixed;
    cfg.SetFrameTimingSettings(settings);
    m_commit.changed();
    // Applying a display mode while the finger is still moving can recreate a surface.
    // The thumb previews the requested rate; the platform applies it upon release.
    if (m_drag != Control::FrameLimit)
        ApplyFrameTimingConfiguration();
}
void CNewUIOptionWindow::ApplyChoice(Control id)
{
    const int index = Combo(id)->GetSelectedIndex();
    if (id == Control::Resolution)
    {
        m_focusBeforeModal = Select(id);
        m_iResolutionIndex = index;
        ApplyResolution();
    }
    else if (id == Control::Language)
    {
        m_focusBeforeModal = Select(id);
        m_iLanguageIndex   = index;
        ApplyLanguage();
    }
    else if (id == Control::Font)
    {
        m_iFontIndex = index;
        GameConfig::GetInstance().SetUIFontSize(index);
        ReinitializeFonts();
        m_commit.changed();
    }
    else if (id == Control::FrameLimit)
    {
        using M           = Core::Time::FrameRateMode;
        m_iFrameRateIndex = index;
        if (index == 0)
            SubmitFrameRate(M::FollowDisplay, 0);
        else if (index > static_cast<int>(m_rates.size()))
            SubmitFrameRate(M::DisplayMaximum, 0);
        else
            SubmitFrameRate(M::Fixed, m_rates[index - 1]);
    }
    FinishEdit();
    PublishSettingHaptic();
}
bool CNewUIOptionWindow::UpdateCombos()
{
    auto* open = FindOpenCombo();
    for (const auto& item : OptionItems)
    {
        if (!OnTab(item, m_tab) || item.kind != Kind::Combo)
            continue;
        auto* combo = Combo(item.id);
        if (open && combo != open)
            continue;
        if (combo->UpdateMouseEvent())
        {
            ApplyChoice(item.id);
            return true;
        }
        if (open || combo->IsMouseOverWidget())
            return true;
    }
    return false;
}
float SEASON3B::CNewUIOptionWindow::GetLayerDepth()  //. 10.5f
{
    return 10.5f;
}
float SEASON3B::CNewUIOptionWindow::GetKeyEventOrder()  // 10.f;
{
    return 10.0f;
}
int SEASON3B::CNewUIOptionWindow::GetVolumeLevel()
{
    return m_iVolumeLevel;
}
int SEASON3B::CNewUIOptionWindow::GetRenderLevel()
{
    return m_iRenderLevel;
}
bool SEASON3B::CNewUIOptionWindow::GetRenderAllEffects()
{
    return m_bRenderAllEffects;
}
void SEASON3B::CNewUIOptionWindow::SetAutoAttack(bool bAuto)
{
    m_bAutoAttack = bAuto;
}
bool SEASON3B::CNewUIOptionWindow::IsAutoAttack()
{
    return m_bAutoAttack;
}
void SEASON3B::CNewUIOptionWindow::SetWhisperSound(bool bSound)
{
    m_bWhisperSound = bSound;
}
bool SEASON3B::CNewUIOptionWindow::IsWhisperSound()
{
    return m_bWhisperSound;
}
void SEASON3B::CNewUIOptionWindow::SetSlideHelp(bool bHelp)
{
    m_bSlideHelp = bHelp;
}
bool SEASON3B::CNewUIOptionWindow::IsSlideHelp()
{
    return m_bSlideHelp;
}
void SEASON3B::CNewUIOptionWindow::SetVolumeLevel(int iVolume)
{
    m_iVolumeLevel = iVolume;
}
void SEASON3B::CNewUIOptionWindow::SetRenderLevel(int iRender)
{
    m_iRenderLevel = iRender;
}
void SEASON3B::CNewUIOptionWindow::SetRenderAllEffects(bool bRenderAllEffects)
{
    m_bRenderAllEffects = bRenderAllEffects;
}
void SEASON3B::CNewUIOptionWindow::LoadImages()
{
    LoadBitmap(L"Interface\\newui_button_close.tga", IMAGE_OPTION_BTN_CLOSE, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_msgbox_back.jpg", IMAGE_OPTION_FRAME_BACK, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back03.tga", IMAGE_OPTION_FRAME_DOWN, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_option_top.tga", IMAGE_OPTION_FRAME_UP, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_option_back06(L).tga", IMAGE_OPTION_FRAME_LEFT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_option_back06(R).tga", IMAGE_OPTION_FRAME_RIGHT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_option_line.jpg", IMAGE_OPTION_LINE, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_option_point.tga", IMAGE_OPTION_POINT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_option_check.tga", IMAGE_OPTION_BTN_CHECK, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_option_effect03.tga", IMAGE_OPTION_EFFECT_BACK, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_option_effect04.tga", IMAGE_OPTION_EFFECT_COLOR, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_option_volume01.tga", IMAGE_OPTION_VOLUME_BACK, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_option_volume02.tga", IMAGE_OPTION_VOLUME_COLOR, GL_LINEAR);
}
void SEASON3B::CNewUIOptionWindow::UnloadImages()
{
    DeleteBitmap(IMAGE_OPTION_BTN_CLOSE);
    DeleteBitmap(IMAGE_OPTION_FRAME_BACK);
    DeleteBitmap(IMAGE_OPTION_FRAME_DOWN);
    DeleteBitmap(IMAGE_OPTION_FRAME_UP);
    DeleteBitmap(IMAGE_OPTION_FRAME_LEFT);
    DeleteBitmap(IMAGE_OPTION_FRAME_RIGHT);
    DeleteBitmap(IMAGE_OPTION_LINE);
    DeleteBitmap(IMAGE_OPTION_POINT);
    DeleteBitmap(IMAGE_OPTION_BTN_CHECK);
    DeleteBitmap(IMAGE_OPTION_EFFECT_BACK);
    DeleteBitmap(IMAGE_OPTION_EFFECT_COLOR);
    DeleteBitmap(IMAGE_OPTION_VOLUME_BACK);
    DeleteBitmap(IMAGE_OPTION_VOLUME_COLOR);
}
int SEASON3B::CNewUIOptionWindow::FindCurrentLanguageIndex()
{
    const char* current = I18N::GetCurrentLocale();
    if (current == nullptr)
        return 0;
    for (int i = 0; i < s_NumLanguages; ++i)
    {
        if (std::strcmp(s_Languages[i].code, current) == 0)
            return i;
    }
    return 0;  // default to English
}
int SEASON3B::CNewUIOptionWindow::FindCurrentResolutionIndex()
{
    const int listed = FindListedResolutionIndex((int)WindowWidth, (int)WindowHeight);
    return listed >= 0 ? listed : s_DefaultResolutionIndex;
}
void SEASON3B::CNewUIOptionWindow::ApplyResolution()
{
    const unsigned int newWidth  = s_Resolutions[m_iResolutionIndex].width;
    const unsigned int newHeight = s_Resolutions[m_iResolutionIndex].height;

    // SDL owns the window on every platform, so resize through SDL. The old
    // Windows path drove Win32 SetWindowPos/ChangeDisplaySettings on g_hWnd,
    // which SDL clamped straight back to the current size for a non-resizable
    // window — the resolution only "took" when a windowed/fullscreen toggle
    // reset the window style first (issue #462). MuApplyWindowResolution
    // resizes via SDL regardless of the resizable flag and updates
    // WindowWidth/Height synchronously through HandleWindowResize, so the
    // Save() below records the size the user actually got.
    BeginDisplayChange(newWidth, newHeight, g_bUseWindowMode != FALSE);
}
void SEASON3B::CNewUIOptionWindow::SyncResolutionComboToWindow()
{
    const int listed = FindListedResolutionIndex((int)WindowWidth, (int)WindowHeight);
    if (listed < 0)
        return;
    m_iResolutionIndex = listed;
    m_ResolutionCombo.SetSelectedIndex(listed);
}
void SEASON3B::CNewUIOptionWindow::ApplyWindowModeToggle()
{
    BeginDisplayChange(WindowWidth, WindowHeight, m_bWindowedMode);

    // Consume the in-flight VK_LBUTTON press so the same click doesn't
    // toggle again next frame; the user must release and click again.
    g_pNewKeyInput->SetKeyState(VK_LBUTTON, SEASON3B::CNewKeyInput::KEY_NONE);
}
void SEASON3B::CNewUIOptionWindow::PersistCurrentDisplaySettings()
{
    GameConfig::GetInstance().SetWindowMode(m_bWindowedMode);
    GameConfig::GetInstance().SetWindowSize(WindowWidth, WindowHeight);
    GameConfig::GetInstance().Save();
    ApplyFrameTimingConfiguration();
}
void SEASON3B::CNewUIOptionWindow::AcceptRestartForLanguage()
{
    m_bRestartPromptPending = false;
#if defined(_WIN32)
    // Re-execute ourselves with the original command line (the /u /p connect
    // arguments and the auto-login environment are inherited by the child),
    // then quit so all language-dependent BMD data reloads on the next start.
    wchar_t modulePath[MAX_PATH] = {};
    DWORD   modulePathLen        = GetModuleFileNameW(nullptr, modulePath, MAX_PATH);
    if (modulePathLen == 0 || modulePathLen >= MAX_PATH)  // #MG-28: detect truncation; do not launch a broken target
        return;

    std::wstring commandLine        = GetCommandLineW();
    STARTUPINFOW startupInfo        = {};
    startupInfo.cb                  = sizeof(startupInfo);
    PROCESS_INFORMATION processInfo = {};
    if (CreateProcessW(modulePath, commandLine.empty() ? nullptr : commandLine.data(), nullptr, nullptr, FALSE, 0,
                       nullptr, nullptr, &startupInfo, &processInfo))
    {
        ::CloseHandle(processInfo.hThread);
        ::CloseHandle(processInfo.hProcess);
        ::PostMessage(g_hWnd, WM_DESTROY, 0, 0);
    }
#endif
}
void SEASON3B::CNewUIOptionWindow::ApplyLanguage()
{
    const auto& selected = s_Languages[m_iLanguageIndex];
    const char* code     = selected.code;

    // Persist as wide string so it round-trips cleanly through the existing
    // GameConfig string-IO. Locale codes are ASCII so the conversion is safe.
    std::wstring uiWide(code, code + std::strlen(code));

    // The UI (resx) layer and the BMD data layer are selected independently:
    // [UI] Locale drives I18N, [LOGIN] Language names the Data\Local\<dir>
    // folder loaded at startup.
    const bool         uiChanged      = GameConfig::GetInstance().GetUILocale() != uiWide;
    const std::wstring currentDataDir = GameConfig::GetInstance().GetLanguageSelection();
    const bool         dataChanged    = _wcsicmp(currentDataDir.c_str(), selected.dataDir) != 0;

    // Re-selecting the active combination is a no-op; skip work and disk write.
    if (!uiChanged && !dataChanged)
        return;

    if (uiChanged)
    {
        I18N::SetLocale(code);
        GameConfig::GetInstance().SetUILocale(uiWide);
    }
    if (dataChanged)
    {
        GameConfig::GetInstance().SetLanguageSelection(selected.dataDir);
    }
    mu::pixel::SetRegion(mu::pixel::SelectRegion(uiWide, selected.dataDir));
    GameConfig::GetInstance().Save();
    InitCombos();
    PublishSettingHaptic();

    if (dataChanged)
    {
        // Show the in-game, controller-navigable restart prompt; Yes re-execs
        // the client (AcceptRestartForLanguage), No keeps the session.
        m_bRestartPromptPending = true;
        m_focusNext             = Select(Control::Later);
    }
}
void SEASON3B::CNewUIOptionWindow::BeginDisplayChange(unsigned int width, unsigned int height, bool windowed)
{
    if (m_bDisplayChangePending || width == 0 || height == 0)
        return;

    m_bPreviousWindowedMode = (g_bUseWindowMode != FALSE);
    m_uPreviousWindowWidth  = WindowWidth;
    m_uPreviousWindowHeight = WindowHeight;

    g_bUseWindowMode = windowed ? TRUE : FALSE;
    m_bWindowedMode  = windowed;
    MuApplyWindowResolution(width, height, windowed);
    SyncResolutionComboToWindow();
    ApplyFrameTimingConfiguration();

    m_uDisplayChangeDeadlineMs = SDL_GetTicks() + ConfirmationMs;
    m_bDisplayChangePending    = true;
    m_focusNext                = Select(Control::Revert);
    PublishSettingHaptic();
}
void SEASON3B::CNewUIOptionWindow::AcceptDisplayChange()
{
    if (!m_bDisplayChangePending)
        return;

    m_bDisplayChangePending = false;
    m_focusNext             = m_focusBeforeModal;
    PersistCurrentDisplaySettings();
    Core::Input::GamepadService::Instance().PublishHaptic(Core::Haptics::HapticEvent::Confirmed,
                                                          static_cast<double>(SDL_GetTicks()));
}
void SEASON3B::CNewUIOptionWindow::RevertDisplayChange()
{
    if (!m_bDisplayChangePending)
        return;

    m_bDisplayChangePending = false;
    m_focusNext             = m_focusBeforeModal;
    g_bUseWindowMode        = m_bPreviousWindowedMode ? TRUE : FALSE;
    m_bWindowedMode         = m_bPreviousWindowedMode;
    MuApplyWindowResolution(m_uPreviousWindowWidth, m_uPreviousWindowHeight, m_bPreviousWindowedMode);
    SyncResolutionComboToWindow();
    PersistCurrentDisplaySettings();
    Core::Input::GamepadService::Instance().PublishHaptic(Core::Haptics::HapticEvent::Cancelled,
                                                          static_cast<double>(SDL_GetTicks()));
}
void SEASON3B::CNewUIOptionWindow::UpdateDisplayChange()
{
    if (!m_bDisplayChangePending)
        return;

    if (SDL_GetTicks() >= m_uDisplayChangeDeadlineMs)
        RevertDisplayChange();
}

bool CNewUIOptionWindow::Checked(Control id) const
{
    const auto& cfg = GameConfig::GetInstance();
    const auto& pad = cfg.GetGamepadSettings();
    const auto& h   = cfg.GetHapticSettings();
    switch (id)
    {
        case Control::AutoAttack:
            return m_bAutoAttack;
        case Control::Whisper:
            return m_bWhisperSound;
        case Control::SlideHelp:
            return m_bSlideHelp;
        case Control::AllEffects:
            return m_bRenderAllEffects;
        case Control::Windowed:
            return m_bWindowedMode;
        case Control::VSync:
            return cfg.GetFrameTimingSettings().verticalSync;
        case Control::Pad:
            return pad.enabled;
        case Control::Invert:
            return pad.invertPointerY;
        case Control::Haptic:
            return h.enabled;
        case Control::Combat:
            return h.combatEnabled;
        case Control::UIHaptic:
            return h.uiEnabled;
        case Control::Trade:
            return h.transactionEnabled;
        default:
            return false;
    }
}
void CNewUIOptionWindow::Toggle(Control id)
{
    auto&      cfg = GameConfig::GetInstance();
    const bool on  = !Checked(id);
    auto       pad = cfg.GetGamepadSettings();
    auto       h   = cfg.GetHapticSettings();
    switch (id)
    {
        case Control::AutoAttack:
            m_bAutoAttack = on;
            break;
        case Control::Whisper:
            m_bWhisperSound = on;
            break;
        case Control::SlideHelp:
            m_bSlideHelp = on;
            break;
        case Control::AllEffects:
            m_bRenderAllEffects = on;
            cfg.SetRenderQuality(m_iRenderLevel, on);
            break;
        case Control::Windowed:
            m_bWindowedMode    = on;
            m_focusBeforeModal = Select(id);
            ApplyWindowModeToggle();
            return;
        case Control::VSync: {
            auto fps         = cfg.GetFrameTimingSettings();
            fps.verticalSync = on;
            cfg.SetFrameTimingSettings(fps);
            ApplyFrameTimingConfiguration();
            break;
        }
        case Control::Pad:
        case Control::Invert:
            if (id == Control::Pad)
                pad.enabled = on;
            else
                pad.invertPointerY = on;
            cfg.SetGamepadSettings(pad);
            GamepadService::Instance().SetGamepadSettings(pad);
            break;
        case Control::Haptic:
        case Control::Combat:
        case Control::UIHaptic:
        case Control::Trade:
            if (id == Control::Haptic)
                h.enabled = on;
            if (id == Control::Combat)
                h.combatEnabled = on;
            if (id == Control::UIHaptic)
                h.uiEnabled = on;
            if (id == Control::Trade)
                h.transactionEnabled = on;
            cfg.SetHapticSettings(h);
            GamepadService::Instance().SetHapticSettings(h);
            break;
        default:
            return;
    }
    m_commit.changed();
    FinishEdit();
    PublishSettingHaptic();
}
CNewUIOptionWindow::Range CNewUIOptionWindow::GetRange(Control id) const
{
    const auto& cfg = GameConfig::GetInstance();
    const auto& pad = cfg.GetGamepadSettings();
    switch (id)
    {
        case Control::FrameLimit:
            return {m_sliderFps, std::min(30, m_maxFps), m_maxFps, 5};
        case Control::Sound:
            return {m_iVolumeLevel, 0, 10, 1};
        case Control::Music:
            return {m_iMusicLevel, 0, 10, 1};
        case Control::Effects:
            return {m_iRenderLevel, 0, 4, 1};
        case Control::Stick:
            return {static_cast<int>(std::lround(pad.stickDeadZone * 100)), 0, 95, 1};
        case Control::Trigger:
            return {static_cast<int>(std::lround(pad.triggerDeadZone * 100)), 0, 95, 1};
        case Control::Speed:
            return {static_cast<int>(std::lround(pad.pointerSpeed)), 100, 2000, 25};
        case Control::Intensity:
            return {cfg.GetHapticSettings().intensityPercent, 0, 100, 5};
        default:
            return {0, 0, 1, 1};
    }
}
void CNewUIOptionWindow::SetValue(Control id, int next)
{
    auto&      cfg   = GameConfig::GetInstance();
    const auto range = GetRange(id);
    next             = std::clamp(next, range.min, range.max);
    if (next == range.value)
        return;
    switch (id)
    {
        case Control::FrameLimit:
            m_sliderFps = next;
            SubmitFrameRate(
                next == m_maxFps ? Core::Time::FrameRateMode::DisplayMaximum : Core::Time::FrameRateMode::Fixed, next);
            break;
        case Control::Sound:
            m_iVolumeLevel = next;
            m_SoundOnOff   = next > 0;
            SetEffectVolumeLevel(next);
            cfg.SetSoundVolume(next);
            break;
        case Control::Music:
            m_iMusicLevel = next;
            m_MusicOnOff  = next > 0;
            AudioPlayer::SetMusicVolume(next);
            cfg.SetMusicVolume(next);
            break;
        case Control::Effects:
            m_iRenderLevel = next;
            cfg.SetRenderQuality(next, m_bRenderAllEffects);
            break;
        case Control::Intensity: {
            auto h             = cfg.GetHapticSettings();
            h.intensityPercent = next;
            cfg.SetHapticSettings(h);
            GamepadService::Instance().SetHapticSettings(h);
            break;
        }
        default: {
            auto pad = cfg.GetGamepadSettings();
            if (id == Control::Stick)
                pad.stickDeadZone = next / 100.f;
            else if (id == Control::Trigger)
                pad.triggerDeadZone = next / 100.f;
            else if (id == Control::Speed)
                pad.pointerSpeed = static_cast<float>(next);
            else
                return;
            cfg.SetGamepadSettings(pad);
            GamepadService::Instance().SetGamepadSettings(pad);
            break;
        }
    }
    m_commit.changed();
    PublishSettingHaptic();
}
bool CNewUIOptionWindow::UpdateRows()
{
    for (const auto& item : OptionItems)
    {
        if (!OnTab(item, m_tab) || item.kind == Kind::Combo)
            continue;
        const auto r = row(item.index);
        if (item.kind == Kind::Check)
        {
            if (hit(r) && IsPress(VK_LBUTTON))
            {
                Toggle(item.id);
                return true;
            }
            continue;
        }
        const auto t     = track(r);
        const auto range = GetRange(item.id);
        if (hit(t) && IsPress(VK_LBUTTON))
            m_drag = item.id;
        if (m_drag == item.id)
        {
            const auto mapped = at(t);
            const auto offset = MouseX - mapped.x;
            const double fraction = std::clamp(offset / static_cast<double>(std::max(1, mapped.w - 1)), 0., 1.);
            SetValue(item.id, range.min + static_cast<int>(std::lround(fraction * (range.max - range.min))));
            return true;
        }
        if (hit(r) && MouseWheel)
        {
            const int dir = MouseWheel > 0 ? 1 : -1;
            MouseWheel    = 0;
            SetValue(item.id, range.value + dir * range.step);
            FinishEdit();
            return true;
        }
    }
    return false;
}

void CNewUIOptionWindow::RegisterNode(int id, Rect r)
{
    auto& nav = FocusNavigator::Instance();
    r         = at(r);
    nav.Register(this, id, r.x, r.y, r.w, r.h);
    if (id != m_focusNext)
        return;
    if (nav.SetCurrent(this, id))
    {
        m_focusNext = -1;
        if (!GamepadService::Instance().IsConnected())
            return;
        MouseX = r.x + r.w / 2;
        MouseY = r.y + r.h / 2;
        GamepadService::Instance().SetPointerPosition(static_cast<float>(MouseX), static_cast<float>(MouseY));
    }
}
void CNewUIOptionWindow::RegisterFocusNodes()
{
    if (m_bDisplayChangePending || m_bRestartPromptPending)
    {
        const auto a = m_bDisplayChangePending ? Control::Keep : Control::Restart;
        const auto b = m_bDisplayChangePending ? Control::Revert : Control::Later;
        RegisterNode(Select(a), controlButton(a));
        RegisterNode(Select(b), controlButton(b));
        return;
    }
    if (m_list.capture >= 0)
    {
        if (m_offlineChoice)
            for (int i = 0; i < BindingCount; ++i)
                RegisterNode(ChoiceBase + i, choice(i));
        else
            RegisterNode(BindingBase + m_list.capture, binding(m_list.capture - m_list.first));
        return;
    }
    if (auto* combo = FindOpenCombo())
    {
        combo->RegisterFocusNodes();
        return;
    }
    for (const auto& item : OptionItems)
        if (OnTab(item, m_tab) && item.kind == Kind::Combo && Combo(item.id)->IsFocusRestorePending())
        {
            Combo(item.id)->RegisterFocusNodes();
            return;
        }
    for (int i = 0; i < TabCount; ++i)
        RegisterNode(TabBase + i, tab(i, TabCount));
    if (m_tab == Tab::Bindings)
    {
        for (int i = 0; i < VisibleBindings; ++i)
            RegisterNode(BindingBase + m_list.first + i, binding(i));
        RegisterNode(Select(Control::Reset), controlButton(Control::Reset));
    }
    for (auto& item : OptionItems)
        if (OnTab(item, m_tab))
        {
            if (item.kind == Kind::Combo)
            {
                auto* combo = Combo(item.id);
                combo->RegisterFocusNodes();
                if (m_focusNext == Select(item.id))
                {
                    const auto r = at(value(row(item.index)));
                    FocusNavigator::Instance().SetCurrent(combo, ComboBoxNavigation::FieldFocusId);
                    if (GamepadService::Instance().IsConnected())
                    {
                        MouseX = r.x + r.w / 2;
                        MouseY = r.y + r.h / 2;
                        GamepadService::Instance().SetPointerPosition(MouseX, MouseY);
                    }
                    m_focusNext = -1;
                }
            }
            else
                RegisterNode(Select(item.id), item.kind == Kind::Slider ? track(row(item.index)) : row(item.index));
        }
    if (m_tab == Tab::Controller)
        for (auto c : {Control::ShortTest, Control::LongTest})
            RegisterNode(Select(c), controlButton(c));
    RegisterNode(Select(Control::Close), controlButton(Control::Close));
}
// Called by the same directional repeater as FocusNavigator (D-pad and left stick).
// Scroll a row into view before the next frame registers its focus rectangle.
bool CNewUIOptionWindow::NavigateList(FocusDirection direction)
{
    if (m_bDisplayChangePending || m_bRestartPromptPending || m_list.capture >= 0 || FindOpenCombo())
        return false;
    const auto focused = FocusNavigator::Instance().Current();
    if (!focused || focused->owner != reinterpret_cast<std::uintptr_t>(this))
        return false;
    if (direction == FocusDirection::Left || direction == FocusDirection::Right)
    {
        for (const auto& item : OptionItems)
        {
            if (!OnTab(item, m_tab) || item.kind != Kind::Slider || static_cast<int>(focused->id) != Select(item.id))
                continue;
            const auto range = GetRange(item.id);
            SetValue(item.id, range.value + (direction == FocusDirection::Right ? range.step : -range.step));
            FinishEdit();
            return true;
        }
        return false;
    }
    const int index = static_cast<int>(focused->id) - BindingBase;
    if (m_tab != Tab::Bindings || index < 0 || index >= BindingCount)
        return false;
    const int next = index + (direction == FocusDirection::Down ? 1 : -1);
    if (next < 0 || next >= BindingCount)
        return false;
    m_list.reveal(next);
    m_focusNext = BindingBase + next;
    return true;
}
void CNewUIOptionWindow::BeginBinding(int index)
{
    m_list.arm(index);
    auto& pad       = GamepadService::Instance();
    m_offlineChoice = !pad.IsConnected() || !pad.IsInputEnabled();
    if (m_offlineChoice)
        m_focusNext = ChoiceBase + static_cast<int>(GameConfig::GetInstance().GetGamepadSettings().bindings[index]);
    else
        pad.BeginControlCapture(GamepadControl::Count);  // Esc cancels; all 16 physical controls are assignable.
}
void CNewUIOptionWindow::CancelBinding()
{
    int old = m_list.cancel();
    if (old >= 0)
    {
        m_focusNext = BindingBase + old;
        GamepadService::Instance().RequireNeutralInput();
    }
    m_offlineChoice = false;
    GamepadService::Instance().CancelControlCapture();
}
void CNewUIOptionWindow::ApplyCapturedMapping(int index, GamepadControl control)
{
    auto&     cfg       = GameConfig::GetInstance();
    auto      pad       = cfg.GetGamepadSettings();
    auto      displaced = std::find(pad.bindings.begin(), pad.bindings.end(), control);
    const int other     = static_cast<int>(displaced - pad.bindings.begin());
    CancelBinding();
    if (!RebindGamepadAction(pad.bindings, static_cast<RemappableGamepadAction>(index), control))
        return;
    cfg.SetGamepadSettings(pad);
    GamepadService::Instance().SetGamepadSettings(pad);
    if (other != index && other < BindingCount)
    {
        m_swappedRow = other;
        m_swapUntil  = SDL_GetTicks() + 2500;
    }
    m_commit.changed();
    FinishEdit();
    PublishSettingHaptic();
}
void CNewUIOptionWindow::ResetGamepadBindings()
{
    auto& cfg    = GameConfig::GetInstance();
    auto  pad    = cfg.GetGamepadSettings();
    pad.bindings = DefaultGamepadBindings();
    cfg.SetGamepadSettings(pad);
    GamepadService::Instance().SetGamepadSettings(pad);
    m_swapUntil = 0;
    m_commit.changed();
    FinishEdit();
    m_focusNext = Select(Control::Reset);
    PublishSettingHaptic();
}
bool CNewUIOptionWindow::UpdateBindings()
{
    if (m_tab != Tab::Bindings)
        return false;
    auto& gamepad = GamepadService::Instance();
    if (m_list.capture >= 0)
    {
        if (IsPress(VK_RBUTTON))
        {
            CancelBinding();
            return true;
        }
        if (m_offlineChoice)
        {
            if (!IsPress(VK_LBUTTON))
                return true;
            for (int i = 0; i < BindingCount; ++i)
                if (hit(choice(i)))
                {
                    ApplyCapturedMapping(m_list.capture, static_cast<GamepadControl>(i));
                    return true;
                }
            if (!hit({34, 101, Width - 68, 166}))
                CancelBinding();
        }
        else if (auto result = gamepad.ConsumeCapturedControl())
            ApplyCapturedMapping(m_list.capture, *result);
        else if (!gamepad.IsConnected() || !gamepad.IsCapturingControl())
            CancelBinding();
        return true;
    }
    if (MouseWheel && hit({Margin, 76, Width - 2 * Margin, 256}))
    {
        m_list.scroll(MouseWheel > 0 ? -1 : 1);
        MouseWheel = 0;
        return true;
    }
    if (!IsPress(VK_LBUTTON))
        return false;
    for (int i = 0; i < VisibleBindings; ++i)
        if (hit(binding(i)))
        {
            BeginBinding(m_list.first + i);
            return true;
        }
    for (bool down : {false, true})
        if (hit(scrollButton(down)))
        {
            m_list.scroll(down ? 1 : -1);
            return true;
        }
    if (hit(scrollTrack()))
    {
        m_draggingBindingScroll = true;
        const auto bar          = at(scrollTrack());
        m_list.dragTo(MouseY, bar.y, bar.h);
        return true;
    }
    if (hit(controlButton(Control::Reset)))
    {
        ResetGamepadBindings();
        return true;
    }
    return false;
}
bool CNewUIOptionWindow::UpdateDialog()
{
    if (!m_bDisplayChangePending && !m_bRestartPromptPending)
        return false;
    if (!IsPress(VK_LBUTTON))
        return true;
    if (m_bDisplayChangePending)
    {
        if (hit(controlButton(Control::Keep)))
            AcceptDisplayChange();
        else if (hit(controlButton(Control::Revert)))
            RevertDisplayChange();
    }
    else if (hit(controlButton(Control::Restart)))
    {
        AcceptRestartForLanguage();
        m_focusNext = m_focusBeforeModal;
    }
    else if (hit(controlButton(Control::Later)))
    {
        m_bRestartPromptPending = false;
        m_focusNext             = m_focusBeforeModal;
    }
    return true;
}
bool CNewUIOptionWindow::UpdateMouseEvent()
{
    UpdateDisplayChange();
    RefreshRates();
    PlaceCombos();
    if ((m_drag != Control::Count || m_draggingBindingScroll) &&
        ((!IsRepeat(VK_LBUTTON) && !IsPress(VK_LBUTTON)) || !g_bWndActive))
    {
        FinishEdit();
    }
    RegisterFocusNodes();
    if (UpdateDialog() || (m_list.capture >= 0 && UpdateBindings()))
        return false;
    if (m_draggingBindingScroll)
    {
        const auto bar = at(scrollTrack());
        m_list.dragTo(MouseY, bar.y, bar.h);
        return false;
    }
    if (m_drag != Control::Count)
    {
        UpdateRows();
        return false;
    }
    if (UpdateCombos())
        return false;
    if (IsPress(VK_LBUTTON))
    {
        for (int i = 0; i < TabCount; ++i)
            if (hit(tab(i, TabCount)))
            {
                ChooseTab(static_cast<Tab>(i));
                return false;
            }
        if (hit(controlButton(Control::Close)))
        {
            g_pNewUISystem->Hide(INTERFACE_OPTION);
            return false;
        }
        if (m_tab == Tab::Controller)
            for (auto c : {Control::ShortTest, Control::LongTest})
                if (hit(controlButton(c)))
                {
                    GamepadService::Instance().PublishHaptic(c == Control::ShortTest
                                                                 ? Core::Haptics::HapticEvent::ShortTest
                                                                 : Core::Haptics::HapticEvent::LongTest,
                                                             SDL_GetTicks());
                    return false;
                }
    }
    if (UpdateBindings() || UpdateRows())
        return false;
    return !hit({0, 0, Width, Height});
}
bool CNewUIOptionWindow::UpdateKeyEvent()
{
    if (!g_pNewUISystem->IsVisible(INTERFACE_OPTION))
        return true;
    if (!IsPress(VK_ESCAPE) && !IsPress(VK_RETURN))
        return true;
    const bool escape = IsPress(VK_ESCAPE);
    if (m_bDisplayChangePending)
    {
        if (escape)
            RevertDisplayChange();
        else
            AcceptDisplayChange();
        return false;
    }
    if (!escape)
        return true;
    if (m_list.capture >= 0)
    {
        CancelBinding();
        return false;
    }
    if (m_bRestartPromptPending)
    {
        m_bRestartPromptPending = false;
        m_focusNext             = m_focusBeforeModal;
        return false;
    }
    if (auto* combo = FindOpenCombo())
    {
        combo->CloseAndRestoreFocus();
        return false;
    }
    g_pNewUISystem->Hide(INTERFACE_OPTION);
    PlayBuffer(SOUND_CLICK01);
    return false;
}
bool CNewUIOptionWindow::Update()
{
    UpdateDisplayChange();
    return true;
}

void CNewUIOptionWindow::DrawRows()
{
    for (const auto& item : OptionItems)
    {
        if (!OnTab(item, m_tab))
            continue;
        const auto r = row(item.index);
        Skin::fill(at(r), item.index % 2 ? Skin::Panel : Skin::Row);
        Skin::text(at(label(r)), Caption(item.id));
        const auto v = value(r);
        if (item.kind == Kind::Check)
        {
            const Rect mark{v.x + v.w - 18, v.y + 2, 16, 16};
            Skin::box(at(mark), Checked(item.id) ? Skin::Gold : Skin::Edge, Skin::Dark);
            if (Checked(item.id))
                Skin::fill(at(mark.inset(4)), Skin::Gold);
        }
        else if (item.kind == Kind::Slider)
        {
            const auto t     = track(r);
            const auto range = GetRange(item.id);
            const int  pos   = (range.value - range.min) * (t.w - 5) / std::max(1, range.max - range.min);
            const int  y     = t.y + t.h / 2;
            Skin::fill(at({t.x, y - 1, t.w, 3}), Skin::Edge);
            if (pos > 0)
                Skin::fill(at({t.x, y - 1, pos, 3}), Skin::Accent);
            Skin::box(at({t.x + pos, y - 5, 5, 11}), Skin::Gold, Skin::Ivory);
            wchar_t    buf[24]{};
            const bool percent =
                item.id == Control::Stick || item.id == Control::Trigger || item.id == Control::Intensity;
            const int displayValue = item.id == Control::Effects ? 5 + range.value * 2 : range.value;
            std::swprintf(buf, std::size(buf), percent ? L"%d%%" : L"%d", displayValue);
            Skin::box(at(readout(r)), Skin::Edge, Skin::Dark);
            Skin::text(at(readout(r).inset(2)), buf, Skin::Ivory, true);
        }
    }
    if (m_tab == Tab::Controller)
    {
        for (auto c : {Control::ShortTest, Control::LongTest})
            Skin::button(at(controlButton(c)), Caption(c));
        if (!Touch && GamepadService::Instance().IsConnected() && !GamepadService::Instance().SupportsRumble())
            Skin::text(at({Margin, 365, 285, 22}), I18N::Game::RumbleUnsupported, Skin::Gold);
    }
}
void CNewUIOptionWindow::DrawDiagnostics()
{
    const auto&    p       = GetEffectiveFramePolicy();
    const auto     stats   = GetFrameStatistics();
    const wchar_t* names[] = {I18N::Game::RequestedFrameRate, I18N::Game::EffectiveFrameRate,
                              I18N::Game::DisplayRefreshRate, I18N::Game::ActualFrameRate,
                              I18N::Game::AverageFrameRate,   I18N::Game::OnePercentLow};
    const double   vals[]  = {p.requestedFrameRate, p.effectiveFrameRate, p.displayRefreshRate.hertz,
                              stats.actualFps,      stats.averageFps,     stats.onePercentLowFps};
    Skin::box(at({Margin, 231, Width - 2 * Margin, 112}), Skin::Edge, Skin::Dark);
    for (int i = 0; i < 6; ++i)
    {
        const int x = Margin + 8 + i % 2 * 198, y = 238 + i / 2 * 23;
        wchar_t   num[24];
        std::swprintf(num, std::size(num), L"%.2f", vals[i]);
        Skin::text(at({x, y, 140, 19}), names[i], Skin::Muted);
        Skin::text(at({x + 142, y, 46, 19}), num, Skin::Ivory, true);
    }
    const wchar_t* reason = I18N::Game::FrameLimitFrameLimiter;
    if (stats.sampleCount >= 60 && stats.averageFps > 0 && stats.averageFps < p.effectiveFrameRate * 0.95)
        reason = I18N::Game::FrameLimitPerformanceOrExternal;
    else if (p.reason == Core::Time::FrameLimitReason::VerticalSync)
        reason = I18N::Game::FrameLimitVerticalSync;
    else if (p.reason == Core::Time::FrameLimitReason::DisplayRefreshFallback)
        reason = I18N::Game::FrameLimitDisplayFallback;
    else if (p.reason == Core::Time::FrameLimitReason::Background)
        reason = I18N::Game::FrameLimitBackground;
    else if (Core::Time::HasUnevenVSyncCadence(p))
        reason = I18N::Game::FrameLimitUnevenVSync;
    Skin::text(at({Margin + 8, 311, 125, 22}), I18N::Game::LimitReason, Skin::Muted);
    Skin::text(at({Margin + 137, 311, 245, 22}), reason, Skin::Gold);
}
void CNewUIOptionWindow::DrawBindings()
{
    const auto& map     = GameConfig::GetInstance().GetGamepadSettings().bindings;
    const auto* actions = GetGamepadActionLabels();
    const bool  swapped = SDL_GetTicks() < m_swapUntil;
    Skin::text(at({Margin + 4, 58, Width - 2 * Margin, 19}),
               m_list.capture >= 0 ? I18N::Game::OptionsCapture
               : swapped           ? I18N::Game::OptionsSwapped
                                   : I18N::Game::CurrentMapping,
               Skin::Gold);
    for (int i = 0; i < VisibleBindings; ++i)
    {
        const int  index    = m_list.first + i;
        const auto r        = binding(i);
        const bool selected = index == m_list.capture || (swapped && index == m_swappedRow);
        Skin::box(at(r), selected ? Skin::Gold : Skin::Row,
                  hit(r) ? Skin::Hot : (i % 2 ? Skin::Panel : Skin::Row));
        Skin::text(at({r.x + 8, r.y + 2, r.w - 115, r.h - 4}), actions[index], selected ? Skin::Gold : Skin::Ivory);
        Rect badge{r.x + r.w - 97, r.y + 3, 90, r.h - 6};
        Skin::box(at(badge), Skin::Edge, Skin::Dark);
        Skin::text(at(badge.inset(1)), Badge(map[index]), Skin::Accent, true);
    }
    Skin::button(at(scrollButton(false)), L"\u25B2");
    Skin::button(at(scrollButton(true)), L"\u25BC");
    const bool trackActive = m_draggingBindingScroll || hit(scrollTrack());
    Skin::fill(at({Width - Margin - 10, 105, 4, 197}), trackActive ? Skin::Hot : Skin::Row);
    const int extent = 197 * VisibleBindings / BindingCount;
    Skin::fill(
        at({Width - Margin - 10, 105 + m_list.first * (197 - extent) / (BindingCount - VisibleBindings), 4, extent}),
        Skin::Gold);
    Skin::button(at(controlButton(Control::Reset)), Caption(Control::Reset));
    if (m_offlineChoice)
    {
        Skin::frame(at({34, 101, Width - 68, 166}));
        Skin::text(at({41, 107, Width - 82, 22}), I18N::Game::PhysicalControl, Skin::Gold, true);
        for (int i = 0; i < BindingCount; ++i)
            Skin::button(at(choice(i)), Badge(static_cast<GamepadControl>(i)));
    }
}
void CNewUIOptionWindow::DrawDialog()
{
    if (!m_bDisplayChangePending && !m_bRestartPromptPending)
        return;
    Skin::frame(at(Dialog));
    if (m_bDisplayChangePending)
    {
        const auto now     = SDL_GetTicks();
        unsigned   seconds = now < m_uDisplayChangeDeadlineMs
                                 ? static_cast<unsigned>((m_uDisplayChangeDeadlineMs - now + 999) / 1000)
                                 : 0;
        wchar_t    msg[256]{};
        mu_swprintf_s(msg, I18N::Game::DisplaySettingsConfirmation, seconds);
        Skin::text(at({Dialog.x + 12, 151, Dialog.w - 24, 33}), msg, Skin::Gold, true);
        for (auto c : {Control::Keep, Control::Revert})
            Skin::button(at(controlButton(c)), Caption(c));
    }
    else
    {
        Skin::text(at({Dialog.x + 8, 141, Dialog.w - 16, 23}), I18N::Game::RestartRequiredTitle, Skin::Gold, true);
        Skin::text(at({Dialog.x + 12, 167, Dialog.w - 24, 29}), I18N::Game::RestartLanguageMessage, Skin::Ivory, true);
        for (auto c : {Control::Restart, Control::Later})
            Skin::button(at(controlButton(c)), Caption(c));
    }
}
void CNewUIOptionWindow::UpdateFocus()
{
    if (!GamepadService::Instance().IsConnected())
        return;
    auto current = FocusNavigator::Instance().Current();
    if (!current)
        return;
    if (FindOpenCombo())
        return;
    auto r = Rect{static_cast<int>(current->x), static_cast<int>(current->y), static_cast<int>(current->width),
                  static_cast<int>(current->height)};
    if (!at({0, 0, Width, Height}).contains(r.x, r.y))
        return;
    Skin::fill({r.x, r.y, r.w, 1}, Skin::Gold);
    Skin::fill({r.x, r.y + r.h - 1, r.w, 1}, Skin::Gold);
    Skin::fill({r.x, r.y, 1, r.h}, Skin::Gold);
    Skin::fill({r.x + r.w - 1, r.y, 1, r.h}, Skin::Gold);
}
bool CNewUIOptionWindow::Render()
{
    PlaceCombos();
    EnableAlphaTest();
    Skin::frame(at({0, 0, Width, Height}));
    Skin::text(at({Margin, 5, Width - 2 * Margin, 22}), I18N::Game::Option385, Skin::Gold, true, true);
    for (int i = 0; i < TabCount; ++i)
        Skin::button(at(tab(i, TabCount)), TabCaption(i), static_cast<int>(m_tab) == i);
    Skin::fill(at({Margin, Footer.y - 3, Footer.w, 1}), Skin::Edge);
    Skin::button(at(controlButton(Control::Close)), Caption(Control::Close));
    if (m_tab == Tab::Bindings)
        DrawBindings();
    else
    {
        DrawRows();
        if (m_tab == Tab::Display)
            DrawDiagnostics();
        auto* open = FindOpenCombo();
        for (auto& item : OptionItems)
            if (OnTab(item, m_tab) && item.kind == Kind::Combo && Combo(item.id) != open)
                Combo(item.id)->Render();
        if (open)
            open->Render();  // opaque popup above all controls, including readouts
    }
    DrawDialog();
    UpdateFocus();
    glColor4f(1, 1, 1, 1);
    g_pRenderText->SetFont(g_hFont);
    DisableAlphaBlend();
    return true;
}
