#pragma once

#include "FastNoiseLite.h"
#include "BlockType.h"

#include <cstdint>

// ---------------------------------------------------------------------------
// TerrainGenerator
//
// A deterministic terrain sampler: every value is a pure function of world
// position, so chunks can be generated independently on worker threads.
//
// The landscape is a gently terraced Cube World surface with rolling plains
// and rounded mountains.  Trees and ground cover are not voxel blocks; they
// are MagicaVoxel models placed by the chunk generator (see Foliage).
// ---------------------------------------------------------------------------
class TerrainGenerator {
public:
    void Initialize(int seed = 1337);

    // A terrain column.  Cheap to copy, and memoised by the column cache, so
    // callers pass it around by value instead of re-sampling the noise.
    struct TerrainSample {
        float height;    // Terraced solid ground height, in blocks
        float slope;     // Approximate local slope, blocks per block
        float mountain;  // 0..1 highland factor
    };

    // Floor division that rounds toward negative infinity (world coordinates
    // go negative, and plain integer division does not).
    static int FloorDiv(int a, int b) {
        int q = a / b;
        int r = a % b;
        if (r != 0 && ((r < 0) != (b < 0))) --q;
        return q;
    }

    // Untouched landscape height, before terracing.
    float RawHeight(float wx, float wz) const;

    TerrainSample GetTerrainSample(float wx, float wz) const;

    // Core terrain shaping, split out so callers that already computed the
    // raw landscape height and slope skip repeating the noise queries.
    TerrainSample GetTerrainSampleRaw(float raw, float slope) const;

    struct ColumnContext {
        TerrainSample terrain;
    };

    ColumnContext GetColumnContext(float wx, float wz) const;

    // Integer overload.  Voxel lookups (neighbour sampling, AO, lighting)
    // always query block columns, so avoiding the float round-trip keeps
    // meshing off the slow std::floor / float conversion path entirely.
    ColumnContext GetColumnContextAt(int ix, int iz) const;

    TerrainSample GetTerrainSampleCached(int ix, int iz) const;

    BlockType GetBlockType(int wx, int wy, int wz, const ColumnContext& ctx) const;
    BlockType GetVoxelAt(int wx, int wy, int wz) const;

    // Terrain height at a world column, used by the renderer to decide whether
    // the player is underground.
    float GetSurfaceHeight(float wx, float wz) const;

private:
    BlockType SurfaceBlock(int wy, const TerrainSample& ts) const;

    static float Saturate(float v);

    static constexpr float BASE_HEIGHT  = 54.0f;
    static constexpr float TERRACE_STEP = 1.0f;

    // Exact memo of the last K complete terrain samples.  Chunk meshing keeps
    // asking for the same columns (neighbour ring and AO corners), so
    // repeating the noise evaluation is a large part of building a mesh.
    static constexpr int TERRAIN_CACHE = 32;
    struct TerrainCacheEntry {
        int   x = 0x7FFFFFFF;
        int   z = 0x7FFFFFFF;
        TerrainSample sample{};
    };
    mutable TerrainCacheEntry m_terrainCache[TERRAIN_CACHE]{};
    mutable int m_terrainCacheSlot = 0;

    FastNoiseLite m_baseHeightNoise;
    FastNoiseLite m_mountainNoise;
};
