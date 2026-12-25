// Drives production ObjectBlur pool, ring buffer, decay, and GL_QUADS batching without a GL context.
#include "stdafx.h"
#include "Engine/Object/ZzzObject.h"
#include "Render/Effects/ZzzEffect.h"
#include "UI/NewUI/NewUISystem.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace
{
constexpr int kMaxObjectBlurs     = 1000;
constexpr int kMaxObjectBlurTails = 600;

struct RecordedVertex
{
    std::array<float, 3> pos{};
    std::array<float, 3> color{};
    float                u = 0.f;
    float                v = 0.f;
};

struct RecordedBatch
{
    GLenum                      mode    = 0;
    int                         texture = -1;
    std::vector<RecordedVertex> vertices;
};

struct CaptureState
{
    int                        blendCalls = 0;
    int                        bindCalls  = 0;
    int                        currentTex = -1;
    bool                       inBegin    = false;
    std::array<float, 3>       color{};
    float                      texU = 0.f;
    float                      texV = 0.f;
    std::vector<RecordedBatch> batches;

    void Reset()
    {
        blendCalls = 0;
        bindCalls  = 0;
        currentTex = -1;
        inBegin    = false;
        batches.clear();
    }
};

CaptureState g_capture;

void Require(bool ok, const char* message)
{
    if (ok)
    {
        return;
    }
    std::cerr << "FAILED: " << message << '\n';
    std::exit(EXIT_FAILURE);
}

bool Near(float a, float b)
{
    return std::fabs(a - b) < 1e-4f;
}

OBJECT* FakeOwner(int id)
{
    return reinterpret_cast<OBJECT*>(static_cast<std::uintptr_t>(id) * 64u);
}

void PushSample(OBJECT* owner, float x, int type = 0, int subType = 0, int limitLife = 10)
{
    vec3_t p1{x, 1.f, 2.f};
    vec3_t p2{x, 11.f, 12.f};
    vec3_t light{0.8f, 0.4f, 0.2f};
    CreateObjectBlur(owner, p1, p2, light, type, false, subType, limitLife);
}

void TestEmptyPoolSkips()
{
    ClearAllObjectBlurs();
    g_capture.Reset();
    RenderObjectBlurs();
    Require(g_capture.blendCalls == 0, "Empty pool should not enable alpha blend");
    Require(g_capture.bindCalls == 0, "Empty pool should not bind textures");
    Require(g_capture.batches.empty(), "Empty pool should not emit draw batches");
}

void TestOwnerAndSubtypeReuse()
{
    ClearAllObjectBlurs();
    OBJECT* ownerA = FakeOwner(1);
    OBJECT* ownerB = FakeOwner(2);

    PushSample(ownerA, 10.f, 0, 1);
    PushSample(ownerA, 20.f, 0, 2);
    PushSample(ownerA, 30.f, 0, 1);
    PushSample(ownerA, 40.f, 0, 2);
    PushSample(ownerB, 50.f, 3, 0);
    PushSample(ownerB, 60.f, 3, 0);

    g_capture.Reset();
    RenderObjectBlurs();
    Require(g_capture.batches.size() == 3, "Expected 3 batches for two subtypes on ownerA plus ownerB");
    Require(g_capture.batches[0].mode == GL_QUADS && g_capture.batches[0].vertices.size() == 4,
            "ownerA subtype 1 should emit 1 quad");
    Require(Near(g_capture.batches[0].vertices[0].pos[0], 30.f) &&
                Near(g_capture.batches[0].vertices[3].pos[0], 10.f),
            "ownerA subtype 1 should reuse its own slot");
    Require(Near(g_capture.batches[1].vertices[0].pos[0], 40.f) &&
                Near(g_capture.batches[1].vertices[3].pos[0], 20.f),
            "ownerA subtype 2 should reuse its own slot");
    Require(g_capture.batches[2].texture == BITMAP_BLUR2, "Type 3 should resolve to BITMAP_BLUR2");

    RemoveObjectBlurs(ownerA, 1);
    g_capture.Reset();
    RenderObjectBlurs();
    Require(g_capture.batches.size() == 2, "Removing subtype 1 should keep subtype 2 and ownerB");
    Require(Near(g_capture.batches[0].vertices[0].pos[0], 40.f), "Remaining ownerA blur should be subtype 2");

    RemoveObjectBlurs(ownerA, 0);
    g_capture.Reset();
    RenderObjectBlurs();
    Require(g_capture.batches.size() == 1, "Removing subtype 0 should clear all blurs for ownerA");

    ClearAllObjectBlurs();
    g_capture.Reset();
    RenderObjectBlurs();
    Require(g_capture.batches.empty(), "ClearAllObjectBlurs should reap all active slots");
}

void TestSlotRecyclingAndFullPoolDrop()
{
    ClearAllObjectBlurs();
    WorldTime = 100.0;

    for (int i = 1; i <= kMaxObjectBlurs; ++i)
    {
        PushSample(FakeOwner(i), static_cast<float>(i), 0, 0, 5);
        PushSample(FakeOwner(i), static_cast<float>(i) + 0.5f, 0, 0, 5);
    }

    // Pool is full: additional owner should be dropped cleanly.
    PushSample(FakeOwner(kMaxObjectBlurs + 1), 9999.f, 0, 0, 5);
    PushSample(FakeOwner(kMaxObjectBlurs + 1), 9999.5f, 0, 0, 5);

    g_capture.Reset();
    RenderObjectBlurs();
    Require(g_capture.batches.size() == static_cast<size_t>(kMaxObjectBlurs),
            "Full pool should render exactly MAX_OBJECT_BLURS and drop overflow");

    // Free a middle slot and verify it is recycled on the next CreateObjectBlur.
    RemoveObjectBlurs(FakeOwner(500), 0);
    PushSample(FakeOwner(kMaxObjectBlurs + 2), 777.f, 5, 0, 5);
    PushSample(FakeOwner(kMaxObjectBlurs + 2), 778.f, 5, 0, 5);

    g_capture.Reset();
    RenderObjectBlurs();
    Require(g_capture.batches.size() == static_cast<size_t>(kMaxObjectBlurs),
            "Recycled slot should restore full pool capacity");
    Require(g_capture.batches[499].texture == BITMAP_LAVA &&
                Near(g_capture.batches[499].vertices[0].pos[0], 778.f),
            "Recycled slot should preserve ascending slot order at index 499");

    ClearAllObjectBlurs();
}

void TestRingWraparound()
{
    ClearAllObjectBlurs();
    OBJECT* owner = FakeOwner(10);

    constexpr int kSamples = 650;
    for (int i = 0; i < kSamples; ++i)
    {
        PushSample(owner, static_cast<float>(i), 0, 0, 30);
    }

    g_capture.Reset();
    RenderObjectBlurs();
    Require(g_capture.batches.size() == 1, "Single blur should emit exactly 1 GL_QUADS batch");
    const auto& batch = g_capture.batches[0];
    Require(batch.mode == GL_QUADS, "Batch mode must be GL_QUADS");

    constexpr int kExpectedSegments = kMaxObjectBlurTails - 2;  // Number caps at 599 -> 598 segments
    Require(batch.vertices.size() == static_cast<size_t>(kExpectedSegments * 4),
            "Wrapped ring should emit 598 quad segments (2392 vertices)");

    // Age 0 is newest sample (649); age 598 is oldest rendered sample (649 - 598 = 51).
    Require(Near(batch.vertices[0].pos[0], 649.f), "Newest wrapped sample should be at age 0");
    Require(Near(batch.vertices[3].pos[0], 648.f), "Second newest wrapped sample should be at age 1");
    Require(Near(batch.vertices.back().pos[0], 51.f), "Oldest rendered wrapped sample should be 51");

    ClearAllObjectBlurs();
}

void TestDecayHeadDuplicationAndExpiry()
{
    ClearAllObjectBlurs();
    FPS_ANIMATION_FACTOR = 1.f;
    OBJECT* owner        = FakeOwner(20);

    PushSample(owner, 10.f, 0, 0, 3);
    PushSample(owner, 20.f, 0, 0, 3);
    PushSample(owner, 30.f, 0, 0, 3);
    PushSample(owner, 40.f, 0, 0, 3);  // Ages 0..3: 40, 30, 20, 10

    MoveObjectBlurs();  // LifeTime 3->2, Number 4->3, ages 0..2: 40, 40, 30
    g_capture.Reset();
    RenderObjectBlurs();
    Require(g_capture.batches.size() == 1, "Blur should remain active after first decay step");
    const auto& verts = g_capture.batches[0].vertices;
    Require(verts.size() == 8, "Number=3 should emit 2 segments (8 vertices)");
    Require(Near(verts[0].pos[0], 40.f) && Near(verts[3].pos[0], 40.f),
            "Decay step must duplicate head sample into age 0 and shift previous head to age 1");
    Require(Near(verts[4].pos[0], 40.f) && Near(verts[7].pos[0], 30.f),
            "Decay step must preserve shifted tail samples");

    MoveObjectBlurs();  // LifeTime 2->1, Number 3->2, ages 0..1: 40, 40
    g_capture.Reset();
    RenderObjectBlurs();
    Require(g_capture.batches.size() == 1 && g_capture.batches[0].vertices.size() == 4,
            "Second decay step should leave 1 segment");
    Require(Near(g_capture.batches[0].vertices[0].pos[0], 40.f) &&
                Near(g_capture.batches[0].vertices[3].pos[0], 40.f),
            "Second decay step should keep duplicated head");

    MoveObjectBlurs();  // LifeTime 1->0 -> expired and reaped
    g_capture.Reset();
    RenderObjectBlurs();
    Require(g_capture.blendCalls == 0 && g_capture.batches.empty(),
            "Expired blur must be reaped and skipped on render");
}

void TestDiscontinuityFiltering()
{
    ClearAllObjectBlurs();
    OBJECT* owner113    = FakeOwner(30);
    OBJECT* owner114    = FakeOwner(31);
    OBJECT* ownerNormal = FakeOwner(32);

    // Push 4 points: 0 -> 10 (ok), 10 -> 500 (jump > 300), 500 -> 520 (ok).
    for (int subType : {113, 114})
    {
        OBJECT* owner = subType == 113 ? owner113 : owner114;
        PushSample(owner, 0.f, 0, subType, 10);
        PushSample(owner, 10.f, 0, subType, 10);
        PushSample(owner, 500.f, 0, subType, 10);
        PushSample(owner, 520.f, 0, subType, 10);
    }
    PushSample(ownerNormal, 0.f, 0, 0, 10);
    PushSample(ownerNormal, 10.f, 0, 0, 10);
    PushSample(ownerNormal, 500.f, 0, 0, 10);
    PushSample(ownerNormal, 520.f, 0, 0, 10);

    g_capture.Reset();
    RenderObjectBlurs();
    Require(g_capture.batches.size() == 3, "Expected 3 batches for discontinuity test");

    // SubType 113 and 114 skip the 500->10 jump, leaving 2 segments (8 vertices).
    for (size_t idx = 0; idx < 2; ++idx)
    {
        const auto& verts = g_capture.batches[idx].vertices;
        Require(verts.size() == 8, "SubType 113/114 must filter >300-unit discontinuity segment");
        Require(Near(verts[0].pos[0], 520.f) && Near(verts[3].pos[0], 500.f), "First normal segment preserved");
        Require(Near(verts[4].pos[0], 10.f) && Near(verts[7].pos[0], 0.f), "Second normal segment preserved");
    }

    // Normal SubType 0 keeps all 3 segments (12 vertices).
    Require(g_capture.batches[2].vertices.size() == 12, "Non-113/114 subtype must not filter large jumps");

    ClearAllObjectBlurs();
}
}  // namespace

extern "C" void __wrap__Z16EnableAlphaBlendv()
{
    ++g_capture.blendCalls;
}

extern "C" void __wrap__Z11BindTexturei(int tex)
{
    ++g_capture.bindCalls;
    g_capture.currentTex = tex;
}

extern "C" void __wrap__ZN2IR5BeginEj(GLenum mode)
{
    Require(!g_capture.inBegin, "Nested IR::Begin call");
    g_capture.inBegin = true;
    g_capture.batches.push_back({mode, g_capture.currentTex, {}});
}

extern "C" void __wrap__ZN2IR3EndEv()
{
    Require(g_capture.inBegin, "Unmatched IR::End call");
    g_capture.inBegin = false;
}

extern "C" void __wrap__ZN2IR7Color3fEfff(float r, float g, float b)
{
    g_capture.color = {r, g, b};
}

extern "C" void __wrap__ZN2IR10TexCoord2fEff(float u, float v)
{
    g_capture.texU = u;
    g_capture.texV = v;
}

extern "C" void __wrap__ZN2IR9Vertex3fvEPKf(const float* p)
{
    Require(g_capture.inBegin && !g_capture.batches.empty(), "IR::Vertex3fv outside Begin/End");
    g_capture.batches.back().vertices.push_back({{p[0], p[1], p[2]}, g_capture.color, g_capture.texU, g_capture.texV});
}

extern "C" SEASON3B::CNewUIOptionWindow* __wrap__ZNK8SEASON3B12CNewUISystem21GetUI_NewOptionWindowEv(const void*)
{
    return nullptr;
}

int main()
{
    TestEmptyPoolSkips();
    TestOwnerAndSubtypeReuse();
    TestSlotRecyclingAndFullPoolDrop();
    TestRingWraparound();
    TestDecayHeadDuplicationAndExpiry();
    TestDiscontinuityFiltering();
    std::cout << "PASS object blur ActiveSlots, ring wraparound, decay duplication, discontinuity, and GL_QUADS tests\n";
    return 0;
}
