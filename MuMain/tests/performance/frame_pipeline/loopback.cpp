// Production C++ Connection -> NativeAOT -> C++ game inbox, no game assets needed.
#include "stdafx.h"
#include "Dotnet/Connection.h"
#include "Network/IncomingPacketQueue.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

static int expected, session, received;
int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    auto& q = Network::IncomingPacketQueue::Instance();
    using namespace std::chrono_literals;
    for (session = 0; session < 30; ++session)
    {
        Connection game(L"127.0.0.1", std::atoi(argv[1]), false, Connection::GameInbox{});
        if (!game.IsConnected()) return 3;
        expected = 0;
        const auto deadline = std::chrono::steady_clock::now() + 4s;
        while (expected < ((session % 2) ? 1024 : 32) && std::chrono::steady_clock::now() < deadline)
        {
            q.DrainTo([](const unsigned char* bytes, std::int32_t size) {
                if (size != 7 || bytes[0] != 0xc1 || bytes[3] != session ||
                    (bytes[4] * 256 + bytes[5]) != expected || bytes[6] != 0x53) std::abort();
                ++expected; ++received;
            }, 8, 1ms);
            std::this_thread::sleep_for(100us);
        }
        if (expected < ((session % 2) ? 1024 : 32)) return 4;
        game.Close();
        if (q.DrainTo([](const std::uint8_t*, std::int32_t){ std::abort(); }) != 0) return 5;
    }
    std::printf("sessions=30 delivered_and_checked=%d reordered=0 stale=0\n", received);
}
