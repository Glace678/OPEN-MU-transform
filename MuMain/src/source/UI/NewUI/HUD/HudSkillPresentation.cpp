// Purpose: Present the current, quick-slot and popup skills.
// Entry points: CNewUISkillList draw and tooltip methods.
// Collaborators: The main HUD and shared layout bridge.
// Invariant: Presentation reads the selection and uses the same slot layout as input.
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

void SEASON3B::CNewUISkillList::RenderCurrentSkillAndHotSkillList()
{
    if (CharacterAttribute->SkillNumber == 0)
        return;

    const int firstSlot = m_bHotKeySkillListUp ? 6 : 1;
    for (int visibleSlot = 0; visibleSlot < kVisibleHotKeyCount; ++visibleSlot)
    {
        const int hotKeyNumber = (firstSlot + visibleSlot) % SKILLHOTKEY_COUNT;
        const int skillIndex = m_iHotKeySkillType[hotKeyNumber];
        if (skillIndex == -1)
            continue;

        const bool petCommand = skillIndex >= AT_PET_COMMAND_DEFAULT && skillIndex < AT_PET_COMMAND_END;
        if (petCommand && !Hero->m_pPet)
            continue;

        const float x = kFirstHotKeyX + visibleSlot * kSkillCellWidth;
        if (Hero->CurrentSkill == skillIndex)
            RenderHudImage(IMAGE_SKILLBOX_USE, x, kCurrentSkillY, kSkillCellWidth, kSkillCellHeight);

        RenderSkillIcon(skillIndex, x + 6, kCurrentSkillY + 6, 20, 28);
    }

    RenderSkillIcon(Hero->CurrentSkill, 392, 437, 20, 28);
}

bool SEASON3B::CNewUISkillList::Render()
{
    if (CharacterAttribute->SkillNumber > 0 && m_bSkillList)
        RenderOpenSkillGrid();

    // UpdateMouseEvent owns hover state; render may run multiple times per input tick.
    // Keep drawing until the next input tick clears hover. The renderer drains the effect queue every frame.
    if (m_bRenderSkillInfo == true && m_pNewUI3DRenderMng)
    {
        m_pNewUI3DRenderMng->RenderUI2DEffect(INVENTORY_CAMERA_Z_ORDER, UI2DEffectCallback, this, 0, 0);
    }

    return true;
}


void SEASON3B::CNewUISkillList::RenderOpenSkillGrid()
{
    int visibleSlot = 0;
    for (int skillIndex = 0; skillIndex < MAX_MAGIC; ++skillIndex)
    {
        const WORD skillType = CharacterAttribute->Skill[skillIndex];
        if (!IsVisiblePopupSkill(skillType))
            continue;

        const auto cell = SkillGridCellAt(visibleSlot++);
        const int background = skillIndex == Hero->CurrentSkill ? IMAGE_SKILLBOX_USE : IMAGE_SKILLBOX;
        RenderHudImage(background, cell.x, cell.y, kSkillCellWidth, kSkillCellHeight);
        RenderSkillIcon(skillIndex, cell.x + 6, cell.y + 6, 20, 28);
    }
    RenderPetSkill();
}

void SEASON3B::CNewUISkillList::RenderSkillInfo()
{
    UI::Skills::Tooltip::Render(m_iRenderSkillInfoPosX + 15, m_iRenderSkillInfoPosY - 10, m_iRenderSkillInfoType);
}

float SEASON3B::CNewUISkillList::GetLayerDepth()
{
    return 5.2f;
}

WORD SEASON3B::CNewUISkillList::GetHeroPriorSkill()
{
    return m_wHeroPriorSkill;
}

void SEASON3B::CNewUISkillList::SetHeroPriorSkill(BYTE bySkill)
{
    m_wHeroPriorSkill = bySkill;
}

void SEASON3B::CNewUISkillList::RenderPetSkill()
{
    if (Hero->m_pPet == NULL)
    {
        return;
    }

    float x, y, width, height;

    x      = 353.f;
    y      = 352;
    width  = 32;
    height = 38;
    for (int i = AT_PET_COMMAND_DEFAULT; i < AT_PET_COMMAND_END; ++i)
    {
        if (i == Hero->CurrentSkill)
        {
            RenderHudImage(IMAGE_SKILLBOX_USE, x, y, width, height);
        }
        else
        {
            RenderHudImage(IMAGE_SKILLBOX, x, y, width, height);
        }

        RenderSkillIcon(i, x + 6, y + 6, 20, 28);
        x += width;
    }
}

bool SEASON3B::CNewUISkillList::IsSkillListUp()
{
    return m_bHotKeySkillListUp;
}

bool SEASON3B::CNewUISkillList::IsSelectionOpen() const
{
    return m_bSkillList;
}

void SEASON3B::CNewUISkillList::ResetMouseLButton()
{
    MouseLButton     = false;
    MouseLButtonPop  = false;
    MouseLButtonPush = false;
}

void SEASON3B::CNewUISkillList::UI2DEffectCallback(LPVOID pClass, DWORD dwParamA, DWORD dwParamB)
{
    if (pClass)
    {
        auto* pSkillList = (CNewUISkillList*)(pClass);
        pSkillList->RenderSkillInfo();
    }
}
