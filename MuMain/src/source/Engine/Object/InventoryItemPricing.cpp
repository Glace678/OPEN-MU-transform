// Purpose: format Zen values and compute the existing client repair quotes.
// Entry points: ConvertGold, CalcRepairCost, ConvertRepairGold and RepairAllGold.
// Dependencies: item durability, NPC shop tax and equipped/inventory item lists.
// Invariant: preserve the same conversions, rounding and accumulation order.
// Prices are Zen; durability is in item durability points.

#include "stdafx.h"
#include "Data/GameConfig/GameConfig.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInventory.h"
#include "GameLogic/Items/CSItemOption.h"
#include "UI/NewUI/Inventory/NewUIInventoryCtrl.h"
#include "UI/NewUI/NewUISystem.h"

unsigned int getGoldColor(DWORD Gold)
{
    if (Gold >= 10000000)
    {
        return (255 << 24) + (0 << 16) + (0 << 8) + (255);
    }
    else if (Gold >= 1000000)
    {
        return (255 << 24) + (0 << 16) + (150 << 8) + (255);
    }
    else if (Gold >= 100000)
    {
        return (255 << 24) + (24 << 16) + (201 << 8) + (0);
    }

    return (255 << 24) + (150 << 16) + (220 << 8) + (255);
}

void ConvertGold(double dGold, wchar_t* szText, int iDecimals /*= 0*/)
{
    wchar_t szTemp[256];
    int     iCipherCnt  = 0;
    auto    dwValueTemp = (DWORD)dGold;

    while (dwValueTemp / 1000 > 0)
    {
        iCipherCnt  = iCipherCnt + 3;
        dwValueTemp = dwValueTemp / 1000;
    }

    mu_swprintf(szText, L"%d", dwValueTemp);

    while (iCipherCnt > 0)
    {
        dwValueTemp = (DWORD)dGold;
        dwValueTemp = (dwValueTemp % (int)pow(10.f, (float)iCipherCnt)) / (int)pow(10.f, (float)(iCipherCnt - 3));
        mu_swprintf(szTemp, L",%03d", dwValueTemp);
        wcscat(szText, szTemp);
        iCipherCnt = iCipherCnt - 3;
    }

    if (iDecimals > 0)
    {
        dwValueTemp = (int)(dGold * pow(10.f, (float)iDecimals)) % (int)pow(10.f, (float)iDecimals);
        mu_swprintf(szTemp, L".%d", dwValueTemp);
        wcscat(szText, szTemp);
    }
}

void ConvertGold64(__int64 Gold, wchar_t* Text)
{
    int Gold1 = Gold % 1000;
    int Gold2 = Gold % 1000000 / 1000;
    int Gold3 = Gold % 1000000000 / 1000000;
    int Gold4 = Gold % 1000000000000 / 1000000000;
    int Gold5 = Gold % 1000000000000000 / 1000000000000;
    int Gold6 = Gold / 1000000000000000;
    if (Gold >= 1000000000000000)
        mu_swprintf(Text, L"%d,%03d,%03d,%03d,%03d,%03d", Gold6, Gold5, Gold4, Gold3, Gold2, Gold1);
    else if (Gold >= 1000000000000)
        mu_swprintf(Text, L"%d,%03d,%03d,%03d,%03d", Gold5, Gold4, Gold3, Gold2, Gold1);
    else if (Gold >= 1000000000)
        mu_swprintf(Text, L"%d,%03d,%03d,%03d", Gold4, Gold3, Gold2, Gold1);
    else if (Gold >= 1000000)
        mu_swprintf(Text, L"%d,%03d,%03d", Gold3, Gold2, Gold1);
    else if (Gold >= 1000)
        mu_swprintf(Text, L"%d,%03d", Gold2, Gold1);
    else
        mu_swprintf(Text, L"%d", Gold1);
}

namespace
{
constexpr DWORD kThousandZen = 1000;
constexpr DWORD kMillionZen = 1000000;
constexpr DWORD kBillionZen = 1000000000;

void FormatUnsignedZen(DWORD zen, wchar_t* text)
{
    int ones = zen % kThousandZen;
    int thousands = zen % kMillionZen / kThousandZen;
    int millions = zen % kBillionZen / kMillionZen;
    int billions = zen / kBillionZen;
    if (zen >= kBillionZen)
        mu_swprintf(text, L"%d,%03d,%03d,%03d", billions, millions, thousands, ones);
    else if (zen >= kMillionZen)
        mu_swprintf(text, L"%d,%03d,%03d", millions, thousands, ones);
    else if (zen >= kThousandZen)
        mu_swprintf(text, L"%d,%03d", thousands, ones);
    else
        mu_swprintf(text, L"%d", ones);
}
}

void ConvertTaxGold(DWORD Gold, wchar_t* Text)
{
    Gold += ((LONGLONG)Gold * g_pNPCShop->GetTaxRate()) / 100;

    FormatUnsignedZen(Gold, Text);
}

void ConvertChaosTaxGold(DWORD Gold, wchar_t* Text)
{
    Gold += ((LONGLONG)Gold * g_nChaosTaxRate) / 100;

    FormatUnsignedZen(Gold, Text);
}

int64_t CalcRepairCost(int64_t ItemValue, int Durability, int MaxDurability, short Type, bool SelfRepair)
{
    if (MaxDurability <= 0 || Durability >= MaxDurability || ItemValue < 0)
        return 0;
    // Cap ItemValue at 400M
    int64_t repairGold = std::min<int64_t>(ItemValue, 400000000LL);

    // Calculate percentage of durability lost
    float percent = 1.f - static_cast<float>(Durability) / MaxDurability;
    if (percent > 0.f)
    {
        // Repair cost calculation
        double       fRoot             = sqrt(static_cast<double>(repairGold));
        double       fRootRoot         = sqrt(fRoot);
        const double repairCoefficient = GameConfig::GetInstance().IsSoloBalanceEnabled() ? 3.0 : 3.5;
        repairGold                     = static_cast<int64_t>(repairCoefficient * fRoot * fRootRoot * percent) + 1;

        // Adjust for 0 durability
        if (Durability <= 0)
        {
            if (Type == ITEM_DARK_HORSE_ITEM || Type == ITEM_DARK_RAVEN_ITEM)
            {
                repairGold *= 2;
            }
            else
            {
                repairGold = static_cast<int64_t>(repairGold * 1.4);
            }
        }
    }
    else
    {
        repairGold = 0;  // No cost if no durability loss
    }

    if (SelfRepair)
    {
        // +150% adjustment for self-repair (vs doing it in shop)
        repairGold = static_cast<int64_t>(repairGold * 2.5);
    }

    // Round cost to the nearest 100 or 10
    if (repairGold >= 1000)
    {
        repairGold = (repairGold / 100) * 100;
    }
    else if (repairGold >= 100)
    {
        repairGold = (repairGold / 10) * 10;
    }

    return GameConfig::GetInstance().ScaleSoloPrice(repairGold);
}

int64_t CalcSelfRepairCost(int64_t ItemValue, int Durability, int MaxDurability, short Type)
{
    return CalcRepairCost(ItemValue, Durability, MaxDurability, Type, true);
}

int64_t ConvertRepairGold(int64_t Gold, int Durability, int MaxDurability, short Type, wchar_t* Text)
{
    int64_t repairGold = 0;

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPCSHOP) && g_pNPCShop->IsRepairShop())
    {
        repairGold = CalcRepairCost(Gold, Durability, MaxDurability, Type, false);
    }
    else if (g_pMyInventory->IsVisible() && !g_pNPCShop->IsVisible())
    {
        repairGold = CalcRepairCost(Gold, Durability, MaxDurability, Type, true);
    }

    ConvertGold(repairGold, Text);

    return repairGold;
}

namespace
{
bool IsConsumableOrSpecialRepairItem(int itemType)
{
    if (itemType >= ITEM_POTION + 55 && itemType <= ITEM_POTION + 57)
        return true;
    if ((itemType >= ITEM_HELPER && itemType <= ITEM_DARK_RAVEN_ITEM) ||
        itemType == ITEM_TRANSFORMATION_RING || itemType == ITEM_SPIRIT)
        return true;
    if (itemType == ITEM_BOLT || itemType == ITEM_ARROWS || itemType >= ITEM_POTION)
        return true;
    if (itemType >= ITEM_ORB_OF_TWISTING_SLASH && itemType <= ITEM_ORB_OF_DEATH_STAB)
        return true;
    if ((itemType >= ITEM_LOCHS_FEATHER && itemType <= ITEM_WEAPON_OF_ARCHANGEL) ||
        itemType == ITEM_POTION + 21)
        return true;
    if (itemType == ITEM_WIZARDS_RING)
        return true;
    if (itemType == ITEM_MOONSTONE_PENDANT)
        return true;

    if (itemType >= ITEM_HELPER + 46 && itemType <= ITEM_HELPER + 48)
        return true;
    if (itemType >= ITEM_HELPER + 125 && itemType <= ITEM_HELPER + 127)
        return true;
    if (itemType >= ITEM_POTION + 145 && itemType <= ITEM_POTION + 150)
        return true;
    if (itemType >= ITEM_POTION + 58 && itemType <= ITEM_POTION + 62)
        return true;
    if (itemType == ITEM_POTION + 53)
        return true;
    if (itemType == ITEM_HELPER + 43 || itemType == ITEM_HELPER + 44 || itemType == ITEM_HELPER + 45)
        return true;
    if (itemType >= ITEM_POTION + 70 && itemType <= ITEM_POTION + 71)
        return true;
    if (itemType >= ITEM_POTION + 72 && itemType <= ITEM_POTION + 77)
        return true;
    if (itemType == ITEM_HELPER + 59)
        return true;
    if (itemType >= ITEM_HELPER + 54 && itemType <= ITEM_HELPER + 58)
        return true;
    if (itemType == ITEM_HELPER + 60)
        return true;
    if (itemType == ITEM_HELPER + 61)
        return true;
    if (itemType == ITEM_POTION + 91)
        return true;
    if (itemType >= ITEM_POTION + 92 && itemType <= ITEM_POTION + 93)
        return true;
    if (itemType == ITEM_POTION + 95)
        return true;
    if (itemType >= ITEM_HELPER + 62 && itemType <= ITEM_HELPER + 63)
        return true;
    if (itemType >= ITEM_POTION + 97 && itemType <= ITEM_POTION + 98)
        return true;
    if (itemType == ITEM_POTION + 140)
        return true;
    if (itemType == ITEM_POTION + 96)
        return true;
    if (itemType == ITEM_DEMON || itemType == ITEM_SPIRIT_OF_GUARDIAN)
        return true;
    return false;
}

bool IsLooseRepairExcluded(int itemType)
{
    if (IsConsumableOrSpecialRepairItem(itemType))
        return true;

    if (itemType == ITEM_PET_RUDOLF)
        return true;
    if (itemType == ITEM_PET_PANDA)
        return true;
    if (itemType == ITEM_PET_UNICORN)
        return true;
    if (itemType == ITEM_PET_SKELETON)
        return true;
    if (itemType == ITEM_SNOWMAN_TRANSFORMATION_RING)
        return true;
    if (itemType == ITEM_PANDA_TRANSFORMATION_RING)
        return true;
    if (itemType == ITEM_SKELETON_TRANSFORMATION_RING)
        return true;
    if (itemType == ITEM_HELPER + 69 || itemType == ITEM_HELPER + 70)
        return true;

    if (itemType == ITEM_HORN_OF_FENRIR)
        return true;

    if (itemType == ITEM_HELPER + 66)
        return true;

    if (itemType == ITEM_HELPER + 71 || itemType == ITEM_HELPER + 72 || itemType == ITEM_HELPER + 73 ||
        itemType == ITEM_HELPER + 74 || itemType == ITEM_HELPER + 75)
        return true;

    if (itemType == ITEM_HELPER + 81)
        return true;
    if (itemType == ITEM_HELPER + 82)
        return true;
    if (itemType == ITEM_HELPER + 93)
        return true;
    if (itemType == ITEM_HELPER + 94)
        return true;

    if (itemType >= ITEM_TYPE_CHARM_MIXWING + EWS_BEGIN && itemType <= ITEM_TYPE_CHARM_MIXWING + EWS_END)
        return true;
    if (itemType == ITEM_HELPER + 97 || itemType == ITEM_HELPER + 98 || itemType == ITEM_POTION + 91)
        return true;

    if (itemType == ITEM_HELPER + 121)
        return true;

#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
    if (g_pMyInventory->IsInvenItem(itemType))
        return true;

#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY

    if (itemType >= ITEM_WING + 130 && itemType <= ITEM_WING + 134)
        return true;
    if (itemType == ITEM_HELPER + 109)
        return true;
    if (itemType == ITEM_HELPER + 110)
        return true;
    if (itemType == ITEM_HELPER + 111)
        return true;
    if (itemType == ITEM_HELPER + 112)
        return true;
    if (itemType == ITEM_HELPER + 113)
        return true;
    if (itemType == ITEM_HELPER + 114)
        return true;
    if (itemType == ITEM_HELPER + 115)
        return true;
    if (itemType == ITEM_HELPER + 107)
        return true;
    return false;
}

// Keep the legacy conversion (including text formatting) before excluding
// lucky gear; callers previously accumulated this value in an int total.
int GetRepairAllQuote(ITEM* item, int maxDurability, wchar_t* text)
{
    if (item->Durability >= maxDurability)
        return 0;

    const auto itemValueZen = ItemValue(item, 2);
    const int quoteZen = ConvertRepairGold(itemValueZen, item->Durability, maxDurability, item->Type, text);
    return Check_LuckyItem(item->Type) ? 0 : quoteZen;
}
}

void RepairAllGold()
{
    wchar_t text[100];
    AllRepairGold = 0;

    for (int slot = 0; CharacterMachine != nullptr && slot < MAX_EQUIPMENT; ++slot)
    {
        ITEM* item = &CharacterMachine->Equipment[slot];
        if (item->Type < 0 || item->Type >= MAX_ITEM)
            continue;

        const int maxDurability = CalcMaxDurability(item, &ItemAttribute[item->Type], item->Level);
        if (IsRepairBan(item))
            continue;

        AllRepairGold += GetRepairAllQuote(item, maxDurability, text);
    }

    if (g_pMyInventory == nullptr)
        return;

    auto* inventory = g_pMyInventory->GetInventoryCtrl();
    for (int slot = 0; inventory != nullptr && slot < static_cast<int>(inventory->GetNumberOfItems()); ++slot)
    {
        ITEM* item = inventory->GetItem(slot);
        if (item == nullptr || item->Type < 0 || item->Type >= MAX_ITEM)
            continue;

        const int maxDurability = CalcMaxDurability(item, &ItemAttribute[item->Type], item->Level);
        if (IsLooseRepairExcluded(item->Type) || Check_ItemAction(item, eITEM_REPAIR))
            continue;

        AllRepairGold += GetRepairAllQuote(item, maxDurability, text);
    }
}
