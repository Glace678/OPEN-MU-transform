// Purpose: assemble inventory item tooltip rows in their original display order.
// Start here: RenderItemInfo; stages cover title, pricing, item details, requirements, and layout.
// Invariant: pricing authority, stateful options, and the shared text, color, and bold rows are preserved.

#include "Network/Server/SoloBudgetSheet.h"
#include "Network/Server/SoloItemSheet.h"
#include "stdafx.h"
#include "Engine/Object/InventoryItemIdentity.h"
#include "Core/Platform/GameTextDC.h"
#include "Core/Platform/BundledFonts.h"
#include "Data/GameConfig/GameConfig.h"
#include "UI/Legacy/UIManager.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/BindState.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Core/Input/GamepadService.h"
#include "Core/Platform/PlatformDetect.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Audio/DSPlaySound.h"
#include "I18N/All.h"

#include "Scenes/SceneCore.h"

#include "Core/Utilities/Debouncer.h"
#include "GameLogic/Quests/CSQuest.h"
#include "App/Platform/Windows/Local.h"
#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "Engine/AI/GOBoid.h"
#include "GameLogic/Items/CSItemOption.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/NPCs/npcBreeder.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "Character/CSParts.h"
#include "GameLogic/NPCs/npcGateSwitch.h"
#include "GameLogic/Items/CComGem.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "GameLogic/Items/ChangeRingManager.h"
#include "GameLogic/Items/MixMgr.h"
#include "UI/NewUI/Dialogs/NewUICommonMessageBox.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "UI/NewUI/Inventory/NewUIInventoryCtrl.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "Network/Server/SocketSystem.h"
#include "World/MapInfra/PortalMgr.h"
#include "UI/NewUI/NewUISystem.h"
#include "Network/Server/ServerListManager.h"
#include <algorithm>
#include <array>
#include <time.h>
#include <unordered_map>
#include <cstring>
#include <unordered_set>
#include <vector>

#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Camera/CameraProjection.h"

extern int TextNum;
extern int SkipNum;
extern int SommonTable[6];
extern wchar_t ChaosEventName[10][100];

void RequireClass(ITEM_ATTRIBUTE* pItem, const ITEM* instance);

namespace
{
// A colored row changes bold only when the old caller provided a bold value.
template<class... Args>
void AppendStyledRow(int color, bool bold, const wchar_t* format, Args... args)
{
    mu_swprintf(TextList[TextNum], format, args...);
    TextListColor[TextNum] = color;
    TextBold[TextNum] = bold;
    ++TextNum;
}

template<class... Args>
void AppendColoredRow(int color, const wchar_t* format, Args... args)
{
    mu_swprintf(TextList[TextNum], format, args...);
    TextListColor[TextNum] = color;
    ++TextNum;
}

void AppendBlankTooltipRow()
{
    mu_swprintf(TextList[TextNum], L"\n");
    ++TextNum;
    ++SkipNum;
}

constexpr std::size_t NpcPriceTextLength = 100;

bool FormatNpcPriceLine(ITEM* item, bool buying, wchar_t (&line)[NpcPriceTextLength])
{
    wchar_t baseText[NpcPriceTextLength];
    if (!buying)
    {
        ConvertGold(ItemValue(item, 1), baseText);
        mu_swprintf(line, I18N::Game::SellingPriceS, baseText);
        return true;
    }

    std::int64_t base   = 0;
    std::int64_t total  = 0;
    const auto   quoted = g_pNPCShop->TryGetBuyingQuote(item, base, total);
    if (g_pNPCShop->IsServerPricedItem(item) && !quoted)
        return false;

    const auto displayBase = quoted ? base : static_cast<std::int64_t>(static_cast<DWORD>(ItemValue(item, 0)));
    ConvertGold(displayBase, baseText);
    wchar_t totalText[NpcPriceTextLength];
    if (quoted)
        ConvertGold(total, totalText);
    else
        ConvertTaxGold(ItemValue(item, 0), totalText);
    mu_swprintf(line, I18N::Game::PurchasingPriceSS, totalText, baseText);
    return true;
}
static const int g_iChaosCastleLevel[12][2] = {{15, 49}, {50, 119}, {120, 179}, {180, 239}, {240, 299}, {300, 999},
                                               {15, 29}, {30, 99},  {100, 159}, {160, 219}, {220, 279}, {280, 999}};
static const int g_iChaosCastleZen[6]       = {25, 80, 150, 250, 400, 650};
void ResetItemTooltipRows()
{
    TextNum           = 0;
    SkipNum           = 0;

    ZeroMemory(TextListColor, 20 * sizeof(int));
    for (int i = 0; i < 30; i++)
    {
        TextList[i][0] = 0;
    }
}

bool ShowPetItemTooltip(int sx, int sy, ITEM* ip, bool Sell, int Inventype)
{
    if (!Sell && (ip->Type == ITEM_DARK_HORSE_ITEM || ip->Type == ITEM_DARK_RAVEN_ITEM))
    {
        static int s_petItemType  = -1;
        static int s_petInvenType = 0;
        s_petItemType             = ip->Type;
        s_petInvenType            = Inventype;

        static DebouncedAction debouncedPetInfoRequest(
            []() {
                if (g_pMyInventory == nullptr || SocketClient == nullptr)
                {
                    return;
                }
                PetType petType = PetType::DarkRaven;
                if (s_petItemType == ITEM_DARK_HORSE_ITEM)
                {
                    petType = PetType::DarkHorse;

                    if ((g_pMyInventory->GetPointedItemIndex()) == EQUIPMENT_HELPER)
                    {
                        SocketClient->ToGameServer()->SendPetInfoRequest(
                            petType, static_cast<StorageType>(s_petInvenType), EQUIPMENT_HELPER);
                    }
                }
                else if ((g_pMyInventory->GetPointedItemIndex()) == EQUIPMENT_WEAPON_LEFT)
                {
                    SocketClient->ToGameServer()->SendPetInfoRequest(petType, static_cast<StorageType>(s_petInvenType),
                                                                     EQUIPMENT_WEAPON_LEFT);
                }
            },
            1000);  // 1-second intervals

        debouncedPetInfoRequest.invoke();

        giPetManager::RenderPetItemInfo(sx, sy, ip, Inventype);
        return true;
    }
    return false;
}

int DefaultTierTitleColor(const ITEM* ip, int Level)
{
    if (Level >= 7)
        return TEXT_COLOR_YELLOW;
    return ip->SpecialNum > 0 ? TEXT_COLOR_BLUE : TEXT_COLOR_WHITE;
}

int ClassifyItemTitleColor(ITEM* ip, int Level)
{
    if (ip->Type == ITEM_JEWEL_OF_BLESS || ip->Type == ITEM_JEWEL_OF_SOUL || ip->Type == ITEM_JEWEL_OF_CHAOS ||
        ip->Type == ITEM_JEWEL_OF_GUARDIAN || (COMGEM::isCompiledGem(ip)) ||
        ip->Type == ITEM_FLAME_OF_DEATH_BEAM_KNIGHT || ip->Type == ITEM_HORN_OF_HELL_MAINE ||
        ip->Type == ITEM_FEATHER_OF_DARK_PHOENIX || ip->Type == ITEM_EYE_OF_ABYSSAL ||
        ip->Type == ITEM_FLAME_OF_CONDOR || ip->Type == ITEM_FEATHER_OF_CONDOR || ip->Type == ITEM_POTION + 100 ||
        (ip->Type >= ITEM_POTION + 141 && ip->Type <= ITEM_POTION + 144) ||
        (ip->Type >= ITEM_HELPER + 135 && ip->Type <= ITEM_HELPER + 145) ||
        (ip->Type == ITEM_POTION + 160 || ip->Type == ITEM_POTION + 161) || ip->Type == ITEM_JEWEL_OF_LIFE ||
        ip->Type == ITEM_JEWEL_OF_CREATION)
    {
        return TEXT_COLOR_YELLOW;
    }
    if (IsDivineArchangelWeaponItem(ip->Type))
    {
        return TEXT_COLOR_PURPLE;
    }
    if (ip->Type == ITEM_DEVILS_EYE || ip->Type == ITEM_DEVILS_KEY || ip->Type == ITEM_DEVILS_INVITATION)
    {
        return TEXT_COLOR_YELLOW;
    }
    if (ip->Type == ITEM_SCROLL_OF_ARCHANGEL || ip->Type == ITEM_BLOOD_BONE)
    {
        return TEXT_COLOR_YELLOW;
    }
    if (ip->AncientDiscriminator > 0)
    {
        return TEXT_COLOR_GREEN_BLUE;
    }
    if (g_SocketItemMgr.IsSocketItem(ip))
    {
        return TEXT_COLOR_VIOLET;
    }
    if (ip->SpecialNum > 0 && ip->ExcellentFlags > 0)
    {
        return TEXT_COLOR_GREEN;
    }
    if (Level >= 7)
    {
        return TEXT_COLOR_YELLOW;
    }
    return ip->SpecialNum > 0 ? TEXT_COLOR_BLUE : TEXT_COLOR_WHITE;
}

int GetBaseTitleColor(ITEM* ip, int Level, int& nGemType)
{
    int Color = ClassifyItemTitleColor(ip, Level);
    if ((ip->Type >= ITEM_WINGS_OF_SPIRITS && ip->Type <= ITEM_WINGS_OF_DARKNESS) || ip->Type == ITEM_CAPE_OF_LORD ||
        (ip->Type >= ITEM_WING_OF_STORM && ip->Type <= ITEM_CAPE_OF_EMPEROR) ||
        (ip->Type >= ITEM_WINGS_OF_DESPAIR && ip->Type <= ITEM_WING_OF_DIMENSION) ||
        (ip->Type >= ITEM_CAPE_OF_FIGHTER && ip->Type <= ITEM_CAPE_OF_OVERRULE))
        Color = DefaultTierTitleColor(ip, Level);

    nGemType = COMGEM::Check_Jewel(ip->Type);
    if (nGemType != COMGEM::NOGEM)
    {
        Color = TEXT_COLOR_YELLOW;
    }
    return Color;
}

void AppendItemShopPrices(ITEM* ip, bool Sell, int Inventype, int Color)
{
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPCSHOP) && !IsSellingBan(ip) &&
        FormatNpcPriceLine(ip, Sell, TextList[TextNum]))
    {
        TextListColor[TextNum] = Color;
        TextNum++;
        AppendBlankTooltipRow();
    }
    if ((Inventype == SEASON3B::TOOLTIP_TYPE_MY_SHOP || Inventype == SEASON3B::TOOLTIP_TYPE_PURCHASE_SHOP) &&
        !IsPersonalShopBan(ip))
    {
        {
            int     price    = 0;
            int     indexInv = g_pMyShopInventory->GetInventoryCtrl()->GetIndexByItem(ip);
            wchar_t Text[100];

            if (GetPersonalItemPrice(indexInv, price, g_IsPurchaseShop))
            {
                ConvertGold(price, Text);
                mu_swprintf(TextList[TextNum], I18N::Game::SellingPriceS, Text);

                if (price >= 10000000)
                    TextListColor[TextNum] = TEXT_COLOR_RED;
                else if (price >= 1000000)
                    TextListColor[TextNum] = TEXT_COLOR_YELLOW;
                else if (price >= 100000)
                    TextListColor[TextNum] = TEXT_COLOR_GREEN;
                else
                    TextListColor[TextNum] = TEXT_COLOR_WHITE;
                TextBold[TextNum] = true;
                TextNum++;
                AppendBlankTooltipRow();

                DWORD gold = CharacterMachine->Gold;

                if ((int)gold < price && g_IsPurchaseShop == PSHOPWNDTYPE_PURCHASE)
                {
                    TextListColor[TextNum] = TEXT_COLOR_RED;
                    TextBold[TextNum]      = true;
                    mu_swprintf(TextList[TextNum], I18N::Game::YouAreShortOfZen);
                    TextNum++;
                    AppendBlankTooltipRow();
                }
            }
            else if (g_IsPurchaseShop == PSHOPWNDTYPE_SALE)
            {
                TextListColor[TextNum] = TEXT_COLOR_RED;
                TextBold[TextNum]      = true;
                mu_swprintf(TextList[TextNum], I18N::Game::RightClickForPriceSetting);
                TextNum++;
                AppendBlankTooltipRow();
            }
        }
    }
}

bool TryWriteQuestItemTitle(ITEM* ip, ITEM_ATTRIBUTE* p, int Level, int& Color)
{
    if (ip->Type >= ITEM_SCROLL_OF_EMPEROR_RING_OF_HONOR && ip->Type <= ITEM_SOUL_SHARD_OF_WIZARD)
    {
        if (ip->Type == ITEM_SCROLL_OF_EMPEROR_RING_OF_HONOR)
        {
            Color = TEXT_COLOR_YELLOW;
            switch (Level)
            {
                case 0:
                    mu_swprintf(TextList[TextNum], L"%ls", p->Name);
                    break;
                case 1:
                    mu_swprintf(TextList[TextNum], I18N::Game::RingOfHonor);
                    break;
            }
        }
        else if (ip->Type == ITEM_BROKEN_SWORD_DARK_STONE)
        {
            Color = TEXT_COLOR_YELLOW;
            switch (Level)
            {
                case 0:
                    mu_swprintf(TextList[TextNum], L"%ls", p->Name);
                    break;
                case 1:
                    mu_swprintf(TextList[TextNum], I18N::Game::DarkStone);
                    break;
            }
        }
        else
        {
            mu_swprintf(TextList[TextNum], L"%ls", p->Name);
            Color = TEXT_COLOR_YELLOW;
        }
        return true;
    }
    return false;
}

bool TryWriteEventItemTitle(ITEM* ip, int Level)
{
    if (ip->Type == ITEM_POTION + 12)
    {
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], I18N::Game::Zen);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], I18N::Game::Heart);
                break;
            case 2:
                mu_swprintf(TextList[TextNum], L"%ls",
                            (ip->Durability < std::size(ChaosEventName)) ? ChaosEventName[ip->Durability] : L"");
                break;
        }
        return true;
    }
    return false;
}

bool TryWriteLuckyBoxTitle(ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    if (ip->Type == ITEM_BOX_OF_LUCK)
    {
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], I18N::Game::StarOfSacredBirth);
                break;
            case 2:
                mu_swprintf(TextList[TextNum], I18N::Game::Firecracker);
                break;
            case 3:
                mu_swprintf(TextList[TextNum], I18N::Game::HeartOfLove);
                break;
            case 5:
                mu_swprintf(TextList[TextNum], I18N::Game::SilverMedal);
                break;
            case 6:
                mu_swprintf(TextList[TextNum], I18N::Game::GoldMedal);
                break;
            case 7:
                mu_swprintf(TextList[TextNum], I18N::Game::BoxOfHeaven);
                break;
            case 8:
            case 9:
            case 10:
            case 11:
            case 12:
                mu_swprintf(TextList[TextNum], L"%ls +%d", I18N::Game::BoxOfKundun, Level - 7);
                break;
            case 13:
                mu_swprintf(TextList[TextNum], I18N::Game::HeartOfDarkLord);
                break;
            case 14:
                mu_swprintf(TextList[TextNum], I18N::Game::BlueLuckyPouch);
                break;
            case 15:
                mu_swprintf(TextList[TextNum], I18N::Game::RedLuckyPouch);
                break;
        }
        return true;
    }
    if (ip->Type == ITEM_POTION + 12)
    {
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], I18N::Game::Zen);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], I18N::Game::Heart);
                break;
            case 2:
                mu_swprintf(TextList[TextNum], L"%ls",
                            (ip->Durability < std::size(ChaosEventName)) ? ChaosEventName[ip->Durability] : L"");
                break;
        }
        return true;
    }
    return false;
}

bool TryItemTitleFruits(ITEM* ip, ITEM_ATTRIBUTE* p, int Level, int& Color)
{
    if (ip->Type == ITEM_FRUITS)
    {
        Color = TEXT_COLOR_YELLOW;
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::ENG, p->Name);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::STA, p->Name);
                break;
            case 2:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::AGI, p->Name);
                break;
            case 3:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::STR, p->Name);
                break;
            case 4:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::Command, p->Name);
                break;
        }
        return true;
    }
    if (ip->Type == ITEM_LOCHS_FEATHER)
    {
        Color = TEXT_COLOR_YELLOW;
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::CrestOfMonarch);
                break;
        }
        return true;
    }
    if (ip->Type == ITEM_POTION + 21)
    {
        Color = TEXT_COLOR_YELLOW;
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], I18N::Game::Stone);
                break;
            case 2:
                mu_swprintf(TextList[TextNum], I18N::Game::StoneOfFriendship);
                break;
            case 3:
                mu_swprintf(TextList[TextNum], I18N::Game::SignOfLord);
                break;
        }
        return true;
    }
    return false;
}

bool TryWriteArchangelAndRingTitle(ITEM* ip, ITEM_ATTRIBUTE* p, int Level, int& Color)
{
    if (ip->Type == ITEM_WEAPON_OF_ARCHANGEL)
    {
        Color = TEXT_COLOR_YELLOW;
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], I18N::Game::AbsoluteStaffOfArchangel);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], I18N::Game::AbsoluteSwordOfArchangel);
                break;
            case 2:
                mu_swprintf(TextList[TextNum], I18N::Game::AbsoluteCrossbowOfArchangel);
                break;
        }
        return true;
    }
    if (ip->Type == ITEM_WIZARDS_RING)
    {
        Color = TEXT_COLOR_YELLOW;
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], I18N::Game::RingOfWarrior);
                break;
            case 2:
                mu_swprintf(TextList[TextNum], I18N::Game::RingOfWarrior);
                break;
            case 3:
                mu_swprintf(TextList[TextNum], I18N::Game::RingOfGlory);
                break;
        }
        return true;
    }
    if (ip->Type == ITEM_HELPER + 107)
    {
        Color = TEXT_COLOR_YELLOW;
        mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        return true;
    }
    if (ip->Type == ITEM_SIEGE_POTION)
    {
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], I18N::Game::PotionOfBless);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], I18N::Game::PotionOfSoul);
                break;
        }
        return true;
    }
    if (ip->Type == ITEM_HELPER + 7)
    {
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], I18N::Game::Archer);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], I18N::Game::Spearman);
                break;
        }
        return true;
    }
    return false;
}

bool TryWriteSiegeAndSummonTitle(ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    if (ip->Type == ITEM_LIFE_STONE_ITEM)
    {
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], I18N::Game::ScrollOfGuardian);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], I18N::Game::PlaceLifeStone);
                break;
        }
        return true;
    }
    if (ip->Type == ITEM_ALE)
    {
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], I18N::Game::OliveOfLove);
                break;
        }
        return true;
    }
    if (ip->Type == ITEM_ORB_OF_SUMMONING)
    {
        const wchar_t* skillName =
            (SkillAttribute != nullptr && 30 + Level >= 0 && IsValidateSkillIdx(30 + Level))
                ? SkillAttribute[30 + Level].Name
                : p->Name;
        mu_swprintf(TextList[TextNum], L"%ls %ls", skillName, I18N::Game::Jewel);
        return true;
    }
    return false;
}

void WriteTransformationRingTitle(int Level)
{
    if (Level >= 0 && Level < static_cast<int>(std::size(SommonTable)))
    {
        for (int i = 0; i < MAX_MONSTER; i++)
        {
            if (SommonTable[Level] == MonsterScript[i].Type)
            {
                mu_swprintf(TextList[TextNum], L"%ls %ls", MonsterScript[i].Name, I18N::Game::TransformationRing);
                break;
            }
        }
    }
}

bool TryWriteTransformationAndWingTitle(ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    if (ip->Type == ITEM_TRANSFORMATION_RING)
    {
        WriteTransformationRingTitle(Level);
        return true;
    }
    if (ip->Type >= ITEM_WINGS_OF_SPIRITS && ip->Type <= ITEM_WINGS_OF_DARKNESS)
    {
        if (Level == 0)
            mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        else
            mu_swprintf(TextList[TextNum], L"%ls +%d", p->Name, Level);
        return true;
    }
    if ((ip->Type >= ITEM_WING_OF_STORM && ip->Type <= ITEM_CAPE_OF_EMPEROR) ||
             (ip->Type >= ITEM_WINGS_OF_DESPAIR && ip->Type <= ITEM_WING_OF_DIMENSION) ||
             (ip->Type >= ITEM_CAPE_OF_FIGHTER && ip->Type <= ITEM_CAPE_OF_OVERRULE))
    {
        if (Level == 0)
            mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        else
            mu_swprintf(TextList[TextNum], L"%ls +%d", p->Name, Level);
        return true;
    }
    if (ip->Type == ITEM_SPIRIT)
    {
        const bool usesChineseSpiritName = std::strcmp(I18N::GetCurrentLocale(), "zh-CN") == 0;
        const wchar_t* spiritFormat = usesChineseSpiritName ? L"%ls·%ls" : L"%ls of %ls";
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], spiritFormat, p->Name, I18N::Game::DarkHorse);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], spiritFormat, p->Name, I18N::Game::DarkRaven);
                break;
        }
        return true;
    }
    return false;
}

bool TryWriteCapeAndEntryTitle(ITEM* ip, ITEM_ATTRIBUTE* p, int Level, int& Color)
{
    if (ip->Type == ITEM_CAPE_OF_LORD)
    {
        if (Level == 0)
            mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        else
            mu_swprintf(TextList[TextNum], L"%ls +%d", p->Name, Level);
        return true;
    }
    if (ip->Type == ITEM_SYMBOL_OF_KUNDUN)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::KundunMarkDLevel, Level);
        return true;
    }
    if (ip->Type == ITEM_LOST_MAP)
    {
        Color = TEXT_COLOR_YELLOW;
        mu_swprintf(TextList[TextNum], L"%ls +%d", p->Name, Level);
        return true;
    }
    if (ip->Type == ITEM_RED_RIBBON_BOX)
    {
        mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        return true;
    }
    if (ip->Type == ITEM_GREEN_RIBBON_BOX)
    {
        mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        return true;
    }
    if (ip->Type == ITEM_BLUE_RIBBON_BOX)
    {
        mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        return true;
    }
    if (ip->Type == ITEM_SCROLL_OF_FIRE_SCREAM)
    {
        mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        return true;
    }
    if (ip->Type >= ITEM_PUMPKIN_OF_LUCK && ip->Type <= ITEM_JACK_OLANTERN_DRINK)
    {
        mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        return true;
    }
    if (ip->Type == ITEM_PINK_CHOCOLATE_BOX)
    {
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::LilacCandyBox);
                break;
        }
        return true;
    }
    return false;
}

bool TryWriteGiftAndHornTitle(ITEM* ip, ITEM_ATTRIBUTE* p, int Level, int& Color)
{
    if (ip->Type == ITEM_RED_CHOCOLATE_BOX)
    {
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::OrangeCandyBox);
                break;
        }
        return true;
    }
    if (ip->Type == ITEM_BLUE_CHOCOLATE_BOX)
    {
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::NavyCandyBox);
                break;
        }
        return true;
    }
    if (ip->Type >= ITEM_SPLINTER_OF_ARMOR && ip->Type <= ITEM_HORN_OF_FENRIR)
    {
        if (ip->Type == ITEM_HORN_OF_FENRIR)
        {
            Color = TEXT_COLOR_BLUE;
            if ((ip->ExcellentFlags & 63) == 0x01)
                mu_swprintf(TextList[TextNum], L"%ls %ls", p->Name, I18N::Game::Destroy);
            else if ((ip->ExcellentFlags & 63) == 0x02)
                mu_swprintf(TextList[TextNum], L"%ls %ls", p->Name, I18N::Game::Protect);
            else if ((ip->ExcellentFlags & 63) == 0x04)
                mu_swprintf(TextList[TextNum], L"%ls %ls", p->Name, I18N::Game::Illusion);
            else
                mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        }
        else
        {
            Color = TEXT_COLOR_WHITE;
            mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        }
        return true;
    }
    return false;
}

bool TryWriteSpecialWeaponAndGemTitle(ITEM* ip, ITEM_ATTRIBUTE* p, int Level, int& Color, int nGemType)
{
    if (IsDivineArchangelWeaponItem(ip->Type))
    {
        if (Level == 0)
            mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        else
            mu_swprintf(TextList[TextNum], L"%ls +%d", p->Name, Level);
        return true;
    }
    if (nGemType != COMGEM::NOGEM && nGemType % 2 == 1)
    {
        int nGlobalIndex = COMGEM::GetJewelIndex(nGemType, COMGEM::eGEM_NAME);
        mu_swprintf(TextList[TextNum], L"%ls +%d", I18N::Game::Lookup(nGlobalIndex), Level + 1);
        return true;
    }
    if (ip->Type == ITEM_GEMSTONE || ip->Type == ITEM_JEWEL_OF_HARMONY || ip->Type == ITEM_LOWER_REFINE_STONE ||
             ip->Type == ITEM_HIGHER_REFINE_STONE || ip->Type == ITEM_MOONSTONE_PENDANT)
    {
        mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        Color = TEXT_COLOR_YELLOW;
        return true;
    }
    if ((ip->Type >= ITEM_SEED_FIRE && ip->Type <= ITEM_SEED_EARTH) ||
             (ip->Type >= ITEM_SPHERE_MONO && ip->Type <= ITEM_SPHERE_5) ||
             (ip->Type >= ITEM_SEED_SPHERE_FIRE_1 && ip->Type <= ITEM_SEED_SPHERE_EARTH_5))
    {
        mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        Color = TEXT_COLOR_VIOLET;
        return true;
    }
    if (ip->Type == ITEM_POTION + 111)
    {
        Color = TEXT_COLOR_YELLOW;
        mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        return true;
    }
    if (ITEM_SUSPICIOUS_SCRAP_OF_PAPER <= ip->Type && ip->Type <= ITEM_COMPLETE_SECROMICON)
    {
        Color = TEXT_COLOR_YELLOW;
        mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        return true;
    }
    return false;
}

void WriteOrdinaryItemTitle(ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    wchar_t TextName[64];
    if (g_csItemOption.GetSetItemName(TextName, ip->Type, ip->AncientDiscriminator))
    {
        wcsncat(TextName, p->Name, 63 - wcslen(TextName));
        TextName[63] = L'\0';
    }
    else
    {
        wcsncpy(TextName, p->Name, 63);
        TextName[63] = L'\0';
    }

    if (ip->ExcellentFlags > 0)
    {
        if (Level == 0)
            mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::Excellent, TextName);
        else
            mu_swprintf(TextList[TextNum], L"%ls %ls +%d", I18N::Game::Excellent, TextName, Level);
    }
    else
    {
        if (Level == 0)
            mu_swprintf(TextList[TextNum], L"%ls", TextName);
        else
            mu_swprintf(TextList[TextNum], L"%ls +%d", TextName, Level);
    }
}

void AppendItemTitle(ITEM* ip, ITEM_ATTRIBUTE* p, int Level, int& Color, int nGemType)
{
    if (!(TryWriteQuestItemTitle(ip, p, Level, Color) ||
          TryWriteEventItemTitle(ip, Level) ||
          TryWriteLuckyBoxTitle(ip, p, Level) ||
          TryItemTitleFruits(ip, p, Level, Color) ||
          TryWriteArchangelAndRingTitle(ip, p, Level, Color) ||
          TryWriteSiegeAndSummonTitle(ip, p, Level) ||
          TryWriteTransformationAndWingTitle(ip, p, Level) ||
          TryWriteCapeAndEntryTitle(ip, p, Level, Color) ||
          TryWriteGiftAndHornTitle(ip, p, Level, Color) ||
          TryWriteSpecialWeaponAndGemTitle(ip, p, Level, Color, nGemType)))
        WriteOrdinaryItemTitle(ip, p, Level);

    TextListColor[TextNum] = Color;
    TextBold[TextNum]      = true;
    TextNum++;
    AppendBlankTooltipRow();
}

void AppendArchangelSkillOptions(int Level)
{
    int iMana = 0;
    AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::LuckSuccessRateOfJewelOfSoul25);
    AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::LuckCriticalDamageRate5, 20);

    switch (Level)
    {
        case 0: {
            AppendStyledRow(TEXT_COLOR_BLUE, true, I18N::Game::WizardryDmgDRise, 53);
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreaseWizardryDmgLevel20);
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreaseWizardryDmgD, 2);
        }
        break;
        case 1: {
            gSkillManager.GetSkillInformation(AT_SKILL_CYCLONE, 1, NULL, &iMana, NULL);
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::CycloneCuttingSkillManaD, iMana);
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreaseDamageLevel20);
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreaseDamageD, 2);
        }
        break;
        case 2: {
            gSkillManager.GetSkillInformation(AT_SKILL_TRIPLE_SHOT, 1, NULL, &iMana, NULL);
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::TripleShotSkillManaD, iMana);
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreaseDamageLevel20);
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreaseDamageD, 2);
        }
        break;
    }
    AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::ExcellentDamageRate10);
    AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreaseAttackingWizardrySpeedD, 7);
    AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreasesAcquisitionRateOfLifeAfterHuntingMonstersLife8);
    AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreasesAcquisitionRateOfManaAfterHuntingMonstersMana8);
}

void AppendArchangelWeaponStats(ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    if (ip->Type == ITEM_WEAPON_OF_ARCHANGEL)
    {
        int iWeaponSpeed  = 0;
        int iNeedStrength = 0;
        int iNeedDex      = 0;

        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        mu_swprintf(TextList[TextNum], I18N::Game::QuestItem);
        TextBold[TextNum] = false;
        TextNum++;

        TextListColor[TextNum] = TEXT_COLOR_DARKRED;
        mu_swprintf(TextList[TextNum], I18N::Game::RewardReceivedWhenReturnedToTheArchangel);
        TextBold[TextNum] = false;
        TextNum++;
        mu_swprintf(TextList[TextNum], L"\n");
        TextBold[TextNum] = false;
        TextNum++;
        SkipNum++;

        switch (Level)
        {
            case 0:
                AppendStyledRow(TEXT_COLOR_WHITE, false, L"%ls: %d ~ %d", I18N::Game::WizardryDamage, 107, 110);
                iWeaponSpeed  = 20;
                iNeedStrength = 132;
                iNeedDex      = 32;
                break;
            case 1:
                AppendStyledRow(TEXT_COLOR_WHITE, false, L"%ls: %d ~ %d", I18N::Game::OneHandedDamage, 110, 120);
                iWeaponSpeed  = 35;
                iNeedStrength = 381;
                iNeedDex      = 149;
                break;
            case 2:
                AppendStyledRow(TEXT_COLOR_WHITE, false, L"%ls: %d ~ %d", I18N::Game::TwoHandedDamage, 120, 140);
                iWeaponSpeed  = 35;
                iNeedStrength = 140;
                iNeedDex      = 350;
                break;
        }

        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AttackSpeedD, iWeaponSpeed);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::StrengthRequirementD, iNeedStrength);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AgilityRequirementD, iNeedDex);
        mu_swprintf(TextList[TextNum], L"\n");
        TextBold[TextNum] = false;
        TextNum++;
        SkipNum++;
        AppendArchangelSkillOptions(Level);
    }
}

bool TryAppendQuestAndEventDescriptions(ITEM* ip, int Level)
{
    if (ip->Type >= ITEM_SCROLL_OF_EMPEROR_RING_OF_HONOR && ip->Type <= ITEM_SOUL_SHARD_OF_WIZARD)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::QuestItem);
        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotStoreInVault);
        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotBeTraded);
        return true;
    }
    if (ip->Type == ITEM_POTION + 12)
    {
        if (Level <= 1)
        {
            AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::YouCanRegisterByGivingItToTheNPC);
        }
        return true;
    }
    if (ip->Type >= ITEM_HELPER + 46 && ip->Type <= ITEM_HELPER + 48)
    {
        int iMap = 0;
        if (ip->Type == ITEM_HELPER + 46)
            iMap = 39;
        else if (ip->Type == ITEM_HELPER + 47)
            iMap = 56;
        else if (ip->Type == ITEM_HELPER + 48)
            iMap = 58;

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::EnablesEntranceIntoS, I18N::Game::Lookup(iMap));
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::YouWillBeAssignedToAStageAccordingToYourLevel);
        AppendStyledRow(TEXT_COLOR_BLUE, false, L"\n");
        return true;
    }
    if (ip->Type >= ITEM_HELPER + 125 && ip->Type <= ITEM_HELPER + 127)
    {
        int iMap = 0;
        if (ip->Type == ITEM_HELPER + 125)
            iMap = 3057;
        else if (ip->Type == ITEM_HELPER + 126)
            iMap = 2806;
        else if (ip->Type == ITEM_HELPER + 127)
            iMap = 3107;

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::EnablesEntranceIntoS, I18N::Game::Lookup(iMap));
        AppendStyledRow(TEXT_COLOR_BLUE, false, L"\n");
        return true;
    }
    if (ip->Type == ITEM_POTION + 54)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::YouCanAchieveSpecialItemsWithCombinations);
        return true;
    }
    if (ip->Type >= ITEM_POTION + 58 && ip->Type <= ITEM_POTION + 62)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::CongratulationsPleaseContactCSTeamAndChangeItToItem);
        return true;
    }
    if (ip->Type == ITEM_POTION + 83)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::CongratulationsPleaseContactCSTeamAndChangeItToItem);
        return true;
    }
    if (ip->Type >= ITEM_POTION + 145 && ip->Type <= ITEM_POTION + 150)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::CongratulationsPleaseContactCSTeamAndChangeItToItem);
        return true;
    }
    return false;
}

bool TryAppendEventSuppliesDescriptions(ITEM* ip)
{
    if (ip->Type == ITEM_POTION + 53)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreasesTheCombinationRateButOnlyUpToTheMaximumRate);
        return true;
    }
    if (ip->Type == ITEM_HELPER + 43)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreasesExperienceGained);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::WarpCommandWindowAvailable);
        AppendStyledRow(TEXT_COLOR_YELLOW, false, I18N::Game::NotApplicableTo);
        AppendStyledRow(TEXT_COLOR_YELLOW, false, I18N::Game::MasterLevelCharacters);
        return true;
    }
    if (ip->Type == ITEM_HELPER + 44)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreasesExperienceGainedAndItemDropRate);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::WarpCommandWindowAvailable);
        AppendStyledRow(TEXT_COLOR_YELLOW, false, I18N::Game::NotApplicableTo);
        AppendStyledRow(TEXT_COLOR_YELLOW, false, I18N::Game::MasterLevelCharacters);
        return true;
    }
    if (ip->Type == ITEM_HELPER + 45)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::PreventsExperiencesToBeGained);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::WarpCommandWindowAvailable);
        AppendStyledRow(TEXT_COLOR_YELLOW, false, I18N::Game::MasterLevelEXPCannotBeAchievedDuringTheItemUsage);
        return true;
    }
    if (ip->Type >= ITEM_POTION + 70 && ip->Type <= ITEM_POTION + 71)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::NumberOfItemsD, ip->Durability);

        int index = ip->Type - (ITEM_POTION + 70);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::Lookup(2500 + index));
        return true;
    }
    return false;
}

bool TryAppendFestivalAndAccessoryDescriptions(ITEM* ip)
{
    if (ip->Type >= ITEM_POTION + 72 && ip->Type <= ITEM_POTION + 77)
    {
        const ITEM_ADD_OPTION& Item_data = g_pItemAddOptioninfo->GetItemAddOtioninfo(ip->Type);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::Lookup(2503 + (ip->Type - (ITEM_POTION + 72))),
                    Item_data.m_byValue1);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::YouMayContinueToUseTheStrengthenerPower);
        return true;
    }
    if (ip->Type == ITEM_HELPER + 59)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::YouMayFreelyMoveOnward);
        return true;
    }
    return false;
}

bool TryAppendCompanionAndPotionDescriptions(ITEM* ip)
{
    if (ip->Type >= ITEM_HELPER + 54 && ip->Type <= ITEM_HELPER + 58)
    {
        DWORD statpoint = 0;
        statpoint       = ip->Durability * 10;

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::ResetPointD, statpoint);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::ResetsTheStatus);

        AppendBlankTooltipRow();

        TextListColor[TextNum] = TEXT_COLOR_DARKRED;
        mu_swprintf(TextList[TextNum], I18N::Game::ItCanBeUsedWithItemRemoved);
        TextNum++;

        if (ip->Type == ITEM_HELPER + 58)
        {
            if (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_DARK_LORD)
            {
                TextListColor[TextNum] = TEXT_COLOR_WHITE;
            }
            else
            {
                TextListColor[TextNum] = TEXT_COLOR_DARKRED;
            }

            mu_swprintf(TextList[TextNum], I18N::Game::CanBeEquippedByS, I18N::Game::DarkLord);
            TextNum++;
        }
        return true;
    }
    if (ip->Type >= ITEM_POTION + 78 && ip->Type <= ITEM_POTION + 82)
    {
        int   index = ip->Type - (ITEM_POTION + 78);
        DWORD value = 0;

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::NumberOfItemsD, ip->Durability);

        const ITEM_ADD_OPTION& Item_data = g_pItemAddOptioninfo->GetItemAddOtioninfo(ip->Type);
        value                            = Item_data.m_byValue1;

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::Lookup(2512 + index), value);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::StatusForTheSetPeriod);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::ThereSAnIncreaseEffectToIt);

        if (ip->Type == ITEM_POTION + 82)
        {
            AppendStyledRow(TEXT_COLOR_YELLOW, false, I18N::Game::DarkLordUseOnly);
        }

        std::wstring timetext;
        g_StringTime(Item_data.m_Time, timetext, true);
        AppendStyledRow(TEXT_COLOR_PURPLE, false, timetext.c_str());

        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::Available);
        return true;
    }
    return false;
}

bool TryAppendResourcePotionDescriptions(ITEM* ip)
{
    if (ip->Type == ITEM_HELPER + 60)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::ItReducesTheKillingRate);
        return true;
    }
    if (ip->Type == ITEM_HELPER + 62)
    {
        const ITEM_ADD_OPTION& Item_data = g_pItemAddOptioninfo->GetItemAddOtioninfo(ip->Type);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::ExperienceRateIsIncreasedD, Item_data.m_byValue1);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::AutomaticLifeRecoverIncrementD, Item_data.m_byValue2);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::EXPAchievementAndTheAutomaticLifeRecoveryRateIncreases);
        AppendStyledRow(TEXT_COLOR_YELLOW, false, I18N::Game::MasterLevelEXPCannotBeAchievedDuringTheItemUsage);
        return true;
    }
    if (ip->Type == ITEM_HELPER + 63)
    {
        const ITEM_ADD_OPTION& Item_data = g_pItemAddOptioninfo->GetItemAddOtioninfo(ip->Type);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::ItemDropRateIsIncreasedD, Item_data.m_byValue1);
        AppendStyledRow(TEXT_COLOR_BLUE, false,
                        I18N::Game::AutomaticManaRecoveryIncrementInDRate, Item_data.m_byValue2);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::ItemAchievementAndTheAutomaticManaRecoveryIncreasesOnward);
        return true;
    }
    if (ip->Type == ITEM_POTION + 97)
    {
        const ITEM_ADD_OPTION& Item_data = g_pItemAddOptioninfo->GetItemAddOtioninfo(ip->Type);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreasesCriticalDamageBy20);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::YouMayContinueToUseTheStrengthenerPower);
        return true;
    }
    if (ip->Type == ITEM_POTION + 98)
    {
        const ITEM_ADD_OPTION& Item_data = g_pItemAddOptioninfo->GetItemAddOtioninfo(ip->Type);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncresesExcellentDamageBy20);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::YouMayContinueToUseTheStrengthenerPower);
        return true;
    }
    if (ip->Type == ITEM_POTION + 140)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::AutomaticHPRecoveryD, 3);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::MaxHPIncreaseD, 100);
        return true;
    }
    if (ip->Type == ITEM_POTION + 96)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::Minimum1015LevelItemUpgrade);
        AppendStyledRow(TEXT_COLOR_PURPLE, false, I18N::Game::BlocksTheItemDissipation);
        AppendStyledRow(TEXT_COLOR_PURPLE, false,
                        I18N::Game::_1015WhenUpgradingLevelItemPleasePutItInCombinationWindow);
        return true;
    }
    return false;
}

bool TryAppendPetDescriptions(ITEM* ip)
{
    if (ip->Type == ITEM_DEMON)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreasesAttackPowerAndWizardryBy40);
        AppendStyledRow(TEXT_COLOR_PURPLE, false, I18N::Game::IncreasesAttackSpeedBy10);
        return true;
    }
    if (ip->Type == ITEM_SPIRIT_OF_GUARDIAN)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::AlleviatesMonsterSDamageBy30);
        AppendStyledRow(TEXT_COLOR_PURPLE, false, I18N::Game::IncreasesMaximumLifeBy50);
        return true;
    }
    if (ip->Type == ITEM_PET_RUDOLF)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::SurroundingZensAreAutomaticallyCollected);
        return true;
    }
    if (ip->Type == ITEM_PET_SKELETON)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::SurroundingZensAreAutomaticallyCollected);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreasesDamageWizardryAndCurseBy20);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreasesAttackSpeedBy10);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::AndEXPBy30);
        return true;
    }
    if (ip->Type == ITEM_PET_PANDA)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::AutoCollectsZenAroundYou);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::EXPRate50Increase);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreaseDefensiveSkill50);
        return true;
    }
    if (ip->Type == ITEM_PET_UNICORN)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::AutoCollectsZenAroundYou);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::ZenIncrease50);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreaseDefensiveSkill50);
        return true;
    }
    if (ip->Type == ITEM_HELPER + 107)
    {
        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotRepair);
        return true;
    }
    if (ip->Type == ITEM_HELPER + 104)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreaseMaxAGLevel);
        return true;
    }
    if (ip->Type == ITEM_HELPER + 105)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreaseMaxSDLevelx10);
        return true;
    }
    return false;
}

bool TryAppendSpecialRecoveryDescriptions(ITEM* ip)
{
    if (ip->Type == ITEM_HELPER + 103)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false,
                        I18N::Game::UpToDEXPGainIncreaseDependingOnTheNumberOfMembersInYourParty, 170);
        return true;
    }
    if (ip->Type == ITEM_HELPER + 69)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::RememberTheLocationOfOneSDeath);
        if (g_PortalMgr.IsRevivePositionSaved())
        {
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::MoveByARightMouseClick);
            g_PortalMgr.GetRevivePositionText(TextList[TextNum]);
            TextListColor[TextNum] = TEXT_COLOR_BLUE;
            TextBold[TextNum]      = false;
            TextNum++;
        }
        return true;
    }
    if (ip->Type == ITEM_HELPER + 70)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::SaveTheApplicationLocation);
        return true;
    }
    if (ip->Type == ITEM_HELPER + 81)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::ExpAndItemWillBeSecuredWhenCharacterDies);
        TextListColor[TextNum] = TEXT_COLOR_BLUE;
        TextBold[TextNum++]    = false;
        mu_swprintf(TextList[TextNum], I18N::Game::NoPenaltyForDying);
        TextListColor[TextNum] = TEXT_COLOR_BLUE;
        TextBold[TextNum++]    = false;
        mu_swprintf(TextList[TextNum], I18N::Game::RightClickToUse);
        TextListColor[TextNum] = TEXT_COLOR_BLUE;
        TextBold[TextNum++]    = false;
        return true;
    }
    return false;
}

bool TryAppendAdvancedRecoveryDescriptions(ITEM* ip)
{
    if (ip->Type == ITEM_HELPER + 82)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::ItemDurabilityWillNotBeDecreaseForACertainPeriod);
        TextListColor[TextNum] = TEXT_COLOR_BLUE;
        TextBold[TextNum++]    = false;
        mu_swprintf(TextList[TextNum], I18N::Game::KeepsItemDurable);
        TextListColor[TextNum] = TEXT_COLOR_BLUE;
        TextBold[TextNum++]    = false;
        mu_swprintf(TextList[TextNum], I18N::Game::ApplicableToMountableItemsOnlyBesidesPet);
        TextListColor[TextNum] = TEXT_COLOR_BLUE;
        TextBold[TextNum++]    = false;
        return true;
    }
    if (ip->Type == ITEM_HELPER + 93)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::IncreasesExperienceGained);
        TextListColor[TextNum] = TEXT_COLOR_BLUE;
        TextBold[TextNum++]    = false;
        mu_swprintf(TextList[TextNum], I18N::Game::WarpCommandWindowAvailable);
        TextListColor[TextNum] = TEXT_COLOR_BLUE;
        TextBold[TextNum++]    = false;
        return true;
    }
    if (ip->Type == ITEM_HELPER + 94)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::IncreasesExperienceGainedAndItemDropRate);
        TextListColor[TextNum] = TEXT_COLOR_BLUE;
        TextBold[TextNum++]    = false;
        mu_swprintf(TextList[TextNum], I18N::Game::WarpCommandWindowAvailable);
        TextListColor[TextNum] = TEXT_COLOR_BLUE;
        TextBold[TextNum++]    = false;
        return true;
    }
    if (ip->Type == ITEM_HELPER + 61)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::EnablesEntranceIntoS, I18N::Game::IllusionTemple);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::YouWillBeAssignedToAStageAccordingToYourLevel);
        AppendStyledRow(TEXT_COLOR_BLUE, false, L"\n");
        return true;
    }
    return false;
}

bool TryAppendPotionAndBlossomDescriptions(ITEM* ip)
{
    if (ip->Type == ITEM_POTION + 91)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::Lookup(2551));
        return true;
    }
    if (ip->Type == ITEM_POTION + 92)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::YouCanAchieveSpecialItemsWithCombinations);
        AppendStyledRow(TEXT_COLOR_YELLOW, false, I18N::Game::Lookup(2553));
        return true;
    }
    if (ip->Type == ITEM_POTION + 93)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::YouCanAchieveSpecialItemsWithCombinations);
        AppendStyledRow(TEXT_COLOR_YELLOW, false, I18N::Game::Lookup(2556));
        return true;
    }
    if (ip->Type == ITEM_POTION + 95)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::YouCanAchieveSpecialItemsWithCombinations);
        AppendStyledRow(TEXT_COLOR_YELLOW, false, I18N::Game::Lookup(2552));
        return true;
    }
    if (ip->Type == ITEM_POTION + 94)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::NumberOfItemsD, ip->Durability);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::RestoresHPBy65Immediately);
        return true;
    }
    if (ip->Type == ITEM_CHERRY_BLOSSOM_PLAYBOX)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::DropItToReceiveTheGift);
        return true;
    }
    return false;
}

bool TryAppendSpringFestivalDescriptions(ITEM* ip)
{
    if (ip->Type == ITEM_CHERRY_BLOSSOM_WINE)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::_700MaximumManaIncrement);

        std::wstring           timetext;
        const ITEM_ADD_OPTION& Item_data = g_pItemAddOptioninfo->GetItemAddOtioninfo(ip->Type);
        g_StringTime(Item_data.m_Time, timetext, true);
        AppendStyledRow(TEXT_COLOR_PURPLE, false, timetext.c_str());
        return true;
    }
    if (ip->Type == ITEM_CHERRY_BLOSSOM_RICE_CAKE)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::_700MaximumLifeIncrement);
        std::wstring           timetext;
        const ITEM_ADD_OPTION& Item_data = g_pItemAddOptioninfo->GetItemAddOtioninfo(ip->Type);
        g_StringTime(Item_data.m_Time, timetext, true);
        AppendStyledRow(TEXT_COLOR_PURPLE, false, timetext.c_str());
        return true;
    }
    if (ip->Type == ITEM_CHERRY_BLOSSOM_FLOWER_PETAL)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::AttackPowerIncrement40);

        std::wstring           timetext;
        const ITEM_ADD_OPTION& Item_data = g_pItemAddOptioninfo->GetItemAddOtioninfo(ip->Type);
        g_StringTime(Item_data.m_Time, timetext, true);
        AppendStyledRow(TEXT_COLOR_PURPLE, false, timetext.c_str());
        return true;
    }
    if (ip->Type == ITEM_POTION + 88)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::NumberOfItemsD, ip->Durability);
        AppendStyledRow(TEXT_COLOR_BLUE, false,
                        I18N::Game::CollectCherryBlossomsAndTakeItToTheSpiritForItemCompensation);
        AppendStyledRow(TEXT_COLOR_DARKYELLOW, false, I18N::Game::Lookup(2535));
        return true;
    }
    if (ip->Type == ITEM_POTION + 89)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::NumberOfItemsD, ip->Durability);
        AppendStyledRow(TEXT_COLOR_BLUE, false,
                        I18N::Game::CollectCherryBlossomsAndTakeItToTheSpiritForItemCompensation);
        AppendStyledRow(TEXT_COLOR_DARKYELLOW, false, I18N::Game::Lookup(2536));
        return true;
    }
    if (ip->Type == ITEM_GOLDEN_CHERRY_BLOSSOM_BRANCH)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::NumberOfItemsD, ip->Durability);
        AppendStyledRow(TEXT_COLOR_BLUE, false,
                        I18N::Game::CollectCherryBlossomsAndTakeItToTheSpiritForItemCompensation);
        AppendStyledRow(TEXT_COLOR_DARKYELLOW, false, I18N::Game::Lookup(2537));
        return true;
    }
    return false;
}

bool TryAppendCraftingMaterialDescriptions(ITEM* ip)
{
    if (ip->Type == ITEM_OLD_SCROLL)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::AssembleTheScrollOfBloodWith);
        return true;
    }
    if (ip->Type == ITEM_ILLUSION_SORCERER_COVENANT)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::AssembleTheScrollOfBloodWithTheOldScrolls);
        return true;
    }
    if (ip->Type == ITEM_SCROLL_OF_BLOOD)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::ThisIsAMarkOfIllusionSorceryThisIsRequiredToEnterTheTemple);
        return true;
    }
    if (ip->Type == ITEM_POTION + 64)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::MobilitySpeedReducesUponAchievement);
        return true;
    }
    if (ip->Type >= ITEM_FLAME_OF_DEATH_BEAM_KNIGHT && ip->Type <= ITEM_EYE_OF_ABYSSAL)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::QuestItem);
        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotStoreInVault);
        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotBeTraded);
        return true;
    }
    if (ip->Type == ITEM_FLAME_OF_CONDOR)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IngredientsForThe3rdWingAssembly);
        return true;
    }
    if (ip->Type == ITEM_FEATHER_OF_CONDOR)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IngredientsForThe3rdWingAssembly);
        return true;
    }
    if ((ip->Type >= ITEM_SEED_FIRE && ip->Type <= ITEM_SEED_EARTH) ||
             (ip->Type >= ITEM_SPHERE_MONO && ip->Type <= ITEM_SPHERE_5) ||
             (ip->Type >= ITEM_SEED_SPHERE_FIRE_1 && ip->Type <= ITEM_SEED_SPHERE_EARTH_5))
    {
        TextNum = g_SocketItemMgr.AttachToolTipForSeedSphereItem(ip, TextNum);
        return true;
    }
    if (ip->Type == ITEM_HELPER + 71 || ip->Type == ITEM_HELPER + 72 || ip->Type == ITEM_HELPER + 73 ||
             ip->Type == ITEM_HELPER + 74 || ip->Type == ITEM_HELPER + 75)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::ItemSkillLuckOptionWillBeRandomlyAdded);
        return true;
    }
    if (ip->Type == ITEM_MOONSTONE_PENDANT)
    {
        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotRepair);
        return true;
    }
    return false;
}

bool TryAppendWizardRingDescription(ITEM* ip, int Level)
{
    if (ip->Type == ITEM_WIZARDS_RING)
    {
        switch (Level)
        {
            case 0: {
                AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotRepair);
            }
            break;

            case 1: {
                AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::CanBeDroppedAfterLevelD, 40);
                AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotStoreInVault);
                AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotBeTraded);
                AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotBeSold);
            }
            break;
            case 2: {
                AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::CanBeDroppedAfterLevelD, 80);
                AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotStoreInVault);
                AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotBeTraded);
                AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotBeSold);
            }
            break;
            case 3: {
                AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotRepair);
            }
            break;
        }
        return true;
    }
    return false;
}

bool TryAppendWingMixCharmDescription(ITEM* ip)
{
    if (ip->Type >= ITEM_TYPE_CHARM_MIXWING + EWS_BEGIN && ip->Type <= ITEM_TYPE_CHARM_MIXWING + EWS_END)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, L"%ls", I18N::Game::IncreasesYourLuckToCreateWingOfYourWish);

        bool wroteCharmLine = true;
        switch (ip->Type)
        {
            case ITEM_TYPE_CHARM_MIXWING + EWS_KNIGHT_1_CHARM: {
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::IncreasesYourLuckToCreateWingsOfSatan);
            }
            break;
            case ITEM_TYPE_CHARM_MIXWING + EWS_MAGICIAN_1_CHARM: {
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::IncreasesYourLuckToCreateWingsOfHeaven);
            }
            break;
            case ITEM_TYPE_CHARM_MIXWING + EWS_ELF_1_CHARM: {
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::IncreasesYourLuckToCreateWingsOfElf);
            }
            break;
            case ITEM_TYPE_CHARM_MIXWING + EWS_SUMMONER_1_CHARM: {
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::IncreasesYourLuckToCreateWingOfCurse);
            }
            break;
            case ITEM_TYPE_CHARM_MIXWING + EWS_DARKLORD_1_CHARM: {
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::IncreasesYourLuckToCreateCapeOfEmperor);
            }
            break;
            case ITEM_TYPE_CHARM_MIXWING + EWS_KNIGHT_2_CHARM: {
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::IncreasesYourLuckToCreateWingsOfDragon);
            }
            break;
            case ITEM_TYPE_CHARM_MIXWING + EWS_MAGICIAN_2_CHARM: {
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::IncreasesYourLuckToCreateWingsOfSoul);
            }
            break;
            case ITEM_TYPE_CHARM_MIXWING + EWS_ELF_2_CHARM: {
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::IncreasesYourLuckToCreateWingsOfSpirits);
            }
            break;
            case ITEM_TYPE_CHARM_MIXWING + EWS_SUMMONER_2_CHARM: {
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::IncreasesYourLuckToCreateWingOfDespair);
            }
            break;
            case ITEM_TYPE_CHARM_MIXWING + EWS_DARKKNIGHT_2_CHARM: {
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::IncreasesYourLuckToCreateWingsOfDarkness);
            }
            break;
            default:
                wroteCharmLine = false;
                break;
        }

        if (wroteCharmLine)
        {
            TextListColor[TextNum] = TEXT_COLOR_BLUE;
            TextBold[TextNum]      = false;
            TextNum++;
        }
        return true;
    }
    return false;
}

bool TryAppendPaperAndCharmDescriptions(ITEM* ip)
{
    if (ip->Type == ITEM_POTION + 110)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::ItSASignInfusedWithTracesOfDimensions);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::CollectFiveAndTheSignsWillAutomatically);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::TransformIntoAMirrorOfDimensions);
        AppendBlankTooltipRow();
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::DD, ip->Durability, 5);
        AppendStyledRow(TEXT_COLOR_YELLOW, false,
                        I18N::Game::YouNeedDMoreToCreateAMirrorOfDimensions, 5 - ip->Durability);
        return true;
    }
    if (ip->Type == ITEM_POTION + 111)
    {
        AppendStyledRow(TEXT_COLOR_DARKBLUE, false, I18N::Game::ThatSTheOnlyThingThatWillGetLugardToHelpYou);
        AppendStyledRow(TEXT_COLOR_DARKBLUE, false, I18N::Game::EnterTheDoppelgangerArea);
        return true;
    }
    if (ITEM_SUSPICIOUS_SCRAP_OF_PAPER <= ip->Type && ip->Type <= ITEM_COMPLETE_SECROMICON)
    {
        switch (ip->Type)
        {
            case ITEM_SUSPICIOUS_SCRAP_OF_PAPER: {
                AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::DD, ip->Durability, 5);

                AppendStyledRow(TEXT_COLOR_WHITE, false,
                                I18N::Game::ItSAWornPieceOfPaperContainingIncomprehensibleText);
            }
            break;
            case ITEM_GAIONS_ORDER: {
                AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::ItContainsGaionSPlansForTheDestructionOfTheEmpire);
                AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AndOrdersForTheEmpireGuardians);
                AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::YouMayEnterTheFortressOfEmpireGuardians);
            }
            break;
            case ITEM_FIRST_SECROMICON_FRAGMENT:
            case ITEM_SECOND_SECROMICON_FRAGMENT:
            case ITEM_THIRD_SECROMICON_FRAGMENT:
            case ITEM_FOURTH_SECROMICON_FRAGMENT:
            case ITEM_FIFTH_SECROMICON_FRAGMENT:
            case ITEM_SIXTH_SECROMICON_FRAGMENT: {
                AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::ItSPartOfACompleteSecromicon);
            }
            break;
            case ITEM_COMPLETE_SECROMICON: {
                AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IndestructibleMetalSecromicon);
                AppendStyledRow(TEXT_COLOR_WHITE, false,
                                I18N::Game::ContainsInformationAboutGrandWizardEtramuLenosResearch);
            }
            break;
        }
        return true;
    }
    return false;
}

bool TryAppendPremiumUtilityDescriptions(ITEM* ip)
{
    if (ITEM_HELPER + 109 == ip->Type)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AutomaticHPRecoveryD, 3);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IncreasesMaxMana4, 4);
        return true;
    }
    if (ITEM_HELPER + 110 == ip->Type)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AutomaticHPRecoveryD, 3);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IncreaseMaxHP4, 4);
        return true;
    }
    if (ITEM_HELPER + 111 == ip->Type)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AutomaticHPRecoveryD, 3);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IncreasesAcquisitionRateOfZenAfterHuntingMonsters30, 50);
        return true;
    }
    if (ITEM_HELPER + 112 == ip->Type)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AutomaticHPRecoveryD, 3);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::DamageDecrease4, 4);
        return true;
    }
    if (ITEM_HELPER + 113 == ip->Type)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AutomaticHPRecoveryD, 3);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::ExcellentDamageRate10, 10);
        return true;
    }
    if (ITEM_HELPER + 114 == ip->Type)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AutomaticHPRecoveryD, 3);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AttackSpeedIncreaseD, 7);
        return true;
    }
    if (ITEM_HELPER + 115 == ip->Type)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AutomaticHPRecoveryD, 3);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IncreasesAcquisitionRateOfManaAfterHuntingMonstersMana8);
        return true;
    }
    return false;
}

bool TryAppendRestorationAndRerollDescriptions(ITEM* ip)
{
    if (ITEM_POTION + 112 == ip->Type)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::YouCanDoAGoblinCombination2876);
        return true;
    }
    if (ITEM_POTION + 113 == ip->Type)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::YouCanDoAGoblinCombination);
        return true;
    }
    if (ip->Type == ITEM_POTION + 120)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::YouCanAcquireGoblinPointsByUsingTheMUItemShopSStorage);
        return true;
    }
    if (ITEM_POTION + 121 == ip->Type)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::YouCanDoAGoblinCombinationWithAGoldKeyToCreateAGoldenBox);
        return true;
    }
    if (ITEM_POTION + 122 == ip->Type)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false,
                        I18N::Game::YouCanDoAGoblinCombinationWithASilverKeyToCreateASilverBox);
        return true;
    }
    if (ITEM_POTION + 123 == ip->Type)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::YouCanDropItWithAFixedProbabilityOfItTurningIntoARareItem);
        return true;
    }
    if (ITEM_POTION + 124 == ip->Type)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::YouCanDropItWithAFixedProbabilityOfItTurningIntoARareItem);
        return true;
    }
    if (ITEM_POTION + 134 <= ip->Type && ITEM_POTION + 139 >= ip->Type)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::ItSABoxContainingVariousItems);
        return true;
    }
    return false;
}

void AppendLateCatalogDescriptions(ITEM* ip)
{
    if (ITEM_HELPER + 116 == ip->Type)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::BoostsTheItemDropRate);
        TextListColor[TextNum] = TEXT_COLOR_BLUE;

        TextBold[TextNum] = false;
        TextNum++;
    }
    else if (ITEM_HELPER + 121 == ip->Type)
    {
        int iMap = 57;
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::EnablesEntranceIntoS, I18N::Game::Lookup(iMap));
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::YouWillBeAssignedToAStageAccordingToYourLevel);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::UsableDtimes, ip->Durability);
    }
    else if (ip->Type == ITEM_HELPER + 124)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::YouCanEnterToGoldChannel);
        AppendStyledRow(TEXT_COLOR_YELLOW, true, I18N::Game::_7DaysUntilExpiration);
    }
    else if (ip->Type >= ITEM_POTION + 141 && ip->Type <= ITEM_POTION + 144)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::ThrowItAndYouMayReceiveSomeZenOrItems);
    }
    else if (ip->Type == ITEM_POTION + 133)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::NumberOfItemsD, ip->Durability);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::RestoresSDBy65Immediately);
    }
}

void AppendCatalogItemDescription(ITEM* ip, ITEM_ATTRIBUTE* p, int Level, int Color)
{
    if (TryAppendQuestAndEventDescriptions(ip, Level))
        return;
    if (TryAppendEventSuppliesDescriptions(ip))
        return;
    if (TryAppendFestivalAndAccessoryDescriptions(ip))
        return;
    if (TryAppendCompanionAndPotionDescriptions(ip))
        return;
    if (TryAppendResourcePotionDescriptions(ip))
        return;
    if (TryAppendPetDescriptions(ip))
        return;
    if (TryAppendSpecialRecoveryDescriptions(ip))
        return;
    if (TryAppendAdvancedRecoveryDescriptions(ip))
        return;
    if (TryAppendPotionAndBlossomDescriptions(ip))
        return;
    if (TryAppendSpringFestivalDescriptions(ip))
        return;
    if (TryAppendCraftingMaterialDescriptions(ip))
        return;
    if (TryAppendWizardRingDescription(ip, Level))
        return;
    if (TryAppendWingMixCharmDescription(ip))
        return;
    if (TryAppendPaperAndCharmDescriptions(ip))
        return;
    if (TryAppendPremiumUtilityDescriptions(ip))
        return;
    if (TryAppendRestorationAndRerollDescriptions(ip))
        return;
    AppendLateCatalogDescriptions(ip);
}

void AppendAttackDamage(ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    if (!ip->DamageMin)
        return;

    int minindex = 0, maxindex = 0, magicalindex = 0;

    if (!ip->hasSoloQuote && Level >= ip->Jewel_Of_Harmony_OptionLevel)
    {
        StrengthenCapability SC;
        g_pUIJewelHarmonyinfo->GetStrengthenCapability(&SC, ip, 1);

        if (SC.SI_isSP)
        {
            minindex     = SC.SI_SP.SI_minattackpower;
            maxindex     = SC.SI_SP.SI_maxattackpower;
            magicalindex = SC.SI_SP.SI_magicalpower;
        }
    }
    int  DamageMin       = ip->DamageMin;
    int  DamageMax       = ip->DamageMax;
    bool wroteDamageLine = false;
    if (ip->Type >> 4 == 15)
    {
        mu_swprintf(TextList[TextNum], L"%ls: %d ~ %d", I18N::Game::Lookup(40 + 2), DamageMin, DamageMax);
        wroteDamageLine = true;
    }
    else if (ip->Type != ITEM_SCROLL_OF_TELEPORT && ip->Type != ITEM_SCROLL_OF_TELEPORT_ALLY &&
             ip->Type != ITEM_SCROLL_OF_SOUL_BARRIER)
    {
        if (ip->Type >= ITEM_ETC && ip->Type < ITEM_ETC + MAX_ITEM_INDEX)
        {
            const ActionSkillType skillIndex = GetSkillByBook(ip->Type);
            if (!ip->hasSoloQuote && SkillAttribute != nullptr && skillIndex != AT_SKILL_UNDEFINED &&
                IsValidateSkillIdx(static_cast<INT>(skillIndex)))
            {
                const SKILL_ATTRIBUTE& skillAtt = SkillAttribute[skillIndex];
                DamageMin                       = skillAtt.Damage;
                DamageMax                       = skillAtt.Damage + skillAtt.Damage / 2;
            }

            mu_swprintf(TextList[TextNum], L"%ls: %d ~ %d", I18N::Game::WizardryDamage, DamageMin, DamageMax);
            wroteDamageLine = true;
        }
        else
        {
            if (DamageMin + minindex >= DamageMax + maxindex)
                mu_swprintf(TextList[TextNum], L"%ls: %d ~ %d", I18N::Game::Lookup(40 + p->TwoHand),
                            DamageMax + maxindex, DamageMax + maxindex);
            else
                mu_swprintf(TextList[TextNum], L"%ls: %d ~ %d", I18N::Game::Lookup(40 + p->TwoHand),
                            DamageMin + minindex, DamageMax + maxindex);
            wroteDamageLine = true;
        }
    }

    if (wroteDamageLine && DamageMin > 0)
    {
        if (minindex != 0 || maxindex != 0)
        {
            TextListColor[TextNum] = TEXT_COLOR_YELLOW;
            TextBold[TextNum]      = false;
            TextNum++;
        }
        else
        {
            if (ip->ExcellentFlags > 0)
                TextListColor[TextNum] = TEXT_COLOR_BLUE;
            else
                TextListColor[TextNum] = TEXT_COLOR_WHITE;
            TextBold[TextNum] = false;
            TextNum++;
        }
    }
}

void AppendCombatStats(ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    if (ip->Type == ITEM_DEVILS_INVITATION)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::TheRemainingTimeIsShown);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::WhenYouRightClickOnYourMouse);
    }

    AppendAttackDamage(ip, p, Level);
    if (ip->Defense)
    {
        int maxdefense = 0;

        if (!ip->hasSoloQuote && Level >= ip->Jewel_Of_Harmony_OptionLevel)
        {
            StrengthenCapability SC;
            g_pUIJewelHarmonyinfo->GetStrengthenCapability(&SC, ip, 2);

            if (SC.SI_isSD)
            {
                maxdefense = SC.SI_SD.SI_defense;
            }
        }
        mu_swprintf(TextList[TextNum], I18N::Game::DefenseD, ip->Defense + maxdefense);

        if (maxdefense != 0)
            TextListColor[TextNum] = TEXT_COLOR_YELLOW;
        else
        {
            if (ip->Type >= ITEM_HELM && ip->Type < ITEM_BOOTS + MAX_ITEM_INDEX && ip->ExcellentFlags > 0)
                TextListColor[TextNum] = TEXT_COLOR_BLUE;
            else
                TextListColor[TextNum] = TEXT_COLOR_WHITE;
        }

        TextBold[TextNum] = false;
        TextNum++;
    }
    if (ip->MagicDefense)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::SpellResistanceD, ip->MagicDefense);
    }
    if (p->SuccessfulBlocking)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::DefenseRateD, ip->SuccessfulBlocking);
        if (ip->ExcellentFlags > 0)
            TextListColor[TextNum] = TEXT_COLOR_BLUE;
        else
            TextListColor[TextNum] = TEXT_COLOR_WHITE;
        TextBold[TextNum] = false;
        TextNum++;
    }
    if (p->WeaponSpeed)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AttackSpeedD, p->WeaponSpeed);
    }
    if (p->WalkSpeed)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::MovingSpeedD, p->WalkSpeed);
    }
}

void AppendRibbonAndPumpkinHints(ITEM* ip)
{
    if (ip->Type >= ITEM_RED_RIBBON_BOX && ip->Type <= ITEM_BLUE_RIBBON_BOX)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::ThrowItAndYouMayReceiveSomeZenOrItems);
        switch (ip->Type)
        {
            case ITEM_RED_RIBBON_BOX:
                TextListColor[TextNum] = TEXT_COLOR_RED;
                break;
            case ITEM_GREEN_RIBBON_BOX:
                TextListColor[TextNum] = TEXT_COLOR_GREEN;
                break;
            case ITEM_BLUE_RIBBON_BOX:
                TextListColor[TextNum] = TEXT_COLOR_BLUE;
                break;
        }
        TextBold[TextNum] = false;
        TextNum++;
    }
    if (ip->Type >= ITEM_PUMPKIN_OF_LUCK && ip->Type <= ITEM_JACK_OLANTERN_DRINK)  //Halloween event
    {
        wchar_t         Text_data[300];
        ITEM_ADD_OPTION Item_data = g_pItemAddOptioninfo->GetItemAddOtioninfo(ip->Type);

        switch (ip->Type)
        {
            case ITEM_PUMPKIN_OF_LUCK:
                mu_swprintf(TextList[TextNum], I18N::Game::DropItToReceiveTheGift);
                TextListColor[TextNum] = TEXT_COLOR_DARKYELLOW;
                break;
            case ITEM_JACK_OLANTERN_BLESSINGS:
                mu_swprintf(Text_data, I18N::Game::AttackSpeedIncreaseD, Item_data.m_byValue1);
                mu_swprintf(TextList[TextNum], Text_data);
                TextListColor[TextNum] = TEXT_COLOR_DARKYELLOW;
                break;
            case ITEM_JACK_OLANTERN_WRATH:
                mu_swprintf(Text_data, I18N::Game::AttackPowerIncreaseD, Item_data.m_byValue1);
                mu_swprintf(TextList[TextNum], Text_data);
                TextListColor[TextNum] = TEXT_COLOR_DARKYELLOW;
                break;
            case ITEM_JACK_OLANTERN_CRY:
                mu_swprintf(Text_data, I18N::Game::DefensePowerIncreaseD, Item_data.m_byValue1);
                mu_swprintf(TextList[TextNum], Text_data);
                TextListColor[TextNum] = TEXT_COLOR_DARKYELLOW;
                break;
            case ITEM_JACK_OLANTERN_FOOD:
                mu_swprintf(Text_data, I18N::Game::IncreaseMaxLifeD, Item_data.m_byValue1);
                mu_swprintf(TextList[TextNum], Text_data);
                TextListColor[TextNum] = TEXT_COLOR_DARKYELLOW;
                break;
            case ITEM_JACK_OLANTERN_DRINK:
                mu_swprintf(Text_data, I18N::Game::IncreaseMaxManaD, Item_data.m_byValue1);
                mu_swprintf(TextList[TextNum], Text_data);
                TextListColor[TextNum] = TEXT_COLOR_DARKYELLOW;
                break;
        }
        TextBold[TextNum] = false;
        TextNum++;
    }
}

void AppendChocolateAndLuckyBoxHints(ITEM* ip, int Level)
{
    if (ip->Type >= ITEM_PINK_CHOCOLATE_BOX && ip->Type <= ITEM_BLUE_CHOCOLATE_BOX)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::DropItToReceiveTheGift);
        switch (ip->Type)
        {
            case ITEM_PINK_CHOCOLATE_BOX:
                if (Level == 0)
                    TextListColor[TextNum] = TEXT_COLOR_PURPLE;
                else if (Level == 1)
                    TextListColor[TextNum] = TEXT_COLOR_PURPLE;
                break;
            case ITEM_RED_CHOCOLATE_BOX:
                if (Level == 0)
                    TextListColor[TextNum] = TEXT_COLOR_RED;
                else if (Level == 1)
                    TextListColor[TextNum] = TEXT_COLOR_RED;
                break;
            case ITEM_BLUE_CHOCOLATE_BOX:
                if (Level == 0)
                    TextListColor[TextNum] = TEXT_COLOR_BLUE;
                else if (Level == 1)
                    TextListColor[TextNum] = TEXT_COLOR_BLUE;
                break;
        }
        TextBold[TextNum] = false;
        TextNum++;
    }
    if (ip->Type == ITEM_BOX_OF_LUCK)
    {
        if (Level == 7)
        {
            AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::WhenYouDropItOnTheGround);
            AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::RenaZenJewelItem);
            AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::YouWillGetOneOfTheAboveItems);
        }
        else if (Level == 14)
        {
            AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::FreeEntranceToKalima);
            AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IncreaseStamina);
        }
        else
        {
            AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::ThrowItAndYouMayReceiveSomeZenOrItems);
        }
        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotBeSold);
        if (Level == 13)
        {
            AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::CannotStoreInVault);
        }
    }
}

void AppendJewelsAndCompanionHints(ITEM* ip, int Level)
{
    char tCount = COMGEM::CalcCompiledCount(ip);
    if (tCount > 0)
    {
        int nJewelIndex = COMGEM::Check_Jewel_Com(ip->Type);
        if (nJewelIndex != COMGEM::NOGEM)
        {
            AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::DSIsCombined, tCount,
                        I18N::Game::Lookup(COMGEM::GetJewelIndex(nJewelIndex, COMGEM::eGEM_NAME)));
            AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::CanBeUsedAfterDismantling);
        }
    }
    if (ip->Type == ITEM_JEWEL_OF_BLESS)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::ItIsUsedToIncreaseYourItemLevelUpTo6);
    }
    if (ip->Type == ITEM_JEWEL_OF_SOUL)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::ItIsUsedToIncreaseYourItemLevelUpTo789);
    }
    if (ip->Type == ITEM_JEWEL_OF_LIFE)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IncreasesItemOptionBy1Level);
    }
    if (ip->Type == ITEM_DEVILS_EYE || ip->Type == ITEM_DEVILS_KEY)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::ItIsUsedToCombineItemsForADevilSquareInvitation);
    }
    if (ip->Type == ITEM_TOWN_PORTAL_SCROLL && Level >= 1 && Level <= 8)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::WarpToTheCorrespondingAreaAfterDSeconds, 3);
    }
    if (ip->Type == ITEM_JEWEL_OF_CHAOS)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::ItIsUsedToCombineChaosItems);
    }
    if (ip->Type == ITEM_JEWEL_OF_CREATION)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::UsedToCreateFruitsThatIncreaseStats);
    }
    if (ip->Type == ITEM_JEWEL_OF_GUARDIAN)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::CreateAndImproveItemsForSiege);
    }
    if (ip->Type == ITEM_GUARDIAN_ANGEL)  //
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AbsorbDOfDamage, 20);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::MaxHPDIncreased, 50);
    }
    if (ip->Type == ITEM_IMP)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::Increase30OfAttackingWizardryDmg);
    }
}

void AppendEventAndCompanionHints(ITEM* ip, ITEM_ATTRIBUTE* p, int Level, int Color)
{
    AppendRibbonAndPumpkinHints(ip);
    AppendChocolateAndLuckyBoxHints(ip, Level);
    AppendJewelsAndCompanionHints(ip, Level);
}

bool TryAppendBasicWingAndGemEffects(ITEM* ip, int Level)
{
    if ((ip->Type >= ITEM_WING && ip->Type <= ITEM_WINGS_OF_SATAN) || ip->Type == ITEM_WING_OF_CURSE)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IncreaseDOfDamage, 12 + Level * 2);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AbsorbDOfDamage, 12 + Level * 2);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IncreaseSpeed);
        return true;
    }
    if (ip->Type == ITEM_MOONSTONE_PENDANT)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IDOfKanturChiefScientistYouCanEnterTheRefineryTower);
        return true;
    }
    if (ip->Type == ITEM_GEMSTONE)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::JewelWithImpurities);
        return true;
    }
    if (ip->Type == ITEM_JEWEL_OF_HARMONY)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::JewelForItemReinforcement);
        return true;
    }
    if (ip->Type == ITEM_LOWER_REFINE_STONE)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::GrantActualPowerToReinforcedItem);
        return true;
    }
    if (ip->Type == ITEM_HIGHER_REFINE_STONE)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::GrantActualPowerToReinforcedItem);
        return true;
    }
    if (ip->Type == ITEM_POTION + 160)
    {
        // 연장의 보석
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::JewelUsedForRepairingALuckyItem);
        return true;
    }
    if (ip->Type == ITEM_POTION + 161)
    {
        // 상승의 보석
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::JewelForItemReinforcement);
        return true;
    }
    return false;
}

bool TryAppendAdvancedWingEffects(ITEM* ip, int Level)
{
    if ((ip->Type >= ITEM_WINGS_OF_SPIRITS && ip->Type <= ITEM_WINGS_OF_DARKNESS) ||
             ip->Type == ITEM_WINGS_OF_DESPAIR)  //날개
    {
        mu_swprintf(TextList[TextNum], I18N::Game::IncreaseDOfDamage, 32 + Level);  //  데미지 몇%증가.
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        TextBold[TextNum]      = false;
        TextNum++;
        mu_swprintf(TextList[TextNum], I18N::Game::AbsorbDOfDamage, 25 + Level * 2);  //  데미지 몇%흡수.
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        TextBold[TextNum]      = false;
        TextNum++;
        mu_swprintf(TextList[TextNum], I18N::Game::IncreaseSpeed);  //  이동 속도 향상.
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        TextBold[TextNum]      = false;
        TextNum++;
        return true;
    }
    if ((ip->Type >= ITEM_WING_OF_STORM && ip->Type <= ITEM_CAPE_OF_EMPEROR) ||
             ip->Type == ITEM_WING_OF_DIMENSION || ip->Type == ITEM_CAPE_OF_OVERRULE)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IncreaseDOfDamage, 39 + Level * 2);
        if (ip->Type == ITEM_CAPE_OF_EMPEROR || ip->Type == ITEM_CAPE_OF_OVERRULE)
        {
            mu_swprintf(TextList[TextNum], I18N::Game::AbsorbDOfDamage, 24 + Level * 2);
        }
        else
        {
            mu_swprintf(TextList[TextNum], I18N::Game::AbsorbDOfDamage, 39 + Level * 2);
        }
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        TextBold[TextNum]      = false;
        TextNum++;
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IncreaseSpeed);
        return true;
    }
    if (ITEM_WING + 130 <= ip->Type && ip->Type <= ITEM_WING + 135)
    {
        switch (ip->Type)
        {
            case ITEM_WING + 130:
            case ITEM_WING + 135: {
                AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IncreaseDOfDamage, 20 + Level * 2);
                AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AbsorbDOfDamage, 20 + Level * 2);
            }
            break;
            case ITEM_WING + 131:
            case ITEM_WING + 132:
            case ITEM_WING + 133:
            case ITEM_WING + 134: {
                AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IncreaseDOfDamage, 12 + Level * 2);
                AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AbsorbDOfDamage, 12 + Level * 2);
            }
            break;
        }
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IncreaseSpeed);
        return true;
    }
    return false;
}

bool TryAppendSpiritAndFeatherEffects(ITEM* ip, int Level)
{
    if (ip->Type == ITEM_HORN_OF_DINORANT)
    {
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::IncreaseDOfDamage, 15);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::AbsorbDOfDamage, 10);
        return true;
    }
    if (ip->Type == ITEM_SPIRIT)
    {
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], I18N::Game::UsedInDarkHorseResurrection);
                TextNum++;
                break;
            case 1:
                mu_swprintf(TextList[TextNum], I18N::Game::UsedInDarkRavenResurrection);
                TextNum++;
                break;
        }
        return true;
    }
    if (ip->Type == ITEM_LOCHS_FEATHER)
    {
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::UsedToUpgradeWings);
                TextNum++;
                break;
            case 1:
                mu_swprintf(TextList[TextNum], L"%ls", I18N::Game::UsedInCombiningCapeOfLordWarriorSCloak);
                TextNum++;
                break;
        }
        return true;
    }
    return false;
}

bool TryAppendFruitEffects(ITEM* ip, int Level)
{
    if (ip->Type == ITEM_FRUITS)
    {
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::ENG, I18N::Game::Increases13StatPoints);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::STA, I18N::Game::Increases13StatPoints);
                break;
            case 2:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::AGI, I18N::Game::Increases13StatPoints);
                break;
            case 3:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::STR, I18N::Game::Increases13StatPoints);
                break;
            case 4:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::Command, I18N::Game::Increases13StatPoints);
                break;
        }
        TextNum++;
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::ENG, I18N::Game::PossibleToDecreaseStat19Point);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::STA, I18N::Game::PossibleToDecreaseStat19Point);
                break;
            case 2:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::AGI, I18N::Game::PossibleToDecreaseStat19Point);
                break;
            case 3:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::STR, I18N::Game::PossibleToDecreaseStat19Point);
                break;
            case 4:
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::Command,
                            I18N::Game::PossibleToDecreaseStat19Point);
                break;
        }
        TextNum++;
        TextListColor[TextNum] = TEXT_COLOR_DARKRED;
        mu_swprintf(TextList[TextNum], I18N::Game::ItCanBeUsedWithItemRemoved);

        if (Level == 4)
        {
            TextNum++;
            TextListColor[TextNum] = TEXT_COLOR_WHITE;
            mu_swprintf(TextList[TextNum], I18N::Game::CanBeEquippedByS, I18N::Game::DarkLord);
        }
        TextNum++;
        return true;
    }
    return false;
}

bool TryAppendQuestEntryEffects(ITEM* ip, int Level)
{
    if (ip->Type == ITEM_SCROLL_OF_ARCHANGEL)
    {
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        mu_swprintf(TextList[TextNum], I18N::Game::UsedWhenCreatingACloakOfInvisibility);
        TextNum++;
        return true;
    }
    if (ip->Type == ITEM_BLOOD_BONE)
    {
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        mu_swprintf(TextList[TextNum], I18N::Game::UsedWhenCreatingACloakOfInvisibility);
        TextNum++;
        return true;
    }
    if (ip->Type == ITEM_INVISIBILITY_CLOAK)
    {
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        mu_swprintf(TextList[TextNum], I18N::Game::UsedWhenEnteringBloodCastle);
        TextNum++;
        AppendBlankTooltipRow();
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::TheRemainingTimeIsShown);
        AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::WhenYouRightClickOnYourMouse);
        return true;
    }
    if (ip->Type == ITEM_SIEGE_POTION)
    {
        switch (Level)
        {
            case 0: {
                AppendStyledRow(TEXT_COLOR_DARKRED, false, I18N::Game::Damage20IncreaseEffect);
                AppendStyledRow(TEXT_COLOR_DARKRED, false, I18N::Game::Duration60Seconds);
                AppendStyledRow(TEXT_COLOR_DARKRED, false, I18N::Game::OnlyApplicableForCastleGateAndStatue);
            }
            break;
            case 1: {
                AppendStyledRow(TEXT_COLOR_DARKRED, false, I18N::Game::Increase8AGRecoverySpeed);
                AppendStyledRow(TEXT_COLOR_DARKRED, false, I18N::Game::IncreaseResistanceOfLightningAndIce);
                AppendStyledRow(TEXT_COLOR_DARKRED, false, I18N::Game::AttackingSpeedWillIncrease20);
            }
            break;
        }
        return true;
    }
    return false;
}

bool TryAppendSiegeToolEffects(ITEM* ip, int Level)
{
    if (ip->Type == ITEM_HELPER + 7)
    {
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], I18N::Game::Archer);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], I18N::Game::Spearman);
                break;
        }
        TextListColor[TextNum] = TEXT_COLOR_YELLOW;
        TextBold[TextNum]      = false;
        TextNum++;
        return true;
    }
    if (ip->Type == ITEM_LIFE_STONE_ITEM)
    {
        switch (Level)
        {
            case 0:
                mu_swprintf(TextList[TextNum], I18N::Game::ScrollOfGuardian);
                break;
            case 1:
                mu_swprintf(TextList[TextNum], I18N::Game::PlaceLifeStone);
                break;
        }
        TextListColor[TextNum] = TEXT_COLOR_YELLOW;
        TextBold[TextNum]      = false;
        TextNum++;
        return true;
    }
    return false;
}

bool TryAppendCastleGuardEffects(ITEM* ip, int Level)
{
    if (ip->Type == ITEM_ARMOR_OF_GUARDSMAN)
    {
        int startIndex = 0;
        if (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_DARK ||
            gCharacterManager.GetBaseClass(Hero->Class) == CLASS_DARK_LORD ||
            gCharacterManager.GetBaseClass(Hero->Class) == CLASS_RAGEFIGHTER)
        {
            startIndex = 6;
        }

        int HeroLevel = CharacterAttribute->Level;

        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        AppendStyledRow(TEXT_COLOR_WHITE, false, L"%ls%ls\t%ls\t%ls", I18N::Game::ChaosCastle, I18N::Game::Level,
                    I18N::Game::MinLevel, I18N::Game::Cost);

        for (int i = 0; i < 6; i++)
        {
            int Zen = g_iChaosCastleZen[i];

            mu_swprintf(TextList[TextNum], L"%d\t%d ~ %d\t%d,000", i + 1,
                        g_iChaosCastleLevel[startIndex + i][0],
                        std::min<int>(400, g_iChaosCastleLevel[startIndex + i][1]), Zen);
            if ((HeroLevel >= g_iChaosCastleLevel[startIndex + i][0] &&
                 HeroLevel <= g_iChaosCastleLevel[startIndex + i][1]) &&
                gCharacterManager.IsMasterLevel(Hero->Class) == false)
            {
                TextListColor[TextNum] = TEXT_COLOR_DARKYELLOW;
            }
            else
            {
                TextListColor[TextNum] = TEXT_COLOR_WHITE;
            }
            TextBold[TextNum] = false;
            TextNum++;
        }
        mu_swprintf(TextList[TextNum], L"%d\t%ls\t1,000,000", 7, I18N::Game::MasterLevel);
        if (gCharacterManager.IsMasterLevel(Hero->Class) == true)
        {
            TextListColor[TextNum] = TEXT_COLOR_DARKYELLOW;
        }
        else
        {
            TextListColor[TextNum] = TEXT_COLOR_WHITE;
        }
        TextBold[TextNum] = false;
        TextNum++;

        AppendBlankTooltipRow();
        AppendColoredRow(TEXT_COLOR_DARKBLUE, I18N::Game::RightClickToEnter);
        return true;
    }
    return false;
}

void AppendCastleEntryAndCapeEffects(ITEM* ip, int Level)
{
    if (ip->Type == ITEM_POTION + 21)
    {
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        switch (Level)
        {
            case 1:
                mu_swprintf(TextList[TextNum], I18N::Game::UsedInTheOnlineEvent);
                break;
            case 2:
                mu_swprintf(TextList[TextNum], I18N::Game::UsedInTheMyFriendEvent);
                break;
            case 3:
                mu_swprintf(TextList[TextNum], I18N::Game::UseInSiegeRegistration);
                break;
            default:
                break;
        }
        TextNum++;
    }
    else if (ip->Type == ITEM_LOST_MAP || ip->Type == ITEM_SYMBOL_OF_KUNDUN)
    {
        TextNum = RenderHellasItemInfo(ip, TextNum);
    }
    else if (ip->Type == ITEM_CAPE_OF_FIGHTER || ip->Type == ITEM_CAPE_OF_LORD)
    {
        // 망토 관련 옵션변경
        mu_swprintf(TextList[TextNum], I18N::Game::IncreaseDOfDamage, 20 + Level * 2);  //  데미지 몇%증가
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        TextBold[TextNum]      = false;
        TextNum++;
        int _iDamage = (ip->Type == ITEM_CAPE_OF_FIGHTER) ? 10 + Level * 2 : 10 + Level;
        mu_swprintf(TextList[TextNum], I18N::Game::AbsorbDOfDamage, _iDamage);  //  데미지 몇%흡수
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        TextBold[TextNum]      = false;
        TextNum++;
    }
}

void AppendEquipmentEffects(ITEM* ip, ITEM_ATTRIBUTE* p, int Level, int Color)
{
    if (TryAppendBasicWingAndGemEffects(ip, Level))
        return;
    if (TryAppendAdvancedWingEffects(ip, Level))
        return;
    if (TryAppendSpiritAndFeatherEffects(ip, Level))
        return;
    if (TryAppendFruitEffects(ip, Level))
        return;
    if (TryAppendQuestEntryEffects(ip, Level))
        return;
    if (TryAppendSiegeToolEffects(ip, Level))
        return;
    if (TryAppendCastleGuardEffects(ip, Level))
        return;
    AppendCastleEntryAndCapeEffects(ip, Level);
}


bool TryFormatStackDurabilityRow(ITEM* ip, int Level, bool& Success)
{
    if (ip->Type >= ITEM_POTION && ip->Type <= ITEM_ANTIDOTE)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::NumberOfItemsD, ip->Durability);
        Success = true;
        return true;
    }
    if (ip->Type == ITEM_POTION + 21 && Level == 3)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::NumberOfItemsD, ip->Durability);
        Success = true;
        return true;
    }
    if (ip->Type == ITEM_BOLT || ip->Type == ITEM_ARROWS)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::NumberOfItemsD, ip->Durability);
        Success = true;
        return true;
    }
    if (ip->Type >= ITEM_SMALL_SHIELD_POTION && ip->Type <= ITEM_LARGE_COMPLEX_POTION)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::NumberOfItemsD, ip->Durability);
        Success = true;
        return true;
    }
    if (ip->Type == ITEM_POTION + 133)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::NumberOfItemsD, ip->Durability);
        Success = true;
        return true;
    }
    if (ip->Type >= ITEM_JACK_OLANTERN_BLESSINGS && ip->Type <= ITEM_JACK_OLANTERN_DRINK)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::NumberOfItemsD, ip->Durability);
        Success = true;
        return true;
    }
    if (ip->Type >= ITEM_POTION + 153 && ip->Type <= ITEM_POTION + 156)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::NumberOfItemsD, ip->Durability);
        Success = true;
        return true;
    }
    if (ip->Type >= ITEM_SPLINTER_OF_ARMOR && ip->Type <= ITEM_BLESS_OF_GUARDIAN)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::DD, ip->Durability, 20);
        Success = true;
        return true;
    }
    if (ip->Type == ITEM_CLAW_OF_BEAST)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::DD, ip->Durability, 10);
        Success = true;
        return true;
    }
    return false;
}

bool TryFormatCompanionDurabilityRow(ITEM* ip, bool& Success)
{
    if (ip->Type == ITEM_HORN_OF_FENRIR)
    {
        if (ip->bPeriodItem == false)
        {
            mu_swprintf(TextList[TextNum], I18N::Game::LifeD, ip->Durability);
            Success = true;
        }
        return true;
    }
    if (ip->Type >= ITEM_HELPER && ip->Type <= ITEM_HELPER + 7)
    {
        if (ip->bPeriodItem == false)
        {
            mu_swprintf(TextList[TextNum], I18N::Game::LifeD, ip->Durability);
            Success = true;
        }
        return true;
    }
    if (ip->Type == ITEM_TRANSFORMATION_RING)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::DurabilityD, ip->Durability);
        Success = true;
        return true;
    }
    if (ip->Type == ITEM_DEMON || ip->Type == ITEM_SPIRIT_OF_GUARDIAN)
    {
        if (ip->bPeriodItem == false)
        {
            mu_swprintf(TextList[TextNum], I18N::Game::LifeD, ip->Durability);
            Success = true;
        }
        return true;
    }
    if (ip->Type == ITEM_PET_RUDOLF || ip->Type == ITEM_PET_PANDA || ip->Type == ITEM_PET_UNICORN ||
             ip->Type == ITEM_PET_SKELETON)
    {
        if (ip->bPeriodItem == false)
        {
            mu_swprintf(TextList[TextNum], I18N::Game::LifeD, ip->Durability);
            Success = true;
        }
        return true;
    }
    return false;
}

bool TryFormatAdmissionDurabilityRow(ITEM* ip, bool& Success)
{
    if (ip->Type >= ITEM_HELPER + 46 && ip->Type <= ITEM_HELPER + 48)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::UsableDtimes, ip->Durability);
        Success = true;
        return true;
    }
    if (ip->Type >= ITEM_HELPER + 125 && ip->Type <= ITEM_HELPER + 127)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::UsableDtimes, ip->Durability);

        if (ip->Type == ITEM_HELPER + 126)
        {
            TextNum++;
            mu_swprintf(TextList[TextNum], I18N::Game::CanEnterTheMondaySaturdayMap);
        }
        else if (ip->Type == ITEM_HELPER + 127)
        {
            TextNum++;
            mu_swprintf(TextList[TextNum], I18N::Game::CanEnterTheSundayMap);
        }
        Success = true;
        return true;
    }
    if (ip->Type == ITEM_POTION + 53)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::DCombinationSuccessRateIncrease, ip->Durability);
        Success = true;
        return true;
    }
    if (ip->Type == ITEM_HELPER + 61)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::UsableDtimes, ip->Durability);
        Success = true;
        return true;
    }
    if (ip->Type == ITEM_POTION + 100)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::NumberOfItemsD, ip->Durability);
        Success = true;
        return true;
    }
    return false;
}

bool TryFormatPortalDurabilityRow(ITEM* ip, bool& Success)
{
    if (ip->Type == ITEM_HELPER + 70)
    {
        if (ip->Durability == 2)
        {
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::SavesTheLocationWithTheRightMouseClick);
        }
        else if (ip->Durability == 1)
        {
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::ReturnsToTheSavedLocationByAClick);
            g_PortalMgr.GetPortalPositionText(TextList[TextNum]);
            TextListColor[TextNum] = TEXT_COLOR_BLUE;
            TextBold[TextNum]      = false;
            TextNum++;
        }
        return true;
    }
    if (ip->Type >= ITEM_HELPER + 135 && ip->Type <= ITEM_HELPER + 145)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::YouCanAchieveSpecialItemsWithCombinations);
        AppendBlankTooltipRow();
        Success = true;
        return true;
    }
    return false;
}

void FormatEquipmentDurabilityRow(ITEM* ip, ITEM_ATTRIBUTE* p, int Level, BOOL bDurExist, bool& Success)
{
    if ((bDurExist) && (ip->bPeriodItem == false))
    {
        int maxDurability = CalcMaxDurability(ip, p, Level);

        mu_swprintf(TextList[TextNum], I18N::Game::DurabilityDD, ip->Durability, maxDurability);
        Success = true;
    }
    else if (ip->Type >= ITEM_TYPE_CHARM_MIXWING + EWS_BEGIN && ip->Type <= ITEM_TYPE_CHARM_MIXWING + EWS_END)
    {
        mu_swprintf(TextList[TextNum], L"%ls",
                    I18N::Game::Lookup(2732 + (ip->Type - (ITEM_TYPE_CHARM_MIXWING + EWS_BEGIN))));

        Success = true;
    }
    else if (ip->Type == ITEM_HELPER + 121)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::UsableDtimes, ip->Durability);
        Success = true;
    }
}

void FormatItemDurabilityRow(ITEM* ip, ITEM_ATTRIBUTE* p, int Level, BOOL bDurExist, bool& Success)
{
    if (TryFormatStackDurabilityRow(ip, Level, Success))
        return;
    if (TryFormatCompanionDurabilityRow(ip, Success))
        return;
    if (TryFormatAdmissionDurabilityRow(ip, Success))
        return;
    if (TryFormatPortalDurabilityRow(ip, Success))
        return;
    FormatEquipmentDurabilityRow(ip, p, Level, bDurExist, Success);

}

void AppendItemDurability(ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    BOOL bDurExist = FALSE;
    if ((p->Durability || p->MagicDur) &&
            ((ip->Type < ITEM_WING || ip->Type >= ITEM_HELPER) && ip->Type < ITEM_POTION) ||
        (ip->Type >= ITEM_WING && ip->Type <= ITEM_WINGS_OF_DARKNESS) ||
        (ip->Type >= ITEM_WING_OF_STORM && ip->Type <= ITEM_WING_OF_DIMENSION) ||
        (ip->Type >= ITEM_CAPE_OF_FIGHTER && ip->Type <= ITEM_CAPE_OF_OVERRULE))
    {
        bDurExist = TRUE;
    }
    if ((bDurExist || ip->Durability) && (ip->Type < ITEM_LOCHS_FEATHER || ip->Type > ITEM_WEAPON_OF_ARCHANGEL) &&
        !(ip->Type == ITEM_WIZARDS_RING && Level == 1) && !(ip->Type == ITEM_WIZARDS_RING && Level == 2) &&
        !(ip->Type == ITEM_ARMOR_OF_GUARDSMAN) && ip->Type != ITEM_SIEGE_POTION && ip->Type != ITEM_HELPER + 7 &&
        ip->Type != ITEM_LIFE_STONE_ITEM && ip->Type != ITEM_FRAGMENT_OF_HORN &&
        !(ip->Type >= ITEM_POTION + 70 && ip->Type <= ITEM_POTION + 71) &&
        !(ip->Type >= ITEM_HELPER + 54 && ip->Type <= ITEM_HELPER + 58) &&
        !(ip->Type >= ITEM_POTION + 78 && ip->Type <= ITEM_POTION + 82) && !(ip->Type == ITEM_HELPER + 66) &&
        !(ip->Type == ITEM_HELPER + 71 || ip->Type == ITEM_HELPER + 72 || ip->Type == ITEM_HELPER + 73 ||
          ip->Type == ITEM_HELPER + 74 || ip->Type == ITEM_HELPER + 75) &&
        !(ip->Type == ITEM_HELPER + 97) && !(ip->Type == ITEM_HELPER + 98) && !(ip->Type == ITEM_POTION + 91) &&
        !(ip->Type == ITEM_HELPER + 99) && !(ip->Type == ITEM_POTION + 133))
    {
        bool Success = false;
        FormatItemDurabilityRow(ip, p, Level, bDurExist, Success);
        if (Success)
        {
            TextListColor[TextNum] = TEXT_COLOR_WHITE;
            TextBold[TextNum]      = false;
            TextNum++;
        }
    }
    else
    {
        if (ip->Type == ITEM_TRANSFORMATION_RING)
        {
            mu_swprintf(TextList[TextNum], I18N::Game::DurabilityD, ip->Durability);

            TextListColor[TextNum] = TEXT_COLOR_WHITE;
            TextBold[TextNum]      = false;
            TextNum++;
        }
    }
}

void AppendAmmunitionResistanceAndLevel(ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    if (ip->Type == ITEM_BOLT || ip->Type == ITEM_ARROWS)
    {
        if (Level >= 1)
        {
            int value = Level * 2 + 1;

            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreaseDOfDamage, value);
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::AdditionalDmgD, 1);
        }
    }

    for (int i = 0; i < MAX_RESISTANCE; i++)
    {
        if (p->Resistance[i])
        {
            AppendStyledRow(TEXT_COLOR_WHITE, false, I18N::Game::SResistanceD, I18N::Game::Lookup(48 + i), Level + 1);
        }
    }

    if (ip->RequireLevel && (ip->hasSoloQuote || ip->Type != ITEM_LOCHS_FEATHER))
    {
        mu_swprintf(TextList[TextNum], I18N::Game::MinimumLevelRequirementD, ip->RequireLevel);
        if (Network::SoloSheet::HeroStats().Resolve(0, CharacterAttribute->Level) < ip->RequireLevel)
        {
            TextListColor[TextNum] = TEXT_COLOR_RED;
            TextBold[TextNum]      = false;
            TextNum++;
            const int heroLevel = Network::SoloSheet::HeroStats().Resolve(0, CharacterAttribute->Level);
            const int missingLevels = ip->RequireLevel - heroLevel;
            AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::LackingD, missingLevels);
        }
        else
        {
            TextListColor[TextNum] = TEXT_COLOR_WHITE;
            TextBold[TextNum]      = false;
            TextNum++;
        }
    }

}

void CollectRequirementModifiers(ITEM* ip, int Level, int& si_iNeedStrength, int& si_iNeedDex, bool& bRequireStat)
{

    if (!ip->hasSoloQuote && Check_LuckyItem(ip->Type))
        bRequireStat = false;

    if (!ip->hasSoloQuote && Level >= ip->Jewel_Of_Harmony_OptionLevel)
    {
        StrengthenCapability SC;
        g_pUIJewelHarmonyinfo->GetStrengthenCapability(&SC, ip, 0);

        if (SC.SI_isNB)
        {
            si_iNeedStrength = SC.SI_NB.SI_force;
            si_iNeedDex      = SC.SI_NB.SI_activity;
        }
    }

    if (!ip->hasSoloQuote && ip->SocketCount > 0)
    {
        const int socketCount = (std::min)(static_cast<int>(ip->SocketCount), static_cast<int>(MAX_SOCKETS));
        for (int i = 0; i < socketCount; ++i)
        {
            if (ip->SocketSeedID[i] == 38)
            {
                int iReqStrengthDown = g_SocketItemMgr.GetSocketOptionValue(ip, i);
                si_iNeedStrength += iReqStrengthDown;
            }
            else if (ip->SocketSeedID[i] == 39)
            {
                int iReqDexterityDown = g_SocketItemMgr.GetSocketOptionValue(ip, i);
                si_iNeedDex += iReqDexterityDown;
            }
        }
    }

}

void AppendStrengthAndDexterityRequirements(ITEM* ip, int si_iNeedStrength, int si_iNeedDex, bool bRequireStat)
{
    if (ip->RequireStrength && bRequireStat)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::StrengthRequirementD, ip->RequireStrength - si_iNeedStrength);

        WORD Strength;
        const int localStrength = CharacterAttribute->Strength + CharacterAttribute->AddStrength;
        Strength = Network::SoloSheet::HeroStats().Resolve(1, localStrength);
        if (Strength < ip->RequireStrength - si_iNeedStrength)
        {
            TextListColor[TextNum] = TEXT_COLOR_RED;
            TextBold[TextNum]      = false;
            TextNum++;
            AppendStyledRow(TEXT_COLOR_RED, false,
                            I18N::Game::LackingD, (ip->RequireStrength - Strength) - si_iNeedStrength);
        }
        else
        {
            if (si_iNeedStrength != 0)
            {
                TextListColor[TextNum] = TEXT_COLOR_YELLOW;
            }
            else
            {
                TextListColor[TextNum] = TEXT_COLOR_WHITE;
            }

            TextBold[TextNum] = false;
            TextNum++;
        }
    }
    if (ip->RequireDexterity && bRequireStat)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::AgilityRequirementD, ip->RequireDexterity - si_iNeedDex);
        WORD Dexterity;
        const int localDexterity = CharacterAttribute->Dexterity + CharacterAttribute->AddDexterity;
        Dexterity = Network::SoloSheet::HeroStats().Resolve(2, localDexterity);
        if (Dexterity < (ip->RequireDexterity - si_iNeedDex))
        {
            TextListColor[TextNum] = TEXT_COLOR_RED;
            TextBold[TextNum]      = false;
            TextNum++;

            AppendStyledRow(TEXT_COLOR_RED, false,
                            I18N::Game::LackingD, (ip->RequireDexterity - Dexterity) - si_iNeedDex);
        }
        else
        {
            if (si_iNeedDex != 0)
            {
                TextListColor[TextNum] = TEXT_COLOR_YELLOW;
            }
            else
            {
                TextListColor[TextNum] = TEXT_COLOR_WHITE;
            }
            TextBold[TextNum] = false;
            TextNum++;
        }
    }

}

void AppendVitalityEnergyAndCommandRequirements(ITEM* ip, bool bRequireStat)
{
    if (ip->RequireVitality && bRequireStat)  //  요구체력.
    {
        mu_swprintf(TextList[TextNum], I18N::Game::StaminaRequirementD, ip->RequireVitality);

        WORD Vitality;
        const int localVitality = CharacterAttribute->Vitality + CharacterAttribute->AddVitality;
        Vitality = Network::SoloSheet::HeroStats().Resolve(3, localVitality);
        if (Vitality < ip->RequireVitality)
        {
            TextListColor[TextNum] = TEXT_COLOR_RED;
            TextBold[TextNum]      = false;
            TextNum++;
            AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::LackingD, ip->RequireVitality - Vitality);
        }
        else
        {
            TextListColor[TextNum] = TEXT_COLOR_WHITE;
            TextBold[TextNum]      = false;
            TextNum++;
        }
    }

    if (ip->RequireEnergy && bRequireStat)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::EnergyRequirementD, ip->RequireEnergy);

        WORD Energy;
        Energy = Network::SoloSheet::HeroStats().Resolve(4, CharacterAttribute->Energy + CharacterAttribute->AddEnergy);

        if (Energy < ip->RequireEnergy)
        {
            TextListColor[TextNum] = TEXT_COLOR_RED;
            TextBold[TextNum]      = false;
            TextNum++;
            AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::LackingD, ip->RequireEnergy - Energy);
        }
        else
        {
            TextListColor[TextNum] = TEXT_COLOR_WHITE;
            TextBold[TextNum]      = false;
            TextNum++;
        }
    }

    if (ip->RequireCharisma && bRequireStat)
    {
        mu_swprintf(TextList[TextNum], I18N::Game::CharismaRequirementD, ip->RequireCharisma);

        WORD Charisma;
        const int localCharisma = CharacterAttribute->Charisma + CharacterAttribute->AddCharisma;
        Charisma = Network::SoloSheet::HeroStats().Resolve(5, localCharisma);
        if (Charisma < ip->RequireCharisma)
        {
            TextListColor[TextNum] = TEXT_COLOR_RED;
            TextBold[TextNum]      = false;
            TextNum++;
            AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::LackingD, ip->RequireCharisma - Charisma);
        }
        else
        {
            TextListColor[TextNum] = TEXT_COLOR_WHITE;
            TextBold[TextNum]      = false;
            TextNum++;
        }
    }
}

void AppendEquipmentRequirements(ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    AppendAmmunitionResistanceAndLevel(ip, p, Level);
    int si_iNeedStrength = 0;
    int si_iNeedDex = 0;
    bool bRequireStat = true;
    CollectRequirementModifiers(ip, Level, si_iNeedStrength, si_iNeedDex, bRequireStat);
    AppendStrengthAndDexterityRequirements(ip, si_iNeedStrength, si_iNeedDex, bRequireStat);
    AppendVitalityEnergyAndCommandRequirements(ip, bRequireStat);
}

void AppendClassAndEquipmentPerks(ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    if (IsRequireClassRenderItem(ip->Type))
    {
        RequireClass(p, ip);
    }

    if (ip->Type >= MODEL_BOOTS - MODEL_ITEM && ip->Type < MODEL_BOOTS + MAX_ITEM_INDEX - MODEL_ITEM)
    {
        if (Level >= 5)
        {
            AppendBlankTooltipRow();
            AppendStyledRow(TEXT_COLOR_BLUE, true, I18N::Game::IncreasesMovingSpeed);
        }
    }

    if (ip->Type >= MODEL_GLOVES - MODEL_ITEM && ip->Type < MODEL_GLOVES + MAX_ITEM_INDEX - MODEL_ITEM)
    {
        if (Level >= 5)
        {
            AppendBlankTooltipRow();

            AppendStyledRow(TEXT_COLOR_BLUE, true, I18N::Game::SwimmingSpeedIncrease);
        }
    }
    if ((ip->Type >= MODEL_STAFF - MODEL_ITEM && ip->Type < MODEL_STAFF + MAX_ITEM_INDEX - MODEL_ITEM) ||
        (ip->Type == (static_cast<int>(MODEL_RUNE_BLADE) - MODEL_ITEM)) ||
        (ip->Type == (static_cast<int>(MODEL_EXPLOSION_BLADE) - MODEL_ITEM)) ||
        (ip->Type == (static_cast<int>(MODEL_SWORD_DANCER) - MODEL_ITEM)) ||
        (ip->Type == (static_cast<int>(MODEL_DARK_REIGN_BLADE) - MODEL_ITEM)) ||
        (ip->Type == (static_cast<int>(MODEL_IMPERIAL_SWORD) - MODEL_ITEM)))
    {
        AppendBlankTooltipRow();

        int nText = ITEM_BOOK_OF_SAHAMUTT <= ip->Type && ip->Type <= ITEM_STAFF + 29 ? 1691 : 79;
        ::mu_swprintf(TextList[TextNum], I18N::Game::Lookup(nText), ip->MagicPower);

        TextListColor[TextNum] = TEXT_COLOR_BLUE;
        TextBold[TextNum]      = true;
        TextNum++;
    }

    if (IsCepterItem(ip->Type) == true)
    {
        AppendBlankTooltipRow();
        AppendStyledRow(TEXT_COLOR_BLUE, true, I18N::Game::IncreasePetAttackAsD, ip->MagicPower);
    }

    if (ip->SpecialNum > 0)
    {
        int iModelType      = ip->Type;
        int iStartModelType = ITEM_HELPER + 109;
        int iEndModelType   = ITEM_HELPER + 115;

        if (!(ITEM_HELPER + 109 <= ip->Type && ITEM_HELPER + 115 >= ip->Type))
        {
            AppendBlankTooltipRow();
        }
    }
}

void AppendPvpItemOptions(ITEM* ip, int Level)
{
    if (ip->option_380 != 0)
    {
        std::vector<std::wstring> Text380;

        if (g_pItemAddOptioninfo)
        {
            g_pItemAddOptioninfo->GetItemAddOtioninfoText(Text380, ip->Type);

            AppendBlankTooltipRow();

            for (int i = 0; i < (int)Text380.size(); ++i)
            {
                wcsncpy(TextList[TextNum], Text380[i].c_str(), 100);
                TextListColor[TextNum] = TEXT_COLOR_REDPURPLE;
                TextBold[TextNum]      = true;
                TextNum++;
            }

            AppendBlankTooltipRow();
        }
    }
    //#ifndef PBG_MOD_NEWCHAR_MONK_WING_2
    //#ifdef PBG_MOD_NEWCHAR_MONK_WING
    //	if(ip->Type==ITEM_WING+49)
    //	{
    //		mu_swprintf(TextList[TextNum],I18N::Game::AbsorbDOfDamage,15+Level);
    //		TextListColor[TextNum] = TEXT_COLOR_BLUE;
    //		TextNum++;
    //	}
    //#endif //PBG_MOD_NEWCHAR_MONK_WING
    //#endif //PBG_MOD_NEWCHAR_MONK_WING_2
}

void AppendHarmonyItemOptions(ITEM* ip, int Level)
{
    if (g_SocketItemMgr.IsSocketItem(ip) || ip->Jewel_Of_Harmony_Option == 0)
        return;
    const StrengthenItem type = g_pUIJewelHarmonyinfo->GetItemType(static_cast<int>(ip->Type));
    if (type < SI_None)
    {
        if (g_pUIJewelHarmonyinfo->IsHarmonyJewelOption(type, ip->Jewel_Of_Harmony_Option))
        {
            AppendBlankTooltipRow();

            HARMONYJEWELOPTION harmonyjewel =
                g_pUIJewelHarmonyinfo->GetHarmonyJewelOptionInfo(type, ip->Jewel_Of_Harmony_Option);

            if (type == SI_Defense && ip->Jewel_Of_Harmony_Option == 7)
            {
                mu_swprintf(TextList[TextNum], L"%ls +%d%%", harmonyjewel.Name,
                            harmonyjewel.HarmonyJewelLevel[ip->Jewel_Of_Harmony_OptionLevel]);
            }
            else
            {
                mu_swprintf(TextList[TextNum], L"%ls +%d", harmonyjewel.Name,
                            harmonyjewel.HarmonyJewelLevel[ip->Jewel_Of_Harmony_OptionLevel]);
            }

            if (Level >= ip->Jewel_Of_Harmony_OptionLevel)
                TextListColor[TextNum] = TEXT_COLOR_YELLOW;
            else
                TextListColor[TextNum] = TEXT_COLOR_GRAY;

            TextBold[TextNum] = true;
            TextNum++;

            AppendBlankTooltipRow();
        }
        else
        {
            AppendBlankTooltipRow();

            mu_swprintf(TextList[TextNum], L"%ls : %d %d %d", I18N::Game::ReinforcementOptionError, (int)type,
                        (int)ip->Jewel_Of_Harmony_Option, (int)ip->Jewel_Of_Harmony_OptionLevel);

            TextListColor[TextNum] = TEXT_COLOR_DARKRED;
            TextBold[TextNum]      = true;
            TextNum++;

            mu_swprintf(TextList[TextNum], I18N::Game::SendScreenshotsWithTheReport);

            TextListColor[TextNum] = TEXT_COLOR_DARKRED;
            TextBold[TextNum]      = true;
            TextNum++;

            AppendBlankTooltipRow();
        }
    }
}

void AppendSkillAndDefaultOptions(ITEM* ip)
{
    TextNum = g_csItemOption.RenderDefaultOptionText(ip, TextNum);

    int       iMana        = 0;
    const int specialCount = std::clamp<int>(ip->SpecialNum, 0, static_cast<int>(std::size(ip->Special)));
    for (int i = 0; i < specialCount; i++)
    {
        if (ITEM_HELPER + 109 <= ip->Type && ITEM_HELPER + 115 >= ip->Type)
        {
            break;
        }
        if (TextNum < 0 || TextNum + 2 >= static_cast<int>(std::size(TextList)))
        {
            break;
        }

        gSkillManager.GetSkillInformation(ip->Special[i], 1, NULL, &iMana, NULL);
        GetSpecialOptionText(ip->Type, TextList[TextNum], ip->Special[i], ip->SpecialValue[i], iMana);

        TextListColor[TextNum] = TEXT_COLOR_BLUE;
        TextBold[TextNum]      = false;
        TextNum++;

        if (ip->Special[i] == AT_LUCK)
        {
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::LuckCriticalDamageRate5, ip->SpecialValue[i]);
        }
        else if (ip->Special[i] == AT_SKILL_RIDER)
        {
            AppendStyledRow(TEXT_COLOR_DARKRED, false, I18N::Game::KnightSpecificSkill);
        }
        else if (ip->Special[i] == AT_SKILL_EARTHSHAKE || ip->Special[i] == AT_SKILL_EARTHSHAKE_STR ||
                 ip->Special[i] == AT_SKILL_EARTHSHAKE_MASTERY)
        {
            AppendStyledRow(TEXT_COLOR_DARKRED, false, I18N::Game::DarkLordExclusiveSkill);
        }
        else if ((ip->Special[i] == AT_IMPROVE_DAMAGE) &&
                 ((ip->Type == ITEM_RUNE_BLADE) || (ip->Type == ITEM_DARK_REIGN_BLADE) ||
                  (ip->Type == ITEM_EXPLOSION_BLADE) || (ip->Type == ITEM_SWORD_DANCER) ||
                  (ip->Type == ITEM_IMPERIAL_SWORD)))
        {
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::AdditionalWizardryDmgD, ip->SpecialValue[i]);
        }
    }
}

void AppendSetAndItemOptions(ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    AppendClassAndEquipmentPerks(ip, p, Level);
    AppendPvpItemOptions(ip, Level);
    AppendHarmonyItemOptions(ip, Level);
    AppendSkillAndDefaultOptions(ip);
}

#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
void AppendInventoryItemEffects(ITEM* ip)
{
    switch (ip->Type)
    {
#ifdef LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM
        case ITEM_HELPER + 128:
        case ITEM_HELPER + 129:
            mu_swprintf(TextList[TextNum], I18N::Game::FigurineItem);
            break;
        case ITEM_HELPER + 134:
            mu_swprintf(TextList[TextNum], I18N::Game::RelicItem);
            break;
#endif  //LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM
#ifdef LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM_PART_2
        case ITEM_HELPER + 130:
        case ITEM_HELPER + 131:
        case ITEM_HELPER + 132:
        case ITEM_HELPER + 133:
            mu_swprintf(TextList[TextNum], I18N::Game::CharmItem);
            break;
#endif  //LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM_PART_2

        default:
            break;
    }

    TextListColor[TextNum] = TEXT_COLOR_BLUE;
    TextBold[TextNum]      = false;
    TextNum++;

}

void AppendInventoryUseEffect(ITEM* ip)
{
    TextNum--;
    SkipNum--;

    if (ip->Durability == 254)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::InUse);
        AppendBlankTooltipRow();
    }

    AppendInventoryItemEffects(ip);

    AppendBlankTooltipRow();
    AppendBlankTooltipRow();

    switch (ip->Type)
    {
#ifdef LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM
        case ITEM_HELPER + 128:
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreaseCriticalDamageD, 10);
            break;
        case ITEM_HELPER + 129:
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreaseExcellentDamageD, 10);
            break;
        case ITEM_HELPER + 134:
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::ItemDropRateIncreaseD, 20);
            break;
#endif  //LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM
#ifdef LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM_PART_2
        case ITEM_HELPER + 130:
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::MaximumHPIncreaseD, 50);
            break;
        case ITEM_HELPER + 131:
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::MaximumMPIncreaseD, 50);
            break;
        case ITEM_HELPER + 132:
#ifdef LJH_MOD_CHANGED_GOLDEN_OAK_CHARM_STAT
            mu_swprintf(TextList[TextNum], I18N::Game::MaximumHPIncreaseD, 100);
#else   //LJH_MOD_CHANGED_GOLDEN_OAK_CHARM_STAT
            mu_swprintf(TextList[TextNum], I18N::Game::MaximumHPIncreaseD, 150);
#endif  //LJH_MOD_CHANGED_GOLDEN_OAK_CHARM_STAT
            TextListColor[TextNum] = TEXT_COLOR_BLUE;
            TextBold[TextNum]      = false;
            TextNum++;
#ifdef LJH_MOD_CHANGED_GOLDEN_OAK_CHARM_STAT
            mu_swprintf(TextList[TextNum], I18N::Game::MaximumSPIncreaseD, 500);
#else   //LJH_MOD_CHANGED_GOLDEN_OAK_CHARM_STAT
            mu_swprintf(TextList[TextNum], I18N::Game::MaximumSPIncreaseD, 50);
#endif  //LJH_MOD_CHANGED_GOLDEN_OAK_CHARM_STAT
            TextListColor[TextNum] = TEXT_COLOR_BLUE;
            TextBold[TextNum]      = false;
            TextNum++;
            break;
        case ITEM_HELPER + 133:  // 골든메이플참
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::MaximumMPIncreaseD, 150);
            AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::MaximumAGIncreaseD, 50);
            break;
#endif  //LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM_PART_2
        default:
            break;
    }

    AppendBlankTooltipRow();
    AppendBlankTooltipRow();

    AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::RightClickOnYourInventoryToUse);
}
#endif

bool TryAppendFenrirAssemblyHints(ITEM* ip, int Level)
{
    if (ip->Type == ITEM_SPLINTER_OF_ARMOR || ip->Type == ITEM_BLESS_OF_GUARDIAN)
    {
        AppendColoredRow(TEXT_COLOR_YELLOW, I18N::Game::FragmentOfHornCanBeMade);
        return true;
    }
    if (ip->Type == ITEM_CLAW_OF_BEAST || ip->Type == ITEM_FRAGMENT_OF_HORN)
    {
        AppendColoredRow(TEXT_COLOR_YELLOW, I18N::Game::BrokenHornCanBeMadeUsingTheClawOfBeastAndFragmentOfHorn);
        return true;
    }
    if (ip->Type == ITEM_BROKEN_HORN)
    {
        AppendColoredRow(TEXT_COLOR_YELLOW, I18N::Game::FenrirSHornCanBeMadeThroughItemCombination);
        return true;
    }
    if (ip->Type == ITEM_HORN_OF_FENRIR)
    {
        GetSpecialOptionText(0, TextList[TextNum], AT_SKILL_PLASMA_STORM_FENRIR, 0, 0);
        TextListColor[TextNum] = TEXT_COLOR_BLUE;
        TextBold[TextNum]      = false;
        TextNum++;
        SkipNum++;
        if (ip->ExcellentFlags == 0x01)
        {
            AppendColoredRow(TEXT_COLOR_BLUE, I18N::Game::IncreaseFinalDamageD, 10);

            AppendColoredRow(TEXT_COLOR_BLUE, I18N::Game::IncreaseSpeed);
        }
        else if (ip->ExcellentFlags == 0x02)
        {
            AppendColoredRow(TEXT_COLOR_BLUE, I18N::Game::AbsorbFinalDamageD, 10);

            AppendColoredRow(TEXT_COLOR_BLUE, I18N::Game::IncreaseSpeed);
        }
        else if (ip->ExcellentFlags == 0x04)
        {
            WORD wLevel = CharacterAttribute->Level;

            AppendColoredRow(TEXT_COLOR_BLUE, I18N::Game::AddedDOfLife, (wLevel / 2));
            AppendColoredRow(TEXT_COLOR_BLUE, I18N::Game::AddedDOfMana, (wLevel / 2));
            AppendColoredRow(TEXT_COLOR_BLUE, I18N::Game::AddedDAttack, (wLevel / 12));
            AppendColoredRow(TEXT_COLOR_BLUE, I18N::Game::AddedDWizardry, (wLevel / 25));
            mu_swprintf(TextList[TextNum], L"\n");
            TextNum++;
            AppendColoredRow(TEXT_COLOR_GREEN, I18N::Game::GoldenFenrir, (Hero->Level / 2));
            AppendColoredRow(TEXT_COLOR_GREEN, I18N::Game::ExclusiveEditionOnlyGivenToMUHeroes, (Hero->Level / 2));
        }

        AppendBlankTooltipRow();

        AppendColoredRow(TEXT_COLOR_YELLOW, I18N::Game::CanSummonTheFenrirWhenEquipped);

        if (ip->ExcellentFlags == 0x00)
        {
            AppendColoredRow(TEXT_COLOR_YELLOW, I18N::Game::SkillsWillImproveThroughUpgrading);
        }
        return true;
    }
    return false;
}

bool TryAppendEarlyTransformationHints(ITEM* ip, int Level)
{
    if (ip->Type == ITEM_TRANSFORMATION_RING)
    {
        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::UnableToEquipWithADifferentTransformationRing);
        return true;
    }
    if (ip->Type == ITEM_ELITE_TRANSFER_SKELETON_RING)
    {
        wchar_t strText[100];
        mu_swprintf(strText, I18N::Game::IncreaseDefensiveSkillD, 10);
        AppendColoredRow(TEXT_COLOR_BLUE, L"%ls%%", strText);

        WORD wlevel = CharacterAttribute->Level;
        AppendColoredRow(TEXT_COLOR_BLUE, I18N::Game::VitalityD2225, wlevel);

        AppendBlankTooltipRow();

        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::UnableToEquipWithADifferentTransformationRing);
        return true;
    }
    if (ip->Type == ITEM_FIRECRACKER)
    {
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        mu_swprintf(TextList[TextNum], I18N::Game::FireworksWillAppearOnceThrownInTheField);
        TextNum++;
        return true;
    }
    if (ip->Type == ITEM_GM_GIFT)
    {
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        mu_swprintf(TextList[TextNum], I18N::Game::GMHasGiftedThisSpecialBox);
        TextNum++;
        TextListColor[TextNum] = TEXT_COLOR_WHITE;
        mu_swprintf(TextList[TextNum], I18N::Game::DropItToReceiveTheGift);
        TextNum++;
        return true;
    }
    if (ip->Type == ITEM_JACK_OLANTERN_TRANSFORMATION_RING)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, L"%ls", I18N::Game::EnjoyHalloweenFestival);

        AppendBlankTooltipRow();

        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::UnableToEquipWithADifferentTransformationRing);
        return true;
    }
    if (ip->Type == ITEM_CHRISTMAS_TRANSFORMATION_RING)
    {
        AppendColoredRow(TEXT_COLOR_BLUE, I18N::Game::AdditionalDmgD, 20);
        AppendColoredRow(TEXT_COLOR_BLUE, I18N::Game::AdditionalWizardryDmgD, 20);
        AppendBlankTooltipRow();
        AppendColoredRow(TEXT_COLOR_RED, L"%ls", I18N::Game::MerryChristmas);
        AppendBlankTooltipRow();
        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::UnableToEquipWithADifferentTransformationRing);
        return true;
    }
    return false;
}

bool TryAppendSeasonalTransformationHints(ITEM* ip)
{
    if (ip->Type == ITEM_PANDA_TRANSFORMATION_RING)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::TransformIntoPanda);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::ZenIncrease50);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::DamageWizardryCurse30);
        AppendBlankTooltipRow();
        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::UnableToEquipWithADifferentTransformationRing);
        return true;
    }
    if (ip->Type == ITEM_SKELETON_TRANSFORMATION_RING)
    {
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::EquipToTransformIntoASkeletonWarrior);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::DamageWizardryCurse40);
        AppendBlankTooltipRow();
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::EquippingAlongWithAPetSkeleton);
        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreasesEXPBy30);
        AppendBlankTooltipRow();
        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::UnableToEquipWithADifferentTransformationRing);
        return true;
    }
    if (ip->Type == ITEM_CHRISTMAS_STAR)
    {
        AppendColoredRow(TEXT_COLOR_BLUE, L"%ls", I18N::Game::FireworksWillAppearOnceThrownInTheField);
        return true;
    }
    if (ip->Type == ITEM_GAME_MASTER_TRANSFORMATION_RING)
    {
        for (int i = 0; i < 7; ++i)
        {
            AppendColoredRow(TEXT_COLOR_BLUE, I18N::Game::Lookup(976 + i), 255);
        }

        AppendBlankTooltipRow();
        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::UnableToEquipWithADifferentTransformationRing);
        return true;
    }
    if (ip->Type == ITEM_HELPER + 66)
    {
        TextNum--;
        AppendColoredRow(TEXT_COLOR_RED, I18N::Game::UsableDtimes, ip->Durability);
        AppendColoredRow(TEXT_COLOR_BLUE, L"%ls", I18N::Game::RelocateToTheSantaSVillageByTheRightMouseClick);
        return true;
    }
    if (ip->Type == ITEM_POTION + 100)
    {
        AppendColoredRow(TEXT_COLOR_BLUE, I18N::Game::RegisterWithTheNPCToReceiveVariousGifts, ip->Durability);
        return true;
    }
    if (ip->Type == ITEM_PET_SKELETON)
    {
        TextNum--;
        SkipNum--;

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::EquippingAlongWithASkeletonTransformationRing);

        AppendStyledRow(TEXT_COLOR_BLUE, false, I18N::Game::IncreasesEXPBy30);
        return true;
    }
    return false;
}

bool TryAppendInventoryUsableItemHint(ITEM* ip)
{
#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
    if (g_pMyInventory != nullptr && g_pMyInventory->IsInvenItem(ip->Type))
    {
        AppendInventoryUseEffect(ip);
        return true;
    }
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
    return false;
}

void AppendSnowmanTransformationHint(ITEM* ip)
{
    if (ip->Type == ITEM_SNOWMAN_TRANSFORMATION_RING)
    {
        AppendStyledRow(TEXT_COLOR_RED, false, I18N::Game::UnableToEquipWithADifferentTransformationRing);
    }
}

void AppendItemUsageHints(ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    AppendBlankTooltipRow();

    if (TryAppendFenrirAssemblyHints(ip, Level))
        return;
    if (TryAppendEarlyTransformationHints(ip, Level))
        return;
    if (TryAppendSeasonalTransformationHints(ip))
        return;
    if (TryAppendInventoryUsableItemHint(ip))
        return;
    AppendSnowmanTransformationHint(ip);
}

void AppendExpirationRows(ITEM* ip, const tm* ExpireTime)
{
    if (ip->bPeriodItem == true)
    {
        if (ip->bExpiredPeriod == true)
        {
            mu_swprintf(TextList[TextNum], I18N::Game::ExpiredItem);
            TextListColor[TextNum] = TEXT_COLOR_RED;
        }
        else if (ExpireTime != nullptr)
        {
            AppendColoredRow(TEXT_COLOR_ORANGE, I18N::Game::ExpirationDay);
            SkipNum++;

            mu_swprintf(TextList[TextNum], L"%d-%02d-%02d  %02d:%02d", ExpireTime->tm_year + 1900,
                        ExpireTime->tm_mon + 1, ExpireTime->tm_mday, ExpireTime->tm_hour, ExpireTime->tm_min);
            TextListColor[TextNum] = TEXT_COLOR_BLUE;
        }

        TextNum++;
    }
}

void LayoutAndRenderItemTooltip(int sx, int sy, ITEM* ip, ITEM_ATTRIBUTE* p, bool bItemTextListBoxUse)
{
    if (!bItemTextListBoxUse)
    {
        bool bThisisEquippedItem = false;

        SEASON3B::CNewUIInventoryCtrl* pNewInventoryCtrl =
            (g_pMyInventory != nullptr) ? g_pMyInventory->GetInventoryCtrl() : nullptr;
        ITEM* pFindItem = (pNewInventoryCtrl != nullptr) ? pNewInventoryCtrl->FindItemByKey(ip->Key) : nullptr;
        bThisisEquippedItem = (pNewInventoryCtrl != nullptr && pFindItem == NULL);

        TextNum = g_csItemOption.RenderSetOptionListInItem(ip, TextNum, bThisisEquippedItem);

        TextNum = g_SocketItemMgr.AttachToolTipForSocketItem(ip, TextNum);

        SIZE  TextSize  = {0, 0};
        float fRateY    = g_fScreenRate_y;
        int   Height    = 0;
        int   EmptyLine = 0;
        int   TextLine  = 0;

        for (int i = 0; i < TextNum; ++i)
        {
            if (TextList[i][0] == '\0')
                break;
            else if (TextList[i][0] == '\n')
                ++EmptyLine;
            else
                ++TextLine;
        }
        fRateY = fRateY / 1.1f;
        g_pRenderText->SetFont(g_hFont);

        MuGameTextExtent(g_pRenderText->GetFontDC(), TextList[0], 1, &TextSize);

        Height = (TextLine * TextSize.cy + EmptyLine * TextSize.cy / 2.0f) / fRateY;

        int iScreenHeight = 420;

        int nInvenHeight = p->Height * INVENTORY_SCALE;

        sy += INVENTORY_SCALE;
        if (sy + Height > iScreenHeight)
        {
            sy += iScreenHeight - (sy + Height);
        }
        else if (sy + Height > iScreenHeight)
        {
        }
    }

    bool isrendertooltip = true;

    if (isrendertooltip)
    {
        if (bItemTextListBoxUse)
            RenderTipTextList(sx, sy, TextNum, 0, RT3_SORT_CENTER, STRP_BOTTOMCENTER);
        else
            RenderTipTextList(sx, sy, TextNum, 0);
    }
}

} // namespace

void RenderItemInfo(int sx, int sy, ITEM* ip, bool Sell, int Inventype, bool bItemTextListBoxUse)
{
    if (ip->Type == -1)
        return;

    tm* ExpireTime = nullptr;
    if (ip->bPeriodItem == true && ip->bExpiredPeriod == false)
    {
        _tzset();
        if (ip->lExpireTime == 0)
            return;

        // lExpireTime is a long (32 bit on Windows), while time_t is 64 bit there. Passing the
        // address of the long as a time_t* made localtime read past the field. Convert the value
        // into a real time_t object instead.
        const time_t expireTime = static_cast<time_t>(ip->lExpireTime);
        ExpireTime = localtime(&expireTime);
    }

    ITEM_ATTRIBUTE* p = &ItemAttribute[ip->Type];
    ResetItemTooltipRows();
    if (ShowPetItemTooltip(sx, sy, ip, Sell, Inventype))
        return;

    AppendBlankTooltipRow();

    int Level = ip->Level;
    int nGemType;
    int Color = GetBaseTitleColor(ip, Level, nGemType);

    AppendItemShopPrices(ip, Sell, Inventype, Color);
    AppendItemTitle(ip, p, Level, Color, nGemType);
    AppendArchangelWeaponStats(ip, p, Level);
    AppendCatalogItemDescription(ip, p, Level, Color);
    AppendCombatStats(ip, p, Level);
    AppendEventAndCompanionHints(ip, p, Level, Color);
    AppendEquipmentEffects(ip, p, Level, Color);
    AppendItemDurability(ip, p, Level);
    AppendEquipmentRequirements(ip, p, Level);
    AppendSetAndItemOptions(ip, p, Level);
    AppendItemUsageHints(ip, p, Level);
    AppendExpirationRows(ip, ExpireTime);
    LayoutAndRenderItemTooltip(sx, sy, ip, p, bItemTextListBoxUse);
}
