#pragma once

#include "stdafx.h"

#include <cstdint>

class PacketFunctions_ClientToServer
{
public:
    void SendServerChangeAuthentication(const BYTE* accountXor3, std::uint32_t accountXor3ByteLength,
                                        const BYTE* characterNameXor3, std::uint32_t characterNameXor3ByteLength,
                                        std::uint32_t authCode1, std::uint32_t authCode2, std::uint32_t authCode3,
                                        std::uint32_t authCode4, std::uint32_t tickCount, const BYTE* clientVersion,
                                        std::uint32_t clientVersionByteLength, const BYTE* clientSerial,
                                        std::uint32_t clientSerialByteLength);
};

class Connection
{
public:
    PacketFunctions_ClientToServer* gameServer{nullptr};

    PacketFunctions_ClientToServer* ToGameServer() const { return gameServer; }
};

extern Connection* SocketClient;

void DeleteSocket();
BOOL CreateSocket(const wchar_t* ipAddress, std::uint16_t port);
