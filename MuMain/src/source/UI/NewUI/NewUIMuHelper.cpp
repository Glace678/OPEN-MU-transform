// Purpose: New UI Mu Helper behavior and layout.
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
ConfigData _TempConfig;
void DrawMuHelperFocusOutline(int x, int y, int w, int h, float pulse);
float MuHelperFocusPulse();

CNewUIMuHelper::CNewUIMuHelper()
{
    m_pNewUIMng = NULL;
    m_Pos.x = m_Pos.y       = 0;
    m_SubPos.x = m_SubPos.y = 0;
    m_ButtonList.clear();

    m_iCurrentOpenTab    = 0;
    m_iCurrentOpenSubWin = 0;
    m_bSubWinOpen        = false;

    m_iSelectedSkillSlot = 0;
    m_aiSelectedSkills.fill(-1);
}

CNewUIMuHelper::~CNewUIMuHelper()
{
    Release();
}

bool CNewUIMuHelper::Create(CNewUIManager* pNewUIMng, int x, int y)
{
    if (NULL == pNewUIMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(INTERFACE_MUHELPER, this);

    SetPos(x, y);

    LoadImages();

    InitButtons();

    InitCheckBox();

    InitImage();

    InitText();

    InitTextboxInput();

    Show(false);

    return true;
}

void CNewUIMuHelper::Release()
{
    for (auto& kv : m_ButtonList)
    {
        SafeDelete(kv.second.btn);
    }
    m_ButtonList.clear();

    for (auto& kv : m_CheckBoxList)
    {
        SafeDelete(kv.second.box);
    }
    m_CheckBoxList.clear();

    if (m_pNewUIMng)
    {
        UnloadImages();
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
}

void CNewUIMuHelper::SetPos(int x, int y)
{
    m_Pos.x = x;
    m_Pos.y = y;
}

void CNewUIMuHelper::InitButtons()
{
    std::list<const wchar_t* const*> ltext;
    ltext.push_back(&I18N::Game::Hunting);
    ltext.push_back(&I18N::Game::Obtaining);
    ltext.push_back(&I18N::Game::OtherSettings);

    m_TabBtn.CreateRadioGroup(3, IMAGE_WINDOW_TAB_BTN, TRUE);
    m_TabBtn.ChangeRadioText(ltext);
    const auto tab = UI::HelperLayout::Tab(0, m_Pos.x, m_Pos.y);
    m_TabBtn.ChangeRadioButtonInfo(true, tab.x, tab.y, tab.width, tab.height);
    m_TabBtn.ChangeFrame(m_iCurrentOpenTab);

    InsertButton(IMAGE_CHAINFO_BTN_STAT, m_Pos.x + 56, m_Pos.y + 78, 16, 15, 0, 0, 0, 0, nullptr, nullptr,
                 BUTTON_ID_HUNT_RANGE_ADD, 0);
    InsertButton(IMAGE_MACROUI_HELPER_RAGEMINUS, m_Pos.x + 56, m_Pos.y + 97, 16, 15, 0, 0, 0, 0, nullptr, nullptr,
                 BUTTON_ID_HUNT_RANGE_MINUS, 0);
    InsertButton(IMAGE_CLEARNESS_BTN, m_Pos.x + 132, m_Pos.y + 191, 38, 24, 1, 0, 1, 1, &I18N::Game::Setting, nullptr,
                 BUTTON_ID_SKILL2_CONFIG, 0);  //-- skill 2
    InsertButton(IMAGE_CLEARNESS_BTN, m_Pos.x + 132, m_Pos.y + 243, 38, 24, 1, 0, 1, 1, &I18N::Game::Setting, nullptr,
                 BUTTON_ID_SKILL3_CONFIG, 0);  //-- skill 3
    InsertButton(IMAGE_CLEARNESS_BTN, m_Pos.x + 132, m_Pos.y + 84, 38, 24, 1, 0, 1, 1, &I18N::Game::Setting, nullptr,
                 BUTTON_ID_POTION_CONFIG_ELF, 0);  //-- Buff
    InsertButton(IMAGE_CLEARNESS_BTN, m_Pos.x + 132, m_Pos.y + 79, 38, 24, 1, 0, 1, 1, &I18N::Game::Setting, nullptr,
                 BUTTON_ID_POTION_CONFIG_SUMMY, 0);  //-- potion
    InsertButton(IMAGE_CLEARNESS_BTN, m_Pos.x + 132, m_Pos.y + 84, 38, 24, 1, 0, 1, 1, &I18N::Game::Setting, nullptr,
                 BUTTON_ID_POTION_CONFIG, 0);  //-- potion
    InsertButton(IMAGE_CLEARNESS_BTN, m_Pos.x + 17, m_Pos.y + 234, 38, 24, 1, 0, 1, 1, &I18N::Game::Setting, nullptr,
                 BUTTON_ID_PARTY_CONFIG, 0);  //-- potion
    InsertButton(IMAGE_CLEARNESS_BTN, m_Pos.x + 17, m_Pos.y + 234, 38, 24, 1, 0, 1, 1, &I18N::Game::Setting, nullptr,
                 BUTTON_ID_PARTY_CONFIG_ELF, 0);  //-- potion

    InsertButton(IMAGE_CHAINFO_BTN_STAT, m_Pos.x + 56, m_Pos.y + 78, 16, 15, 0, 0, 0, 0, nullptr, nullptr,
                 BUTTON_ID_PICK_RANGE_ADD, 1);
    InsertButton(IMAGE_MACROUI_HELPER_RAGEMINUS, m_Pos.x + 56, m_Pos.y + 97, 16, 15, 0, 0, 0, 0, nullptr, nullptr,
                 BUTTON_ID_PICK_RANGE_MINUS, 1);
    InsertButton(IMAGE_CLEARNESS_BTN, m_Pos.x + 132, m_Pos.y + 208, 38, 24, 1, 0, 1, 1, &I18N::Game::Add, nullptr,
                 BUTTON_ID_ADD_OTHER_ITEM, 1);  //-- Buff
    InsertButton(IMAGE_CLEARNESS_BTN, m_Pos.x + 132, m_Pos.y + 309, 38, 24, 1, 0, 1, 1, &I18N::Game::Delete, nullptr,
                 BUTTON_ID_DELETE_OTHER_ITEM, 1);  //-- Buff
    //--
    InsertButton(IMAGE_IGS_BUTTON, m_Pos.x + 120, m_Pos.y + 388, 52, 26, 1, 0, 1, 1, &I18N::Game::SaveSetting, nullptr,
                 BUTTON_ID_SAVE_CONFIG, -1);
    InsertButton(IMAGE_IGS_BUTTON, m_Pos.x + 65, m_Pos.y + 388, 52, 26, 1, 0, 1, 1, &I18N::Game::Initialization,
                 nullptr, BUTTON_ID_INIT_CONFIG, -1);
    InsertButton(IMAGE_BASE_WINDOW_BTN_EXIT, m_Pos.x + 20, m_Pos.y + 388, 36, 29, 0, 0, 0, 0, nullptr,
                 &I18N::Game::Close388, BUTTON_ID_EXIT_CONFIG, -1);

    RegisterBtnCharacter(0xFF, BUTTON_ID_HUNT_RANGE_ADD);
    RegisterBtnCharacter(0xFF, BUTTON_ID_HUNT_RANGE_MINUS);
    RegisterBtnCharacter(0xFF, BUTTON_ID_SKILL2_CONFIG);
    RegisterBtnCharacter(0xFF, BUTTON_ID_PICK_RANGE_ADD);
    RegisterBtnCharacter(0xFF, BUTTON_ID_PICK_RANGE_MINUS);
    RegisterBtnCharacter(0xFF, BUTTON_ID_ADD_OTHER_ITEM);
    RegisterBtnCharacter(0xFF, BUTTON_ID_DELETE_OTHER_ITEM);
    RegisterBtnCharacter(0xFF, BUTTON_ID_SAVE_CONFIG);
    RegisterBtnCharacter(0xFF, BUTTON_ID_INIT_CONFIG);
    RegisterBtnCharacter(0xFF, BUTTON_ID_EXIT_CONFIG);

    RegisterBtnCharacter(Dark_Knight, BUTTON_ID_SKILL3_CONFIG);
    RegisterBtnCharacter(Dark_Knight, BUTTON_ID_POTION_CONFIG);

    RegisterBtnCharacter(Dark_Wizard, BUTTON_ID_SKILL3_CONFIG);
    RegisterBtnCharacter(Dark_Wizard, BUTTON_ID_POTION_CONFIG);
    RegisterBtnCharacter(Dark_Wizard, BUTTON_ID_PARTY_CONFIG);

    RegisterBtnCharacter(Magic_Gladiator, BUTTON_ID_SKILL3_CONFIG);
    RegisterBtnCharacter(Magic_Gladiator, BUTTON_ID_POTION_CONFIG);
    RegisterBtnCharacter(Dark_Lord, BUTTON_ID_POTION_CONFIG);

    RegisterBtnCharacter(Rage_Fighter, BUTTON_ID_SKILL3_CONFIG);
    RegisterBtnCharacter(Rage_Fighter, BUTTON_ID_POTION_CONFIG);

    RegisterBtnCharacter(Fairy_Elf, BUTTON_ID_SKILL3_CONFIG);
    RegisterBtnCharacter(Fairy_Elf, BUTTON_ID_POTION_CONFIG_ELF);
    RegisterBtnCharacter(Fairy_Elf, BUTTON_ID_PARTY_CONFIG_ELF);

    RegisterBtnCharacter(Summoner, BUTTON_ID_SKILL3_CONFIG);
    RegisterBtnCharacter(Summoner, BUTTON_ID_POTION_CONFIG_SUMMY);
}

void CNewUIMuHelper::InitCheckBox()
{
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 79, m_Pos.y + 80, 15, 15, 0, &I18N::Game::Potion, CHECKBOX_ID_POTION,
                   0);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 18, m_Pos.y + 122, 15, 15, 0, &I18N::Game::LongDistanceCounterAttack,
                   CHECKBOX_ID_LONG_DISTANCE, 0);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 18, m_Pos.y + 137, 15, 15, 0, &I18N::Game::OriginalPosition,
                   CHECKBOX_ID_ORIG_POSITION, 0);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 94, m_Pos.y + 174, 15, 15, 0, &I18N::Game::Delay,
                   CHECKBOX_ID_SKILL2_DELAY, 0);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 94, m_Pos.y + 191, 15, 15, 0, &I18N::Game::Con,
                   CHECKBOX_ID_SKILL2_CONDITION, 0);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 94, m_Pos.y + 226, 15, 15, 0, &I18N::Game::Delay,
                   CHECKBOX_ID_SKILL3_DELAY, 0);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 94, m_Pos.y + 243, 15, 15, 0, &I18N::Game::Con,
                   CHECKBOX_ID_SKILL3_CONDITION, 0);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 18, m_Pos.y + 226, 15, 15, 0, &I18N::Game::Combo, CHECKBOX_ID_COMBO,
                   0);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 18, m_Pos.y + 266, 15, 15, 0, &I18N::Game::BasicAttackFallback,
                   CHECKBOX_ID_FALLBACK_BASIC_ATTACK, 0);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 18, m_Pos.y + 291, 15, 15, 0, &I18N::Game::BuffDuration,
                   CHECKBOX_ID_BUFF_DURATION, 0);

    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 18, m_Pos.y + 218, 15, 15, 0, &I18N::Game::UseDarkSpirits,
                   CHECKBOX_ID_USE_PET, 0);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 18, m_Pos.y + 218, 15, 15, 0, &I18N::Game::Party, CHECKBOX_ID_PARTY,
                   0);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 79, m_Pos.y + 97, 15, 15, 0, &I18N::Game::AutoHeal,
                   CHECKBOX_ID_AUTO_HEAL, 0);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 79, m_Pos.y + 97, 15, 15, 0, &I18N::Game::DrainLife,
                   CHECKBOX_ID_DRAIN_LIFE, 0);

    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 79, m_Pos.y + 80, 15, 15, 0, &I18N::Game::RepairItem,
                   CHECKBOX_ID_REPAIR_ITEM, 1);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 17, m_Pos.y + 125, 15, 15, 0, &I18N::Game::PickAllNearItems,
                   CHECKBOX_ID_PICK_ALL, 1);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 17, m_Pos.y + 152, 15, 15, 0, &I18N::Game::PickSelectedItems,
                   CHECKBOX_ID_PICK_SELECTED, 1);

    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 22, m_Pos.y + 170, 15, 15, 0, &I18N::Game::JewelGem,
                   CHECKBOX_ID_PICK_JEWEL, 1);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 85, m_Pos.y + 170, 15, 15, 0, &I18N::Game::SetItem,
                   CHECKBOX_ID_PICK_ANCIENT, 1);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 22, m_Pos.y + 185, 15, 15, 0, &I18N::Game::Zen, CHECKBOX_ID_PICK_ZEN,
                   1);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 85, m_Pos.y + 185, 15, 15, 0, &I18N::Game::ExcellentItem,
                   CHECKBOX_ID_PICK_EXCELLENT, 1);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 22, m_Pos.y + 200, 15, 15, 0, &I18N::Game::AddExtraItem,
                   CHECKBOX_ID_ADD_OTHER_ITEM, 1);
    //--

    InsertCheckBox(IMAGE_MACROUI_HELPER_OPTIONBUTTON, m_Pos.x + 94, m_Pos.y + 235, 15, 15, 0, &I18N::Game::CeaseAttack,
                   CHECKBOX_ID_DR_ATTACK_CEASE, 0);
    InsertCheckBox(IMAGE_MACROUI_HELPER_OPTIONBUTTON, m_Pos.x + 30, m_Pos.y + 235, 15, 15, 0, &I18N::Game::AutoAttack,
                   CHECKBOX_ID_DR_ATTACK_AUTO, 0);
    InsertCheckBox(IMAGE_MACROUI_HELPER_OPTIONBUTTON, m_Pos.x + 30, m_Pos.y + 250, 15, 15, 0,
                   &I18N::Game::AttackTogether, CHECKBOX_ID_DR_ATTACK_TOGETHER, 0);

    //--
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 18, m_Pos.y + 80, 15, 15, 0, &I18N::Game::AutoAcceptFriend,
                   CHECKBOX_ID_AUTO_ACCEPT_FRIEND, 2);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 18, m_Pos.y + 125, 15, 15, 0, &I18N::Game::PVPCounterattack,
                   CHECKBOX_ID_AUTO_DEFEND, 2);
    InsertCheckBox(IMAGE_CHECKBOX_BTN, m_Pos.x + 18, m_Pos.y + 97, 15, 15, 0, &I18N::Game::AutoAcceptGuildMember,
                   CHECKBOX_ID_AUTO_ACCEPT_GUILD, 2);

    RegisterBoxCharacter(0xFF, CHECKBOX_ID_POTION);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_LONG_DISTANCE);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_ORIG_POSITION);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_SKILL2_DELAY);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_SKILL2_CONDITION);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_BUFF_DURATION);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_REPAIR_ITEM);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_PICK_ALL);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_PICK_SELECTED);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_PICK_JEWEL);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_PICK_ANCIENT);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_PICK_ZEN);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_PICK_EXCELLENT);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_ADD_OTHER_ITEM);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_AUTO_ACCEPT_FRIEND);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_AUTO_DEFEND);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_AUTO_ACCEPT_GUILD);
    RegisterBoxCharacter(0xFF, CHECKBOX_ID_FALLBACK_BASIC_ATTACK);

    RegisterBoxCharacter(Dark_Knight, CHECKBOX_ID_SKILL3_DELAY);
    RegisterBoxCharacter(Dark_Knight, CHECKBOX_ID_SKILL3_CONDITION);
    RegisterBoxCharacter(Dark_Knight, CHECKBOX_ID_COMBO);

    RegisterBoxCharacter(Dark_Wizard, CHECKBOX_ID_SKILL3_DELAY);
    RegisterBoxCharacter(Dark_Wizard, CHECKBOX_ID_SKILL3_CONDITION);
    RegisterBoxCharacter(Dark_Wizard, CHECKBOX_ID_PARTY);

    RegisterBoxCharacter(Magic_Gladiator, CHECKBOX_ID_SKILL3_DELAY);
    RegisterBoxCharacter(Magic_Gladiator, CHECKBOX_ID_SKILL3_CONDITION);

    RegisterBoxCharacter(Dark_Lord, CHECKBOX_ID_USE_PET);
    RegisterBoxCharacter(Dark_Lord, CHECKBOX_ID_DR_ATTACK_CEASE);
    RegisterBoxCharacter(Dark_Lord, CHECKBOX_ID_DR_ATTACK_AUTO);
    RegisterBoxCharacter(Dark_Lord, CHECKBOX_ID_DR_ATTACK_TOGETHER);

    RegisterBoxCharacter(Fairy_Elf, CHECKBOX_ID_AUTO_HEAL);
    RegisterBoxCharacter(Fairy_Elf, CHECKBOX_ID_SKILL3_DELAY);
    RegisterBoxCharacter(Fairy_Elf, CHECKBOX_ID_SKILL3_CONDITION);
    RegisterBoxCharacter(Fairy_Elf, CHECKBOX_ID_PARTY);

    RegisterBoxCharacter(Summoner, CHECKBOX_ID_SKILL3_DELAY);
    RegisterBoxCharacter(Summoner, CHECKBOX_ID_SKILL3_CONDITION);
    RegisterBoxCharacter(Summoner, CHECKBOX_ID_DRAIN_LIFE);

    RegisterBoxCharacter(Rage_Fighter, CHECKBOX_ID_SKILL3_DELAY);
    RegisterBoxCharacter(Rage_Fighter, CHECKBOX_ID_SKILL3_CONDITION);
}

void CNewUIMuHelper::InitImage()
{
    InsertIcon(BITMAP_INTERFACE_NEW_SKILLICON_BEGIN + 4, m_Pos.x + 17, m_Pos.y + 171, 32, 38, SKILL_SLOT_SKILL1, 0);
    InsertIcon(BITMAP_INTERFACE_NEW_SKILLICON_BEGIN + 4, m_Pos.x + 61, m_Pos.y + 171, 32, 38, SKILL_SLOT_SKILL2, 0);
    InsertIcon(BITMAP_INTERFACE_NEW_SKILLICON_BEGIN + 4, m_Pos.x + 61, m_Pos.y + 222, 32, 38, SKILL_SLOT_SKILL3, 0);
    InsertIcon(BITMAP_INTERFACE_NEW_SKILLICON_BEGIN + 4, m_Pos.x + 21, m_Pos.y + 308, 32, 38, SKILL_SLOT_BUFF1, 0);
    InsertIcon(BITMAP_INTERFACE_NEW_SKILLICON_BEGIN + 4, m_Pos.x + 55, m_Pos.y + 308, 32, 38, SKILL_SLOT_BUFF2, 0);
    InsertIcon(BITMAP_INTERFACE_NEW_SKILLICON_BEGIN + 4, m_Pos.x + 89, m_Pos.y + 308, 32, 38, SKILL_SLOT_BUFF3, 0);

    InsertIcon(IMAGE_MACROUI_HELPER_INPUTNUMBER, m_Pos.x + 140, m_Pos.y + 137, 20, 15, TEXTBOX_IMG_DISTANCE_TIME, 0);
    InsertIcon(IMAGE_MACROUI_HELPER_INPUTNUMBER, m_Pos.x + 140, m_Pos.y + 174, 20, 15, TEXTBOX_IMG_SKILL1_TIME, 0);
    InsertIcon(IMAGE_MACROUI_HELPER_INPUTNUMBER, m_Pos.x + 140, m_Pos.y + 226, 20, 15, TEXTBOX_IMG_SKILL2_TIME, 0);
    InsertIcon(IMAGE_MACROUI_HELPER_INPUTSTRING, m_Pos.x + 34, m_Pos.y + 216, 94, 15, TEXTBOX_IMG_ADD_EXTRA_ITEM, 1);

    RegisterIconCharacter(0xFF, SKILL_SLOT_SKILL1);
    RegisterIconCharacter(0xFF, SKILL_SLOT_SKILL2);
    RegisterIconCharacter(0xFF, SKILL_SLOT_BUFF1);
    RegisterIconCharacter(0xFF, SKILL_SLOT_BUFF2);
    RegisterIconCharacter(0xFF, SKILL_SLOT_BUFF3);
    RegisterIconCharacter(0xFF, TEXTBOX_IMG_DISTANCE_TIME);
    RegisterIconCharacter(0xFF, TEXTBOX_IMG_SKILL1_TIME);
    RegisterIconCharacter(0xFF, TEXTBOX_IMG_ADD_EXTRA_ITEM);

    RegisterIconCharacter(Dark_Knight, SKILL_SLOT_SKILL3);
    RegisterIconCharacter(Dark_Knight, TEXTBOX_IMG_SKILL2_TIME);
    RegisterIconCharacter(Dark_Wizard, SKILL_SLOT_SKILL3);
    RegisterIconCharacter(Dark_Wizard, TEXTBOX_IMG_SKILL2_TIME);
    RegisterIconCharacter(Fairy_Elf, SKILL_SLOT_SKILL3);
    RegisterIconCharacter(Fairy_Elf, TEXTBOX_IMG_SKILL2_TIME);
    RegisterIconCharacter(Magic_Gladiator, SKILL_SLOT_SKILL3);
    RegisterIconCharacter(Magic_Gladiator, TEXTBOX_IMG_SKILL2_TIME);
    RegisterIconCharacter(Summoner, SKILL_SLOT_SKILL3);
    RegisterIconCharacter(Summoner, TEXTBOX_IMG_SKILL2_TIME);
    RegisterIconCharacter(Rage_Fighter, SKILL_SLOT_SKILL3);
    RegisterIconCharacter(Rage_Fighter, TEXTBOX_IMG_SKILL2_TIME);
}

void CNewUIMuHelper::InitText()
{
    InsertText(m_Pos.x + 18, m_Pos.y + 78, I18N::Game::Range, 1, 0);  // Range
    InsertText(m_Pos.x + 18, m_Pos.y + 83, L"________", 2, 0);
    InsertText(m_Pos.x + 110, m_Pos.y + 141, I18N::Game::Distance, 3, 0);  // Distance
    //InsertText(m_Pos.x + 162, m_Pos.y + 141, I18N::Game::Min, 4, 0);
    InsertText(m_Pos.x + 162, m_Pos.y + 141, L"s", 4, 0);

    InsertText(m_Pos.x + 18, m_Pos.y + 160, I18N::Game::BasicSkill, 5, 0);        // Basic Skill
    InsertText(m_Pos.x + 59, m_Pos.y + 160, I18N::Game::ActivationSkill1, 7, 0);  // Activation Skill 1
    //InsertText(m_Pos.x + 162, m_Pos.y + 178, I18N::Game::Min, 8, 0);
    InsertText(m_Pos.x + 162, m_Pos.y + 178, L"s", 8, 0);
    InsertText(m_Pos.x + 59, m_Pos.y + 212, I18N::Game::ActivationSkill2, 9, 0);  // Activation Skill 2

    //InsertText(m_Pos.x + 162, m_Pos.y + 230, I18N::Game::Min, 10, 0);
    InsertText(m_Pos.x + 162, m_Pos.y + 230, L"s", 10, 0);
    InsertText(m_Pos.x + 18, m_Pos.y + 78, I18N::Game::Range, 11, 1);  // Range
    InsertText(m_Pos.x + 18, m_Pos.y + 83, L"________", 12, 1);

    RegisterTextCharacter(0xFF, 1);
    RegisterTextCharacter(0xFF, 2);
    RegisterTextCharacter(0xFF, 3);
    RegisterTextCharacter(0xFF, 4);
    RegisterTextCharacter(0xFF, 5);
    RegisterTextCharacter(0xFF, 7);
    RegisterTextCharacter(0xFF, 8);
    RegisterTextCharacter(0xFF, 11);
    RegisterTextCharacter(0xFF, 12);

    RegisterTextCharacter(Dark_Knight, 9);
    RegisterTextCharacter(Dark_Knight, 10);
    RegisterTextCharacter(Dark_Wizard, 9);
    RegisterTextCharacter(Dark_Wizard, 10);
    RegisterTextCharacter(Fairy_Elf, 9);
    RegisterTextCharacter(Fairy_Elf, 10);
    RegisterTextCharacter(Magic_Gladiator, 9);
    RegisterTextCharacter(Magic_Gladiator, 10);
    RegisterTextCharacter(Summoner, 9);
    RegisterTextCharacter(Summoner, 10);
    RegisterTextCharacter(Rage_Fighter, 9);
    RegisterTextCharacter(Rage_Fighter, 10);
}

void CNewUIMuHelper::InitTextboxInput()
{
    wchar_t wsInitText[MAX_NUMBER_DIGITS + 1];

    m_DistanceTimeInput.Init(g_hWnd, 17, 9, MAX_NUMBER_DIGITS, false);
    m_DistanceTimeInput.SetPosition(m_Pos.x + 142, m_Pos.y + 140);
    m_DistanceTimeInput.SetTextColor(255, 0, 0, 0);
    m_DistanceTimeInput.SetBackColor(255, 255, 255, 255);
    m_DistanceTimeInput.SetFont(g_hFont);
    m_DistanceTimeInput.SetState(UISTATE_NORMAL);
    m_DistanceTimeInput.SetOption(UIOPTION_NUMBERONLY);
    std::swprintf(wsInitText, MAX_NUMBER_DIGITS + 1, L"%d", _TempConfig.iMaxSecondsAway);
    m_DistanceTimeInput.SetText(wsInitText);

    m_Skill2DelayInput.Init(g_hWnd, 17, 9, MAX_NUMBER_DIGITS, false);
    m_Skill2DelayInput.SetPosition(m_Pos.x + 142, m_Pos.y + 177);
    m_Skill2DelayInput.SetTextColor(255, 0, 0, 0);
    m_Skill2DelayInput.SetBackColor(255, 255, 255, 255);
    m_Skill2DelayInput.SetFont(g_hFont);
    m_Skill2DelayInput.SetState(UISTATE_NORMAL);
    m_Skill2DelayInput.SetOption(UIOPTION_NUMBERONLY);
    std::swprintf(wsInitText, MAX_NUMBER_DIGITS + 1, L"%d", _TempConfig.aiSkillInterval[1]);
    m_Skill2DelayInput.SetText(wsInitText);

    m_Skill3DelayInput.Init(g_hWnd, 17, 9, MAX_NUMBER_DIGITS, false);
    m_Skill3DelayInput.SetPosition(m_Pos.x + 142, m_Pos.y + 229);
    m_Skill3DelayInput.SetTextColor(255, 0, 0, 0);
    m_Skill3DelayInput.SetBackColor(255, 255, 255, 255);
    m_Skill3DelayInput.SetFont(g_hFont);
    m_Skill3DelayInput.SetState(UISTATE_NORMAL);
    m_Skill3DelayInput.SetOption(UIOPTION_NUMBERONLY);
    std::swprintf(wsInitText, MAX_NUMBER_DIGITS + 1, L"%d", _TempConfig.aiSkillInterval[2]);
    m_Skill3DelayInput.SetText(wsInitText);

    m_ItemInput.Init(g_hWnd, 88, 9, MAX_ITEM_NAME, false);
    m_ItemInput.SetPosition(m_Pos.x + 36, m_Pos.y + 219);
    m_ItemInput.SetTextColor(255, 0, 0, 0);
    m_ItemInput.SetBackColor(255, 255, 255, 255);
    m_ItemInput.SetFont(g_hFont);
    m_ItemInput.SetState(UISTATE_HIDE);

    m_ItemFilter.SetSize(160, 70);
    m_ItemFilter.SetPosition(m_Pos.x + 20, m_Pos.y + 238 + m_ItemFilter.GetHeight());
}
