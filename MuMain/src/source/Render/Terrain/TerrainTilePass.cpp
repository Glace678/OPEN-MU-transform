// Purpose: gather terrain tile geometry and draw visible tile material buckets.
// Entry points: RenderTerrainTile, RenderTerrainTile_After and FlushTerrainBuckets.
// Collaborators: the terrain shader, tile scratch and legacy draws.
// Invariant: opaque buckets, grass, editor overlay and transparency retain separate passes.
#include "stdafx.h"
#include "ZzzLodTerrain.h"
#include "TerrainPipelineParts.h"
#include "TerrainTileUv.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Shaders/PassthroughShader.h"
#include <GL/gl.h>
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Engine/Pathing/ZzzPath.h"
#include "Engine/Object/ZzzInterface.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "Render/Core/BindState.h"
#include "Render/Shaders/TerrainShader.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/RHI/RHI.h"
#include <algorithm>
#include <vector>

// ---- GLP-16: texture-pair tile bucketing ----
// RenderTerrainFace's shader branch used to issue one glDrawElements per visible tile (~8 GL
// calls to draw two triangles, per the task file's own audit) -- roughly 1,000-3,000 times per
// frame for a normal view. Gathering by (baseTex, overlayTex, waterFlags) and drawing once per
// bucket collapses that to the number of distinct texture pairs on screen, typically 5-20.
//
// Verified before writing this: the terrain shader pass runs with DisableAlphaBlend() (see
// RenderTerrain(), just before RenderTerrainFrustrum(EditFlag) for TerrainFlag ==
// TERRAIN_MAP_NORMAL) -- opaque, depth-tested, alpha-TESTED only (SyncAlphaRef's discard, which
// is order-independent) -- so reordering draws by texture pair instead of frustum-walk order is
// safe. The grass (TERRAIN_MAP_GRASS) and dev-editor (EditFlag) fallback paths never reach this
// branch at all (RenderTerrainFace's own `if (TerrainFlag != TERRAIN_MAP_GRASS)` / the shader
// branch's `TerrainShader::Instance().IsCreated()` guard) -- untouched by this change.
struct TerrainDrawBucket
{
    GLuint texBase        = 0;
    GLuint texOverlay     = 0;
    bool   baseIsWater    = false;
    bool   overlayIsWater = false;
    bool   alphaTest      = false;
    // Per-texture UV scale (upstream c6603879, merged 2026-08-12). Carried on the bucket rather
    // than applied per tile because GLP-16 moved the draw out of the tile walk. This is safe
    // without widening the bucket key: the scale is derived purely from the two bound textures'
    // dimensions, so it is a pure function of (texBase, texOverlay) -- every tile landing in a
    // given bucket necessarily computes the identical value. If a future change ever derives it
    // from anything tile-local, it must become part of the key instead.
    float               baseUVScale[2]    = {0.01f, 0.01f};
    float               overlayUVScale[2] = {0.01f, 0.01f};
    std::vector<GLuint> indices;  // 2 triangles (6 indices) appended per gathered tile
};

// Reused across frames -- .clear()'d via g_TerrainBucketCount, never reallocated, matching
// ImmediateRenderer.cpp's g_VertexBuffer pattern. Distinct texture pairs are few (5-20 typical)
// so a linear scan per tile is cheap and avoids writing a custom hash for the bucket key.
static std::vector<TerrainDrawBucket> g_TerrainBuckets;
static int                            g_TerrainBucketCount = 0;

// GLP-16 GPU-ms investigation: batches every bucket's indices into one shared upload per frame
// instead of one RHI::AppendBuffer call per bucket (was ~50-70 calls/frame) -- a real reduction
// in per-frame buffer-upload call count on its own merits. (Two earlier ideas tried alongside
// this -- sorting tiles within a bucket for vertex-cache locality, and sorting bucket draw order
// by texture for bind-cache locality -- were reverted after the actual GPU-ms cost this whole
// investigation was chasing turned out to be a measurement artifact, not a real cost; see this
// task's file for the full story. This batching step stayed because it's independently
// worthwhile, not because it fixed anything.)
static std::vector<GLuint> g_TerrainFlushScratch;

struct TerrainFlushRange
{
    size_t indexOffset;  // element offset into g_TerrainFlushScratch/the frame's single upload
    size_t indexCount;
    int    bucketIndex;  // index into g_TerrainBuckets, to read texBase/texOverlay/water flags back
};
static std::vector<TerrainFlushRange> g_TerrainFlushRanges;

static RHI::BufferHandle g_TerrainDynamicEBO;

static TerrainDrawBucket& GetTerrainBucket(GLuint texBase, GLuint texOverlay, bool baseIsWater, bool overlayIsWater,
                                           bool alphaTest)
{
    for (int i = 0; i < g_TerrainBucketCount; i++)
    {
        TerrainDrawBucket& b = g_TerrainBuckets[i];
        if (b.texBase == texBase && b.texOverlay == texOverlay && b.baseIsWater == baseIsWater &&
            b.overlayIsWater == overlayIsWater && b.alphaTest == alphaTest)
            return b;
    }
    if (g_TerrainBucketCount >= (int)g_TerrainBuckets.size())
        g_TerrainBuckets.emplace_back();
    TerrainDrawBucket& b = g_TerrainBuckets[g_TerrainBucketCount++];
    b.texBase            = texBase;
    b.texOverlay         = texOverlay;
    b.baseIsWater        = baseIsWater;
    b.overlayIsWater     = overlayIsWater;
    b.alphaTest          = alphaTest;
    b.indices.clear();
    return b;
}

// Called once, after RenderTerrainFrustrum's whole tile walk has gathered every visible tile
// into a bucket -- draws each non-empty bucket with one glDrawElements. Must run with
// g_VAO_Terrain still bound (TerrainShader's sampler/uniform state is already bound by the
// caller too). Resets the bucket count for next frame; capacity is kept.
void Render::Terrain::FlushTerrainBuckets()
{
    if (g_TerrainBucketCount == 0)
        return;

    if (!g_TerrainDynamicEBO.IsValid())
    {
        // Sized for a reasonably wide view (2000 tiles); RHI::AppendBuffer grows it on demand
        // for wider ones, same policy PlanarShadowShader's own dynamic VBO uses.
        g_TerrainDynamicEBO = RHI::CreateIndexBuffer(nullptr, 2000 * 6 * sizeof(GLuint), RHI::BufferUsage::Dynamic);
    }

    // Concatenate every bucket's indices into ONE flat upload instead of one AppendBuffer call
    // per bucket.
    g_TerrainFlushScratch.clear();
    g_TerrainFlushRanges.clear();
    for (int i = 0; i < g_TerrainBucketCount; i++)
    {
        TerrainDrawBucket& b = g_TerrainBuckets[i];
        if (b.indices.empty())
            continue;

        const size_t indexOffset = g_TerrainFlushScratch.size();
        g_TerrainFlushScratch.insert(g_TerrainFlushScratch.end(), b.indices.begin(), b.indices.end());
        g_TerrainFlushRanges.push_back({indexOffset, b.indices.size(), i});
    }

    if (g_TerrainFlushRanges.empty())
    {
        g_TerrainBucketCount = 0;
        return;
    }

    // One upload for the whole frame's terrain geometry, then one draw per bucket out of it via
    // DrawIndexed's firstIndex offset -- no repeated glBufferSubData+draw handoff on the same
    // buffer within a frame.
    const size_t   byteOffset = RHI::AppendBuffer(g_TerrainDynamicEBO, g_TerrainFlushScratch.data(),
                                                  g_TerrainFlushScratch.size() * sizeof(GLuint));
    const uint32_t baseIndex  = (uint32_t)(byteOffset / sizeof(GLuint));

    // GLP-16 GPU-ms investigation: named group so this block shows up as one filterable "Terrain"
    // entry in RenderDoc/Nsight instead of ~50-70 unlabeled glDrawElements calls buried among the
    // frame's ~1,400 other draws. GpuTimerBegin/End moved here too (tightly around the real GPU
    // submission) -- MainScene.cpp's call site now uses FRAME_PROFILE_CPU_ONLY(Terrain), which
    // does NOT auto-time the GPU, specifically so this pair is the only one that fires. A clean
    // Nsight capture of just this block measured <0.01ms of real GPU time; the ~3-5ms $glstats
    // had been reporting was CPU gather/sort/flush time (before this point in the frame) leaking
    // into the old whole-scope timer window, not real draw cost. See GLP-16's task file.
    PushTerrainDebugGroup("Terrain");
    FrameProfiler::GpuTimerBegin(FrameProfiler::Pass::Terrain);
    RHI::BindIndexBuffer(g_TerrainDynamicEBO);
    for (const TerrainFlushRange& range : g_TerrainFlushRanges)
    {
        TerrainDrawBucket& b = g_TerrainBuckets[range.bucketIndex];

        if (b.alphaTest)
            EnableAlphaTest();
        else
            DisableAlphaBlend();

        TerrainShader::Instance().SetBaseTexture(b.texBase);
        TerrainShader::Instance().SetOverlayTexture(b.texOverlay);
        // Upstream c6603879's per-texture UV scale, applied once per bucket instead of once per
        // tile -- see the gather site and TerrainDrawBucket for why bucket granularity is exact
        // here rather than an approximation. Dirty-checked inside SetUVScale().
        TerrainShader::Instance().SetUVScale(b.baseUVScale[0], b.baseUVScale[1], b.overlayUVScale[0],
                                             b.overlayUVScale[1]);
        TerrainShader::Instance().SetWaterFlags(b.baseIsWater, b.overlayIsWater);
        TerrainShader::Instance().SyncAlphaRef();

        RHI::DrawIndexed(RHI::Topology::TriangleList, (uint32_t)range.indexCount,
                         baseIndex + (uint32_t)range.indexOffset);
    }
    DisableAlphaBlend();
    FrameProfiler::GpuTimerEnd(FrameProfiler::Pass::Terrain);
    PopTerrainDebugGroup();

    g_TerrainBucketCount = 0;
}

namespace
{
bool AllTerrainCornersOpaque()
{
    return TerrainMappingAlpha[TerrainIndex1] >= 1.f && TerrainMappingAlpha[TerrainIndex2] >= 1.f &&
           TerrainMappingAlpha[TerrainIndex3] >= 1.f && TerrainMappingAlpha[TerrainIndex4] >= 1.f;
}

bool AnyTerrainCornerHasAlpha()
{
    return TerrainMappingAlpha[TerrainIndex1] > 0.f || TerrainMappingAlpha[TerrainIndex2] > 0.f ||
           TerrainMappingAlpha[TerrainIndex3] > 0.f || TerrainMappingAlpha[TerrainIndex4] > 0.f;
}

void EmitCrywolfSplash(float xf, float yf, int texture, bool allCornersOpaque)
{
    // TASK-30 phase 1: Crywolf-1st base-layer water splash particles (FaceTexture's
    // WD_34CRYWOLF_1ST && Texture==5 check specifically, not the broader baseIsWater).
    if (!allCornersOpaque && gMapManager.WorldActive == WD_34CRYWOLF_1ST && texture == 5 &&
        Hero != nullptr && rand_fps_check(50))
    {
        vec3_t Pos, Light;
        Vector(0.30f, 0.40f, 0.20f, Light);
        float sx = xf * TERRAIN_SCALE + (float)((rand() % 100 + 1) * 1.0f);
        float sy = yf * TERRAIN_SCALE + (float)((rand() % 100 + 1) * 1.0f);
        Vector(sx, sy, Hero->Object.Position[2] + 10.f, Pos);
        CreateParticle(BITMAP_SPOT_WATER, Pos, Hero->Object.Angle, Light, 0);
    }
}

std::optional<Render::Terrain::TileUvLayer> ReadShaderTileLayer(int texture, bool scrollWater)
{
    using namespace Render::Terrain;
    const auto* bitmap = Bitmaps.FindTexture(BITMAP_MAPTILE + texture);
    if (bitmap == nullptr)
        return std::nullopt;
    const auto scale = MeasureTileUv(bitmap->TextureNumber, bitmap->Width, bitmap->Height, TileUvDensity::Standard);
    if (!scale)
        return std::nullopt;
    return TileUvLayer{bitmap->TextureNumber, *scale, scrollWater};
}

} // namespace

void Render::Terrain::AppendShaderTerrainTile(const Render::Terrain::TileUvLayers& layers, bool alphaTest)
{
    const auto& base = layers.base;
    const auto& overlay = layers.overlay;
    auto& bucket = GetTerrainBucket(base.texture, overlay.texture, base.scrollWater, overlay.scrollWater, alphaTest);
    // Two static VBO triangles keep their winding. Shader positions are in world units.
    bucket.indices.push_back(static_cast<GLuint>(TerrainIndex1));
    bucket.indices.push_back(static_cast<GLuint>(TerrainIndex2));
    bucket.indices.push_back(static_cast<GLuint>(TerrainIndex3));
    bucket.indices.push_back(static_cast<GLuint>(TerrainIndex1));
    bucket.indices.push_back(static_cast<GLuint>(TerrainIndex3));
    bucket.indices.push_back(static_cast<GLuint>(TerrainIndex4));
    bucket.baseUVScale[0] = base.scale.u / TERRAIN_SCALE;
    bucket.baseUVScale[1] = base.scale.v / TERRAIN_SCALE;
    bucket.overlayUVScale[0] = overlay.scale.u / TERRAIN_SCALE;
    bucket.overlayUVScale[1] = overlay.scale.v / TERRAIN_SCALE;
}

bool Render::Terrain::TerrainTextureUsesAlphaCutout(int texture)
{
    const int world = gMapManager.WorldActive;
    if (world == WD_39KANTURU_3RD)
        return texture == 3;
    if (world >= WD_45CURSEDTEMPLE_LV1 && world <= WD_45CURSEDTEMPLE_LV6)
        return texture == 4;
    if (world == WD_51HOME_6TH_CHAR)
        return texture == 2;
    if (world >= WD_69EMPIREGUARDIAN1 && world <= WD_74NEW_CHARACTER_SCENE)
        return texture == 10;
#ifdef ASG_ADD_MAP_KARUTAN
    if (IsKarutanMap())
        return texture == 12;
#endif  // ASG_ADD_MAP_KARUTAN
    return false;
}

bool Render::Terrain::ShouldSkipShaderTerrainTile(int texture)
{
    return gMapManager.WorldActive == WD_39KANTURU_3RD && texture == 100;
}

void Render::Terrain::QueueShaderTerrainTile(float xf, float yf, int xi, int yi)
{
    if (xi < 0 || xi >= TERRAIN_SIZE - 1 || yi < 0 || yi >= TERRAIN_SIZE - 1)
        return;
    int        tex1              = TerrainMappingLayer1[TerrainIndex1];
    int        tex2              = TerrainMappingLayer2[TerrainIndex1];
    const int  originalTex1      = tex1;
    const int  originalTex2      = tex2;
    const bool allCornersOpaque  = AllTerrainCornersOpaque();
    const int  activeBaseTexture = allCornersOpaque ? originalTex2 : originalTex1;

    // Defer Kanturu 3rd texture 100 to RenderTerrain_After() so it never writes early opaque depth.
    if (ShouldSkipShaderTerrainTile(activeBaseTexture))
        return;

    const bool alphaTest = TerrainTextureUsesAlphaCutout(activeBaseTexture);

    // A fully opaque second layer uses no scrolling base texture.
    const bool baseIsWater =
        !allCornersOpaque &&
        (originalTex1 == 5 || (originalTex1 == 11 && (gMapManager.IsPKField() || IsDoppelGanger2())));

    EmitCrywolfSplash(xf, yf, originalTex1, allCornersOpaque);

    // TASK-30 phase 1: Atlans/Doppelganger3 substitute the overlay with animated water
    // whenever this tile's Layer2 is water - ported from the legacy overlay-blend special
    // case (RenderTerrainFace, non-VBO branch). Applied before the alpha collapse below so
    // both a full-Layer2 tile and a partially-blended tile correctly show animated water.
    // Legacy passes Water=false explicitly for this case - the animation comes from
    // WaterTextureNumber cycling which static bitmap is bound, not UV scroll - so
    // overlayIsWater stays false here (no phase-2 scroll needed on top).
    bool overlayIsWater;
    if ((gMapManager.WorldActive == WD_7ATLANSE || IsDoppelGanger3()) && originalTex2 == 5)
    {
        tex2           = BITMAP_WATER - BITMAP_MAPTILE + WaterTextureNumber;
        overlayIsWater = false;
    }
    else
    {
        // TASK-30 phase 2: generic alpha-blend overlay path. Legacy's Water flag for this
        // pass carries over from the base's value and is only cleared if the overlay's own
        // texture isn't water (ZzzLodTerrain.cpp ~1794-1798) - i.e. both layers must be
        // water for the overlay pass to animate.
        overlayIsWater = baseIsWater && (originalTex2 == 5);
    }

    if (allCornersOpaque)
    {
        tex1 = tex2;
    }
    else if (TerrainMappingAlpha[TerrainIndex1] <= 0.f && TerrainMappingAlpha[TerrainIndex2] <= 0.f &&
             TerrainMappingAlpha[TerrainIndex3] <= 0.f && TerrainMappingAlpha[TerrainIndex4] <= 0.f)
    {
        tex2 = tex1;
    }

    const auto base = ReadShaderTileLayer(tex1, baseIsWater);
    auto overlay = tex2 == tex1 ? base : ReadShaderTileLayer(tex2, overlayIsWater);
    if (overlay && tex1 == tex2)
        overlay->scrollWater = overlayIsWater;
    const auto layers = Render::Terrain::ResolveTileUvLayers(base, overlay);
    if (layers)
        AppendShaderTerrainTile(*layers, alphaTest);
}

namespace
{

void DrawLegacyTerrainTile(float xf, float yf, int xi, int yi)
{
    int  Texture;
    bool Alpha;
    bool Water = false;
    if (AllTerrainCornersOpaque())
    {
        Texture = TerrainMappingLayer2[TerrainIndex1];
        Alpha   = false;
    }
    else
    {
        Texture = TerrainMappingLayer1[TerrainIndex1];
        Alpha   = true;
        if (Texture == 5)
        {
            Water = true;
        }
        if (Texture == 11 && (gMapManager.IsPKField() || IsDoppelGanger2()))
            Water = true;
    }
    if (FaceTexture(Texture, xf, yf, Water, false))
        RenderFace(Texture, xi, yi);

    if (!AnyTerrainCornerHasAlpha())
        return;
    if ((gMapManager.WorldActive == WD_7ATLANSE || IsDoppelGanger3()) &&
        TerrainMappingLayer2[TerrainIndex1] == 5)
    {
        Texture = BITMAP_WATER - BITMAP_MAPTILE + WaterTextureNumber;
        if (FaceTexture(Texture, xf, yf, false, true))
            RenderFaceBlend(Texture, xi, yi);
        return;
    }

    if (!Alpha)
        return;
    Texture = TerrainMappingLayer2[TerrainIndex1];
    if (Texture != 5)
        Water = false;
    if (Texture != 255 && FaceTexture(Texture, xf, yf, Water, false))
        RenderFaceAlpha(Texture, xi, yi);
}

void DrawTerrainGrass(float xf, int xi, int yi)
{
    if (AnyTerrainCornerHasAlpha() || CurrentLayer != 0 || gMapManager.InBloodCastle())
        return;
    int Texture = BITMAP_MAPGRASS + TerrainMappingLayer1[TerrainIndex1];

    BITMAP_t* pBitmap = Bitmaps.FindTexture(Texture);
    if (!pBitmap)
    return;

    float Height = pBitmap->Height * 2.f;
    BindTexture(Texture);

    if (gMapManager.IsPKField() || IsDoppelGanger2())
        EnableAlphaBlend();

    float Width = 64.f / 256.f;
    float su    = xf * Width;
    su += TerrainGrassTexture[yi & TERRAIN_SIZE_MASK];
    TEXCOORD(TerrainTextureCoord[0], su, 0.f);
    TEXCOORD(TerrainTextureCoord[1], su + Width, 0.f);
    TEXCOORD(TerrainTextureCoord[2], su + Width, 1.f);
    TEXCOORD(TerrainTextureCoord[3], su, 1.f);
    VectorCopy(TerrainVertex[0], TerrainVertex[3]);
    VectorCopy(TerrainVertex[2], TerrainVertex[1]);
    TerrainVertex[0][2] += Height;
    TerrainVertex[1][2] += Height;
    TerrainVertex[0][0] += -50.f;
    TerrainVertex[1][0] += -50.f;
    TerrainVertex[0][1] += Render::Terrain::TerrainWindAtColumn(xi);
    TerrainVertex[1][1] += Render::Terrain::TerrainWindAtColumn(xi + 1);
    // IR::Begin() already binds PassthroughShader with SetUseTexture(true) internally -
    // this is a hot per-tile call (every visible grass tile, every frame), so avoid the
    // redundant second glUseProgram/glUniform1i that a duplicate SetUseTexture(true) here
    // would cost.
    IR::Begin(GL_QUADS);
    IR::TexCoord2f(TerrainTextureCoord[0][0], TerrainTextureCoord[0][1]);
    IR::Color3fv(PrimaryTerrainLight[TerrainIndex1]);
    IR::Vertex3fv(TerrainVertex[0]);
    IR::TexCoord2f(TerrainTextureCoord[1][0], TerrainTextureCoord[1][1]);
    IR::Color3fv(PrimaryTerrainLight[TerrainIndex2]);
    IR::Vertex3fv(TerrainVertex[1]);
    IR::TexCoord2f(TerrainTextureCoord[2][0], TerrainTextureCoord[2][1]);
    IR::Color3fv(PrimaryTerrainLight[TerrainIndex3]);
    IR::Vertex3fv(TerrainVertex[2]);
    IR::TexCoord2f(TerrainTextureCoord[3][0], TerrainTextureCoord[3][1]);
    IR::Color3fv(PrimaryTerrainLight[TerrainIndex4]);
    IR::Vertex3fv(TerrainVertex[3]);
    IR::End();

    if (gMapManager.IsPKField() || IsDoppelGanger2())
        DisableAlphaBlend();
}
} // namespace

void RenderTerrainFace(float xf, float yf, int xi, int yi, float lodf)
{
    RenderTerrainVisual(xi, yi);
    if (TerrainFlag == TERRAIN_MAP_GRASS)
    {
        DrawTerrainGrass(xf, xi, yi);
        return;
    }
    if (TerrainShader::Instance().IsCreated())
    {
        Render::Terrain::QueueShaderTerrainTile(xf, yf, xi, yi);
        return;
    }
    DrawLegacyTerrainTile(xf, yf, xi, yi);
}

void RenderTerrainFace_After(float xf, float yf, int xi, int yi, float lodf)
{
    if (TerrainFlag == TERRAIN_MAP_GRASS)
        return;
    const bool overlayOpaque = AllTerrainCornersOpaque();
    const int texture = overlayOpaque ? TerrainMappingLayer2[TerrainIndex1] : TerrainMappingLayer1[TerrainIndex1];
    const bool water = !overlayOpaque && texture == 5;
    if (FaceTexture(texture, xf, yf, water, false))
        RenderFace_After(texture, xi, yi);
}

extern PATH* path;

extern int SelectWall;

namespace
{
#ifdef SHOW_PATH_INFO
void DrawPathDebugTile()
{
#ifdef CSK_DEBUG_MAP_PATHFINDING
    if (g_bShowPath == true)
#endif  // CSK_DEBUG_MAP_PATHFINDING
    {
        if (2 <= path->GetClosedStatus(TerrainIndex1))
        {
            EnableAlphaTest();
            DisableTexture();
            IR::Begin(GL_TRIANGLE_FAN);
            PassthroughShader::Instance().SetUseTexture(false);
            if (4 <= path->GetClosedStatus(TerrainIndex1))
                IR::Color4f(0.3f, 0.3f, 1.0f, 0.5f);
            else
                IR::Color4f(1.0f, 1.0f, 1.0f, 0.3f);
            for (int i = 0; i < 4; i++)
                IR::Vertex3fv(TerrainVertex[i]);
            IR::End();
            DisableAlphaBlend();
        }
    }
}
#endif

bool SelectEditorTerrainTile(float xf, float yf)
{
#ifdef _DEBUG
    if (EditFlag != EDIT_LIGHT)
    {
        DisableTexture();
        IR::Begin(GL_LINE_STRIP);
        PassthroughShader::Instance().SetUseTexture(false);
        IR::Color3f(0.5f, 0.5f, 0.5f);
        for (int i = 0; i < 4; i++)
            IR::Vertex3fv(TerrainVertex[i]);
        IR::End();
        DisableAlphaBlend();
    }
#endif  // _DEBUG

    vec3_t Normal;
    FaceNormalize(TerrainVertex[0], TerrainVertex[1], TerrainVertex[2], Normal);
    bool Success = CollisionDetectLineToFace(MousePosition, MouseTarget, 3, TerrainVertex[0], TerrainVertex[1],
                                             TerrainVertex[2], TerrainVertex[3], Normal);
    if (Success == false)
    {
        FaceNormalize(TerrainVertex[0], TerrainVertex[2], TerrainVertex[3], Normal);
        Success = CollisionDetectLineToFace(MousePosition, MouseTarget, 3, TerrainVertex[0], TerrainVertex[2],
                                            TerrainVertex[3], TerrainVertex[1], Normal);
    }
    if (Success == true)
    {
        SelectFlag = true;
        SelectXF   = xf;
        SelectYF   = yf;
    }
#ifdef CSK_DEBUG_MAP_ATTRIBUTE
    if (EditFlag == EDIT_WALL &&
        ((SelectWall == 0 && (TerrainWall[TerrainIndex1] & TW_NOMOVE) == TW_NOMOVE) ||
         (SelectWall == 2 && (TerrainWall[TerrainIndex1] & TW_SAFEZONE) == TW_SAFEZONE) ||
         (SelectWall == 6 && (TerrainWall[TerrainIndex1] & TW_CAMERA_UP) == TW_CAMERA_UP) ||
         (SelectWall == 7 && (TerrainWall[TerrainIndex1] & TW_NOATTACKZONE) == TW_NOATTACKZONE) ||
         (SelectWall == 8 && (TerrainWall[TerrainIndex1] & TW_ATT1) == TW_ATT1) ||
         (SelectWall == 9 && (TerrainWall[TerrainIndex1] & TW_ATT2) == TW_ATT2) ||
         (SelectWall == 10 && (TerrainWall[TerrainIndex1] & TW_ATT3) == TW_ATT3) ||
         (SelectWall == 11 && (TerrainWall[TerrainIndex1] & TW_ATT4) == TW_ATT4) ||
         (SelectWall == 12 && (TerrainWall[TerrainIndex1] & TW_ATT5) == TW_ATT5) ||
         (SelectWall == 13 && (TerrainWall[TerrainIndex1] & TW_ATT6) == TW_ATT6) ||
         (SelectWall == 14 && (TerrainWall[TerrainIndex1] & TW_ATT7) == TW_ATT7)))
    {
        DisableDepthTest();
        EnableAlphaTest();
        DisableTexture();

        glBegin(GL_TRIANGLE_FAN);
        glColor4f(1.f, 0.5f, 0.5f, 0.3f);
        for (int i = 0; i < 4; i++)
        {
            glVertex3fv(TerrainVertex[i]);
        }
        glEnd();

        DisableAlphaBlend();
    }
#endif  // CSK_DEBUG_MAP_ATTRIBUTE

    return Success;
}
} // namespace

bool RenderTerrainTile(float xf, float yf, int xi, int yi, float lodf, int lodi, bool Flag)
{
    TerrainIndex1 = TERRAIN_INDEX(xi, yi);
    if ((TerrainWall[TerrainIndex1] & TW_NOGROUND) == TW_NOGROUND && !Flag)
        return false;

    TerrainIndex2 = TERRAIN_INDEX(xi + lodi, yi);
    TerrainIndex3 = TERRAIN_INDEX(xi + lodi, yi + lodi);
    TerrainIndex4 = TERRAIN_INDEX(xi, yi + lodi);

    float sx = xf * TERRAIN_SCALE;
    float sy = yf * TERRAIN_SCALE;

    Vector(sx, sy, BackTerrainHeight[TerrainIndex1], TerrainVertex[0]);
    Vector(sx + TERRAIN_SCALE, sy, BackTerrainHeight[TerrainIndex2], TerrainVertex[1]);
    Vector(sx + TERRAIN_SCALE, sy + TERRAIN_SCALE, BackTerrainHeight[TerrainIndex3], TerrainVertex[2]);
    Vector(sx, sy + TERRAIN_SCALE, BackTerrainHeight[TerrainIndex4], TerrainVertex[3]);

    if ((TerrainWall[TerrainIndex1] & TW_HEIGHT) == TW_HEIGHT)
        TerrainVertex[0][2] = g_fSpecialHeight;
    if ((TerrainWall[TerrainIndex2] & TW_HEIGHT) == TW_HEIGHT)
        TerrainVertex[1][2] = g_fSpecialHeight;
    if ((TerrainWall[TerrainIndex3] & TW_HEIGHT) == TW_HEIGHT)
        TerrainVertex[2][2] = g_fSpecialHeight;
    if ((TerrainWall[TerrainIndex4] & TW_HEIGHT) == TW_HEIGHT)
        TerrainVertex[3][2] = g_fSpecialHeight;

    if (Flag)
        return SelectEditorTerrainTile(xf, yf);

    RenderTerrainFace(xf, yf, xi, yi, lodf);
#ifdef SHOW_PATH_INFO
    DrawPathDebugTile();
#endif
    return false;
}

void RenderTerrainTile_After(float xf, float yf, int xi, int yi, float lodf, int lodi, bool Flag)
{
    TerrainIndex1 = TERRAIN_INDEX(xi, yi);
    TerrainIndex2 = TERRAIN_INDEX(xi + lodi, yi);
    TerrainIndex3 = TERRAIN_INDEX(xi + lodi, yi + lodi);
    TerrainIndex4 = TERRAIN_INDEX(xi, yi + lodi);

    float sx = xf * TERRAIN_SCALE;
    float sy = yf * TERRAIN_SCALE;

    Vector(sx, sy, BackTerrainHeight[TerrainIndex1], TerrainVertex[0]);
    Vector(sx + TERRAIN_SCALE, sy, BackTerrainHeight[TerrainIndex2], TerrainVertex[1]);
    Vector(sx + TERRAIN_SCALE, sy + TERRAIN_SCALE, BackTerrainHeight[TerrainIndex3], TerrainVertex[2]);
    Vector(sx, sy + TERRAIN_SCALE, BackTerrainHeight[TerrainIndex4], TerrainVertex[3]);

    if ((TerrainWall[TerrainIndex1] & TW_HEIGHT) == TW_HEIGHT)
        TerrainVertex[0][2] = g_fSpecialHeight;
    if ((TerrainWall[TerrainIndex2] & TW_HEIGHT) == TW_HEIGHT)
        TerrainVertex[1][2] = g_fSpecialHeight;
    if ((TerrainWall[TerrainIndex3] & TW_HEIGHT) == TW_HEIGHT)
        TerrainVertex[2][2] = g_fSpecialHeight;
    if ((TerrainWall[TerrainIndex4] & TW_HEIGHT) == TW_HEIGHT)
        TerrainVertex[3][2] = g_fSpecialHeight;

    if (!Flag)
    {
        if ((TerrainWall[TerrainIndex1] & TW_NOGROUND) != TW_NOGROUND)
            RenderTerrainFace_After(xf, yf, xi, yi, lodf);
    }
}

std::vector<Render::Terrain::TerrainBucketSummary> Render::Terrain::SnapshotTerrainBuckets()
{
    std::vector<TerrainBucketSummary> summaries;
    summaries.reserve(static_cast<std::size_t>(g_TerrainBucketCount));
    for (int i = 0; i < g_TerrainBucketCount; ++i)
    {
        const TerrainDrawBucket& b = g_TerrainBuckets[i];
        summaries.push_back(TerrainBucketSummary{
            b.texBase, b.texOverlay, b.baseIsWater, b.overlayIsWater, b.alphaTest, b.indices.size()});
    }
    return summaries;
}

void Render::Terrain::ResetTerrainBuckets()
{
    g_TerrainBucketCount = 0;
}

void Render::Terrain::ReleaseTerrainBuckets()
{
    if (g_TerrainDynamicEBO.IsValid())
    {
        RHI::DestroyBuffer(g_TerrainDynamicEBO);
        g_TerrainDynamicEBO = {};
    }
    g_TerrainBucketCount = 0;
}
