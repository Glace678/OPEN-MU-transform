// 职责：宠物、时效物品与商城。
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

static void ApplyFruitStatGain(BYTE fruit, WORD point)
{
    wchar_t strText[MAX_GLOBAL_TEXT_STRING];
    if (fruit >= 0 && fruit <= 4)
    {
        int index = 0;

        switch (fruit)
        {
            case 0:
                CharacterAttribute->Energy += point;
                index = 168;
                break;

            case 1:
                CharacterAttribute->Vitality += point;
                index = 169;
                break;

            case 2:
                CharacterAttribute->Dexterity += point;
                index = 167;
                break;

            case 3:
                CharacterAttribute->Strength += point;
                index = 166;
                break;
            case 4:
                CharacterAttribute->Charisma += point;
                index = 1900;
                break;
        }

        CharacterAttribute->AddPoint += point;

        mu_swprintf(strText, I18N::Game::SFruitStatDPointsHaveBeenS, I18N::Game::Lookup(index), point,
                    I18N::Game::Create);
        SEASON3B::CreateOkMessageBox(strText);
    }
}

static void ApplyFruitStatLoss(BYTE fruit, WORD point)
{
    if (fruit >= 0 && fruit <= 4)
    {
        int index = 0;

        switch (fruit)
        {
            case 0:
                CharacterAttribute->Energy -= point;
                index = 168;
                break;

            case 1:
                CharacterAttribute->Vitality -= point;
                index = 169;
                break;

            case 2:
                CharacterAttribute->Dexterity -= point;
                index = 167;
                break;

            case 3:
                CharacterAttribute->Strength -= point;
                index = 166;
                break;
            case 4:
                CharacterAttribute->Charisma -= point;
                index = 1900;
                break;
        }

        CharacterAttribute->LevelUpPoint += point;
        CharacterAttribute->wMinusPoint += point;

        wchar_t strText[128];
        mu_swprintf(strText, I18N::Game::SFruitStatDPointsHaveBeenS, I18N::Game::Lookup(index), point,
                    I18N::Game::Decrease);
        SEASON3B::CreateOkMessageBox(strText);
    }
}

static void ApplyFruitBonusIncrease(BYTE fruit, WORD point)
{
    if (fruit >= 0 && fruit <= 4)
    {
        wchar_t Text[MAX_GLOBAL_TEXT_STRING];
        int     index = 0;

        switch (fruit)
        {
            case 0:
                CharacterAttribute->Energy -= point;
                index = 168;
                break;

            case 1:
                CharacterAttribute->Vitality -= point;
                index = 169;
                break;

            case 2:
                CharacterAttribute->Dexterity -= point;
                index = 167;
                break;

            case 3:
                CharacterAttribute->Strength -= point;
                index = 166;
                break;
            case 4:
                CharacterAttribute->Charisma -= point;
                index = 1900;
                break;
        }

        CharacterAttribute->LevelUpPoint += point;

        mu_swprintf(Text, I18N::Game::SFruitStatDPointsHaveBeenS, I18N::Game::Lookup(index), point,
                    I18N::Game::Decrease);
        SEASON3B::CreateOkMessageBox(Text);
    }
}

void ReceiveUseStateItem(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_USE_STAT_FRUIT)ReceiveBuffer;

    BYTE result = Data->result;
    BYTE fruit  = Data->btFruitType;
    WORD point  = Data->btStatValue;

    wchar_t strText[MAX_GLOBAL_TEXT_STRING];

    if (fruit <= 4 && (result == 0 || result == 3 || result == 6))
        ControllerCue(Cue::ItemConsumed);
    switch (result)
    {
        case 0x00:
            ApplyFruitStatGain(fruit, point);
            break;

        case 0x01:
            SEASON3B::CreateOkMessageBox(I18N::Game::StatCreationFailedFromFruitCombination);
            break;

        case 0x02: {
            mu_swprintf(strText, I18N::Game::ThisStatCannotBeSAnymore, I18N::Game::Create);
            SEASON3B::CreateOkMessageBox(strText);
        }
        break;
        case 0x03:
            ApplyFruitStatLoss(fruit, point);
            break;

        case 0x04:
            SEASON3B::CreateOkMessageBox(I18N::Game::FruitDecreaseIsFailed);
            break;

        case 0x05: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::ThisStatCannotBeSAnymore, I18N::Game::Decrease);
            SEASON3B::CreateOkMessageBox(strText);
        }
        break;
        case 0x06:
            ApplyFruitBonusIncrease(fruit, point);
            break;

        case 0x07:
            SEASON3B::CreateOkMessageBox(I18N::Game::FruitDecreaseIsFailed);
            break;
        case 0x08:
            wchar_t Text[MAX_GLOBAL_TEXT_STRING];
            mu_swprintf(Text, I18N::Game::ThisStatCannotBeSAnymore, I18N::Game::Decrease);
            SEASON3B::CreateOkMessageBox(Text);
            break;
        case 0x10: {
            SEASON3B::CreateOkMessageBox(I18N::Game::ToDecreaseTheFruitWeaponsArmorsAndOthersMustBeRemoved);
        }
        break;

        case 0x21:
            SEASON3B::CreateOkMessageBox(I18N::Game::ImpossibleSinceTheUsableFruitPointsAreAtMaximum);
            break;

        case 0x25:
            SEASON3B::CreateOkMessageBox(I18N::Game::ImpossibleSinceTheUsableFruitPointsAreAtMaximum);
            break;

        case 0x26:
            SEASON3B::CreateOkMessageBox(I18N::Game::CannotBeDecreasedUnderTheDefaultStatValue);
            break;
    }

    EnableUse = 0;
}

void ReceivePetCommand(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_PET_COMMAND)ReceiveBuffer;
    WORD Key  = ((WORD)(Data->m_byKeyH) << 8) + Data->m_byKeyL;

    giPetManager::SetPetCommand(Hero, Key, Data->m_byCommand);
}

void ReceivePetAttack(const BYTE* ReceiveBuffer, int Size)
{
    if (Size < static_cast<int>(sizeof(PRECEIVE_PET_ATTACK)))
        return;
    auto Data  = (LPPRECEIVE_PET_ATTACK)ReceiveBuffer;
    WORD Key   = ((WORD)(Data->m_byKeyH) << 8) + Data->m_byKeyL;
    int  index = FindCharacterIndex(Key);
    if (index < 0 || index >= MAX_CHARACTERS_CLIENT)
    {
        return;
    }
    CHARACTER* sc = &CharactersClient[index];

    Key = ((WORD)(Data->m_byTKeyH) << 8) + Data->m_byTKeyL;

    if (sc == Hero && Data->m_byPetType == PET_TYPE_DARK_SPIRIT && Data->m_bySkillType <= 1)
    {
        if (auto* state = HeroCombatFeedback())
        {
            const auto now = SDL_GetTicks();
            PlayCombatPhrase(state->PetAttack(Key, Data->m_bySkillType == 1, now), now);
        }
    }
    giPetManager::SetAttack(sc, Key, Data->m_bySkillType);
}

void ReceivePetInfo(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_PET_INFO)ReceiveBuffer;

    PET_INFO Petinfo;
    ZeroMemory(&Petinfo, sizeof(PET_INFO));

    Petinfo.m_dwPetType = Data->m_byPetType;
    Petinfo.m_wLevel    = Data->m_byLevel;
    Petinfo.m_wLife     = Data->m_byLife;
    Petinfo.m_dwExp1    = Data->m_iExp;

    giPetManager::SetPetInfo(Data->m_byInvType, Data->m_byPos, &Petinfo);
}

#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM

// (0xD2)(0x01)
bool ReceiveIGS_CashPoint(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_CASHSHOP_CASHPOINT_ANS)pReceiveBuffer;
    g_InGameShopSystem->SetTotalCash((double)Data->dTotalCash);
    g_InGameShopSystem->SetTotalPoint((double)Data->dTotalPoint);
    g_InGameShopSystem->SetCashCreditCard((double)Data->dCashCredit);
    g_InGameShopSystem->SetCashPrepaid((double)Data->dCashPrepaid);
    g_InGameShopSystem->SetTotalMileage((double)Data->dTotalMileage);
    return true;
}

// (0xD2)(0x02)
bool ReceiveIGS_ShopOpenResult(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_CASHSHOP_SHOPOPEN_ANS)pReceiveBuffer;

    g_InGameShopSystem->SetIsRequestShopOpenning(false);

    if ((BYTE)Data->byShopOpenResult == 0)
    {
        return false;
    }

    if (GameConfig::GetInstance().IsSoloBalanceEnabled() && !g_InGameShopSystem->IsSoloCatalogReady())
        return false;

    SocketClient->ToGameServer()->SendCashShopPointInfoRequest();
    char szCode = g_pInGameShop->GetCurrentStorageCode();
    SocketClient->ToGameServer()->SendCashShopStorageListRequest(1, szCode);

    g_pNewUISystem->Show(SEASON3B::INTERFACE_INGAMESHOP);

    return true;
}

// (0xD2)(0x03)
bool ReceiveIGS_BuyItem(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_CASHSHOP_BUYITEM_ANS)pReceiveBuffer;

    PublishHaptic((BYTE)Data->byResultCode == 0 ? Core::Haptics::HapticEvent::PurchaseSucceeded
                                                : Core::Haptics::HapticEvent::OperationFailed);

    auto showIgsMsg = [](const wchar_t* title, const wchar_t* text) {
        CMsgBoxIGSCommon* pMsgBox = nullptr;
        CreateMessageBox(MSGBOX_LAYOUT_CLASS(CMsgBoxIGSCommonLayout), &pMsgBox);
        if (pMsgBox)
        {
            pMsgBox->Initialize(title, text);
        }
    };

    switch ((BYTE)Data->byResultCode)
    {
        case static_cast<BYTE>(-2):
            showIgsMsg(I18N::Game::PurchaseFailed, I18N::Game::DatabaseAccessFailed);
            break;
        case static_cast<BYTE>(-1):
            showIgsMsg(I18N::Game::PurchaseFailed, I18N::Game::ADatabaseErrorHasOccurred);
            break;
        case 0: {
            showIgsMsg(I18N::Game::PurchaseCompleted, I18N::Game::YourPurchaseHasBeenMade);

            SocketClient->ToGameServer()->SendCashShopPointInfoRequest();

            char szCode = g_pInGameShop->GetCurrentStorageCode();
            SocketClient->ToGameServer()->SendCashShopStorageListRequest(1, szCode);
        }
        break;
        case 1:
            showIgsMsg(I18N::Game::PurchaseFailed, I18N::Game::YouDoNotHaveEnoughWCoinOrPoints);
            break;
        case 2:
            showIgsMsg(I18N::Game::PurchaseFailed, I18N::Game::YouDoNotHaveEnoughSpaceInStorage);
            break;
        case 3:
            showIgsMsg(I18N::Game::PurchaseFailed, I18N::Game::ThisItemHasSoldOut);
            break;
        case 4:
            showIgsMsg(I18N::Game::PurchaseFailed, I18N::Game::ThisItemIsNotCurrentlyAvailable);
            break;
        case 5:
            showIgsMsg(I18N::Game::PurchaseFailed, I18N::Game::ThisItemIsNoLongerAvailable);
            break;
        case 6:
            showIgsMsg(I18N::Game::PurchaseFailed, I18N::Game::ThisItemCannotBeBought);
            break;
        case 7:
            showIgsMsg(I18N::Game::PurchaseFailed, I18N::Game::EventItemsCannotBeBought);
            break;
        case 8:
            showIgsMsg(I18N::Game::PurchaseFailed,
                       I18N::Game::YouVeExceededTheMaximumNumberOfTimesYouCanPurchaseEventItems);
            break;
        case 9:
            showIgsMsg(I18N::Game::PurchaseFailed,
                       I18N::Game::YouHaveSelectedAnIncorrectWCoinTypePleaseSelectAgain);
            break;
        default:
            showIgsMsg(I18N::Game::Error2, I18N::Game::UnknownError);
            break;
    }

    return true;
}

//----------------------------------------------------------------------------
// (0xD2)(0x04)
bool ReceiveIGS_SendItemGift(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_CASHSHOP_GIFTSEND_ANS)pReceiveBuffer;
    PublishHaptic((BYTE)Data->byResultCode == 0 ? Core::Haptics::HapticEvent::TransactionSucceeded
                                                : Core::Haptics::HapticEvent::OperationFailed);

    auto showIgsMsg = [](const wchar_t* title, const wchar_t* text) {
        CMsgBoxIGSCommon* pMsgBox = nullptr;
        CreateMessageBox(MSGBOX_LAYOUT_CLASS(CMsgBoxIGSCommonLayout), &pMsgBox);
        if (pMsgBox)
        {
            pMsgBox->Initialize(title, text);
        }
    };

    switch ((BYTE)Data->byResultCode)
    {
        case static_cast<BYTE>(-2):
            showIgsMsg(I18N::Game::GiftDeliveryFailed, I18N::Game::DatabaseAccessFailed);
            break;
        case static_cast<BYTE>(-1):
            showIgsMsg(I18N::Game::GiftDeliveryFailed, I18N::Game::ADatabaseErrorHasOccurred);
            break;
        case 0: {
            showIgsMsg(I18N::Game::GiftDelivered, I18N::Game::YourGiftHasBeenDelivered);

            SocketClient->ToGameServer()->SendCashShopPointInfoRequest();
        }
        break;
        case 1:
            showIgsMsg(I18N::Game::GiftDeliveryFailed, I18N::Game::YouDoNotHaveEnoughCash);
            break;
        case 2:
            showIgsMsg(I18N::Game::GiftDeliveryFailed, I18N::Game::TheRecipientSStorageIsFull);
            break;
        case 3:
            showIgsMsg(I18N::Game::GiftDeliveryFailed, I18N::Game::CannotFindTheRecipient);
            break;
        case 4:
            showIgsMsg(I18N::Game::GiftDeliveryFailed, I18N::Game::ThisItemHasSoldOut);
            break;
        case 5:
            showIgsMsg(I18N::Game::GiftDeliveryFailed, I18N::Game::ThisItemIsNoLongerAvailable);
            break;
        case 6:
            showIgsMsg(I18N::Game::Error2, I18N::Game::ThisItemIsNoLongerAvailable);
            break;
        case 7:
            showIgsMsg(I18N::Game::GiftDeliveryFailed, I18N::Game::ThisItemCannotBeSentAsAGift);
            break;
        case 8:
            showIgsMsg(I18N::Game::GiftDeliveryFailed, I18N::Game::ThisEventItemCannotBeSentAsAGift);
            break;
        case 9:
            showIgsMsg(I18N::Game::GiftDeliveryFailed,
                       I18N::Game::YouVeExceededTheNumberOfEventItemGiftsAllowed);
            break;
        case 10:
            showIgsMsg(I18N::Game::GiftDeliveryFailed,
                       I18N::Game::YouHaveSelectedAnIncorrectWCoinTypePleaseSelectAgain);
            break;
        case 20:
            showIgsMsg(I18N::Game::GiftDeliveryFailed, I18N::Game::IDDoesNotExist);
            break;
        default:
            showIgsMsg(I18N::Game::Error2, I18N::Game::UnknownError);
            break;
    }

    return true;
}

// (0xD2)(0x06)
bool ReceiveIGS_StorageItemListCount(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_CASHSHOP_STORAGECOUNT)pReceiveBuffer;
    g_pInGameShop->InitStorage((int)Data->wTotalItemCount, (int)Data->wCurrentItemCount, (int)Data->wTotalPage,
                               (int)Data->wPageIndex);
    return true;
}

// (0xD2)(0x0D)
bool ReceiveIGS_StorageItemList(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_CASHSHOP_STORAGELIST)pReceiveBuffer;

#ifdef KJH_MOD_SHOP_SCRIPT_DOWNLOAD
    if (g_InGameShopSystem->IsShopOpen() == false)
        return false;
#endif  // KJH_MOD_SHOP_SCRIPT_DOWNLOAD

    g_pInGameShop->AddStorageItem((int)Data->lStorageIndex, (int)Data->lItemSeq, (int)Data->lStorageGroupCode,
                                  (int)Data->lProductSeq, (int)Data->lPriceSeq, (int)Data->dCashPoint,
                                  (char)Data->chItemType);
    return true;
}

// (0xD2)(0x0E)
bool ReceiveIGS_StorageGiftItemList(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_CASHSHOP_GIFTSTORAGELIST)pReceiveBuffer;

#ifdef KJH_MOD_SHOP_SCRIPT_DOWNLOAD
    if (g_InGameShopSystem->IsShopOpen() == false)
        return false;
#endif  // KJH_MOD_SHOP_SCRIPT_DOWNLOAD

    wchar_t szID[MAX_USERNAME_SIZE + 1]{};
    wchar_t szMessage[MAX_GIFT_MESSAGE_SIZE + 1]{};
    CMultiLanguage::ConvertFromUtf8(szID, Data->chSendUserName, MAX_USERNAME_SIZE);
    CMultiLanguage::ConvertFromUtf8(szMessage, Data->chMessage, MAX_GIFT_MESSAGE_SIZE);

    g_pInGameShop->AddStorageItem((int)Data->lStorageIndex, (int)Data->lItemSeq, (int)Data->lStorageGroupCode,
                                  (int)Data->lProductSeq, (int)Data->lPriceSeq, (int)Data->dCashPoint,
                                  (char)Data->chItemType, szID, szMessage);
    return true;
}

//----------------------------------------------------------------------------
// (0xD2)(0x07)
bool ReceiveIGS_SendCashGift(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_CASHSHOP_CASHSEND_ANS)pReceiveBuffer;
    PublishHaptic((BYTE)Data->byResultCode == 0 ? Core::Haptics::HapticEvent::TransactionSucceeded
                                                : Core::Haptics::HapticEvent::OperationFailed);
    return true;
}

//----------------------------------------------------------------------------
// (0xD2)(0x08)
bool ReceiveIGS_PossibleBuy(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_CASHSHOP_ITEMBUY_CONFIRM_ANS)pReceiveBuffer;
    return true;
}

// (0xD2)(0x09)
bool ReceiveIGS_LeftCountItem(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_CASHSHOP_ITEMBUY_LEFT_COUNT_ANS)pReceiveBuffer;
    return true;
}

// (0xD2)(0x0B)
bool ReceiveIGS_UseStorageItem(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_CASHSHOP_STORAGE_ITEM_USE_ANS)pReceiveBuffer;
    auto cue = Cue::OperationFailed;
    if (static_cast<BYTE>(Data->byResult) == 0)
    {
        cue = Cue::TransactionSucceeded;
        if constexpr (MU_PLATFORM_DESKTOP)
            cue = Cue::ItemConsumed;
    }
    PublishHaptic(cue);

    auto showIgsMsg = [](const wchar_t* title, const wchar_t* text) {
        CMsgBoxIGSCommon* pMsgBox = nullptr;
        CreateMessageBox(MSGBOX_LAYOUT_CLASS(CMsgBoxIGSCommonLayout), &pMsgBox);
        if (pMsgBox)
        {
            pMsgBox->Initialize(title, text);
        }
    };

    switch ((BYTE)Data->byResult)
    {
        case static_cast<BYTE>(-2):
            showIgsMsg(I18N::Game::FailedToUse, I18N::Game::ADatabaseAccessErrorHasOccurred);
            break;
        case static_cast<BYTE>(-1):
            showIgsMsg(I18N::Game::FailedToUse, I18N::Game::ThereHasBeenAnError);
            break;
        case 0: {
            showIgsMsg(I18N::Game::ItemUsed, I18N::Game::TheItemHasBeenUsed);

            g_pInGameShop->UpdateStorageItemList();
        }
        break;
        case 1:
            showIgsMsg(I18N::Game::FailedToUse, I18N::Game::UseStorageDoesNotExist);
            break;
        case 2:
            showIgsMsg(I18N::Game::FailedToUse, I18N::Game::YouCanReceiveThisItemOnlyFromAPCCafe);
            break;
        case 3:
            showIgsMsg(I18N::Game::FailedToUse, I18N::Game::AnActiveColorPlanExistsInTheSelectedPeriod);
            break;
        case 4:
            showIgsMsg(I18N::Game::FailedToUse,
                       I18N::Game::AnActivePersonalFixedPlanExistsInTheSelectedPeriod);
            break;
        case 21:
            showIgsMsg(I18N::Game::FailedToUse, I18N::Game::NotEnoughSpacePleaseCheckFreeSpaceInYourInventory);
            break;
        case 22:
            showIgsMsg(I18N::Game::FailedToUse, I18N::Game::CannotUseTheSelectedItem);
            break;
#ifdef LEM_FIX_SERVERMSG_SEALITEM
        case 24:
            showIgsMsg(I18N::Game::FailedToUse,
                       I18N::Game::ThisItemCannotBeUsedAlongWithAnItemThatSAlreadyInUse);
            break;
#endif  // LEM_FIX_SERVERMSG_SEALITEM
        default:
            showIgsMsg(I18N::Game::Error2, I18N::Game::UnknownError);
            break;
    }
    return true;
}

// (0xD2)(0x0C)
bool ReceiveIGS_UpdateScript(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_CASHSHOP_VERSION_UPDATE)pReceiveBuffer;

#ifdef KJH_MOD_SHOP_SCRIPT_DOWNLOAD
    g_InGameShopSystem->SetScriptVersion(Data->wSaleZone, Data->wYear, Data->wYearIdentify);
    g_InGameShopSystem->ShopOpenUnLock();
#else   // KJH_MOD_SHOP_SCRIPT_DOWNLOAD
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_INGAMESHOP) == true)
    {
        SendRequestIGS_CashShopOpen(1);
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_INGAMESHOP);
    }

    g_InGameShopSystem->Release();

    g_InGameShopSystem->SetScriptVersion(Data->wSaleZone, Data->wYear, Data->wYearIdentify);

    if (g_InGameShopSystem->ScriptDownload() == false)
    {
        return false;
    }

    g_InGameShopSystem->Initalize();
    g_pInGameShop->InitZoneBtn();
#endif  // KJH_MOD_SHOP_SCRIPT_DOWNLOAD

    return true;
}

// (0xD2)(0x13)
bool ReceiveIGS_EventItemlistCnt(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_CASHSHOP_EVENTITEM_COUNT)pReceiveBuffer;

    g_InGameShopSystem->InitEventPackage((int)Data->wEventItemListCount);

    return true;
}

//(0xD2)(0x14)
bool ReceiveIGS_EventItemlist(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_CASHSHOP_EVENTITEM_LIST)pReceiveBuffer;
    g_InGameShopSystem->InsertEventPackage((int*)Data->lPackageSeq);
    return true;
}

// (0xD2)(0x15)
bool ReceiveIGS_UpdateBanner(const BYTE* pReceiveBuffer)
{
    [[maybe_unused]] auto Data = (LPPMSG_CASHSHOP_BANNER_UPDATE)pReceiveBuffer;

#ifdef KJH_MOD_SHOP_SCRIPT_DOWNLOAD
    g_InGameShopSystem->SetBannerVersion(Data->wBannerZone, Data->wYear, Data->wYearIdentify);
#else  // KJH_MOD_SHOP_SCRIPT_DOWNLOAD
    if (g_InGameShopSystem->IsShopOpen() == false)
        return false;

#ifdef _DEBUG
    g_InGameShopSystem->SetBannerVersion(583, 0, 0);
#else   // _DEBUG
    g_InGameShopSystem->SetBannerVersion(Data->wBannerZone, Data->wYear, Data->wYearIdentify);
#endif  // _DEBUG

    if (g_InGameShopSystem->BannerDownload() == false)
    {
        return false;
    }

    g_pInGameShop->InitBanner(g_InGameShopSystem->GetBannerFileName(), g_InGameShopSystem->GetBannerURL());
#endif  // KJH_MOD_SHOP_SCRIPT_DOWNLOAD

    return true;
}

#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM

#ifdef PBG_ADD_SECRETBUFF
bool ReceiveFatigueTime(const BYTE* pReceiveBuffer)
{
    LPPMSG_FATIGUEPERCENTAGE Data = (LPPMSG_FATIGUEPERCENTAGE)pReceiveBuffer;

    if (g_FatigueTimeSystem->SetFatiguePercentage(Data->btFatiguePercentage))
    {
        g_FatigueTimeSystem->SetIsFatigueSystem(true);
#ifdef PBG_MOD_STAMINA_UI
        g_pNewUIStamina->SetCaution(Data->btFatiguePercentage);
#endif  //PBG_MOD_STAMINA_UI
        return true;
    }
    else
        return false;

    return false;
}
#endif  //PBG_ADD_SECRETBUFF

#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
bool ReceiveEquippingInventoryItem(const BYTE* pReceiveBuffer)
{
    LPPMSG_ANS_INVENTORY_EQUIPMENT_ITEM Data = (LPPMSG_ANS_INVENTORY_EQUIPMENT_ITEM)pReceiveBuffer;

    int iResult  = (int)Data->btResult;
    int iItemPos = (int)Data->btItemPos;

    if (!(iResult == 254 || iResult == 255))
        return false;

    if (iItemPos < MAX_EQUIPMENT || iItemPos >= MAX_INVENTORY)
        return false;

    ITEM* pItem = g_pMyInventory->FindItem(iItemPos);
    if (pItem == nullptr)
        return false;
    pItem->Durability = iResult;

#ifdef CONSOLE_DEBUG
    g_ConsoleDebug->Write(MCD_RECEIVE, L"[0xBF][0x20]  [ReceiveEquippingInventoryItem]");
#endif  // CONSOLE_DEBUG

    return true;
}
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY

#ifdef KJH_ADD_PERIOD_ITEM_SYSTEM

bool ReceivePeriodItemListCount(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_PERIODITEMEX_ITEMCOUNT)pReceiveBuffer;
    return true;
}

bool ReceivePeriodItemList(const BYTE* pReceiveBuffer)
{
    auto Data = (LPPMSG_PERIODITEMEX_ITEMLIST)pReceiveBuffer;

    if (Data->wItemSlotIndex < MAX_EQUIPMENT_INDEX)
    {
        CharacterMachine->Equipment[Data->wItemSlotIndex].lExpireTime = (long)Data->lExpireDate;
    }
    else
    {
        ITEM* pItem = g_pMyInventory->FindItem(Data->wItemSlotIndex);

        if (pItem == nullptr)
            return false;

        pItem->lExpireTime = (long)Data->lExpireDate;
    }

    return true;
}
#endif  // KJH_ADD_PERIOD_ITEM_SYSTEM
