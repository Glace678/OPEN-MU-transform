// Responsibility: Standalone C++20 contract tests and A/B benchmark for OMU-15 character
//   weapon blur trails (CharacterBlurTrail ring buffer, ActiveSlots reuse, null-owner guard,
//   and batched GL_QUADS vertex emission).
// Entry points: main() runs contract tests by default; pass `--benchmark --runs N` for A/B.
// Collaborators: Render/Effects/CharacterBlurTrail.h, Render/Effects/ActiveSlots.h.
// Invariants:
//   - Ring buffer matches legacy O(N) shift bit-for-bit across Push, DecayShift, and TrimTail.
//   - Batched GL_QUADS emits identical triangles (0,1,2) & (0,2,3) with 4 vertices/segment
//     instead of 6 (33.3% reduction) and 1 IR::Begin per trail instead of 1 per segment.
// Standalone build (from repo root):
//   c++ -std=c++20 -O2 -Wall -Wextra -Werror -IMuMain/src/source
//       MuMain/tests/effects/test_blur_trail_contract.cpp -o /tmp/blur_trail_contract
#include "Render/Effects/ActiveSlots.h"
#include "Render/Effects/CharacterBlurTrail.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string_view>
#include <vector>

namespace
{
constexpr int kMaxBlurs      = 100;
constexpr int kMaxBlurTails  = Render::Effects::kCharacterBlurTailCapacity;
constexpr int kMaxBlurCap    = kMaxBlurTails - 1;
constexpr int kFramesPerRun  = 250;

void Require(bool condition, std::string_view message)
{
    if (condition)
    {
        return;
    }
    std::cerr << "FAILED: " << message << '\n';
    std::exit(1);
}

bool ApproxEqual(float lhs, float rhs, float epsilon = 1e-6f)
{
    return std::fabs(lhs - rhs) <= epsilon;
}

struct LegacyTrail
{
    int                                          number = 0;
    std::array<std::array<float, 3>, kMaxBlurTails> p1{};
    std::array<std::array<float, 3>, kMaxBlurTails> p2{};

    void Reset() { number = 0; }

    void Push(const float point1[3], const float point2[3])
    {
        for (int i = number - 1; i >= 0; --i)
        {
            p1[i + 1] = p1[i];
            p2[i + 1] = p2[i];
        }
        p1[0]  = {point1[0], point1[1], point1[2]};
        p2[0]  = {point2[0], point2[1], point2[2]};
        number = std::min<int>(number + 1, kMaxBlurCap);
    }

    void DecayShift()
    {
        number = std::max<int>(number - 1, 0);
        for (int i = number - 1; i >= 0; --i)
        {
            p1[i + 1] = p1[i];
            p2[i + 1] = p2[i];
        }
    }

    void TrimTail() { number = std::max<int>(number - 1, 0); }
};

struct Vertex
{
    float x = 0.f;
    float y = 0.f;
    float z = 0.f;
    float u = 0.f;
    float v = 0.f;
    float r = 1.f;
    float g = 1.f;
    float b = 1.f;
};

struct MockImmediateRenderer
{
    static constexpr int kModeTriangleFan = 0;
    static constexpr int kModeQuads       = 1;

    int                 beginCalls       = 0;
    int                 drawCalls        = 0;
    int                 submittedVerts   = 0;
    double              vertexChecksum   = 0.0;
    int                 currentMode      = -1;
    int                 pendingStateKey  = -1;
    bool                hasPendingBatch  = false;
    float               curR             = 1.f;
    float               curG             = 1.f;
    float               curB             = 1.f;
    float               curU             = 0.f;
    float               curV             = 0.f;
    std::vector<Vertex> triangleStream;
    std::vector<Vertex> quadStream;
    int                 fanCount         = 0;
    Vertex              fanFirst{};
    Vertex              fanPrev{};

    void ResetCounters(bool recordVertices)
    {
        beginCalls      = 0;
        drawCalls       = 0;
        submittedVerts  = 0;
        vertexChecksum  = 0.0;
        currentMode     = -1;
        pendingStateKey = -1;
        hasPendingBatch = false;
        fanCount        = 0;
        triangleStream.clear();
        quadStream.clear();
        if (recordVertices)
        {
            triangleStream.reserve(20000);
            quadStream.reserve(12000);
        }
    }

    void Begin(int mode, int stateKey)
    {
        ++beginCalls;
        const bool canMergeQuad = (mode == kModeQuads) && hasPendingBatch && (pendingStateKey == stateKey);
        if (!canMergeQuad)
        {
            Flush();
            pendingStateKey = stateKey;
            hasPendingBatch = true;
            ++drawCalls;
        }
        currentMode = mode;
        fanCount    = 0;
    }

    void Color3f(float r, float g, float b)
    {
        curR = r;
        curG = g;
        curB = b;
    }

    void TexCoord2f(float u, float v)
    {
        curU = u;
        curV = v;
    }

    void Vertex3fv(const float point[3], bool recordVertices)
    {
        const Vertex vertex{point[0], point[1], point[2], curU, curV, curR, curG, curB};
        vertexChecksum += static_cast<double>(vertex.x + vertex.y + vertex.z + vertex.u + vertex.v + vertex.r);
        if (currentMode == kModeQuads)
        {
            ++submittedVerts;
            if (recordVertices)
            {
                quadStream.push_back(vertex);
            }
            return;
        }

        if (fanCount == 0)
        {
            fanFirst = vertex;
        }
        else if (fanCount == 1)
        {
            fanPrev = vertex;
        }
        else
        {
            submittedVerts += 3;
            if (recordVertices)
            {
                triangleStream.push_back(fanFirst);
                triangleStream.push_back(fanPrev);
                triangleStream.push_back(vertex);
            }
            fanPrev = vertex;
        }
        ++fanCount;
    }

    void End() { currentMode = -1; }

    void Flush()
    {
        hasPendingBatch = false;
        pendingStateKey = -1;
    }
};

void VerifyTrailParity(const LegacyTrail& legacy,
                       const Render::Effects::CharacterBlurTrail<kMaxBlurTails>& ring,
                       std::string_view context)
{
    Require(legacy.number == ring.Count(), context);
    for (int i = 0; i < legacy.number; ++i)
    {
        const float* ringP1 = ring.P1(i);
        const float* ringP2 = ring.P2(i);
        for (int axis = 0; axis < 3; ++axis)
        {
            Require(legacy.p1[i][axis] == ringP1[axis], context);
            Require(legacy.p2[i][axis] == ringP2[axis], context);
        }
    }
}

void TestRingWraparoundAndCap()
{
    LegacyTrail                                         legacy;
    Render::Effects::CharacterBlurTrail<kMaxBlurTails>  ring;

    for (int step = 0; step < 185; ++step)
    {
        const float p1[3] = {static_cast<float>(step), 1.f, 2.f};
        const float p2[3] = {static_cast<float>(step), 3.f, 4.f};
        legacy.Push(p1, p2);
        ring.Push(p1, p2);
        VerifyTrailParity(legacy, ring, "ring push wraparound parity");
    }

    Require(ring.Count() == kMaxBlurCap, "ring caps active count at MAX_BLUR_TAILS - 1 (29)");
    Require(ring.P1(0)[0] == 184.f, "logical index 0 is newest entry");
    Require(ring.P1(kMaxBlurCap - 1)[0] == 156.f, "oldest retained entry is 28 steps behind newest");
}

void TestDecayShiftAndTrimParity()
{
    LegacyTrail                                         legacy;
    Render::Effects::CharacterBlurTrail<kMaxBlurTails>  ring;

    // Empty trail decay must remain empty without reading stale slots.
    legacy.DecayShift();
    ring.DecayShift();
    VerifyTrailParity(legacy, ring, "empty decay parity");

    // Single-entry decay must reach 0 without duplicating head.
    const float singleP1[3] = {10.f, 20.f, 30.f};
    const float singleP2[3] = {40.f, 50.f, 60.f};
    legacy.Push(singleP1, singleP2);
    ring.Push(singleP1, singleP2);
    legacy.DecayShift();
    ring.DecayShift();
    Require(ring.Count() == 0, "single-entry decay reaches count 0");
    VerifyTrailParity(legacy, ring, "single-entry decay parity");

    // Interleaved pushes, decays, and post-expiry trims across multiple wraps.
    for (int step = 0; step < 120; ++step)
    {
        if (step % 3 != 2)
        {
            const float p1[3] = {static_cast<float>(step), 0.5f * step, -1.f};
            const float p2[3] = {static_cast<float>(step) + 10.f, 0.5f * step, 1.f};
            legacy.Push(p1, p2);
            ring.Push(p1, p2);
        }
        if (step % 2 == 0)
        {
            legacy.DecayShift();
            ring.DecayShift();
        }
        if (step % 7 == 0)
        {
            legacy.TrimTail();
            ring.TrimTail();
        }
        VerifyTrailParity(legacy, ring, "interleaved push/decay/trim parity");
    }

    // Drain completely to zero.
    while (legacy.number > 0)
    {
        legacy.DecayShift();
        ring.DecayShift();
        VerifyTrailParity(legacy, ring, "drain-to-zero decay parity");
    }
    Require(ring.Count() == 0, "drained trail reaches count 0");
}

struct MockOwner
{
    int Level = 0;
};

struct MockBlur
{
    bool                                               Live     = false;
    int                                                Type     = 0;
    int                                                SubType  = 0;
    MockOwner*                                         Owner    = nullptr;
    std::array<float, 3>                               Light    = {1.f, 0.8f, 0.5f};
    Render::Effects::CharacterBlurTrail<kMaxBlurTails> Trail{};
};

void TestActiveSlotsReuseAndNullOwner()
{
    std::array<MockBlur, kMaxBlurs>          blurs{};
    Render::Effects::ActiveSlots<kMaxBlurs>  slots{};
    MockOwner                                ownerA{0};
    MockOwner                                ownerB{1};

    const int firstId = slots.Acquire(blurs.data(), 100.0);
    Require(firstId == 0, "first acquired slot is 0");
    blurs[firstId].Live  = true;
    blurs[firstId].Owner = &ownerA;
    blurs[firstId].Trail.Reset();
    const float p1[3] = {1.f, 2.f, 3.f};
    const float p2[3] = {4.f, 5.f, 6.f};
    blurs[firstId].Trail.Push(p1, p2);
    blurs[firstId].Trail.Push(p2, p1);

    const int nullOwnerId = slots.Acquire(blurs.data(), 101.0);
    Require(nullOwnerId == 1, "second acquired slot is 1");
    blurs[nullOwnerId].Live  = true;
    blurs[nullOwnerId].Owner = nullptr;
    blurs[nullOwnerId].Trail.Reset();
    blurs[nullOwnerId].Trail.Push(p1, p2);
    blurs[nullOwnerId].Trail.Push(p2, p1);

    // Expire slot 0 inside Visit and verify null-owner slot is skipped safely during render.
    int renderedCount = 0;
    for (int id : slots.Visit(blurs.data()))
    {
        if (blurs[id].Owner == nullptr)
        {
            continue;
        }
        ++renderedCount;
        if (id == firstId)
        {
            blurs[id].Live = false;
        }
    }
    Require(renderedCount == 1, "null-owner blur is skipped without dereferencing Owner");

    // Re-acquiring must recycle slot 0 and reset ring head/count cleanly.
    const int recycledId = slots.Acquire(blurs.data(), 102.0);
    Require(recycledId == 0, "expired slot 0 is recycled first");
    blurs[recycledId].Live  = true;
    blurs[recycledId].Owner = &ownerB;
    blurs[recycledId].Trail.Reset();
    Require(blurs[recycledId].Trail.Head() == 0 && blurs[recycledId].Trail.Count() == 0,
            "reused slot resets Head=0 and Count=0");
}

void EmitLegacyTrail(const LegacyTrail& trail,
                     const std::array<float, 3>& light,
                     bool ownerLevelZero,
                     int stateKey,
                     MockImmediateRenderer& renderer,
                     bool recordVertices)
{
    if (trail.number < 2)
    {
        return;
    }
    const float countFloat = static_cast<float>(trail.number);
    for (int j = 0; j < trail.number - 1; ++j)
    {
        renderer.Begin(MockImmediateRenderer::kModeTriangleFan, stateKey);
        const float startLight = ownerLevelZero ? (trail.number - j) / countFloat : 1.f;
        renderer.Color3f(light[0] * startLight, light[1] * startLight, light[2] * startLight);
        const float startU = j / countFloat;
        renderer.TexCoord2f(startU, 1.f);
        renderer.Vertex3fv(trail.p1[j].data(), recordVertices);
        renderer.TexCoord2f(startU, 0.f);
        renderer.Vertex3fv(trail.p2[j].data(), recordVertices);

        const float endLight = ownerLevelZero ? (trail.number - (j + 1)) / countFloat : 1.f;
        renderer.Color3f(light[0] * endLight, light[1] * endLight, light[2] * endLight);
        const float endU = (j + 1) / countFloat;
        renderer.TexCoord2f(endU, 0.f);
        renderer.Vertex3fv(trail.p2[j + 1].data(), recordVertices);
        renderer.TexCoord2f(endU, 1.f);
        renderer.Vertex3fv(trail.p1[j + 1].data(), recordVertices);
        renderer.End();
    }
}

void EmitRingQuadTrail(const Render::Effects::CharacterBlurTrail<kMaxBlurTails>& trail,
                       const std::array<float, 3>& light,
                       bool ownerLevelZero,
                       int stateKey,
                       MockImmediateRenderer& renderer,
                       bool recordVertices)
{
    if (trail.Count() < 2)
    {
        return;
    }
    renderer.Begin(MockImmediateRenderer::kModeQuads, stateKey);
    trail.ForEachSegment(ownerLevelZero, [&](const Render::Effects::BlurSegment& segment) {
        renderer.Color3f(light[0] * segment.startLight,
                         light[1] * segment.startLight,
                         light[2] * segment.startLight);
        renderer.TexCoord2f(segment.startTexU, 1.f);
        renderer.Vertex3fv(segment.startP1, recordVertices);
        renderer.TexCoord2f(segment.startTexU, 0.f);
        renderer.Vertex3fv(segment.startP2, recordVertices);

        renderer.Color3f(light[0] * segment.endLight,
                         light[1] * segment.endLight,
                         light[2] * segment.endLight);
        renderer.TexCoord2f(segment.endTexU, 0.f);
        renderer.Vertex3fv(segment.endP2, recordVertices);
        renderer.TexCoord2f(segment.endTexU, 1.f);
        renderer.Vertex3fv(segment.endP1, recordVertices);
    });
    renderer.End();
}

void RequireVertexEqual(const Vertex& lhs, const Vertex& rhs, std::string_view message)
{
    Require(ApproxEqual(lhs.x, rhs.x) && ApproxEqual(lhs.y, rhs.y) && ApproxEqual(lhs.z, rhs.z), message);
    Require(ApproxEqual(lhs.u, rhs.u) && ApproxEqual(lhs.v, rhs.v), message);
    Require(ApproxEqual(lhs.r, rhs.r) && ApproxEqual(lhs.g, rhs.g) && ApproxEqual(lhs.b, rhs.b), message);
}

void TestQuadVertexEmissionParity()
{
    LegacyTrail                                         legacy;
    Render::Effects::CharacterBlurTrail<kMaxBlurTails>  ring;
    const std::array<float, 3>                          light = {0.9f, 0.6f, 0.3f};

    for (int step = 0; step < 35; ++step)
    {
        const float p1[3] = {static_cast<float>(step) * 2.f, 1.f, 0.f};
        const float p2[3] = {static_cast<float>(step) * 2.f, 5.f, 2.f};
        legacy.Push(p1, p2);
        ring.Push(p1, p2);
    }

    for (bool ownerLevelZero : {true, false})
    {
        MockImmediateRenderer legacyIr;
        MockImmediateRenderer quadIr;
        legacyIr.ResetCounters(true);
        quadIr.ResetCounters(true);

        EmitLegacyTrail(legacy, light, ownerLevelZero, 1, legacyIr, true);
        EmitRingQuadTrail(ring, light, ownerLevelZero, 1, quadIr, true);

        const int segments = ring.Count() - 1;
        Require(legacyIr.beginCalls == segments, "legacy emits one IR::Begin per segment");
        Require(quadIr.beginCalls == 1, "batched quad path emits one IR::Begin per trail");
        Require(legacyIr.submittedVerts == segments * 6, "legacy submits 6 vertices per segment");
        Require(quadIr.submittedVerts == segments * 4, "quad path submits 4 vertices per segment");

        // Expand indexed quads with ImmediateRenderer's (0,1,2), (0,2,3) indices and verify exact match.
        Require(static_cast<int>(quadIr.quadStream.size()) == segments * 4, "recorded quad vertex count");
        Require(static_cast<int>(legacyIr.triangleStream.size()) == segments * 6, "recorded fan triangle count");
        constexpr int quadIndices[6] = {0, 1, 2, 0, 2, 3};
        for (int seg = 0; seg < segments; ++seg)
        {
            for (int k = 0; k < 6; ++k)
            {
                const Vertex& fanV  = legacyIr.triangleStream[seg * 6 + k];
                const Vertex& quadV = quadIr.quadStream[seg * 4 + quadIndices[k]];
                RequireVertexEqual(fanV, quadV, "quad indexed triangulation matches legacy GL_TRIANGLE_FAN");
            }
        }
    }
}

struct Percentiles
{
    double p50Us = 0.0;
    double p95Us = 0.0;
    double p99Us = 0.0;
};

Percentiles ComputePercentiles(std::vector<double>& samplesUs)
{
    std::sort(samplesUs.begin(), samplesUs.end());
    auto at = [&](double quantile) {
        const size_t idx = std::min<size_t>(
            samplesUs.size() - 1,
            static_cast<size_t>(std::ceil(quantile * static_cast<double>(samplesUs.size()))) - 1);
        return samplesUs[idx];
    };
    return Percentiles{at(0.50), at(0.95), at(0.99)};
}

void RunBenchmark(int runs)
{
    using Clock = std::chrono::steady_clock;
    using Micros = std::chrono::duration<double, std::micro>;

    std::array<LegacyTrail, kMaxBlurs>                          legacyTrails{};
    std::array<MockBlur, kMaxBlurs>                             ringBlurs{};
    Render::Effects::ActiveSlots<kMaxBlurs>                     blurSlots{};
    MockOwner                                                   owner{0};
    const std::array<float, 3>                                  light = {1.f, 0.8f, 0.4f};

    for (int i = 0; i < kMaxBlurs; ++i)
    {
        const int id = blurSlots.Acquire(ringBlurs.data(), static_cast<double>(i));
        ringBlurs[id].Live  = true;
        ringBlurs[id].Owner = &owner;
        ringBlurs[id].Light = light;
        ringBlurs[id].Trail.Reset();
        for (int s = 0; s < kMaxBlurCap; ++s)
        {
            const float p1[3] = {static_cast<float>(i + s), 1.f, 0.f};
            const float p2[3] = {static_cast<float>(i + s), 4.f, 2.f};
            legacyTrails[i].Push(p1, p2);
            ringBlurs[id].Trail.Push(p1, p2);
        }
    }

    std::vector<double> allLegacyUs;
    std::vector<double> allRingUs;
    allLegacyUs.reserve(static_cast<size_t>(runs * kFramesPerRun));
    allRingUs.reserve(static_cast<size_t>(runs * kFramesPerRun));

    MockImmediateRenderer legacyIr;
    MockImmediateRenderer quadIr;
    int                   legacyBegins = 0;
    int                   legacyDraws  = 0;
    int                   legacyVerts  = 0;
    int                   quadBegins   = 0;
    int                   quadDraws    = 0;
    int                   quadVerts    = 0;
    volatile double       sink         = 0.0;

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "OMU-15 A/B Benchmark (" << kMaxBlurs << " trails, " << kMaxBlurCap
              << " entries / " << (kMaxBlurCap - 1) << " segments per trail, "
              << runs << " runs x " << kFramesPerRun << " frames)\n";

    for (int run = 0; run < runs; ++run)
    {
        std::vector<double> runLegacyUs;
        std::vector<double> runRingUs;
        runLegacyUs.reserve(kFramesPerRun);
        runRingUs.reserve(kFramesPerRun);

        for (int frame = 0; frame < kFramesPerRun; ++frame)
        {
            const float p1[3] = {static_cast<float>(frame), 1.f, 0.5f};
            const float p2[3] = {static_cast<float>(frame), 5.f, 1.5f};

            const auto t0 = Clock::now();
            legacyIr.ResetCounters(false);
            for (int i = 0; i < kMaxBlurs; ++i)
            {
                legacyTrails[i].DecayShift();
                legacyTrails[i].Push(p1, p2);
                EmitLegacyTrail(legacyTrails[i], light, true, 1, legacyIr, false);
            }
            const auto t1 = Clock::now();

            quadIr.ResetCounters(false);
            for (int id : blurSlots.Visit(ringBlurs.data()))
            {
                MockBlur& blur = ringBlurs[id];
                blur.Trail.DecayShift();
                blur.Trail.Push(p1, p2);
                EmitRingQuadTrail(blur.Trail, blur.Light, blur.Owner->Level == 0, 1, quadIr, false);
            }
            const auto t2 = Clock::now();

            Require(std::fabs(legacyIr.vertexChecksum - quadIr.vertexChecksum) < 1e-3,
                    "benchmark frame vertex checksum matches legacy");
            runLegacyUs.push_back(Micros(t1 - t0).count());
            runRingUs.push_back(Micros(t2 - t1).count());
            allLegacyUs.push_back(runLegacyUs.back());
            allRingUs.push_back(runRingUs.back());

            legacyBegins = legacyIr.beginCalls;
            legacyDraws  = legacyIr.drawCalls;
            legacyVerts  = legacyIr.submittedVerts;
            quadBegins   = quadIr.beginCalls;
            quadDraws    = quadIr.drawCalls;
            quadVerts    = quadIr.submittedVerts;
            sink += legacyIr.vertexChecksum + quadIr.vertexChecksum;
        }

        const Percentiles legP  = ComputePercentiles(runLegacyUs);
        const Percentiles ringP = ComputePercentiles(runRingUs);
        std::cout << "  Run " << (run + 1)
                  << " | Legacy p50/p95/p99 (us): " << legP.p50Us << " / " << legP.p95Us << " / " << legP.p99Us
                  << " | Ring+Quads p50/p95/p99 (us): " << ringP.p50Us << " / " << ringP.p95Us << " / "
                  << ringP.p99Us << '\n';
    }

    const Percentiles totalLeg  = ComputePercentiles(allLegacyUs);
    const Percentiles totalRing = ComputePercentiles(allRingUs);
    const double      reduction = 100.0 * static_cast<double>(legacyVerts - quadVerts) /
                                  static_cast<double>(legacyVerts);

    std::cout << "Aggregate (" << (runs * kFramesPerRun) << " frames):\n"
              << "  Legacy     p50/p95/p99 (us): " << totalLeg.p50Us << " / " << totalLeg.p95Us << " / "
              << totalLeg.p99Us << '\n'
              << "  Ring+Quads p50/p95/p99 (us): " << totalRing.p50Us << " / " << totalRing.p95Us << " / "
              << totalRing.p99Us << '\n'
              << "  IR::Begin / draw calls per frame: " << legacyBegins << " / " << legacyDraws
              << " -> " << quadBegins << " / " << quadDraws << '\n'
              << "  Submitted vertices per frame: " << legacyVerts << " -> " << quadVerts
              << " (" << reduction << "% reduction)\n";
    Require(sink > 0, "benchmark sink non-zero");
}
}  // namespace

int main(int argc, char** argv)
{
    bool benchmarkMode = false;
    int  runs          = 5;
    for (int i = 1; i < argc; ++i)
    {
        const std::string_view arg(argv[i]);
        if (arg == "--benchmark")
        {
            benchmarkMode = true;
        }
        else if (arg == "--runs" && i + 1 < argc)
        {
            runs = std::max(1, std::atoi(argv[++i]));
        }
    }

    TestRingWraparoundAndCap();
    TestDecayShiftAndTrimParity();
    TestActiveSlotsReuseAndNullOwner();
    TestQuadVertexEmissionParity();
    std::cout << "All character blur trail contract tests passed.\n";

    if (benchmarkMode)
    {
        RunBenchmark(runs);
    }
    return 0;
}
