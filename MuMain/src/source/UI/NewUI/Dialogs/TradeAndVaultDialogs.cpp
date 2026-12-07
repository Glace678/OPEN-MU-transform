// Purpose: Trade And Vault Dialogs behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
#include "stdafx.h"
#include "Core/Platform/GameTextDC.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "Data/GameConfig/GameConfig.h"
#include "Audio/DSPlaySound.h"
#include "UI/Legacy/UIControls.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "I18N/All.h"

#include "GameLogic/Items/CComGem.h"
#include "GameLogic/Combat/DuelMgr.h"
#include "GameLogic/Events/MatchEvent.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "GameLogic/Items/MixMgr.h"
#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "GameLogic/NPCs/npcBreeder.h"
#include "Engine/Object/ZzzOpenData.h"
#include "GameLogic/Items/InventoryUtils.h"
#include "UI/NewUI/NewUISystem.h"

extern int  DeleteIndex;
extern int  AppointStatus;
extern bool LogOut;

extern char AppointType;

#define SUBGUILDMASTER 64
#define BATTLEMASTER   32

using namespace SEASON3B;


bool SEASON3B::CTradeZenMsgBoxLayout::SetLayout()
{
    CNewUITextInputMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL, INPUTBOX_TYPE_NUMBER, INPUTBOX_WIDTH, INPUTBOX_HEIGHT,
                                 INPUTBOX_TEXTLIMIT))
        return false;

    pMsgBox->SetInputBoxOption(UIOPTION_NUMBERONLY | UIOPTION_PAINTBACK);
    pMsgBox->AddMsg(I18N::Game::EnterTheAmountOfZenYouWouldLikeToTrade);
    pMsgBox->AddCallbackFunc(CTradeZenMsgBoxLayout::ReturnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CTradeZenMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CTradeZenMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);

    pMsgBox->AddCallbackFunc(CTradeZenMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CTradeZenMsgBoxLayout::ProcessOk(class CNewUIMessageBoxBase* pOwner)
{
    auto*   pMsgBox                  = dynamic_cast<CNewUITextInputMsgBox*>(pOwner);
    wchar_t strText[MAX_TEXT_LENGTH] = {
        0,
    };
    pMsgBox->GetInputBoxText(strText);
    if (wcslen(strText) == 0)
        return CALLBACK_CONTINUE;

    int iInputZen = _wtoi(strText);
    if (iInputZen == 0)
        return CALLBACK_CONTINUE;

    g_pTrade->SendRequestMyGoldInput(iInputZen);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CTradeZenMsgBoxLayout::ReturnDown(class CNewUIMessageBoxBase* pOwner,
                                                            const leaf::xstreambuf&     xParam)
{
    return ProcessOk(pOwner);
}

CALLBACK_RESULT SEASON3B::CTradeZenMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                           const leaf::xstreambuf&     xParam)
{
    return ProcessOk(pOwner);
}

CALLBACK_RESULT SEASON3B::CTradeZenMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                               const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CZenReceiptMsgBoxLayout::SetLayout()
{
    CNewUITextInputMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL, INPUTBOX_TYPE_NUMBER, INPUTBOX_WIDTH, INPUTBOX_HEIGHT,
                                 INPUTBOX_TEXTLIMIT))
        return false;

    pMsgBox->SetInputBoxOption(UIOPTION_NUMBERONLY | UIOPTION_PAINTBACK);
    pMsgBox->AddMsg(I18N::Game::EnterTheAmountOfZenYouWouldLikeToDeposit);
    pMsgBox->AddCallbackFunc(CZenReceiptMsgBoxLayout::ReturnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CZenReceiptMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CZenReceiptMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);

    pMsgBox->AddCallbackFunc(CZenReceiptMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CZenReceiptMsgBoxLayout::ReturnDown(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    return ProcessOk(pOwner, xParam);
}

CALLBACK_RESULT SEASON3B::CZenReceiptMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    return ProcessOk(pOwner, xParam);
}

CALLBACK_RESULT SEASON3B::CZenReceiptMsgBoxLayout::ProcessOk(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    auto*   pMsgBox                  = dynamic_cast<CNewUITextInputMsgBox*>(pOwner);
    wchar_t strText[MAX_TEXT_LENGTH] = {
        0,
    };
    pMsgBox->GetInputBoxText(strText);
    if (wcslen(strText) == 0)
    {
        return CALLBACK_CONTINUE;
    }

    int iInputZen = _wtoi(strText);
    if (iInputZen == 0)
    {
        return CALLBACK_CONTINUE;
    }

    if (iInputZen <= (int)CharacterMachine->Gold)
    {
        SocketClient->ToGameServer()->SendVaultMoveMoneyRequest(VaultMoneyMoveDirection::InventoryToVault, iInputZen);
    }
    else
    {
        SEASON3B::CreateOkMessageBox(I18N::Game::YouAreShortOfZen);
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CZenReceiptMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                 const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CZenPaymentMsgBoxLayout::SetLayout()
{
    CNewUITextInputMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL, INPUTBOX_TYPE_NUMBER, INPUTBOX_WIDTH, INPUTBOX_HEIGHT,
                                 INPUTBOX_TEXTLIMIT))
        return false;

    pMsgBox->SetInputBoxOption(UIOPTION_NUMBERONLY | UIOPTION_PAINTBACK);
    pMsgBox->AddMsg(I18N::Game::EnterTheAmountOfZenYouWouldLikeToWithdraw);
    pMsgBox->AddCallbackFunc(CZenPaymentMsgBoxLayout::ReturnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CZenPaymentMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CZenPaymentMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);

    pMsgBox->AddCallbackFunc(CZenPaymentMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CZenPaymentMsgBoxLayout::ReturnDown(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    return ProcessOk(pOwner, xParam);
}

CALLBACK_RESULT SEASON3B::CZenPaymentMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    return ProcessOk(pOwner, xParam);
}

CALLBACK_RESULT SEASON3B::CZenPaymentMsgBoxLayout::ProcessOk(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    auto*   pMsgBox                  = dynamic_cast<CNewUITextInputMsgBox*>(pOwner);
    wchar_t strText[MAX_TEXT_LENGTH] = {
        0,
    };
    pMsgBox->GetInputBoxText(strText);
    if (wcslen(strText) == 0)
    {
        return CALLBACK_CONTINUE;
    }

    int iInputZen = _wtoi(strText);
    if (iInputZen <= 0)
    {
        return CALLBACK_CONTINUE;
    }

    if (static_cast<int64_t>(iInputZen) <= static_cast<int64_t>(CharacterMachine->StorageGold) &&
        static_cast<int64_t>(CharacterMachine->Gold) + static_cast<int64_t>(iInputZen) <= 2000000000LL)
    {
        if (!g_pStorageInventory->IsStorageLocked() || g_pStorageInventory->IsCorrectPassword())
        {
            SocketClient->ToGameServer()->SendVaultMoveMoneyRequest(VaultMoneyMoveDirection::VaultToInventory,
                                                                    iInputZen);
        }
        else
        {
            g_pStorageInventory->SetBackupTakeZen(iInputZen);
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CPasswordKeyPadMsgBoxLayout));
        }
    }
    else if (static_cast<int64_t>(CharacterMachine->Gold) + static_cast<int64_t>(iInputZen) > 2000000000LL)
    {
    }
    else
    {
        SEASON3B::CreateOkMessageBox(I18N::Game::YouAreShortOfZen);
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CZenPaymentMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                 const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CPersonalShopItemValueMsgBoxLayout::SetLayout()
{
    CNewUITextInputMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL, INPUTBOX_TYPE_NUMBER, INPUTBOX_WIDTH, INPUTBOX_HEIGHT,
                                 INPUTBOX_TEXTLIMIT))
        return false;

    pMsgBox->SetInputBoxOption(UIOPTION_NUMBERONLY | UIOPTION_PAINTBACK);
    pMsgBox->AddMsg(I18N::Game::EnterSellingPrice);
    pMsgBox->AddCallbackFunc(CPersonalShopItemValueMsgBoxLayout::ReturnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CPersonalShopItemValueMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CPersonalShopItemValueMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);

    pMsgBox->AddCallbackFunc(CPersonalShopItemValueMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

namespace
{
void ApplyPersonalShopPrice(int iInputZen)
{
    if (g_pMyShopInventory->IsEnablePersonalShop() == true)
    {
        SocketClient->ToGameServer()->SendPlayerShopClose();
    }

    CNewUIPickedItem* pPickedItem = CNewUIInventoryCtrl::GetPickedItem();

    int iSourceIndex = -1, iTargetIndex = -1;
    int shopWndType = 0;

    if (pPickedItem)
    {
        ITEM* pItemObj = pPickedItem->GetItem();
        iSourceIndex   = pPickedItem->GetSourceLinealPos();
        iTargetIndex   = g_pMyShopInventory->GetTargetIndex();

        if (pPickedItem->GetOwnerInventory() == g_pMyInventory->GetInventoryCtrl())
        {
            SocketClient->ToGameServer()->SendPlayerShopSetItemPrice(iSourceIndex, iInputZen);

            SendRequestEquipmentItem(STORAGE_TYPE::INVENTORY, iSourceIndex, pItemObj, STORAGE_TYPE::MYSHOP,
                                     iTargetIndex);
        }
        else if (pPickedItem->GetOwnerInventory() == nullptr)
        {
            SocketClient->ToGameServer()->SendPlayerShopSetItemPrice(iSourceIndex, iInputZen);

            SendRequestEquipmentItem(STORAGE_TYPE::INVENTORY, iSourceIndex, pItemObj, STORAGE_TYPE::MYSHOP,
                                     iTargetIndex);
        }
        else if (pPickedItem->GetOwnerInventory() == g_pMyShopInventory->GetInventoryCtrl())
        {
            SocketClient->ToGameServer()->SendPlayerShopSetItemPrice(iSourceIndex, iInputZen);

            SendRequestEquipmentItem(STORAGE_TYPE::MYSHOP, iSourceIndex, pItemObj, STORAGE_TYPE::MYSHOP,
                                     iTargetIndex);
        }

        AddPersonalItemPrice(iTargetIndex, iInputZen, g_IsPurchaseShop);
    }
    else
    {
        iSourceIndex = g_pMyShopInventory->GetSourceIndex();
        SocketClient->ToGameServer()->SendPlayerShopSetItemPrice(iSourceIndex, iInputZen);
        AddPersonalItemPrice(iSourceIndex, iInputZen, g_IsPurchaseShop);
    }
}
}
CALLBACK_RESULT SEASON3B::CPersonalShopItemValueMsgBoxLayout::ProcessOk(class CNewUIMessageBoxBase* pOwner,
                                                                        const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUITextInputMsgBox*>(pOwner);
    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }

    wchar_t strText[MAX_TEXT_LENGTH] = {
        0,
    };

    pMsgBox->GetInputBoxText(strText);

    if (wcslen(strText) == 0)
    {
        return CALLBACK_CONTINUE;
    }

    int iInputZen = _wtoi(strText);
    if (iInputZen == 0)
    {
        return CALLBACK_CONTINUE;
    }

    CNewUIPickedItem* pPickedItem = CNewUIInventoryCtrl::GetPickedItem();
    ITEM*             pItem       = NULL;
    if (pPickedItem)
    {
        pItem = pPickedItem->GetItem();
    }
    else
    {
        int iSourceIndex = g_pMyShopInventory->GetSourceIndex();
        pItem            = g_pMyShopInventory->FindItem(iSourceIndex);
    }

    bool bResult = false;
    if (pItem)
    {
        DWORD dwItemValue = ItemValue(pItem, 2);

        if (iInputZen < (int)dwItemValue)
        {
            bResult = true;
        }
    }

    if (bResult == true)
    {
        SEASON3B::CNewUI3DItemCommonMsgBox* lpMsgBox = NULL;

        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CPersonalShopItemValueCheckMsgBoxLayout), &lpMsgBox);
        if (lpMsgBox)
        {
            wchar_t strText2[MAX_TEXT_LENGTH] = {
                0,
            };
            swprintf_s(strText2, _countof(strText2), I18N::Game::SellingPriceSZen, strText);
            lpMsgBox->AddMsg(strText2, RGBA(255, 0, 0, 255), MSGBOX_FONT_BOLD);
            lpMsgBox->AddMsg(I18N::Game::DoYouWantToSellItemAtThisPrice);
            lpMsgBox->SetItemValue(iInputZen);
        }
    }
    else
    {
        ApplyPersonalShopPrice(iInputZen);
    }

    g_pMyShopInventory->SetInputValueTextBox(false);
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CPersonalShopItemValueMsgBoxLayout::ReturnDown(class CNewUIMessageBoxBase* pOwner,
                                                                         const leaf::xstreambuf&     xParam)
{
    return ProcessOk(pOwner, xParam);
}

CALLBACK_RESULT SEASON3B::CPersonalShopItemValueMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                        const leaf::xstreambuf&     xParam)
{
    return ProcessOk(pOwner, xParam);
}

CALLBACK_RESULT SEASON3B::CPersonalShopItemValueMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                            const leaf::xstreambuf&     xParam)
{
    SEASON3B::CNewUIInventoryCtrl::BackupPickedItem();
    g_pMyShopInventory->SetInputValueTextBox(false);
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    return CALLBACK_BREAK;
}

bool SEASON3B::CPersonalShopNameMsgBoxLayout::SetLayout()
{
    CNewUITextInputMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false ==
        pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL, INPUTBOX_TYPE_TEXT, INPUT_WIDTH, INPUT_HEIGHT, INPUT_TEXTLIMIT))
        return false;

    pMsgBox->SetInputBoxOption(UIOPTION_PAINTBACK);
    pMsgBox->AddMsg(I18N::Game::EnterStoreName);
    pMsgBox->AddCallbackFunc(CPersonalShopNameMsgBoxLayout::ReturnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CPersonalShopNameMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CPersonalShopNameMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);

    pMsgBox->AddCallbackFunc(CPersonalShopNameMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CPersonalShopNameMsgBoxLayout::ProcessOk(class CNewUIMessageBoxBase* pOwner,
                                                                   const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUITextInputMsgBox*>(pOwner);
    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }
    wchar_t strText[MAX_TEXT_LENGTH] = {
        0,
    };
    pMsgBox->GetInputBoxText(strText);
    if (wcslen(strText) == 0)
    {
        return CALLBACK_CONTINUE;
    }

    if (IsCorrectShopTitle(strText))
    {
        wcscpy(g_szPersonalShopTitle, strText);
    }
    else
    {
        g_pSystemLogBox->AddText(I18N::Game::WrongStoreName, SEASON3B::TYPE_SYSTEM_MESSAGE);
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CPersonalShopNameMsgBoxLayout::ReturnDown(class CNewUIMessageBoxBase* pOwner,
                                                                    const leaf::xstreambuf&     xParam)
{
    return ProcessOk(pOwner, xParam);
}

CALLBACK_RESULT SEASON3B::CPersonalShopNameMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                   const leaf::xstreambuf&     xParam)
{
    return ProcessOk(pOwner, xParam);
}

CALLBACK_RESULT SEASON3B::CPersonalShopNameMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                       const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CCastleWithdrawMsgBoxLayout::SetLayout()
{
    CNewUITextInputMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL, INPUTBOX_TYPE_NUMBER, INPUTBOX_WIDTH, INPUTBOX_HEIGHT,
                                 INPUTBOX_TEXTLIMIT))
        return false;

    pMsgBox->SetInputBoxOption(UIOPTION_NUMBERONLY | UIOPTION_PAINTBACK);

    pMsgBox->AddMsg(I18N::Game::EnterTheWithdrawalAmount);
    pMsgBox->AddMsg(I18N::Game::Maximum15000000Zen);

    pMsgBox->AddCallbackFunc(CCastleWithdrawMsgBoxLayout::ReturnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CCastleWithdrawMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CCastleWithdrawMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);

    pMsgBox->AddCallbackFunc(CCastleWithdrawMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CCastleWithdrawMsgBoxLayout::ReturnDown(class CNewUIMessageBoxBase* pOwner,
                                                                  const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUITextInputMsgBox*>(pOwner);
    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }
    wchar_t strText[MAX_TEXT_LENGTH] = {
        0,
    };
    pMsgBox->GetInputBoxText(strText);
    if (wcslen(strText) == 0)
    {
        return CALLBACK_CONTINUE;
    }

    DWORD dwInputZen = _wtoi(strText);
    if (dwInputZen == 0)
    {
        return CALLBACK_CONTINUE;
    }

    g_SenatusInfo.DoWithdrawAction(dwInputZen);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CCastleWithdrawMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                 const leaf::xstreambuf&     xParam)
{
    return ReturnDown(pOwner, xParam);
}

CALLBACK_RESULT SEASON3B::CCastleWithdrawMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                     const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CPasswordKeyPadMsgBoxLayout::SetLayout()
{
    CNewUIKeyPadMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(KEYPAD_TYPE_MOVE, 4))
        return false;

    pMsgBox->AddMsg(I18N::Game::PasswordVerification);
    pMsgBox->AddMsg(I18N::Game::Choose4DigitsForPassword);
    pMsgBox->AddCallbackFunc(CPasswordKeyPadMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CPasswordKeyPadMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);

    return true;
}

CALLBACK_RESULT SEASON3B::CPasswordKeyPadMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                 const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUIKeyPadMsgBox*>(pOwner);

    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }

    if (pMsgBox->GetInputSize() == pMsgBox->GetInputLimit())
    {
        WORD wInputNumber = (WORD)_wtoi(pMsgBox->GetInputText());
        SocketClient->ToGameServer()->SendUnlockVault(wInputNumber);
    }
    else
    {
        return CALLBACK_CONTINUE;
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CPasswordKeyPadMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                     const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    if (g_pPickedItem)
        g_pPickedItem->ShowPickedItem();

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_STORAGE))
        g_pStorageInventory->SetItemAutoMove(false);

    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CStorageLockKeyPadMsgBoxLayout::SetLayout()
{
    CNewUIKeyPadMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(KEYPAD_TYPE_LOCK_FIRST, 4))
        return false;

    pMsgBox->AddMsg(I18N::Game::ChooseNewPassword);
    pMsgBox->AddMsg(I18N::Game::Choose4DigitsForPassword);
    pMsgBox->AddCallbackFunc(CStorageLockKeyPadMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CStorageLockKeyPadMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    return true;
}

CALLBACK_RESULT SEASON3B::CStorageLockKeyPadMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                    const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUIKeyPadMsgBox*>(pOwner);

    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }

    PlayBuffer(SOUND_CLICK01);

    if (pMsgBox->GetInputSize() == pMsgBox->GetInputLimit())
    {
        if (pMsgBox->IsAllSameNumber() == true)
        {
            pMsgBox->ClearInput();
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
            SEASON3B::CreateOkMessageBox(I18N::Game::ItIsNotAllowedToUseSame4Numbers);
            return CALLBACK_BREAK;
        }

        CNewUIKeyPadMsgBox* pKeyPadMsgBox = NULL;
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CStorageLockCheckKeyPadMsgBoxLayout), &pKeyPadMsgBox);
        if (pKeyPadMsgBox)
        {
            pKeyPadMsgBox->SetCheckInputText(pMsgBox->GetInputText());
        }
        g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
        return CALLBACK_BREAK;
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CStorageLockKeyPadMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                        const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CStorageLockCheckKeyPadMsgBoxLayout::SetLayout()
{
    CNewUIKeyPadMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(KEYPAD_TYPE_LOCK_SECOND, 4))
        return false;

    pMsgBox->AddMsg(I18N::Game::VerifyNewPassword);
    pMsgBox->AddMsg(I18N::Game::EnterPasswordAgain);
    pMsgBox->AddCallbackFunc(CStorageLockCheckKeyPadMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CStorageLockCheckKeyPadMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    return true;
}

CALLBACK_RESULT SEASON3B::CStorageLockCheckKeyPadMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                         const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUIKeyPadMsgBox*>(pOwner);

    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }

    PlayBuffer(SOUND_CLICK01);

    if (pMsgBox->GetInputSize() == pMsgBox->GetInputLimit())
    {
        if (pMsgBox->IsAllSameNumber() == true)
        {
            pMsgBox->ClearInput();
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
            SEASON3B::CreateOkMessageBox(I18N::Game::ItIsNotAllowedToUseSame4Numbers);
            return CALLBACK_BREAK;
        }

        if (pMsgBox->IsCheckInput() == true)
        {
            WORD wInputNumber = (WORD)_wtoi(pMsgBox->GetInputText());

            CNewUITextInputMsgBox* pPassword = NULL;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CStorageLockMsgBoxLayout), &pPassword);
            if (pPassword)
            {
                pPassword->SetPassword(wInputNumber);
            }

            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
            return CALLBACK_BREAK;
        }
        else
        {
            pMsgBox->ClearInput();
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
            SEASON3B::CreateOkMessageBox(I18N::Game::PasswordIsIncorrect);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CStorageLockCheckKeyPadMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                             const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CStorageLockMsgBoxLayout::SetLayout()
{
    CNewUITextInputMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    int _temp  = (g_iLengthAuthorityCode / 10) <= 0 ? 1 : (g_iLengthAuthorityCode / 10);
    int _width = INPUTBOX_WIDTH * _temp;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL, INPUTBOX_TYPE_NUMBER, _width, INPUTBOX_HEIGHT,
                                 g_iLengthAuthorityCode, true))
    {
        return false;
    }

    pMsgBox->SetInputBoxOption(UIOPTION_PAINTBACK);
    pMsgBox->AddMsg(I18N::Game::EnterYourWEBZENCOMPassword);
    pMsgBox->AddMsg(I18N::Game::EnterYourWEBZENCOMPassword697);
    pMsgBox->AddCallbackFunc(SEASON3B::CStorageLockMsgBoxLayout::ReturnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(SEASON3B::CStorageLockMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(SEASON3B::CStorageLockMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    pMsgBox->AddCallbackFunc(CStorageLockMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CStorageLockMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    return ProcessOk(pOwner, xParam);
}

CALLBACK_RESULT SEASON3B::CStorageLockMsgBoxLayout::ReturnDown(class CNewUIMessageBoxBase* pOwner,
                                                               const leaf::xstreambuf&     xParam)
{
    return ProcessOk(pOwner, xParam);
}

CALLBACK_RESULT SEASON3B::CStorageLockMsgBoxLayout::ProcessOk(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUITextInputMsgBox*>(pOwner);

    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }

    // Sized like the other GetInputBoxText callers (MAX_TEXT_LENGTH): GetText
    // fills up to its default length, so the old [20] buffer overflowed the
    // stack on Linux when entering the guild security code / break password.
    wchar_t strText[MAX_TEXT_LENGTH] = {
        0,
    };

    pMsgBox->GetInputBoxText(strText);
    int iInputTextSize = wcslen(strText);

    if (iInputTextSize > 0)
    {
        SocketClient->ToGameServer()->SendSetVaultPin(pMsgBox->GetPassword(), strText);
    }
    else
    {
        return CALLBACK_CONTINUE;
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CStorageLockMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                  const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CStorageLockFinalKeyPadMsgBoxLayout::SetLayout()
{
    CNewUIKeyPadMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create(KEYPAD_TYPE_LOCK_FINAL, g_iLengthAuthorityCode))
        return false;

    pMsgBox->AddMsg(I18N::Game::EnterYourWEBZENCOMPassword);
    pMsgBox->AddMsg(I18N::Game::EnterYourWEBZENCOMPassword697);
    pMsgBox->AddCallbackFunc(CStorageLockFinalKeyPadMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CStorageLockFinalKeyPadMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);

    return true;
}

CALLBACK_RESULT SEASON3B::CStorageLockFinalKeyPadMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                         const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUIKeyPadMsgBox*>(pOwner);

    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }

    PlayBuffer(SOUND_CLICK01);

    if (pMsgBox->GetInputSize() == pMsgBox->GetInputLimit())
    {
        if (pMsgBox->GetStoragePassword() != 0)
        {
            SocketClient->ToGameServer()->SendSetVaultPin(pMsgBox->GetStoragePassword(), pMsgBox->GetInputText());
        }
        g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

        return CALLBACK_BREAK;
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CStorageLockFinalKeyPadMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                             const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    return CALLBACK_BREAK;
}

bool SEASON3B::CStorageUnlockMsgBoxLayout::SetLayout()
{
    CNewUITextInputMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    int _temp  = (g_iLengthAuthorityCode / 10) <= 0 ? 1 : (g_iLengthAuthorityCode / 10);
    int _width = INPUTBOX_WIDTH * _temp;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL, INPUTBOX_TYPE_NUMBER, _width, INPUTBOX_HEIGHT,
                                 g_iLengthAuthorityCode, true))
    {
        return false;
    }

    pMsgBox->SetInputBoxOption(UIOPTION_PAINTBACK);

    pMsgBox->AddMsg(I18N::Game::WarehouseLockUnlock);
    pMsgBox->AddMsg(I18N::Game::EnterYourWEBZENCOMPassword697);

    pMsgBox->AddCallbackFunc(CStorageUnlockMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CStorageUnlockMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);

    pMsgBox->AddCallbackFunc(CStorageUnlockMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CStorageUnlockMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CStorageUnlockMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUITextInputMsgBox*>(pOwner);

    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }

    // Sized like the other GetInputBoxText callers (MAX_TEXT_LENGTH): GetText
    // fills up to its default length, so the old [20] buffer overflowed the
    // stack on Linux when entering the guild security code / break password.
    wchar_t strText[MAX_TEXT_LENGTH] = {
        0,
    };

    pMsgBox->GetInputBoxText(strText);
    int iInputTextSize = wcslen(strText);

    if (iInputTextSize > 0)
    {
        SocketClient->ToGameServer()->SendRemoveVaultPin(strText);
    }
    else
    {
        return CALLBACK_CONTINUE;
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CStorageUnlockMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                    const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CStorageUnlockKeyPadMsgBoxLayout::SetLayout()
{
    CNewUIKeyPadMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(KEYPAD_TYPE_UNLOCK, g_iLengthAuthorityCode))
        return false;

    pMsgBox->AddMsg(I18N::Game::WarehouseLockUnlock);
    pMsgBox->AddMsg(I18N::Game::EnterYourWEBZENCOMPassword697);

    pMsgBox->AddCallbackFunc(CStorageUnlockKeyPadMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CStorageUnlockKeyPadMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);

    return true;
}

CALLBACK_RESULT SEASON3B::CStorageUnlockKeyPadMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                      const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUIKeyPadMsgBox*>(pOwner);

    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }

    if (pMsgBox->GetInputSize() == pMsgBox->GetInputLimit())
    {
        SocketClient->ToGameServer()->SendRemoveVaultPin(pMsgBox->GetInputText());
    }
    else
    {
        return CALLBACK_CONTINUE;
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CStorageUnlockKeyPadMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                          const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}
