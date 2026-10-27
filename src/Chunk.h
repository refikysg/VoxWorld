#pragma once

#include "Renderer.h"
#include "WorldNoise.h"
#include "Foliage.h"
#include <cstdint>
#include <array>
#include <vector>

constexpr int CHUNK_SIZE_X = 16;
constexpr int CHUNK_SIZE_Y = 256;
constexpr int CHUNK_SIZE_Z = 16;
constexpr int CHUNK_VOLUME = CHUNK_SIZE_X * CHUNK_SIZE_Y * CHUNK_SIZE_Z;

struct ChunkMeshData {
    int chunkX = 0;
    int chunkZ = 0;
    std::vector<Vertex>   vertices;
    std::vector<uint32_t> indices;
};

class Chunk {
public:
    Chunk(int cx, int cz);

    void GenerateTerrain(const WorldNoise& worldNoise);
    ChunkMeshData BuildMesh(const WorldNoise& worldNoise) const;

    // Voxel foliage (MagicaVoxel assets): the per-column decorations this
    // chunk owns, plus the mesh built from them.  Kept separate from the
    // terrain mesh so foliage can be culled/rebuilt independently.
    const std::vector<Foliage::Placement>& GetFoliage() const { return m_foliage; }
    ChunkMeshData BuildFoliageMesh(Foliage::Detail detail = Foliage::Detail::Near) const;
    int GetFoliageCellX() const { return m_foliageCellX; }
    int GetFoliageCellZ() const { return m_foliageCellZ; }

    int GetChunkX() const { return m_chunkX; }
    int GetChunkZ() const { return m_chunkZ; }

    BlockType GetBlock(int x, int y, int z) const;
    void      SetBlock(int x, int y, int z, BlockType type);

    int GetMaxHeight() const { return m_maxHeight; }

    int GetHighestSolidY(int x, int z) const {
        if (x < 0 || x >= CHUNK_SIZE_X || z < 0 || z >= CHUNK_SIZE_Z) return 0;
        return m_heightMap[z * CHUNK_SIZE_X + x];
    }

    const std::vector<VoxelLight>& GetLights() const { return m_lights; }

private:
    int m_chunkX;
    int m_chunkZ;
    std::array<BlockType, CHUNK_VOLUME> m_blocks;
    std::array<int16_t, CHUNK_SIZE_X * CHUNK_SIZE_Z> m_heightMap;
    // Per-column water surface (TerrainSample::waterHeight) captured during
    // generation so meshing does not re-sample the terrain profile.
    std::array<float, CHUNK_SIZE_X * CHUNK_SIZE_Z> m_waterHeight{};

    // Blended colour of the top block of each column.  Cube World blends one
    // biome palette into the next instead of switching texture at a hard line,
    // so the surface colour is computed continuously from height, slope and
    // wetness rather than from the discrete block type.
    std::array<DirectX::XMFLOAT3, CHUNK_SIZE_X * CHUNK_SIZE_Z> m_surfaceColor{};

    // Foliage decorations owned by this chunk.  A model is bigger than one
    // voxel, so ownership is decided by a coarse cell: the cell that contains
    // the model's minimum corner owns it, which stops models being emitted
    // twice across chunk seams.
public:
    static constexpr int FOLIAGE_CELL = 16;      // one chunk wide
    static constexpr uint32_t FOLIAGE_DENSITY = 55;  // % of eligible columns
private:
    std::vector<Foliage::Placement> m_foliage;
    int m_foliageCellX = 0x7FFFFFFF;
    int m_foliageCellZ = 0x7FFFFFFF;

    std::vector<VoxelLight> m_lights;
    int m_maxHeight = 0;

    static int BlockIndex(int x, int y, int z) {
        return y * (CHUNK_SIZE_X * CHUNK_SIZE_Z) + z * CHUNK_SIZE_X + x;
    }

    static DirectX::XMFLOAT3 GetBlockColor(BlockType type, int wx, int wy, int wz);
    // Continuous biome surface colour: mixes grass / sand / stone / snow by
    // weight instead of switching at a threshold, giving the soft transitions
    // Cube World has.
    static DirectX::XMFLOAT3 BlendedSurfaceColor(int wx, int wz,
                                                 const WorldNoise::TerrainSample& ts);
    static float GetBlockMaterial(BlockType type);
    BlockType GetNeighborBlock(int x, int y, int z, const WorldNoise& worldNoise) const;
    static bool ShouldEmitFace(BlockType current, BlockType neighbor);
    bool IsOccluding(int x, int y, int z, const WorldNoise& worldNoise) const;
    void AddBlockLight(int wx, int wy, int wz, BlockType type);
    void SampleFoliage(const WorldNoise& worldNoise, int wx, int wz,
                       int maxY, int maxWaterY,
                       const WorldNoise::ColumnContext& ctx);
    void PlaceModel(const WorldNoise& worldNoise, Foliage::Model model,
                    uint8_t yaw, float tint, int wx, int wz, int maxY,
                    const WorldNoise::ColumnContext& ctx);
};
