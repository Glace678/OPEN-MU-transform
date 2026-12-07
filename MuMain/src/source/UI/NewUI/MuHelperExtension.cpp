// Purpose: Mu Helper Extension behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
#include "stdafx.h"

#include <algorithm>
#include <vector>
#include <array>
#include "I18N/All.h"

#include "UI/Legacy/UIControls.h"
#include "UI/NewUI/HUD/Skills/SkillTooltip.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/NewUIMuHelper.h"
#include "Character/CharacterManager.h"
#include "MUHelper/MuHelper.h"
#include "Core/Input/FocusNavigator.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Textures/ZzzOpenglUtil.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdint>

using namespace MUHelper;

extern unsigned int WindowHeight;
float               ConvertX(float x);
float               ConvertY(float y);

#include "MuHelperControlDefinitions.h"
#include "MuHelperLayout.h"
using namespace SEASON3B;
void DrawMuHelperFocusOutline(int x, int y, int w, int h, float pulse);
float MuHelperFocusPulse();

namespace
{
namespace Layout = UI::HelperLayout;
using Layout::Rect;

bool Hit(Rect r) { return r.width > 0 && SEASON3B::CheckMouseIn(r.x, r.y, r.width, r.height); }

void UpdateThreshold(const void* owner, unsigned id, const Layout::Extension& layout, int& value)
{
    const auto r = layout.Find(id);
    if (!r.width)
        return;
    const int direction = Core::Input::FocusNavigator::Instance().TakeHorizontalAdjustment(owner, id);
    value = std::clamp(value + direction, 0, 10);
    if (!Hit(r))
        return;
    if (MouseWheel != 0)
    {
        value = std::clamp(value + (MouseWheel > 0 ? 1 : -1), 0, 10);
        MouseWheel = 0;
    }
    if (IsRepeat(VK_LBUTTON))
        value = std::clamp((MouseX - r.x) * 10 / (r.width - 1), 0, 10);
}
}

CNewUIMuHelperExt::CNewUIMuHelperExt()
{
    m_pNewUIMng                   = NULL;
    m_Pos.x                       = 0;
    m_Pos.y                       = 0;
    m_iCurrentPage                = -1;
    m_iCurrentHealThreshold       = 0;
    m_iCurrentPartyHealThreshold  = 0;
    m_iCurrentPotionThreshold     = 0;
}

CNewUIMuHelperExt::~CNewUIMuHelperExt()
{
    Release();
}

bool CNewUIMuHelperExt::Create(CNewUIManager* pNewUIMng, int x, int y)
{
    if (NULL == pNewUIMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(INTERFACE_MUHELPER_EXT, this);

    SetPos(x, y);

    LoadImages();

    InitButtons();

    InitCheckBox();

    InitImage();

    InitText();

    ApplySavedConfig();

    Show(false);

    return true;
}

void CNewUIMuHelperExt::Release()
{
    if (m_pNewUIMng)
    {
        UnloadImages();
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
}

void CNewUIMuHelperExt::SetPos(int x, int y)
{
    m_Pos.x = x;
    m_Pos.y = y;
}

void CNewUIMuHelperExt::InitText()
{
    m_BuffTimeInput.Init(g_hWnd, 17, 9, MAX_NUMBER_DIGITS, false);
    m_BuffTimeInput.SetTextColor(255, 0, 0, 0);
    m_BuffTimeInput.SetBackColor(255, 255, 255, 255);
    m_BuffTimeInput.SetFont(g_hFont);
    m_BuffTimeInput.SetState(UISTATE_NORMAL);
    m_BuffTimeInput.SetOption(UIOPTION_NUMBERONLY);
}

void CNewUIMuHelperExt::InitImage() {}

void CNewUIMuHelperExt::InitButtons()
{
    const auto skill = Layout::Extension::Place(Layout::Skill2, m_Pos.x, m_Pos.y);
    const auto party = Layout::Extension::Place(Layout::ElfParty, m_Pos.x, m_Pos.y);
    m_BtnPreConHuntRange.CheckBoxImgState(IMAGE_MACROUI_HELPER_OPTIONBUTTON);
    Layout::PlaceCheck(m_BtnPreConHuntRange, skill.Find(Layout::HuntRange));
    m_BtnPreConHuntRange.ChangeText(&I18N::Game::MonsterWithinHuntingRange);  // "Monster Within Hunting range"

    m_BtnPreConAttacking.CheckBoxImgState(IMAGE_MACROUI_HELPER_OPTIONBUTTON);
    Layout::PlaceCheck(m_BtnPreConAttacking, skill.Find(Layout::Attacking));
    m_BtnPreConAttacking.ChangeText(&I18N::Game::MonsterAttackingMe);  // "Monster Attacking Me"

    m_BtnSubConMoreThanTwo.CheckBoxImgState(IMAGE_MACROUI_HELPER_OPTIONBUTTON);
    Layout::PlaceCheck(m_BtnSubConMoreThanTwo, skill.Find(Layout::Two));
    m_BtnSubConMoreThanTwo.ChangeText(&I18N::Game::MoreThan2Mobs);  // "More Than 2 Mobs"

    m_BtnSubConMoreThanThree.CheckBoxImgState(IMAGE_MACROUI_HELPER_OPTIONBUTTON);
    Layout::PlaceCheck(m_BtnSubConMoreThanThree, skill.Find(Layout::Three));
    m_BtnSubConMoreThanThree.ChangeText(&I18N::Game::MoreThan3Mobs);  // "More Than 3 Mobs"

    m_BtnSubConMoreThanFour.CheckBoxImgState(IMAGE_MACROUI_HELPER_OPTIONBUTTON);
    Layout::PlaceCheck(m_BtnSubConMoreThanFour, skill.Find(Layout::Four));
    m_BtnSubConMoreThanFour.ChangeText(&I18N::Game::MoreThan4Mobs);  // "More Than 4 Mobs"

    m_BtnSubConMoreThanFive.CheckBoxImgState(IMAGE_MACROUI_HELPER_OPTIONBUTTON);
    Layout::PlaceCheck(m_BtnSubConMoreThanFive, skill.Find(Layout::Five));
    m_BtnSubConMoreThanFive.ChangeText(&I18N::Game::MoreThan5Mobs);  // "More Than 5 Mobs"

    m_BtnPartyHeal.CheckBoxImgState(IMAGE_OPTION_BTN_CHECK);
    Layout::PlaceCheck(m_BtnPartyHeal, party.Find(Layout::PartyHeal));
    m_BtnPartyHeal.ChangeText(&I18N::Game::PreferenceOfPartyHeal);  // "Preference of Party Heal"

    m_BtnPartyDuration.CheckBoxImgState(IMAGE_OPTION_BTN_CHECK);
    Layout::PlaceCheck(m_BtnPartyDuration, party.Find(Layout::PartyDuration));
    m_BtnPartyDuration.ChangeText(
        &I18N::Game::BuffDurationForAllPartyMembers);  // "Buff Duration for All Party Members"

    m_BtnSave.ChangeButtonImgState(1, IMAGE_IGS_BUTTON, 1, 0, 1);
    Layout::PlaceButton(m_BtnSave, skill.Find(Layout::Save));
    m_BtnSave.ChangeText(&I18N::Game::SaveSetting);  // "Save Setting"
    m_BtnSave.MoveTextPos(0, -1);
    m_BtnSave.ChangeToolTipText(L"", TRUE);

    m_BtnReset.ChangeButtonImgState(1, IMAGE_IGS_BUTTON, 1, 0, 1);
    Layout::PlaceButton(m_BtnReset, skill.Find(Layout::Reset));
    m_BtnReset.ChangeText(&I18N::Game::Initialization);  // "Initialization"
    m_BtnReset.MoveTextPos(0, -1);
    m_BtnReset.ChangeToolTipText(L"", TRUE);

    m_BtnClose.ChangeButtonImgState(1, IMAGE_BASE_WINDOW_BTN_EXIT, 0, 0, 0);
    Layout::PlaceButton(m_BtnClose, skill.Find(Layout::Exit));
    m_BtnClose.ChangeText(L"");
    m_BtnClose.ChangeToolTipText(&I18N::Game::Close388, TRUE);  // "Close"
}

void CNewUIMuHelperExt::InitCheckBox() {}

void CNewUIMuHelperExt::DrawThreshold(unsigned id, int value, const wchar_t* label)
{
    const auto r = Layout::Extension::Place(m_iCurrentPage, m_Pos.x, m_Pos.y).Find(id);
    RenderHpLevel(r.x, r.y, r.width, r.height, value, label);
}

void CNewUIMuHelperExt::DrawBuffTimeField()
{
    const auto r = Layout::Extension::Place(m_iCurrentPage, m_Pos.x, m_Pos.y).Find(Layout::BuffTime);
    RenderImage(IMAGE_MACROUI_HELPER_INPUTNUMBER, r.x, r.y, r.width, r.height);
    m_BuffTimeInput.Render();
}

void CNewUIMuHelperExt::DrawActivePage(DWORD TextColor)
{
    if (m_iCurrentPage == SUB_PAGE_POTION_CONFIG_ELF)
    {
        g_pRenderText->RenderText(m_Pos.x, m_Pos.y + 13, I18N::Game::AutoRecovery, 190, 0,
                                  RT3_SORT_CENTER);                                   // "Auto Recovery"
        RenderBackPane(m_Pos.x + 12, m_Pos.y + 55, 165, 45, I18N::Game::AutoPotion);  // "Auto Potion"
        DrawThreshold(Layout::PotionBar, m_iCurrentPotionThreshold, I18N::Game::HPStatus);  // "HP Status"

        RenderBackPane(m_Pos.x + 12, m_Pos.y + 120, 165, 45, I18N::Game::AutoHeal);  // "Auto Heal"
        DrawThreshold(Layout::HealBar, m_iCurrentHealThreshold, I18N::Game::HPStatus);  // "HP Status"
    }
    else if (m_iCurrentPage == SUB_PAGE_POTION_CONFIG_SUMMY)
    {
        g_pRenderText->RenderText(m_Pos.x, m_Pos.y + 13, I18N::Game::AutoRecovery, 190, 0,
                                  RT3_SORT_CENTER);                                   // "Auto Recovery"
        RenderBackPane(m_Pos.x + 12, m_Pos.y + 55, 165, 45, I18N::Game::AutoPotion);  // "Auto Potion"
        DrawThreshold(Layout::PotionBar, m_iCurrentPotionThreshold, I18N::Game::HPStatus);  // "HP Status"

        RenderBackPane(m_Pos.x + 12, m_Pos.y + 120, 165, 45, I18N::Game::DrainLife);  // "Drain Life"
        DrawThreshold(Layout::HealBar, m_iCurrentHealThreshold, I18N::Game::HPStatus);  // "HP Status"
    }
    else if (m_iCurrentPage == SUB_PAGE_POTION_CONFIG)
    {
        g_pRenderText->RenderText(m_Pos.x, m_Pos.y + 13, I18N::Game::AutoRecovery, 190, 0,
                                  RT3_SORT_CENTER);                                   // "Auto Recovery"
        RenderBackPane(m_Pos.x + 12, m_Pos.y + 55, 165, 45, I18N::Game::AutoPotion);  // "Auto Potion"

        DrawThreshold(Layout::PotionBar, m_iCurrentPotionThreshold, I18N::Game::HPStatus);
    }
    else if (m_iCurrentPage == SUB_PAGE_SKILL2_CONFIG || m_iCurrentPage == SUB_PAGE_SKILL3_CONFIG)
    {
        g_pRenderText->RenderText(m_Pos.x, m_Pos.y + 13, I18N::Game::ActivationSkill, 190, 0,
                                  RT3_SORT_CENTER);                               // "Activation Skill"
        RenderBackPane(m_Pos.x + 12, m_Pos.y + 55, 165, 45, I18N::Game::PreCon);  // "Pre-con"
        m_BtnPreConHuntRange.Render();
        m_BtnPreConAttacking.Render();

        RenderBackPane(m_Pos.x + 12, m_Pos.y + 120, 165, 45, I18N::Game::SubCon);  // "Sub-con"
        m_BtnSubConMoreThanTwo.Render();
        m_BtnSubConMoreThanThree.Render();
        m_BtnSubConMoreThanFour.Render();
        m_BtnSubConMoreThanFive.Render();
    }

    else if (m_iCurrentPage == SUB_PAGE_PARTY_CONFIG)
    {
        g_pRenderText->RenderText(m_Pos.x, m_Pos.y + 13, I18N::Game::Party, 190, 0, RT3_SORT_CENTER);  // "Party"
        g_pRenderText->SetTextColor(TextColor);
        RenderBackPane(m_Pos.x + 12, m_Pos.y + 55, 165, 45, I18N::Game::BuffSupport);  // Buff Support
        m_BtnPartyDuration.Render();
        g_pRenderText->RenderText(m_Pos.x + 40, m_Pos.y + 97, I18N::Game::TimeSpaceOfCastingBuff, 124, 0,
                                  RT3_SORT_LEFT);  // "Time Space of Casting Buff"
        DrawBuffTimeField();
        g_pRenderText->RenderText(m_Pos.x + 146, m_Pos.y + 97, L"s", 124, 0, RT3_SORT_LEFT);  // "s"
    }
    else if (m_iCurrentPage == SUB_PAGE_PARTY_CONFIG_ELF)
    {
        g_pRenderText->RenderText(m_Pos.x, m_Pos.y + 13, I18N::Game::Party, 190, 0, RT3_SORT_CENTER);  // "Party"
        g_pRenderText->SetTextColor(TextColor);
        RenderBackPane(m_Pos.x + 12, m_Pos.y + 55, 165, 70, I18N::Game::HealSupport);  // Heal Support
        m_BtnPartyHeal.Render();
        DrawThreshold(Layout::PartyHealBar, m_iCurrentPartyHealThreshold,
                      I18N::Game::HPStatusOfPartyMembers);  // "HP Status of Party Members"

        RenderBackPane(m_Pos.x + 12, m_Pos.y + 145, 165, 45, I18N::Game::BuffSupport);  // Buff Support
        m_BtnPartyDuration.Render();
        g_pRenderText->RenderText(m_Pos.x + 40, m_Pos.y + 187, I18N::Game::TimeSpaceOfCastingBuff, 124, 0,
                                  RT3_SORT_LEFT);  // "Time Space of Casting Buff"
        DrawBuffTimeField();
        g_pRenderText->RenderText(m_Pos.x + 146, m_Pos.y + 187, L"s", 124, 0, RT3_SORT_LEFT);  // "s"
    }
}
bool CNewUIMuHelperExt::Render()
{
    EnableAlphaTest();
    glColor4f(1.f, 1.f, 1.f, 1.f);

    DWORD TextColor = g_pRenderText->GetTextColor();

    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetTextColor(0xFFFFFFFF);
    g_pRenderText->SetBgColor(0);

    RenderImage(IMAGE_BASE_WINDOW_BACK, m_Pos.x, m_Pos.y, float(WINDOW_WIDTH), float(WINDOW_HEIGHT));
    RenderImage(IMAGE_BASE_WINDOW_TOP, m_Pos.x, m_Pos.y, float(WINDOW_WIDTH), 64.f);
    RenderImage(IMAGE_BASE_WINDOW_LEFT, m_Pos.x, m_Pos.y + 64.f, 21.f, float(WINDOW_HEIGHT) - 64.f - 45.f);
    RenderImage(IMAGE_BASE_WINDOW_RIGHT, m_Pos.x + float(WINDOW_WIDTH) - 21.f, m_Pos.y + 64.f, 21.f,
                float(WINDOW_HEIGHT) - 64.f - 45.f);
    RenderImage(IMAGE_BASE_WINDOW_BOTTOM, m_Pos.x, m_Pos.y + float(WINDOW_HEIGHT) - 45.f, float(WINDOW_WIDTH), 45.f);

    g_pRenderText->SetFont(g_hFontBold);

    DrawActivePage(TextColor);

    m_BtnSave.Render();
    m_BtnReset.Render();
    m_BtnClose.Render();

    RenderFocusHighlight();

    DisableAlphaBlend();

    return true;
}

void CNewUIMuHelperExt::RegisterFocusNodes()
{
    const auto layout = Layout::Extension::Place(m_iCurrentPage, m_Pos.x, m_Pos.y);
    auto& focus = Core::Input::FocusNavigator::Instance();
    for (unsigned i = 0; i < layout.count; ++i)
    {
        const auto& [id, r] = layout.controls[i];
        const bool slider = id == Layout::PotionBar || id == Layout::HealBar || id == Layout::PartyHealBar;
        Layout::Publish(focus, this, id, r, slider);
    }
}

void CNewUIMuHelperExt::RenderFocusHighlight()
{
    const auto node = Core::Input::FocusNavigator::Instance().Current();
    if (node && node->owner == reinterpret_cast<std::uintptr_t>(this))
        DrawMuHelperFocusOutline(node->x, node->y, node->width, node->height, MuHelperFocusPulse());
}

void CNewUIMuHelperExt::RenderHpLevel(int x, int y, int width, int height, int level, const wchar_t* pszLabel)
{
    RenderImage(IMAGE_OPTION_VOLUME_BACK, x, y, 124.f, 16.f);
    if (level > 0)
    {
        RenderImage(IMAGE_OPTION_VOLUME_COLOR, x, y, 124.f * 0.1f * (level), 16.f);
    }
    g_pRenderText->RenderText(x, y + 18, pszLabel, width, 0, RT3_SORT_CENTER);
}

void CNewUIMuHelperExt::RenderBackPane(int x, int y, int width, int height, const wchar_t* pszHeader)
{
    DWORD TextColor   = g_pRenderText->GetTextColor();
    int   headerWidth = 65;

    EnableAlphaTest();
    glColor4f(0.0, 0.0, 0.0, 0.4f);
    RenderColor(x + 3.f, y + 2.f, headerWidth - 7.f, 18.f, 0.0, 0);           // shade for top box
    RenderColor(x + 3.f, y + 2.f + 18.f, width - 7.f, height - 7.f, 0.0, 0);  // shade for bottom box
    EndRenderColor();

    // Top box (tab) without bottom line
    RenderImage(IMAGE_TABLE_TOP_LEFT, x, y, 14.0, 14.0);                                  // Top-left corner of the tab
    RenderImage(IMAGE_TABLE_TOP_RIGHT, (x + headerWidth) - 14.f, y, 14.0, 14.0);          // Top-right corner of the tab
    RenderImage(IMAGE_TABLE_TOP_PIXEL, x + 6.f, y, (headerWidth - 12.f), 14.0);           // Top edge of the tab
    RenderImage(IMAGE_TABLE_RIGHT_PIXEL, (x + headerWidth) - 14.f, y + 6.f, 14.0, 14.0);  // Right edge of the tab

    // Bottom box without top line
    RenderImage(IMAGE_TABLE_TOP_RIGHT, (x + width) - 14.f, y + 18.f, 14.0, 14.0);     // Main box top-right corner
    RenderImage(IMAGE_TABLE_BOTTOM_LEFT, x, (y + height + 18.f) - 14.f, 14.0, 14.0);  // Main box bottom-left corner
    RenderImage(IMAGE_TABLE_BOTTOM_RIGHT, (x + width) - 14.f, (y + height + 18.f) - 14.f, 14.0,
                14.0);                                                            // Main box bottom-right corner
    RenderImage(IMAGE_TABLE_TOP_PIXEL, x + 2.f, y + 18.f, (width - 12.f), 14.0);  // Top edge of main box
    RenderImage(IMAGE_TABLE_RIGHT_PIXEL, (x + width) - 14.f, y + 24.f, 14.0,
                (height - 14.f));  // Right edge of main box
    RenderImage(IMAGE_TABLE_BOTTOM_PIXEL, x + 6.f, (y + height + 18.f) - 14.f, (width - 12.f),
                14.0);  // Bottom edge of main box

    // Left line to connect top box and bottom box
    RenderImage(IMAGE_TABLE_LEFT_PIXEL, x, y + 6.f, 14.0, (height));  // Connecting left edge

    // Header inside top box
    g_pRenderText->SetTextColor(TextColor);
    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->RenderText(x + 10.f, y + 6.f, pszHeader, headerWidth, 0, RT3_SORT_LEFT);
}

void CNewUIMuHelperExt::LoadImages()
{
    LoadBitmap(L"Interface\\MacroUI\\MacroUI_RangeMinus.tga", IMAGE_MACROUI_HELPER_RAGEMINUS, GL_LINEAR, GL_CLAMP, 1,
               0);
    LoadBitmap(L"Interface\\MacroUI\\MacroUI_OptionButton.tga", IMAGE_MACROUI_HELPER_OPTIONBUTTON, GL_LINEAR, GL_CLAMP,
               1, 0);
    LoadBitmap(L"Interface\\MacroUI\\MacroUI_InputNumber.tga", IMAGE_MACROUI_HELPER_INPUTNUMBER, GL_LINEAR, GL_CLAMP, 1,
               0);
    LoadBitmap(L"Interface\\MacroUI\\MacroUI_InputString.tga", IMAGE_MACROUI_HELPER_INPUTSTRING, GL_LINEAR, GL_CLAMP, 1,
               0);
    //--
    LoadBitmap(L"Interface\\InGameShop\\Ingame_Bt03.tga", IMAGE_IGS_BUTTON, GL_LINEAR, GL_CLAMP, 1, 0);
}

void CNewUIMuHelperExt::UnloadImages()
{
    DeleteBitmap(IMAGE_MACROUI_HELPER_RAGEMINUS);
    DeleteBitmap(IMAGE_MACROUI_HELPER_OPTIONBUTTON);
    DeleteBitmap(IMAGE_MACROUI_HELPER_INPUTNUMBER);
    DeleteBitmap(IMAGE_MACROUI_HELPER_INPUTSTRING);
    //--
    DeleteBitmap(IMAGE_IGS_BUTTON);
}

void CNewUIMuHelperExt::UpdateSkillConditions()
{
    int iSkillIndex = m_iCurrentPage == SUB_PAGE_SKILL2_CONFIG ? 1 : 2;  // SKill 2 : Skill 3

    if (m_BtnPreConHuntRange.UpdateMouseEvent())
    {
        m_BtnPreConHuntRange.RegisterBoxState(true);
        m_BtnPreConAttacking.RegisterBoxState(!m_BtnPreConHuntRange.GetBoxState());

        // Clear other precondition bits and set the bit for "Hunt Range"
        _TempConfig.aiSkillCondition[iSkillIndex] =
            (_TempConfig.aiSkillCondition[iSkillIndex] & MUHELPER_SKILL_PRECON_CLEAR) | ON_MOBS_NEARBY;
    }
    else if (m_BtnPreConAttacking.UpdateMouseEvent())
    {
        m_BtnPreConAttacking.RegisterBoxState(true);
        m_BtnPreConHuntRange.RegisterBoxState(!m_BtnPreConAttacking.GetBoxState());

        // Clear other precondition bits and set the bit for "Attacking"
        _TempConfig.aiSkillCondition[iSkillIndex] =
            (_TempConfig.aiSkillCondition[iSkillIndex] & MUHELPER_SKILL_PRECON_CLEAR) | ON_MOBS_ATTACKING;
    }
    else if (m_BtnSubConMoreThanTwo.UpdateMouseEvent())
    {
        m_BtnSubConMoreThanTwo.RegisterBoxState(true);
        m_BtnSubConMoreThanThree.RegisterBoxState(false);
        m_BtnSubConMoreThanFour.RegisterBoxState(false);
        m_BtnSubConMoreThanFive.RegisterBoxState(false);

        // Clear other bits and set the bit for "More Than Two Mobs"
        _TempConfig.aiSkillCondition[iSkillIndex] =
            (_TempConfig.aiSkillCondition[iSkillIndex] & MUHELPER_SKILL_SUBCON_CLEAR) | ON_MORE_THAN_TWO_MOBS;
    }
    else if (m_BtnSubConMoreThanThree.UpdateMouseEvent())
    {
        m_BtnSubConMoreThanTwo.RegisterBoxState(false);
        m_BtnSubConMoreThanThree.RegisterBoxState(true);
        m_BtnSubConMoreThanFour.RegisterBoxState(false);
        m_BtnSubConMoreThanFive.RegisterBoxState(false);

        // Clear other bits and set the bit for "More Than Three Mobs"
        _TempConfig.aiSkillCondition[iSkillIndex] =
            (_TempConfig.aiSkillCondition[iSkillIndex] & MUHELPER_SKILL_SUBCON_CLEAR) | ON_MORE_THAN_THREE_MOBS;
    }
    else if (m_BtnSubConMoreThanFour.UpdateMouseEvent())
    {
        m_BtnSubConMoreThanTwo.RegisterBoxState(false);
        m_BtnSubConMoreThanThree.RegisterBoxState(false);
        m_BtnSubConMoreThanFour.RegisterBoxState(true);
        m_BtnSubConMoreThanFive.RegisterBoxState(false);

        // Clear other bits and set the bit for "More Than Four Mobs"
        _TempConfig.aiSkillCondition[iSkillIndex] =
            (_TempConfig.aiSkillCondition[iSkillIndex] & MUHELPER_SKILL_SUBCON_CLEAR) | ON_MORE_THAN_FOUR_MOBS;
    }
    else if (m_BtnSubConMoreThanFive.UpdateMouseEvent())
    {
        m_BtnSubConMoreThanTwo.RegisterBoxState(false);
        m_BtnSubConMoreThanThree.RegisterBoxState(false);
        m_BtnSubConMoreThanFour.RegisterBoxState(false);
        m_BtnSubConMoreThanFive.RegisterBoxState(true);

        // Clear other bits and set the bit for "More Than Five Mobs"
        _TempConfig.aiSkillCondition[iSkillIndex] =
            (_TempConfig.aiSkillCondition[iSkillIndex] & MUHELPER_SKILL_SUBCON_CLEAR) | ON_MORE_THAN_FIVE_MOBS;
    }
}
bool CNewUIMuHelperExt::Update()
{
    if (IsVisible())
    {
        if (m_iCurrentPage == SUB_PAGE_SKILL2_CONFIG || m_iCurrentPage == SUB_PAGE_SKILL3_CONFIG)
        {
            UpdateSkillConditions();
        }

        if (m_iCurrentPage == SUB_PAGE_PARTY_CONFIG_ELF)
        {
            if (m_BtnPartyHeal.UpdateMouseEvent())
            {
                _TempConfig.bAutoHealParty = m_BtnPartyHeal.GetBoxState();
            }
        }

        if (m_iCurrentPage == SUB_PAGE_PARTY_CONFIG || m_iCurrentPage == SUB_PAGE_PARTY_CONFIG_ELF)
        {
            if (m_BtnPartyDuration.UpdateMouseEvent())
            {
                _TempConfig.bBuffDurationParty = m_BtnPartyDuration.GetBoxState();
            }
        }

        if (m_BtnClose.UpdateMouseEvent())
        {
            g_pNewUISystem->Hide(INTERFACE_MUHELPER_EXT);
        }
        else if (m_BtnSave.UpdateMouseEvent())
        {
            Save();
            g_pNewUISystem->Hide(INTERFACE_MUHELPER_EXT);
        }
        else if (m_BtnReset.UpdateMouseEvent())
        {
            Reset();
        }
    }
    return true;
}

bool CNewUIMuHelperExt::UpdateMouseEvent()
{
    RegisterFocusNodes();
    if (!CheckMouseIn(m_Pos.x, m_Pos.y, WINDOW_WIDTH, WINDOW_HEIGHT))
        return true;
    const auto layout = Layout::Extension::Place(m_iCurrentPage, m_Pos.x, m_Pos.y);
    UpdateThreshold(this, Layout::PotionBar, layout, m_iCurrentPotionThreshold);
    UpdateThreshold(this, Layout::HealBar, layout, m_iCurrentHealThreshold);
    UpdateThreshold(this, Layout::PartyHealBar, layout, m_iCurrentPartyHealThreshold);
    const auto field = layout.Find(Layout::BuffTime);
    if (field.width > 0 && IsRelease(VK_LBUTTON))
    {
        if (Hit(field))
            m_BuffTimeInput.GiveFocus();
        else
            CUITextInputBox::ReleaseFocus();
    }
    return false;
}

bool CNewUIMuHelperExt::UpdateKeyEvent()
{
    if (IsVisible())
    {
        if (IsPress(VK_ESCAPE) == true)
        {
            g_pNewUISystem->Hide(INTERFACE_MUHELPER_EXT);
            //PlayBuffer(SOUND_CLICK01);

            return false;
        }
    }
    return true;
}

float CNewUIMuHelperExt::GetLayerDepth()
{
    return 3.4;
}

float CNewUIMuHelperExt::GetKeyEventOrder()
{
    return 3.4;
}

void CNewUIMuHelperExt::Toggle(int iPageId)
{
    int iPrevPage  = m_iCurrentPage;
    m_iCurrentPage = iPageId;
    const auto layout = Layout::Extension::Place(m_iCurrentPage, m_Pos.x, m_Pos.y);

    if (IsVisible() && m_iCurrentPage == iPrevPage)
    {
        m_iCurrentPage = -1;
        this->Show(false);
        return;
    }

    if (m_iCurrentPage == SUB_PAGE_SKILL2_CONFIG || m_iCurrentPage == SUB_PAGE_SKILL3_CONFIG)
    {
        int iSkillIndex = m_iCurrentPage == SUB_PAGE_SKILL2_CONFIG ? 1 : 2;
        m_BtnPreConHuntRange.RegisterBoxState(_TempConfig.aiSkillCondition[iSkillIndex] & ON_MOBS_NEARBY);
        m_BtnPreConAttacking.RegisterBoxState(_TempConfig.aiSkillCondition[iSkillIndex] & ON_MOBS_ATTACKING);
        m_BtnSubConMoreThanTwo.RegisterBoxState(_TempConfig.aiSkillCondition[iSkillIndex] & ON_MORE_THAN_TWO_MOBS);
        m_BtnSubConMoreThanThree.RegisterBoxState(_TempConfig.aiSkillCondition[iSkillIndex] & ON_MORE_THAN_THREE_MOBS);
        m_BtnSubConMoreThanFour.RegisterBoxState(_TempConfig.aiSkillCondition[iSkillIndex] & ON_MORE_THAN_FOUR_MOBS);
        m_BtnSubConMoreThanFive.RegisterBoxState(_TempConfig.aiSkillCondition[iSkillIndex] & ON_MORE_THAN_FIVE_MOBS);
    }
    else if (m_iCurrentPage == SUB_PAGE_POTION_CONFIG || m_iCurrentPage == SUB_PAGE_POTION_CONFIG_ELF ||
             m_iCurrentPage == SUB_PAGE_POTION_CONFIG_SUMMY)
    {
        m_iCurrentPotionThreshold = _TempConfig.iPotionThreshold / 10;
        m_iCurrentHealThreshold   = _TempConfig.iHealThreshold / 10;
    }
    else if (m_iCurrentPage == SUB_PAGE_PARTY_CONFIG)
    {
        Layout::PlaceCheck(m_BtnPartyDuration, layout.Find(Layout::PartyDuration));
        m_BtnPartyDuration.RegisterBoxState(_TempConfig.bBuffDurationParty);
        m_iCurrentPartyHealThreshold = _TempConfig.iHealPartyThreshold / 10;

        wchar_t wsBuffTime[MAX_NUMBER_DIGITS + 1] = {0};
        std::swprintf(wsBuffTime, MAX_NUMBER_DIGITS + 1, L"%d", _TempConfig.iBuffCastInterval);
        m_BuffTimeInput.SetText(wsBuffTime);
        const auto field = layout.Find(Layout::BuffTime);
        m_BuffTimeInput.SetPosition(field.x + 2, field.y + 4);
    }
    else if (m_iCurrentPage == SUB_PAGE_PARTY_CONFIG_ELF)
    {
        m_BtnPartyHeal.RegisterBoxState(_TempConfig.bAutoHealParty);

        Layout::PlaceCheck(m_BtnPartyDuration, layout.Find(Layout::PartyDuration));
        m_BtnPartyDuration.RegisterBoxState(_TempConfig.bBuffDurationParty);
        m_iCurrentPartyHealThreshold = _TempConfig.iHealPartyThreshold / 10;

        wchar_t wsBuffTime[MAX_NUMBER_DIGITS + 1] = {0};
        std::swprintf(wsBuffTime, MAX_NUMBER_DIGITS + 1, L"%d", _TempConfig.iBuffCastInterval);
        m_BuffTimeInput.SetText(wsBuffTime);
        const auto field = layout.Find(Layout::BuffTime);
        m_BuffTimeInput.SetPosition(field.x + 2, field.y + 4);
    }

    this->Show(true);
}

void CNewUIMuHelperExt::Save()
{
    wchar_t wsNumberInput[MAX_NUMBER_DIGITS + 1]{};

    m_BuffTimeInput.GetText(wsNumberInput, std::size(wsNumberInput));
    _TempConfig.iBuffCastInterval = CNewUIMuHelper::GetIntFromTextInput(wsNumberInput);

    _TempConfig.iPotionThreshold    = m_iCurrentPotionThreshold * 10;
    _TempConfig.iHealThreshold      = m_iCurrentHealThreshold * 10;
    _TempConfig.iHealPartyThreshold = m_iCurrentPartyHealThreshold * 10;
}

void CNewUIMuHelperExt::ApplySavedConfig()
{
    m_iCurrentPotionThreshold    = _TempConfig.iPotionThreshold / 10;
    m_iCurrentHealThreshold      = _TempConfig.iHealThreshold / 10;
    m_iCurrentPartyHealThreshold = _TempConfig.iHealPartyThreshold / 10;
}

// Called by the "Initialization" button from the main page
void CNewUIMuHelperExt::InitConfig()
{
    _TempConfig.iPotionThreshold    = 40;
    _TempConfig.iHealThreshold      = 60;
    _TempConfig.iBuffCastInterval   = 0;
    _TempConfig.iHealPartyThreshold = 60;
    _TempConfig.bAutoHealParty      = false;
    _TempConfig.bBuffDurationParty  = false;
}

// Called by the "Initialization" button from the sub page
void CNewUIMuHelperExt::Reset()
{
    if (m_iCurrentPage == SUB_PAGE_SKILL2_CONFIG || m_iCurrentPage == SUB_PAGE_SKILL3_CONFIG)
    {
        int iSkillIndex = m_iCurrentPage == SUB_PAGE_SKILL2_CONFIG ? 1 : 2;

        _TempConfig.aiSkillCondition[iSkillIndex] = static_cast<int>(ON_MOBS_NEARBY) | ON_MORE_THAN_TWO_MOBS;

        m_BtnPreConHuntRange.RegisterBoxState(_TempConfig.aiSkillCondition[iSkillIndex] & ON_MOBS_NEARBY);
        m_BtnPreConAttacking.RegisterBoxState(_TempConfig.aiSkillCondition[iSkillIndex] & ON_MOBS_ATTACKING);
        m_BtnSubConMoreThanTwo.RegisterBoxState(_TempConfig.aiSkillCondition[iSkillIndex] & ON_MORE_THAN_TWO_MOBS);
        m_BtnSubConMoreThanThree.RegisterBoxState(_TempConfig.aiSkillCondition[iSkillIndex] & ON_MORE_THAN_THREE_MOBS);
        m_BtnSubConMoreThanFour.RegisterBoxState(_TempConfig.aiSkillCondition[iSkillIndex] & ON_MORE_THAN_FOUR_MOBS);
        m_BtnSubConMoreThanFive.RegisterBoxState(_TempConfig.aiSkillCondition[iSkillIndex] & ON_MORE_THAN_FIVE_MOBS);
    }
    else if (m_iCurrentPage == SUB_PAGE_POTION_CONFIG || m_iCurrentPage == SUB_PAGE_POTION_CONFIG_ELF ||
             m_iCurrentPage == SUB_PAGE_POTION_CONFIG_SUMMY)
    {
        _TempConfig.iPotionThreshold = 0;
        _TempConfig.iHealThreshold   = 0;

        m_iCurrentPotionThreshold = _TempConfig.iPotionThreshold / 10;
        m_iCurrentHealThreshold   = _TempConfig.iHealThreshold / 10;
    }
}
