// Purpose: internal guild packet destinations plus shared guild-war state transitions.
// Callers: the network dispatch in WSclient.cpp and character viewport handlers.
// Inputs are dispatcher-validated legacy packets or bounded extended packet spans.
// Guild, alliance and war state all remain main-thread-owned.
// Packet lengths are bytes; extended list handlers keep their original bounds.

#pragma once
#include <span>

#include "Network/Server/WSclient.h"

void GuildTeam(CHARACTER* character);
void ReceiveGuild(const BYTE* ReceiveBuffer);
void ReceiveGuildResult(const BYTE* ReceiveBuffer);
void ReceiveGuildList(std::span<const BYTE> ReceiveBuffer);
void ReceiveGuildLeave(const BYTE* ReceiveBuffer);
void ReceiveCreateGuildInterface(const BYTE* ReceiveBuffer);
void ReceiveCreateGuildMasterInterface(const BYTE* ReceiveBuffer);
void ReceiveDeleteGuildViewport(const BYTE* ReceiveBuffer);
void ReceiveCreateGuildResult(const BYTE* ReceiveBuffer);
void ReceiveDeclareWar(const BYTE* ReceiveBuffer);
void ReceiveDeclareWarResult(const BYTE* ReceiveBuffer);
void ReceiveGuildBeginWar(const BYTE* ReceiveBuffer);
void ReceiveGuildEndWar(const BYTE* ReceiveBuffer);
void ReceiveGuildWarScore(const BYTE* ReceiveBuffer);
void ReceiveGuildIDViewport(std::span<const BYTE> ReceiveBuffer);
void ReceiveGuildInfo(const BYTE* ReceiveBuffer);
void ReceiveGuildAssign(const BYTE* ReceiveBuffer);
void ReceiveGuildRelationShip(std::span<const BYTE> ReceiveBuffer);
void ReceiveGuildRelationShipResult(const BYTE* ReceiveBuffer);
void ReceiveBanUnionGuildResult(const BYTE* ReceiveBuffer);
void ReceiveUnionViewportNotify(std::span<const BYTE> ReceiveBuffer);
void ReceiveUnionList(std::span<const BYTE> ReceiveBuffer);
