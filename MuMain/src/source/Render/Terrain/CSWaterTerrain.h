//////////////////////////////////////////////////////////////////////////
//  CSWaterTerrain.h
//////////////////////////////////////////////////////////////////////////
#ifndef __CSWATER_TERRAIN_H__
#define __CSWATER_TERRAIN_H__

#include <array>
#include <cstdint>

#include "TerrainAnimation.h"
#include "WaterSurfaceMesh.h"

class CSWaterTerrain
{
private:
    using WaveHeightGrid = std::array<int, WATER_TERRAIN_SIZE * WATER_TERRAIN_SIZE>;

    int                           m_iMapIndex;
    std::array<WaveHeightGrid, 4> m_iWaveHeight{};
    int                           m_iWaterPage;

    using WaterMesh = Render::Terrain::WaterSurfaceMesh;
    WaterMesh m_mesh;
    std::optional<WaterMesh::Origin> m_baseWaveOrigin;
    std::optional<double> m_baseWaveTime;
    std::uint64_t m_heightGeneration = 0;
    double m_lastAutoWaveTime = 0.0;
    Render::Terrain::RippleClock m_rippleClock;

    void CalcBaseWave(WaterMesh::Origin origin, double tickMs);
    void DrawSurface(bool lit) const;
    void RenderWaterBitmapTile(float xf, float yf, float lodf, int lodi, vec3_t c[4], bool LightEnable, float Alpha,
                               float Height = 0.f);

    void SpawnAmbientWave(double currentTimeMs);

public:
    explicit CSWaterTerrain(int map) : m_iMapIndex(map), m_iWaterPage(0) {}

    void Update();
    void Render() const;

    void  addSineWave(int x, int y, int radiusX, int radiusY, int height);
    float GetWaterTerrain(float xf, float yf);
    void RenderWaterAlphaBitmap(int Texture, float xf, float yf, float SizeX, float SizeY, vec3_t Light, float Rotation,
                                float Alpha, float Height);
};

#endif  // __CSWATER_TERRAIN_H__
