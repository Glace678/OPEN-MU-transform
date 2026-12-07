// Purpose: Classify and value items inserted into a mix.
// Entry points: CMixItem and CMixItemInventory.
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

void CMixItem::Reset()
{
    m_sType               = 0;
    m_iLevel              = 0;
    m_iOption             = 0;
    m_iDurability         = 0;
    m_dwSpecialItem       = 0;
    m_b380AddedItem       = FALSE;
    m_bFenrirAddedItem    = FALSE;
    m_bIsCharmItem        = FALSE;
    m_bIsChaosCharmItem   = FALSE;
    m_bIsJewelItem        = FALSE;
    m_wHarmonyOption      = 0;
    m_wHarmonyOptionLevel = 0;
    m_bMixLuck            = FALSE;
    m_bIsEquipment        = FALSE;
    m_bIsWing             = FALSE;
    m_bIsUpgradedWing     = FALSE;
    m_bIs3rdUpgradedWing  = FALSE;
    m_bySocketCount       = 0;
    for (int i = 0; i < MAX_SOCKETS; ++i)
    {
        m_bySocketSeedID[i]   = SOCKET_EMPTY;
        m_bySocketSphereLv[i] = 0;
    }
    m_bCanStack      = FALSE;
    m_dwMixValue     = 0;
    m_iCount         = 0;
    m_iTestCount     = 0;
    m_bySeedSphereID = SOCKET_EMPTY;
}

void CMixItem::SetItem(ITEM* pItem, DWORD dwMixValue)
{
    Reset();
    if (pItem == NULL)
    {
        return;
    }

    m_sType  = pItem->Type;
    m_iLevel = pItem->Level;

    m_iDurability          = pItem->Durability;
    ReadMixOptions(pItem);
    ClassifyMixItem(pItem);
    ReadSocketAndHarmonyOptions(pItem);
    ClassifyWingAndStack(pItem);
    m_dwMixValue = dwMixValue;
    m_iCount = m_bCanStack ? m_iDurability : 1;
}

void CMixItem::ReadMixOptions(const ITEM* pItem)
{
    const int specialCount = std::clamp<int>(pItem->SpecialNum, 0, MAX_ITEM_SPECIAL);
    for (int i = 0; i < specialCount; i++)
    {
        switch (pItem->Special[i])
        {
            case AT_IMPROVE_MAGIC:
            case AT_IMPROVE_CURSE:
            case AT_IMPROVE_DAMAGE:
            case AT_IMPROVE_DEFENSE:
            case AT_IMPROVE_BLOCKING:
                m_iOption = pItem->SpecialValue[i];
                break;
            case AT_LIFE_REGENERATION:
                m_iOption = pItem->SpecialValue[i] * 4;
                break;
            case AT_LUCK:
                m_bMixLuck = TRUE;
                break;
        }
    }
    if (pItem->ExcellentFlags > 0)
        m_dwSpecialItem |= RCP_SP_EXCELLENT;
    if (pItem->RequireLevel >= 380)
        m_dwSpecialItem |= RCP_SP_ADD380ITEM;
    if (pItem->AncientDiscriminator > 0)
        m_dwSpecialItem |= RCP_SP_SETITEM;
    m_b380AddedItem = pItem->option_380;
}

void CMixItem::ClassifyMixItem(const ITEM* pItem)
{
    if (pItem->Type >= ITEM_SWORD && pItem->Type <= ITEM_BOOTS + MAX_ITEM_INDEX - 1)
        m_bIsEquipment = TRUE;

    if (pItem->Type == ITEM_HORN_OF_FENRIR && pItem->ExcellentFlags != 0)
        m_bFenrirAddedItem = TRUE;

    if (pItem->Type == ITEM_POTION + 53)
        m_bIsCharmItem = TRUE;

    if (pItem->Type == ITEM_POTION + 96)
        m_bIsChaosCharmItem = TRUE;

    if (pItem->Type == ITEM_JEWEL_OF_CHAOS || pItem->Type == ITEM_PACKED_JEWEL_OF_BLESS ||
        pItem->Type == ITEM_PACKED_JEWEL_OF_SOUL || pItem->Type == ITEM_JEWEL_OF_BLESS ||
        pItem->Type == ITEM_JEWEL_OF_SOUL || pItem->Type == ITEM_JEWEL_OF_LIFE ||
        pItem->Type == ITEM_JEWEL_OF_CREATION || pItem->Type == ITEM_JEWEL_OF_GUARDIAN ||
        pItem->Type == ITEM_JEWEL_OF_HARMONY)
        m_bIsJewelItem = TRUE;
}

void CMixItem::ReadSocketAndHarmonyOptions(ITEM* pItem)
{
    m_bySocketCount = std::min<BYTE>(pItem->SocketCount, MAX_SOCKETS);
    if (m_bySocketCount > 0)
    {
        m_dwSpecialItem |= RCP_SP_SOCKETITEM;
        for (int i = 0; i < MAX_SOCKETS; ++i)
        {
            m_bySocketSeedID[i]   = pItem->SocketSeedID[i];
            m_bySocketSphereLv[i] = pItem->SocketSphereLv[i];
        }
        m_dwSpecialItem &= ~static_cast<DWORD>(RCP_SP_ADD380ITEM);
    }
    m_bySeedSphereID = g_SocketItemMgr.GetSeedShpereSeedID(pItem);

    if (pItem->Jewel_Of_Harmony_Option > 0)
    {
        m_dwSpecialItem |= RCP_SP_HARMONY;
        m_wHarmonyOption      = pItem->Jewel_Of_Harmony_Option;
        m_wHarmonyOptionLevel = pItem->Jewel_Of_Harmony_OptionLevel;
    }
}

void CMixItem::ClassifyWingAndStack(const ITEM* pItem)
{
    switch (pItem->Type)
    {
        case ITEM_WING:
        case ITEM_WINGS_OF_HEAVEN:
        case ITEM_WINGS_OF_SATAN:
        case ITEM_WING_OF_CURSE:
            m_bIsWing = TRUE;
            break;
        case ITEM_WINGS_OF_SPIRITS:
        case ITEM_WINGS_OF_SOUL:
        case ITEM_WINGS_OF_DRAGON:
        case ITEM_WINGS_OF_DARKNESS:
        case ITEM_CAPE_OF_LORD:
        case ITEM_WINGS_OF_DESPAIR:
        case ITEM_CAPE_OF_FIGHTER:
            m_bIsUpgradedWing = TRUE;
            break;
        case ITEM_WING_OF_STORM:
        case ITEM_WING_OF_ETERNAL:
        case ITEM_WING_OF_ILLUSION:
        case ITEM_WING_OF_RUIN:
        case ITEM_CAPE_OF_EMPEROR:
        case ITEM_WING_OF_DIMENSION:
        case ITEM_CAPE_OF_OVERRULE:
            m_bIs3rdUpgradedWing = TRUE;
    }

    if (m_bIsWing || m_bIsUpgradedWing || m_bIs3rdUpgradedWing)
    {
        if (m_dwSpecialItem & RCP_SP_EXCELLENT)
            m_dwSpecialItem ^= RCP_SP_EXCELLENT;
    }
    switch (pItem->Type)
    {
        case ITEM_LARGE_HEALING_POTION:
        case ITEM_SMALL_COMPLEX_POTION:
        case ITEM_MEDIUM_COMPLEX_POTION:
        case ITEM_POTION + 53:
        case ITEM_POTION + 88:
        case ITEM_POTION + 89:
        case ITEM_GOLDEN_CHERRY_BLOSSOM_BRANCH:
        case ITEM_POTION + 100:
            m_bCanStack = TRUE;
            break;
    }
}

int CMixItemInventory::AddItem(ITEM* pItem)
{
    if (pItem == NULL)
    {
        return 0;
    }

    BOOL bFind = FALSE;

    for (int i = 0; i < m_iNumMixItems; ++i)
    {
        if (m_MixItems[i] == pItem)
        {
            bFind = TRUE;
            m_MixItems[i].m_dwMixValue += EvaluateMixItemValue(pItem);
            if (m_MixItems[i].m_bCanStack == TRUE)
            {
                m_MixItems[i].m_iCount += pItem->Durability;
            }
            else
            {
                ++m_MixItems[i].m_iCount;
            }
            break;
        }
    }
    if (bFind == FALSE)
    {
        if (m_iNumMixItems >= static_cast<int>(std::size(m_MixItems)))
        {
            return -1;
        }
        m_MixItems[m_iNumMixItems++].SetItem(pItem, EvaluateMixItemValue(pItem));
    }

    return 0;
}

DWORD CMixItemInventory::EvaluateMixItemValue(ITEM* pItem)
{
    DWORD dwMixValue = 0;
    switch (pItem->Type)
    {
        case ITEM_JEWEL_OF_CHAOS:
            dwMixValue = 40000;
            break;
        case ITEM_JEWEL_OF_BLESS:
            dwMixValue = 100000;
            break;
        case ITEM_JEWEL_OF_SOUL:
            dwMixValue = 70000;
            break;
        case ITEM_JEWEL_OF_CREATION:
            dwMixValue = 450000;
            break;
        case ITEM_JEWEL_OF_LIFE:
            dwMixValue = 0;
            break;
        case ITEM_JEWEL_OF_GUARDIAN:
        default:
            constexpr int CraftingValuation = 3;
            dwMixValue                      = ItemValue(pItem, CraftingValuation);
            break;
    }
    return dwMixValue;
}
