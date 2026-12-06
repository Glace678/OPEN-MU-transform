// 职责：背包、掉落、交易与个人商店。
// 契约：只在主线程消费已校验的消息，保持既有处理顺序。
#include "stdafx.h"
#include "Network/Server/PacketFeedback.h"
#include "Network/Server/CastleSiegePackets.h"
#include "Network/Server/GuildPackets.h"
#include "Network/Server/PacketText.h"
#include "UI/Chat/Chat.h"
#include <algorithm>
#include <cstdlib>
#include <memory>
#include "UI/Legacy/UIManager.h"
#include "Guild/GuildCache.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "UI/Chat/Whisper.h"
#include "Core/Input/ImeInput.h"
#include "Core/Input/GamepadService.h"
#include "Core/Haptics/ClientCombatFeedback.h"
#include "Core/Haptics/CombatFeedback.h"
#include "Network/Server/WSclient.h"
#include "UI/NewUI/HUD/Notices.h"
#include "UI/NewUI/HUD/ServerNoticeLocalization.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Pathing/ZzzPath.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Scenes/SceneCore.h"
#include "Network/Reconnect/ReconnectManager.h"
#include "Network/Login/LocalAutoLogin.h"
#include "Network/Login/LocalLoginCredentials.h"
#include "Network/Server/PacketBoundsGuards.h"
#include "I18N/All.h"

#include "Audio/DSPlaySound.h"

#include "GameLogic/Events/MatchEvent.h"
#include "Engine/AI/GOBoid.h"
#include "GameLogic/Quests/CSQuest.h"
#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "GameLogic/NPCs/npcBreeder.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "GameLogic/Pets/w_PetProcess.h"
#include "Network/Server/CSMapServer.h"
#include "Network/Server/ServerResultHapticPolicy.h"
#include "Network/Server/CombatHapticPolicy.h"
#include "Network/Server/GameplayCueTypes.h"
#include "Core/Platform/PlatformDetect.h"
#include "Network/Server/SoloCashShopPackets.h"
#include "Network/Server/MerchantPricePackets.h"
#include "Network/Server/TravelQuoteCache.h"
#include "Network/Server/SoloBudgetSheet.h"
#include "Network/Server/ChronicleReader.h"
#include "Network/Server/SoloItemSheet.h"
#include "Network/Server/ItemWireLayout.h"
#include "Network/Server/PacketDispatchPolicy.h"
#include "Data/GameConfig/GameConfig.h"
#include "GameLogic/NPCs/npcGateSwitch.h"
#include "GameLogic/Items/CComGem.h"
#include "GameLogic/Items/InventoryUtils.h"
#include "UI/Legacy/UIMapName.h"  // rozy
#include "GameLogic/Commands/ChatCommandCatalog.h"
#include "UI/Legacy/UIMng.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Character/CSParts.h"
#include "Engine/Physics/PhysicsManager.h"
#include "GameLogic/Events/Event.h"
#include "GameLogic/Items/MixMgr.h"
#include "World/MapInfra/MapManager.h"
#include "UI/Legacy/UIGuardsMan.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Dialogs/NewUICommonMessageBox.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "UI/NewUI/Inventory/NewUIInventoryCtrl.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "GameLogic/Skills/SummonSystem.h"
#include "GameLogic/Skills/SkillManager.h"

#include "Character/CharacterManager.h"

#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
#include "GameShop/InGameShopSystem.h"
#include "GameShop/MsgBoxIGSCommon.h"
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM

#include "World/MapInfra/w_MapHeaders.h"

#include "World/MapInfra/PortalMgr.h"
#include "GameLogic/Combat/DuelMgr.h"

#include "GameLogic/Social/GambleSystem.h"
#include "GameLogic/Quests/QuestMng.h"
#include "Scenes/SceneCommon.h"
#ifdef PBG_ADD_SECRETBUFF
#include "FatigueTimeSystem.h"
#endif  //PBG_ADD_SECRETBUFF
#include <codecvt>
#include <cwchar>
#include <limits>

#include "ServerListManager.h"
#include "GameLogic/Social/MonkSystem.h"

#include "Dotnet/Connection.h"

#include "MUHelper/MuHelper.h"
#include "PacketDomainHandlers.h"

void ReceiveDeleteInventory(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
    if (Data->SubCode != 0xff)
    {
        int itemindex = Data->SubCode;
        if (itemindex >= 0 && itemindex < MAX_EQUIPMENT_INDEX)
        {
            g_pMyInventory->UnequipItem(itemindex);
        }
        else if (IsMainInventorySlot(itemindex))
        {
            g_pMyInventory->DeleteItem(itemindex);
        }
        else if (IsInventoryExtensionSlot(itemindex))
        {
            g_pMyInventoryExt->DeleteItem(itemindex);
        }
        else if (IsMyShopSlot(itemindex))
        {
            g_pMyShopInventory->DeleteItem(itemindex);
        }
    }

    if (Data->Value)
    {
        EnableUse = 0;
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x28 [ReceiveDeleteInventory(%d %d)]", Data->SubCode, Data->Value);
}

int CalcItemLength(std::span<const BYTE> ReceiveBuffer)
{
    return static_cast<int>(Network::ItemWire::ExtendedLength(ReceiveBuffer).value_or(0));
}

BOOL ReceiveInventoryExtended(std::span<const BYTE> ReceiveBuffer)
{
    for (auto& i : CharacterMachine->Equipment)
    {
        i.Type           = -1;
        i.Number         = 0;
        i.ExcellentFlags = 0;
    }

    g_pMyInventory->UnequipAllItems();
    g_pMyInventory->DeleteAllItems();
    g_pMyInventoryExt->DeleteAllItems();
    g_pMyShopInventory->DeleteAllItems();

    auto Data = safe_cast<PHEADER_DEFAULT_SUBCODE_WORD>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return false;
    }

    int Offset = sizeof(PHEADER_DEFAULT_SUBCODE_WORD);
    DeleteMount(&Hero->Object);
    giPetManager::DeletePet(Hero);

    ThePetProcess().DeletePet(Hero);

    for (int i = 0; i < Data->Value; i++)
    {
        if (static_cast<size_t>(Offset) >= ReceiveBuffer.size())
            break;
        auto itemStartData = safe_cast<PRECEIVE_INVENTORY_EXTENDED>(ReceiveBuffer.subspan(Offset));
        if (itemStartData == nullptr)
        {
            assert(false);
            return false;
        }

        SEASON3B::CNewUIInventoryCtrl::DeletePickedItem();
        int itemindex = itemStartData->Index;
        Offset++;

        auto itemData = ReceiveBuffer.subspan(Offset);
        int  length   = CalcItemLength(itemData);
        if (length <= 0 || static_cast<size_t>(length) > itemData.size())
        {
            return false;
        }
        itemData = itemData.subspan(0, length);

        if (itemindex >= 0 && itemindex < MAX_EQUIPMENT_INDEX)
        {
            g_pMyInventory->EquipItem(itemindex, itemData);
        }
        else if (IsMainInventorySlot(itemindex))
        {
            g_pMyInventory->InsertItem(itemindex, itemData);
        }
        else if (IsInventoryExtensionSlot(itemindex))
        {
            g_pMyInventoryExt->InsertItem(itemindex, itemData);
        }
        else if (IsMyShopSlot(itemindex))
        {
            g_pMyShopInventory->InsertItem(itemindex, itemData);
        }

        Offset += length;
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x10 [ReceiveInventory]");

    return (TRUE);
}

static void PrepareTradeInventorySnapshot(BYTE subcode)
{
    if (subcode == 3)
    {
        g_pMixInventory->SetMixState(SEASON3B::CNewUIMixInventory::MIX_FINISHED);
        PlayBuffer(SOUND_MIX01);
        PlayBuffer(SOUND_BREAK01);
        g_pMixInventory->DeleteAllItems();
    }
    else if (subcode == 5)
    {
        g_pSystemLogBox->AddText(I18N::Game::ResurrectionFailed, SEASON3B::TYPE_ERROR_MESSAGE);
        PlayBuffer(SOUND_MIX01);
        PlayBuffer(SOUND_BREAK01);
        g_pMixInventory->SetMixState(SEASON3B::CNewUIMixInventory::MIX_FINISHED);
        g_pMixInventory->DeleteAllItems();
    }
    else
    {
        for (auto& i : ShopInventory)
        {
            i.Type   = -1;
            i.Number = 0;
        }

        if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPCSHOP))
        {
            g_pNPCShop->DeleteAllItems();
        }
    }
}

static void InsertTradeInventoryItem(BYTE subcode, int itemIndex, std::span<const BYTE> itemData)
{
    if (subcode == 3 || subcode == 5)
    {
        g_pMixInventory->InsertItem(itemIndex, itemData);
        return;
    }
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPCSHOP))
    {
        g_pNPCShop->InsertItem(itemIndex, itemData);
        return;
    }
    if (!g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_STORAGE))
        return;
    if (itemIndex < MAX_SHOP_INVENTORY)
        g_pStorageInventory->InsertItem(itemIndex, itemData);
    else
        g_pStorageInventoryExt->InsertItem(itemIndex, itemData);
}

void ReceiveTradeInventoryExtended(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PHEADER_DEFAULT_SUBCODE_WORD>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    int Offset = sizeof(PHEADER_DEFAULT_SUBCODE_WORD);
    Network::MerchantPrices::Cache().BeginStock();

    PrepareTradeInventorySnapshot(Data->SubCode);

    int loadedCount = 0;
    for (int i = 0; i < Data->Value; i++)
    {
        if (static_cast<size_t>(Offset) >= ReceiveBuffer.size())
            break;
        auto itemStartData = safe_cast<PRECEIVE_INVENTORY_EXTENDED>(ReceiveBuffer.subspan(Offset));
        if (itemStartData == nullptr)
        {
            assert(false);
            break;
        }

        int itemindex = itemStartData->Index;
        Offset++;

        auto itemData = ReceiveBuffer.subspan(Offset);
        int  length   = CalcItemLength(itemData);
        if (length <= 0 || static_cast<size_t>(length) > itemData.size())
            break;
        itemData = itemData.subspan(0, length);

        InsertTradeInventoryItem(Data->SubCode, itemindex, itemData);

        Offset += length;
        ++loadedCount;
    }

    Network::MerchantPrices::Cache().CompleteStock(loadedCount);
    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x31 [ReceiveTradeInventoryExtended]");
}

void ReceiveCreateMoney(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PCREATE_MONEY>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    if (Data->Id < 0 || Data->Id >= MAX_ITEMS)
    {
        // we don't have a free place for it ...
        return;
    }

    vec3_t Position;
    Position[0] = (float)(Data->PositionX + 0.5f) * TERRAIN_SCALE;
    Position[1] = (float)(Data->PositionY + 0.5f) * TERRAIN_SCALE;

    CreateMoneyDrop(&Items[Data->Id], Data->Amount, Position, Data->IsFreshDrop);
    MUHelper::g_MuHelper.AddItem(Data->Id, {Data->PositionX, Data->PositionY});

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x20 [ReceiveCreateMoney]");
}

void ReceiveCreateItemViewportExtended(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PWHEADER_DEFAULT_WORD>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    int Offset = sizeof(PWHEADER_DEFAULT_WORD);
    for (int i = 0; i < Data->Value; i++)
    {
        if (static_cast<size_t>(Offset) >= ReceiveBuffer.size())
        {
            break;
        }
        auto itemStartData = safe_cast<PCREATE_ITEM_EXTENDED>(ReceiveBuffer.subspan(Offset));
        if (itemStartData == nullptr)
        {
            assert(false);
            return;
        }

        auto id          = MAKEWORD(itemStartData->IdH, itemStartData->IdL) & 0x7FFF;
        auto isFreshDrop = (itemStartData->IdL & 0x80) > 0;

        Offset += 4;
        auto itemData = ReceiveBuffer.subspan(Offset);
        int  length   = CalcItemLength(itemData);
        if (length <= 0 || static_cast<size_t>(length) > itemData.size())
        {
            return;
        }
        itemData = itemData.subspan(0, length);
        Offset += length;

        if (id < 0 || id >= MAX_ITEMS)
        {
            // we don't have a free place for it ...
            continue;
        }

        auto   params = ParseItemData(itemData);
        vec3_t Position;
        Position[0] = (float)(itemStartData->PositionX + 0.5f) * TERRAIN_SCALE;
        Position[1] = (float)(itemStartData->PositionY + 0.5f) * TERRAIN_SCALE;

        CreateItemDrop(&Items[id], params, Position, isFreshDrop);
        MUHelper::g_MuHelper.AddItem(id, {itemStartData->PositionX, itemStartData->PositionY});
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x20 [ReceiveCreateItemViewport]");
}

void ReceiveDeleteItemViewport(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PWHEADER_DEFAULT_WORD>(ReceiveBuffer);
    if (Data == nullptr)
    {
        return;
    }
    int Offset = sizeof(PWHEADER_DEFAULT_WORD);
    for (int i = 0; i < Data->Value; i++)
    {
        if (static_cast<size_t>(Offset) + sizeof(PDELETE_CHARACTER) > ReceiveBuffer.size())
        {
            break;
        }
        auto Data2 = reinterpret_cast<const PDELETE_CHARACTER*>(ReceiveBuffer.data() + Offset);
        Offset += sizeof(PDELETE_CHARACTER);
        int Key = ((int)(Data2->KeyH) << 8) + Data2->KeyL;
        if (Key < 0 || Key >= MAX_ITEMS)
        {
            continue;
        }
        Items[Key].Object.Live = false;

        MUHelper::g_MuHelper.DeleteItem(Key);
    }
}

static const BYTE NOT_GET_ITEM   = 0xff;
static const BYTE GET_ITEM_ZEN   = 0xfe;
static const BYTE GET_ITEM_MULTI = 0xfd;  // received when item was added in a stack

namespace
{
void RequestInventorySync()
{
    if (SocketClient != nullptr && SocketClient->ToGameServer() != nullptr)
    {
        SocketClient->ToGameServer()->SendInventoryRequest();
    }
}
}

extern int ItemKey;
static bool ApplyPickedUpGold(std::span<const BYTE> ReceiveBuffer)
{
    auto Data2 = safe_cast<PRECEIVE_INVENTORY_MONEY>(ReceiveBuffer);
    if (Data2 == nullptr)
    {
        assert(false);
        return false;
    }

    wchar_t       szMessage[128];
    const int64_t backupGold = CharacterMachine->Gold;
    CharacterMachine->Gold   = (static_cast<DWORD>(Data2->Money[0]) << 24) |
                             (static_cast<DWORD>(Data2->Money[1]) << 16) |
                             (static_cast<DWORD>(Data2->Money[2]) << 8) | static_cast<DWORD>(Data2->Money[3]);

    const int64_t getGold = static_cast<int64_t>(CharacterMachine->Gold) - backupGold;

    if (getGold > 0)
    {
        PublishHaptic(Cue::CoinPickedUp);
        mu_swprintf_trunc(szMessage, L"%lld %ls %ls", static_cast<long long>(getGold), I18N::Game::Zen,
                          I18N::Game::Obtained);
        g_pSystemLogBox->AddText(szMessage, SEASON3B::TYPE_SYSTEM_MESSAGE);
    }
    return true;
}

static void ApplyPickedUpItemSlot(BYTE slot, std::span<const BYTE> payload, ITEM*& item, bool& shouldResync)
{
    if (IsMainInventorySlot(slot))
    {
        if (g_pMyInventory->InsertItem(slot, payload))
            item = g_pMyInventory->FindItem(slot);
        else
            shouldResync = true;
        return;
    }
    if (IsInventoryExtensionSlot(slot))
    {
        if (g_pMyInventoryExt->InsertItem(slot, payload))
            item = g_pMyInventoryExt->FindItem(slot);
        else
            shouldResync = true;
    }
}

static void PlayPickupFeedback(int Type)
{
    const bool jewel = Type == ITEM_JEWEL_OF_BLESS || Type == ITEM_JEWEL_OF_SOUL ||
                       Type == ITEM_JEWEL_OF_LIFE ||
        Type == ITEM_JEWEL_OF_CHAOS || Type == ITEM_JEWEL_OF_CREATION || Type == INDEX_COMPILED_CELE ||
        Type == INDEX_COMPILED_SOUL || Type == ITEM_JEWEL_OF_GUARDIAN;
    PublishHaptic(jewel || Type == ITEM_GEMSTONE ? Cue::RareLoot : Cue::ItemPickedUp);
    if (jewel)
        PlayBuffer(SOUND_JEWEL01, &Hero->Object);
    else if (Type == ITEM_GEMSTONE)
        PlayBuffer(SOUND_JEWEL02, &Hero->Object);
    else
        PlayBuffer(SOUND_GET_ITEM01, &Hero->Object);
}

static bool ApplyPickedUpItem(std::span<const BYTE> ReceiveBuffer, BYTE itemIndex)
{
    ITEM* pickedItem            = (ItemKey >= 0 && ItemKey < MAX_ITEMS) ? &Items[ItemKey].Item : nullptr;
    int   parsedType            = pickedItem ? pickedItem->Type : -1;
    int   parsedLevel           = pickedItem ? pickedItem->Level : 0;
    bool  shouldResyncInventory = false;
    if (itemIndex != GET_ITEM_MULTI)
    {
        if (safe_cast<PRECEIVE_GET_ITEM_EXTENDED>(ReceiveBuffer) == nullptr)
        {
            assert(false);
            SendGetItem = -1;
            return false;
        }

        auto offset   = sizeof(PBMSG_HEADER) + 1;
        auto itemData = ReceiveBuffer.subspan(offset);
        int  length   = CalcItemLength(itemData);
        if (length <= 0 || static_cast<size_t>(length) > itemData.size())
        {
            SendGetItem = -1;
            return false;
        }
        itemData = itemData.subspan(0, length);

        const auto parsedParams = ParseItemData(itemData);
        parsedType              = parsedParams.Group * MAX_ITEM_INDEX + parsedParams.Number;
        parsedLevel             = parsedParams.Level;

        ApplyPickedUpItemSlot(itemIndex, itemData, pickedItem, shouldResyncInventory);
    }

    if (shouldResyncInventory)
    {
        RequestInventorySync();
    }

    if (pickedItem != nullptr)
    {
        parsedType  = pickedItem->Type;
        parsedLevel = pickedItem->Level;
    }

    if (parsedType >= 0 && parsedType < MAX_ITEM)
    {
        wchar_t szItem[64] = {
            0,
        };
        GetItemName(parsedType, parsedLevel, szItem);

        wchar_t szMessage[128];
        mu_swprintf_trunc(szMessage, L"%ls %ls", szItem, I18N::Game::Obtained);
        g_pSystemLogBox->AddText(szMessage, SEASON3B::TYPE_SYSTEM_MESSAGE);
    }

    PlayPickupFeedback(parsedType);
    return true;
}

void       ReceiveGetItem(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PHEADER_DEFAULT>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    const auto result = Data->Value;
    if (result == NOT_GET_ITEM)
        PublishHaptic(Core::Haptics::HapticEvent::OperationFailed);
    else if (result == GET_ITEM_ZEN)
    {
        if (!ApplyPickedUpGold(ReceiveBuffer))
            return;
    }
    else if (!ApplyPickedUpItem(ReceiveBuffer, result))
    {
        return;
    }

    SendGetItem = -1;

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x22 [ReceiveGetItem(%d)]", Data->Value);
}

void ReceiveDropItem(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT_KEY)ReceiveBuffer;
    if (Data->KeyH)
    {
        PublishHaptic(Core::Haptics::HapticEvent::ItemDropped);
        if (Data->KeyL < 12)
        {
            g_pMyInventory->UnequipItem(Data->KeyL);
        }
        else
        {
            g_pMyInventory->DeleteItem(Data->KeyL);
        }

        SEASON3B::CNewUIInventoryCtrl::DeletePickedItem();
    }
    else
    {
        PublishHaptic(Core::Haptics::HapticEvent::OperationFailed);
        SEASON3B::CNewUIInventoryCtrl::BackupPickedItem();
    }

    SendDropItem = -1;
}

BOOL g_bPacketAfter_EquipmentItem = FALSE;
BYTE g_byPacketAfter_EquipmentItem[256];

void ReceiveTradeExit(const BYTE* ReceiveBuffer);

static void UpdatePickedItemShopPrice(int destinationSlot)
{
    SEASON3B::CNewUIPickedItem* pPickedItem  = SEASON3B::CNewUIInventoryCtrl::GetPickedItem();
    int                         iSourceIndex = g_pMyShopInventory->GetSourceIndex();
    if (pPickedItem)
    {
        iSourceIndex = pPickedItem->GetSourceLinealPos();
    }

    if (iSourceIndex >= MAX_MY_INVENTORY_EX_INDEX)
    {
        int price = 0;
        if (GetPersonalItemPrice(iSourceIndex, price, g_IsPurchaseShop))
        {
            RemovePersonalItemPrice(iSourceIndex, g_IsPurchaseShop);
            if (destinationSlot >= MAX_MY_INVENTORY_EX_INDEX)
            {
                AddPersonalItemPrice(destinationSlot, price, g_IsPurchaseShop);
            }
        }
    }
}

static void ApplyMovedInventoryItem(int itemindex, std::span<const BYTE> itemData)
{
    SEASON3B::CNewUIInventoryCtrl::DeletePickedItem();

    bool shouldResyncInventory = false;

    if (itemindex >= 0 && itemindex < MAX_EQUIPMENT_INDEX)
    {
        g_pMyInventory->EquipItem(itemindex, itemData);
    }
    else if (IsMainInventorySlot(itemindex))
    {
        g_pStorageInventory->ProcessStorageItemAutoMoveSuccess();
        g_pStorageInventoryExt->ProcessStorageItemAutoMoveSuccess();
        shouldResyncInventory = !g_pMyInventory->InsertItem(itemindex, itemData);
    }
    else if (IsInventoryExtensionSlot(itemindex))
    {
        g_pStorageInventory->ProcessStorageItemAutoMoveSuccess();
        g_pStorageInventoryExt->ProcessStorageItemAutoMoveSuccess();
        shouldResyncInventory = !g_pMyInventoryExt->InsertItem(itemindex, itemData);
    }
    else if (IsMyShopSlot(itemindex))
    {
        shouldResyncInventory = !g_pMyShopInventory->InsertItem(itemindex, itemData);
    }

    if (shouldResyncInventory)
    {
        RequestInventorySync();
    }
}

static bool ApplyEquipmentItemResponse(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PHEADER_DEFAULT_SUBCODE_ITEM_EXTENDED>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return false;
    }

    auto Offset   = sizeof(PBMSG_HEADER) + 2;
    auto itemData = ReceiveBuffer.subspan(Offset);
    int  length   = CalcItemLength(itemData);
    if (length <= 0 || static_cast<size_t>(length) > itemData.size())
    {
        return false;
    }
    itemData = itemData.subspan(0, length);

    const auto                  storageType  = static_cast<STORAGE_TYPE>(Data->SubCode);
    UpdatePickedItemShopPrice(Data->Index);

    if (storageType == STORAGE_TYPE::INVENTORY)
    {
        ApplyMovedInventoryItem(Data->Index, itemData);
    }
    else if (storageType == STORAGE_TYPE::TRADE)
    {
        g_pTrade->ProcessToReceiveTradeItems(Data->Index, itemData);
    }
    else if (storageType == STORAGE_TYPE::VAULT)
    {
        if (Data->Index < MAX_SHOP_INVENTORY)
        {
            g_pStorageInventory->ProcessToReceiveStorageItems(Data->Index, itemData);
        }
        else
        {
            g_pStorageInventoryExt->ProcessToReceiveStorageItems(Data->Index, itemData);
        }
    }
    if (storageType == STORAGE_TYPE::CHAOS_MIX ||
        (storageType >= STORAGE_TYPE::TRAINER_MIX && storageType <= STORAGE_TYPE::DETACH_SOCKET_MIX))
    {
        SEASON3B::CNewUIInventoryCtrl::DeletePickedItem();
        if (Data->Index >= 0 && Data->Index < MAX_MIX_INVENTORY)
            g_pMixInventory->InsertItem(Data->Index, itemData);
    }
    else if (storageType == STORAGE_TYPE::LUCKYITEM_TRADE || storageType == STORAGE_TYPE::LUCKYITEM_REFINERY)
    {
        g_pLuckyItemWnd->GetResult(1, Data->Index, itemData);
    }

    PublishHaptic(storageType == STORAGE_TYPE::INVENTORY && Data->Index < MAX_EQUIPMENT_INDEX
                      ? Cue::ItemEquipped : Cue::ItemMoved);
    PlayBuffer(SOUND_GET_ITEM01);
    return true;
}

BOOL ReceiveEquipmentItemExtended(std::span<const BYTE> ReceiveBuffer)
{
    EquipmentItem = false;
    auto Header   = safe_cast<PHEADER_DEFAULT_SUBCODE>(ReceiveBuffer);
    if (Header == nullptr)
    {
        assert(false);
        return false;
    }

    if (Header->SubCode != 255)
    {
        if (!ApplyEquipmentItemResponse(ReceiveBuffer))
            return false;
    }
    else
    {
        PublishHaptic(Core::Haptics::HapticEvent::OperationFailed);
        SEASON3B::CNewUIInventoryCtrl::BackupPickedItem();
        if (g_pStorageInventory->IsItemAutoMove())
        {
            g_pStorageInventory->ProcessStorageItemAutoMoveFailure();
        }

        if (g_pStorageInventoryExt->IsItemAutoMove())
        {
            g_pStorageInventoryExt->ProcessStorageItemAutoMoveFailure();
        }
    }

    if (g_bPacketAfter_EquipmentItem)
    {
        ReceiveTradeExit(g_byPacketAfter_EquipmentItem);
        g_bPacketAfter_EquipmentItem = FALSE;
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x24 [ReceiveEquipmentItem(%d %d)]", Header->SubCode, Header->Value);

    return (TRUE);
}

void ReceiveModifyItemExtended(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PHEADER_DEFAULT_SUBCODE_ITEM_EXTENDED>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    auto Offset   = sizeof(PBMSG_HEADER) + 2;
    auto itemData = ReceiveBuffer.subspan(Offset);
    int  length   = CalcItemLength(itemData);
    if (length <= 0 || static_cast<size_t>(length) > itemData.size())
    {
        return;
    }
    itemData = itemData.subspan(0, length);

    if (SEASON3B::CNewUIInventoryCtrl::GetPickedItem())
    {
        SEASON3B::CNewUIInventoryCtrl::DeletePickedItem();
    }

    int itemindex = Data->Index;
    if (IsMainInventorySlot(itemindex) && g_pMyInventory->FindItem(itemindex))
    {
        g_pMyInventory->DeleteItem(itemindex);
    }
    else if (IsInventoryExtensionSlot(itemindex) && g_pMyInventoryExt->FindItem(itemindex))
    {
        g_pMyInventoryExt->DeleteItem(itemindex);
    }

    bool        shouldResyncInventory = false;
    const ITEM* insertedItem          = nullptr;
    if (IsMainInventorySlot(itemindex))
    {
        shouldResyncInventory = !g_pMyInventory->InsertItem(itemindex, itemData);
        insertedItem          = g_pMyInventory->FindItem(itemindex);
    }
    else if (IsInventoryExtensionSlot(itemindex))
    {
        shouldResyncInventory = !g_pMyInventoryExt->InsertItem(itemindex, itemData);
        insertedItem          = g_pMyInventoryExt->FindItem(itemindex);
    }

    if (shouldResyncInventory)
    {
        RequestInventorySync();
    }

    const auto parsedParams = ParseItemData(itemData);
    const int parsedItemType = parsedParams.Group * MAX_ITEM_INDEX + parsedParams.Number;
    const int iType = insertedItem ? insertedItem->Type : parsedItemType;
    if (iType == ITEM_LOST_MAP || iType == ITEM_POTION + 111)
    {
        PlayBuffer(SOUND_KUNDUN_ITEM_SOUND);
    }
    else if (GambleSystem::Instance().IsGambleShop())
    {
    }
    else
    {
        PlayBuffer(SOUND_JEWEL01);
    }
}

static bool OpenStorageTrainerOrSiegeDialog(LPPHEADER_DEFAULT Data)
{
    switch (Data->Value)
    {
        case 2:
            g_pNewUISystem->Show(SEASON3B::INTERFACE_STORAGE);
            return true;

        case 3:
            g_MixRecipeMgr.SetMixType(SEASON3A::MIXTYPE_GOBLIN_NORMAL);
            g_pNewUISystem->Show(SEASON3B::INTERFACE_MIXINVENTORY);
            //BYTE *pbyChaosRate = ( &Data->Value) + 1;
            //int iDummyRate[6];	// 광장표 확률을 서버에서 받으나 사용하지 않고 버림
            //for ( int i = 0; i < 6; ++i)
            //	iDummyRate[i] = ( int)pbyChaosRate[i];	// 광장표 확률을 서버에서 받으나 사용하지 않고 버림(스크립트사용)
            return true;

        case 4:
            g_pNewUISystem->Show(SEASON3B::INTERFACE_DEVILSQUARE);
            return true;

        case 5:
            g_pUIManager->Open(::INTERFACE_SERVERDIVISION);
            return true;

        case 6:
            g_pNewUISystem->Show(SEASON3B::INTERFACE_BLOODCASTLE);
            return true;

        case 7:
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CTrainerMenuMsgBoxLayout));
            return true;

        case INDEX_NPC_LAHAP: {
            if (COMGEM::isAble())
            {
                g_pNewUISystem->HideAll();
                SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGemIntegrationMsgBoxLayout));
            }
        }
        return true;

        case 0x0C:
            g_pNewUISystem->Show(SEASON3B::INTERFACE_SENATUS);
            return true;

        case 0x0D:
            SocketClient->ToGameServer()->SendCastleSiegeStatusRequest();
            return true;
    }
    return false;
}

static bool OpenMixOrTempleDialog(LPPHEADER_DEFAULT Data)
{
    switch (Data->Value)
    {
        case 0x11: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CElpisMsgBoxLayout));
        }
        return true;
        case 0x12: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::COsbourneMsgBoxLayout));
            // 			BYTE *pbyChaosRate = ( &Data->Value) + 1;
            // 			g_pUIJewelHarmony->SetMixSuccessRate(pbyChaosRate);
        }
        return true;
        case 0x13: {
            g_MixRecipeMgr.SetMixType(SEASON3A::MIXTYPE_JERRIDON);
            g_pNewUISystem->Show(SEASON3B::INTERFACE_MIXINVENTORY);
            // 			BYTE *pbyChaosRate = ( &Data->Value) + 1;
            // 			g_pUIJewelHarmony->SetMixSuccessRate(pbyChaosRate);
        }
        return true;
        case 0x14: {
            g_pNewUISystem->Show(SEASON3B::INTERFACE_CURSEDTEMPLE_NPC);

            BYTE* cursedtempleenterinfo = (&Data->Value) + 1;
            g_pCursedTempleEnterWindow->SetCursedTempleEnterInfo(cursedtempleenterinfo);
        }
        return true;
        case 0x15: {
            g_MixRecipeMgr.SetMixType(SEASON3A::MIXTYPE_CHAOS_CARD);
            g_pNewUISystem->Show(SEASON3B::INTERFACE_MIXINVENTORY);
        }
        return true;
        case 0x16: {
            g_MixRecipeMgr.SetMixType(SEASON3A::MIXTYPE_CHERRYBLOSSOM);
            g_pNewUISystem->Show(SEASON3B::INTERFACE_MIXINVENTORY);
        }
        return true;
        case 0x17: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CSeedMasterMenuMsgBoxLayout));
        }
        return true;
        case 0x18: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CSeedInvestigatorMenuMsgBoxLayout));
        }
        return true;
        case 0x19: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CResetCharacterPointMsgBoxLayout));
        }
        return true;
    }
    return false;
}

static bool OpenEventOrNpcDialog(LPPHEADER_DEFAULT Data)
{
    switch (Data->Value)
    {
        case 0x20: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CDelgardoMainMenuMsgBoxLayout));
        }
        return true;
        case 0x21: {
            g_pNewUISystem->Show(SEASON3B::INTERFACE_DUELWATCH);
        }
        return true;
        case 0x22: {
            GambleSystem::Instance().SetGambleShop();
            g_pNewUISystem->Show(SEASON3B::INTERFACE_NPCSHOP);
        }
        return true;
        case 0x23: {
            g_pNewUISystem->Show(SEASON3B::INTERFACE_DOPPELGANGER_NPC);
            BYTE* pbtRemainTime = (&Data->Value) + 1;
            g_pDoppelGangerWindow->SetRemainTime(*pbtRemainTime);
        }
        return true;
        case 0x24: {
            g_pNewUISystem->Show(SEASON3B::INTERFACE_EMPIREGUARDIAN_NPC);
        }
        return true;
        case 0x25: {
            g_pNewUISystem->Show(SEASON3B::INTERFACE_UNITEDMARKETPLACE_NPC_JULIA);
        }
        return true;
        case 0x26: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CLuckyTradeMenuMsgBoxLayout));
        }
        return true;
        default: {
            // Data->Value
            g_pNewUISystem->Show(SEASON3B::INTERFACE_NPCSHOP);
        }
        return true;
    }
    return false;
}

BOOL ReceiveTalk(const BYTE* ReceiveBuffer, BOOL bEncrypted)
{
    Network::MerchantPrices::Cache().Reset();
    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;

    g_pNewUISystem->HideAll();

    if (!OpenStorageTrainerOrSiegeDialog(Data) &&
        !OpenMixOrTempleDialog(Data))
    {
        (void)OpenEventOrNpcDialog(Data);
    }

    PlayBuffer(SOUND_CLICK01);
    PlayBuffer(SOUND_INTERFACE01);
#ifndef FOR_WORK
#ifdef WINDOWMODE
    if (g_bUseWindowMode == FALSE)
    {
#endif  // WINDOWMODE
        int x = 260 * MouseX / REFERENCE_WIDTH;
        SetCursorPos((x)*WindowWidth / REFERENCE_WIDTH, (MouseY)*WindowHeight / REFERENCE_HEIGHT);
#ifdef WINDOWMODE
    }
#endif  // WINDOWMODE
#endif  // FOR_WORK

    return (TRUE);
}
/*
void ReceiveBuy(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT_ITEM)ReceiveBuffer;
    if (Data->Index != 255)
    {
        if (Data->Index >= MAX_EQUIPMENT_INDEX && Data->Index < MAX_MY_INVENTORY_INDEX)
        {
            g_pMyInventory->InsertItem(Data->Index, Data->Item, Old);
        }
        else if (Data->Index >= MAX_MY_INVENTORY_INDEX && Data->Index < MAX_MY_INVENTORY_EX_INDEX)
        {
            g_pMyInventoryExt->InsertItem(Data->Index, Data->Item, Old);
        }
        else
        {
#ifdef _DEBUG
            MU_DEBUG_BREAK();
#endif // _DEBUG
        }

        PlayBuffer(SOUND_GET_ITEM01);
    }
    if (Data->Index == 0xfe)
    {
        g_pNewUISystem->HideAll();

        g_pChatListBox->AddText(Hero->ID, I18N::Game::CannotBeTraded, SEASON3B::TYPE_ERROR_MESSAGE);
    }
    BuyCost = 0;

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x32 [ReceiveBuy(%d)]", Data->Index);
}*/

void ReceiveBuyExtended(const std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PHEADER_DEFAULT_ITEM_EXTENDED_HEAD>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    constexpr BYTE BUY_FAILED        = 0xFE;
    constexpr BYTE BUY_FAILED_SILENT = 0xFF;

    auto Offset   = sizeof(PHEADER_DEFAULT_ITEM_EXTENDED_HEAD);
    auto itemData = ReceiveBuffer.subspan(Offset);
    if (!itemData.empty())
    {
        int length = CalcItemLength(itemData);
        if (length <= 0 || static_cast<size_t>(length) > itemData.size())
        {
            itemData = {};
        }
        else
        {
            itemData = itemData.subspan(0, length);
        }
    }

    if (Data->Index == BUY_FAILED)
    {
        PublishHaptic(Core::Haptics::HapticEvent::OperationFailed);
        g_pNewUISystem->HideAll();
        g_pChatListBox->AddText(Hero->ID, I18N::Game::CannotBeTraded, SEASON3B::TYPE_ERROR_MESSAGE);
    }
    else if (Data->Index == BUY_FAILED_SILENT)
    {
        PublishHaptic(Core::Haptics::HapticEvent::OperationFailed);
        // do nothing, error message is sent separately.
    }
    else if (!itemData.empty())
    {
        PublishHaptic(Core::Haptics::HapticEvent::PurchaseSucceeded);
        if (IsMainInventorySlot(Data->Index))
        {
            g_pMyInventory->InsertItem(Data->Index, itemData);
        }
        else if (IsInventoryExtensionSlot(Data->Index))
        {
            g_pMyInventoryExt->InsertItem(Data->Index, itemData);
        }

        PlayBuffer(SOUND_GET_ITEM01);
    }

    BuyCost = 0;

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x32 [ReceiveBuy(%d)]", Data->Index);
}

void ReceiveTradeYourInventoryExtended(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PHEADER_DEFAULT_ITEM_EXTENDED>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    auto Offset   = sizeof(PBMSG_HEADER) + 1;
    auto itemData = ReceiveBuffer.subspan(Offset);
    int  length   = CalcItemLength(itemData);
    if (length <= 0 || static_cast<size_t>(length) > itemData.size())
    {
        return;
    }
    itemData = itemData.subspan(0, length);

    g_pTrade->ProcessToReceiveYourItemAdd(Data->Index, itemData);
}

static void ApplyFailedItemMix(BYTE result)
{
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_LUCKYITEMWND) && g_pLuckyItemWnd->GetAct())
    {
        std::span<const BYTE> empty = {};
        g_pLuckyItemWnd->GetResult(0, result, empty);
        return;
    }
    g_pMixInventory->SetMixState(SEASON3B::CNewUIMixInventory::MIX_FINISHED);
    wchar_t szText[256] = {
        0,
    };
    switch (g_MixRecipeMgr.GetMixInventoryType())
    {
        case SEASON3A::MIXTYPE_GOBLIN_NORMAL:
        case SEASON3A::MIXTYPE_GOBLIN_CHAOSITEM:
        case SEASON3A::MIXTYPE_GOBLIN_ADD380:
        case SEASON3A::MIXTYPE_EXTRACT_SEED:
        case SEASON3A::MIXTYPE_SEED_SPHERE:
            CopyWideTrunc(szText, I18N::Game::ChaosCombinationHasFailed);
            g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_ERROR_MESSAGE);
            break;




        case SEASON3A::MIXTYPE_OSBOURNE:
            mu_swprintf_trunc(szText, I18N::Game::SHasFailed, I18N::Game::Refine);
            g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case SEASON3A::MIXTYPE_JERRIDON:
            mu_swprintf_trunc(szText, I18N::Game::SHasFailed, I18N::Game::Restore);
            g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case SEASON3A::MIXTYPE_ELPIS:
            mu_swprintf_trunc(szText, I18N::Game::SHasFailed2112, I18N::Game::Refine);
            g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case SEASON3A::MIXTYPE_CHAOS_CARD:
            mu_swprintf_trunc(szText, I18N::Game::SHasFailed2112, I18N::Game::ChaosCardCombination);
            g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case SEASON3A::MIXTYPE_CHERRYBLOSSOM:
            mu_swprintf_trunc(szText, I18N::Game::SHasFailed2112, I18N::Game::CherryBlossomsBranchesAssembly);
            g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
    }
}

static void ApplySuccessfulItemMix(std::span<const BYTE> itemData)
{
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_LUCKYITEMWND) && g_pLuckyItemWnd->GetAct())
    {
        g_pLuckyItemWnd->GetResult(1, 0, itemData);
        return;
    }
    g_pMixInventory->SetMixState(SEASON3B::CNewUIMixInventory::MIX_FINISHED);
    wchar_t szText[256] = {
        0,
    };
    switch (g_MixRecipeMgr.GetMixInventoryType())
    {
        case SEASON3A::MIXTYPE_GOBLIN_NORMAL:
        case SEASON3A::MIXTYPE_GOBLIN_CHAOSITEM:
        case SEASON3A::MIXTYPE_GOBLIN_ADD380:
        case SEASON3A::MIXTYPE_EXTRACT_SEED:
        case SEASON3A::MIXTYPE_SEED_SPHERE:
            CopyWideTrunc(szText, I18N::Game::ChaosCombinationHasSucceeded);
            g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;




        case SEASON3A::MIXTYPE_OSBOURNE:
            mu_swprintf_trunc(szText, I18N::Game::SWasSuccessful, I18N::Game::Refine);
            g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case SEASON3A::MIXTYPE_JERRIDON:
            mu_swprintf_trunc(szText, I18N::Game::SWasSuccessful, I18N::Game::Restore);
            g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case SEASON3A::MIXTYPE_ELPIS:
            mu_swprintf_trunc(szText, I18N::Game::SWasSuccessful, I18N::Game::Refine);
            g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case SEASON3A::MIXTYPE_CHAOS_CARD:
            mu_swprintf_trunc(szText, I18N::Game::SWasSuccessful, I18N::Game::ChaosCardCombination);
            g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case SEASON3A::MIXTYPE_CHERRYBLOSSOM:
            mu_swprintf_trunc(szText, I18N::Game::SWasSuccessful, I18N::Game::CherryBlossomsBranchesAssembly);
            g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
    }

    g_pMixInventory->DeleteAllItems();
    g_pMixInventory->InsertItem(0, itemData);

    PlayBuffer(SOUND_MIX01);
    PlayBuffer(SOUND_JEWEL01);
}

void ReceiveMixExtended(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PHEADER_DEFAULT_ITEM_EXTENDED_HEAD>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    auto Offset   = sizeof(PHEADER_DEFAULT_ITEM_EXTENDED_HEAD);
    auto itemData = ReceiveBuffer.subspan(Offset);
    if (!itemData.empty())
    {
        int length = CalcItemLength(itemData);
        if (length <= 0 || static_cast<size_t>(length) > itemData.size())
        {
            itemData = {};
        }
        else
        {
            itemData = itemData.subspan(0, length);
        }
    }

    if ((Data->Index == 1 || Data->Index == 100) && itemData.empty())
    {
        return;
    }

    PublishHaptic(Data->Index == 1 || Data->Index == 100 ? Cue::CraftSucceeded
                                                         : Core::Haptics::HapticEvent::OperationFailed);

    switch (Data->Index)
    {
        case 0:
            ApplyFailedItemMix(Data->Index);
            break;
        case 1:
            ApplySuccessfulItemMix(itemData);
            break;
        case 2:
        case 0x0B: {
            g_pMixInventory->SetMixState(SEASON3B::CNewUIMixInventory::MIX_READY);
            g_pSystemLogBox->AddText(I18N::Game::NotEnoughZenToCombineItems, SEASON3B::TYPE_ERROR_MESSAGE);
        }
        break;
        case 4:
            SEASON3B::CreateOkMessageBox(I18N::Game::MustBeOverLevel10ToCombineTheInvitationToDevilSquare);
            g_pMixInventory->SetMixState(SEASON3B::CNewUIMixInventory::MIX_FINISHED);
            break;

        case 9:
            SEASON3B::CreateOkMessageBox(I18N::Game::MustBeOverLevel15ToCombineACloakOfInvisibility);
            g_pMixInventory->SetMixState(SEASON3B::CNewUIMixInventory::MIX_FINISHED);
            break;

        case 100:
            g_pMixInventory->SetMixState(SEASON3B::CNewUIMixInventory::MIX_FINISHED);
            g_pMixInventory->DeleteAllItems();
            g_pMixInventory->InsertItem(0, itemData);
            break;
        case 0x20:
            if (g_pLuckyItemWnd->GetAct())
            {
                g_pLuckyItemWnd->GetResult(0, Data->Index, itemData);
            }
            break;
        case 3:
        case 5:
        case 7:
        case 8:
        case 0x0A:
        default:
            g_pMixInventory->SetMixState(SEASON3B::CNewUIMixInventory::MIX_FINISHED);
            break;
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x86 [ReceiveMix(%d)]", Data->Index);
}

void ReceiveSell(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_GOLD)ReceiveBuffer;
    if (Data->Flag != 0)
    {
        if (Data->Flag == 0xff)
        {
            PublishHaptic(Core::Haptics::HapticEvent::OperationFailed);
            SEASON3B::CNewUIInventoryCtrl::BackupPickedItem();

            g_pChatListBox->AddText(Hero->ID, I18N::Game::CannotBeSold, SEASON3B::TYPE_ERROR_MESSAGE);
        }
        else if (Data->Flag == 0xfe)
        {
            PublishHaptic(Core::Haptics::HapticEvent::OperationFailed);
            g_pNewUISystem->HideAll();

            g_pChatListBox->AddText(Hero->ID, I18N::Game::CannotBeSold, SEASON3B::TYPE_ERROR_MESSAGE);
        }
        else
        {
            PublishHaptic(Cue::ItemSold);
            SEASON3B::CNewUIInventoryCtrl::DeletePickedItem();

            CharacterMachine->Gold = Data->Gold;

            PlayBuffer(SOUND_GET_ITEM01);

            g_pNPCShop->SetSellingItem(false);
        }
    }
    else
    {
        PublishHaptic(Core::Haptics::HapticEvent::OperationFailed);
        SEASON3B::CNewUIInventoryCtrl::BackupPickedItem();
    }

    g_pNPCShop->SetSellingItem(false);
}

void ReceiveRepair(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_REPAIR_GOLD)ReceiveBuffer;

    if (Data->Gold != 0)
    {
        PublishHaptic(Cue::ItemRepaired);
        CharacterMachine->Gold = Data->Gold;
        CharacterMachine->CalculateAll();
        PlayBuffer(SOUND_REPAIR);
    }
    else
    {
        PublishHaptic(Core::Haptics::HapticEvent::OperationFailed);
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x34 [ReceiveRepair(%d)]", Data->Gold);
}

void ReceiveDurability(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT_VALUE_KEY)ReceiveBuffer;

    if (Data->Value < MAX_EQUIPMENT)
    {
        CharacterMachine->Equipment[Data->Value].Durability = Data->KeyH;
    }
    else
    {
        ITEM* pItem = g_pMyInventory->FindItem(Data->Value);
        if (pItem == nullptr && IsInventoryExtensionSlot(Data->Value))
        {
            pItem = g_pMyInventoryExt->FindItem(Data->Value);
        }

        if (pItem)
        {
            pItem->Durability = Data->KeyH;
        }
    }

    if (Data->KeyL)
    {
        ControllerCue(Cue::ItemConsumed); // protocol ByConsumption; ordinary wear has this bit clear
        EnableUse = 0;
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x2A [ReceiveDurability(%d %d)]", Data->Value, Data->KeyL);
}

BOOL ReceiveHelperItem(const BYTE* ReceiveBuffer, BOOL bEncrypted)
{
    static_assert(std::extent_v<decltype(CHARACTER_ATTRIBUTE::AbilityTime)> == MuPacketBounds::AbilityTimeSlots,
                  "AbilityTime array size drifted from MuPacketBounds::AbilityTimeSlots");
    auto Data = (LPPRECEIVE_HELPER_ITEM)ReceiveBuffer;
    if (MuPacketBounds::IsAbilityIndexValid(Data->Index))
    {
        CharacterAttribute->AbilityTime[Data->Index] = Data->Time * REFERENCE_FPS;
    }
    switch (Data->Index)
    {
        case 0:
            CharacterAttribute->Ability |= ABILITY_FAST_ATTACK_SPEED;
            break;
        case 1:
            CharacterAttribute->Ability |= ABILITY_PLUS_DAMAGE;
            CharacterMachine->CalculateDamage();
            CharacterMachine->CalculateMagicDamage();
            break;
        case 2:
            CharacterAttribute->Ability |= ABILITY_FAST_ATTACK_SPEED2;
            break;
    }
    if ((Data->Index == 0 || Data->Index == 1 || Data->Index == 77) && Data->Time > 0)
        ControllerCue(Cue::ItemConsumed);
    EnableUse = 0;

    return (TRUE);
}

BOOL ReceiveTrade(const BYTE* ReceiveBuffer, BOOL bEncrypted)
{
    auto Data = (LPPCHATING)ReceiveBuffer;
    g_pTrade->ProcessToReceiveTradeRequest(Data->ID);

    return (TRUE);
}

void ReceiveTradeResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPTRADE)ReceiveBuffer;
    PublishHaptic(Data->SubCode == 1 ? Core::Haptics::HapticEvent::Confirmed
                                     : Core::Haptics::HapticEvent::OperationFailed);
    g_pTrade->ProcessToReceiveTradeResult(Data);
}

void ReceiveTradeYourInventoryDelete(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;
    g_pTrade->ProcessToReceiveYourItemDelete(Data->Value);
}

/*
void ReceiveTradeYourInventory(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT_ITEM)ReceiveBuffer;
    g_pTrade->ProcessToReceiveYourItemAdd(Data->Index, Data->Item, Old);
}*/

void ReceiveTradeMyGold(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;
    g_pTrade->ProcessToReceiveMyTradeGold(Data->Value);
}

void ReceiveTradeYourGold(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT_DWORD)ReceiveBuffer;
    g_pTrade->SetYourTradeGold(int(Data->Value));
}

void ReceiveTradeYourResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;
    g_pTrade->ProcessToReceiveYourConfirm(Data->Value);
}

void ReceiveTradeExit(const BYTE* ReceiveBuffer)
{
    if (EquipmentItem)
    {
        if (!g_bPacketAfter_EquipmentItem)
        {
            memcpy(g_byPacketAfter_EquipmentItem, ReceiveBuffer, sizeof(PHEADER_DEFAULT));
            g_bPacketAfter_EquipmentItem = TRUE;
        }
        return;
    }

    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;
    PublishHaptic(Data->Value == 1 ? Core::Haptics::HapticEvent::TransactionSucceeded
                                   : Core::Haptics::HapticEvent::OperationFailed);
    g_pTrade->ProcessToReceiveTradeExit(Data->Value);
}

void ReceivePing(const BYTE* ReceiveBuffer)
{
    SocketClient->ToGameServer()->SendPingResponse();
}

void ReceiveStorageGold(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_STORAGE_GOLD)ReceiveBuffer;
    if (Data->Result)
    {
        PublishHaptic(Core::Haptics::HapticEvent::TransactionSucceeded);
        CharacterMachine->StorageGold = Data->StorageGold;
        CharacterMachine->Gold        = Data->Gold;
    }
    else
    {
        PublishHaptic(Core::Haptics::HapticEvent::OperationFailed);
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x81 [ReceiveStorageGold(%d %d %d)]", Data->Result, Data->StorageGold,
                          Data->Gold);
}

void ReceiveStorageExit(const BYTE* ReceiveBuffer)
{
    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x82 [ReceiveStorageExit]");
}

void ReceiveStorageStatus(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;

    g_pStorageInventory->ProcessToReceiveStorageStatus(Data->Value);
}

void ReceiveMixExit(const BYTE* ReceiveBuffer)
{
    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x87 [ReceiveMixExit]");
}

void ReceiveGemMixResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_JEWEL_MIX)ReceiveBuffer;
    PublishHaptic(Data->m_iResult == 1 ? Cue::CraftSucceeded
                                       : Core::Haptics::HapticEvent::OperationFailed);
    wchar_t sBuf[256];
    memset(sBuf, 0, 256);
    switch (Data->m_iResult)
    {
        case 0:
        case 2:
        case 3: {
            mu_swprintf(sBuf, L"%ls%ls %ls", I18N::Game::JewelCombination, I18N::Game::To1816,
                        I18N::Game::EntranceIsAllowedForDTimes);
            g_pSystemLogBox->AddText(sBuf, SEASON3B::TYPE_SYSTEM_MESSAGE);
            COMGEM::GetBack();
        }
        break;
        case 1: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGemIntegrationUnityResultMsgBoxLayout));
        }
        break;
        case 4: {
            g_pSystemLogBox->AddText(I18N::Game::ItemsForCombinationSystemIsLacking, SEASON3B::TYPE_SYSTEM_MESSAGE);
            COMGEM::GetBack();
        }
        break;
        case 5: {
            g_pSystemLogBox->AddText(I18N::Game::ZenIsInsufficient, SEASON3B::TYPE_SYSTEM_MESSAGE);
            COMGEM::GetBack();
        }
        break;
    }
}

void ReceiveGemUnMixResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_JEWEL_UNMIX)ReceiveBuffer;
    PublishHaptic(Data->m_iResult == 1 ? Cue::CraftSucceeded
                                       : Core::Haptics::HapticEvent::OperationFailed);
    wchar_t sBuf[256];
    memset(sBuf, 0, 256);

    switch (Data->m_iResult)
    {
        case 0:
        case 5: {
            mu_swprintf(sBuf, L"%ls%ls %ls", I18N::Game::DismantleJewel, I18N::Game::To1816,
                        I18N::Game::EntranceIsAllowedForDTimes);
            g_pSystemLogBox->AddText(sBuf, SEASON3B::TYPE_SYSTEM_MESSAGE);
            COMGEM::GetBack();
        }
        break;
        case 1: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGemIntegrationDisjointResultMsgBoxLayout));
        }
        break;
        case 2:
        case 3:
        case 4:
        case 6: {
            g_pSystemLogBox->AddText(I18N::Game::CorrespondingItemIsInappropriate, SEASON3B::TYPE_SYSTEM_MESSAGE);
            COMGEM::GetBack();
        }
        break;
        case 7: {
            g_pSystemLogBox->AddText(I18N::Game::InventorySpaceIsInsufficient, SEASON3B::TYPE_SYSTEM_MESSAGE);
            COMGEM::GetBack();
        }
        break;
        case 8: {
            g_pSystemLogBox->AddText(I18N::Game::ZenIsInsufficient, SEASON3B::TYPE_SYSTEM_MESSAGE);
            COMGEM::GetBack();
        }
        break;
    }
}

void ReceiveCreateShopTitleViewport(std::span<const BYTE> ReceiveBuffer)
{
    auto Header = safe_cast<PSHOPTITLE_HEADERINFO>(ReceiveBuffer);
    if (Header == nullptr)
    {
        return;
    }

    size_t offset = sizeof(PSHOPTITLE_HEADERINFO);
    for (int i = 0; i < Header->byCount; i++)
    {
        if (offset + sizeof(PSHOPTITLE_DATAINFO) > ReceiveBuffer.size())
        {
            break;
        }
        auto* pShopTitle = reinterpret_cast<const PSHOPTITLE_DATAINFO*>(ReceiveBuffer.data() + offset);
        offset += sizeof(PSHOPTITLE_DATAINFO);

        int key   = MAKEWORD(pShopTitle->byIndexL, pShopTitle->byIndexH);
        int index = FindCharacterIndex(key);
        if (index >= 0 && index < MAX_CHARACTERS_CLIENT)
        {
            CHARACTER* pPlayer = &CharactersClient[index];

            wchar_t szShopTitle[MAX_SHOPTITLE + 1]{};
            CMultiLanguage::ConvertFromUtf8(szShopTitle, pShopTitle->szTitle, MAX_SHOPTITLE);

            if (pPlayer == Hero)
            {
                CopyWideTrunc(g_szPersonalShopTitle, szShopTitle);
                g_pMyShopInventory->SetTitle(szShopTitle);
                g_pMyShopInventory->ChangePersonal(true);
            }

            AddShopTitle(key, pPlayer, szShopTitle);
        }
    }
}

void ReceiveShopTitleChange(const BYTE* ReceiveBuffer)
{
    auto Header = (LPPSHOPTITLE_CHANGEINFO)ReceiveBuffer;

    int key   = MAKEWORD(Header->byIndexL, Header->byIndexH);
    int index = FindCharacterIndex(key);
    if (index >= 0 && index < MAX_CHARACTERS_CLIENT)
    {
        CHARACTER* pPlayer = &CharactersClient[index];
        wchar_t    szShopTitle[40]{};
        CMultiLanguage::ConvertFromUtf8(szShopTitle, Header->szTitle, MAX_SHOPTITLE);

        wchar_t szID[MAX_USERNAME_SIZE + 1]{};
        CMultiLanguage::ConvertFromUtf8(szID, Header->szId, MAX_USERNAME_SIZE);

        if (wcsncmp(pPlayer->ID, szID, MAX_USERNAME_SIZE) == 0)
            AddShopTitle(key, pPlayer, (const wchar_t*)szShopTitle);
    }
}

void ReceiveSetPriceResult(const BYTE* ReceiveBuffer)
{
    auto Header = (LPPSHOPSETPRICE_RESULTINFO)ReceiveBuffer;
    PublishHaptic(Header->byResult == 0x01 ? Core::Haptics::HapticEvent::TransactionSucceeded
                                           : Core::Haptics::HapticEvent::OperationFailed);

    if (Header->byResult != 0x01 && g_IsPurchaseShop == PSHOPWNDTYPE_SALE)
    {
        // Header->byResult == 0x06
        if (SEASON3B::CNewUIInventoryCtrl::GetPickedItem())
        {
            SEASON3B::CNewUIInventoryCtrl::DeletePickedItem();
        }

        RemovePersonalItemPrice(g_pMyShopInventory->GetTargetIndex(), PSHOPWNDTYPE_SALE);

        SocketClient->ToGameServer()->SendInventoryRequest();

        g_ErrorReport.Write(L"@ [Fault] ReceiveSetPriceResult (result : %d)\n", Header->byResult);
    }
}

void ReceiveCreatePersonalShop(const BYTE* ReceiveBuffer)
{
    auto Header = (LPCREATEPSHOP_RESULSTINFO)ReceiveBuffer;
    PublishHaptic(Header->byResult == 0x01 ? Core::Haptics::HapticEvent::TransactionSucceeded
                                           : Core::Haptics::HapticEvent::OperationFailed);
    if (Header->byResult == 0x01)
    {
        g_pMyShopInventory->ChangePersonal(true);
        AddShopTitle(Hero->Key, Hero, g_szPersonalShopTitle);
    }
    else
    {
        // Header->btResult == 0x03
        g_ErrorReport.Write(L"@ [Fault] ReceiveCreatePersonalShop (result : %d)\n", Header->byResult);
    }
}
void ReceiveDestroyPersonalShop(const BYTE* ReceiveBuffer)
{
    auto Header = (LPDESTROYPSHOP_RESULTINFO)ReceiveBuffer;
    PublishHaptic(Header->byResult == 0x01 ? Core::Haptics::HapticEvent::TransactionSucceeded
                                           : Core::Haptics::HapticEvent::OperationFailed);
    if (Header->byResult == 0x01)
    {
        int key   = MAKEWORD(Header->byIndexL, Header->byIndexH);
        int index = FindCharacterIndex(key);
        if (index >= 0 && index < MAX_CHARACTERS_CLIENT)
        {
            CHARACTER* pPlayer = &CharactersClient[index];
            if (pPlayer == Hero)
            {
                g_pMyShopInventory->ChangePersonal(false);
            }
            RemoveShopTitle(pPlayer);
        }
    }
    else
    {
        g_ErrorReport.Write(L"@ [Fault] ReceiveDestroyPersonalShop (result : %d)\n", Header->byResult);
    }
}

enum class PersonalShopStockView { OpenedPurchase, RefreshedPurchase, RefreshedSale };

static bool LoadPersonalShopStock(std::span<const BYTE> packet, int itemCount, PersonalShopStockView view)
{
    constexpr size_t itemDataOffset = offsetof(GETPSHOPITEM_DATAINFO, Item);
    size_t offset = sizeof(GETPSHOPITEMLIST_HEADERINFO);
    for (int index = 0; index < itemCount; ++index)
    {
        if (offset >= packet.size())
            break;

        const auto* item = safe_cast<GETPSHOPITEM_DATAINFO>(packet.subspan(offset));
        if (!item)
        {
            assert(false);
            return false;
        }

        offset += itemDataOffset;
        auto payload = packet.subspan(offset);
        const int length = CalcItemLength(payload);
        if (length <= 0 || static_cast<size_t>(length) > payload.size())
            return false;
        payload = payload.first(length);

        if (item->MoneyPrice > 0)
        {
            if (view == PersonalShopStockView::RefreshedSale)
            {
                g_pMyShopInventory->InsertItem(item->ItemSlot, payload);
                AddPersonalItemPrice(item->ItemSlot, item->MoneyPrice, PSHOPWNDTYPE_SALE);
            }
            else
            {
                g_pPurchaseShopInventory->InsertItem(item->ItemSlot, payload);
                AddPersonalItemPrice(item->ItemSlot, item->MoneyPrice, PSHOPWNDTYPE_PURCHASE);
            }
        }
        else if (view == PersonalShopStockView::OpenedPurchase)
        {
            g_ConsoleDebug->Write(MCD_ERROR,
                L"[ReceivePersonalShopItemList]Item Count : %d, Item Index : %d, Item Price : %d",
                itemCount, index, item->MoneyPrice);
            g_ErrorReport.Write(L"@ ReceivePersonalShopItemList - item price less than zero(%d)\n", item->MoneyPrice);
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_INVENTORY);
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_MYSHOP_INVENTORY);
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_PURCHASESHOP_INVENTORY);
            return false;
        }

        offset += static_cast<size_t>(length);
    }
    return true;
}

void ReceivePersonalShopItemList(std::span<const BYTE> ReceiveBuffer)
{
    auto Header = safe_cast<GETPSHOPITEMLIST_HEADERINFO>(ReceiveBuffer);
    if (Header == nullptr)
    {
        assert(false);
        return;
    }

    if (Header->byResult == Success)
    {
        if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_STORAGE))
        {
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_STORAGE);
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_STORAGE_EXT);
        }

        if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_INVENTORY))
        {
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_INVENTORY);
        }

        g_PersonalShopSeller.Initialize();

        wchar_t shopName[MAX_SHOPTITLE + 1]{};
        CMultiLanguage::ConvertFromUtf8(shopName, Header->szShopTitle, MAX_SHOPTITLE);
        g_pPurchaseShopInventory->ChangeTitleText(shopName);
        g_pPurchaseShopInventory->GetInventoryCtrl()->RemoveAllItems();

        g_pNewUISystem->Show(SEASON3B::INTERFACE_PURCHASESHOP_INVENTORY);
        g_pNewUISystem->Show(SEASON3B::INTERFACE_INVENTORY);
        g_pMyInventory->ChangeMyShopButtonStateOpen();

        RemoveAllPerosnalItemPrice(PSHOPWNDTYPE_PURCHASE);  //. clear item price table
        if (!LoadPersonalShopStock(ReceiveBuffer, Header->ItemCount, PersonalShopStockView::OpenedPurchase))
            return;

        int key   = MAKEWORD(Header->byIndexL, Header->byIndexH);
        int index = FindCharacterIndex(key);

        g_pPurchaseShopInventory->ChangeShopCharacterIndex(index);
    }
    else
    {
        switch (Header->byResult)
        {
            case Fail1: {
                g_pSystemLogBox->AddText(I18N::Game::StoreIsNotOpenAtTheMoment, SEASON3B::TYPE_ERROR_MESSAGE);
            }
            break;
            case Fail2:
            default:
                g_ErrorReport.Write(L"@ [Fault] ReceivePersonalShopItemList (result : %d)\n", Header->byResult);
        }
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x05 [ReceivePersonalShopItemList]");
}

void ReceiveRefreshItemList(std::span<const BYTE> ReceiveBuffer)
{
    auto Header = safe_cast<GETPSHOPITEMLIST_HEADERINFO>(ReceiveBuffer);
    if (Header == nullptr)
    {
        assert(false);
        return;
    }

    int              key                = MAKEWORD(Header->byIndexL, Header->byIndexH);
    if (Header->byResult == Success && Hero->Key == key)
    {
        g_pMyShopInventory->GetInventoryCtrl()->RemoveAllItems();
        if (!LoadPersonalShopStock(ReceiveBuffer, Header->ItemCount, PersonalShopStockView::RefreshedSale))
            return;

        g_pMyShopInventory->ChangePersonal(true);
        g_bEnablePersonalShop = true;
        wchar_t shopName[MAX_SHOPTITLE + 1]{};
        CMultiLanguage::ConvertFromUtf8(shopName, Header->szShopTitle, MAX_SHOPTITLE);
        CopyWideTrunc(g_szPersonalShopTitle, shopName);
        AddShopTitle(key, Hero, shopName);
        g_pMyShopInventory->ChangeTitle(shopName);
    }
    else if (Header->byResult == Success && g_IsPurchaseShop == PSHOPWNDTYPE_PURCHASE)
    {
        g_pPurchaseShopInventory->GetInventoryCtrl()->RemoveAllItems();

        if (!LoadPersonalShopStock(ReceiveBuffer, Header->ItemCount, PersonalShopStockView::RefreshedPurchase))
            return;
    }
    else
    {
        if (Header->byResult == 0x01)
        {
            auto pCurrentInvenCtrl = g_pPurchaseShopInventory->GetInventoryCtrl();

            size_t uiCntInvenCtrl = pCurrentInvenCtrl->GetNumberOfItems();
            g_ErrorReport.Write(L"@ [Notice] ReceiveRefreshItemList (InventoryCtrl Count Items(%d))\n", uiCntInvenCtrl);
        }
        else
        {
            g_ErrorReport.Write(L"@ [Fault] ReceiveRefreshItemList (result : %d)\n", Header->byResult);
        }
    }
}

void ReceivePurchaseItem(std::span<const BYTE> ReceiveBuffer)
{
    auto Header = safe_cast<PURCHASEITEM_RESULTINFO>(ReceiveBuffer);
    if (Header == nullptr)
    {
        assert(false);
        return;
    }

    if (Header->Result == PURCHASEITEM_RESULTINFO::BoughtSuccessfully)
    {
        auto offset   = sizeof(PURCHASEITEM_RESULTINFO);
        auto itemData = ReceiveBuffer.subspan(offset);
        int  length   = CalcItemLength(itemData);
        if (length <= 0 || static_cast<size_t>(length) > itemData.size())
        {
            return;
        }
        itemData = itemData.subspan(0, length);

        PublishHaptic(Core::Haptics::HapticEvent::PurchaseSucceeded);
        if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_PURCHASESHOP_INVENTORY))
        {
            RemovePersonalItemPrice(g_pPurchaseShopInventory->GetSourceIndex(), PSHOPWNDTYPE_PURCHASE);
            g_pPurchaseShopInventory->DeleteItem(g_pPurchaseShopInventory->GetSourceIndex());
        }
        else
        {
            RemoveAllPerosnalItemPrice(PSHOPWNDTYPE_PURCHASE);
        }

        auto itemindex = Header->ItemSlot;

        if (IsMainInventorySlot(itemindex))
        {
            g_pMyInventory->InsertItem(itemindex, itemData);
        }
        else if (IsInventoryExtensionSlot(itemindex))
        {
            g_pMyInventoryExt->InsertItem(itemindex, itemData);
        }
    }
    else if (Header->Result == PURCHASEITEM_RESULTINFO::NameMismatchOrPriceMissing)
    {
        PublishHaptic(Core::Haptics::HapticEvent::OperationFailed);
        g_pSystemLogBox->AddText(I18N::Game::FailedToPurchasePleaseTryAgain, SEASON3B::TYPE_ERROR_MESSAGE);
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_MYSHOP_INVENTORY);
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_PURCHASESHOP_INVENTORY);
    }
    else
    {
        PublishHaptic(Core::Haptics::HapticEvent::OperationFailed);
        switch (Header->Result)
        {
            case PURCHASEITEM_RESULTINFO::LackOfMoney: {
                g_pSystemLogBox->AddText(I18N::Game::YouAreShortOfZen, SEASON3B::TYPE_ERROR_MESSAGE);
            }
            break;
            case PURCHASEITEM_RESULTINFO::MoneyOverflowOrNotEnoughSpace: {
                g_pSystemLogBox->AddText(I18N::Game::InventoryIsFull, SEASON3B::TYPE_ERROR_MESSAGE);
            }
            break;
            case PURCHASEITEM_RESULTINFO::ItemBlock:
            default:
                g_ErrorReport.Write(L"@ [Fault] ReceivePurchaseItem (result : %d)\n", Header->Result);
        }
        SEASON3B::CNewUIInventoryCtrl::BackupPickedItem();
    }
}

void NotifySoldItem(const BYTE* ReceiveBuffer)
{
    auto    Header                      = (LPSOLDITEM_RESULTINFO)ReceiveBuffer;
    wchar_t szId[MAX_USERNAME_SIZE + 2] = {0};

    CMultiLanguage::ConvertFromUtf8(szId, Header->szId, MAX_USERNAME_SIZE);
    wchar_t Text[100];
    mu_swprintf(Text, I18N::Game::ItemWasSoldToS, szId);
    g_pSystemLogBox->AddText(Text, SEASON3B::TYPE_SYSTEM_MESSAGE);
}

void NotifyClosePersonalShop(const BYTE* ReceiveBuffer)
{
    if (g_IsPurchaseShop == PSHOPWNDTYPE_PURCHASE)
    {
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_MYSHOP_INVENTORY);
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_PURCHASESHOP_INVENTORY);

        g_pSystemLogBox->AddText(I18N::Game::TheOtherCharacterHasClosedTheStore, SEASON3B::TYPE_ERROR_MESSAGE);
    }
}
