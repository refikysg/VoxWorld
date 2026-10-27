#pragma once

#include "FastNoiseLite.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

enum class BlockType : uint8_t {
    Air = 0,
    Grass,
    Dirt,
    Stone,
    DeepStone,
    Gravel,
    Snow,
};

// ---------------------------------------------------------------------------
// WorldNoise
//
// A deterministic terrain sampler: every value is a pure function of world
// position, so chunks can be generated independently on worker threads.
//
// The landscape is a gently terraced Cube World surface with rolling plains
// and rounded mountains.  Trees and ground cover are not voxel blocks; they
// are MagicaVoxel models placed by the chunk generator (see Foliage).
// ---------------------------------------------------------------------------
struct WorldNoise {
    FastNoiseLite baseHeightNoise;
    FastNoiseLite mountainNoise;

    static constexpr float BASE_HEIGHT  = 54.0f;
    static constexpr float TERRACE_STEP = 1.0f;

    void Initialize(int seed = 1337) {
        // 1. Plains / rolling hills, broad and calm for the Cube World feel.
        baseHeightNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        baseHeightNoise.SetFrequency(0.0030f);
        baseHeightNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
        baseHeightNoise.SetFractalOctaves(4);
        baseHeightNoise.SetFractalLacunarity(2.0f);
        baseHeightNoise.SetFractalGain(0.40f);
        baseHeightNoise.SetSeed(seed);

        // 2. Mountain mask: smooth plateaus and rounded ridges.
        mountainNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        mountainNoise.SetFrequency(0.0016f);
        mountainNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
        mountainNoise.SetFractalOctaves(3);
        mountainNoise.SetFractalGain(0.40f);
        mountainNoise.SetSeed(seed + 101);
    }

    // -----------------------------------------------------------------------
    // Small math helpers (kept on the type so callers can reuse them).
    // -----------------------------------------------------------------------
    static float Saturate(float v) { return std::clamp(v, 0.0f, 1.0f); }
    static int FloorDiv(int a, int b) {
        int q = a / b;
        int r = a % b;
        if (r != 0 && ((r < 0) != (b < 0))) --q;
        return q;
    }

    // -----------------------------------------------------------------------
    // Terrain sampling
    // -----------------------------------------------------------------------
    struct TerrainSample {
        float height;    // Terraced solid ground height, in blocks
        float slope;     // Approximate local slope, blocks per block
        float mountain;  // 0..1 highland factor
    };

    // Untouched landscape height, before terracing.
    float RawHeight(float wx, float wz) const {
        float base = baseHeightNoise.GetNoise(wx, wz);
        float plains = base * 14.0f;

        float mtn = mountainNoise.GetNoise(wx, wz);
        float mountain = 0.0f;
        if (mtn > 0.05f) {
            float t = Saturate((mtn - 0.05f) / 0.95f);
            float smoothMtn = t * t * (3.0f - 2.0f * t);
            mountain = smoothMtn * 38.0f;
        }
        return BASE_HEIGHT + plains + mountain;
    }

    TerrainSample GetTerrainSample(float wx, float wz) const {
        // Local relief, computed from the smooth (un-terraced) landscape so a
        // terrace step never reads as a slope.
        constexpr float EPS = 3.0f;
        float dhx = RawHeight(wx + EPS, wz) - RawHeight(wx - EPS, wz);
        float dhz = RawHeight(wx, wz + EPS) - RawHeight(wx, wz - EPS);
        float slope = std::sqrt(dhx * dhx + dhz * dhz) / (2.0f * EPS);
        return GetTerrainSampleRaw(RawHeight(wx, wz), slope);
    }

    // Core terrain shaping, split out so callers that already computed the
    // raw landscape height and slope skip repeating the noise queries.
    TerrainSample GetTerrainSampleRaw(float raw, float slope) const {
        float mountain = Saturate((raw - (BASE_HEIGHT + 12.0f)) / 38.0f);

        // Terraced Cube World landscape: flat one-block plateaus separated by
        // crisp risers.  The plateaus are both more readable than a continuous
        // surface and much closer to the reference.
        float stepBase = std::floor(raw / TERRACE_STEP);
        float height = (stepBase + 0.5f) * TERRACE_STEP;
        height = std::floor((height + 0.001f) / TERRACE_STEP) * TERRACE_STEP;

        return { height, slope, mountain };
    }

    struct ColumnContext {
        TerrainSample terrain;
    };

    ColumnContext GetColumnContext(float wx, float wz) const {
        int ix = static_cast<int>(std::floor(wx));
        int iz = static_cast<int>(std::floor(wz));
        return GetColumnContextAt(ix, iz);
    }

    // Integer overload.  Voxel lookups (neighbour sampling, AO, lighting)
    // always query block columns, so avoiding the float round-trip keeps
    // meshing off the slow std::floor / float conversion path entirely.
    ColumnContext GetColumnContextAt(int ix, int iz) const {
        ColumnContext ctx;
        ctx.terrain = GetTerrainSampleCached(ix, iz);
        return ctx;
    }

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

    TerrainSample GetTerrainSampleCached(int ix, int iz) const {
        for (int i = 0; i < TERRAIN_CACHE; ++i) {
            if (m_terrainCache[i].x == ix && m_terrainCache[i].z == iz)
                return m_terrainCache[i].sample;
        }
        TerrainSample s = GetTerrainSample(static_cast<float>(ix) + 0.5f,
                                           static_cast<float>(iz) + 0.5f);

        m_terrainCache[m_terrainCacheSlot] = {ix, iz, s};
        m_terrainCacheSlot = (m_terrainCacheSlot + 1) % TERRAIN_CACHE;
        return s;
    }

    // -----------------------------------------------------------------------
    // Final block resolution
    // -----------------------------------------------------------------------
    BlockType GetBlockType(int, int wy, int, const ColumnContext& ctx) const {
        if (wy <= 0) return BlockType::Stone;   // bedrock
        if (wy >= 256) return BlockType::Air;

        const TerrainSample& ts = ctx.terrain;
        int maxY = static_cast<int>(std::clamp(ts.height, 1.0f, 255.0f));
        if (wy <= maxY) return SurfaceBlock(wy, ts);

        // Trees and ground cover are MagicaVoxel models, so nothing is
        // emitted above the terrain surface here.
        return BlockType::Air;
    }

    BlockType SurfaceBlock(int wy, const TerrainSample& ts) const {
        int maxY = static_cast<int>(std::clamp(ts.height, 1.0f, 255.0f));
        bool snow = ts.height >= 82.0f;
        bool steep = ts.slope > 0.85f;
        int soil = steep ? 1 : 3;

        if (wy == maxY) {
            if (snow) return BlockType::Snow;
            if (ts.height < 30.0f) return BlockType::Gravel;
            if (steep || ts.height > 76.0f) return BlockType::Stone;
            return BlockType::Grass;
        }

        if (wy >= maxY - soil) {
            if (snow) return BlockType::Stone;
            if (steep) return BlockType::Stone;
            return BlockType::Dirt;
        }

        if (wy < 26) return BlockType::DeepStone;
        return BlockType::Stone;
    }

    BlockType GetVoxelAt(int wx, int wy, int wz) const {
        ColumnContext ctx = GetColumnContext(static_cast<float>(wx), static_cast<float>(wz));
        return GetBlockType(wx, wy, wz, ctx);
    }

    // Terrain height at a world column, used by the renderer to decide whether
    // the player is underground.
    float GetSurfaceHeight(float wx, float wz) const {
        return GetTerrainSample(wx, wz).height;
    }
};
