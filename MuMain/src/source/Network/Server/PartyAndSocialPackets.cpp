// 职责：队伍、聊天、好友与信件。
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

static bool IsVisibleChatOperator(const wchar_t* sender)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; ++i)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT* o = &c->Object;
        if (!o->Live || o->Kind != KIND_PLAYER)
            continue;
        const bool hasOperatorBadge = g_isCharacterBuff(o, eBuff_GMEffect) ||
                                      c->CtlCode == CTLCODE_20OPERATOR || c->CtlCode == CTLCODE_08OPERATOR;
        if (hasOperatorBadge && wcscmp(c->ID, sender) == 0)
            return true;
    }
    return false;
}

static void DisplayWorldChat(wchar_t* sender, wchar_t* text)
{
    if (text[0] == L'~')
    {
        wmemmove(text, text + 1, wcslen(text + 1) + 1);
        g_pChatListBox->AddText(sender, text, SEASON3B::TYPE_PARTY_MESSAGE);
        return;
    }
    if (text[0] == L'@' && text[1] == L'@')
    {
        wmemmove(text, text + 2, wcslen(text + 2) + 1);
        g_pChatListBox->AddText(sender, text, SEASON3B::TYPE_UNION_MESSAGE);
        return;
    }
    if (text[0] == L'@')
    {
        wmemmove(text, text + 1, wcslen(text + 1) + 1);
        g_pChatListBox->AddText(sender, text, SEASON3B::TYPE_GUILD_MESSAGE);
        return;
    }
    if (text[0] == L'$')
    {
        wmemmove(text, text + 1, wcslen(text + 1) + 1);
        g_pChatListBox->AddText(sender, text, SEASON3B::TYPE_GENS_MESSAGE);
        return;
    }

    const bool privateBanner = text[0] == L'#';
    if (privateBanner)
        wmemmove(text, text + 1, wcslen(text + 1) + 1);

    if (IsVisibleChatOperator(sender))
    {
        UI::Chat::AssignChat(sender, text);
        g_pChatListBox->AddText(sender, text, SEASON3B::TYPE_GM_MESSAGE);
        return;
    }
    if (privateBanner)
    {
        UI::Chat::AssignChat(sender, text, 1);
        return;
    }
    UI::Chat::AssignChat(sender, text);
    g_pChatListBox->AddText(sender, text, SEASON3B::TYPE_CHAT_MESSAGE);
}

void ReceiveChat(std::span<const BYTE> ReceiveBuffer)
{
    if (SceneFlag == LOG_IN_SCENE)
    {
        g_ErrorReport.Write(L"Send Request Server List.\r\n");
        SocketClient->ToConnectServer()->SendServerListRequest();
        return;
    }

    constexpr size_t chatOffset = offsetof(PCHATING, ChatText);
    if (ReceiveBuffer.size() < chatOffset)
        return;

    auto Data = reinterpret_cast<const PCHATING*>(ReceiveBuffer.data());

    wchar_t ID[MAX_USERNAME_SIZE + 1]{};
    CMultiLanguage::ConvertFromUtf8(ID, Data->ID, MAX_USERNAME_SIZE);
    ID[MAX_USERNAME_SIZE] = L'\0';

    const int maxChatBytes = static_cast<int>(std::min<size_t>(ReceiveBuffer.size() - chatOffset, MAX_CHAT_SIZE));
    wchar_t   Text[MAX_CHAT_SIZE + 1]{};
    if (maxChatBytes > 0)
    {
        CMultiLanguage::ConvertFromUtf8(Text, Data->ChatText, maxChatBytes);
    }
    Text[MAX_CHAT_SIZE] = L'\0';

    DisplayWorldChat(ID, Text);
}

void ReceiveChatWhisper(const std::span<const BYTE> Packet)
{
    if (g_pChatInputBox->IsBlockWhisper() == true)
    {
        return;
    }

    // PCHATING declares the message as its maximum array, while the wire format is variable
    // length. Using sizeof(PCHATING) as a lower bound rejected every ordinary short whisper.
    constexpr int WhisperFixedSize = static_cast<int>(sizeof(PBMSG_HEADER)) + MAX_USERNAME_SIZE;
    if (Packet.size() < static_cast<size_t>(WhisperFixedSize) + 1)
    {
        g_ErrorReport.Write(L"Rejected whisper packet shorter than %d bytes.\r\n", WhisperFixedSize + 1);
        return;
    }

    auto Data = (LPPCHATING)Packet.data();

    const int messageSize = static_cast<int>(Data->Header.Size) - WhisperFixedSize;
    const int receivedMessageSize = static_cast<int>(Packet.size()) - WhisperFixedSize;
    if (messageSize <= 0 || messageSize > MAX_CHAT_SIZE || messageSize > receivedMessageSize)
    {
        g_ErrorReport.Write(L"Rejected whisper packet with invalid message size %d (received %d).\r\n",
                            messageSize, receivedMessageSize);
        return;
    }

    wchar_t ID[MAX_USERNAME_SIZE + 1]{};
    CMultiLanguage::ConvertFromUtf8(ID, Data->ID, MAX_USERNAME_SIZE);
    ID[MAX_USERNAME_SIZE] = L'\0';

    wchar_t Text[MAX_CHAT_SIZE + 1]{};
    int textLength = CMultiLanguage::ConvertFromUtf8(Text, Data->ChatText, messageSize);
    if (textLength < 0)
    {
        textLength = 0;
    }

    Text[std::min<size_t>(static_cast<size_t>(textLength), MAX_CHAT_SIZE)] = L'\0';

    UI::Chat::Whisper::Register(10, ID);

    if (g_pOption->IsWhisperSound())
    {
        PlayBuffer(SOUND_WHISPER);
    }

    g_pChatListBox->AddText(ID, Text, SEASON3B::TYPE_WHISPER_MESSAGE);
}

void ReceiveChatWhisperResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;
    switch (Data->Value)
    {
        case 0: {
            g_pChatListBox->AddText(ChatWhisperID, I18N::Game::NoUsers, SEASON3B::TYPE_ERROR_MESSAGE,
                                    SEASON3B::TYPE_WHISPER_MESSAGE);
        }
    }
}

void ReceiveChatKey(std::span<const BYTE> ReceiveBuffer)
{
    constexpr size_t chatOffset = offsetof(PCHATING_KEY, ChatText);
    if (ReceiveBuffer.size() < chatOffset || Hero == nullptr)
        return;

    auto Data  = reinterpret_cast<const PCHATING_KEY*>(ReceiveBuffer.data());
    int  Key   = ((int)(Data->KeyH) << 8) + Data->KeyL;
    int  Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
        return;

    if (Hero->GuildStatus == G_MASTER && wcscmp(CharactersClient[Index].ID, L"길드 마스터") == 0)
    {
        g_pNewUISystem->Show(SEASON3B::INTERFACE_NPCGUILDMASTER);

        GuildInputEnable = true;
        InputEnable      = false;
        ClearInput(FALSE);
        InputTextMax[0] = 8;
        InputNumber     = 0;

        if (Hero->GuildMarkIndex == -1)
            Hero->GuildMarkIndex = MARK_EDIT;
        return;
    }

    const int maxChatBytes =
        static_cast<int>(std::min<size_t>(ReceiveBuffer.size() - chatOffset, sizeof(Data->ChatText)));
    wchar_t ChatText[sizeof Data->ChatText + 1]{};
    if (maxChatBytes > 0)
    {
        CMultiLanguage::ConvertFromUtf8(ChatText, Data->ChatText, maxChatBytes);
    }
    UI::Chat::CreateChat(CharactersClient[Index].ID, ChatText, &CharactersClient[Index]);
}

void ReceiveNotice(std::span<const BYTE> ReceiveBuffer)
{
    constexpr size_t noticeOffset = offsetof(PRECEIVE_NOTICE, Notice);
    if (ReceiveBuffer.size() < noticeOffset)
        return;

    auto      Data           = reinterpret_cast<const PRECEIVE_NOTICE*>(ReceiveBuffer.data());
    const int maxNoticeBytes =
        static_cast<int>(std::min<size_t>(ReceiveBuffer.size() - noticeOffset, sizeof(Data->Notice)));
    wchar_t Text[256]{};
    if (maxNoticeBytes > 0)
    {
        CMultiLanguage::ConvertFromUtf8(Text, Data->Notice, maxNoticeBytes);
    }

    if (Data->Result == 0)
    {
        const auto localizedText = UI::Notices::LocalizeServerNotice(Text);
        UI::Notices::Create(localizedText.c_str(), 0);
    }
    else if (Data->Result == 1)
    {
        if (CHARACTER_SCENE != SceneFlag)
        {
            g_pSystemLogBox->AddText(Text, SEASON3B::TYPE_SYSTEM_MESSAGE);
            EnableUse = 0;
        }
        else
        {
            CUIMng& rUIMng = CUIMng::Instance();
            rUIMng.AddServerMsg(Text);
        }
    }
    else if (Data->Result == 2)
    {
        wchar_t FullText[300]{0};
        mu_swprintf_trunc(FullText, I18N::Game::NoticeForGuildMembersS, Text);
        UI::Notices::Create(FullText, 1);
        g_pGuildInfoWindow->AddGuildNotice(Text);
    }
    else if (Data->Result >= 10 && Data->Result <= 15)
    {
        if (Text[0] != L'\0')
        {
            g_pSlideHelpMgr->AddSlide(Data->Count, Data->Delay, Text, Data->Result - 10, Data->Speed / 10.0f,
                                      Data->Color);
        }
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x0D [ReceiveNotice(%ls)]", Text);
}

void ReceiveParty(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT_KEY)ReceiveBuffer;
    PartyKey  = ((int)(Data->KeyH) << 8) + Data->KeyL;

    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CPartyMsgBoxLayout));
}

void ReceivePartyResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;
    PublishHaptic(Network::Server::HapticForResult(Network::Server::ResultOperation::Party, Data->Value));
    switch (Data->Value)
    {
        case 0:
            g_pSystemLogBox->AddText(I18N::Game::CreatingAPartyHasFailed, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 1:
            g_pSystemLogBox->AddText(I18N::Game::YourRequestHasBeenDenied, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 2:
            g_pSystemLogBox->AddText(I18N::Game::PartyIsFull, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 3:
            g_pSystemLogBox->AddText(I18N::Game::TheUserHasLeftTheGame, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 4:
            g_pSystemLogBox->AddText(I18N::Game::TheUserIsAlreadyInAnotherParty, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 5:
            g_pSystemLogBox->AddText(I18N::Game::YouHaveJustLeftTheParty, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 6:
            g_pSystemLogBox->AddText(I18N::Game::YouCannotFormAPartyWithAMemberOfTheOpposingGens,
                                     SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 7:
            g_pSystemLogBox->AddText(I18N::Game::YouCannotFormAPartyWithinABattleZone, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
        case 8:
            g_pSystemLogBox->AddText(I18N::Game::PartiesAreNotActivatedWithinABattleZone, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
    }
}

void ReceivePartyList(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PRECEIVE_PARTY_LISTS>(ReceiveBuffer);
    if (Data == nullptr)
    {
        return;
    }
    const size_t maxByPacket = (ReceiveBuffer.size() - sizeof(PRECEIVE_PARTY_LISTS)) / sizeof(PRECEIVE_PARTY_LIST);
    const auto declaredCount = static_cast<size_t>(Data->Count);
    const int count = static_cast<int>(std::min<size_t>({declaredCount, MAX_PARTYS, maxByPacket}));

    int Offset  = sizeof(PRECEIVE_PARTY_LISTS);
    PartyNumber = count;
    for (int i = 0; i < count; i++)
    {
        auto     Data2 = reinterpret_cast<const PRECEIVE_PARTY_LIST*>(ReceiveBuffer.data() + Offset);
        PARTY_t* p     = &Party[i];
        memset(p->Name, 0, sizeof(p->Name));
        CMultiLanguage::ConvertFromUtf8(p->Name, Data2->ID, MAX_USERNAME_SIZE);
        p->Name[MAX_USERNAME_SIZE] = 0;
        p->Number                  = Data2->Number;
        p->Map                     = Data2->Map;
        p->x                       = Data2->x;
        p->y                       = Data2->y;
        p->currHP                  = Data2->currHP;
        p->maxHP                   = Data2->maxHP;
        Offset += sizeof(PRECEIVE_PARTY_LIST);
    }

    for (int i = count; i < MAX_PARTYS; i++)
    {
        memset(&Party[i], 0, sizeof(PARTY_t));
        Party[i].index = -1;
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x42 [ReceivePartyList(partynum : %d)]", count);
}

void ReceivePartyInfo(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PRECEIVE_PARTY_INFOS>(ReceiveBuffer);
    if (Data == nullptr)
    {
        return;
    }
    const size_t maxByPacket = (ReceiveBuffer.size() - sizeof(PRECEIVE_PARTY_INFOS)) / sizeof(PRECEIVE_PARTY_INFO);
    const auto declaredCount = static_cast<size_t>(Data->Count);
    const int count = static_cast<int>(std::min<size_t>({declaredCount, MAX_PARTYS, maxByPacket}));

    int Offset = sizeof(PRECEIVE_PARTY_INFOS);
    for (int i = 0; i < count; i++)
    {
        auto    Data2  = reinterpret_cast<const PRECEIVE_PARTY_INFO*>(ReceiveBuffer.data() + Offset);
        wchar_t stepHP = Data2->value & 0xf;

        PARTY_t* p = &Party[i];

        p->stepHP = std::min<int>(10, std::max<int>(0, stepHP));

        Offset += sizeof(PRECEIVE_PARTY_INFO);
    }
}

void ReceivePartyLeave(const BYTE* ReceiveBuffer)
{
    PartyNumber = 0;
    memset(Party, 0, sizeof(Party));
    for (int i = 0; i < MAX_PARTYS; i++)
    {
        Party[i].index = -1;
    }
    g_pSystemLogBox->AddText(I18N::Game::YouHaveJustLeftTheParty, SEASON3B::TYPE_ERROR_MESSAGE);

    if (g_iFollowCharacter >= 0)
    {
        g_iFollowCharacter = -1;
    }
}

void ReceivePartyGetItem(const BYTE* ReceiveBuffer)
{
    auto Data  = (LPPRECEIVE_GETITEMINFO_FOR_PARTY)ReceiveBuffer;
    int  Key   = ((int)(Data->KeyH) << 8) + Data->KeyL;
    int  Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
    {
        return;
    }
    CHARACTER* c = &CharactersClient[Index];
    if (Hero == c)
        return;

    int     itemType      = Data->ItemInfo & 0x01fff;
    wchar_t itemName[100] = {
        0,
    };
    wchar_t Text[200] = {
        0,
    };

    if ((Data->ItemInfo & 0x10000))
        mu_swprintf_trunc(itemName, L"%ls ", I18N::Game::Excellent);
    else if ((Data->ItemInfo & 0x20000))
        mu_swprintf_trunc(itemName, L"%ls ", I18N::Game::Set);

    int itemLevel = Data->ItemLevel;
    GetItemName(itemType, itemLevel, Text);
    AppendWideTrunc(itemName, Text);
    if ((Data->ItemInfo & 0x02000))
        AppendWideTrunc(itemName, I18N::Game::Skill);
    if ((Data->ItemInfo & 0x08000))
        AppendWideTrunc(itemName, I18N::Game::Option);
    if ((Data->ItemInfo & 0x04000))
        AppendWideTrunc(itemName, I18N::Game::Luck);

    mu_swprintf_trunc(Text, L"%ls : %ls %ls", c->ID, itemName, I18N::Game::Obtained);

    g_pSystemLogBox->AddText(Text, SEASON3B::TYPE_SYSTEM_MESSAGE);
}

extern int ErrorMessage;

void ReceiveSoccerTime(const BYTE* ReceiveBuffer)
{
    auto Data  = (LPPRECEIVE_SOCCER_TIME)ReceiveBuffer;
    SoccerTime = Data->Time;
}

void ReceiveSoccerScore(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_SOCCER_SCORE)ReceiveBuffer;
    CMultiLanguage::ConvertFromUtf8(SoccerTeamName[0], Data->Name1, MAX_GUILDNAME);
    CMultiLanguage::ConvertFromUtf8(SoccerTeamName[1], Data->Name2, MAX_GUILDNAME);
    GuildWarScore[0] = Data->Score1;
    GuildWarScore[1] = Data->Score2;

    if (GuildWarScore[0] != 255)
    {
        SoccerObserver = true;
        g_pNewUISystem->Show(SEASON3B::INTERFACE_BATTLE_SOCCER_SCORE);
    }
    else
    {
        SoccerObserver = false;
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_BATTLE_SOCCER_SCORE);
    }

    vec3_t Position, Angle, Light;
    Position[0] = (float)(Hero->PositionX + 0.5f) * TERRAIN_SCALE;
    Position[1] = (float)(Hero->PositionY + 0.5f) * TERRAIN_SCALE;
    Position[2] = RequestTerrainHeight(Position[0], Position[1]);
    ZeroMemory(Angle, sizeof(Angle));
    Light[0] = Light[1] = Light[2] = 1.0f;
    CreateEffect(BITMAP_FIRECRACKERRISE, Position, Angle, Light);
}

void ReceiveSoccerGoal(const BYTE* ReceiveBuffer)
{
    auto    Data = (LPPHEADER_DEFAULT)ReceiveBuffer;
    wchar_t Text[100]{};
    if (Data->Value == HeroSoccerTeam)
    {
        const wchar_t* heroGuildName =
            (Hero != nullptr && Hero->GuildMarkIndex >= 0 && Hero->GuildMarkIndex < MARK_EDIT)
                ? GuildMark[Hero->GuildMarkIndex].GuildName
                : L"";
        mu_swprintf_trunc(Text, I18N::Game::SGuildWinsAPoint, heroGuildName);
    }
    else
    {
        mu_swprintf_trunc(Text, I18N::Game::SGuildWinsAPoint, GuildWarName);
    }
    g_pSystemLogBox->AddText(Text, SEASON3B::TYPE_SYSTEM_MESSAGE);
}

int g_iMaxLetterCount = 0;

void ReceiveFriendList(std::span<const BYTE> ReceiveBuffer)
{
    auto Header = safe_cast<FS_FRIEND_LIST_HEADER>(ReceiveBuffer);
    if (Header == nullptr)
    {
        return;
    }
    g_pWindowMgr->Reset();
    int     iMoveOffset                   = sizeof(FS_FRIEND_LIST_HEADER);
    wchar_t szName[MAX_USERNAME_SIZE + 1] = {0};
    for (int i = 0; i < Header->Count; ++i)
    {
        if (static_cast<size_t>(iMoveOffset) + sizeof(FS_FRIEND_LIST_DATA) > ReceiveBuffer.size())
        {
            break;
        }
        auto Data = reinterpret_cast<const FS_FRIEND_LIST_DATA*>(ReceiveBuffer.data() + iMoveOffset);
        memset(szName, 0, sizeof(szName));
        CMultiLanguage::ConvertFromUtf8(szName, Data->Name, MAX_USERNAME_SIZE);
        szName[MAX_USERNAME_SIZE] = '\0';
        g_pFriendList->AddFriend(szName, 0, Data->Server);
        iMoveOffset += sizeof(FS_FRIEND_LIST_DATA);
    }
    g_pFriendList->Sort(0);
    g_pFriendList->Sort(1);
    g_pWindowMgr->RefreshMainWndPalList();

    // 채팅 서버 살아남
    g_pWindowMgr->SetServerEnable(TRUE);
    if (g_iChatInputType == 0)
    {
        SocketClient->ToGameServer()->SendSetFriendOnlineState(2);
    }

    g_iMaxLetterCount = Header->MaxMemo;

    if (Header->MemoCount > 0)
    {
        wchar_t temp[MAX_TEXT_LENGTH + 1]{};
        mu_swprintf_trunc(temp, I18N::Game::DLettersAreSavedInYourMailboxMaxD, Header->MemoCount, Header->MaxMemo);
        g_pSystemLogBox->AddText(temp, SEASON3B::TYPE_SYSTEM_MESSAGE);
    }
}

void ReceiveAddFriendResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPFS_FRIEND_RESULT)ReceiveBuffer;

    wchar_t szName[MAX_USERNAME_SIZE + 1] = {0};
    CMultiLanguage::ConvertFromUtf8(szName, Data->Name, MAX_USERNAME_SIZE);
    szName[MAX_USERNAME_SIZE] = '\0';

    wchar_t szText[MAX_TEXT_LENGTH + 1] = {0};
    CMultiLanguage::ConvertFromUtf8(szText, Data->Name, MAX_USERNAME_SIZE);
    szText[MAX_USERNAME_SIZE] = '\0';

    switch (Data->Result)
    {
        case 0x00:
            AppendWideTrunc(szText, I18N::Game::IDDoesNotExist);
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT, szText);
            break;
        case 0x01: {
            g_pSystemLogBox->AddText(I18N::Game::TheFriendSStatusWillBe, SEASON3B::TYPE_SYSTEM_MESSAGE);
            g_pFriendList->AddFriend(szName, 0, Data->Server);
            g_pFriendList->Sort();
            g_pWindowMgr->RefreshMainWndPalList();
            g_pFriendMenu->UpdateAllChatWindowInviteList();
        }
        break;
        case 0x03:
            CopyWideTrunc(szText, I18N::Game::YouCannotAddMorePleaseDeleteToAdd);
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT, szText);
            break;
        case 0x04:
            AppendWideTrunc(szText, I18N::Game::IsAlreadyRegistered);
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT, szText);
            break;
        case 0x05:
            CopyWideTrunc(szText, I18N::Game::YouCannotRegisterYourOwnID);
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT, szText);
            break;
        case 0x06:
            CopyWideTrunc(szText, I18N::Game::TheOtherCharacterMustBeOverLevel6);
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT, szText);
            break;
        default:
            break;
    }
}

void ReceiveRequestAcceptAddFriend(const BYTE* ReceiveBuffer)
{
    auto Data = (LPFS_ACCEPT_ADD_FRIEND_RESULT)ReceiveBuffer;

    wchar_t szName[MAX_USERNAME_SIZE + 1] = {0};
    CMultiLanguage::ConvertFromUtf8(szName, Data->Name, MAX_USERNAME_SIZE);
    szName[MAX_USERNAME_SIZE] = '\0';

    wchar_t szText[MAX_TEXT_LENGTH + 1] = {0};
    mu_swprintf_trunc(szText, L"%ls %ls", szName,
                      I18N::Game::HasRequestedToListYouAsAFriend);  // " has requested to list you as a friend."

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_FRIEND) == false)
    {
        g_pNewUISystem->Show(SEASON3B::INTERFACE_FRIEND);
    }

    DWORD dwWindowID = g_pWindowMgr->AddWindow(UIWNDTYPE_QUESTION_FORCE, UIWND_DEFAULT, UIWND_DEFAULT, szText, -1);
    if (dwWindowID != 0)
    {
        if (auto* pWindow = (CUIQuestionWindow*)g_pWindowMgr->GetWindow(dwWindowID))
        {
            pWindow->SaveID(szName);
        }
    }
    PlayBuffer(SOUND_FRIEND_LOGIN_ALERT);
}

void ReceiveDeleteFriendResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPFS_FRIEND_RESULT)ReceiveBuffer;

    wchar_t szName[MAX_USERNAME_SIZE + 1] = {0};
    CMultiLanguage::ConvertFromUtf8(szName, Data->Name, MAX_USERNAME_SIZE);
    szName[MAX_USERNAME_SIZE] = '\0';

    switch (Data->Result)
    {
        case 0x00:
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT, I18N::Game::CouldnTDelete);
            break;
        case 0x01:
            g_pFriendList->RemoveFriend(szName);
            g_pWindowMgr->RefreshMainWndPalList();
            break;
        default:
            break;
    }
}

void ReceiveFriendStateChange(const BYTE* ReceiveBuffer)
{
    auto Data = (LPFS_FRIEND_STATE_CHANGE)ReceiveBuffer;

    wchar_t szName[MAX_USERNAME_SIZE + 1] = {0};
    CMultiLanguage::ConvertFromUtf8(szName, Data->Name, MAX_USERNAME_SIZE);
    szName[MAX_USERNAME_SIZE] = '\0';

    if (Data->Server == 0xFC)
    {
        g_pFriendList->UpdateAllFriendState(0, Data->Server);
        g_pFriendList->Sort();
        g_pWindowMgr->RefreshMainWndPalList();
        g_pFriendMenu->LockAllChatWindow();
        g_pWindowMgr->SetServerEnable(FALSE);
        return;
    }
    g_pFriendList->UpdateFriendState(szName, 0, Data->Server);
    g_pFriendList->Sort();
    g_pWindowMgr->RefreshMainWndPalList();
    g_pFriendMenu->UpdateAllChatWindowInviteList();

    DWORD dwChatRoomUIID = g_pFriendMenu->CheckChatRoomDuplication(szName);
    if (dwChatRoomUIID > 0)
    {
        auto* pWindow = (CUIChatWindow*)g_pWindowMgr->GetWindow(dwChatRoomUIID);
        if (pWindow == nullptr)
            ;
        else if (Data->Server >= 0xFD /* || Data->Server == 0xFB*/)
        {
            pWindow->Lock(TRUE);
        }
        else
        {
            pWindow->Lock(FALSE);
        }
    }
}

void ReceiveLetterSendResult(const BYTE* ReceiveBuffer)
{
    auto Data      = (LPFS_SEND_LETTER_RESULT)ReceiveBuffer;
    auto resetSend = [&]() {
        if (Data->WindowGuid != 0)
        {
            if (auto* pWriteWindow = (CUILetterWriteWindow*)g_pWindowMgr->GetWindow(Data->WindowGuid))
            {
                pWriteWindow->SetSendState(FALSE);
            }
        }
    };
    switch (Data->Result)
    {
        case 0x00:
            resetSend();
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT,
                                    I18N::Game::TheLetterCouldNotBeSentPleaseTryAgain);
            break;
        case 0x01: {
            if (Data->WindowGuid != 0)
                g_pWindowMgr->SendUIMessage(UI_MESSAGE_CLOSE, Data->WindowGuid, 0);
            wchar_t temp[MAX_TEXT_LENGTH + 1]{};
            mu_swprintf_trunc(temp, I18N::Game::LetterHasBeenSentCostDZen, g_cdwLetterCost);
            g_pSystemLogBox->AddText(temp, SEASON3B::TYPE_SYSTEM_MESSAGE);
        }
        break;
        case 0x02:
            resetSend();
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT,
                                    I18N::Game::TheLetterCanTBeSentBecauseTheReceiverSMailBoxIsFull);
            break;
        case 0x03:
            resetSend();
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT,
                                    I18N::Game::EitherTheReceiverDoesNotExistOrThereIsNoMailBox);
            break;
        case 0x04:
            resetSend();
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT,
                                    I18N::Game::YouCannotSendALetterToYourself);
            break;
        case 0x06:
            resetSend();
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT,
                                    I18N::Game::TheOtherCharacterMustBeOverLevel6);
            break;
        case 0x07:
            resetSend();
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT, I18N::Game::YouAreShortOfZen);
            break;
        default:
            break;
    };
}

void ReceiveLetter(const BYTE* ReceiveBuffer)
{
    auto Data = (LPFS_LETTER_ALERT)ReceiveBuffer;

    wchar_t szDate[MAX_LETTER_DATE_LENGTH + 1] = {};
    CMultiLanguage::ConvertFromUtf8(szDate, Data->Date, MAX_LETTER_DATE_LENGTH);

    wchar_t szTime[MAX_LETTER_TIME_LENGTH + 1] = {};
    CMultiLanguage::ConvertFromUtf8(szTime, Data->Time, MAX_LETTER_TIME_LENGTH);

    wchar_t szName[MAX_USERNAME_SIZE + 1] = {};
    int nameLength = CMultiLanguage::ConvertFromUtf8(szName, Data->Name, MAX_USERNAME_SIZE);
    szName[std::min(std::max(nameLength, 0), MAX_USERNAME_SIZE)] = '\0';

    // The subject has its own protocol field length; it is not limited to the user name length.
    wchar_t szSubject[MAX_LETTER_TITLE_LENGTH + 1] = {};
    int subjectLength = CMultiLanguage::ConvertFromUtf8(szSubject, Data->Subject, MAX_LETTER_TITLE_LENGTH);
    szSubject[std::min(std::max(subjectLength, 0), MAX_LETTER_TITLE_LENGTH)] = '\0';

    switch (Data->Read)
    {
        case 0x02:
            PlayBuffer(SOUND_FRIEND_MAIL_ALERT);
            g_pFriendMenu->SetNewMailAlert(TRUE);
            g_pSystemLogBox->AddText(I18N::Game::NewMailHasArrived, SEASON3B::TYPE_SYSTEM_MESSAGE);
            g_pLetterList->AddLetter(Data->Index, szName, szSubject, szDate, szTime, 0x00);
            g_pLetterList->Sort();
            break;
        case 0x00:
        case 0x01:
            g_pLetterList->AddLetter(Data->Index, szName, szSubject, szDate, szTime, Data->Read);
            g_pLetterList->Sort(2);
            break;
        default:
            break;
    };

    g_pWindowMgr->RefreshMainWndLetterList();

    if (g_pLetterList->GetLetterCount() >= g_iMaxLetterCount)
    {
        g_pSystemLogBox->AddText(I18N::Game::YourMailboxIsFullYouMustDeleteLettersToReceiveNewOnes,
                                 SEASON3B::TYPE_SYSTEM_MESSAGE);
    }
}

extern int g_iLetterReadNextPos_x, g_iLetterReadNextPos_y;

void ReceiveLetterText(std::span<const BYTE> ReceiveBuffer, bool isCached)
{
    auto Data = safe_cast<FS_LETTER_TEXT_HEADER>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    if (!isCached)
    {
        // Cache it if you can :)
        FS_LETTER_TEXT copiedData{};
        const size_t   copySize = std::min(ReceiveBuffer.size(), sizeof(FS_LETTER_TEXT));
        memcpy(&copiedData, ReceiveBuffer.data(), copySize);
        g_pLetterList->CacheLetterText(Data->Index, &copiedData);
    }

    auto pLetterHead = g_pLetterList->GetLetter(Data->Index);
    if (pLetterHead == nullptr)
    {
        return;
    }

    pLetterHead->m_bIsRead = TRUE;
    g_pWindowMgr->RefreshMainWndLetterList();

    wchar_t tempTxt[MAX_TEXT_LENGTH + 1]{};
    mu_swprintf_trunc(tempTxt, I18N::Game::ReadLetterS, pLetterHead->m_szText);
    DWORD dwUIID = 0;
    if (g_iLetterReadNextPos_x == UIWND_DEFAULT)
    {
        dwUIID = g_pWindowMgr->AddWindow(UIWNDTYPE_READLETTER, 100, 100, tempTxt);
    }
    else
    {
        dwUIID = g_pWindowMgr->AddWindow(UIWNDTYPE_READLETTER, g_iLetterReadNextPos_x, g_iLetterReadNextPos_y, tempTxt,
                                         0, UIADDWND_FORCEPOSITION);
        g_iLetterReadNextPos_x = UIWND_DEFAULT;
    }

    if (dwUIID == 0)
    {
        return;
    }
    auto* pWindow = (CUILetterReadWindow*)g_pWindowMgr->GetWindow(dwUIID);
    if (pWindow == nullptr)
    {
        return;
    }

    const auto   textSpan             = ReceiveBuffer.subspan(sizeof(FS_LETTER_TEXT_HEADER));
    const size_t textBytes            = std::min<size_t>(MAX_LETTERTEXT_LENGTH, textSpan.size());
    wchar_t      letterText[1000 + 1] = {};
    if (textBytes > 0)
    {
        CMultiLanguage::ConvertFromUtf8(letterText, reinterpret_cast<const char*>(textSpan.data()),
                                        static_cast<int>(textBytes));
    }
    letterText[MAX_LETTERTEXT_LENGTH] = '\0';
    pWindow->SetLetter(pLetterHead, letterText);

    g_pWindowMgr->SetLetterReadWindow(pLetterHead->m_dwLetterID, dwUIID);

    if (wcsnicmp(pLetterHead->m_szID, L"webzen", MAX_USERNAME_SIZE) == 0)
    {
        pWindow->m_Photo.SetWebzenMail(TRUE);
    }
    else
    {
        pWindow->m_Photo.SetClass(gCharacterManager.ChangeServerClassTypeToClientClassType(Data->Class));
        pWindow->m_Photo.SetEquipmentPacket(Data->Equipment);
        pWindow->m_Photo.SetAnimation(Data->PhotoAction + AT_ATTACK1);
        int iAngle = Data->PhotoDir & 0x3F;
        int iZoom  = (Data->PhotoDir & 0xC0) >> 6;
        pWindow->m_Photo.SetAngle(iAngle * 6);
        pWindow->m_Photo.SetZoom((iZoom * 10 + 80) / 100.0f);
    }
    pWindow->SendUIMessageDirect(UI_MESSAGE_LISTSCRLTOP, 0, 0);
}

void ReceiveLetterDeleteResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPFS_LETTER_RESULT)ReceiveBuffer;
    switch (Data->Result)
    {
        case 0x00:
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT, I18N::Game::CouldnTDeleteLetter);
            break;
        case 0x01:
            g_pLetterList->RemoveLetter(Data->Index);
            g_pLetterList->RemoveLetterTextCache(Data->Index);
            break;
        default:
            break;
    };

    g_pWindowMgr->RefreshMainWndLetterList();
}

static CUIChatWindow* FindChatRoomWindow(DWORD windowId)
{
    return windowId ? static_cast<CUIChatWindow*>(g_pWindowMgr->GetWindow(windowId)) : nullptr;
}

static void OpenChatRoom(LPFS_CHAT_CREATE_RESULT packet, wchar_t* name, wchar_t* address)
{
    if (packet->Type == 0)
    {
        const auto id = g_pWindowMgr->AddWindow(UIWNDTYPE_CHAT, 100, 100, I18N::Game::Talking);
        if (auto* window = FindChatRoomWindow(id))
            window->ConnectToChatServer(address, packet->RoomNumber, packet->Ticket);
        return;
    }

    if (packet->Type != 1 && packet->Type != 2)
        return;

    if (packet->Type == 1)
    {
        const auto existingId = g_pFriendMenu->CheckChatRoomDuplication(name);
        if (existingId == static_cast<DWORD>(-1))
            return;

        if (existingId != 0)
        {
            if (auto* window = FindChatRoomWindow(existingId))
            {
                window->DisconnectToChatServer();
                window->ConnectToChatServer(address, packet->RoomNumber, packet->Ticket);
            }
            return;
        }
    }

    const auto id = g_pWindowMgr->AddWindow(UIWNDTYPE_CHAT_READY, 100, 100, I18N::Game::Talking);
    auto* window = FindChatRoomWindow(id);
    if (!window)
        return;

    window->ConnectToChatServer(address, packet->RoomNumber, packet->Ticket);
    window->SetState(UISTATE_READY);
    g_pWindowMgr->SendUIMessage(UI_MESSAGE_BOTTOM, id, 0);
    if (packet->Type == 1)
    {
        window->SetState(UISTATE_HIDE);
        g_pWindowMgr->SendUIMessage(UI_MESSAGE_SELECT, id, 0);
    }
}

void ReceiveCreateChatRoomResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPFS_CHAT_CREATE_RESULT)ReceiveBuffer;

    wchar_t szName[MAX_USERNAME_SIZE + 1] = {0};
    CMultiLanguage::ConvertFromUtf8(szName, Data->ID, MAX_USERNAME_SIZE);

    wchar_t szIP[sizeof(Data->IP) + 1]{};
    CMultiLanguage::ConvertFromUtf8(szIP, Data->IP, sizeof(Data->IP));

    switch (Data->Result)
    {
        case 0x00:
            g_pFriendMenu->RemoveRequestWindow(szName);
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT,
                                    I18N::Game::TheConversationCannotContinue);
            break;
        case 0x01:
            g_pFriendMenu->RemoveRequestWindow(szName);
            OpenChatRoom(Data, szName, szIP);
            break;
        case 0x02:
            g_pFriendMenu->RemoveRequestWindow(szName);
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT,
                                    I18N::Game::TheChatServerIsNowUnavailable);
            break;
        default:
            break;
    };
}

void ReceiveChatRoomInviteResult(const BYTE* ReceiveBuffer)
{
    auto  Data        = (LPFS_CHAT_INVITE_RESULT)ReceiveBuffer;
    auto* pChatWindow = (CUIChatWindow*)g_pWindowMgr->GetWindow(Data->WindowGuid);
    if (pChatWindow == nullptr)
        return;

    switch (Data->Result)
    {
        case 0x00:
            pChatWindow->AddChatText(255, I18N::Game::UserIsOffline, 1, 0);
            break;
        case 0x01:
            if (pChatWindow->GetCurrentInvitePal() != nullptr)
            {
                wchar_t szText[MAX_TEXT_LENGTH + 1] = {0};
                wcsncpy(szText, pChatWindow->GetCurrentInvitePal()->m_szID, MAX_USERNAME_SIZE);
                szText[MAX_USERNAME_SIZE] = '\0';
                AppendWideTrunc(szText, I18N::Game::HasBeenInvited);
                pChatWindow->AddChatText(255, szText, 1, 0);
            }
            else
            {
                assert(!"ReceiveChatRoomInviteResult");
            }
            break;
        case 0x03:
            pChatWindow->AddChatText(255, I18N::Game::YouHaveReachedTheMaximumNumberOfFriendsYouCanList, 1, 0);
            break;
        default:
            break;
    };
}
