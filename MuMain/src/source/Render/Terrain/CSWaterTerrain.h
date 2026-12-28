//////////////////////////////////////////////////////////////////////////
//  CSWaterTerrain.h
//////////////////////////////////////////////////////////////////////////
#ifndef __CSWATER_TERRAIN_H__
#define __CSWATER_TERRAIN_H__

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "TerrainAnimation.h"
#include "WaterSurfaceMesh.h"

class CSWaterTerrain
{
public:
    using WaterMesh = Render::Terrain::WaterSurfaceMesh;

    struct GpuVertex
    {
        float x;
        float y;
        float z;
        float u;
        float v;
        float r;
        float g;
        float b;
        float a;
    };
    static_assert(sizeof(GpuVertex) == 36);

    struct GpuSyncKey
    {
        WaterMesh::Origin origin{0, 0};
        std::uint64_t     heightGeneration = 0;

        bool operator==(const GpuSyncKey&) const = default;
    };

    static constexpr std::array<float, 4> kBaseWaterTint{0.2f, 0.5f, 0.65f, 1.0f};

    static bool NeedsGpuUpload(const std::optional<GpuSyncKey>& uploadedKey,
                               const std::optional<GpuSyncKey>& meshKey) noexcept
    {
        return meshKey.has_value() && uploadedKey != meshKey;
    }

    static void PackGpuVertices(const std::array<WaterMesh::Vertex, WaterMesh::VertexCount>& source,
                                std::array<GpuVertex, WaterMesh::VertexCount>& destination) noexcept
    {
        for (std::size_t i = 0; i < WaterMesh::VertexCount; ++i)
        {
            const auto& vertex = source[i];
            destination[i] = GpuVertex{
                vertex.position[0],
                vertex.position[1],
                vertex.position[2],
                vertex.u,
                vertex.v,
                vertex.light,
                vertex.light * 2.5f,
                vertex.light * 3.0f,
                1.0f,
            };
        }
    }

private:
    using WaveHeightGrid = std::array<int, WATER_TERRAIN_SIZE * WATER_TERRAIN_SIZE>;

    struct GpuResources
    {
        unsigned int                                  vao           = 0;
        unsigned int                                  vbo           = 0;
        unsigned int                                  ebo           = 0;
        unsigned int                                  shaderProgram = 0;
        void*                                         glContext     = nullptr;
        std::optional<GpuSyncKey>                     uploadedKey;
        std::array<GpuVertex, WaterMesh::VertexCount> stagingVertices{};
    };

    int                           m_iMapIndex;
    std::array<WaveHeightGrid, 4> m_iWaveHeight{};
    int                           m_iWaterPage;

    WaterMesh                         m_mesh;
    std::optional<WaterMesh::Origin>  m_baseWaveOrigin;
    std::optional<double>             m_baseWaveTime;
    std::optional<GpuSyncKey>         m_meshKey;
    std::uint64_t                     m_heightGeneration = 0;
    double                            m_lastAutoWaveTime = 0.0;
    Render::Terrain::RippleClock      m_rippleClock;
    mutable GpuResources              m_gpu;

    void CalcBaseWave(WaterMesh::Origin origin, double tickMs);
    bool CreateGpuBuffers(void* currentContext, unsigned int currentProgram) const;
    bool EnsureGpuBuffers() const;
    bool RenderIndexed() const;
    void RenderFallback() const;
    void DrawSurface(bool lit) const;
    void RenderWaterBitmapTile(float xf, float yf, float lodf, int lodi, vec3_t c[4], bool LightEnable, float Alpha,
                               float Height = 0.f);

    void SpawnAmbientWave(double currentTimeMs);

public:
    explicit CSWaterTerrain(int map) : m_iMapIndex(map), m_iWaterPage(0) {}
    ~CSWaterTerrain();

    CSWaterTerrain(const CSWaterTerrain&)            = delete;
    CSWaterTerrain& operator=(const CSWaterTerrain&) = delete;
    CSWaterTerrain(CSWaterTerrain&&)                 = delete;
    CSWaterTerrain& operator=(CSWaterTerrain&&)      = delete;

    void Update();
    void Render() const;
    void ReleaseGpuResources() const;

    void  addSineWave(int x, int y, int radiusX, int radiusY, int height);
    float GetWaterTerrain(float xf, float yf);
    void RenderWaterAlphaBitmap(int Texture, float xf, float yf, float SizeX, float SizeY, vec3_t Light, float Rotation,
                                float Alpha, float Height);
};

#endif  // __CSWATER_TERRAIN_H__
