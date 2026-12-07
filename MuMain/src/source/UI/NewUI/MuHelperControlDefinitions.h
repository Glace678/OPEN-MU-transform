// Purpose: Mu Helper Control Definitions behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: stable identifiers are matched to live runtime widgets.
#pragma once

extern MUHelper::ConfigData _TempConfig;

namespace
{
// Stable focus-id bands per control kind (button and checkbox map keys
// both start at 0, so they cannot share a band).
constexpr std::uint32_t MUHELPER_FOCUS_TAB_BASE      = 0x100;
constexpr std::uint32_t MUHELPER_FOCUS_BUTTON_BASE   = 0x200;
constexpr std::uint32_t MUHELPER_FOCUS_CHECKBOX_BASE = 0x400;
constexpr std::uint32_t MUHELPER_FOCUS_SLOT_BASE     = 0x600;
constexpr std::uint32_t MUHELPER_FOCUS_CLOSE         = 0x800;


}

// defining constants naming since the original code hard coded these ids

enum ECheckBoxId : uint16_t
{
    CHECKBOX_ID_POTION = 0,
    CHECKBOX_ID_LONG_DISTANCE,
    CHECKBOX_ID_ORIG_POSITION,
    CHECKBOX_ID_SKILL2_DELAY,
    CHECKBOX_ID_SKILL2_CONDITION,
    CHECKBOX_ID_SKILL3_DELAY,
    CHECKBOX_ID_SKILL3_CONDITION,
    CHECKBOX_ID_COMBO,
    CHECKBOX_ID_BUFF_DURATION,
    CHECKBOX_ID_USE_PET,
    CHECKBOX_ID_PARTY,
    CHECKBOX_ID_AUTO_HEAL,
    CHECKBOX_ID_DRAIN_LIFE,
    CHECKBOX_ID_REPAIR_ITEM,
    CHECKBOX_ID_PICK_ALL,
    CHECKBOX_ID_PICK_SELECTED,
    CHECKBOX_ID_PICK_JEWEL,
    CHECKBOX_ID_PICK_ANCIENT,
    CHECKBOX_ID_PICK_ZEN,
    CHECKBOX_ID_PICK_EXCELLENT,
    CHECKBOX_ID_ADD_OTHER_ITEM,
    CHECKBOX_ID_AUTO_ACCEPT_FRIEND,
    CHECKBOX_ID_AUTO_DEFEND,
    CHECKBOX_ID_AUTO_ACCEPT_GUILD,
    CHECKBOX_ID_DR_ATTACK_CEASE,
    CHECKBOX_ID_DR_ATTACK_AUTO,
    CHECKBOX_ID_DR_ATTACK_TOGETHER,
    CHECKBOX_ID_FALLBACK_BASIC_ATTACK
};

enum EButtonId : uint16_t
{
    BUTTON_ID_HUNT_RANGE_ADD = 0,
    BUTTON_ID_HUNT_RANGE_MINUS,
    BUTTON_ID_SKILL2_CONFIG,
    BUTTON_ID_SKILL3_CONFIG,
    BUTTON_ID_POTION_CONFIG_ELF,
    BUTTON_ID_POTION_CONFIG_SUMMY,
    BUTTON_ID_POTION_CONFIG,
    BUTTON_ID_PARTY_CONFIG,
    BUTTON_ID_PARTY_CONFIG_ELF,
    BUTTON_ID_PICK_RANGE_ADD,
    BUTTON_ID_PICK_RANGE_MINUS,
    BUTTON_ID_ADD_OTHER_ITEM,
    BUTTON_ID_DELETE_OTHER_ITEM,
    BUTTON_ID_SAVE_CONFIG,
    BUTTON_ID_INIT_CONFIG,
    BUTTON_ID_EXIT_CONFIG
};

enum ESkillSlotImg : uint16_t
{
    SKILL_SLOT_SKILL1 = 0,
    SKILL_SLOT_SKILL2 = 1,
    SKILL_SLOT_SKILL3 = 2,
    SKILL_SLOT_BUFF1  = 3,
    SKILL_SLOT_BUFF2  = 4,
    SKILL_SLOT_BUFF3  = 5
};

enum ETextBoxImg : uint16_t
{
    TEXTBOX_IMG_DISTANCE_TIME  = 6,
    TEXTBOX_IMG_SKILL1_TIME    = 7,
    TEXTBOX_IMG_SKILL2_TIME    = 8,
    TEXTBOX_IMG_ADD_EXTRA_ITEM = 9
};

constexpr int BITMAP_DISTANCE_BEGIN = BITMAP_INTERFACE_CRYWOLF_BEGIN + 33;

constexpr int MAX_NUMBER_DIGITS   = 3;
constexpr int MAX_HUNTING_RANGE   = 6;
constexpr int MAX_OBTAINING_RANGE = 8;

enum ESkillSlot
{
    SUB_PAGE_SKILL2_CONFIG = 2,  // aligns with BUTTON_ID_SKILL2_CONFIG
    SUB_PAGE_SKILL3_CONFIG,
    SUB_PAGE_POTION_CONFIG_ELF,
    SUB_PAGE_POTION_CONFIG_SUMMY,
    SUB_PAGE_POTION_CONFIG,
    SUB_PAGE_PARTY_CONFIG,
    SUB_PAGE_PARTY_CONFIG_ELF
};

namespace
{
template <typename MapT>
SEASON3B::CNewUICheckBox* FindCheckBoxCtrl(MapT& list, int id)
{
    auto it = list.find(id);
    return (it != list.end()) ? it->second.box : nullptr;
}

template <typename MapT>
void SetCheckBoxCtrlState(MapT& list, int id, bool state)
{
    if (auto* box = FindCheckBoxCtrl(list, id))
    {
        box->RegisterBoxState(state);
    }
}

template <typename MapT>
bool GetCheckBoxCtrlState(MapT& list, int id)
{
    auto* box = FindCheckBoxCtrl(list, id);
    return box ? (box->GetBoxState() == true) : false;
}
}
