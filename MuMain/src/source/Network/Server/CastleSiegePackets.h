// Purpose: internal packet destinations for Castle Siege.
// Callers: dispatch in WSclient.cpp and castle UI.
// Packets preserve the existing legacy layouts and result codes.
// Crown switch state is consumed both by castle UI and viewport removal.
// FirstCrownSwitchNumber is the server-side character key, not an array index.

#pragma once
#include <span>

#include "Network/Server/WSclient.h"

inline constexpr int FirstCrownSwitchNumber = 322;

void ReceiveBCStatus(const BYTE* ReceiveBuffer);
void ReceiveBCReg(const BYTE* ReceiveBuffer);
void ReceiveBCGiveUp(const BYTE* ReceiveBuffer);
void ReceiveBCRegInfo(const BYTE* ReceiveBuffer);
void ReceiveBCRegMark(const BYTE* ReceiveBuffer);
void ReceiveBCNPCBuy(std::span<const BYTE> ReceiveBuffer);
void ReceiveBCNPCRepair(std::span<const BYTE> ReceiveBuffer);
void ReceiveBCNPCUpgrade(std::span<const BYTE> ReceiveBuffer);
void ReceiveBCGetTaxInfo(const BYTE* ReceiveBuffer);
void ReceiveBCChangeTaxRate(const BYTE* ReceiveBuffer);
void ReceiveBCWithdraw(const BYTE* ReceiveBuffer);
void ReceiveTaxInfo(const BYTE* ReceiveBuffer);
void ReceiveHuntZoneEnter(const BYTE* ReceiveBuffer);
void ReceiveBCNPCList(std::span<const BYTE> ReceiveBuffer);
void ReceiveBCDeclareGuildList(std::span<const BYTE> ReceiveBuffer);
void ReceiveBCGuildList(std::span<const BYTE> ReceiveBuffer);
void ReceiveGateState(const BYTE* ReceiveBuffer);
void ReceiveGateOperator(const BYTE* ReceiveBuffer);
void ReceiveGateCurrentState(const BYTE* ReceiveBuffer);
void ReceiveCrownSwitchState(const BYTE* ReceiveBuffer);
void ReceiveCrownRegist(std::span<const BYTE> ReceiveBuffer);
void ReceiveCrownState(const BYTE* ReceiveBuffer);
void ReceiveBattleCastleRegiment(const BYTE* ReceiveBuffer);
void ReceiveBattleCasleSwitchInfo(const BYTE* ReceiveBuffer);
void ReceiveBattleCastleStart(const BYTE* ReceiveBuffer);
void ReceiveBattleCastleProcess(const BYTE* ReceiveBuffer);
void ReceiveKillCount(const BYTE* ReceiveBuffer);
void ReceiveBuildTime(const BYTE* ReceiveBuffer);
void ReceiveCastleGuildMark(const BYTE* ReceiveBuffer);
void ReceiveCastleHuntZoneInfo(std::span<const BYTE> ReceiveBuffer);
void ReceiveCastleHuntZoneResult(const BYTE* ReceiveBuffer);
void ReceiveCatapultState(const BYTE* ReceiveBuffer);
void ReceiveCatapultFire(const BYTE* ReceiveBuffer);
void ReceiveCatapultFireToMe(const BYTE* ReceiveBuffer);
