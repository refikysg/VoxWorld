#pragma once

#include "Renderer.h"
#include "TerrainGenerator.h"
#include "Foliage.h"
#include "WorldBlocks.h"
#include "VoxelLight.h"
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

    void GenerateTerrain(const TerrainGenerator& terrain);
    ChunkMeshData BuildMesh(const TerrainGenerator& terrain,
                            const EditMap* edits = nullptr) const;

    // Voxel foliage (MagicaVoxel assets): the per-column decorations this
    // chunk owns, plus the mesh built from them.  Kept separate from the
    // terrain mesh so foliage can be culled/rebuilt independently.
    ChunkMeshData BuildFoliageMesh(Foliage::Detail detail = Foliage::Detail::Near) const;

    int GetChunkX() const { return m_chunkX; }
    int GetChunkZ() const { return m_chunkZ; }

    BlockType GetBlock(int x, int y, int z) const;
    void      SetBlock(int x, int y, int z, BlockType type);

    // ---- Voxel light -----------------------------------------------------
    // One byte per padded cell: high nibble = skylight, low nibble = block
    // light.  The one-block border is part of the chunk so the mesher can
    // smooth-shade faces on the chunk edge without touching a neighbour.
    static constexpr int LIGHT_PAD    = 1;
    static constexpr int LIGHT_SIZE_X = CHUNK_SIZE_X + 2 * LIGHT_PAD;
    static constexpr int LIGHT_SIZE_Y = CHUNK_SIZE_Y + 2 * LIGHT_PAD;
    static constexpr int LIGHT_SIZE_Z = CHUNK_SIZE_Z + 2 * LIGHT_PAD;
    static constexpr int LIGHT_VOLUME = LIGHT_SIZE_X * LIGHT_SIZE_Y * LIGHT_SIZE_Z;

    // Rebuilds both channels for this chunk and its halo.  `edits` supplies
    // blocks outside the chunk that the terrain generator cannot know about.
    // Returns true when any stored cell changed, so the caller can skip a
    // remesh when an edit did not affect light.
    bool ComputeLight(const TerrainGenerator& terrain, const EditMap* edits);

    // Applies the world edit overlay to this chunk (used on load).  Updates
    // the column height map for edited columns.
    void ApplyEdits(const EditMap& edits);

    // Recomputes the cached "highest non-air block" for one column after an
    // edit changed it.
    void RecomputeColumnHeight(int x, int z);
    void BuildCanopyShade();

    // Padded light access; x/z may be -1..16 and y -1..256.
    uint8_t GetPackedLight(int x, int y, int z) const;
    int     GetSkyLight(int x, int y, int z) const {
        return VoxelLight::SkyLevel(GetPackedLight(x, y, z));
    }
    int     GetBlockLight(int x, int y, int z) const {
        return VoxelLight::BlockLevel(GetPackedLight(x, y, z));
    }

    // Foliage is not part of the light grid, so tree canopies get a baked
    // ground shade: a soft footprint shadow that multiplies skylight only.
    // 255 = open, lower = darker.  It is built from this chunk's own trees.
    uint8_t GetCanopyShade(int x, int z) const;

private:
    int m_chunkX;
    int m_chunkZ;
    std::array<BlockType, CHUNK_VOLUME> m_blocks;
    std::array<int16_t, CHUNK_SIZE_X * CHUNK_SIZE_Z> m_heightMap;
    std::array<uint8_t, LIGHT_VOLUME> m_light{};
    std::array<uint8_t, CHUNK_SIZE_X * CHUNK_SIZE_Z> m_canopyShade{};

    // Blended colour of the top block of each column.  One biome palette is
    // blended into the next instead of switching texture at a hard line,
    // so the surface colour is computed continuously from height and slope
    // rather than from the discrete block type.
    std::array<DirectX::XMFLOAT3, CHUNK_SIZE_X * CHUNK_SIZE_Z> m_surfaceColor{};

    // Foliage decorations owned by this chunk.  A model is bigger than one
    // voxel, so ownership is decided by a coarse cell: the cell that contains
    // the model's minimum corner owns it, which stops models being emitted
    // twice across chunk seams.
public:
    static constexpr int FOLIAGE_CELL = 16;          // one chunk wide
    static constexpr uint32_t FOLIAGE_DENSITY = 100; // patch mask owns density
private:
    std::vector<Foliage::Placement> m_foliage;
    int m_foliageCellX = 0x7FFFFFFF;
    int m_foliageCellZ = 0x7FFFFFFF;

public:
    // Decorative props owned by this chunk (already in world space).  Trees,
    // bushes and rocks are sold for placement ray-casts in WorldManager.
    const std::vector<Foliage::Placement>& GetFoliage() const { return m_foliage; }
private:

    static int BlockIndex(int x, int y, int z) {
        return y * (CHUNK_SIZE_X * CHUNK_SIZE_Z) + z * CHUNK_SIZE_X + x;
    }

    static int LightIndex(int x, int y, int z) {
        return ((y + LIGHT_PAD) * LIGHT_SIZE_Z + (z + LIGHT_PAD)) * LIGHT_SIZE_X +
               (x + LIGHT_PAD);
    }

    BlockType GetNeighborBlock(int x, int y, int z, const TerrainGenerator& terrain,
                               const EditMap* edits = nullptr) const;
    static bool ShouldEmitFace(BlockType current, BlockType neighbor);
    bool IsOccluding(int x, int y, int z, const TerrainGenerator& terrain) const;
    void SampleFoliage(const TerrainGenerator& terrain, int wx, int wz, int maxY,
                       const TerrainGenerator::ColumnContext& ctx);
    void PlaceModel(const TerrainGenerator& terrain, Foliage::Model model,
                    uint8_t yaw, float tint, int wx, int wz, int maxY,
                    const TerrainGenerator::ColumnContext& ctx);
};
