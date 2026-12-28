#include "Camera/ClipFrustum.h"
#include "Render/Effects/ActiveSlots.h"
#include "Render/Effects/BillboardBasis.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Terrain/TerrainLightGrid.h"
#include "Render/Terrain/TerrainLightUpload.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>

namespace L = Render::Terrain::Lighting;
namespace S = Render::Effects::Step;
void require(bool b, const char* what) { if (!b) { std::cerr << what << '\n'; std::abort(); } }

namespace Render::Effects::Step {
int replayed;
void Replay(const Command& c) { require(c.typeOrRange == 3, "replay payload"); ++replayed; }
}
void pools()
{
    struct Slot { bool Live{}; };
    std::array<Slot, 16> slots{};
    Render::Effects::ActiveSlots<16> pool;
    auto acquire = [&](int expected, double epoch) {
        int i = pool.Acquire(slots.data(), epoch);
        require(i == expected, "lowest available slot");
        if (i >= 0) slots[i].Live = true;
    };
    for (int i = 0; i < 16; ++i) acquire(i, 0.);
    acquire(-1, 0.);
    // External map unload clears Live without informing our index.
    slots = {};
    acquire(0, 0.); acquire(1, 0.); acquire(2, 0.);
    std::vector<int> seen;
    for (int i : pool.Visit(slots.data()))
    {
        seen.push_back(i);
        if (i == 1) { slots[i].Live = false; acquire(3, 1.); }
    }
    require((seen == std::vector<int>{0,1,2,3}), "reentrant birth/death iteration");
    slots[0].Live = false;
    for (int i : pool.Visit(slots.data())) { (void)i; }  // reclaim both holes
    seen.clear();
    for (int i : pool.Visit(slots.data()))
    {
        seen.push_back(i);
        if (i == 2) { acquire(0, 2.); acquire(1, 2.); }
    }
    require((seen == std::vector<int>{2,3}), "new lower index must not repeat visited slot");
    require(pool.Generation(0) == 3 && pool.Born(0) == 2., "slot generation identity");
}

using RGB = float[3];
static RGB cpu[65536], baseline[65536], baked[65536], gpu[2][65536];
static L::DirtyGrid previous, pending[2];
void lights()
{
    for (int i = 0; i < 65536; ++i)
        for (int c = 0; c < 3; ++c) cpu[i][c] = baked[i][c] = (i % (11+c))*.01f;
    std::memcpy(gpu[0], baked, sizeof baked); std::memcpy(gpu[1], baked, sizeof baked);
    int maxMismatch = 0;
    std::size_t uploaded = 0;
    for (int frame = 0; frame < 56; ++frame)
    {
        std::memcpy(baseline, baked, sizeof baked);
        previous.Consume(L::AllChunks, [&](int start,int n) {
            std::memcpy(cpu[start], baked[start], sizeof(RGB)*n);
            for (int i = start; i < start+n; ++i)
                for (auto& p : pending) p.Mark(i/256,i%256,1);
        });
        if (frame == 24) for (auto& p : pending) p.MarkAll();  // replacement/context loss
        if (frame <= 36) for (int k = 0; k < 32; ++k)
        {
            const float x = (k*29+frame*3)%262 - 3.45f, y = (k*61+frame*7)%264 - 5.2f;
            const int r = 1+(k%6);
            const float rgb[3]{.32f, k%2 ? -.4f : .2f, .96f};
            const auto mode = static_cast<L::Clamp>(k%3);
            L::Paint(x,y,rgb,r,cpu,mode,[&](int row,int first,int n) {
                previous.Mark(row,first,n); for (auto& p : pending) p.Mark(row,first,n);
            });
            for (int yy = int(y)-r; yy <= int(y)+r; ++yy)
                for (int xx = int(x)-r; xx <= int(x)+r; ++xx)
                {
                    const float w = (r-std::sqrt((x-xx)*(x-xx)+(y-yy)*(y-yy)))/r;
                    if (w <= 0.f) continue;
                    auto& color = baseline[(yy&255)*256+(xx&255)];
                    for (int c=0;c<3;++c)
                    {
                        color[c] += w*rgb[c];
                        if (mode != L::Clamp::None) color[c] = std::max(0.f,color[c]);
                        if (mode == L::Clamp::Unit) color[c] = std::min(1.f,color[c]);
                    }
                }
        }
        require(!std::memcmp(cpu, baseline, sizeof cpu), "dirty CPU restore vs full reference, incl toroidal edges");
        const int page = frame%2;
        auto visible = [&](int cx, int cy){ return frame >= 48 || (cx + cy*2 + frame/3) % 5 == 0; };
        pending[page].Consume(visible, [&](int start,int n){
            require(n>0 && start>=0 && start+n<=65536, "upload range bounds");
            std::memcpy(gpu[page][start], cpu[start], n*sizeof(RGB)); uploaded += n*sizeof(RGB);
            if (frame >= 50) require(false,"no uploads on quiescent warmed buffers");
        },8);
        for (int i=0;i<65536;++i)
            if (visible((i%256)/16,(i/256)/16))
                maxMismatch += bool(std::memcmp(gpu[page][i],baseline[i],sizeof(RGB)));
    }
    require(!maxMismatch && uploaded, "camera cut must expose exact data on both alternating buffers");
}

void lightUploadStream()
{
    for (int i = 0; i < 65536; ++i)
        for (int c = 0; c < 3; ++c)
            cpu[i][c] = baked[i][c] = 0.25f + static_cast<float>(c) * 0.1f;

    std::memcpy(gpu[0], baked, sizeof baked);
    std::memcpy(gpu[1], baked, sizeof baked);
    // Paint sentinel values in gpu[0] to prove clean gaps inside [minOff, minOff + spanBytes)
    // are never overwritten by StreamLightSpans.
    for (int i = 0; i < 65536; ++i)
    {
        gpu[0][i][0] = 0.77f;
        gpu[0][i][1] = 0.88f;
        gpu[0][i][2] = 0.99f;
    }

    L::DirtyGrid grid;
    const float rgb[3]{0.2f, 0.3f, 0.4f};
    L::Paint(64.f, 64.f, rgb, 6, cpu, L::Clamp::Unit,
             [&](int row, int first, int count) { grid.Mark(row, first, count); });

    std::vector<L::LightVertexSpan> spans;
    grid.Consume(L::AllChunks, [&](int first, int count) { spans.push_back({first, count}); }, 8);
    require(spans.size() > 1, "radius-6 light should span multiple rows");

    // 1. Mapped-range fast path: 1 map + 1 unmap + 0 subData; clean gaps stay at sentinel.
    int mapCalls = 0, unmapCalls = 0, recoverCalls = 0, subDataCalls = 0;
    std::size_t mappedOffset = 0, mappedLength = 0;
    auto* gpuBytes = reinterpret_cast<unsigned char*>(gpu[0]);
    const bool didUpload = L::StreamLightSpans(
        spans, cpu, sizeof(RGB),
        [&](std::size_t offset, std::size_t length) -> void* {
            ++mapCalls;
            mappedOffset = offset;
            mappedLength = length;
            return gpuBytes + offset;
        },
        [&]() { ++unmapCalls; return true; },
        [&]() { ++recoverCalls; },
        [&](std::size_t, std::size_t, const void*) { ++subDataCalls; });
    require(didUpload && mapCalls == 1 && unmapCalls == 1 && recoverCalls == 0 && subDataCalls == 0,
            "mapped-range upload should use exactly one map-unmap pair");
    const std::size_t expectedMin = static_cast<std::size_t>(spans.front().firstVertex) * sizeof(RGB);
    const std::size_t expectedEnd =
        static_cast<std::size_t>(spans.back().firstVertex + spans.back().vertexCount) * sizeof(RGB);
    require(mappedOffset == expectedMin && mappedLength == expectedEnd - expectedMin,
            "mapped range bounds must match bounding dirty span");

    std::vector<bool> isDirty(65536, false);
    for (const auto& s : spans)
        for (int v = s.firstVertex; v < s.firstVertex + s.vertexCount; ++v)
            isDirty[v] = true;
    for (int v = spans.front().firstVertex; v < spans.back().firstVertex + spans.back().vertexCount; ++v)
    {
        if (isDirty[v])
            require(std::memcmp(gpu[0][v], cpu[v], sizeof(RGB)) == 0, "dirty vertex must match CPU");
        else
            require(gpu[0][v][0] == 0.77f && gpu[0][v][1] == 0.88f && gpu[0][v][2] == 0.99f,
                    "clean gap vertex inside mapped range must remain untouched");
    }

    // 2. Null-map fallback: 0 unmap, per-span subData, clean gaps still preserved.
    for (int i = 0; i < 65536; ++i)
    {
        gpu[1][i][0] = 0.66f;
        gpu[1][i][1] = 0.55f;
        gpu[1][i][2] = 0.44f;
    }
    mapCalls = unmapCalls = recoverCalls = subDataCalls = 0;
    auto* gpu1Bytes = reinterpret_cast<unsigned char*>(gpu[1]);
    const bool didFallback = L::StreamLightSpans(
        spans, cpu, sizeof(RGB),
        [&](std::size_t, std::size_t) -> void* { ++mapCalls; return nullptr; },
        [&]() { ++unmapCalls; return true; },
        [&]() { ++recoverCalls; },
        [&](std::size_t offset, std::size_t length, const void* src) {
            ++subDataCalls;
            std::memcpy(gpu1Bytes + offset, src, length);
        });
    require(didFallback && mapCalls == 1 && unmapCalls == 0 && recoverCalls == 0 &&
                subDataCalls == static_cast<int>(spans.size()),
            "null map must fall back to per-span subData without calling unmap");
    for (int v = spans.front().firstVertex; v < spans.back().firstVertex + spans.back().vertexCount; ++v)
    {
        if (isDirty[v])
            require(std::memcmp(gpu[1][v], cpu[v], sizeof(RGB)) == 0, "fallback dirty vertex must match CPU");
        else
            require(gpu[1][v][0] == 0.66f && gpu[1][v][1] == 0.55f && gpu[1][v][2] == 0.44f,
                    "fallback clean gap vertex must remain untouched");
    }

    // 3. Unmap failure (context loss / driver reset): invokes recoverStore once.
    recoverCalls = subDataCalls = unmapCalls = 0;
    const bool didRecover = L::StreamLightSpans(
        spans, cpu, sizeof(RGB),
        [&](std::size_t offset, std::size_t) -> void* { return gpuBytes + offset; },
        [&]() { ++unmapCalls; return false; },
        [&]() { ++recoverCalls; std::memcpy(gpu[0], cpu, sizeof cpu); },
        [&](std::size_t, std::size_t, const void*) { ++subDataCalls; });
    require(didRecover && unmapCalls == 1 && recoverCalls == 1 && subDataCalls == 0,
            "unmap failure must invoke recoverStore once");
    require(std::memcmp(gpu[0], cpu, sizeof cpu) == 0, "recovered store must match CPU");

    // 4. Empty spans: no-op with zero callbacks.
    spans.clear();
    mapCalls = unmapCalls = recoverCalls = subDataCalls = 0;
    const bool didEmpty = L::StreamLightSpans(
        spans, cpu, sizeof(RGB),
        [&](std::size_t, std::size_t) -> void* { ++mapCalls; return gpuBytes; },
        [&]() { ++unmapCalls; return true; },
        [&]() { ++recoverCalls; },
        [&](std::size_t, std::size_t, const void*) { ++subDataCalls; });
    require(!didEmpty && !mapCalls && !unmapCalls && !recoverCalls && !subDataCalls,
            "empty spans must issue zero GL callbacks");
}

void clockTest()
{
    bool live = true;
    std::uint64_t generation = 1;
    float pos[3]{}, light[3]{.2f,.8f,1.f};
    for (int rate : {30,60,144,240})
    {
        S::Pass pass; double now=0.; float scale = 25.f/rate;
        int ticks=0, outputFrames=0;
        auto step = [&] {
            ++ticks;
            require(scale == 1.f && std::abs(now-40.*ticks)<1.e-6,"canonical step time");
            S::Source source({&live,&generation,generation});
            if (!S::Record(S::Kind::AddLight,3,0,0.f,0.f,pos,light)) ++outputFrames;
        };
        S::Run(pass,scale,now,0,0,step);
        S::replayed = 0;
        for (int i=1;i<=rate*2;++i)
        {
            now = i*1000./rate;
            S::Run(pass,scale,now,0,0,step);
            require(std::abs(now-i*1000./rate)<1.e-8 && scale==25.f/rate, "scope restored");
        }
        require(ticks==50 && outputFrames==50 && S::replayed>0,"two physical seconds / repeat transient light");
        ++generation;
        auto old = S::replayed; now += 1.;
        S::Run(pass,scale,now,0,0,step);
        require(S::replayed==old, "recycled emitter must not replay");
    }
}
void geometry()
{
    float view[3][4] = {{.8f,-.6f,0.f,-12.f},{.6f,.8f,0.f,9.f},{0.f,0.f,1.f,-77.f}};
    Render::Effects::BillboardBasis basis(view);
    float p[]{23.f,-66.f,109.f};
    for (float deg : {0.f,29.f,-174.f,450.f}) {
        int i = 0;
        basis.Quad(p,13.f,19.f,deg,[&](float u,float v,float x,float y,float z) {
            float rad=deg*3.14159265358979323846f/180.f;
            float sx=(i==0||i==3)?-13.f:13.f, sy=(i<2)?-19.f:19.f;
            float xx=23.f*.8f+(-66.f)*(-.6f)-12.f+sx*std::cos(rad)-sy*std::sin(rad);
            float yy=23.f*.6f+(-66.f)*.8f+9.f+sx*std::sin(rad)+sy*std::cos(rad);
            require(std::abs(xx-x)<2e-5f && std::abs(yy-y)<2e-5f && z==32.f,"billboard corners vs legacy rotation");
            require(u==(sx>0.f) && v==(sy<0.f),"texture seam orientation");
            ++i;
        });
        require(i==4,"quad cardinality");
    }
    float identity[16]{}, tilted[16]{};
    for(int j:{0,5,10,15}) identity[j]=tilted[j]=1.f;
    tilted[8]=1.f;
    Camera::ClipFrustum frustum; frustum.Build(identity,tilted);
    float high[]{1.5f,0.f,-.75f}, ground[]{1.5f,0.f,0.f};
    require(frustum.TestSphere(high,0.f) && !frustum.TestSphere(ground,0.f) &&
            frustum.MayIntersectColumn(1.5,0,0) && !frustum.MayIntersectColumn(15,0,0),"height-blind caller conservative column");
}
int main(){ pools(); lights(); lightUploadStream(); clockTest(); geometry(); std::cout<<"runtime contracts passed\n"; }
