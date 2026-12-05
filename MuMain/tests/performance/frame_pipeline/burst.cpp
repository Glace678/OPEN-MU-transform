// CPU-side A/B probe. Compiled separately against each revision's real queue,
// clock and pacer. The 20 us handler and 1 ms frame workload are synthetic.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <numeric>
#include <vector>
#ifdef BASELINE_INBOX
#include "stdafx.h"
#include "Network/Server/WSclient.h"
#endif
#include "Network/IncomingPacketQueue.h"
#include "Core/Time/FrameClock.h"
#include "Core/Time/FramePacer.h"

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
auto& inbox = Network::IncomingPacketQueue::Instance();
static int frame, last = -1, sent;
static bool simulate;
static std::vector<int> waits;

static void Handle(const std::uint8_t* data, std::int32_t size)
{
    int id, origin;
    std::memcpy(&id, data, sizeof(id));
    std::memcpy(&origin, data + 4, sizeof(origin));
    if (size != 32 || id != ++last) std::abort();
    if (simulate)
    {
        waits.push_back(frame - origin);
        auto end = Clock::now() + 20us;
        while (Clock::now() < end) {}
    }
}
static void Push()
{
    std::uint8_t data[32]{};
    std::memcpy(data, &sent, 4);
    std::memcpy(data + 4, &frame, 4);
    ++sent;
#ifdef BASELINE_INBOX
    auto p = std::make_unique<PacketInfo>();
    p->ReceiveBuffer = std::make_unique<BYTE[]>(32);
    std::memcpy(p->ReceiveBuffer.get(), data, 32);
    p->Size = 32;
    inbox.Push(std::move(p));
#else
    inbox.Push(17, data, 32);
#endif
}
static void Drain()
{
#ifdef BASELINE_INBOX
    inbox.DrainTo([](const PacketInfo* p) { Handle(p->ReceiveBuffer.get(), p->Size); });
#else
    inbox.DrainTo(Handle);
#endif
}
template<class T> double Q(const std::vector<T>& sorted, double q)
{
    return sorted[static_cast<std::size_t>(std::ceil(q * sorted.size())) - 1];
}
static double Low(const std::vector<double>& sorted, double fract)
{
    auto n = static_cast<std::size_t>(std::ceil(fract * sorted.size()));
    return 1000.0 * n / std::accumulate(sorted.end() - n, sorted.end(), 0.0);
}
int main()
{
#ifndef BASELINE_INBOX
    inbox.Open(17);
#endif
    auto raw = Clock::now();
    for (int block = 0; block < 20000; ++block)
    {
        for (int p = 0; p < 64; ++p) Push();
        while (last + 1 < sent) Drain();
    }
    const double throughput = sent / std::chrono::duration<double>(Clock::now() - raw).count();
    simulate = true;
    Core::Time::FrameClock clock;
    clock.SetTargetFps(144);
    Core::Time::FramePacer pacer;
    auto epoch = Clock::now(), previous = epoch;
    std::vector<double> dt, drain;
    waits.reserve(40000);
    for (frame = 0; frame < 1050; ++frame)
    {
        do
        {
            clock.UpdateCurrentTime(std::chrono::duration<double, std::milli>(Clock::now() - epoch).count());
            if (clock.ShouldRenderNextFrame()) break;
            pacer.WaitFor(clock.GetTimeUntilNextFrame());
        } while (true);
        clock.MarkFrameRendered();
        const int count = frame % 25 == 0 ? 512 : 3;
        for (int j = 0; j < count; ++j) Push();
        const auto start = Clock::now();
        Drain();
        const auto end = Clock::now();
        const auto finishRender = end + 1ms;
        while (Clock::now() < finishRender) {}
        auto now = Clock::now();
        if (frame >= 50)
        {
            dt.push_back(std::chrono::duration<double, std::milli>(now - previous).count());
            drain.push_back(std::chrono::duration<double, std::milli>(end - start).count());
        }
        previous = now;
    }
    while (last + 1 < sent) Drain();
    std::sort(dt.begin(), dt.end()); std::sort(drain.begin(), drain.end()); std::sort(waits.begin(), waits.end());
    std::printf("completed=%d raw_packets_s=%.0f n=%zu p99_ms=%.4f p999_ms=%.4f one_low=%.2f point_one_low=%.2f drain_p99_ms=%.4f drain_p999_ms=%.4f queue_wait_p99_frames=%.0f max_wait_frames=%d\n",
                last+1, throughput, dt.size(), Q(dt,.99),Q(dt,.999),Low(dt,.01),Low(dt,.001),Q(drain,.99),Q(drain,.999),Q(waits,.99),waits.back());
}
