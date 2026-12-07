// Purpose: Match authored recipes and compute recipe similarity.
// Entry points: Recipe lookup and source checks.
// Collaborators: CMixRecipes and the authored mix inventory rules.
// Invariant: Keep original arithmetic, bit flags, and presentation order.
#include "stdafx.h"
#include "GameLogic/Items/MixMgr.h"
#include "GameLogic/Items/MixSourceCriteria.h"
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

void CMixRecipes::Reset()
{
    ClearCheckRecipeResult();
    std::vector<MIX_RECIPE*>::iterator iter;
    for (iter = m_Recipes.begin(); iter != m_Recipes.end(); ++iter)
    {
        if (*iter != NULL)
        {
            delete *iter;
            *iter = NULL;
        }
    }
    m_Recipes.clear();
}

void CMixRecipes::AddRecipe(MIX_RECIPE* pMixRecipe)
{
    if (pMixRecipe != NULL)
        m_Recipes.push_back(pMixRecipe);
}

BOOL CMixRecipes::IsMixSource(ITEM* pItem)
{
    CMixItem mixitem;
    mixitem.SetItem(pItem, 0);

    if (Check_LuckyItem(pItem->Type) && g_MixRecipeMgr.GetMixInventoryType() != MIXTYPE_JERRIDON)
        return FALSE;

    if (IsCharmItem(mixitem))
    {
        if ((GetCurRecipe() == NULL || GetCurRecipe()->m_bCharmOption == 'A') &&
            m_wTotalCharmBonus + mixitem.m_iCount <= 10)
        {
            return TRUE;
        }
    }

    if (IsChaosCharmItem(mixitem))
    {
        if ((GetCurRecipe() == NULL || GetCurRecipe()->m_bCharmOption == 'A') && m_wTotalChaosCharmCount < 1)
        {
            return TRUE;
        }
    }

    for (std::vector<MIX_RECIPE*>::iterator iter = m_Recipes.begin(); iter != m_Recipes.end(); ++iter)
    {
        const int numSources = std::clamp<int>((*iter)->m_iNumMixSoruces, 0, MAX_MIX_SOURCES);
        for (int j = 0; j < numSources; ++j)
        {
            if (m_wTotalCharmBonus > 0 && (*iter)->m_bCharmOption != 'A')
            {
                continue;
            }
            if (CheckItem((*iter)->m_MixSources[j], mixitem) &&
                !((*iter)->m_bMixOption == 'B' && IsChaosItem(mixitem)) &&
                !((*iter)->m_bMixOption == 'C' && Is380AddedItem(mixitem)) &&
                !((*iter)->m_bMixOption == 'D' && IsFenrirAddedItem(mixitem)) &&
                !((*iter)->m_bMixOption == 'E' && !IsUpgradableItem(mixitem)) &&
                !((*iter)->m_bMixOption == 'G' && !IsSourceOfRefiningStone(mixitem)))
            {
                return TRUE;
            }
        }
    }
    return FALSE;
}

void CMixRecipes::ClearCheckRecipeResult()
{
    m_iCurMixIndex             = 0;
    m_iMostSimilarMixIndex     = 0;
    m_iSuccessRate             = 0;
    m_dwRequiredZen            = 0;
    m_bFindMixLuckItem         = FALSE;
    m_dwTotalItemValue         = 0;
    m_dwExcellentItemValue     = 0;
    m_dwEquipmentItemValue     = 0;
    m_dwWingItemValue          = 0;
    m_dwSetItemValue           = 0;
    m_iFirstItemLevel          = 0;
    m_iFirstItemType           = 0;
    m_dwTotalNonJewelItemValue = 0;
    m_byFirstItemSocketCount   = 0;
    for (int i = 0; i < MAX_SOCKETS; ++i)
    {
        m_byFirstItemSocketSeedID[i]   = SOCKET_EMPTY;
        m_byFirstItemSocketSphereLv[i] = 0;
    }
    m_wTotalCharmBonus      = 0;
    m_wTotalChaosCharmCount = 0;
    std::memset(m_iMixSourceTest, 0, sizeof(m_iMixSourceTest));
    std::memset(m_iMostSimilarMixSourceTest, 0, sizeof(m_iMostSimilarMixSourceTest));
}

int CMixRecipes::CheckRecipe(int iNumMixItems, CMixItem* pMixItems)
{
    m_iCurMixIndex = 0;
    if (iNumMixItems < 0 || (iNumMixItems > 0 && pMixItems == NULL))
    {
        return (-1);
    }

    std::vector<MIX_RECIPE*>::iterator iter;
    for (iter = m_Recipes.begin(); iter != m_Recipes.end(); ++iter)
    {
        for (int i = 0; i < iNumMixItems; ++i)
        {
            pMixItems[i].m_iTestCount = pMixItems[i].m_iCount;
        }
        if (CheckRecipeSub(iter, iNumMixItems, pMixItems) == TRUE)
        {
            m_iCurMixIndex = static_cast<int>(std::distance(m_Recipes.begin(), iter)) + 1;
            EvaluateMixItems(iNumMixItems, pMixItems);
            CalcCharmBonusRate(iNumMixItems, pMixItems);
            CalcMixRate(iNumMixItems, pMixItems);
            CalcMixReqZen(iNumMixItems, pMixItems);
            return (*iter)->m_iMixID;
        }
        else
        {
            m_iSuccessRate  = 0;
            m_dwRequiredZen = 0;
        }
    }
    return (-1);
}

void CMixRecipes::CapturePrimaryMixItem(const CMixItem& item)
{
    m_iFirstItemLevel = item.m_iLevel;
    m_iFirstItemType = item.m_sType;
    m_byFirstItemSocketCount = std::min<BYTE>(item.m_bySocketCount, MAX_SOCKETS);
    if (m_byFirstItemSocketCount == 0)
        return;
    std::copy_n(item.m_bySocketSeedID, MAX_SOCKETS, m_byFirstItemSocketSeedID);
    std::copy_n(item.m_bySocketSphereLv, MAX_SOCKETS, m_byFirstItemSocketSphereLv);
}

bool CMixRecipes::MatchesMixSource(MIX_RECIPE& recipe, int source, CMixItem& item)
{
    return CheckItem(recipe.m_MixSources[source], item) && item.m_iTestCount > 0
        && !(recipe.m_bMixOption == 'H' && IsSourceOfAttachSeedSphereToArmor(item))
        && !(recipe.m_bMixOption == 'I' && IsSourceOfAttachSeedSphereToWeapon(item));
}

namespace
{
bool HasUnmatchedMixMaterials(const MIX_RECIPE& recipe, std::span<const CMixItem> items)
{
    return std::any_of(items.begin(), items.end(), [&](const auto& item) {
        const bool acceptedCharm = item.m_bIsCharmItem && recipe.m_bCharmOption == 'A';
        const bool acceptedChaosCharm = item.m_bIsChaosCharmItem && recipe.m_bChaosCharmOption == 'A';
        return item.m_iTestCount > 0 && !acceptedCharm && !acceptedChaosCharm;
    });
}
}

BOOL CMixRecipes::CheckRecipeSub(std::vector<MIX_RECIPE*>::iterator iter, int iNumMixItems, CMixItem* pMixItems)
{
    auto& recipe = **iter;
    auto materials = std::span(pMixItems, static_cast<std::size_t>(iNumMixItems));
    const int sources = std::clamp<int>(recipe.m_iNumMixSoruces, 0, MAX_MIX_SOURCES);
    for (int source = 0; source < sources; ++source)
    {
        const auto& requirement = recipe.m_MixSources[source];
        bool found = requirement.m_iCountMin == 0;
        int consumed = 0;
        for (auto& item : materials)
        {
            if (!MatchesMixSource(recipe, source, item) || requirement.m_iCountMax < consumed + item.m_iTestCount)
                continue;

            consumed += item.m_iTestCount;
            item.m_iTestCount = 0;
            found = true;
            if (source == 0)
                CapturePrimaryMixItem(item);
        }
        if (!found || consumed < requirement.m_iCountMin)
            return FALSE;
    }
    return !HasUnmatchedMixMaterials(recipe, materials);
}

int CMixRecipes::CheckRecipeSimilarity(int iNumMixItems, CMixItem* pMixItems)
{
    if (iNumMixItems < 0 || (iNumMixItems > 0 && pMixItems == NULL))
    {
        m_iMostSimilarMixIndex = 0;
        return 0;
    }

    if (iNumMixItems == 0 && m_Recipes.size() == 1)
    {
        m_iMostSimilarMixIndex = 1;
        memset(m_iMostSimilarMixSourceTest, 0, sizeof(int) * MAX_MIX_SOURCES);
        const int numSources = std::clamp<int>((*m_Recipes.begin())->m_iNumMixSoruces, 0, MAX_MIX_SOURCES);
        for (int i = 0; i < numSources; ++i)
        {
            m_iMostSimilarMixSourceTest[i] = (*m_Recipes.begin())->m_MixSources[i].m_iCountMax;
        }
        return m_iMostSimilarMixIndex;
    }

    int iMostSimiliarRecipe   = 0;
    int iMostSimiliarityPoint = 0;
    memset(m_iMostSimilarMixSourceTest, 0, sizeof(int) * MAX_MIX_SOURCES);
    memset(m_iMixSourceTest, 0, sizeof(int) * MAX_MIX_SOURCES);

    int iSimilarityPoint;
    for (auto iter = m_Recipes.begin(); iter != m_Recipes.end(); ++iter)
    {
        const int numSources   = std::clamp<int>((*iter)->m_iNumMixSoruces, 0, MAX_MIX_SOURCES);
        const int recipeIdx1   = static_cast<int>(std::distance(m_Recipes.begin(), iter)) + 1;
        memset(m_iMixSourceTest, 0, sizeof(int) * MAX_MIX_SOURCES);
        for (int i = 0; i < numSources; ++i)
            m_iMixSourceTest[i] = (*iter)->m_MixSources[i].m_iCountMax;

        for (int i = 0; i < iNumMixItems; ++i)
            pMixItems[i].m_iTestCount = pMixItems[i].m_iCount;

        iSimilarityPoint = CheckRecipeSimilaritySub(iter, iNumMixItems, pMixItems);
        if (iSimilarityPoint == 1 && m_Recipes.size() > 1)
            iSimilarityPoint = 0;
        if (iSimilarityPoint > iMostSimiliarityPoint ||
            (iSimilarityPoint == iMostSimiliarityPoint && iSimilarityPoint > 0 && m_iCurMixIndex == recipeIdx1))
        {
            iMostSimiliarityPoint = iSimilarityPoint;
            iMostSimiliarRecipe   = recipeIdx1;
            memset(m_iMostSimilarMixSourceTest, 0, sizeof(int) * MAX_MIX_SOURCES);
            for (int i = 0; i < numSources; ++i)
            {
                m_iMostSimilarMixSourceTest[i] = m_iMixSourceTest[i];
            }
        }
    }
    m_iMostSimilarMixIndex = iMostSimiliarRecipe;
    return iMostSimiliarRecipe;
}

int CMixRecipes::CheckRecipeSimilaritySub(std::vector<MIX_RECIPE*>::iterator iter, int iNumMixItems,
                                          CMixItem* pMixItems)
{
    auto& recipe = **iter;
    auto materials = std::span(pMixItems, static_cast<std::size_t>(iNumMixItems));
    const int sources = std::clamp<int>(recipe.m_iNumMixSoruces, 0, MAX_MIX_SOURCES);
    int score = 0;
    for (int source = 0; source < sources; ++source)
    {
        const auto maximum = recipe.m_MixSources[source].m_iCountMax;
        for (auto& item : materials)
        {
            if (!MatchesMixSource(recipe, source, item))
                continue;
            const bool minorMatch = IsChaosJewel(item) || maximum < item.m_iTestCount;
            constexpr std::array slotScores{10, 5, 3};
            score += minorMatch ? 1 : slotScores[std::min<std::size_t>(source, slotScores.size() - 1)];
            if (m_iMixSourceTest[source] > 0)
            {
                m_iMixSourceTest[source] -= item.m_iTestCount;
                item.m_iTestCount -= maximum;
            }
        }
    }
    return HasUnmatchedMixMaterials(recipe, materials) ? 0 : score;
}

bool CMixRecipes::CheckItem(MIX_RECIPE_ITEM& recipe, CMixItem& item)
{
    const GameLogic::Items::MixSourceCriteria criteria{
        {recipe.m_sTypeMin, recipe.m_sTypeMax},
        {recipe.m_iLevelMin, recipe.m_iLevelMax},
        {recipe.m_iDurabilityMin, recipe.m_iDurabilityMax},
        {recipe.m_iOptionMin, recipe.m_iOptionMax},
        static_cast<std::uint32_t>(recipe.m_dwSpecialItem),
    };
    const GameLogic::Items::MixSourceValues source{
        item.m_sType, item.m_iLevel, item.m_iDurability, item.m_iOption,
        static_cast<std::uint32_t>(item.m_dwSpecialItem),
    };
    constexpr auto allowedFlags = RCP_SP_EXCELLENT | RCP_SP_ADD380ITEM | RCP_SP_SETITEM
                               | RCP_SP_HARMONY | RCP_SP_SOCKETITEM;
    return GameLogic::Items::FitsMixSource(criteria, source, allowedFlags);
}

MIX_RECIPE* CMixRecipes::GetCurRecipe()
{
    if (m_iCurMixIndex <= 0 || static_cast<size_t>(m_iCurMixIndex - 1) >= m_Recipes.size())
        return NULL;
    return m_Recipes[m_iCurMixIndex - 1];
}

MIX_RECIPE* CMixRecipes::GetMostSimilarRecipe()
{
    if (m_iMostSimilarMixIndex <= 0 || static_cast<size_t>(m_iMostSimilarMixIndex - 1) >= m_Recipes.size())
        return NULL;
    return m_Recipes[m_iMostSimilarMixIndex - 1];
}

int CMixRecipes::GetCurMixID()
{
    MIX_RECIPE* pRecipe = GetCurRecipe();
    if (pRecipe == NULL)
        return 0;
    return pRecipe->m_iMixID;
}

BOOL CMixRecipes::IsChaosItem(CMixItem& rSource)
{
    if (rSource.m_sType == ITEM_CHAOS_DRAGON_AXE || rSource.m_sType == ITEM_CHAOS_NATURE_BOW ||
        rSource.m_sType == ITEM_CHAOS_LIGHTNING_STAFF)
        return TRUE;
    return FALSE;
}

BOOL CMixRecipes::IsChaosJewel(CMixItem& rSource)
{
    if (rSource.m_sType == ITEM_JEWEL_OF_CHAOS)
        return TRUE;
    return FALSE;
}

BOOL CMixRecipes::Is380AddedItem(CMixItem& rSource)
{
    return rSource.m_b380AddedItem;
}

BOOL CMixRecipes::IsFenrirAddedItem(CMixItem& rSource)
{
    return rSource.m_bFenrirAddedItem;
}

BOOL CMixRecipes::IsUpgradableItem(CMixItem& rSource)
{
    return (rSource.m_bIsEquipment || rSource.m_bIsWing || rSource.m_bIsUpgradedWing || rSource.m_bIs3rdUpgradedWing);
}

namespace
{
// Low-level basic equipment is excluded from refining; contents are the original switch labels.
constexpr std::array kBasicRefiningExclusions{
    ITEM_KRIS, ITEM_SHORT_SWORD, ITEM_RAPIER, ITEM_SWORD_OF_ASSASSIN,
    ITEM_SMALL_AXE, ITEM_HAND_AXE, ITEM_DOUBLE_AXE, ITEM_SMALLMACE,
    ITEM_MORNING_STAR, ITEM_FLAIL, ITEM__SPEAR, ITEM_DRAGON_LANCE,
    ITEM_GIANT_TRIDENT, ITEM_DOUBLE_POLEAXE, ITEM_HALBERD, ITEM_SHORT_BOW,
    ITEM_SMALL_BOW, ITEM_ELVEN_BOW, ITEM_BATTLE_BOW, ITEM_CROSSBOW,
    ITEM_GOLDEN_CROSSBOW, ITEM_ARQUEBUS, ITEM_LIGHT_CROSSBOW, ITEM_SKULL_STAFF,
    ITEM_ANGELIC_STAFF, ITEM_SERPENT_STAFF, ITEM_SMALL_SHIELD, ITEM_HORN_SHIELD,
    ITEM_KITE_SHIELD, ITEM_ELVEN_SHIELD, ITEM_BUCKLER, ITEM_SKULL_SHIELD,
    ITEM_SPIKED_SHIELD, ITEM_PLATE_SHIELD, ITEM_BIG_ROUND_SHIELD, ITEM_BRONZE_HELM,
    ITEM_PAD_HELM, ITEM_BONE_HELM, ITEM_LEATHER_HELM, ITEM_SCALE_HELM,
    ITEM_SPHINX_MASK, ITEM_BRASS_HELM, ITEM_VINE_HELM, ITEM_SILK_HELM,
    ITEM_WIND_HELM, ITEM_BRONZE_ARMOR, ITEM_PAD_ARMOR, ITEM_BONE_ARMOR,
    ITEM_LEATHER_ARMOR, ITEM_SCALE_ARMOR, ITEM_SPHINX_ARMOR, ITEM_BRASS_ARMOR,
    ITEM_VINE_ARMOR, ITEM_SILK_ARMOR, ITEM_WIND_ARMOR, ITEM_BRONZE_PANTS,
    ITEM_PAD_PANTS, ITEM_BONE_PANTS, ITEM_LEATHER_PANTS, ITEM_SCALE_PANTS,
    ITEM_SPHINX_PANTS, ITEM_BRASS_PANTS, ITEM_VINE_PANTS, ITEM_SILK_PANTS,
    ITEM_WIND_PANTS, ITEM_BRONZE_GLOVES, ITEM_PAD_GLOVES, ITEM_BONE_GLOVES,
    ITEM_LEATHER_GLOVES, ITEM_SCALE_GLOVES, ITEM_SPHINX_GLOVES, ITEM_BRASS_GLOVES,
    ITEM_VINE_GLOVES, ITEM_SILK_GLOVES, ITEM_WIND_GLOVES, ITEM_BRONZE_BOOTS,
    ITEM_PAD_BOOTS, ITEM_BONE_BOOTS, ITEM_LEATHER_BOOTS, ITEM_SCALE_BOOTS,
    ITEM_SPHINX_BOOTS, ITEM_BRASS_BOOTS, ITEM_VINE_BOOTS, ITEM_SILK_BOOTS,
    ITEM_WIND_BOOTS,
};
constexpr auto kRefiningExclusionIndex = [] {
    std::array<bool, MAX_ITEM> table{};
    for (const auto type : kBasicRefiningExclusions)
        table[type] = true;
    return table;
}();
}

BOOL CMixRecipes::IsSourceOfRefiningStone(CMixItem& source)
{
    const int type = source.m_sType;
    if (source.m_iLevel >= 4 || type < 0 || type >= MAX_ITEM)
        return TRUE;
    return !kRefiningExclusionIndex[type];
}

BOOL CMixRecipes::IsSourceOfAttachSeedSphereToWeapon(CMixItem& rSource)
{
    if (rSource.m_sType >= ITEM_SEED_SPHERE_FIRE_1 && rSource.m_sType <= ITEM_SEED_SPHERE_EARTH_5)
    {
        int iSeedSphereType = rSource.m_sType - ITEM_WING;
        if (iSeedSphereType % 2 == 0)
            return TRUE;
    }
    return FALSE;
}

BOOL CMixRecipes::IsSourceOfAttachSeedSphereToArmor(CMixItem& rSource)
{
    if (rSource.m_sType >= ITEM_SEED_SPHERE_FIRE_1 && rSource.m_sType <= ITEM_SEED_SPHERE_EARTH_5)
    {
        int iSeedSphereType = rSource.m_sType - ITEM_WING;

        if (iSeedSphereType % 2 == 1)
            return TRUE;
    }
    return FALSE;
}

BOOL CMixRecipes::IsCharmItem(CMixItem& rSource)
{
    return rSource.m_bIsCharmItem;
}

BOOL CMixRecipes::IsChaosCharmItem(CMixItem& rSource)
{
    return rSource.m_bIsChaosCharmItem;
}

BOOL CMixRecipes::IsJewelItem(CMixItem& rSource)
{
    return rSource.m_bIsJewelItem;
}
