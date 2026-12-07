// 管理选项面板的输入、预览和确认流程。
// RegisterFocusNodes 标记手柄焦点，控件命中与绘制共用参考布局。
// 拖动优先预览；提交、恢复和确认超时必须保留原语义。
// 显示器、窗口和后台实际状态与用户设置不等同。
// OptionLabels 提供当前语言，OptionsSkin 只负责颜色和描画。
#include "stdafx.h"
#include "Core/Platform/BundledFonts.h"
#include "UI/NewUI/Options/OptionsSkin.h"
#include "UI/NewUI/Options/OptionLabels.h"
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

#include "UI/NewUI/Options/OptionsDisplayModes.h"

using namespace UI::Options;
using namespace Core::Input;
#include "UI/NewUI/Options/OptionsControlContract.h"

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
    setup(m_ResolutionCombo, 0, ResolutionLabels.data(), s_NumResolutions, m_iResolutionIndex);
    setup(m_LanguageCombo, 0, LanguageLabels.data(), s_NumLanguages, m_iLanguageIndex);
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
bool CNewUIOptionWindow::Update()
{
    UpdateDisplayChange();
    return true;
}
