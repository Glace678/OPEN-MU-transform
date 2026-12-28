#include "Render/Core/GLContextEpoch.h"
#include "Render/Effects/JointRibbonMesh.h"
#include "Render/Effects/JointRibbonState.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace Ribbon = Render::Effects::Ribbon;

void Require(bool condition, const char* why)
{
    if (!condition) { std::fprintf(stderr, "%s\n", why); std::exit(1); }
}

void VerifyBufferOrphaning()
{
    std::size_t capacity = 0;
    std::size_t lastOrphan = 0;
    std::size_t lastWrite = 0;
    int orphans = 0;
    int writes = 0;
    constexpr std::size_t maxBytes = 1024;

    auto orphanOk = [&](std::size_t cap) { lastOrphan = cap; ++orphans; return true; };
    auto writeOk = [&](std::size_t bytes) { lastWrite = bytes; ++writes; return true; };

    Require(Ribbon::StreamOrphanUpload(capacity, 0, maxBytes, orphanOk, writeOk), "zero-byte upload must succeed");
    Require(orphans == 0 && writes == 0 && capacity == 0, "zero-byte upload must not issue GL calls");

    Require(Ribbon::StreamOrphanUpload(capacity, 100, maxBytes, orphanOk, writeOk), "initial upload must succeed");
    Require(capacity == 200 && lastOrphan == 200 && lastWrite == 100 && orphans == 1 && writes == 1,
            "initial upload must grow 2x and orphan before subdata");

    Require(Ribbon::StreamOrphanUpload(capacity, 150, maxBytes, orphanOk, writeOk), "steady upload must succeed");
    Require(capacity == 200 && lastOrphan == 200 && lastWrite == 150 && orphans == 2 && writes == 2,
            "steady upload must reuse tracked capacity");

    Require(Ribbon::StreamOrphanUpload(capacity, 600, maxBytes, orphanOk, writeOk), "near-max upload must succeed");
    Require(capacity == 600 && lastOrphan == 600 && lastWrite == 600, "near-max growth must clamp without overflow");

    Require(!Ribbon::StreamOrphanUpload(capacity, 1025, maxBytes, orphanOk, writeOk), "oversized upload must fail");
    Require(capacity == 600 && orphans == 3 && writes == 3, "oversized upload must not mutate capacity");

    auto orphanFail = [&](std::size_t) { ++orphans; return false; };
    Require(!Ribbon::StreamOrphanUpload(capacity, 32, maxBytes, orphanFail, writeOk), "failed orphan must fail upload");
    Require(capacity == 0 && writes == 3, "failed orphan must reset capacity and skip subdata");
}

void VerifyEboInvalidationOnFailure()
{
    std::vector<std::uint16_t> cached;
    const std::vector<std::uint16_t> indicesA{0, 1, 2, 0, 2, 3};
    const std::vector<std::uint16_t> indicesB{0, 1, 2, 0, 2, 3, 2, 3, 4};
    int vboUploads = 0;
    int eboUploads = 0;
    bool failVbo = false;
    bool failEbo = false;

    auto uploadVbo = [&]() { ++vboUploads; return !failVbo; };
    auto uploadEbo = [&]() { ++eboUploads; return !failEbo; };

    Require(Ribbon::UploadGeometry(cached, indicesA, uploadVbo, uploadEbo), "first geometry upload must succeed");
    Require(vboUploads == 1 && eboUploads == 1 && cached == indicesA, "first upload must cache indices");

    Require(Ribbon::UploadGeometry(cached, indicesA, uploadVbo, uploadEbo), "repeat upload must succeed");
    Require(vboUploads == 2 && eboUploads == 1, "unchanged indices must skip EBO upload");

    failEbo = true;
    Require(!Ribbon::UploadGeometry(cached, indicesB, uploadVbo, uploadEbo), "simulated EBO failure must abort upload");
    Require(vboUploads == 3 && eboUploads == 2 && cached.empty(),
            "failed EBO upload must invalidate cached indices immediately");

    failEbo = false;
    Require(Ribbon::UploadGeometry(cached, indicesA, uploadVbo, uploadEbo), "recovery upload must succeed");
    Require(vboUploads == 4 && eboUploads == 3 && cached == indicesA,
            "subsequent upload with previous indices must not skip stale EBO");

    failVbo = true;
    Require(!Ribbon::UploadGeometry(cached, indicesB, uploadVbo, uploadEbo), "failed VBO upload must abort");
    Require(vboUploads == 5 && eboUploads == 3 && cached == indicesA,
            "failed VBO upload must not touch EBO or cached indices");
}

void VerifyContextEpochReset()
{
    int ctxToken = 1;
    int winToken = 2;
    const void* const aliasedCtx = &ctxToken;
    const void* const aliasedWin = &winToken;
    constexpr std::uint32_t aliasedStandardProgram = 7u;

    const std::uint64_t epoch0 = MuGL::ContextEpoch::Current();
    const std::uint64_t epoch1 = MuGL::ContextEpoch::Advance();
    Require(epoch1 > epoch0, "context epoch must be strictly monotonic");

    Ribbon::ContextStamp bound{};
    const Ribbon::ContextStamp first{aliasedCtx, aliasedWin, epoch1, aliasedStandardProgram};
    Require(Ribbon::EvaluateContext(bound, first) == Ribbon::ContextAction::RebuildNewContext,
            "initial context must rebuild without deleting");
    bound = first;

    Require(Ribbon::EvaluateContext(bound, first) == Ribbon::ContextAction::Keep,
            "steady-state context must keep existing program without GL queries");
    Require(first.SameContext(bound), "steady-state context must match SameContext");

    const Ribbon::ContextStamp newStandard{aliasedCtx, aliasedWin, epoch1, aliasedStandardProgram + 1u};
    Require(Ribbon::EvaluateContext(bound, newStandard) == Ribbon::ContextAction::RebuildSameContext,
            "same-epoch standard program change must delete and rebuild in same context");

    // Simulate context teardown + recreation where context pointer, window pointer,
    // and program ID all alias their prior values.
    const std::uint64_t teardownEpoch = MuGL::ContextEpoch::Advance();
    const std::uint64_t recreatedEpoch = MuGL::ContextEpoch::Advance();
    Require(recreatedEpoch > teardownEpoch && teardownEpoch > epoch1, "teardown and recreate must advance epoch");

    const Ribbon::ContextStamp aliasedRecreated{aliasedCtx, aliasedWin, recreatedEpoch, aliasedStandardProgram};
    Require(!aliasedRecreated.SameContext(bound),
            "recreated context with aliased pointers must not match previous epoch");
    Require(Ribbon::EvaluateContext(bound, aliasedRecreated) == Ribbon::ContextAction::RebuildNewContext,
            "aliased pointers/program IDs after epoch bump must drop stale handles without cross-context delete");
}

int main()
{
    using Point = std::array<float, 3>;
    std::array<std::array<Point, 4>, 200> quad{};
    for (int age = 0; age < 200; ++age)
        for (int side = 0; side < 4; ++side) quad[age][side] = {float(age), float(side), float(age + side)};

    // Independent reference: emit the six vertices of every old GL_QUADS face
    // explicitly, keeping each segment's face order and discrete color boundary.
    for (unsigned mask : {1u, 2u, 3u})
        for (int reverse = 0; reverse <= 3; ++reverse)
            for (bool tiled : {false, true})
                for (bool thunder : {false, true})
                    for (double fade : {-2.2, -0.1, 7.999, 46.5, 201.})
                    {
                        constexpr int count = 199;
                        Ribbon::Mesh mesh;
                        auto visible = [](int a) { return a != 2 && a != 5 && a != 77; };
                        mesh.Append(31, count, mask, visible, [&](int a) -> const auto& { return quad[a]; },
                            [&](int a){ return Ribbon::Shade(a, fade); });
                        std::size_t cursor{};
                        for (int a = 0; a < count; ++a)
                        {
                            if (!visible(a)) continue;
                            const int legacyWhole = static_cast<int>(fade);
                            const int shade = legacyWhole == a ? 2 : legacyWhole < a ? 1 : 3;
                            for (int f = 0; f < 2; ++f)
                            {
                                if (!(mask & (1u << f))) continue;
                                constexpr int localSides[] = {0,1,1,0,1,0};
                                constexpr int localAge[] = {0,0,1,0,1,1};
                                for (int k = 0; k < 6; ++k)
                                {
                                    Require(cursor < mesh.indices.size(), "missing triangle index");
                                    const auto& v = mesh.vertices.at(mesh.indices[cursor++]);
                                    const int age = a + localAge[k];
                                    const int side = localSides[k] + (f ? 0 : 2);
                                    Require(v.x == float(age) && v.y == float(side) && v.z == float(age + side),
                                            "triangle vertex mismatch");
                                    Require(v.info[0] == age && v.info[1] == 31 && v.info[2] == f*2 + localSides[k] &&
                                            v.info[3] == shade, "triangle metadata mismatch");
                                    constexpr float phase = .43f;
                                    float legacyU = tiled ? (count-age)/16.f : reverse == 3 ? 1.f-age/198.f : (count-age)/198.f;
                                    float scroll = phase;
                                    if (thunder) { legacyU *= 2.f; legacyU -= scroll; }
                                    if (tiled) { scroll *= 2.f; legacyU *= 2.f; legacyU -= scroll; }
                                    if (reverse == 2) legacyU = 1.f - legacyU;
                                    if (f && thunder) legacyU += scroll * 2.f;
                                    const bool isV2 = f ? localSides[k] == 1 : localSides[k] == 0;
                                    const float legacyV = reverse == 1 ? float(!isV2) : float(isV2);
                                    const auto uv = Ribbon::UV(age, v.info[2], count, 198, reverse, tiled, thunder, phase);
                                    Require(uv[0] == legacyU && uv[1] == legacyV, "per-face scroll or reverse UV mismatch");
                                }
                            }
                        }
                        Require(cursor == mesh.indices.size(), "extra geometry");
                    }
    Ribbon::Mesh maxRun;
    for (int i = 0; i < 64; ++i)
        maxRun.Append(i, 199, 3, [](int) { return true; }, [&](int a)->const auto& { return quad[a]; },
            [](int a) { return Ribbon::Shade(a, 22.5); });
    Require(maxRun.vertices.size() < 65536 && maxRun.indices.size() == 64u*199u*12u,
            "16-bit draw capacity or topology drift");
    const std::size_t resident = maxRun.vertices.size()*sizeof(Ribbon::Vertex) + maxRun.indices.size()*2;
    const std::size_t legacy = maxRun.indices.size()*36;
    Require(resident * 4 < legacy, "compact resident representation no longer reduces bytes 4x");
    VerifyBufferOrphaning();
    VerifyEboInvalidationOnFailure();
    VerifyContextEpochReset();
    std::printf("joint ribbon indexed topology / UV / capacity / epoch / EBO invalidation OK: %zu vs %zu bytes\n",
                resident, legacy);
}
