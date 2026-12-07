// Purpose: draw terrain culling aids and the optional editor grid.
// Entry points: RenderDebugSphere, RenderDebugBox, CacheActiveFrustum and the debug grid.
// Collaborators: terrain visibility and editor flags.
// Invariant: diagnostics do not change the production scene.
#include "stdafx.h"
#include "ZzzLodTerrain.h"
#include "TerrainPipelineParts.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Shaders/PassthroughShader.h"
#include <GL/gl.h>
#include "Camera/CameraProjection.h"
#include <cmath>

#ifdef _EDITOR
extern "C" bool DevEditor_ShouldShowTileGrid();
namespace
{
bool s_bShowTileGrid = false;
constexpr float debugGridMargin = -40.0f;
}
#endif

/**
 * @brief Renders a wireframe sphere for debugging culling volumes
 * @param center Center position of the sphere in world space
 * @param radius Radius of the sphere
 * @param r Red color component (0-1)
 * @param g Green color component (0-1)
 * @param b Blue color component (0-1)
 */
void RenderDebugSphere(const vec3_t center, float radius, float r, float g, float b)
{
    // Save OpenGL state
    GLboolean depthTest = glIsEnabled(GL_DEPTH_TEST);
    GLboolean texture2D = GL_FALSE;
    GLboolean lighting  = GL_FALSE;
    if (!g_CoreProfile)
    {
        texture2D = glIsEnabled(GL_TEXTURE_2D);
        lighting  = glIsEnabled(GL_LIGHTING);

        // Disable unnecessary features
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_LIGHTING);
    }
    glEnable(GL_DEPTH_TEST);  // Keep depth test for proper 3D rendering

    glColor3f(r, g, b);
    glLineWidth(1.0f);

    // Draw three circle rings (XY, XZ, YZ planes) to represent the sphere
    const int   segments  = 16;  // Number of line segments per circle
    const float angleStep = (2.0f * Q_PI) / segments;

    // XY plane circle (around Z axis)
    glBegin(GL_LINE_LOOP);
    for (int i = 0; i < segments; i++)
    {
        float angle = i * angleStep;
        float x     = center[0] + radius * cosf(angle);
        float y     = center[1] + radius * sinf(angle);
        glVertex3f(x, y, center[2]);
    }
    glEnd();

    // XZ plane circle (around Y axis)
    glBegin(GL_LINE_LOOP);
    for (int i = 0; i < segments; i++)
    {
        float angle = i * angleStep;
        float x     = center[0] + radius * cosf(angle);
        float z     = center[2] + radius * sinf(angle);
        glVertex3f(x, center[1], z);
    }
    glEnd();

    // YZ plane circle (around X axis)
    glBegin(GL_LINE_LOOP);
    for (int i = 0; i < segments; i++)
    {
        float angle = i * angleStep;
        float y     = center[1] + radius * cosf(angle);
        float z     = center[2] + radius * sinf(angle);
        glVertex3f(center[0], y, z);
    }
    glEnd();

    // Restore OpenGL state
    if (!depthTest)
        glDisable(GL_DEPTH_TEST);
    if (!g_CoreProfile)
    {
        if (texture2D)
            glEnable(GL_TEXTURE_2D);
        if (lighting)
            glEnable(GL_LIGHTING);
    }
}

void RenderDebugBox(const vec3_t origin, float sizeX, float sizeY, float sizeZ, float r, float g, float b)
{
    GLboolean depthTest = glIsEnabled(GL_DEPTH_TEST);
    GLboolean texture2D = GL_FALSE;
    GLboolean lighting  = GL_FALSE;
    if (!g_CoreProfile)
    {
        texture2D = glIsEnabled(GL_TEXTURE_2D);
        lighting  = glIsEnabled(GL_LIGHTING);

        glDisable(GL_TEXTURE_2D);
        glDisable(GL_LIGHTING);
    }
    glEnable(GL_DEPTH_TEST);

    glColor3f(r, g, b);
    glLineWidth(1.0f);

    float x0 = origin[0], y0 = origin[1], z0 = origin[2];
    float x1 = x0 + sizeX, y1 = y0 + sizeY, z1 = z0 + sizeZ;

    // Bottom face
    glBegin(GL_LINE_LOOP);
    glVertex3f(x0, y0, z0);
    glVertex3f(x1, y0, z0);
    glVertex3f(x1, y1, z0);
    glVertex3f(x0, y1, z0);
    glEnd();

    // Top face
    glBegin(GL_LINE_LOOP);
    glVertex3f(x0, y0, z1);
    glVertex3f(x1, y0, z1);
    glVertex3f(x1, y1, z1);
    glVertex3f(x0, y1, z1);
    glEnd();

    // Vertical edges
    glBegin(GL_LINES);
    glVertex3f(x0, y0, z0);
    glVertex3f(x0, y0, z1);
    glVertex3f(x1, y0, z0);
    glVertex3f(x1, y0, z1);
    glVertex3f(x1, y1, z0);
    glVertex3f(x1, y1, z1);
    glVertex3f(x0, y1, z0);
    glVertex3f(x0, y1, z1);
    glEnd();

    if (!depthTest)
        glDisable(GL_DEPTH_TEST);
    if (!g_CoreProfile)
    {
        if (texture2D)
            glEnable(GL_TEXTURE_2D);
        if (lighting)
            glEnable(GL_LIGHTING);
    }
}

void CacheActiveFrustum()
{
#ifdef _EDITOR
    s_bShowTileGrid = DevEditor_ShouldShowTileGrid();
#endif
}

#ifdef _EDITOR
// Batched tile-grid debug pass. Mirrors the same visible-tile iteration as
// RenderTerrainFrustrum -> RenderTerrainBlock, but emits ALL line segments inside
// a single glBegin(GL_LINES) with GL state toggled once. The previous per-tile
// glDisable(GL_TEXTURE_2D)/glBegin/glEnd/glEnable cost ~9 GL calls + state
// changes per visible tile and tanked FPS when the toggle was on.
static void RenderDebugGridTile(float xf, float yf)
{
    if (!TestFrustrum2D(xf + 0.5f, yf + 0.5f, 0.f) && !g_Camera.TopViewEnable)
        return;

    float sx  = xf * TERRAIN_SCALE;
    float sy  = yf * TERRAIN_SCALE;
    float z00 = RequestTerrainHeight(sx, sy) + 2.0f;
    float z10 = RequestTerrainHeight(sx + TERRAIN_SCALE, sy) + 2.0f;
    float z11 = RequestTerrainHeight(sx + TERRAIN_SCALE, sy + TERRAIN_SCALE) + 2.0f;
    float z01 = RequestTerrainHeight(sx, sy + TERRAIN_SCALE) + 2.0f;

    // GL_LINE_LOOP expanded to GL_LINES (4 segments x 2 verts = 8 verts/tile)
    glVertex3f(sx, sy, z00);
    glVertex3f(sx + TERRAIN_SCALE, sy, z10);
    glVertex3f(sx + TERRAIN_SCALE, sy, z10);
    glVertex3f(sx + TERRAIN_SCALE, sy + TERRAIN_SCALE, z11);
    glVertex3f(sx + TERRAIN_SCALE, sy + TERRAIN_SCALE, z11);
    glVertex3f(sx, sy + TERRAIN_SCALE, z01);
    glVertex3f(sx, sy + TERRAIN_SCALE, z01);
    glVertex3f(sx, sy, z00);
}

static void RenderDebugGridBlock(float startX, float startY)
{
    constexpr int blockSideTiles = 4;
    for (int row = 0; row < blockSideTiles; ++row)
    {
        for (int column = 0; column < blockSideTiles; ++column)
            RenderDebugGridTile(startX + static_cast<float>(column), startY + static_cast<float>(row));
    }
}

static void RenderTileGridDebug()
{
    // Snapshot/restore GL_TEXTURE_2D + GL_LIGHTING enable state around the pass.
    // Terrain wants texture on / lighting off; characters, objects, and effects
    // rendered AFTER us inherit whatever we leave behind, so guessing the right
    // post-pass state breaks somebody. Push/pop is the only safe option.
    glPushAttrib(GL_ENABLE_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glColor4f(0.0f, 1.0f, 1.0f, 0.4f);
    glBegin(GL_LINES);

    int  byi = FrustrumBoundMinY;
    auto byf = (float)byi;
    for (; byi <= FrustrumBoundMaxY; byi += 4, byf += 4.f)
    {
        int  bxi = FrustrumBoundMinX;
        auto bxf = (float)bxi;
        for (; bxi <= FrustrumBoundMaxX; bxi += 4, bxf += 4.f)
        {
            if (!TestFrustrum2D(bxf + 2.f, byf + 2.f, debugGridMargin) && !g_Camera.TopViewEnable)
                continue;

            RenderDebugGridBlock(bxf, byf);
        }
    }

    glEnd();
    glPopAttrib();
}
#endif

#ifdef _EDITOR
void Render::Terrain::RenderTileGridDebugIfEnabled()
{
    if (s_bShowTileGrid)
        RenderTileGridDebug();
}
#endif
