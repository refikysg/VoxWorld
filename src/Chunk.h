#pragma once

#include "Renderer.h"
#include "WorldNoise.h"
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
    std::vector<VoxelLight> m_lights;
    int m_maxHeight = 0;

    static int BlockIndex(int x, int y, int z) {
        return y * (CHUNK_SIZE_X * CHUNK_SIZE_Z) + z * CHUNK_SIZE_X + x;
    }

    static DirectX::XMFLOAT3 GetBlockColor(BlockType type, int wx, int wy, int wz);
    static float GetBlockMaterial(BlockType type);
    BlockType GetNeighborBlock(int x, int y, int z, const WorldNoise& worldNoise) const;
    static bool ShouldEmitFace(BlockType current, BlockType neighbor);
    bool IsOccluding(int x, int y, int z, const WorldNoise& worldNoise) const;
    void AddBlockLight(int wx, int wy, int wz, BlockType type);
};
