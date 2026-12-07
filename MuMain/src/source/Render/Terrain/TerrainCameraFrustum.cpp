// Purpose: construct the real terrain frustum and retain the XY compatibility hull.
// Entry points: CreateFrustrum, TestFrustrum2D and ResetFrustrumBoundsFullTerrain.
// Collaborators: the camera and TerrainVisibilityRuntime.
// Invariant: 2D hull tests cannot exclude geometry that passes the real frustum.
#include "stdafx.h"
#include "ZzzLodTerrain.h"
#include "TerrainPipelineParts.h"
#include "TerrainVisibilityRuntime.h"
#include "Camera/CameraManager.h"
#include "Camera/CameraMove.h"
#include "Camera/CameraProjection.h"
#include "Camera/ConvexHull2D.h"
#include "Engine/Object/CullingConstants.h"
#include <algorithm>
#include <cmath>

// DevEditor function declarations
#ifdef _EDITOR
extern "C" bool DevEditor_ShouldShowTileGrid();
extern "C" void DevEditor_GetDefaultTrapezoidMultipliers(float* outNearMul, float* outFarMul);
// Returns true + fills outputs when the Orbital override is active (in MAIN_SCENE).
// Returns false otherwise - caller must fall back to the default pyramid hull.
extern "C" bool DevEditor_GetOrbitalHullTrapezoid(float* outFarDist, float* outFarWidth, float* outNearDist,
                                                  float* outNearWidth);
#endif

// Terrain iteration bounds - limits which tiles are visited by rendering/lighting loops.
int FrustrumBoundMinX = 0;
int FrustrumBoundMinY = 0;
int FrustrumBoundMaxX = TERRAIN_SIZE_MASK;
int FrustrumBoundMaxY = TERRAIN_SIZE_MASK;

// 2D frustum convex hull vertices (in tile coordinates, i.e. world * 0.01).
// Source hull is at most 12 (8 camera frustum corners + 4 terrain-cull extension
// corners; legacy trapezoid uses 4). Sutherland-Hodgman clipping against a
// single plane can grow an N-vertex convex polygon to N+1 vertices, so the
// post-clip storage needs to be at least 13. Use 16 for headroom and to
// accommodate any future multi-plane clipping extension.
static constexpr int MAX_HULL_VERTICES = 16;
float                FrustrumX[MAX_HULL_VERTICES];
float                FrustrumY[MAX_HULL_VERTICES];
int                  FrustrumCount = 4;


extern int GetScreenWidth();

namespace
{
// Iteration bounds are snapped to a tile grid of this size so we iterate whole LOD tiles.
constexpr int TERRAIN_ITERATION_TILE = 4;

// Insertion-sort threshold for degenerate-edge detection during hull expansion.
constexpr float EDGE_LENGTH_EPSILON = 0.001f;

// Bisector scale clamp when interior angle approaches 180 deg (cosHalf  to  0).
constexpr float BISECTOR_COS_MIN = 0.1f;

}

// Compute FrustrumBound{Min,Max}{X,Y} from the current FrustrumX/Y/Count hull.
// Snaps to a TERRAIN_ITERATION_TILE grid and clamps to valid terrain range.
static void ComputeIterationBoundsFromHull()
{
    if (FrustrumCount <= 0)
        return;

    float minX = FrustrumX[0], minY = FrustrumY[0];
    float maxX = FrustrumX[0], maxY = FrustrumY[0];
    for (int i = 1; i < FrustrumCount; i++)
    {
        if (FrustrumX[i] < minX)
            minX = FrustrumX[i];
        if (FrustrumY[i] < minY)
            minY = FrustrumY[i];
        if (FrustrumX[i] > maxX)
            maxX = FrustrumX[i];
        if (FrustrumY[i] > maxY)
            maxY = FrustrumY[i];
    }

    constexpr int T   = TERRAIN_ITERATION_TILE;
    FrustrumBoundMinX = (int)(minX) / T * T - T;
    FrustrumBoundMinY = (int)(minY) / T * T - T;
    FrustrumBoundMaxX = (int)(maxX) / T * T + T;
    FrustrumBoundMaxY = (int)(maxY) / T * T + T;
    FrustrumBoundMinX = std::max(FrustrumBoundMinX, 0);
    FrustrumBoundMinY = std::max(FrustrumBoundMinY, 0);
    // Clamp so the final 4x4 block fits in [TERRAIN_SIZE_MASK]. With T=4 this is
    // TERRAIN_SIZE - T = 252; clamping to TERRAIN_SIZE_MASK - T (= 251) would
    // leave tiles 252-255 at the high edge of the map permanently un-iterated.
    FrustrumBoundMaxX = std::min(FrustrumBoundMaxX, TERRAIN_SIZE - T);
    FrustrumBoundMaxY = std::min(FrustrumBoundMaxY, TERRAIN_SIZE - T);
}

// Build a CW convex hull from points projected to tile-space XY, storing into
// FrustrumX/Y/Count, then compute iteration bounds.
static void BuildHull2DAndBounds(const float* ptsX, const float* ptsY, int numPts)
{
    const int n = std::min(numPts, MAX_HULL_VERTICES);

    Point2D sorted[MAX_HULL_VERTICES];
    for (int i = 0; i < n; i++)
    {
        sorted[i].x = ptsX[i];
        sorted[i].y = ptsY[i];
    }

    SortPoints2D(sorted, n);

    Point2D hull[MAX_HULL_VERTICES];
    int     k = ConvexHullCCW(sorted, n, hull, MAX_HULL_VERTICES);

    // Reverse to CW (TestFrustrum2D expects CW winding)
    FrustrumCount = k;
    for (int i = 0; i < k; i++)
    {
        FrustrumX[i] = hull[k - 1 - i].x;
        FrustrumY[i] = hull[k - 1 - i].y;
    }

    ComputeIterationBoundsFromHull();
}

// Expand CW convex hull outward by `offset` tiles.
// Compensates for TestFrustrum2D only checking tile centers - tiles at the hull
// boundary whose centers are just outside would otherwise be culled even though
// part of the tile is visible. Expanding by ~1 tile ensures full coverage.
static void ExpandHullOutward(float offset)
{
    if (FrustrumCount < 3)
        return;

    float newX[MAX_HULL_VERTICES], newY[MAX_HULL_VERTICES];

    for (int i = 0; i < FrustrumCount; i++)
    {
        int prev = (i + FrustrumCount - 1) % FrustrumCount;
        int next = (i + 1) % FrustrumCount;

        // Edge directions
        float e1x  = FrustrumX[i] - FrustrumX[prev];
        float e1y  = FrustrumY[i] - FrustrumY[prev];
        float len1 = sqrtf(e1x * e1x + e1y * e1y);

        float e2x  = FrustrumX[next] - FrustrumX[i];
        float e2y  = FrustrumY[next] - FrustrumY[i];
        float len2 = sqrtf(e2x * e2x + e2y * e2y);

        if (len1 < EDGE_LENGTH_EPSILON || len2 < EDGE_LENGTH_EPSILON)
        {
            newX[i] = FrustrumX[i];
            newY[i] = FrustrumY[i];
            continue;
        }

        // Outward normals for CW winding: (-ey, ex) / len
        float n1x = -e1y / len1, n1y = e1x / len1;
        float n2x = -e2y / len2, n2y = e2x / len2;

        // Bisector direction
        float bx   = n1x + n2x;
        float by   = n1y + n2y;
        float blen = sqrtf(bx * bx + by * by);

        if (blen > EDGE_LENGTH_EPSILON)
        {
            bx /= blen;
            by /= blen;
            // Scale by 1/cos(halfAngle) to maintain perpendicular offset distance.
            // Clamp cosHalf at BISECTOR_COS_MIN so the expansion is continuous at
            // very flat corners (cap at offset / BISECTOR_COS_MIN) rather than
            // jumping to a fixed multiplier.
            float cosHalf = n1x * bx + n1y * by;
            float scale   = offset / std::max(cosHalf, BISECTOR_COS_MIN);
            newX[i]       = FrustrumX[i] + bx * scale;
            newY[i]       = FrustrumY[i] + by * scale;
        }
        else
        {
            newX[i] = FrustrumX[i] + n1x * offset;
            newY[i] = FrustrumY[i] + n1y * offset;
        }
    }

    for (int i = 0; i < FrustrumCount; i++)
    {
        FrustrumX[i] = newX[i];
        FrustrumY[i] = newY[i];
    }

    ComputeIterationBoundsFromHull();
}

namespace
{
#ifdef _EDITOR
bool TrySpectatorHull()
{
    ICamera*       spectated = CameraManager::Instance().GetSpectatedCamera();
    const ICamera* cam       = spectated ? spectated : CameraManager::Instance().GetActiveCamera();
    if (cam)
    {
        const Frustum& frustum = cam->GetFrustum();
        FrustrumCount          = frustum.Get2DCount();
        const float* srcX      = frustum.Get2DX();
        const float* srcY      = frustum.Get2DY();
        float        px[12], py[12];
        for (int i = 0; i < FrustrumCount; i++)
        {
            px[i] = srcX[i];
            py[i] = srcY[i];
        }
        BuildHull2DAndBounds(px, py, FrustrumCount);
        ExpandHullOutward(1.0f);
        return true;
    }
    return false;
}
#endif

float TerrainViewportAspect()
{
    // Viewport aspect ratio (matching BeginOpengl's calculation)
    int                 refWidth  = SceneFlag == CHARACTER_SCENE ? REFERENCE_WIDTH : GetScreenWidth();
    int                 refHeight = REFERENCE_HEIGHT;
    if (SceneFlag == LOG_IN_SCENE)
        refHeight = 430;
    float vpW    = (float)(refWidth * WindowWidth) / (float)REFERENCE_WIDTH;
    float vpH    = (float)(refHeight * WindowHeight) / (float)REFERENCE_HEIGHT;
    return vpW / vpH;
}

#ifdef _EDITOR
bool TryOrbitalOverride(CameraMode currentMode, float aspect)
{
    float ovFarDist = 0, ovFarW = 0, ovNearDist = 0, ovNearW = 0;
    if (currentMode == CameraMode::Orbital &&
        DevEditor_GetOrbitalHullTrapezoid(&ovFarDist, &ovFarW, &ovNearDist, &ovNearW))
    {
        const float farHalf  = ovFarW * 0.5f;
        const float nearHalf = ovNearW * 0.5f;

        // 8 view-space corners: 4 near quad + 4 far quad. Y extent (view-up)
        // tracks X extent via aspect so the projected ground shape reads
        // as "wider/deeper" intuitively when camera pitches down.
        const float farHalfH  = farHalf / aspect;
        const float nearHalfH = nearHalf / aspect;

        vec3_t viewPts[8];
        Vector(-nearHalf, nearHalfH, -ovNearDist, viewPts[0]);
        Vector(nearHalf, nearHalfH, -ovNearDist, viewPts[1]);
        Vector(nearHalf, -nearHalfH, -ovNearDist, viewPts[2]);
        Vector(-nearHalf, -nearHalfH, -ovNearDist, viewPts[3]);
        Vector(-farHalf, farHalfH, -ovFarDist, viewPts[4]);
        Vector(farHalf, farHalfH, -ovFarDist, viewPts[5]);
        Vector(farHalf, -farHalfH, -ovFarDist, viewPts[6]);
        Vector(-farHalf, -farHalfH, -ovFarDist, viewPts[7]);

        float opx[8], opy[8];
        for (int i = 0; i < 8; i++)
        {
            vec3_t world;
            VectorIRotate(viewPts[i], g_Camera.Matrix, world);
            VectorAdd(world, g_Camera.Position, world);
            opx[i] = world[0] * 0.01f;
            opy[i] = world[1] * 0.01f;
        }

        BuildHull2DAndBounds(opx, opy, 8);
        ExpandHullOutward(1.0f);
        return true;
    }
    return false;
}
#endif

void ComputeClippedBounds()
{
    // Recompute bounds from clipped hull
    float minX = FrustrumX[0], minY = FrustrumY[0];
    float maxX = FrustrumX[0], maxY = FrustrumY[0];
    for (int i = 1; i < FrustrumCount; i++)
    {
        if (FrustrumX[i] < minX)
            minX = FrustrumX[i];
        if (FrustrumY[i] < minY)
            minY = FrustrumY[i];
        if (FrustrumX[i] > maxX)
            maxX = FrustrumX[i];
        if (FrustrumY[i] > maxY)
            maxY = FrustrumY[i];
    }
    int tileWidth     = 4;
    FrustrumBoundMinX = (int)(minX) / tileWidth * tileWidth - tileWidth;
    FrustrumBoundMinY = (int)(minY) / tileWidth * tileWidth - tileWidth;
    FrustrumBoundMaxX = (int)(maxX) / tileWidth * tileWidth + tileWidth;
    FrustrumBoundMaxY = (int)(maxY) / tileWidth * tileWidth + tileWidth;
    FrustrumBoundMinX = std::max(FrustrumBoundMinX, 0);
    FrustrumBoundMinY = std::max(FrustrumBoundMinY, 0);
    FrustrumBoundMaxX = std::min(FrustrumBoundMaxX, TERRAIN_SIZE_MASK - tileWidth);
    FrustrumBoundMaxY = std::min(FrustrumBoundMaxY, TERRAIN_SIZE_MASK - tileWidth);
}

void ClipTerrainHullOnGround(float terrainDist)
{
    // --- Clip hull against the far-clip plane at ground level (Z=0) ---
    // The GL modelview matrix maps world to view. For a point at ground (z=0):
    //   viewZ = Matrix[2][0]*x + Matrix[2][1]*y + Matrix[2][3]
    // The point is within the far clip if viewZ >= -terrainDist.
    // In tile coords (world = tile * 100):
    //   A*xt + B*yt + D >= 0  means "visible"
    float A = g_Camera.Matrix[2][0] * 100.0f;
    float B = g_Camera.Matrix[2][1] * 100.0f;
    float D = g_Camera.Matrix[2][3] + terrainDist;

    // Sutherland-Hodgman: clip polygon against half-plane A*x + B*y + D >= 0.
    // Single-plane clip can at most double the vertex count temporarily.
    float clipX[2 * MAX_HULL_VERTICES], clipY[2 * MAX_HULL_VERTICES];
    int   clipCount = 0;

    for (int i = 0; i < FrustrumCount; i++)
    {
        int   j  = (i + 1) % FrustrumCount;
        float di = A * FrustrumX[i] + B * FrustrumY[i] + D;
        float dj = A * FrustrumX[j] + B * FrustrumY[j] + D;

        if (di >= 0.f)
        {
            clipX[clipCount] = FrustrumX[i];
            clipY[clipCount] = FrustrumY[i];
            clipCount++;
        }

        // If edge crosses the line, add intersection
        if ((di >= 0.f) != (dj >= 0.f))
        {
            float t          = di / (di - dj);
            clipX[clipCount] = FrustrumX[i] + t * (FrustrumX[j] - FrustrumX[i]);
            clipY[clipCount] = FrustrumY[i] + t * (FrustrumY[j] - FrustrumY[i]);
            clipCount++;
        }
    }

    if (clipCount < 3 || clipCount > MAX_HULL_VERTICES)
        return; // Keep the unclipped hull when clipping would leave an invalid polygon.

    FrustrumCount = clipCount;
    for (int i = 0; i < clipCount; i++)
    {
        FrustrumX[i] = clipX[i];
        FrustrumY[i] = clipY[i];
    }

    ComputeClippedBounds();
}

void BuildNaturalTerrainHull(CameraMode currentMode, float aspect)
{
    // Use fog end distance as terrain cull extent (don't render fully-fogged terrain)
    const ICamera* cam         = CameraManager::Instance().GetActiveCamera();
    float          terrainDist = g_Camera.ViewFar * RENDER_DISTANCE_MULTIPLIER;  // fallback
    if (cam)
        terrainDist = cam->GetConfig().terrainCullRange;

    // Same vFov and viewport aspect that gluPerspective uses in BeginOpengl
    float vFovHalfRad = g_Camera.FOV * 0.5f * Q_PI / 180.0f;
    float tanHalf     = tanf(vFovHalfRad);
    float halfH = tanHalf * terrainDist;
    float halfW = halfH * aspect;

    // Natural Orbital hull: 8 view-space corners (near quad + far quad).
    // Near quad is centered on the camera (view-Z=0) with a non-zero half-width.
    // An apex pyramid (near half-width = 0) leaves a gap at the camera footprint
    // where tile-center-in-polygon tests miss the tiles directly under the camera,
    // making static 3D objects anchored to those tiles pop in/out of view.
    // 400 world units (= 800 total width) covers the footprint reliably.
    constexpr float NATURAL_NEAR_HALF_WIDTH = 400.0f;
    float           nearHalfW               = NATURAL_NEAR_HALF_WIDTH;

#ifdef _EDITOR
    // DevEditor's Default-camera trapezoid sliders multiply the near
    // and far widths. The legacy path applied them at the very end;
    // do the same here so the sliders still affect Default's hull
    // after the path migration.
    if (currentMode == CameraMode::Default)
    {
        float nearMul = 1.0f, farMul = 1.0f;
        DevEditor_GetDefaultTrapezoidMultipliers(&nearMul, &farMul);
        halfW *= farMul;
        nearHalfW *= nearMul;
    }
#endif

    const float nearHalfH = nearHalfW / aspect;

    vec3_t viewPts[8];
    Vector(-nearHalfW, nearHalfH, 0.0f, viewPts[0]);
    Vector(nearHalfW, nearHalfH, 0.0f, viewPts[1]);
    Vector(nearHalfW, -nearHalfH, 0.0f, viewPts[2]);
    Vector(-nearHalfW, -nearHalfH, 0.0f, viewPts[3]);
    Vector(-halfW, halfH, -terrainDist, viewPts[4]);
    Vector(halfW, halfH, -terrainDist, viewPts[5]);
    Vector(halfW, -halfH, -terrainDist, viewPts[6]);
    Vector(-halfW, -halfH, -terrainDist, viewPts[7]);

    // Transform to world space using the actual GL modelview matrix
    // (g_Camera.Matrix was set by CameraProjection::GetOpenGLMatrix in BeginOpengl)
    float px[8], py[8];
    for (int i = 0; i < 8; i++)
    {
        vec3_t world;
        VectorIRotate(viewPts[i], g_Camera.Matrix, world);
        VectorAdd(world, g_Camera.Position, world);
        px[i] = world[0] * 0.01f;
        py[i] = world[1] * 0.01f;
    }

    BuildHull2DAndBounds(px, py, 8);
    ClipTerrainHullOnGround(terrainDist);
    ExpandHullOutward(1.0f);
}
} // namespace

void CreateFrustrum2D(vec3_t Position)
{
    const CameraMode mode = CameraManager::Instance().GetCurrentMode();
#ifdef _EDITOR
    if (mode == CameraMode::FreeFly && TrySpectatorHull())
        return;
#endif
    const bool needsNaturalHull = mode == CameraMode::Default || mode == CameraMode::Orbital
#ifdef _EDITOR
        || mode == CameraMode::FreeFly
#endif
        ;
    if (!needsNaturalHull)
        return;

    // Match the actual view frustum rather than the old 4:3 trapezoid.
    const float aspect = TerrainViewportAspect();
#ifdef _EDITOR
    if (TryOrbitalOverride(mode, aspect))
        return;
#endif
    BuildNaturalTerrainHull(mode, aspect);
}

void CreateFrustrum(float /*xAspect*/, float /*yAspect*/, vec3_t position)
{
    Render::Terrain::VisibilityRuntime::UpdateRenderFrustum();

    // Non-terrain legacy look-ahead/fog/editor systems still use this 2D hull;
    // it is not a narrowing prefilter for real 3D geometry.
    CreateFrustrum2D(position);
}

void UpdateFrustrumBounds()
{
    // No-op: bounds are now computed by CreateFrustrum() each frame
}

void ResetFrustrumBoundsFullTerrain()
{
    Render::Terrain::VisibilityRuntime::UpdateRenderFrustum();
    FrustrumBoundMinX = 0;
    FrustrumBoundMinY = 0;
    FrustrumBoundMaxX = TERRAIN_SIZE_MASK - TERRAIN_ITERATION_TILE;
    FrustrumBoundMaxY = TERRAIN_SIZE_MASK - TERRAIN_ITERATION_TILE;
}

static bool InLegacyGroundHull(float x, float y, float Range)
{
    extern EGameScene SceneFlag;
    if (SceneFlag == SERVER_LIST_SCENE || SceneFlag == WEBZEN_SCENE || SceneFlag == LOADING_SCENE ||
        SceneFlag == LOG_IN_SCENE)
        return true;

    // Fast path: unrolled 4-edge test for Legacy/Default cameras
    if (FrustrumCount == 4)
    {
        float d;
        d = (FrustrumX[0] - x) * (FrustrumY[3] - y) - (FrustrumX[3] - x) * (FrustrumY[0] - y);
        if (d <= Range)
            return false;
        d = (FrustrumX[1] - x) * (FrustrumY[0] - y) - (FrustrumX[0] - x) * (FrustrumY[1] - y);
        if (d <= Range)
            return false;
        d = (FrustrumX[2] - x) * (FrustrumY[1] - y) - (FrustrumX[1] - x) * (FrustrumY[2] - y);
        if (d <= Range)
            return false;
        d = (FrustrumX[3] - x) * (FrustrumY[2] - y) - (FrustrumX[2] - x) * (FrustrumY[3] - y);
        if (d <= Range)
            return false;
        return true;
    }

    // General path for N-vertex hulls (Orbital camera)
    int j = FrustrumCount - 1;
    for (int i = 0; i < FrustrumCount; j = i, i++)
    {
        float d = (FrustrumX[i] - x) * (FrustrumY[j] - y) - (FrustrumX[j] - x) * (FrustrumY[i] - y);
        if (d <= Range)
        {
            return false;
        }
    }
    return true;
}

bool TestFrustrum2D(float x, float y, float range)
{
    if (InLegacyGroundHull(x, y, range)) return true;
    // This API is also used by object/boid/character callers outside the terrain
    // renderer. Do not discard their large/tall geometry just because an XY
    // ground-plane hull excludes its origin. Retain legacy look-ahead as a union.
    // -180 is the 16x16 object-block-centre call's legacy area margin; the square
    // root conservatively covers its 8-tile half-width as well as normal margins.
    const double half = std::max(0.5, std::sqrt(std::abs(static_cast<double>(range))));
    const double worldX = x * TERRAIN_SCALE;
    const double worldY = y * TERRAIN_SCALE;
    const double halfWorldWidth = half * TERRAIN_SCALE;
    return Render::Terrain::VisibilityRuntime::Frustum().MayIntersectColumn(worldX, worldY, halfWorldWidth);
}

bool TestFrustrum(vec3_t Position, float Range)
{
    return Render::Terrain::VisibilityRuntime::Frustum().TestSphere(Position, Range);
}

#ifdef DYNAMIC_FRUSTRUM

FrustrumMap_t g_FrustrumMap;

void CFrustrum::Make(vec3_t vEye, float fFov, float fAspect, float fDist)
{
    float  Width  = tanf(fFov * 0.5f * Q_PI / 180.f) * fDist * fAspect + 100.f;
    float  Height = Width * 3.f / 4.f;
    vec3_t Temp[5];
    vec3_t FrustrumVertex[5];
    Vector(0.f, 0.f, 0.f, Temp[0]);
    Vector(-Width, Height, -fDist, Temp[1]);
    Vector(Width, Height, -fDist, Temp[2]);
    Vector(Width, -Height, -fDist, Temp[3]);
    Vector(-Width, -Height, -fDist, Temp[4]);

    float Matrix[3][4];
    CameraProjection::GetOpenGLMatrix(Matrix);
    for (int i = 0; i < 5; i++)
    {
        vec3_t t;
        VectorIRotate(Temp[i], Matrix, t);
        VectorAdd(t, vEye, FrustrumVertex[i]);
    }

    FaceNormalize(FrustrumVertex[0], FrustrumVertex[1], FrustrumVertex[2], m_FrustrumNorm[0]);
    FaceNormalize(FrustrumVertex[0], FrustrumVertex[2], FrustrumVertex[3], m_FrustrumNorm[1]);
    FaceNormalize(FrustrumVertex[0], FrustrumVertex[3], FrustrumVertex[4], m_FrustrumNorm[2]);
    FaceNormalize(FrustrumVertex[0], FrustrumVertex[4], FrustrumVertex[1], m_FrustrumNorm[3]);
    FaceNormalize(FrustrumVertex[3], FrustrumVertex[2], FrustrumVertex[1], m_FrustrumNorm[4]);
    m_FrustrumD[0] = -DotProduct(FrustrumVertex[0], m_FrustrumNorm[0]);
    m_FrustrumD[1] = -DotProduct(FrustrumVertex[0], m_FrustrumNorm[1]);
    m_FrustrumD[2] = -DotProduct(FrustrumVertex[0], m_FrustrumNorm[2]);
    m_FrustrumD[3] = -DotProduct(FrustrumVertex[0], m_FrustrumNorm[3]);
    m_FrustrumD[4] = -DotProduct(FrustrumVertex[1], m_FrustrumNorm[4]);
}

void CFrustrum::Create(vec3_t vEye, float fFov, float fAspect, float fDist)
{
    Make(vEye, fFov, fAspect, fDist);

    SetEye(vEye);
    SetFOV(fFov);
    SetAspect(fAspect);
    SetDist(fDist);
}

bool CFrustrum::Test(vec3_t vPos, float fRange)
{
    for (int i = 0; i < 5; ++i)
    {
        float fValue;
        fValue = m_FrustrumD[i] + DotProduct(vPos, m_FrustrumNorm[i]);
        if (fValue < -fRange)
            return false;
    }
    return true;
}

void CFrustrum::Reset()
{
    Make(m_vEye, m_fFov, m_fAspect, m_fDist);
}

void ResetAllFrustrum()
{
    FrustrumMap_t::iterator iter = g_FrustrumMap.begin();
    for (; iter != g_FrustrumMap.end(); ++iter)
    {
        CFrustrum* pData = iter->second;
        if (!pData)
            continue;
        pData->SetEye(g_Camera.Position);
        pData->Reset();
    }
}

CFrustrum* FindFrustrum(unsigned int iID)
{
    FrustrumMap_t::iterator iter = g_FrustrumMap.find(iID);
    if (iter != g_FrustrumMap.end())
        return (CFrustrum*)iter->second;
    return NULL;
}

void DeleteAllFrustrum()
{
    FrustrumMap_t::iterator iter = g_FrustrumMap.begin();
    for (; iter != g_FrustrumMap.end(); ++iter)
    {
        CFrustrum* pData = iter->second;
        SafeDelete(pData);
    }
    g_FrustrumMap.clear();
}

#endif  // DYNAMIC_FRUSTRUM

/*bool TestFrustrum(vec3_t Position,float Range)
{
    int j = 3;
    for(int i=0;i<4;j=i,i++)
    {
        float d = (Frustrum[i][0]-Position[0]) * (Frustrum[j][1]-Position[1]) -
                  (Frustrum[j][0]-Position[0]) * (Frustrum[i][1]-Position[1]);
        if(d < 0.f) return false;
    }
    return true;
}*/
