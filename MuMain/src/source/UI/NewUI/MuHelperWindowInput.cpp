// Purpose: Mu Helper Window Input behavior and layout.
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

bool CNewUIMuHelper::Update()
{
    if (IsVisible())
    {
        int iNumCurOpenTab = m_TabBtn.UpdateMouseEvent();

        if (iNumCurOpenTab == RADIOGROUPEVENT_NONE)
            return true;

        m_iCurrentOpenTab = iNumCurOpenTab;

        if (m_iCurrentOpenTab == 0)
        {
            m_DistanceTimeInput.SetState(UISTATE_NORMAL);
            m_Skill2DelayInput.SetState(UISTATE_NORMAL);
            m_Skill3DelayInput.SetState(UISTATE_NORMAL);
            m_ItemInput.SetState(UISTATE_HIDE);
        }
        else if (m_iCurrentOpenTab == 1)
        {
            m_DistanceTimeInput.SetState(UISTATE_HIDE);
            m_Skill2DelayInput.SetState(UISTATE_HIDE);
            m_Skill3DelayInput.SetState(UISTATE_HIDE);
            m_ItemInput.SetState(UISTATE_NORMAL);
        }
    }
    return true;
}

void CNewUIMuHelper::OpenHelperSubpage(int iButtonId)
{
    if (iButtonId == BUTTON_ID_SKILL2_CONFIG)
    {
        SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_SKILL2_DELAY, false);
        SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_SKILL2_CONDITION, true);
        ApplyConfigFromCheckbox(CHECKBOX_ID_SKILL2_CONDITION, true);
        if (g_pNewUIMuHelperExt)
            g_pNewUIMuHelperExt->Toggle(SUB_PAGE_SKILL2_CONFIG);
    }
    else if (iButtonId == BUTTON_ID_SKILL3_CONFIG)
    {
        SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_SKILL3_DELAY, false);
        SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_SKILL3_CONDITION, true);
        ApplyConfigFromCheckbox(CHECKBOX_ID_SKILL3_CONDITION, true);
        if (g_pNewUIMuHelperExt)
            g_pNewUIMuHelperExt->Toggle(SUB_PAGE_SKILL3_CONFIG);
    }
    else if (iButtonId == BUTTON_ID_POTION_CONFIG_ELF)
    {
        if (g_pNewUIMuHelperExt)
            g_pNewUIMuHelperExt->Toggle(SUB_PAGE_POTION_CONFIG_ELF);
    }
    else if (iButtonId == BUTTON_ID_POTION_CONFIG_SUMMY)
    {
        if (g_pNewUIMuHelperExt)
            g_pNewUIMuHelperExt->Toggle(SUB_PAGE_POTION_CONFIG_SUMMY);
    }
    else if (iButtonId == BUTTON_ID_POTION_CONFIG)
    {
        if (g_pNewUIMuHelperExt)
            g_pNewUIMuHelperExt->Toggle(SUB_PAGE_POTION_CONFIG);
    }
    else if (iButtonId == BUTTON_ID_PARTY_CONFIG)
    {
        if (g_pNewUIMuHelperExt)
            g_pNewUIMuHelperExt->Toggle(SUB_PAGE_PARTY_CONFIG);
    }
    else if (iButtonId == BUTTON_ID_PARTY_CONFIG_ELF)
    {
        if (g_pNewUIMuHelperExt)
            g_pNewUIMuHelperExt->Toggle(SUB_PAGE_PARTY_CONFIG_ELF);
    }
}

void CNewUIMuHelper::ApplyHelperButton(int iButtonId)
{
    g_ConsoleDebug->Write(MCD_NORMAL, L"[MU Helper] Clicked button [%d]", iButtonId);

    if (iButtonId == BUTTON_ID_HUNT_RANGE_ADD)
    {
        ApplyHuntRangeUpdate(1);
    }
    else if (iButtonId == BUTTON_ID_HUNT_RANGE_MINUS)
    {
        ApplyHuntRangeUpdate(-1);
    }
    else if (iButtonId == BUTTON_ID_PICK_RANGE_ADD)
    {
        ApplyLootRangeUpdate(1);
    }
    else if (iButtonId == BUTTON_ID_PICK_RANGE_MINUS)
    {
        ApplyLootRangeUpdate(-1);
    }
    else if (iButtonId == BUTTON_ID_ADD_OTHER_ITEM)
    {
        SaveExtraItem();
    }
    else if (iButtonId == BUTTON_ID_DELETE_OTHER_ITEM)
    {
        RemoveExtraItem();
    }
    else if (iButtonId == BUTTON_ID_EXIT_CONFIG)
    {
        g_pNewUISystem->Hide(INTERFACE_MUHELPER);
        SetFocus(g_hWnd);
        CUITextInputBox::ReleaseFocus();
    }
    else if (iButtonId == BUTTON_ID_INIT_CONFIG)
    {
        InitConfig();
    }
    else if (iButtonId == BUTTON_ID_SAVE_CONFIG)
    {
        SaveConfig();
        g_pNewUISystem->Hide(INTERFACE_MUHELPER);
        SetFocus(g_hWnd);
        CUITextInputBox::ReleaseFocus();
    }

    else
        OpenHelperSubpage(iButtonId);
}

void CNewUIMuHelper::ApplyClickedCheckbox(int iCheckboxId)
{
    bool state = GetCheckBoxCtrlState(m_CheckBoxList, iCheckboxId);
    g_ConsoleDebug->Write(MCD_NORMAL, L"[MU Helper] Clicked checkbox [%d] state[%d]", iCheckboxId, state);

    if (iCheckboxId == CHECKBOX_ID_SKILL2_DELAY)
    {
        if (state == true)
        {
            SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_SKILL2_CONDITION, false);
            g_pNewUISystem->Hide(INTERFACE_MUHELPER_EXT);
        }
    }
    else if (iCheckboxId == CHECKBOX_ID_SKILL2_CONDITION)
    {
        if (state == true)
        {
            SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_SKILL2_DELAY, false);
        }
        else
        {
            g_pNewUISystem->Hide(INTERFACE_MUHELPER_EXT);
        }
    }
    else if (iCheckboxId == CHECKBOX_ID_SKILL3_DELAY)
    {
        if (state == true)
        {
            SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_SKILL3_CONDITION, false);
            g_pNewUISystem->Hide(INTERFACE_MUHELPER_EXT);
        }
    }
    else if (iCheckboxId == CHECKBOX_ID_SKILL3_CONDITION)
    {
        if (state == true)
        {
            SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_SKILL3_DELAY, false);
        }
        else
        {
            g_pNewUISystem->Hide(INTERFACE_MUHELPER_EXT);
        }
    }
    else if (iCheckboxId == CHECKBOX_ID_DR_ATTACK_CEASE)
    {
        SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_DR_ATTACK_CEASE, true);
        SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_DR_ATTACK_AUTO, false);
        SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_DR_ATTACK_TOGETHER, false);
    }
    else if (iCheckboxId == CHECKBOX_ID_DR_ATTACK_AUTO)
    {
        SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_DR_ATTACK_AUTO, true);
        SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_DR_ATTACK_CEASE, false);
        SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_DR_ATTACK_TOGETHER, false);
    }
    else if (iCheckboxId == CHECKBOX_ID_DR_ATTACK_TOGETHER)
    {
        SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_DR_ATTACK_TOGETHER, true);
        SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_DR_ATTACK_CEASE, false);
        SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_DR_ATTACK_AUTO, false);
    }

    ApplyConfigFromCheckbox(iCheckboxId, state);
}

bool CNewUIMuHelper::HandlePrimaryRelease()
{
    int iPrevIndex = m_iSelectedSkillSlot;
    int iIconIndex = UpdateMouseIconList();

    if (iIconIndex != -1 && iIconIndex < MAX_SKILLS_SLOT)
    {
        g_ConsoleDebug->Write(MCD_NORMAL, L"[MU Helper] Clicked skill slot [%d]", iIconIndex);
        m_iSelectedSkillSlot = iIconIndex;

        bool bPrevVisible = g_pNewUISystem->IsVisible(INTERFACE_MUHELPER_SKILL_LIST);

        if (iIconIndex == SKILL_SLOT_SKILL1 || iIconIndex == SKILL_SLOT_SKILL2 || iIconIndex == SKILL_SLOT_SKILL3)
        {
            g_pNewUIMuHelperSkillList->FilterByAttackSkills();
        }
        else
        {
            g_pNewUIMuHelperSkillList->FilterByBuffSkills();
        }

        if (iIconIndex == iPrevIndex && bPrevVisible)
        {
            g_pNewUISystem->Hide(INTERFACE_MUHELPER_SKILL_LIST);
        }
        else
        {
            g_pNewUISystem->Show(INTERFACE_MUHELPER_SKILL_LIST);
        }

        return true;
    }
    else if (iIconIndex == TEXTBOX_IMG_DISTANCE_TIME)
    {
        m_DistanceTimeInput.GiveFocus();
    }
    else if (iIconIndex == TEXTBOX_IMG_SKILL1_TIME)
    {
        m_Skill2DelayInput.GiveFocus();
    }
    else if (iIconIndex == TEXTBOX_IMG_SKILL2_TIME)
    {
        m_Skill3DelayInput.GiveFocus();
    }
    else if (iIconIndex == TEXTBOX_IMG_ADD_EXTRA_ITEM)
    {
        m_ItemInput.GiveFocus();
    }
    else
    {
        SetFocus(g_hWnd);
        CUITextInputBox::ReleaseFocus();
    }

    const auto close = UI::HelperLayout::Close(m_Pos.x, m_Pos.y);
    if (CheckMouseIn(close.x, close.y, close.width, close.height))
    {
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_MUHELPER);
    }
    return false;
}
bool CNewUIMuHelper::UpdateMouseEvent()
{
    // Publish controller focus nodes even while the virtual pointer is still
    // outside the window, otherwise it could never be steered in here.
    RegisterFocusNodes();

    // Ignore events outside MU Helper window
    if (!CheckMouseIn(m_Pos.x, m_Pos.y, WINDOW_WIDTH, WINDOW_HEIGHT))
    {
        return true;
    }

    int iButtonId = UpdateMouseBtnList();
    if (iButtonId != -1)
    {
        ApplyHelperButton(iButtonId);
        return false;
    }

    int iCheckboxId = UpdateMouseBoxList();
    if (iCheckboxId != -1)
    {
        ApplyClickedCheckbox(iCheckboxId);

        return false;
    }

    if (IsRelease(VK_LBUTTON) && HandlePrimaryRelease())
        return false;
    if (IsRelease(VK_RBUTTON))
    {
        int iSlotIndex = UpdateMouseIconList();
        if (iSlotIndex >= 0 &&
            iSlotIndex < 6)  // #MG-25: only real skill slots [0,5]; control IDs 6-9 must not index m_aiSelectedSkills
        {
            g_ConsoleDebug->Write(MCD_NORMAL, L"[MU Helper] Clicked slot slot [%d]", iSlotIndex);
            m_aiSelectedSkills[iSlotIndex] = -1;
            ApplyConfigFromSkillSlot(iSlotIndex, 0);

            if (GetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_COMBO))
            {
                SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_COMBO, false);
                _TempConfig.bUseCombo = false;
            }

            return false;
        }
    }

    if (m_iCurrentOpenTab == 1)
    {
        m_ItemFilter.DoAction();
    }

    return false;
}

bool CNewUIMuHelper::UpdateKeyEvent()
{
    if (IsVisible())
    {
        if (IsPress(VK_ESCAPE) == true)
        {
            g_pNewUISystem->Hide(INTERFACE_MUHELPER);
            g_pNewUISystem->Hide(INTERFACE_MUHELPER_SKILL_LIST);
            //PlayBuffer(SOUND_CLICK01);
            SetFocus(g_hWnd);
            CUITextInputBox::ReleaseFocus();

            return false;
        }
    }
    return true;
}
