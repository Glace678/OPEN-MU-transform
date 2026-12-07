// Purpose: Manage skill focus, bindings and input routing.
// Entry points: CNewUISkillList input updates and hotkey methods.
// Collaborators: The main HUD and shared layout bridge.
// Invariant: Only input ticks select or change the current skill.
#include "Network/Server/SoloBudgetSheet.h"
#include "stdafx.h"

#include <optional>
#include <array>
#include <cmath>
#include <algorithm>
#include "I18N/All.h"

#include "UI/NewUI/HUD/NewUIMainFrameWindow.h"  // self
#include "UI/NewUI/HUD/HudBarLayoutSpec.h"
#include "UI/NewUI/Widgets/NewUIRenderNumber.h"
#include "UI/NewUI/Options/NewUIOptionWindow.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/Widgets/UIBaseDef.h"
#include "Audio/DSPlaySound.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"

#include "GameLogic/Items/CSItemOption.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Skills/SkillManager.h"
#include "UI/NewUI/HUD/Skills/SkillTooltip.h"
#include "Core/Time/CTimCheck.h"
#include "GameLogic/Social/MonkSystem.h"

#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
#include "GameShop/InGameShopSystem.h"
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME

#include "UI/NewUI/HUD/HudBarPresentation.h"

using namespace UI::HUD::Presentation;

#include "UI/NewUI/HUD/HudSkillGrid.h"

using namespace UI::HUD::SkillGrid;

SEASON3B::CNewUISkillList::CNewUISkillList()
{
    m_pNewUIMng         = NULL;
    m_pNewUI3DRenderMng = NULL;
    m_wHeroPriorSkill   = 0;
    Reset();
}

SEASON3B::CNewUISkillList::~CNewUISkillList()
{
    Release();
}

bool SEASON3B::CNewUISkillList::Create(CNewUIManager* pNewUIMng, CNewUI3DRenderMng* pNewUI3DRenderMng)
{
    if (NULL == pNewUIMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_SKILL_LIST, this);

    m_pNewUI3DRenderMng = pNewUI3DRenderMng;

    LoadImages();

    Show(true);

    return true;
}

void SEASON3B::CNewUISkillList::Release()
{
    if (m_pNewUI3DRenderMng)
    {
        m_pNewUI3DRenderMng->DeleteUI2DEffectObject(UI2DEffectCallback);
        m_pNewUI3DRenderMng = NULL;
    }

    if (m_pNewUIMng)
    {
        UnloadImages();
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
}

void SEASON3B::CNewUISkillList::Reset()
{
    m_bSkillList         = false;
    m_bHotKeySkillListUp = false;

    m_bRenderSkillInfo     = false;
    m_iRenderSkillInfoType = 0;
    m_iRenderSkillInfoPosX = 0;
    m_iRenderSkillInfoPosY = 0;

    for (int i = 0; i < SKILLHOTKEY_COUNT; ++i)
    {
        m_iHotKeySkillType[i] = -1;
    }

    m_EventState = EVENT_NONE;
}

void SEASON3B::CNewUISkillList::LoadImages()
{
    LoadBitmap(L"Interface\\newui_skill.jpg", IMAGE_SKILL1, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_skill2.jpg", IMAGE_SKILL2, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_command.jpg", IMAGE_COMMAND, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_skillbox.jpg", IMAGE_SKILLBOX, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_skillbox2.jpg", IMAGE_SKILLBOX_USE, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_non_skill.jpg", IMAGE_NON_SKILL1, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_non_skill2.jpg", IMAGE_NON_SKILL2, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_non_command.jpg", IMAGE_NON_COMMAND, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_skill3.jpg", IMAGE_SKILL3, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_non_skill3.jpg", IMAGE_NON_SKILL3, GL_LINEAR);
}

void SEASON3B::CNewUISkillList::UnloadImages()
{
    DeleteBitmap(IMAGE_SKILL1);
    DeleteBitmap(IMAGE_SKILL2);
    DeleteBitmap(IMAGE_COMMAND);
    DeleteBitmap(IMAGE_SKILLBOX);
    DeleteBitmap(IMAGE_SKILLBOX_USE);
    DeleteBitmap(IMAGE_NON_SKILL1);
    DeleteBitmap(IMAGE_NON_SKILL2);
    DeleteBitmap(IMAGE_NON_COMMAND);
    DeleteBitmap(IMAGE_SKILL3);
    DeleteBitmap(IMAGE_NON_SKILL3);
}

bool SEASON3B::CNewUISkillList::UpdateMouseEvent()
{
#ifdef MOD_SKILLLIST_UPDATEMOUSE_BLOCK
    if (GFxProcess::GetInstancePtr()->GetUISelect() == 1)
    {
        return true;
    }
#endif  //MOD_SKILLLIST_UPDATEMOUSE_BLOCK

    if (g_isCharacterBuff((&Hero->Object), eBuff_DuelWatch))
    {
        m_bSkillList = false;
        return true;
    }

    const BYTE bySkillNumber = CharacterAttribute->SkillNumber;

    m_bRenderSkillInfo = false;

    if (bySkillNumber <= 0)
    {
        return true;
    }

    const auto fromCurrentSkill = UpdateCurrentSkillMouse();
    if (fromCurrentSkill != MouseFlow::NextRegion)
        return fromCurrentSkill == MouseFlow::PassToWorld;

    const auto fromHotKeys = UpdateSkillHotKeyMouse();
    if (fromHotKeys != MouseFlow::NextRegion)
        return fromHotKeys == MouseFlow::PassToWorld;

    if (!m_bSkillList)
        return true;

    return UpdateOpenSkillGrid();
}

SEASON3B::CNewUISkillList::MouseFlow SEASON3B::CNewUISkillList::UpdateCurrentSkillMouse()
{
    constexpr float x = kSkillGridCenter;
    constexpr float y = kCurrentSkillY;
    constexpr float width = kSkillCellWidth;
    constexpr float height = kSkillCellHeight;
    if (m_EventState == EVENT_NONE && MouseLButtonPush == false && CheckHudMouseIn(x, y, width, height) == true)
    {
        m_EventState = EVENT_BTN_HOVER_CURRENTSKILL;
        return MouseFlow::PassToWorld;
    }
    if (m_EventState == EVENT_BTN_HOVER_CURRENTSKILL && MouseLButtonPush == false &&
        CheckHudMouseIn(x, y, width, height) == false)
    {
        m_EventState = EVENT_NONE;
        return MouseFlow::PassToWorld;
    }
    if (m_EventState == EVENT_BTN_HOVER_CURRENTSKILL && (MouseLButtonPush == true || MouseLButtonDBClick == true) &&
        CheckHudMouseIn(x, y, width, height) == true)
    {
        m_EventState = EVENT_BTN_DOWN_CURRENTSKILL;
        return MouseFlow::CaptureInHud;
    }
    if (m_EventState == EVENT_BTN_DOWN_CURRENTSKILL && !MouseLButtonPush && !MouseLButtonDBClick)
    {
        if (CheckHudMouseIn(x, y, width, height))
        {
            m_bSkillList = !m_bSkillList;
            PlayBuffer(SOUND_CLICK01);
            m_EventState = EVENT_NONE;
            return MouseFlow::CaptureInHud;
        }
        m_EventState = EVENT_NONE;
        return MouseFlow::PassToWorld;
    }

    if (m_EventState == EVENT_BTN_HOVER_CURRENTSKILL)
    {
        m_bRenderSkillInfo     = true;
        m_iRenderSkillInfoType = Hero->CurrentSkill;
        m_iRenderSkillInfoPosX = static_cast<int>(HudX(x - 5.f));
        m_iRenderSkillInfoPosY = static_cast<int>(HudY(y));

        return MouseFlow::CaptureInHud;
    }
    else if (m_EventState == EVENT_BTN_DOWN_CURRENTSKILL)
    {
        return MouseFlow::CaptureInHud;
    }

    return MouseFlow::NextRegion;
}

SEASON3B::CNewUISkillList::MouseFlow SEASON3B::CNewUISkillList::UpdateSkillHotKeyMouse()
{
    constexpr float x = kFirstHotKeyX;
    constexpr float y = kCurrentSkillY;
    constexpr float width = kSkillCellWidth * kVisibleHotKeyCount;
    constexpr float height = kSkillCellHeight;
    if (m_EventState == EVENT_NONE && MouseLButtonPush == false && CheckHudMouseIn(x, y, width, height) == true)
    {
        m_EventState = EVENT_BTN_HOVER_SKILLHOTKEY;
        return MouseFlow::PassToWorld;
    }
    if (m_EventState == EVENT_BTN_HOVER_SKILLHOTKEY && MouseLButtonPush == false &&
        CheckHudMouseIn(x, y, width, height) == false)
    {
        m_EventState = EVENT_NONE;
        return MouseFlow::PassToWorld;
    }
    if (m_EventState == EVENT_BTN_HOVER_SKILLHOTKEY && MouseLButtonPush == true &&
        CheckHudMouseIn(x, y, width, height) == true)
    {
        m_EventState = EVENT_BTN_DOWN_SKILLHOTKEY;
        return MouseFlow::CaptureInHud;
    }

    const auto fromHotKeyCell = UpdateHoveredHotKey();
    if (fromHotKeyCell != MouseFlow::NextRegion)
        return fromHotKeyCell;

    if (m_EventState == EVENT_BTN_DOWN_SKILLHOTKEY)
    {
        if (MouseLButtonPush == false && CheckHudMouseIn(x, y, width, height) == false)
        {
            m_EventState = EVENT_NONE;
            return MouseFlow::PassToWorld;
        }
        return MouseFlow::CaptureInHud;
    }
    return MouseFlow::NextRegion;
}

SEASON3B::CNewUISkillList::MouseFlow SEASON3B::CNewUISkillList::UpdateHoveredHotKey()
{
    float slotX = kFirstHotKeyX - kSkillCellWidth;
    const int firstSlot = m_bHotKeySkillListUp ? 6 : 1;
    for (int visibleSlot = 0; visibleSlot < kVisibleHotKeyCount; ++visibleSlot)
    {
        const int hotKeyNumber = (firstSlot + visibleSlot) % SKILLHOTKEY_COUNT;
        slotX += kSkillCellWidth;
        if (!CheckHudMouseIn(slotX, kCurrentSkillY, kSkillCellWidth, kSkillCellHeight))
            continue;

        const int skillIndex = m_iHotKeySkillType[hotKeyNumber];
        if (skillIndex == -1)
        {
            ClearEmptyHotKeyHover();
            continue;
        }
        if (!CanHoverSkillHotKey(skillIndex))
            continue;

        if (m_EventState == EVENT_BTN_HOVER_SKILLHOTKEY)
        {
            UpdateHoveredSkillTooltip(skillIndex, slotX - kHotKeyTooltipOffset, kCurrentSkillY);
            return MouseFlow::PassToWorld;
        }
        if (m_EventState != EVENT_BTN_DOWN_SKILLHOTKEY || MouseLButtonPush)
            continue;

        m_EventState = EVENT_NONE;
        if (m_iRenderSkillInfoType != skillIndex)
            continue;

        SelectSkillWithClick(skillIndex);
        return MouseFlow::CaptureInHud;
    }
    return MouseFlow::NextRegion;
}

void SEASON3B::CNewUISkillList::ClearEmptyHotKeyHover()
{
    if (m_EventState == EVENT_BTN_HOVER_SKILLHOTKEY)
    {
        m_bRenderSkillInfo = false;
        m_iRenderSkillInfoType = -1;
    }
    if (m_EventState == EVENT_BTN_DOWN_SKILLHOTKEY && !MouseLButtonPush)
        m_EventState = EVENT_NONE;
}

void SEASON3B::CNewUISkillList::UpdateHoveredSkillTooltip(int skillIndex, float x, float y)
{
    m_bRenderSkillInfo = true;
    m_iRenderSkillInfoType = skillIndex;
    m_iRenderSkillInfoPosX = static_cast<int>(HudX(x));
    m_iRenderSkillInfoPosY = static_cast<int>(HudY(y));
}

void SEASON3B::CNewUISkillList::SelectSkillWithClick(int skillIndex)
{
    if (Hero->CurrentSkill >= 0 && Hero->CurrentSkill < MAX_MAGIC)
        m_wHeroPriorSkill = CharacterAttribute->Skill[Hero->CurrentSkill];
    Hero->CurrentSkill = skillIndex;
    PlayBuffer(SOUND_CLICK01);
}

void SEASON3B::CNewUISkillList::PickPopupSkill(int skillIndex)
{
    m_EventState = EVENT_NONE;
    if (Hero->CurrentSkill >= 0 && Hero->CurrentSkill < MAX_MAGIC)
        m_wHeroPriorSkill = CharacterAttribute->Skill[Hero->CurrentSkill];
    Hero->CurrentSkill = skillIndex;
    m_bSkillList = false;
    PlayBuffer(SOUND_CLICK01);
}

bool SEASON3B::CNewUISkillList::UpdateOpenSkillGrid()
{
    bool hitGrid = false;
    const auto fromCharacterSkill = UpdateCharacterSkillGrid(hitGrid);
    if (fromCharacterSkill != MouseFlow::NextRegion)
        return fromCharacterSkill == MouseFlow::PassToWorld;

    const auto fromPetSkill = UpdatePetSkillGrid(hitGrid);
    if (fromPetSkill != MouseFlow::NextRegion)
        return fromPetSkill == MouseFlow::PassToWorld;

    if (hitGrid == false && m_EventState == EVENT_BTN_HOVER_SKILLLIST)
    {
        m_EventState = EVENT_NONE;
        return true;
    }
    if (hitGrid == false && MouseLButtonPush == false && m_EventState == EVENT_BTN_DOWN_SKILLLIST)
    {
        m_EventState = EVENT_NONE;
        return false;
    }
    if (m_EventState == EVENT_BTN_DOWN_SKILLLIST)
    {
        if (MouseLButtonPush == false)
        {
            m_EventState = EVENT_NONE;
            return true;
        }
        return false;
    }

    return true;
}

SEASON3B::CNewUISkillList::MouseFlow SEASON3B::CNewUISkillList::UpdateCharacterSkillGrid(bool& hitGrid)
{
    const auto previousEvent = m_EventState;
    int visibleSlot = 0;
    for (int skillIndex = 0; skillIndex < MAX_MAGIC; ++skillIndex)
    {
        const WORD skillType = CharacterAttribute->Skill[skillIndex];
        if (!IsVisiblePopupSkill(skillType))
            continue;

        const auto cell = SkillGridCellAt(visibleSlot++);
        if (!CheckHudMouseIn(cell.x, cell.y, kSkillCellWidth, kSkillCellHeight))
            continue;

        hitGrid = true;
        if (m_EventState == EVENT_NONE && !MouseLButtonPush)
        {
            m_EventState = EVENT_BTN_HOVER_SKILLLIST;
            break;
        }
        if (m_EventState == EVENT_BTN_HOVER_SKILLLIST && MouseLButtonPush)
        {
            m_EventState = EVENT_BTN_DOWN_SKILLLIST;
            break;
        }
        if (m_EventState == EVENT_BTN_HOVER_SKILLLIST)
            UpdateHoveredSkillTooltip(skillIndex, cell.x, cell.y);

        if (m_EventState == EVENT_BTN_DOWN_SKILLLIST && !MouseLButtonPush &&
            m_iRenderSkillInfoType == skillIndex)
        {
            PickPopupSkill(skillIndex);
            return MouseFlow::CaptureInHud;
        }
    }

    if (previousEvent == m_EventState)
        return MouseFlow::NextRegion;
    if (m_EventState == EVENT_NONE || m_EventState == EVENT_BTN_HOVER_SKILLLIST)
        return MouseFlow::PassToWorld;
    return MouseFlow::CaptureInHud;
}

SEASON3B::CNewUISkillList::MouseFlow SEASON3B::CNewUISkillList::UpdatePetSkillGrid(bool& hitGrid)
{
    if (!Hero->m_pPet)
        return MouseFlow::NextRegion;

    for (int petCommand = AT_PET_COMMAND_DEFAULT; petCommand < AT_PET_COMMAND_END; ++petCommand)
    {
        const int slot = petCommand - AT_PET_COMMAND_DEFAULT;
        const float x = kPetGridStartX + slot * kSkillCellWidth;
        if (!CheckHudMouseIn(x, kPetGridY, kSkillCellWidth, kSkillCellHeight))
            continue;

        hitGrid = true;
        if (m_EventState == EVENT_NONE && !MouseLButtonPush)
        {
            m_EventState = EVENT_BTN_HOVER_SKILLLIST;
            return MouseFlow::PassToWorld;
        }
        if (m_EventState == EVENT_BTN_HOVER_SKILLLIST && MouseLButtonPush)
        {
            m_EventState = EVENT_BTN_DOWN_SKILLLIST;
            return MouseFlow::CaptureInHud;
        }
        if (m_EventState == EVENT_BTN_HOVER_SKILLLIST)
            UpdateHoveredSkillTooltip(petCommand, x, kPetGridY);

        if (m_EventState == EVENT_BTN_DOWN_SKILLLIST && !MouseLButtonPush &&
            m_iRenderSkillInfoType == petCommand)
        {
            PickPopupSkill(petCommand);
            return MouseFlow::CaptureInHud;
        }
    }
    return MouseFlow::NextRegion;
}

bool SEASON3B::CNewUISkillList::UpdateKeyEvent()
{
    for (int i = 0; i < 9; ++i)
    {
        if (SEASON3B::IsPress('1' + i))
        {
            UseHotKey(i + 1);
        }
    }

    if (SEASON3B::IsPress('0'))
    {
        UseHotKey(0);
    }

    if (m_EventState == EVENT_BTN_HOVER_SKILLLIST && SEASON3B::IsRepeat(VK_CONTROL))
    {
        for (int slot = 1; slot < SKILLHOTKEY_COUNT; ++slot)
        {
            if (!SEASON3B::IsPress('0' + slot))
                continue;

            SetHotKey(slot, m_iRenderSkillInfoType);
            return false;
        }

        if (SEASON3B::IsPress('0'))
        {
            SetHotKey(0, m_iRenderSkillInfoType);
            return false;
        }
    }

    if (SEASON3B::IsRepeat(VK_SHIFT))
    {
        for (int i = 0; i < 4; ++i)
        {
            if (SEASON3B::IsPress('1' + i))
            {
                Hero->CurrentSkill = AT_PET_COMMAND_DEFAULT + i;
                return false;
            }
        }
    }

    return true;
}

bool SEASON3B::CNewUISkillList::IsArrayUp(BYTE bySkill)
{
    for (int i = 0; i < SKILLHOTKEY_COUNT; ++i)
    {
        if (m_iHotKeySkillType[i] == bySkill)
        {
            if (i == 0 || i > 5)
            {
                return true;
            }
            else
            {
                return false;
            }
        }
    }

    return false;
}

bool SEASON3B::CNewUISkillList::IsArrayIn(BYTE bySkill)
{
    for (int i = 0; i < SKILLHOTKEY_COUNT; ++i)
    {
        if (m_iHotKeySkillType[i] == bySkill)
        {
            return true;
        }
    }

    return false;
}

void SEASON3B::CNewUISkillList::SetHotKey(int iHotKey, int iSkillType)
{
    if (iHotKey < 0 || iHotKey >= SKILLHOTKEY_COUNT)
    {
        return;
    }

    for (int i = 0; i < SKILLHOTKEY_COUNT; ++i)
    {
        if (m_iHotKeySkillType[i] == iSkillType)
        {
            m_iHotKeySkillType[i] = -1;
            break;
        }
    }

    m_iHotKeySkillType[iHotKey] = iSkillType;
}

int SEASON3B::CNewUISkillList::GetHotKey(int iHotKey)
{
    if (iHotKey < 0 || iHotKey >= SKILLHOTKEY_COUNT)
    {
        return -1;
    }
    return m_iHotKeySkillType[iHotKey];
}

int SEASON3B::CNewUISkillList::GetSkillIndex(int iSkillType)
{
    // special handling for skills with different skill id for the trigger
    if (iSkillType == AT_SKILL_NOVA_BEGIN)
    {
        iSkillType = AT_SKILL_NOVA;
    }

    int iReturn = -1;
    for (int i = 0; i < MAX_MAGIC; ++i)
    {
        if (CharacterAttribute->Skill[i] == iSkillType)
        {
            iReturn = i;
            break;
        }
    }

    return iReturn;
}

bool SEASON3B::CNewUISkillList::SelectAdjacentHotKeySkill(int direction)
{
    if (direction == 0 || Hero == nullptr || CharacterAttribute == nullptr)
        return false;

    int currentSlot = -1;
    for (int i = 0; i < SKILLHOTKEY_COUNT; ++i)
    {
        if (m_iHotKeySkillType[i] == Hero->CurrentSkill)
        {
            currentSlot = i;
            break;
        }
    }

    const int step = direction < 0 ? -1 : 1;
    for (int offset = 1; offset <= SKILLHOTKEY_COUNT; ++offset)
    {
        int slot = currentSlot + step * offset;
        slot %= SKILLHOTKEY_COUNT;
        if (slot < 0)
            slot += SKILLHOTKEY_COUNT;

        const int skillIndex = m_iHotKeySkillType[slot];
        if (skillIndex >= AT_PET_COMMAND_DEFAULT && skillIndex < AT_PET_COMMAND_END)
        {
            if (Hero->m_pPet == NULL)
                continue;
        }
        else if (skillIndex < 0 || skillIndex >= MAX_MAGIC || CharacterAttribute->Skill[skillIndex] == 0)
        {
            continue;
        }

        const int before = Hero->CurrentSkill;
        UseHotKey(slot);
        return Hero->CurrentSkill != before;
    }

    return false;
}

void SEASON3B::CNewUISkillList::UseHotKey(int iHotKey)
{
    if (iHotKey < 0 || iHotKey >= SKILLHOTKEY_COUNT)
    {
        return;
    }

    const int hotKeyTarget = m_iHotKeySkillType[iHotKey];
    if (hotKeyTarget != -1)
    {
        if (hotKeyTarget >= AT_PET_COMMAND_DEFAULT && hotKeyTarget < AT_PET_COMMAND_END)
        {
            if (Hero->m_pPet == NULL)
            {
                return;
            }

            if (Hero->CurrentSkill >= 0 && Hero->CurrentSkill < MAX_MAGIC)
            {
                m_wHeroPriorSkill = CharacterAttribute->Skill[Hero->CurrentSkill];
            }
            Hero->CurrentSkill = hotKeyTarget;
            return;
        }

        if (hotKeyTarget < 0 || hotKeyTarget >= MAX_MAGIC)
        {
            return;
        }

        auto wHotKeySkill = CharacterAttribute->Skill[hotKeyTarget];

        if (wHotKeySkill == 0)
        {
            return;
        }

        if (Hero->CurrentSkill >= 0 && Hero->CurrentSkill < MAX_MAGIC)
        {
            m_wHeroPriorSkill = CharacterAttribute->Skill[Hero->CurrentSkill];
        }

        Hero->CurrentSkill = hotKeyTarget;

        auto bySkill = CharacterAttribute->Skill[Hero->CurrentSkill];

        if (g_pOption->IsAutoAttack() == true && gMapManager.WorldActive != WD_6STADIUM &&
            gMapManager.InChaosCastle() == false && (bySkill == AT_SKILL_TELEPORT || bySkill == AT_SKILL_TELEPORT_ALLY))
        {
            SelectedCharacter = -1;
            Attacking         = -1;
        }
    }
}

bool SEASON3B::CNewUISkillList::Update()
{
    if (IsArrayIn(Hero->CurrentSkill) == true)
    {
        if (IsArrayUp(Hero->CurrentSkill) == true)
        {
            m_bHotKeySkillListUp = true;
        }
        else
        {
            m_bHotKeySkillListUp = false;
        }
    }

    if (Hero->m_pPet == NULL)
    {
        if (Hero->CurrentSkill >= AT_PET_COMMAND_DEFAULT && Hero->CurrentSkill < AT_PET_COMMAND_END)
        {
            Hero->CurrentSkill = 0;
        }
    }

    return true;
}
