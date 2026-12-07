// Purpose: Evaluate recipe rates, charm bonuses, and Zen costs.
// Entry points: Rate and cost computation.
// Collaborators: CMixRecipes and the authored mix inventory rules.
// Invariant: Keep original arithmetic, bit flags, and presentation order.
#include "stdafx.h"
#include "GameLogic/Items/MixMgr.h"
#include "GameLogic/Items/MixRateProgram.h"
#include "GameLogic/Items/MixRecipeAmounts.h"
#include "Data/GameConfig/GameConfig.h"
#include "I18N/All.h"

#include "UI/Legacy/UIManager.h"
#include "Engine/Object/ZzzInventory.h"
#include "GameLogic/Items/CSItemOption.h"
#include "UI/Legacy/UIJewelHarmony.h"
#include "Network/Server/SocketSystem.h"
#include "GameLogic/Skills/SkillManager.h"

#include <algorithm>
#include <cstring>
#include <iterator>

using namespace SEASON3A;

void CMixRecipes::EvaluateMixItems(int iNumMixItems, CMixItem* pMixItems)
{
    m_bFindMixLuckItem         = FALSE;
    m_dwTotalItemValue         = 0;
    m_dwExcellentItemValue     = 0;
    m_dwEquipmentItemValue     = 0;
    m_dwWingItemValue          = 0;
    m_dwSetItemValue           = 0;
    m_dwTotalNonJewelItemValue = 0;

    for (int i = 0; i < iNumMixItems; ++i)
    {
        if (pMixItems[i].m_bMixLuck == TRUE)
            m_bFindMixLuckItem = TRUE;
        if (pMixItems[i].m_dwSpecialItem & RCP_SP_EXCELLENT)
            m_dwExcellentItemValue += pMixItems[i].m_dwMixValue;
        if (pMixItems[i].m_bIsEquipment == TRUE)
            m_dwEquipmentItemValue += pMixItems[i].m_dwMixValue;
        if (pMixItems[i].m_bIsWing == TRUE)
            m_dwWingItemValue += pMixItems[i].m_dwMixValue;
        if (pMixItems[i].m_dwSpecialItem & RCP_SP_SETITEM)
            m_dwSetItemValue += pMixItems[i].m_dwMixValue;
        if (pMixItems[i].m_bIsJewelItem == FALSE)
            m_dwTotalNonJewelItemValue += pMixItems[i].m_dwMixValue;
        m_dwTotalItemValue += pMixItems[i].m_dwMixValue;
    }
}

void CMixRecipes::CalcCharmBonusRate(int iNumMixItems, CMixItem* pMixItems)
{
    m_wTotalCharmBonus = 0;
    for (int i = 0; i < iNumMixItems; ++i)
    {
        if (pMixItems[i].m_bIsCharmItem == TRUE)
            m_wTotalCharmBonus += pMixItems[i].m_iCount;
    }
}

void CMixRecipes::CalcChaosCharmCount(int iNumMixItems, CMixItem* pMixItems)
{
    m_wTotalChaosCharmCount = 0;
    for (int i = 0; i < iNumMixItems; ++i)
    {
        if (pMixItems[i].m_bIsChaosCharmItem == TRUE)
            m_wTotalChaosCharmCount += 1;
    }
}

void CMixRecipes::CalcMixRate(int iNumMixItems, CMixItem* pMixItems)
{
    if (iNumMixItems < 0)
        return;
    if (pMixItems == NULL)
        return;

    m_iSuccessRate = 0;
    if (GetCurRecipe() == NULL)
        return;

    if (GameConfig::GetInstance().IsSoloBalanceEnabled())
    {
        m_iSuccessRate = 100;
        return;
    }

    const auto& recipe = *GetCurRecipe();
    const auto tokenCount = std::clamp<int>(recipe.m_iNumRateData, 0, MAX_MIX_RATE_TOKEN);
    const auto tokens = std::span(recipe.m_RateToken, static_cast<std::size_t>(tokenCount));
    const GameLogic::Items::MixRateInputs inputs{
        static_cast<float>(recipe.m_iSuccessRate),
        static_cast<float>(m_dwTotalItemValue),
        static_cast<float>(m_dwWingItemValue),
        static_cast<float>(m_dwExcellentItemValue),
        static_cast<float>(m_dwEquipmentItemValue),
        static_cast<float>(m_dwSetItemValue),
        static_cast<float>(m_iFirstItemLevel),
        static_cast<float>(m_dwTotalNonJewelItemValue),
        m_bFindMixLuckItem != FALSE,
    };
    const int rawRate = GameLogic::Items::TruncateRate(GameLogic::Items::EvaluateMixRate(tokens, inputs));
    m_iSuccessRate = GameLogic::Items::FinalizeRecipeRate(
        rawRate, recipe.m_iSuccessRate, recipe.m_bCharmOption == 'A', m_wTotalCharmBonus);
}

namespace
{
int HarmonyItemKind(int itemType)
{
    if (ITEM_SWORD <= itemType && itemType < ITEM_STAFF)
        return SI_Weapon;
    if (ITEM_STAFF <= itemType && itemType < ITEM_SHIELD)
        return SI_Staff;
    if (ITEM_SHIELD <= itemType && itemType < ITEM_WING)
        return SI_Defense;
    return SI_None;
}

int ReadHarmonyZen(const CMixItem* item)
{
    if (!item || !g_pUIJewelHarmonyinfo)
        return 0;

    const int kind = HarmonyItemKind(item->m_sType);
    if (kind == SI_None || item->m_wHarmonyOption < 1 || item->m_wHarmonyOption > MAXHARMONYJEWELOPTIONINDEX ||
        item->m_wHarmonyOptionLevel >= 14)
        return 0;
    return g_pUIJewelHarmonyinfo->GetHarmonyJewelOptionInfo(kind, item->m_wHarmonyOption)
        .Zen[item->m_wHarmonyOptionLevel];
}
}

void CMixRecipes::CalcMixReqZen(int iNumMixItems, CMixItem* pMixItems)
{
    if (iNumMixItems < 0)
        return;
    if (iNumMixItems > 0 && pMixItems == NULL)
        return;

    m_dwRequiredZen     = 0;
    MIX_RECIPE* pRecipe = GetCurRecipe();
    if (pRecipe == NULL)
        return;
    const char mode = pRecipe->m_bRequiredZenType;
    const int harmonyZen = mode == 'D' && iNumMixItems > 0 ? ReadHarmonyZen(pMixItems) : 0;
    m_dwRequiredZen = GameLogic::Items::BaseRecipeZen(mode, pRecipe->m_dwRequiredZen, m_iSuccessRate, harmonyZen);
    m_dwRequiredZen = static_cast<DWORD>(GameConfig::GetInstance().ScaleSoloPrice(m_dwRequiredZen));
}
