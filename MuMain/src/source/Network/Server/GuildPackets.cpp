// Purpose: apply guild, alliance and guild-war packets to the client.
// Entry points: ReceiveGuild*, ReceiveUnion* and GuildTeam.
// Dependencies: network dispatcher, GuildCache, viewport characters and guild UI.
// Invariant: preserve guild IDs, result codes and per-character team assignments.
// Text copies are bounded in wchar_t elements; extended packets use byte spans.

#include "stdafx.h"
#include "Engine/Object/ZzzInterface.h"
#include "Dotnet/Connection.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInventory.h"
#include "GameLogic/Events/MatchEvent.h"
#include "Guild/GuildCache.h"
#include "I18N/All.h"
#include "Network/Server/GuildPackets.h"
#include "Network/Server/PacketFeedback.h"
#include "Network/Server/PacketText.h"
#include "Network/Server/ServerResultHapticPolicy.h"
#include "UI/Legacy/UIManager.h"
#include "UI/NewUI/HUD/Notices.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/MapManager.h"
#include "World/MapInfra/w_MapHeaders.h"

using Network::Server::PublishHaptic;
using Network::Server::PacketText::CopyWideTrunc;

int FindGuildName(wchar_t* Name)
{
    for (int i = 0; i < MARK_EDIT; i++)
    {
        MARK_t* p = &GuildMark[i];
        if (wcscmp(p->GuildName, Name) == 0)
        {
            return i;
        }
    }
    return -1;
}

void GuildTeam(CHARACTER* character)
{
    if (!character->Object.Live)
        return;

    constexpr int kNoGuildWarTeam = 0;
    constexpr int kOwnGuildWarTeam = 1;
    constexpr int kOpposingGuildWarTeam = 2;

    character->GuildTeam = kNoGuildWarTeam;
    if (Hero->GuildMarkIndex != -1 && character->GuildMarkIndex == Hero->GuildMarkIndex)
        character->GuildTeam = kOwnGuildWarTeam;

    if (!EnableGuildWar)
        return;

    if (GuildWarIndex == -1 && GuildWarName[0])
        GuildWarIndex = FindGuildName(GuildWarName);

    if (GuildWarIndex >= 0 && character->GuildMarkIndex == GuildWarIndex)
        character->GuildTeam = kOpposingGuildWarTeam;
}

void InitGuildWar()
{
    EnableGuildWar  = false;
    GuildWarIndex   = -1;
    GuildWarName[0] = 0;
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        GuildTeam(c);
    }
}
void ReceiveGuild(const BYTE* ReceiveBuffer)
{
    auto Data      = (LPPHEADER_DEFAULT_KEY)ReceiveBuffer;
    GuildPlayerKey = ((int)(Data->KeyH) << 8) + Data->KeyL;
    int Index      = FindCharacterIndex(GuildPlayerKey);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
    {
        return;
    }

    SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGuildRequestMsgBoxLayout), &pMsgBox);
    if (pMsgBox != nullptr)
    {
        pMsgBox->AddMsg(CharactersClient[Index].ID);
        pMsgBox->AddMsg(I18N::Game::YouHaveReceivedAnOfferToJoinAGuild);
    }
}

void ReceiveGuildResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;
    PublishHaptic(Network::Server::HapticForResult(Network::Server::ResultOperation::GuildJoin, Data->Value));
    switch (Data->Value)
    {
        case 0:
            g_pSystemLogBox->AddText(I18N::Game::GuildMasterHasRefusedYourRequestToJoinTheGuild,
                                     SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 1:
            g_pSystemLogBox->AddText(I18N::Game::YouHaveJustJoinedTheGuild, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 2:
            g_pSystemLogBox->AddText(I18N::Game::TheGuildIsFull, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 3:
            g_pSystemLogBox->AddText(I18N::Game::TheUserHasLeftTheGame, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 4:
            g_pSystemLogBox->AddText(I18N::Game::TheUserIsNotAGuildMaster, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 5:
            g_pSystemLogBox->AddText(I18N::Game::YouCannotJoinMoreThanOneGuild, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 6:
            g_pSystemLogBox->AddText(I18N::Game::TheGuildMasterIsTooBusyToApproveYourRequestToJoinTheGuild,
                                     SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 7:
            g_pSystemLogBox->AddText(I18N::Game::ChractersOverLevel6CanJoinAGuild, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 0xA1:
            g_pSystemLogBox->AddText(I18N::Game::TheGuildMasterHasNotJoinedTheGens, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 0xA2:
            g_pSystemLogBox->AddText(I18N::Game::TheGuildMasterIsWithADifferentGens, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 0xA3:
            g_pSystemLogBox->AddText(I18N::Game::YouMustBelongToTheSame, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
    }
}

void ReceiveGuildList(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PRECEIVE_GUILD_LISTS>(ReceiveBuffer);
    if (Data == nullptr)
    {
        return;
    }
    int Offset = sizeof(PRECEIVE_GUILD_LISTS);

    const size_t maxByPacket = (ReceiveBuffer.size() - sizeof(PRECEIVE_GUILD_LISTS)) / sizeof(PRECEIVE_GUILD_LIST);
    const int    count       = static_cast<int>(
        std::min<size_t>({static_cast<size_t>(Data->Count), std::size(GuildList), maxByPacket}));

    g_nGuildMemberCount = count;
    GuildTotalScore     = Data->TotalScore;
    GuildTotalScore     = std::max<int>(0, GuildTotalScore);

    wchar_t rivalGuildName[sizeof Data->szRivalGuildName + 1]{};
    CMultiLanguage::ConvertFromUtf8(rivalGuildName, Data->szRivalGuildName, sizeof Data->szRivalGuildName);
    g_pGuildInfoWindow->GuildClear();
    g_pGuildInfoWindow->UnionGuildClear();
    g_pGuildInfoWindow->SetRivalGuildName(rivalGuildName);
    for (int i = 0; i < count; i++)
    {
        auto          Data2 = reinterpret_cast<const PRECEIVE_GUILD_LIST*>(ReceiveBuffer.data() + Offset);
        GUILD_LIST_t* p     = &GuildList[i];
        memset(p->Name, 0, sizeof(p->Name));
        CMultiLanguage::ConvertFromUtf8(p->Name, Data2->ID, MAX_USERNAME_SIZE);
        p->Number      = Data2->Number;
        p->Server      = (0x80 & Data2->CurrentServer) ? (0x7F & Data2->CurrentServer) : -1;
        p->GuildStatus = Data2->GuildStatus;
        Offset += sizeof(PRECEIVE_GUILD_LIST);
        g_pGuildInfoWindow->AddGuildMember(p);
    }
}

void ReceiveGuildLeave(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;
    PublishHaptic(Network::Server::HapticForResult(Network::Server::ResultOperation::GuildLeave, Data->Value));
    switch (Data->Value)
    {
        case 0:
            g_pSystemLogBox->AddText(I18N::Game::ThePasswordYouHaveEnteredIsIncorrect, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 1:
            g_pSystemLogBox->AddText(I18N::Game::YouHaveLeftTheGuild, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 2:
            g_pSystemLogBox->AddText(I18N::Game::OnlyAGuildMasterCanDisbandAGuild, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 3:
            g_pSystemLogBox->AddText(I18N::Game::YouHaveFailedFromTheGuild, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 4:
            g_pSystemLogBox->AddText(I18N::Game::TheGuildHasBeenDissolved, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 5:
            g_pSystemLogBox->AddText(I18N::Game::GuildMemberHasBeenWithdrawn, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
    }
    if (Data->Value == 1 || Data->Value == 4)
    {
        if (Data->Value == 4 && Hero != nullptr && Hero->GuildMarkIndex >= 0 && Hero->GuildMarkIndex < MARK_EDIT)
        {
            GuildMark[Hero->GuildMarkIndex].Key          = -1;
            GuildMark[Hero->GuildMarkIndex].UnionName[0] = 0;
            GuildMark[Hero->GuildMarkIndex].GuildName[0] = 0;
            Hero->GuildMarkIndex                         = -1;
        }

        EnableGuildWar = false;

        g_nGuildMemberCount     = -1;
        Hero->GuildStatus       = G_NONE;
        Hero->GuildRelationShip = GR_NONE;
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_GUILDINFO);

#ifdef CSK_MOD_MOVE_COMMAND_WINDOW
        g_pMoveCommandWindow->SetCastleOwner(false);
#endif  // CSK_MOD_MOVE_COMMAND_WINDOW
    }
    else if (Data->Value == 5)
    {
        SocketClient->ToGameServer()->SendGuildListRequest();
    }
}

void ReceiveCreateGuildInterface(const BYTE* ReceiveBuffer)
{
    g_pNewUISystem->Show(SEASON3B::INTERFACE_NPCGUILDMASTER);
}

void ReceiveCreateGuildMasterInterface(const BYTE* ReceiveBuffer) {}

void ReceiveDeleteGuildViewport(const BYTE* ReceiveBuffer)
{
    auto Data  = (LPPHEADER_DEFAULT_KEY)ReceiveBuffer;
    int  Key   = ((int)(Data->KeyH & 0x7f) << 8) + Data->KeyL;
    int  Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
    {
        return;
    }
    CHARACTER* c = &CharactersClient[Index];

    c->GuildStatus               = -1;
    c->GuildType                 = 0;
    c->ProtectGuildMarkWorldTime = 0.0f;
    c->GuildRelationShip         = 0;
    c->GuildMarkIndex            = -1;

    g_nGuildMemberCount = -1;

    g_pNewUISystem->Hide(SEASON3B::INTERFACE_GUILDINFO);
}

void ReceiveCreateGuildResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_GUILD_CREATE_RESULT)ReceiveBuffer;
    PublishHaptic(Network::Server::HapticForResult(Network::Server::ResultOperation::GuildCreate, Data->Value));
    switch (Data->Value)
    {
        case 0:
            g_pSystemLogBox->AddText(I18N::Game::TheGuildNameAlreadyExists, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 2:
            g_pSystemLogBox->AddText(I18N::Game::GuildNameMustBeAtLeast4Characters, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 3:
            g_pSystemLogBox->AddText(I18N::Game::YouAreAlreadyInAGuild518, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 4:
            g_pSystemLogBox->AddText(I18N::Game::NoSpaceAllowedInGuildNames, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 5:
            g_pSystemLogBox->AddText(I18N::Game::NoSymbolsAllowedInGuildNames, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 6:
            g_pSystemLogBox->AddText(I18N::Game::ReservedName, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 1:
            memset(InputText[0], 0, MAX_USERNAME_SIZE);
            InputLength[0]  = 0;
            InputTextMax[0] = MAX_USERNAME_SIZE;

            g_pNewUISystem->Hide(SEASON3B::INTERFACE_NPCGUILDMASTER);

            MouseUpdateTime    = 0;
            MouseUpdateTimeMax = 6;
            break;
    }
}

bool    EnableGuildWar = false;
int     GuildWarIndex  = -1;
wchar_t GuildWarName[8 + 1];
int     GuildWarScore[2];

bool    EnableSoccer   = false;
BYTE    HeroSoccerTeam = 0;
int     SoccerTime;
wchar_t SoccerTeamName[2][8 + 1];
bool    SoccerObserver = false;

void ReceiveDeclareWar(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_WAR)ReceiveBuffer;
    memset(GuildWarName, 0, sizeof GuildWarName);
    CMultiLanguage::ConvertFromUtf8(GuildWarName, Data->Name, 8);

    if (Data->Type == 1)
    {
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CBattleSoccerMsgBoxLayout));
    }
    else
    {
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGuildWarMsgBoxLayout));
    }
}

void ReceiveDeclareWarResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;
    switch (Data->Value)
    {
        case 0:
            g_pSystemLogBox->AddText(I18N::Game::ThatGuildDoesNotExist, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 1:
            g_pSystemLogBox->AddText(I18N::Game::YouHaveDeclaredAGuildWar, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 2:
            g_pSystemLogBox->AddText(I18N::Game::TheOpposingGuildMasterIsNotInTheGame, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 3:
            g_pSystemLogBox->AddText(I18N::Game::ThatGuildDoesNotExist, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 4:
            g_pSystemLogBox->AddText(I18N::Game::YouCanNotDeclareAGuildWarNow, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 5:
            g_pSystemLogBox->AddText(I18N::Game::OnlyGuildMastersCanDeclareAGuildWar, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 6:
            g_pSystemLogBox->AddText(I18N::Game::YourRequestForAGuildWarIsRefused, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
    }
    if (Data->Value != 1 && !EnableGuildWar)
    {
        InitGuildWar();
    }
}

void ReceiveGuildBeginWar(const BYTE* ReceiveBuffer)
{
    auto Data      = (LPPRECEIVE_WAR)ReceiveBuffer;
    EnableGuildWar = true;

    wchar_t Text[100]{};
    memset(GuildWarName, 0, sizeof GuildWarName);
    CMultiLanguage::ConvertFromUtf8(GuildWarName, Data->Name, 8);

    if (Data->Type == 0)
    {
        mu_swprintf_trunc(Text, I18N::Game::AGuildWarAgainstSGuildHasStarted, GuildWarName);
    }
    else
    {
        mu_swprintf_trunc(Text, I18N::Game::ABattleSoccerHasStartedWithSGuild, GuildWarName);
        EnableSoccer = true;
    }

    UI::Notices::Create(Text, 1);
    HeroSoccerTeam = Data->Team;

    for (int i = 0; i < MARK_EDIT; i++)
    {
        MARK_t* p = &GuildMark[i];
        if (wcscmp(p->GuildName, GuildWarName) == 0)
        {
            GuildWarIndex = i;
            break;
        }
    }
    if (GuildWarIndex >= 0)
    {
        for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
        {
            CHARACTER* c = &CharactersClient[i];
            GuildTeam(c);
        }
    }
    SetActionClass(Hero, &Hero->Object, PLAYER_RUSH1, AT_RUSH1);
    SendRequestAction(Hero->Object, AT_RUSH1);

    g_pNewUISystem->Show(SEASON3B::INTERFACE_BATTLE_SOCCER_SCORE);

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x62 [ReceiveGuildBeginWar(%d)]", Data->Team);
}

void ReceiveGuildEndWar(const BYTE* ReceiveBuffer)
{
    auto    Data = (LPPHEADER_DEFAULT)ReceiveBuffer;
    wchar_t Text[100]{};
    int     Win = 0;
    switch (Data->Value)
    {
        case 0:
            CopyWideTrunc(Text, I18N::Game::YouHaveLostTheGuildWar);
            break;
        case 1:
            CopyWideTrunc(Text, I18N::Game::YouHaveWonTheGuildWar);
            Win = 2;
            break;
        case 2:
            CopyWideTrunc(Text, I18N::Game::YouHaveWonTheGuildWarOpposingGuildMasterLeft);
            Win = 2;
            break;
        case 3:
            CopyWideTrunc(Text, I18N::Game::YouHaveLostTheGuildWarGuildMasterLeft);
            break;
        case 4:
            CopyWideTrunc(Text, I18N::Game::YouHaveWonTheGuildWarOpposingGuildDisbanded);
            Win = 2;
            break;
        case 5:
            CopyWideTrunc(Text, I18N::Game::YouHaveLostTheGuildWarGuildDisbanded);
            break;
        case 6:
            CopyWideTrunc(Text, I18N::Game::Tied);
            Win = 1;
            break;
        default:
            Text[0] = L'\0';
            break;
    }

    g_wtMatchTimeLeft.m_Time = 0;

#ifndef GUILD_WAR_EVENT
    UI::Notices::Create(Text, 1);
#endif

    EnableGuildWar = false;
    EnableSoccer   = false;

    GuildWarIndex   = -1;
    GuildWarName[0] = 0;
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c = &CharactersClient[i];
        GuildTeam(c);
    }
    switch (Win)
    {
        case 2:
            SetActionClass(Hero, &Hero->Object, PLAYER_WIN1, AT_WIN1);
            SendRequestAction(Hero->Object, AT_WIN1);
            break;
        case 0:
            SetActionClass(Hero, &Hero->Object, PLAYER_CRY1, AT_CRY1);
            SendRequestAction(Hero->Object, AT_CRY1);
            break;
    }

    g_pNewUISystem->Hide(SEASON3B::INTERFACE_BATTLE_SOCCER_SCORE);
}

void ReceiveGuildWarScore(const BYTE* ReceiveBuffer)
{
    auto Data      = (LPPRECEIVE_WAR_SCORE)ReceiveBuffer;
    EnableGuildWar = true;

#ifdef GUILD_WAR_EVENT
    int t1 = Data->Score1 - GuildWarScore[0];
    int t2 = Data->Score2 - GuildWarScore[1];
    if (t1 == 20 || t2 == 20)
    {
        if (t1 > t2)
            g_iGoalEffect = 1;
        else
            g_iGoalEffect = 2;
    }
#endif

    GuildWarScore[0] = Data->Score1;
    GuildWarScore[1] = Data->Score2;
}

void ReceiveGuildIDViewport(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PWHEADER_DEFAULT_WORD>(ReceiveBuffer);
    if (Data == nullptr)
    {
        return;
    }
    int Offset = sizeof(PWHEADER_DEFAULT_WORD);
    for (int i = 0; i < Data->Value; ++i)
    {
        if (static_cast<size_t>(Offset) + sizeof(PRECEIVE_GUILD_ID) > ReceiveBuffer.size())
        {
            break;
        }
        auto Data2    = reinterpret_cast<const PRECEIVE_GUILD_ID*>(ReceiveBuffer.data() + Offset);
        Offset += sizeof(PRECEIVE_GUILD_ID);
        int  GuildKey = Data2->GuildKey;
        int  Key      = ((int)(Data2->KeyH & 0x7f) << 8) + Data2->KeyL;
        int  Index    = FindCharacterIndex(Key);
        if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
        {
            continue;
        }
        CHARACTER* c = &CharactersClient[Index];

        c->GuildStatus       = Data2->GuildStatus;
        c->GuildType         = Data2->GuildType;
        c->GuildRelationShip = Data2->GuildRelationShip;

#ifdef CSK_MOD_MOVE_COMMAND_WINDOW
        g_pMoveCommandWindow->SetCastleOwner((bool)Data2->btCastleOwner);
#endif  // CSK_MOD_MOVE_COMMAND_WINDOW

        if (g_GuildCache.IsExistGuildMark(GuildKey))
            c->GuildMarkIndex = g_GuildCache.GetGuildMarkIndex(GuildKey);
        else
        {
            SocketClient->ToGameServer()->SendGuildInfoRequest(GuildKey);
            c->GuildMarkIndex = g_GuildCache.MakeGuildMarkIndex(GuildKey);
        }

        GuildTeam(c);

        if (gMapManager.WorldActive == WD_30BATTLECASTLE)
        {
            if (g_pSiegeWarfare)
            {
                if (g_pSiegeWarfare->IsCreated() == false)
                {
                    g_pSiegeWarfare->InitMiniMapUI();
                    g_pSiegeWarfare->SetGuildData(Hero);
                    g_pSiegeWarfare->CreateMiniMapUI();
                }
            }
        }
    }
}

void ReceiveGuildInfo(const BYTE* ReceiveBuffer)
{
    auto Data  = (LPPPRECEIVE_GUILDINFO)ReceiveBuffer;
    int  Index = g_GuildCache.SetGuildMark(Data->GuildKey, Data->UnionName, Data->GuildName, Data->Mark);
}

// 길드직책을 임명/변경/해제 결과
void ReceiveGuildAssign(const BYTE* ReceiveBuffer)
{
    wchar_t szTemp[MAX_GLOBAL_TEXT_STRING] = L"Invalid GuildAssign";
    auto    pData                          = (LPPRECEIVE_GUILD_ASSIGN)ReceiveBuffer;
    if (pData->byResult == 0x01)
    {
        switch (pData->byType)
        {
            case 0x01:
                CopyWideTrunc(szTemp, I18N::Game::Appointed);
                break;
            case 0x02:
                CopyWideTrunc(szTemp, I18N::Game::Changed);
                break;
            case 0x03:
                CopyWideTrunc(szTemp, I18N::Game::Cancelled);
                break;
            default:
                assert(!"Packet(0xE1)");
                break;
        }
    }
    else
    {
        switch (pData->byResult)
        {
            case GUILD_ANS_NOTEXIST_GUILD:
                CopyWideTrunc(szTemp, I18N::Game::ThatGuildDoesNotExist);
                break;
            case GUILD_ANS_NOTEXIST_PERMISSION:
                CopyWideTrunc(szTemp, I18N::Game::NoAuthorization);
                break;
            case GUILD_ANS_NOTEXIST_EXTRA_STATUS:
                CopyWideTrunc(szTemp, I18N::Game::CanNoLongerBeAppointed);
                break;
            case GUILD_ANS_NOTEXIST_EXTRA_TYPE:
                CopyWideTrunc(szTemp, I18N::Game::WrongAppointment);
                break;
            default:
                assert(!"Packet(0xE1)");
                break;
        }
    }
    g_pSystemLogBox->AddText(szTemp, SEASON3B::TYPE_SYSTEM_MESSAGE);
}

void ReceiveGuildRelationShip(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_GUILD_RELATIONSHIP)ReceiveBuffer;

    g_pGuildInfoWindow->ReceiveGuildRelationShip(pData->byRelationShipType, pData->byRequestType,
                                                 pData->byTargetUserIndexH, pData->byTargetUserIndexL);
}

void ReceiveGuildRelationShipResult(const BYTE* ReceiveBuffer)
{
    wchar_t szTemp[MAX_GLOBAL_TEXT_STRING] = L"Invalid GuildRelationShipResult";
    auto    pData                          = (LPPMSG_GUILD_RELATIONSHIP_RESULT)ReceiveBuffer;
    if (pData->byResult == 0x01)
    {
        if (pData->byRelationShipType == 0x01)
        {
            if (pData->byRequestType == 0x01)
            {
                CopyWideTrunc(szTemp, I18N::Game::GuildAllianceRegistrationIsSuccessful);
            }
            else if (pData->byRequestType == 0x02)
            {
                CopyWideTrunc(szTemp, I18N::Game::GuildAllianceWithdrawalIsSuccessful);
            }
            else if (pData->byRequestType == 0x10)
            {
                CopyWideTrunc(szTemp, I18N::Game::DisbandOfAllianceGuildOrRequest);
            }
        }
        else
        {
            if (pData->byRequestType == 0x01)
                CopyWideTrunc(szTemp, I18N::Game::HostileGuildIsConnected);
            else
                CopyWideTrunc(szTemp, I18N::Game::HostileGuildIsDisconnected);
        }
    }
    else if (pData->byResult == 0)
    {
        CopyWideTrunc(szTemp, I18N::Game::Failed);
    }
    else
    {
        switch (pData->byResult)
        {
            case GUILD_ANS_UNIONFAIL_BY_CASTLE:
                CopyWideTrunc(szTemp, I18N::Game::AllianceFunctionWillBeRestrictedDueToTheCastleSiege);
                break;
            case GUILD_ANS_NOTEXIST_PERMISSION:
                CopyWideTrunc(szTemp, I18N::Game::NoAuthorization);
                break;
            case GUILD_ANS_EXIST_RELATIONSHIP_UNION:
                CopyWideTrunc(szTemp, I18N::Game::AllianceGuild);
                break;
            case GUILD_ANS_EXIST_RELATIONSHIP_RIVAL:
                CopyWideTrunc(szTemp, I18N::Game::HostileGuild);
                break;
            case GUILD_ANS_EXIST_UNION:
                CopyWideTrunc(szTemp, I18N::Game::GuildAllianceExists);
                break;
            case GUILD_ANS_EXIST_RIVAL:
                CopyWideTrunc(szTemp, I18N::Game::HostileGuildExists);
                break;
            case GUILD_ANS_NOTEXIST_UNION:
                CopyWideTrunc(szTemp, I18N::Game::GuildAllianceDoesNotExist);
                break;
            case GUILD_ANS_NOTEXIST_RIVAL:
                CopyWideTrunc(szTemp, I18N::Game::HostileGuildDoesNotExist);
                break;
            case GUILD_ANS_NOT_UNION_MASTER:
                CopyWideTrunc(szTemp, I18N::Game::NotAMasterOfGuildAlliance);
                break;
            case GUILD_ANS_NOT_GUILD_RIVAL:
                CopyWideTrunc(szTemp, I18N::Game::Income);
                break;
            case GUILD_ANS_CANNOT_BE_UNION_MASTER_GUILD:
                CopyWideTrunc(szTemp, I18N::Game::IncompleteRequirementsForCreatingAGuildAlliance);
                break;
            case GUILD_ANS_EXCEED_MAX_UNION_MEMBER:
                CopyWideTrunc(szTemp, I18N::Game::MaximumNoOfGuildAllianceIs7);
                break;
            case GUILD_ANS_CANCEL_REQUEST:
                CopyWideTrunc(szTemp, I18N::Game::RequestHasBeenCancelled);
                break;
#ifdef ASG_ADD_GENS_SYSTEM
            case GUILD_ANS_UNION_MASTER_NOT_GENS:
                CopyWideTrunc(szTemp, I18N::Game::TheAllianceMasterHasNotJoinedTheGens);
                break;
            case GUILD_ANS_GUILD_MASTER_NOT_GENS:
                CopyWideTrunc(szTemp, I18N::Game::TheGuildMasterHasNotJoinedTheGens);
                break;
            case GUILD_ANS_UNION_MASTER_DISAGREE_GENS:
                CopyWideTrunc(szTemp, I18N::Game::YouAreWithADifferentGensThanTheAllianceMaster);
                break;
#endif  // ASG_ADD_GENS_SYSTEM
            default:
                assert(!"Packet (0xE6)");
                break;
        }
    }
    g_pSystemLogBox->AddText(szTemp, SEASON3B::TYPE_SYSTEM_MESSAGE);

    int nCharKey = MAKEWORD(pData->byTargetUserIndexL, pData->byTargetUserIndexH);
    if (nCharKey == HeroKey && pData->byResult == 0x01 && pData->byRelationShipType == 0x01 &&
        pData->byRequestType == 0x02 && Hero != nullptr && Hero->GuildMarkIndex >= 0 &&
        Hero->GuildMarkIndex < MARK_EDIT)
    {
        GuildMark[Hero->GuildMarkIndex].UnionName[0] = 0;
    }
}

void ReceiveBanUnionGuildResult(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_BAN_UNIONGUILD)ReceiveBuffer;
    if (pData->byResult == 0x01)
    {
        if (g_pGuildInfoWindow->GetUnionCount() > 2)
        {
            SocketClient->ToGameServer()->SendRequestAllianceList();
        }
        g_pGuildInfoWindow->UnionGuildClear();
    }
    else if (pData->byResult == 0)
    {
        g_pSystemLogBox->AddText(I18N::Game::Failed, SEASON3B::TYPE_SYSTEM_MESSAGE);
    }
}

void ReceiveUnionViewportNotify(std::span<const BYTE> ReceiveBuffer)
{
    auto pData = safe_cast<PMSG_UNION_VIEWPORT_NOTIFY_COUNT>(ReceiveBuffer);
    if (pData == nullptr)
    {
        return;
    }
    int Offset = sizeof(PMSG_UNION_VIEWPORT_NOTIFY_COUNT);
    for (int i = 0; i < pData->byCount; ++i)
    {
        if (static_cast<size_t>(Offset) + sizeof(PMSG_UNION_VIEWPORT_NOTIFY) > ReceiveBuffer.size())
        {
            break;
        }
        auto pData2 = reinterpret_cast<const PMSG_UNION_VIEWPORT_NOTIFY*>(ReceiveBuffer.data() + Offset);
        Offset += sizeof(PMSG_UNION_VIEWPORT_NOTIFY);

        int nGuildMarkIndex = g_GuildCache.GetGuildMarkIndex(pData2->nGuildKey);
        if (nGuildMarkIndex >= 0 && nGuildMarkIndex < MARK_EDIT)
        {
            memset(GuildMark[nGuildMarkIndex].UnionName, 0, sizeof(GuildMark[nGuildMarkIndex].UnionName));
            CMultiLanguage::ConvertFromUtf8(GuildMark[nGuildMarkIndex].UnionName, pData2->szUnionName, MAX_GUILDNAME);
        }

        int nCharKey   = MAKEWORD(pData2->byKeyL, pData2->byKeyH);
        int nCharIndex = FindCharacterIndex(nCharKey);
        if (nCharIndex >= 0 && nCharIndex < MAX_CHARACTERS_CLIENT)
        {
            CharactersClient[nCharIndex].GuildRelationShip = pData2->byGuildRelationShip;
        }
    }
}

void ReceiveUnionList(std::span<const BYTE> ReceiveBuffer)
{
    auto pData = safe_cast<PMSG_UNIONLIST_COUNT>(ReceiveBuffer);
    if (pData == nullptr)
    {
        return;
    }
    g_pGuildInfoWindow->UnionGuildClear();
    if (pData->byResult == 1)
    {
        int Offset = sizeof(PMSG_UNIONLIST_COUNT);
        for (int i = 0; i < pData->byCount; ++i)
        {
            if (static_cast<size_t>(Offset) + sizeof(PMSG_UNIONLIST) > ReceiveBuffer.size())
            {
                break;
            }
            auto pData2 = reinterpret_cast<const PMSG_UNIONLIST*>(ReceiveBuffer.data() + Offset);
            Offset += sizeof(PMSG_UNIONLIST);

            BYTE tmp[64];
            for (int j = 0; j < 64; ++j)
            {
                if (j % 2 == 0)
                    tmp[j] = (pData2->GuildMark[j / 2] >> 4) & 0x0f;
                else
                    tmp[j] = pData2->GuildMark[j / 2] & 0x0f;
            }

            wchar_t guildName[MAX_GUILDNAME + 1]{};
            CMultiLanguage::ConvertFromUtf8(guildName, pData2->szGuildName, MAX_GUILDNAME);

            g_pGuildInfoWindow->AddUnionList(tmp, guildName, pData2->byMemberCount);
        }
    }
}
