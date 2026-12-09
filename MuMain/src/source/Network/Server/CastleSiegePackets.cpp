// Purpose: apply Castle Siege packets for registration, taxes, structures and objectives.
// Entry points: ReceiveBC*, ReceiveCrown*, ReceiveGate* and ReceiveCatapult*.
// Dependencies: network dispatcher, siege/map state, viewport and Castle Siege windows.
// Invariant: the first crown switch key and network result codes keep their old values.
// Extended lists use bounded byte spans; signed money and tax values keep their wire units.

#include "stdafx.h"
#include "Network/Server/PacketWireAdapters.h"
#include "Engine/Object/ZzzInterface.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInventory.h"
#include "GameLogic/NPCs/npcGateSwitch.h"
#include "I18N/All.h"
#include "Network/Server/CastleSiegePackets.h"
#include "Network/Server/MerchantPricePackets.h"
#include "Network/Server/PacketFeedback.h"
#include "Network/Server/PacketText.h"
#include "Render/Effects/ZzzEffect.h"
#include "UI/Legacy/UIGuardsMan.h"
#include "UI/Legacy/UIManager.h"
#include "UI/NewUI/HUD/Notices.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/w_MapHeaders.h"

using Network::Server::PublishHaptic;
using Network::Server::PacketText::CopyWideTrunc;

CROWN_SWITCH_INFO* Switch_Info = nullptr;
void ReceiveBCStatus(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_CASTLESIEGESTATE)ReceiveBuffer;

    switch (Data->btResult)
    {
        case 0x00:
            g_pSystemLogBox->AddText(I18N::Game::CastleInformationFailed, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x01:
        case 0x02:
            g_pNewUISystem->Show(SEASON3B::INTERFACE_GUARDSMAN);
            g_pGuardWindow->SetData(Data);
            break;
        case 0x03:
            g_pSystemLogBox->AddText(I18N::Game::UnusualCastleInformation, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x04:
            g_pSystemLogBox->AddText(I18N::Game::CastleGuildIsDisappeared, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
    }
}

void ReceiveBCReg(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_REGCASTLESIEGE)ReceiveBuffer;

    switch (Data->btResult)
    {
        case 0x00:
            g_pSystemLogBox->AddText(I18N::Game::FailedToRegisterForCastleSiege, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x01:
            g_GuardsMan.SetRegStatus(1);
            g_pSystemLogBox->AddText(I18N::Game::CastleSiegeRegistrationIsSuccessful, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x02:
            g_pSystemLogBox->AddText(I18N::Game::AlreadyRegisteredInCastleSiege, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x03:
            g_pSystemLogBox->AddText(I18N::Game::YouBelongToTheGuildOfTheDefendingTeam, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x04:
            g_pSystemLogBox->AddText(I18N::Game::IncorrectGuild, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x05:
            g_pSystemLogBox->AddText(I18N::Game::GuildMasterSLevelIsInsufficient, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x06:
            g_pSystemLogBox->AddText(I18N::Game::NoAffiliatedGuild, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x07:
            g_pSystemLogBox->AddText(I18N::Game::ItSNotARegistrationPeriodForCastleSiege,
                                     SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x08:
            g_pSystemLogBox->AddText(I18N::Game::NumberOfGuildMembersIsLacking, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        default:
            assert(!"ReceiveBCReg(0xB2, 0x01)");
            break;
    }
}

void ReceiveBCGiveUp(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_GIVEUPCASTLESIEGE)ReceiveBuffer;

    switch (Data->btResult)
    {
        case 0x00:
            g_pSystemLogBox->AddText(I18N::Game::SurrenderingCastleSiegeHasFailed, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x01:
            SocketClient->ToGameServer()->SendCastleSiegeRegistrationStateRequest();
            SocketClient->ToGameServer()->SendCastleSiegeRegisteredGuildsListRequest();
            g_GuardsMan.SetRegStatus(0);
            g_pSystemLogBox->AddText(I18N::Game::SurrenderingCastleSiegeIsSuccessful, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x02:
            g_pSystemLogBox->AddText(I18N::Game::ThisGuildIsNotRegisteredInCastleSiege, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x03:
            g_pSystemLogBox->AddText(I18N::Game::ItSNotASurrenderingPeriodForCastleSiege,
                                     SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        default:
            assert(!"ReceiveBCGiveUp(0xB2,0x02)");
            break;
    }
}

void ReceiveBCRegInfo(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_GUILDREGINFO)ReceiveBuffer;

    switch (Data->btResult)
    {
        case 0x00:
            g_GuardsMan.SetRegStatus(0);
            break;
        case 0x01: {
            g_GuardsMan.SetRegStatus(!Data->btIsGiveUp);
            DWORD dwMarkCount;
            auto* pMarkCount = (BYTE*)&dwMarkCount;
            *pMarkCount++    = Data->btGuildMark4;
            *pMarkCount++    = Data->btGuildMark3;
            *pMarkCount++    = Data->btGuildMark2;
            *pMarkCount++    = Data->btGuildMark1;
            g_GuardsMan.SetMarkCount(dwMarkCount);
        }
        break;
        case 0x02:
            g_GuardsMan.SetRegStatus(0);
            break;
    }
}

void ReceiveBCRegMark(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_REGGUILDMARK)ReceiveBuffer;

    switch (Data->btResult)
    {
        case 0x00:
            g_pSystemLogBox->AddText(I18N::Game::RegistrationOfSignHasFailed, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x01: {
            DWORD dwMarkCount;
            auto* pMarkCount = (BYTE*)&dwMarkCount;
            *pMarkCount++    = Data->btGuildMark4;
            *pMarkCount++    = Data->btGuildMark3;
            *pMarkCount++    = Data->btGuildMark2;
            *pMarkCount++    = Data->btGuildMark1;
            g_GuardsMan.SetMarkCount(dwMarkCount);
        }
        break;
        case 0x02:
            g_pSystemLogBox->AddText(I18N::Game::ThisGuildHasNotParticipatedInCastleSiege,
                                     SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 0x03:
            g_pSystemLogBox->AddText(I18N::Game::IncorrectItemWasRegistered, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
    }
}

void ReceiveBCNPCBuy(std::span<const BYTE> ReceiveBuffer)
{
    const auto decoded = Network::Server::Wire::ReadCastleNpcBuy(ReceiveBuffer);
    if (!decoded)
        return;
    const auto* Data = &*decoded;
    PublishHaptic(Data->btResult == 1 ? Core::Haptics::HapticEvent::PurchaseSucceeded
                                      : Core::Haptics::HapticEvent::OperationFailed);
    switch (Data->btResult)
    {
        case 0:
            g_pSystemLogBox->AddText(I18N::Game::FailedToPurchase, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 1:
            g_SenatusInfo.BuyNewNPC(Data->iNpcNumber, Data->iNpcIndex);
            break;
        case 2:
            g_pSystemLogBox->AddText(I18N::Game::NoAuthorization, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 3:
            g_pSystemLogBox->AddText(I18N::Game::PurchasingCostIsInsufficient, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 4:
            g_pSystemLogBox->AddText(I18N::Game::AlreadyExists, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
    }
}

void ReceiveBCNPCRepair(std::span<const BYTE> ReceiveBuffer)
{
    const auto decoded = Network::Server::Wire::ReadCastleNpcRepair(ReceiveBuffer);
    if (!decoded)
        return;
    const auto* Data = &*decoded;
    PublishHaptic(Data->btResult == 1 ? Core::Haptics::HapticEvent::ItemRepaired
                                      : Core::Haptics::HapticEvent::OperationFailed);
    switch (Data->btResult)
    {
        case 0: {
            g_pSystemLogBox->AddText(I18N::Game::FailedToPurchase, SEASON3B::TYPE_SYSTEM_MESSAGE);
        }

        break;
        case 1: {
            LPPMSG_NPCDBLIST pNPCInfo = g_SenatusInfo.GetNPCInfo(Data->iNpcNumber, Data->iNpcIndex);
            if (pNPCInfo != nullptr)
            {
                pNPCInfo->iNpcHp    = Data->iNpcHP;
                pNPCInfo->iNpcMaxHp = Data->iNpcMaxHP;
            }
        }
        break;
        case 2:
            g_pSystemLogBox->AddText(I18N::Game::NoAuthorization, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 3:
            g_pSystemLogBox->AddText(I18N::Game::PurchasingCostIsInsufficient, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
    }
}

void ReceiveBCNPCUpgrade(std::span<const BYTE> ReceiveBuffer)
{
    const auto decoded = Network::Server::Wire::ReadCastleNpcUpgrade(ReceiveBuffer);
    if (!decoded)
        return;
    const auto* Data = &*decoded;
    switch (Data->btResult)
    {
        case 0:
            g_pSystemLogBox->AddText(I18N::Game::FailedToPurchase, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 1: {
            LPPMSG_NPCDBLIST pNPCInfo = g_SenatusInfo.GetNPCInfo(Data->iNpcNumber, Data->iNpcIndex);
            if (pNPCInfo != nullptr)
            {
                if (Data->iNpcUpType == 1)
                    pNPCInfo->iNpcDfLevel = Data->iNpcUpValue;
                else if (Data->iNpcUpType == 2)
                    pNPCInfo->iNpcRgLevel = Data->iNpcUpValue;
                else if (Data->iNpcUpType == 3)
                    pNPCInfo->iNpcHp = pNPCInfo->iNpcMaxHp = Data->iNpcUpValue;
            }
        }
        break;
        case 2:
            g_pSystemLogBox->AddText(I18N::Game::NoAuthorization, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 3:
            g_pSystemLogBox->AddText(I18N::Game::PurchasingCostIsInsufficient, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 4:
            g_pSystemLogBox->AddText(I18N::Game::JewelIsLacking, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 5:
            g_pSystemLogBox->AddText(I18N::Game::IncorrectType, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 6:
            g_pSystemLogBox->AddText(I18N::Game::IncorrectRequestedValue, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 7:
            g_pSystemLogBox->AddText(I18N::Game::NPCDoesNotExist, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
    }
}

void ReceiveBCGetTaxInfo(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_TAXMONEYINFO)ReceiveBuffer;
    switch (Data->btResult)
    {
        case 0:
            g_pSystemLogBox->AddText(I18N::Game::AcquiringTaxRateInformationHasFailed, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 1:
            g_SenatusInfo.SetTaxInfo(Data);
            break;
        case 2:
            g_pSystemLogBox->AddText(I18N::Game::NoAuthorization, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
    }
}

void ReceiveBCChangeTaxRate(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_TAXRATECHANGE)ReceiveBuffer;
    switch (Data->btResult)
    {
        case 0:
            g_pSystemLogBox->AddText(I18N::Game::ChangingTaxRateInformationHasFailed, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 1:
            if (Data->btTaxType == 3)
            {
                g_pUIGateKeeper->SetEntranceFee((Data->btTaxRate1 << 24) | (Data->btTaxRate2 << 16) |
                                                (Data->btTaxRate3 << 8) | (Data->btTaxRate4));
            }
            else
            {
                g_SenatusInfo.ChangeTaxInfo(Data);
            }
            break;
        case 2:
            g_pSystemLogBox->AddText(I18N::Game::NoAuthorization, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
    }
}

void ReceiveBCWithdraw(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_MONEYDRAWOUT)ReceiveBuffer;
    switch (Data->btResult)
    {
        case 0:
            g_pSystemLogBox->AddText(I18N::Game::WithdrawalFailed, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 1:
            g_SenatusInfo.ChangeCastleMoney(Data);
            break;
        case 2:
            g_pSystemLogBox->AddText(I18N::Game::NoAuthorization, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
    }
}

void ReceiveTaxInfo(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_MAPSVRTAXINFO)ReceiveBuffer;

    if (Data->btTaxType == 1)
    {
        g_nChaosTaxRate = Data->btTaxRate;
    }
    else if (Data->btTaxType == 2)
    {
        Network::MerchantPrices::Cache().UpdateTaxRate(Data->btTaxRate);
        g_pNPCShop->SetTaxRate(Data->btTaxRate);
        g_nTaxRate = Data->btTaxRate;
    }
    else
    {
        assert(!"Packet Recv(0xB2(0x1A))");
    }
}

void ReceiveHuntZoneEnter(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_CSHUNTZONEENTER)ReceiveBuffer;

    switch (pData->m_byResult)
    {
        case 0: {
            g_pUIPopup->CancelPopup();
            g_pUIPopup->SetPopup(I18N::Game::UnfortunatelyYouHaveFailed, 1, 50, POPUP_OK, nullptr);
        }
        break;

        case 1:
            g_pUIGateKeeper->SetPublic(pData->m_byHuntZoneEnter);
            break;

        case 2: {
            g_pUIPopup->CancelPopup();
            g_pUIPopup->SetPopup(I18N::Game::NoAuthorization, 1, 50, POPUP_OK, nullptr);
        }
        break;
    }
}

void ReceiveBCNPCList(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PMSG_ANS_NPCDBLIST>(ReceiveBuffer, "ReceiveBCNPCList");
    if (Data == nullptr)
    {
        return;
    }
    size_t Offset = sizeof(PMSG_ANS_NPCDBLIST);

    switch (Data->btResult)
    {
        case 0:
            g_pSystemLogBox->AddText(I18N::Game::UnfortunatelyYouHaveFailed, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 1: {
            for (int i = 0; i < Data->iCount; ++i)
            {
                if (Offset + sizeof(PMSG_NPCDBLIST) > ReceiveBuffer.size())
                {
                    break;
                }
                PMSG_NPCDBLIST npcInfo{};
                std::memcpy(&npcInfo, ReceiveBuffer.data() + Offset, sizeof(PMSG_NPCDBLIST));
                g_SenatusInfo.SetNPCInfo(&npcInfo);
                Offset += sizeof(PMSG_NPCDBLIST);
            }
        }
        break;
        case 2:
            g_pSystemLogBox->AddText(I18N::Game::NoAuthorization, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
    }
}

void ReceiveBCDeclareGuildList(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PMSG_ANS_CSREGGUILDLIST>(ReceiveBuffer, "ReceiveBCDeclareGuildList");
    if (Data == nullptr)
    {
        return;
    }
    size_t Offset = sizeof(PMSG_ANS_CSREGGUILDLIST);

    switch (Data->btResult)
    {
        case 0:
            g_pSystemLogBox->AddText(I18N::Game::UnfortunatelyYouHaveFailed, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 1: {
            g_pGuardWindow->ClearDeclareGuildList();
            for (int i = 0; i < Data->iCount; ++i)
            {
                if (Offset + sizeof(PMSG_CSREGGUILDLIST) > ReceiveBuffer.size())
                {
                    break;
                }
                const auto* pData2 = reinterpret_cast<const PMSG_CSREGGUILDLIST*>(ReceiveBuffer.data() + Offset);

                const DWORD dwMarkCount = (static_cast<DWORD>(pData2->btRegMarks1) << 24) |
                                          (static_cast<DWORD>(pData2->btRegMarks2) << 16) |
                                          (static_cast<DWORD>(pData2->btRegMarks3) << 8) |
                                          static_cast<DWORD>(pData2->btRegMarks4);

                wchar_t guildName[MAX_GUILDNAME + 1]{};
                CMultiLanguage::ConvertFromUtf8(guildName, pData2->szGuildName, MAX_GUILDNAME);
                g_pGuardWindow->AddDeclareGuildList(guildName, dwMarkCount, pData2->btIsGiveUp, pData2->btSeqNum);

                Offset += sizeof(PMSG_CSREGGUILDLIST);
            }
            g_pGuardWindow->SortDeclareGuildList();
        }
        break;
    }
}

void ReceiveBCGuildList(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PMSG_ANS_CSATTKGUILDLIST>(ReceiveBuffer, "ReceiveBCGuildList");
    if (Data == nullptr)
    {
        return;
    }
    size_t Offset = sizeof(PMSG_ANS_CSATTKGUILDLIST);

    switch (Data->btResult)
    {
        case 0:
            g_pSystemLogBox->AddText(I18N::Game::UnfortunatelyYouHaveFailed, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 1: {
            g_pGuardWindow->ClearGuildList();
            for (int i = 0; i < Data->iCount; ++i)
            {
                if (Offset + sizeof(PMSG_CSATTKGUILDLIST) > ReceiveBuffer.size())
                {
                    break;
                }
                const auto* pData2 = reinterpret_cast<const PMSG_CSATTKGUILDLIST*>(ReceiveBuffer.data() + Offset);
                wchar_t     guildName[MAX_GUILDNAME + 1]{};
                CMultiLanguage::ConvertFromUtf8(guildName, pData2->szGuildName, MAX_GUILDNAME);

                g_pGuardWindow->AddGuildList(guildName, pData2->btCsJoinSide, pData2->btGuildInvolved,
                                             pData2->iGuildScore);

                Offset += sizeof(PMSG_CSATTKGUILDLIST);
            }
        }
        break;
        case 2:
            g_pSystemLogBox->AddText(I18N::Game::HasNotBeenConfirmedYet, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
        case 3:
            g_pSystemLogBox->AddText(I18N::Game::HasNotBeenConfirmedYet, SEASON3B::TYPE_SYSTEM_MESSAGE);
            break;
    }
}

void ReceiveGateState(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_GATE_STATE)ReceiveBuffer;
    int  Key  = ((int)(Data->m_byKeyH) << 8) + Data->m_byKeyL;

    switch (Data->m_byResult)
    {
        case 0:
            break;

        case 1:
            npcGateSwitch::DoInterfaceOpen(Key);
            g_pNewUISystem->Show(SEASON3B::INTERFACE_GATESWITCH);
            break;

        case 2:
            break;

        case 3:
            break;

        case 4:
            break;
    }
}

void ReceiveGateOperator(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_GATE_OPERATOR)ReceiveBuffer;
    int  Key  = ((int)(Data->m_byKeyH) << 8) + Data->m_byKeyL;

    npcGateSwitch::ProcessState(Key, Data->m_byOperator, Data->m_byResult);
}

void ReceiveGateCurrentState(const BYTE* ReceiveBuffer)
{
    auto Data  = (LPPRECEIVE_GATE_CURRENT_STATE)ReceiveBuffer;
    int  Key   = ((int)(Data->m_byKeyH) << 8) + Data->m_byKeyL;
    int  Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
    {
        return;
    }

    CHARACTER* c = &CharactersClient[Index];
    OBJECT*    o = &c->Object;

    if (Data->m_byOperator)
    {
        if (Attacking != -1 && SelectedCharacter == Index)
        {
            Attacking = -1;
        }
        npcGateSwitch::GateOpen(c, o);
    }
    else
    {
        npcGateSwitch::GateClose(c, o);
    }
}

void ReceiveCrownSwitchState(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPRECEIVE_SWITCH_PROC)ReceiveBuffer;

    int iKey   = ((int)(pData->m_byIndexH) << 8) + pData->m_byIndexL;
    int iIndex = FindCharacterIndex(iKey);
    if (iIndex < 0 || iIndex >= MAX_CHARACTERS_CLIENT)
    {
        return;
    }

    CHARACTER* CrownSwitch = &CharactersClient[iIndex];

    switch (pData->m_byState)
    {
        case 0: {
            if (Switch_Info != nullptr)
            {
                if (iKey == FirstCrownSwitchNumber)
                {
                    Switch_Info[0].Reset();
                }
                else
                {
                    Switch_Info[1].Reset();
                }
            }

            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CCrownSwitchPopLayout));
        }
        break;

        case 1:
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CCrownSwitchPushLayout));
            break;

        case 2: {
            const int        userKey   = ((int)(pData->m_byKeyH) << 8) + pData->m_byKeyL;
            const int        userIndex = FindCharacterIndex(userKey);
            const CHARACTER* pCha =
                (userIndex >= 0 && userIndex < MAX_CHARACTERS_CLIENT) ? &CharactersClient[userIndex] : nullptr;
            wchar_t strText[256] = {};

            SEASON3B::CProgressMsgBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CCrownSwitchOtherPushLayout), &pMsgBox);
            if (pMsgBox)
            {
                if (pCha != nullptr && pCha->ID[0] != L'\0')
                {
                    mu_swprintf_trunc(strText, I18N::Game::CharacterSIs, pCha->ID);
                }
                else
                {
                    CopyWideTrunc(strText, I18N::Game::CharacterIs);
                }
                pMsgBox->AddMsg(strText);

                mu_swprintf_trunc(strText, I18N::Game::AlreadyPressingS, CrownSwitch->ID);
                pMsgBox->AddMsg(strText);
            }
        }
        break;
    }
}

int DenyCrownRegistPopupClose(POPUP_RESULT Result)
{
    if (Result & POPUP_RESULT_ESC)
        return 0;
    return 1;
}

void ReceiveCrownRegist(std::span<const BYTE> ReceiveBuffer)
{
    const auto decoded = Network::Server::Wire::ReadCrownAccess(ReceiveBuffer);
    if (!decoded)
        return;
    const auto* pData = &*decoded;

    g_MessageBox->PopAllMessageBoxes();

    switch (pData->m_byCrownState)
    {
        case 0: {
            SEASON3B::CProgressMsgBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CSealRegisterStartLayout), &pMsgBox);
            if (pMsgBox)
            {
                wchar_t strText[256];
                int     iTime = (pData->m_dwCrownAccessTime / 1000);
                if (iTime >= 59)
                    iTime = 59;
                mu_swprintf(strText, I18N::Game::SAccumulatedHourDseconds,
                            I18N::Game::OfficialSealRegistrationWillStart, iTime);
                pMsgBox->AddMsg(strText);
                pMsgBox->SetElapseTime(60000 - pData->m_dwCrownAccessTime);
            }
        }
        break;

        case 1:
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CSealRegisterSuccessLayout));
            break;

        case 2: {
            SEASON3B::CProgressMsgBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CSealRegisterFailLayout), &pMsgBox);
            if (pMsgBox)
            {
                wchar_t strText[256];
                int     iTime = (pData->m_dwCrownAccessTime / 1000);
                if (iTime >= 59)
                    iTime = 59;
                mu_swprintf(strText, I18N::Game::SAccumulatedHourDseconds, I18N::Game::OfficialSealRegistrationIsFailed,
                            iTime);
                pMsgBox->AddMsg(strText);
            }
        }
        break;

        case 3: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CSealRegisterOtherLayout));
        }
        break;
        case 4:
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CSealRegisterOtherCampLayout));
            break;
    }
}

void ReceiveCrownState(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPRECEIVE_CROWN_STATE)ReceiveBuffer;

    g_pUIPopup->CancelPopup();
    switch (pData->m_byCrownState)
    {
        case 0: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CCrownDefenseRemoveLayout));

            int Index = FindCharacterIndexByMonsterIndex(216);
            if (Index >= 0 && Index < MAX_CHARACTERS_CLIENT)
            {
                OBJECT* o = &CharactersClient[Index].Object;
                g_CharacterRegisterBuff(o, eBuff_CastleCrown);
            }
        }
        break;

        case 1: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CCrownDefenseCreateLayout));

            int Index = FindCharacterIndexByMonsterIndex(216);
            if (Index >= 0 && Index < MAX_CHARACTERS_CLIENT)
            {
                OBJECT* o = &CharactersClient[Index].Object;
                g_CharacterClearBuff(o);
            }
        }
        break;

        case 2:
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CSealRegisterSuccessLayout));

            break;
    }
}

void ReceiveBattleCastleRegiment(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPRECEIVE_CROWN_STATE)ReceiveBuffer;

    switch (pData->m_byCrownState)
    {
        case 0:
            battleCastle::SettingBattleFormation(Hero, static_cast<eBuffState>(0));
            return;
        case 1:
            battleCastle::SettingBattleFormation(Hero, eBuff_CastleRegimentDefense);
            break;
        case 2:
            battleCastle::SettingBattleFormation(Hero, eBuff_CastleRegimentAttack1);
            break;
        case 3:
            battleCastle::SettingBattleFormation(Hero, eBuff_CastleRegimentAttack2);
            break;
        case 4:
            battleCastle::SettingBattleFormation(Hero, eBuff_CastleRegimentAttack3);
            break;
    }
}

void ReceiveBattleCasleSwitchInfo(const BYTE* ReceiveBuffer)
{
    auto pData = (LPRECEIVE_CROWN_SWITCH_INFO)ReceiveBuffer;
    Check_Switch(pData);
}

bool Check_Switch(PRECEIVE_CROWN_SWITCH_INFO* Data)
{
    if (Switch_Info == nullptr)
    {
        Switch_Info = new CROWN_SWITCH_INFO[2];

        WORD Key = ((WORD)(Data->m_byIndex1) << 8) + Data->m_byIndex2;

        if (Key == FirstCrownSwitchNumber)
        {
            Switch_Info[0].m_bySwitchState = Data->m_bySwitchState;
            Switch_Info[0].m_JoinSide      = Data->m_JoinSide;
        }
        else
        {
            Switch_Info[1].m_bySwitchState = Data->m_bySwitchState;
            Switch_Info[1].m_JoinSide      = Data->m_JoinSide;
        }
    }
    else
    {
        WORD Key = ((WORD)(Data->m_byIndex1) << 8) + Data->m_byIndex2;

        if (Key == FirstCrownSwitchNumber)
        {
            Switch_Info[0].m_bySwitchState = Data->m_bySwitchState;
            Switch_Info[0].m_JoinSide      = Data->m_JoinSide;
            CMultiLanguage::ConvertFromUtf8(Switch_Info[0].m_szGuildName, Data->m_szGuildName, MAX_GUILDNAME);
            CMultiLanguage::ConvertFromUtf8(Switch_Info[0].m_szUserName, Data->m_szUserName, MAX_USERNAME_SIZE);
        }
        else
        {
            Switch_Info[1].m_bySwitchState = Data->m_bySwitchState;
            Switch_Info[1].m_JoinSide      = Data->m_JoinSide;
            CMultiLanguage::ConvertFromUtf8(Switch_Info[1].m_szGuildName, Data->m_szGuildName, MAX_GUILDNAME);
            CMultiLanguage::ConvertFromUtf8(Switch_Info[1].m_szUserName, Data->m_szUserName, MAX_USERNAME_SIZE);
        }
    }
    return true;
}

bool Delete_Switch()
{
    if (Switch_Info != nullptr)
    {
        delete[] Switch_Info;
        Switch_Info = nullptr;
    }
    return true;
}

void ReceiveBattleCastleStart(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPRECEIVE_CROWN_STATE)ReceiveBuffer;

    auto bStartBattleCastle = (bool)(pData->m_byCrownState);

    battleCastle::SetBattleCastleStart(bStartBattleCastle);

    if (bStartBattleCastle)
    {
        g_pSiegeWarfare->InitSkillUI();
    }
    else
    {
        g_pSiegeWarfare->ReleaseSkillUI();
    }
}

void ReceiveBattleCastleProcess(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPRECEIVE_BC_PROCESS)ReceiveBuffer;

    wchar_t guildName[MAX_GUILDNAME + 1];
    CMultiLanguage::ConvertFromUtf8(guildName, pData->m_szGuildName, MAX_GUILDNAME);

    switch (pData->m_byBasttleCastleState)
    {
        case 0: {
            wchar_t Text[100];
            mu_swprintf(Text, I18N::Game::SAllianceIsTryingToRegisterTheOfficialSealNow, guildName);
            UI::Notices::Create(Text, 1);
        }
        break;

        case 1: {
            ChangeBattleFormation(guildName, true);
            wchar_t Text2[100];
            mu_swprintf(Text2, I18N::Game::SGuildHasRegisteredTheOfficialSealSuccessfully, guildName);
            UI::Notices::Create(Text2, 1);
        }
        break;
    }
}

void ReceiveKillCount(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPWHEADER_DEFAULT_WORD)ReceiveBuffer;
    if (pData->Value == 0)
    {
        if (Hero->BackupCurrentSkill != 255)
        {
            Hero->CurrentSkill = Hero->BackupCurrentSkill;
        }
        Hero->BackupCurrentSkill   = 255;
        Hero->GuildMasterKillCount = 0;
    }
    else
    {
        Hero->GuildMasterKillCount = pData->Value;
    }
}

void ReceiveBuildTime(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPRECEIVE_MONSTER_BUILD_TIME)ReceiveBuffer;
    int  Key   = ((int)(pData->m_byKeyH) << 8) + pData->m_byKeyL;
    int  Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
    {
        return;
    }

    CHARACTER* c = &CharactersClient[Index];
    OBJECT*    o = &c->Object;

    o->m_byBuildTime = pData->m_byBuildTime;
}

void ReceiveCastleGuildMark(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPRECEIVE_CASTLE_FLAG)ReceiveBuffer;

    BYTE GuildMark[64];
    for (int i = 0; i < 64; i++)
    {
        if (i % 2 == 0)
            GuildMark[i] = (pData->m_byGuildMark[i / 2] >> 4) & 0x0f;
        else
            GuildMark[i] = pData->m_byGuildMark[i / 2] & 0x0f;
    }
    CreateCastleMark(BITMAP_INTERFACE_MAP, GuildMark);
}

void ReceiveCastleHuntZoneInfo(std::span<const BYTE> ReceiveBuffer)
{
    const auto decoded = Network::Server::Wire::ReadHuntZone(ReceiveBuffer);
    if (!decoded)
        return;
    const auto* pData = &*decoded;

    if (pData->m_byResult == 0)
    {
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGatemanFailMsgBoxLayout));
    }
    else
    {
        g_pUIGateKeeper->SetInfo(pData->m_byResult, (bool)pData->m_byEnable, pData->m_iCurrPrice, pData->m_iUnitPrice,
                                 pData->m_iMaxPrice);
        g_pNewUISystem->Show(SEASON3B::INTERFACE_GATEKEEPER);
    }
}

void ReceiveCastleHuntZoneResult(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPRECEVIE_CASTLE_HUNTZONE_RESULT)ReceiveBuffer;

    if (pData->m_byResult == 0)
    {
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGatemanFailMsgBoxLayout));
    }
}

void ReceiveCatapultState(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPRECEIVE_CATAPULT_STATE)ReceiveBuffer;

    if (pData->m_byResult == 1)
    {
        int Key = ((int)(pData->m_byKeyH) << 8) + pData->m_byKeyL;

        g_pNewUISystem->Show(SEASON3B::INTERFACE_CATAPULT);
        g_pCatapultWindow->Init(Key, pData->m_byWeaponType);
    }
    else if (pData->m_byResult == 0)
    {
        g_pSystemLogBox->AddText(L"ReceiveCatapultState", SEASON3B::TYPE_SYSTEM_MESSAGE);
    }
}

void ReceiveCatapultFire(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPRECEIVE_WEAPON_FIRE)ReceiveBuffer;

    if (pData->m_byResult)
    {
        int Key = ((int)(pData->m_byKeyH) << 8) + pData->m_byKeyL;

        g_pCatapultWindow->DoFire(Key, pData->m_byResult, pData->m_byWeaponType, pData->m_byTargetX,
                                  pData->m_byTargetY);
    }
    else if (pData->m_byResult == 0)
    {
        g_pSystemLogBox->AddText(L"ReceiveCatapultFire", SEASON3B::TYPE_SYSTEM_MESSAGE);
    }
}

void ReceiveCatapultFireToMe(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPRECEIVE_BOMBING_ALERT)ReceiveBuffer;

    g_pCatapultWindow->DoFireFixStartPosition(pData->m_byWeaponType, pData->m_byTargetX, pData->m_byTargetY);
}
