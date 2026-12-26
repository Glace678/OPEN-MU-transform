// 职责：声明按协议域分开的主线程处理器，外部入口保持在 WSclient.h。
// 契约：所有指针与视图只在当前回调内有效。
#pragma once
#include <span>

#include "Network/Server/WSclient.h"
#include "Core/Haptics/CombatFeedback.h"
#include "Network/Server/PacketFeedback.h"
#include "Network/Server/CombatHapticPolicy.h"
#include "Network/Server/PacketText.h"
#include "Network/Server/GameplayCueTypes.h"

class CUIMapName;
class CUITextInputBox;

#define MAX_DEBUG_MAX 10

using Network::Server::PacketText::AppendWideTrunc;
using Network::Server::PublishHaptic;
using Network::Server::PacketText::CopyWideTrunc;
extern BYTE m_AltarState[];
extern int  g_iChatInputType;
extern BOOL g_bUseChatListBox;

extern BOOL             g_bUseWindowMode;
extern CUITextInputBox* g_pSingleTextInputBox;

#ifdef _PVP_ADD_MOVE_SCROLL
extern CMurdererMove g_MurdererMove;
#endif  // _PVP_ADD_MOVE_SCROLL

extern short g_shCameraLevel;

extern BYTE DebugText[MAX_DEBUG_MAX][256];
extern int  DebugTextLength[MAX_DEBUG_MAX];
extern char DebugTextCount;
extern int  TotalPacketSize;
extern int  g_iKeyPadEnable;

extern BOOL  g_bWhileMovingZone;
extern DWORD g_dwLatestZoneMoving;

extern CUIMapName* g_pUIMapName;

extern bool g_PetEnableDuel;

using Cue = Core::Haptics::HapticEvent;
using Network::Server::IsBossCueMonster;
using Network::Server::TargetedCastCue;
namespace CombatHaptics = Core::Haptics::Combat;

void ControllerCue(Cue cue);
CombatHaptics::Feedback* HeroCombatFeedback();
void PlayCombatPhrase(const Core::Haptics::ControllerPhrase& phrase, std::uint64_t now);
void ConfirmLocalSkill(int source, unsigned id, int target, Cue unknown, bool accepted = true);
extern int AttackPlayer;
extern int HeroIndex;
extern int DirTable[16];
extern int EnableEvent;
extern BYTE Version[SIZE_PROTOCOLVERSION];
extern BOOL g_bGameServerConnected;
extern int LogIn;
extern bool LogOut;
extern int BuyCost;
extern wchar_t ChatWhisperID[MAX_USERNAME_SIZE + 1];
extern wchar_t Password[MAX_USERNAME_SIZE + 1];
extern wchar_t Question[31];

// 连接会话、分派表与帧边界校验
BOOL CreateSocket(const wchar_t* IpAddr, unsigned short Port);
void DeleteSocket();

// 登录、选角、进图及复活
void ReceiveServerList(const BYTE* ReceiveBuffer, int32_t Size);
void ReceiveServerConnect(const BYTE* ReceiveBuffer);
void ReceiveServerConnectBusy(const BYTE* ReceiveBuffer);
void ReceiveJoinServer(const BYTE* ReceiveBuffer);
void ReceiveConfirmPassword(const BYTE* ReceiveBuffer);
void ReceiveConfirmPassword2(const std::span<const BYTE> ReceiveBuffer);
void ReceiveChangePassword(const BYTE* ReceiveBuffer);
void ReceiveCharacterListExtended(const std::span<const BYTE> Packet);
void ReceiveCharacterCard_New(const BYTE* ReceiveBuffer);
void ReceiveCreateCharacter(const BYTE* ReceiveBuffer, int Size);
void ReceiveDeleteCharacter(const BYTE* ReceiveBuffer);
BOOL ReceiveLogOut(const BYTE* ReceiveBuffer, BOOL bEncrypted);
void StopChaosCastleAmbienceOutsideEvent();
void StopEmpireGuardianAmbienceOutsideEvent();
void HideInactiveEventOverlays();
void ShowMapWelcomeOutsideDoppelganger();
void ClearMapInteractionTargets();
void UpdateMapEntryHeight(CHARACTER* character, OBJECT* object);
void CloseCursedTempleOnMapExit(int targetMap);
BOOL ReceiveJoinMapServer(std::span<const BYTE> ReceiveBuffer);
void ReceiveRevival(const BYTE* ReceiveBuffer);
void ReceiveMagicList(std::span<const BYTE> ReceiveBuffer);
void Receive_Master_SetSkillList(std::span<const BYTE> ReceiveBuffer);
void ReceiveMuHelperConfigurationData(std::span<const BYTE> ReceiveBuffer);
void ReceiveMuHelperStatusUpdate(std::span<const BYTE> ReceiveBuffer);

// 实体视域、移动及装备外观
void ReceiveMoveCharacter(std::span<const BYTE> ReceiveBuffer);
void ReceiveMovePosition(const BYTE* ReceiveBuffer);
BOOL ReceiveTeleport(const BYTE* ReceiveBuffer, BOOL bEncrypted);
void ReceiveEquipment(std::span<const BYTE> ReceiveBuffer);
void ReceiveChangePlayer(std::span<const BYTE> ReceiveBuffer);
void ReceiveCreatePlayerViewportExtended(std::span<const BYTE> ReceiveBuffer);
void ReceiveCreateTransformViewport(std::span<const BYTE> ReceiveBuffer);
void ReceiveCreateMonsterViewport(std::span<const BYTE> ReceiveBuffer);
void ReceiveCreateSummonViewport(std::span<const BYTE> ReceiveBuffer);
void ReceiveDeleteCharacterViewport(std::span<const BYTE> ReceiveBuffer);

// 攻击、动作及战斗反馈
void ReceiveDamage(const BYTE* ReceiveBuffer);
void ReceiveAttackDamageExtended(const BYTE* ReceiveBuffer, int Size);
void ReceiveAction(const BYTE* ReceiveBuffer, int Size);
void ReceiveSkillStatus(const BYTE* ReceiveBuffer);
void ReceiveMagicFinish(const BYTE* ReceiveBuffer);
void SetPlayerBow(CHARACTER* c);
void SetPlayerHighBow(CHARACTER* c);
BOOL ReceiveMonsterSkill(const BYTE* ReceiveBuffer, int Size, BOOL bEncrypted);
BOOL ReceiveStraightAttack(const BYTE* ReceiveBuffer, int Size, BOOL bEncrypted);
void ReceiveDarkside(const BYTE* ReceiveBuffer);

// 单体与范围技能表现
BOOL ReceiveMagic(const BYTE* ReceiveBuffer, int Size, BOOL bEncrypted);
BOOL ReceiveMagicContinue(const BYTE* ReceiveBuffer, int Size, BOOL bEncrypted);
void ReceiveChainMagic(std::span<const BYTE> ReceiveBuffer);
void ReceiveMagicPosition(const BYTE* ReceiveBuffer, int Size);
void ReceiveSkillCount(const BYTE* ReceiveBuffer, int Size);

// 经验、升级、加点与死亡
uint64_t GetNormalLowerBound(const WORD level);
int64_t GetMasterLowerBound(const short masterLevel);
uint64_t ClampToInterval(const uint64_t value, const uint64_t lower, uint64_t upper);
int64_t ClampToInterval(const int64_t value, const int64_t lower, int64_t upper);
BOOL ReceiveDieExp(const BYTE* ReceiveBuffer, BOOL bEncrypted);
BOOL ReceiveDieExpLarge(const BYTE* ReceiveBuffer, BOOL bEncrypted);
void ReceiveDie(const BYTE* ReceiveBuffer, int Size);
void ReceiveLevelUp(const BYTE* ReceiveBuffer, int Size);
void ReceiveAddPoint(const BYTE* ReceiveBuffer);
void ReceiveAddPointExtended(const BYTE* ReceiveBuffer);
void ReceiveSetPointsExtended(const BYTE* ReceiveBuffer);
void ReceiveStatsExtended(std::span<const BYTE> packet);
void ReceivePK(const BYTE* ReceiveBuffer);
void Receive_Master_LevelUp(const BYTE* ReceiveBuffer, int Size);
void Receive_Master_Level_Exp(const BYTE* ReceiveBuffer, int Size);
void Receive_Master_LevelGetSkill(const BYTE* ReceiveBuffer);
bool ApplyEnvironmentServerCommand(LPPRECEIVE_SERVER_COMMAND Data);
bool ApplyBattleServerCommand(LPPRECEIVE_SERVER_COMMAND Data);
bool ApplyNpcEventServerCommand(LPPRECEIVE_SERVER_COMMAND Data);

// 背包、掉落、交易与个人商店
void ReceiveDeleteInventory(const BYTE* ReceiveBuffer);
BOOL ReceiveInventoryExtended(std::span<const BYTE> ReceiveBuffer);
void ReceiveTradeInventoryExtended(std::span<const BYTE> ReceiveBuffer);
void ReceiveCreateMoney(std::span<const BYTE> ReceiveBuffer);
void ReceiveCreateItemViewportExtended(std::span<const BYTE> ReceiveBuffer);
void ReceiveDeleteItemViewport(std::span<const BYTE> ReceiveBuffer);
void       ReceiveGetItem(std::span<const BYTE> ReceiveBuffer);
void ReceiveDropItem(const BYTE* ReceiveBuffer);
BOOL ReceiveEquipmentItemExtended(std::span<const BYTE> ReceiveBuffer);
void ReceiveModifyItemExtended(std::span<const BYTE> ReceiveBuffer);
BOOL ReceiveTalk(const BYTE* ReceiveBuffer, BOOL bEncrypted);
void ReceiveBuyExtended(const std::span<const BYTE> ReceiveBuffer);
void ReceiveTradeYourInventoryExtended(std::span<const BYTE> ReceiveBuffer);
void ReceiveMixExtended(std::span<const BYTE> ReceiveBuffer);
void ReceiveSell(const BYTE* ReceiveBuffer);
void ReceiveRepair(const BYTE* ReceiveBuffer);
void ReceiveDurability(const BYTE* ReceiveBuffer);
BOOL ReceiveHelperItem(const BYTE* ReceiveBuffer, BOOL bEncrypted);
BOOL ReceiveTrade(const BYTE* ReceiveBuffer, BOOL bEncrypted);
void ReceiveTradeResult(const BYTE* ReceiveBuffer);
void ReceiveTradeYourInventoryDelete(const BYTE* ReceiveBuffer);
void ReceiveTradeMyGold(const BYTE* ReceiveBuffer);
void ReceiveTradeYourGold(const BYTE* ReceiveBuffer);
void ReceiveTradeYourResult(const BYTE* ReceiveBuffer);
void ReceiveTradeExit(const BYTE* ReceiveBuffer);
void ReceivePing(const BYTE* ReceiveBuffer);
void ReceiveStorageGold(const BYTE* ReceiveBuffer);
void ReceiveStorageExit(const BYTE* ReceiveBuffer);
void ReceiveStorageStatus(const BYTE* ReceiveBuffer);
void ReceiveMixExit(const BYTE* ReceiveBuffer);
void ReceiveGemMixResult(const BYTE* ReceiveBuffer);
void ReceiveGemUnMixResult(const BYTE* ReceiveBuffer);
void ReceiveCreateShopTitleViewport(std::span<const BYTE> ReceiveBuffer);
void ReceiveShopTitleChange(const BYTE* ReceiveBuffer);
void ReceiveSetPriceResult(const BYTE* ReceiveBuffer);
void ReceiveCreatePersonalShop(const BYTE* ReceiveBuffer);
void ReceiveDestroyPersonalShop(const BYTE* ReceiveBuffer);
void ReceivePersonalShopItemList(std::span<const BYTE> ReceiveBuffer);
void ReceiveRefreshItemList(std::span<const BYTE> ReceiveBuffer);
void ReceivePurchaseItem(std::span<const BYTE> ReceiveBuffer);
void NotifySoldItem(const BYTE* ReceiveBuffer);
void NotifyClosePersonalShop(const BYTE* ReceiveBuffer);

// 队伍、聊天、好友与信件
void ReceiveChat(std::span<const BYTE> ReceiveBuffer);
void ReceiveChatWhisper(const std::span<const BYTE> Packet);
void ReceiveChatWhisperResult(const BYTE* ReceiveBuffer);
void ReceiveChatKey(std::span<const BYTE> ReceiveBuffer);
void ReceiveNotice(std::span<const BYTE> ReceiveBuffer);
void ReceiveParty(const BYTE* ReceiveBuffer);
void ReceivePartyResult(const BYTE* ReceiveBuffer);
void ReceivePartyList(std::span<const BYTE> ReceiveBuffer);
void ReceivePartyInfo(std::span<const BYTE> ReceiveBuffer);
void ReceivePartyLeave(const BYTE* ReceiveBuffer);
void ReceivePartyGetItem(const BYTE* ReceiveBuffer);
void ReceiveSoccerScore(const BYTE* ReceiveBuffer);
void ReceiveFriendList(std::span<const BYTE> ReceiveBuffer);
void ReceiveAddFriendResult(const BYTE* ReceiveBuffer);
void ReceiveRequestAcceptAddFriend(const BYTE* ReceiveBuffer);
void ReceiveDeleteFriendResult(const BYTE* ReceiveBuffer);
void ReceiveFriendStateChange(const BYTE* ReceiveBuffer);
void ReceiveLetterSendResult(const BYTE* ReceiveBuffer);
void ReceiveLetter(std::span<const BYTE> ReceiveBuffer);
void ReceiveLetterText(std::span<const BYTE> ReceiveBuffer, bool isCached);
void ReceiveLetterDeleteResult(const BYTE* ReceiveBuffer);
void ReceiveCreateChatRoomResult(const BYTE* ReceiveBuffer);
void ReceiveChatRoomInviteResult(const BYTE* ReceiveBuffer);

// 任务、跨图和地图事件
void ReceiveWeather(const BYTE* ReceiveBuffer);
void ReceiveEvent(const BYTE* ReceiveBuffer);
void ReceiveSummonLife(const BYTE* ReceiveBuffer);
void ReceiveServerCommand(const BYTE* ReceiveBuffer);
void ReceiveMoveToDevilSquareResult(const BYTE* ReceiveBuffer);
void ReceiveDevilSquareCountDown(const BYTE* ReceiveBuffer);
void ReceiveDevilSquareRank(std::span<const BYTE> ReceiveBuffer);
void ReceiveMoveToEventMatchResult(const BYTE* ReceiveBuffer);
void ReceiveEventZoneOpenTime(const BYTE* ReceiveBuffer);
void ReceiveMoveToEventMatchResult2(const BYTE* ReceiveBuffer);
void ReceiveSetAttribute(std::span<const BYTE> packet);
void ReceiveMatchGameCommand(const BYTE* ReceiveBuffer);
void ReceiveDuelRequest(const BYTE* ReceiveBuffer);
void ReceiveDuelStart(const BYTE* ReceiveBuffer);
void ReceiveDuelEnd(const BYTE* ReceiveBuffer);
void ReceiveDuelScore(const BYTE* ReceiveBuffer);
void ReceiveDuelHP(const BYTE* ReceiveBuffer);
void ReceiveDuelChannelList(const BYTE* ReceiveBuffer);
void ReceiveDuelWatchRequestReply(const BYTE* ReceiveBuffer);
void ReceiveDuelWatcherJoin(const BYTE* ReceiveBuffer);
void ReceiveDuelWatchEnd(const BYTE* ReceiveBuffer);
void ReceiveDuelWatcherQuit(const BYTE* ReceiveBuffer);
void ReceiveDuelWatcherList(std::span<const BYTE> ReceiveBuffer);
void ReceiveDuelResult(const BYTE* ReceiveBuffer);
void ReceiveDuelRound(std::span<const BYTE> ReceiveBuffer);
void ReceiveDisplayEffectViewport(const BYTE* ReceiveBuffer);
void ReceiveOption(const BYTE* ReceiveBuffer);
void ReceiveEventChipInfomation(std::span<const BYTE> ReceiveBuffer);
void ReceiveEventChip(const BYTE* ReceiveBuffer);
void ReceiveBuffState(const BYTE* ReceiveBuffer);
void ReceiveMutoNumber(const BYTE* ReceiveBuffer);
void ReceiveServerImmigration(const BYTE* ReceiveBuffer);
void ReceiveScratchResult(const BYTE* ReceiveBuffer);
void ReceivePlaySoundEffect(const BYTE* ReceiveBuffer);
void ReceiveEventCount(const BYTE* ReceiveBuffer);
void ReceiveQuestHistory(const BYTE* ReceiveBuffer);
void ReceiveQuestState(const BYTE* ReceiveBuffer);
void ReceiveQuestResult(const BYTE* ReceiveBuffer);
void ReceiveQuestPrize(const BYTE* ReceiveBuffer);
void ReceiveQuestMonKillInfo(const BYTE* ReceiveBuffer);
void ReceiveQuestLimitResult(const BYTE* ReceiveBuffer);
void ReceiveQuestByItemUseEP(std::span<const BYTE> ReceiveBuffer);
void ReceiveQuestByEtcEPList(std::span<const BYTE> ReceiveBuffer);
void ReceiveQuestByNPCEPList(std::span<const BYTE> ReceiveBuffer);
void ReceiveQuestQSSelSentence(const BYTE* ReceiveBuffer);
void ReceiveQuestQSRequestReward(std::span<const BYTE> ReceiveBuffer);
void ReceiveQuestCompleteResult(const BYTE* ReceiveBuffer);
void ReceiveQuestGiveUp(const BYTE* ReceiveBuffer);
void ReceiveProgressQuestList(std::span<const BYTE> ReceiveBuffer);
void ReceiveProgressQuestRequestReward(std::span<const BYTE> ReceiveBuffer);
void ReceiveProgressQuestListReady(const BYTE* ReceiveBuffer);
void ReceiveGensJoining(const BYTE* ReceiveBuffer);
void ReceiveGensSecession(const BYTE* ReceiveBuffer);
void ReceivePlayerGensInfluence(const BYTE* ReceiveBuffer);
void ReceiveOtherPlayerGensInfluenceViewport(std::span<const BYTE> ReceiveBuffer);
void ReceiveNPCDlgUIStart(const BYTE* ReceiveBuffer);
void ReceiveReward(const BYTE* ReceiveBuffer);
void ReceiveWTTimeLeft(std::span<const BYTE> ReceiveBuffer);
void ReceiveWTMatchResult(const BYTE* ReceiveBuffer);
void ReceiveWTBattleSoccerGoalIn(const BYTE* ReceiveBuffer);
void ReceiveChangeMapServerInfo(const BYTE* ReceiveBuffer);
void ReceiveChangeMapServerResult(const BYTE* ReceiveBuffer);
void ReceivePreviewPort(std::span<const BYTE> ReceiveBuffer);
void ReceiveMapInfoResult(const BYTE* ReceiveBuffer);
void ReceiveGuildCommand(const BYTE* ReceiveBuffer);
void ReceiveGuildMemberLocation(std::span<const BYTE> ReceiveBuffer);
void ReceiveGuildNpcLocation(std::span<const BYTE> ReceiveBuffer);
void ReceiveMatchTimer(std::span<const BYTE> ReceiveBuffer);
void ReceiveCrywolfInfo(const BYTE* ReceiveBuffer);
void ReceiveCrywolStateAltarfInfo(const BYTE* ReceiveBuffer);
void ReceiveCrywolfAltarContract(const BYTE* ReceiveBuffer);
void ReceiveCrywolfLifeTime(const BYTE* ReceiveBuffer);
void ReceiveCrywolfTankerHit(const BYTE* ReceiveBuffer);
void ReceiveCrywolfBenefitPlusChaosRate(const BYTE* ReceiveBuffer);
void ReceiveCrywolfBossMonsterInfo(const BYTE* ReceiveBuffer);
void ReceiveCrywolfPersonalRank(const BYTE* ReceiveBuffer);
void ReceiveCrywolfHeroList(std::span<const BYTE> ReceiveBuffer);
void ReceiveKanturu3rdStateInfo(const BYTE* ReceiveBuffer);
void ReceiveKanturu3rdEnterBossMap(const BYTE* ReceiveBuffer);
void ReceiveKanturu3rdCurrentState(const BYTE* ReceiveBuffer);
void ReceiveKanturu3rdState(const BYTE* ReceiveBuffer);
void ReceiveKanturu3rdResult(const BYTE* ReceiveBuffer);
void ReceiveKanturu3rdTimer(const BYTE* ReceiveBuffer);
void RecevieKanturu3rdMayaSKill(const BYTE* ReceiveBuffer);
void RecevieKanturu3rdLeftUserandMonsterCount(const BYTE* ReceiveBuffer);
void ReceiveCursedTempleEnterInfo(const BYTE* ReceiveBuffer);
void ReceiveCursedTempleEnterResult(const BYTE* ReceiveBuffer);
void ReceiveCursedTempleInfo(std::span<const BYTE> ReceiveBuffer);
void ReceiveCursedTempMagicResult(std::span<const BYTE> ReceiveBuffer);
void ReceiveCursedTempSkillEnd(const BYTE* ReceiveBuffer);
void ReceiveCursedTempSkillPoint(const BYTE* ReceiveBuffer);
void ReceiveCursedTempleHolyItemRelics(const BYTE* ReceiveBuffer);
void ReceiveCursedTempleGameResult(std::span<const BYTE> ReceiveBuffer);
void ReceiveCursedTempleState(const BYTE* ReceiveBuffer);
void ReceiveRaklionStateInfo(const BYTE* ReceiveBuffer);
void ReceiveRaklionCurrentState(const BYTE* ReceiveBuffer);
void RecevieRaklionStateChange(const BYTE* ReceiveBuffer);
void RecevieRaklionBattleResult(const BYTE* ReceiveBuffer);
void RecevieRaklionWideAreaAttack(const BYTE* ReceiveBuffer);
void RecevieRaklionUserMonsterCount(const BYTE* ReceiveBuffer);
void ReceiveCheckSumRequest(const BYTE* ReceiveBuffer);
bool ReceiveRegistedLuckyCoin(const BYTE* ReceiveBuffer);
bool ReceiveRegistLuckyCoin(const BYTE* ReceiveBuffer);
bool ReceiveRequestExChangeLuckyCoin(const BYTE* ReceiveBuffer);
bool ReceiveEnterDoppelGangerEvent(const BYTE* ReceiveBuffer);
bool ReceiveDoppelGangerMonsterPosition(const BYTE* ReceiveBuffer);
bool ReceiveDoppelGangerState(const BYTE* ReceiveBuffer);
bool ReceiveDoppelGangerIcewalkerState(const BYTE* ReceiveBuffer);
bool ReceiveDoppelGangerTimePartyState(std::span<const BYTE> ReceiveBuffer);
bool ReceiveDoppelGangerResult(const BYTE* ReceiveBuffer);
bool ReceiveDoppelGangerMonsterGoal(const BYTE* ReceiveBuffer);
bool ReceiveMoveMapChecksum(const BYTE* ReceiveBuffer);
bool ReceiveRequestMoveMap(const BYTE* ReceiveBuffer);
bool ReceiveEnterEmpireGuardianEvent(const BYTE* ReceiveBuffer);
bool ReceiveRemainTickEmpireGuardian(const BYTE* ReceiveBuffer);
bool ReceiveResultEmpireGuardian(const BYTE* ReceiveBuffer);

// 宠物、时效物品与商城
void ReceiveUseStateItem(const BYTE* ReceiveBuffer);
void ReceivePetCommand(const BYTE* ReceiveBuffer);
void ReceivePetAttack(const BYTE* ReceiveBuffer, int Size);
void ReceivePetInfo(const BYTE* ReceiveBuffer);
bool ReceiveIGS_CashPoint(const BYTE* pReceiveBuffer);
bool ReceiveIGS_ShopOpenResult(const BYTE* pReceiveBuffer);
bool ReceiveIGS_BuyItem(const BYTE* pReceiveBuffer);
bool ReceiveIGS_SendItemGift(const BYTE* pReceiveBuffer);
bool ReceiveIGS_StorageItemListCount(const BYTE* pReceiveBuffer);
bool ReceiveIGS_StorageItemList(const BYTE* pReceiveBuffer);
bool ReceiveIGS_StorageGiftItemList(const BYTE* pReceiveBuffer);
bool ReceiveIGS_SendCashGift(const BYTE* pReceiveBuffer);
bool ReceiveIGS_PossibleBuy(const BYTE* pReceiveBuffer);
bool ReceiveIGS_LeftCountItem(const BYTE* pReceiveBuffer);
bool ReceiveIGS_UseStorageItem(const BYTE* pReceiveBuffer);
bool ReceiveIGS_UpdateScript(const BYTE* pReceiveBuffer);
bool ReceiveIGS_EventItemlistCnt(const BYTE* pReceiveBuffer);
bool ReceiveIGS_EventItemlist(const BYTE* pReceiveBuffer);
bool ReceiveIGS_UpdateBanner(const BYTE* pReceiveBuffer);
bool ReceiveFatigueTime(const BYTE* pReceiveBuffer);
bool ReceiveEquippingInventoryItem(const BYTE* pReceiveBuffer);
bool ReceivePeriodItemListCount(const BYTE* pReceiveBuffer);
bool ReceivePeriodItemList(const BYTE* pReceiveBuffer);

// 增益状态与特效生命周期
void RegisterBuff(eBuffState buff, OBJECT* o, const int bufftime = 0);
void UnRegisterBuff(eBuffState buff, OBJECT* o);
