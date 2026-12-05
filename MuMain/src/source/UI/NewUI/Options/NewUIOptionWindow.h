// NewUIOptionWindow.h: interface for the CNewUIOptionWindow class.
//
//////////////////////////////////////////////////////////////////////

#if !defined(AFX_NEWUIOPTIONWINDOW_H__1469FA1D_7C15_4AFE_AD6E_59C303E72BC0__INCLUDED_)
#define AFX_NEWUIOPTIONWINDOW_H__1469FA1D_7C15_4AFE_AD6E_59C303E72BC0__INCLUDED_

#pragma once

#include "UI/NewUI/NewUIManager.h"
#include "UI/NewUI/Inventory/NewUIMyInventory.h"
#include "UI/NewUI/Widgets/NewUIComboBox.h"
#include "Core/Input/GamepadTypes.h"

#include "UI/NewUI/Options/OptionsLayout.h"
#include "Core/Input/FocusNavigator.h"
#include "Core/Time/FrameClock.h"
#include <cstdint>
#include <string>
#include <vector>
#include <array>

namespace SEASON3B
{
class CNewUIOptionWindow : public CNewUIObj
{
#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
public:
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM
    enum IMAGE_LIST
    {
        IMAGE_OPTION_FRAME_BACK = CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK,
        IMAGE_OPTION_BTN_CLOSE  = CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_CLOSE,
        IMAGE_OPTION_FRAME_DOWN = CNewUIMyInventory::IMAGE_INVENTORY_BACK_BOTTOM,

        IMAGE_OPTION_FRAME_UP = BITMAP_OPTION_BEGIN,
        IMAGE_OPTION_FRAME_LEFT,
        IMAGE_OPTION_FRAME_RIGHT,
        IMAGE_OPTION_LINE,
        IMAGE_OPTION_POINT,
        IMAGE_OPTION_BTN_CHECK,
        IMAGE_OPTION_EFFECT_BACK,
        IMAGE_OPTION_EFFECT_COLOR,
        IMAGE_OPTION_VOLUME_BACK,
        IMAGE_OPTION_VOLUME_COLOR,
    };

public:
    CNewUIOptionWindow();
    virtual ~CNewUIOptionWindow();

    bool Create(CNewUIManager* pNewUIMng, int x, int y);
    void Release();

    void SetPos(int x, int y);

    bool UpdateMouseEvent();
    bool UpdateKeyEvent();
    bool Update();
    bool Render();

    float GetLayerDepth();     //. 10.5f
    float GetKeyEventOrder();  // 10.f;

    void OpenningProcess();
    void ClosingProcess();

    void SetAutoAttack(bool bAuto);
    bool IsAutoAttack();
    void SetWhisperSound(bool bSound);
    bool IsWhisperSound();
    void SetSlideHelp(bool bHelp);
    bool IsSlideHelp();
    void SetVolumeLevel(int iVolume);
    int  GetVolumeLevel();
    void SetRenderLevel(int iRender);
    int  GetRenderLevel();
    void SetRenderAllEffects(bool bRenderAllEffects);
    bool GetRenderAllEffects();
    bool IsDisplayChangePending() const { return m_bDisplayChangePending; }

    void OnFocusLost();
    bool NavigateList(Core::Input::FocusDirection direction);
    bool IsRecordingMapping() const { return m_list.capture >= 0 && !m_offlineChoice; }

private:
    using Control              = UI::Options::Control;
    using Tab                  = UI::Options::Tab;
    using Rect                 = UI::Options::Rect;
    CNewUIManager* m_pNewUIMng = nullptr;
    POINT          m_Pos{};
    bool           m_bAutoAttack = true, m_bWhisperSound = false, m_bSlideHelp = true;
    bool           m_bRenderAllEffects = true, m_bWindowedMode = true, m_bDisplayChangePending = false;
    bool           m_bPreviousWindowedMode = true, m_bRestartPromptPending = false, m_offlineChoice = false;
    unsigned int   m_uPreviousWindowWidth = 0, m_uPreviousWindowHeight = 0;
    std::uint64_t  m_uDisplayChangeDeadlineMs = 0, m_nextFeedback = 0, m_swapUntil = 0;
    int m_iVolumeLevel = 0, m_iMusicLevel = 0, m_iRenderLevel = 0, m_iResolutionIndex = 0, m_iLanguageIndex = 0,
        m_iFontIndex                           = 1;
    int                      m_iFrameRateIndex = 0, m_maxFps = 0, m_sliderFps = 60, m_focusNext = -1, m_swappedRow = -1;
    int                      m_focusBeforeModal = -1;
    Tab                      m_tab                   = Tab::Display;
    Control                  m_drag                  = Control::Count;
    bool                     m_draggingBindingScroll = false;
    UI::Options::BindingList m_list;
    UI::Options::SettingsCommit   m_commit;
    CNewUIComboBox                m_ResolutionCombo, m_LanguageCombo, m_FontCombo, m_FrameRateCombo;
    std::vector<int>              m_rates;
    std::vector<std::wstring>     m_rateText;
    std::vector<const wchar_t*>   m_rateLabels;
    std::array<const wchar_t*, 3> m_fontLabels{};
    Rect                          at(Rect r) const;
    bool                          hit(Rect r) const;
    void                          RegisterNode(int id, Rect r);
    void                          RegisterFocusNodes();
    bool                          UpdateDialog();
    void                          DrawDialog();
    bool                          UpdateBindings();
    void                          DrawBindings();
    void                          BeginBinding(int row);
    void                          CancelBinding();
    void                          ApplyCapturedMapping(int row, Core::Input::GamepadControl control);
    void                          ResetGamepadBindings();
    void                          ChooseTab(Tab tab);
    void                          FinishEdit();
    void                          InitCombos();
    void                          PlaceCombos();
    void                          RefreshRates(bool force = false);
    void                          ApplyChoice(Control id);
    CNewUIComboBox*               Combo(Control id);
    CNewUIComboBox*               FindOpenCombo();
    bool                          UpdateCombos();
    bool                          UpdateRows();
    bool                          Checked(Control id) const;
    void                          Toggle(Control id);
    struct Range
    {
        int value, min, max, step;
    };
    Range GetRange(Control id) const;
    void  SetValue(Control id, int value);
    void  DrawRows();
    void  DrawDiagnostics();
    void  SubmitFrameRate(Core::Time::FrameRateMode mode, int fixed);
    void  UpdateFocus();
    void  PublishSettingHaptic();
    void  LoadImages();
    void  UnloadImages();
    void  ApplyResolution();
    int   FindCurrentResolutionIndex();
    void  SyncResolutionComboToWindow();
    void  ApplyWindowModeToggle();
    int   FindCurrentLanguageIndex();
    void  ApplyLanguage();
    void  BeginDisplayChange(unsigned int width, unsigned int height, bool windowed);
    void  PersistCurrentDisplaySettings();
    void  AcceptDisplayChange();
    void  RevertDisplayChange();
    void  UpdateDisplayChange();
    void  AcceptRestartForLanguage();
};
}
#endif
