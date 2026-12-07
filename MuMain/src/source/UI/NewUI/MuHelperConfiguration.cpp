// Purpose: Mu Helper Configuration behavior and layout.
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
using namespace SEASON3B;
void DrawMuHelperFocusOutline(int x, int y, int w, int h, float pulse);
float MuHelperFocusPulse();

void CNewUIMuHelper::ApplySkillCheckbox(int id, bool bState)
{
    switch (id)
    {
    case CHECKBOX_ID_POTION:
        _TempConfig.bUseHealPotion = bState;
        break;

    case CHECKBOX_ID_LONG_DISTANCE:
        _TempConfig.bLongRangeCounterAttack = bState;
        break;

    case CHECKBOX_ID_ORIG_POSITION:
        _TempConfig.bReturnToOriginalPosition = bState;
        break;

    case CHECKBOX_ID_SKILL2_DELAY:
        _TempConfig.aiSkillCondition[1] &= ~ON_CONDITION;
        _TempConfig.aiSkillCondition[1] =
            bState ? (_TempConfig.aiSkillCondition[1] | ON_TIMER) : (_TempConfig.aiSkillCondition[1] & ~ON_TIMER);
        break;

    case CHECKBOX_ID_SKILL2_CONDITION:
        _TempConfig.aiSkillCondition[1] &= ~ON_TIMER;
        _TempConfig.aiSkillCondition[1] = bState ? (_TempConfig.aiSkillCondition[1] | ON_CONDITION)
                                                 : (_TempConfig.aiSkillCondition[1] & ~ON_CONDITION);
        break;

    case CHECKBOX_ID_SKILL3_DELAY:
        _TempConfig.aiSkillCondition[2] &= ~ON_CONDITION;
        _TempConfig.aiSkillCondition[2] =
            bState ? (_TempConfig.aiSkillCondition[2] | ON_TIMER) : (_TempConfig.aiSkillCondition[2] & ~ON_TIMER);
        break;

    case CHECKBOX_ID_SKILL3_CONDITION:
        _TempConfig.aiSkillCondition[2] &= ~ON_TIMER;
        _TempConfig.aiSkillCondition[2] = bState ? (_TempConfig.aiSkillCondition[2] | ON_CONDITION)
                                                 : (_TempConfig.aiSkillCondition[2] & ~ON_CONDITION);
        break;

    case CHECKBOX_ID_COMBO: {
        if (bState == true)
        {
            if (m_aiSelectedSkills[0] <= 0 || m_aiSelectedSkills[1] <= 0 || m_aiSelectedSkills[2] <= 0)
            {
                g_pSystemLogBox->AddText(I18N::Game::InOrderToUseComboSkill, SEASON3B::TYPE_ERROR_MESSAGE);
                SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_COMBO, false);
            }
        }

        _TempConfig.bUseCombo = GetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_COMBO);
        break;
    }
    }
}

void CNewUIMuHelper::ApplySupportCheckbox(int id, bool bState)
{
    switch (id)
    {
    case CHECKBOX_ID_BUFF_DURATION:
        _TempConfig.bBuffDuration = bState;
        break;

    case CHECKBOX_ID_USE_PET:
        _TempConfig.bUseDarkRaven = bState;
        break;

    case CHECKBOX_ID_DR_ATTACK_CEASE:
        _TempConfig.iDarkRavenMode = PET_ATTACK_CEASE;
        break;

    case CHECKBOX_ID_DR_ATTACK_AUTO:
        _TempConfig.iDarkRavenMode = PET_ATTACK_AUTO;
        break;

    case CHECKBOX_ID_DR_ATTACK_TOGETHER:
        _TempConfig.iDarkRavenMode = PET_ATTACK_TOGETHER;
        break;

    case CHECKBOX_ID_PARTY:
        _TempConfig.bSupportParty = bState;
        break;

    case CHECKBOX_ID_AUTO_HEAL:
        _TempConfig.bAutoHeal = bState;
        break;

    case CHECKBOX_ID_DRAIN_LIFE:
        _TempConfig.bUseDrainLife = bState;
        break;

    }
}

void CNewUIMuHelper::ApplyInventoryCheckbox(int id, bool bState)
{
    switch (id)
    {
    case CHECKBOX_ID_REPAIR_ITEM:
        _TempConfig.bRepairItem = bState;
        break;

    case CHECKBOX_ID_PICK_ALL: {
        if (GetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_PICK_SELECTED))
        {
            SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_PICK_SELECTED, false);
        }
        _TempConfig.bPickAllItems = bState;
        break;
    }

    case CHECKBOX_ID_PICK_SELECTED: {
        if (GetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_PICK_ALL))
        {
            SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_PICK_ALL, false);
        }
        _TempConfig.bPickSelectItems = bState;
        break;
    }

    case CHECKBOX_ID_PICK_JEWEL:
        _TempConfig.bPickJewel = bState;
        break;

    case CHECKBOX_ID_PICK_ANCIENT:
        _TempConfig.bPickAncient = bState;
        break;

    case CHECKBOX_ID_PICK_ZEN:
        _TempConfig.bPickZen = bState;
        break;

    case CHECKBOX_ID_PICK_EXCELLENT:
        _TempConfig.bPickExcellent = bState;
        break;

    case CHECKBOX_ID_ADD_OTHER_ITEM:
        _TempConfig.bPickExtraItems = bState;
        break;

    case CHECKBOX_ID_AUTO_ACCEPT_FRIEND:
        _TempConfig.bAutoAcceptFriend = bState;
        break;

    case CHECKBOX_ID_AUTO_ACCEPT_GUILD:
        _TempConfig.bAutoAcceptGuild = bState;
        break;

    case CHECKBOX_ID_AUTO_DEFEND:
        _TempConfig.bUseSelfDefense = bState;
        break;

    case CHECKBOX_ID_FALLBACK_BASIC_ATTACK:
        _TempConfig.bFallbackBasicAttack = bState;
        break;
    }
}
void CNewUIMuHelper::ApplyConfigFromCheckbox(int iCheckboxId, bool bState)
{
    ApplySkillCheckbox(iCheckboxId, bState);
    ApplySupportCheckbox(iCheckboxId, bState);
    ApplyInventoryCheckbox(iCheckboxId, bState);
}

void CNewUIMuHelper::ApplyConfigFromSkillSlot(int iSlot, int iSkill)
{
    if (iSlot >= 0 && iSlot < 3)
    {
        _TempConfig.aiSkill[iSlot] = iSkill;
    }
    else if (iSlot >= SKILL_SLOT_BUFF1 && iSlot < MAX_SKILLS_SLOT)
    {
        _TempConfig.aiBuff[iSlot - SKILL_SLOT_BUFF1] = iSkill;
    }
}

void CNewUIMuHelper::ApplyHuntRangeUpdate(int iDelta)
{
    _TempConfig.iHuntingRange += iDelta;
    if (_TempConfig.iHuntingRange < 0)
    {
        _TempConfig.iHuntingRange = 0;
    }
    if (_TempConfig.iHuntingRange > MAX_HUNTING_RANGE)
    {
        _TempConfig.iHuntingRange = MAX_HUNTING_RANGE;
    }
}

void CNewUIMuHelper::ApplyLootRangeUpdate(int iDelta)
{
    _TempConfig.iObtainingRange += iDelta;
    if (_TempConfig.iObtainingRange < 1)
    {
        _TempConfig.iObtainingRange = 1;
    }
    if (_TempConfig.iObtainingRange > MAX_OBTAINING_RANGE)
    {
        _TempConfig.iObtainingRange = MAX_OBTAINING_RANGE;
    }
}

void CNewUIMuHelper::SaveExtraItem()
{
    wchar_t wsExtraItem[MAX_ITEM_NAME + 1] = {0};

    m_ItemInput.GetText(wsExtraItem, std::size(wsExtraItem));

    if (wcscmp(wsExtraItem, L"") != 0)
    {
        m_ItemFilter.AddText(wsExtraItem);
        m_ItemFilter.Scrolling(-m_ItemFilter.GetBoxSize());

        _TempConfig.aExtraItems.insert(std::wstring(wsExtraItem));
    }

    int iItemIndex = 0;
    for (const auto& item : _TempConfig.aExtraItems)
    {
        g_ConsoleDebug->Write(MCD_NORMAL, L"%ls", item.c_str());
    }

    m_ItemInput.SetText(L"");
    SetFocus(g_hWnd);
    CUITextInputBox::ReleaseFocus();
}

void CNewUIMuHelper::RemoveExtraItem()
{
    FILTERLIST_TEXT* pText = m_ItemFilter.GetSelectedText();
    if (pText)
    {
        _TempConfig.aExtraItems.erase(std::wstring(pText->m_szPattern));
        m_ItemFilter.DeleteText(pText->m_szPattern);
    }
}

int CNewUIMuHelper::GetIntFromTextInput(wchar_t* pwsInput)
{
    wchar_t* end;

    int value = static_cast<int>(wcstol(pwsInput, &end, 10));  // Base 10

    if (*end != L'\0')
    {
        return 0;
    }

    return value;
}

void CNewUIMuHelper::Reset()
{
    _TempConfig.iHuntingRange = 6;

    _TempConfig.iMaxSecondsAway           = 10;
    _TempConfig.bLongRangeCounterAttack   = false;
    _TempConfig.bReturnToOriginalPosition = true;

    _TempConfig.aiSkill.fill(0);
    _TempConfig.bUseCombo = false;

    _TempConfig.aiSkillInterval.fill(0);

    _TempConfig.aiSkillCondition.fill(0);

    _TempConfig.aiBuff.fill(0);

    _TempConfig.bBuffDuration      = true;
    _TempConfig.bBuffDurationParty = true;
    _TempConfig.iBuffCastInterval  = 0;

    _TempConfig.bAutoHeal           = false;
    _TempConfig.iHealThreshold      = 60;
    _TempConfig.bUseDrainLife       = false;
    _TempConfig.bUseHealPotion      = false;
    _TempConfig.iPotionThreshold    = 40;
    _TempConfig.bSupportParty       = false;
    _TempConfig.bAutoHealParty      = false;
    _TempConfig.iHealPartyThreshold = 60;

    _TempConfig.bUseDarkRaven  = false;
    _TempConfig.iDarkRavenMode = PET_ATTACK_CEASE;
    _TempConfig.bRepairItem    = false;

    _TempConfig.iObtainingRange  = 8;
    _TempConfig.bPickAllItems    = false;
    _TempConfig.bPickSelectItems = false;
    _TempConfig.bPickZen         = false;
    _TempConfig.bPickJewel       = false;
    _TempConfig.bPickExcellent   = false;
    _TempConfig.bPickAncient     = false;
    _TempConfig.bPickExtraItems  = false;
    _TempConfig.aExtraItems.clear();

    ApplyConfig();
}

void CNewUIMuHelper::LoadSavedConfig(const ConfigData& config)
{
    _TempConfig = config;
    ApplyConfig();
}

void CNewUIMuHelper::ApplyConfig()
{
    g_MuHelper.Load(_TempConfig);

    if (g_pNewUIMuHelperExt)
    {
        g_pNewUIMuHelperExt->ApplySavedConfig();
    }

    m_aiSelectedSkills[0] = _TempConfig.aiSkill[0] ? _TempConfig.aiSkill[0] : -1;
    m_aiSelectedSkills[1] = _TempConfig.aiSkill[1] ? _TempConfig.aiSkill[1] : -1;
    m_aiSelectedSkills[2] = _TempConfig.aiSkill[2] ? _TempConfig.aiSkill[2] : -1;
    m_aiSelectedSkills[3] = _TempConfig.aiBuff[0] ? _TempConfig.aiBuff[0] : -1;
    m_aiSelectedSkills[4] = _TempConfig.aiBuff[1] ? _TempConfig.aiBuff[1] : -1;
    m_aiSelectedSkills[5] = _TempConfig.aiBuff[2] ? _TempConfig.aiBuff[2] : -1;

    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_POTION, _TempConfig.bUseHealPotion);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_AUTO_HEAL, _TempConfig.bAutoHeal);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_DRAIN_LIFE, _TempConfig.bUseDrainLife);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_LONG_DISTANCE, _TempConfig.bLongRangeCounterAttack);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_ORIG_POSITION, _TempConfig.bReturnToOriginalPosition);

    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_SKILL2_DELAY, (_TempConfig.aiSkillCondition[1] & ON_TIMER) != 0);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_SKILL2_CONDITION,
                         (_TempConfig.aiSkillCondition[1] & ON_CONDITION) != 0);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_SKILL3_DELAY, (_TempConfig.aiSkillCondition[2] & ON_TIMER) != 0);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_SKILL3_CONDITION,
                         (_TempConfig.aiSkillCondition[2] & ON_CONDITION) != 0);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_COMBO, _TempConfig.bUseCombo);

    wchar_t wsTempNum[MAX_NUMBER_DIGITS + 1];
    memset(wsTempNum, 0, sizeof(wsTempNum));
    std::swprintf(wsTempNum, MAX_NUMBER_DIGITS + 1, L"%d", _TempConfig.iMaxSecondsAway);
    m_DistanceTimeInput.SetText(wsTempNum);

    memset(wsTempNum, 0, sizeof(wsTempNum));
    std::swprintf(wsTempNum, MAX_NUMBER_DIGITS + 1, L"%d", _TempConfig.aiSkillInterval[1]);
    m_Skill2DelayInput.SetText(wsTempNum);

    memset(wsTempNum, 0, sizeof(wsTempNum));
    std::swprintf(wsTempNum, MAX_NUMBER_DIGITS + 1, L"%d", _TempConfig.aiSkillInterval[2]);
    m_Skill3DelayInput.SetText(wsTempNum);

    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_BUFF_DURATION, _TempConfig.bBuffDuration);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_PARTY, _TempConfig.bSupportParty);

    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_USE_PET, _TempConfig.bUseDarkRaven);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_DR_ATTACK_CEASE, _TempConfig.iDarkRavenMode == PET_ATTACK_CEASE);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_DR_ATTACK_AUTO, _TempConfig.iDarkRavenMode == PET_ATTACK_AUTO);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_DR_ATTACK_TOGETHER,
                         _TempConfig.iDarkRavenMode == PET_ATTACK_TOGETHER);

    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_REPAIR_ITEM, _TempConfig.bRepairItem);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_PICK_ALL, _TempConfig.bPickAllItems);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_PICK_SELECTED, _TempConfig.bPickSelectItems);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_PICK_JEWEL, _TempConfig.bPickJewel);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_PICK_ZEN, _TempConfig.bPickZen);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_PICK_EXCELLENT, _TempConfig.bPickExcellent);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_PICK_ANCIENT, _TempConfig.bPickAncient);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_ADD_OTHER_ITEM, _TempConfig.bPickExtraItems);

    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_AUTO_ACCEPT_FRIEND, _TempConfig.bAutoAcceptFriend);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_AUTO_ACCEPT_GUILD, _TempConfig.bAutoAcceptGuild);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_AUTO_DEFEND, _TempConfig.bUseSelfDefense);
    SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_FALLBACK_BASIC_ATTACK, _TempConfig.bFallbackBasicAttack);

    m_ItemFilter.Clear();
    for (const auto& item : _TempConfig.aExtraItems)
    {
        m_ItemFilter.AddText(item.c_str());
    }
}

void CNewUIMuHelper::InitConfig()
{
    Reset();

    if (g_pNewUIMuHelperExt)
        g_pNewUIMuHelperExt->InitConfig();
}

void CNewUIMuHelper::SaveConfig()
{
    wchar_t wsNumberInput[MAX_NUMBER_DIGITS + 1]{};

    m_DistanceTimeInput.GetText(wsNumberInput, std::size(wsNumberInput));
    _TempConfig.iMaxSecondsAway = GetIntFromTextInput(wsNumberInput);

    m_Skill2DelayInput.GetText(wsNumberInput, std::size(wsNumberInput));
    _TempConfig.aiSkillInterval[1] = GetIntFromTextInput(wsNumberInput);

    m_Skill3DelayInput.GetText(wsNumberInput, std::size(wsNumberInput));
    _TempConfig.aiSkillInterval[2] = GetIntFromTextInput(wsNumberInput);

    _TempConfig.aiSkill[0] = m_aiSelectedSkills[0] > 0 ? m_aiSelectedSkills[0] : 0;
    _TempConfig.aiSkill[1] = m_aiSelectedSkills[1] > 0 ? m_aiSelectedSkills[1] : 0;
    _TempConfig.aiSkill[2] = m_aiSelectedSkills[2] > 0 ? m_aiSelectedSkills[2] : 0;
    _TempConfig.aiBuff[0]  = m_aiSelectedSkills[3] > 0 ? m_aiSelectedSkills[3] : 0;
    _TempConfig.aiBuff[1]  = m_aiSelectedSkills[4] > 0 ? m_aiSelectedSkills[4] : 0;
    _TempConfig.aiBuff[2]  = m_aiSelectedSkills[5] > 0 ? m_aiSelectedSkills[5] : 0;

    g_MuHelper.Save(_TempConfig);
}

float CNewUIMuHelper::GetLayerDepth()
{
    return 3.4;
}

float CNewUIMuHelper::GetKeyEventOrder()
{
    return 3.4;
}

void CNewUIMuHelper::Show(bool bShow)
{
    CNewUIObj::Show(bShow);

    if (bShow == false)
    {
        if (g_pNewUIMuHelperExt)
            g_pNewUIMuHelperExt->Show(false);

        if (g_pNewUIMuHelperSkillList)
            g_pNewUIMuHelperSkillList->Show(false);
    }

    SetFocus(g_hWnd);
    CUITextInputBox::ReleaseFocus();
}
