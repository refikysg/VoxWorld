#include "TerrainGenerator.h"

#include <algorithm>
#include <cmath>

void TerrainGenerator::Initialize(int seed) {
    m_seed = seed;

    // 1. Plains / rolling hills, broad and calm for the Cube World feel.
    m_baseHeightNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    m_baseHeightNoise.SetFrequency(0.0030f);
    m_baseHeightNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
    m_baseHeightNoise.SetFractalOctaves(4);
    m_baseHeightNoise.SetFractalLacunarity(2.0f);
    m_baseHeightNoise.SetFractalGain(0.40f);
    m_baseHeightNoise.SetSeed(seed);

    // 2. Mountain mask: smooth plateaus and rounded ridges.
    m_mountainNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    m_mountainNoise.SetFrequency(0.0016f);
    m_mountainNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
    m_mountainNoise.SetFractalOctaves(3);
    m_mountainNoise.SetFractalGain(0.40f);
    m_mountainNoise.SetSeed(seed + 101);
}

float TerrainGenerator::Saturate(float v) {
    return std::clamp(v, 0.0f, 1.0f);
}

float TerrainGenerator::RawHeight(float wx, float wz) const {
    float base = m_baseHeightNoise.GetNoise(wx, wz);
    float plains = base * 14.0f;

    float mtn = m_mountainNoise.GetNoise(wx, wz);
    float mountain = 0.0f;
    if (mtn > 0.05f) {
        float t = Saturate((mtn - 0.05f) / 0.95f);
        float smoothMtn = t * t * (3.0f - 2.0f * t);
        mountain = smoothMtn * 38.0f;
    }
    return BASE_HEIGHT + plains + mountain;
}

TerrainGenerator::TerrainSample TerrainGenerator::GetTerrainSample(float wx, float wz) const {
    // Local relief, computed from the smooth (un-terraced) landscape so a
    // terrace step never reads as a slope.
    constexpr float EPS = 3.0f;
    float dhx = RawHeight(wx + EPS, wz) - RawHeight(wx - EPS, wz);
    float dhz = RawHeight(wx, wz + EPS) - RawHeight(wx, wz - EPS);
    float slope = std::sqrt(dhx * dhx + dhz * dhz) / (2.0f * EPS);
    return GetTerrainSampleRaw(RawHeight(wx, wz), slope);
}

TerrainGenerator::TerrainSample TerrainGenerator::GetTerrainSampleRaw(float raw,
                                                                     float slope) const {
    float mountain = Saturate((raw - (BASE_HEIGHT + 12.0f)) / 38.0f);

    // Terraced Cube World landscape: flat one-block plateaus separated by
    // crisp risers.  The plateaus are both more readable than a continuous
    // surface and much closer to the reference.
    float stepBase = std::floor(raw / TERRACE_STEP);
    float height = (stepBase + 0.5f) * TERRACE_STEP;
    height = std::floor((height + 0.001f) / TERRACE_STEP) * TERRACE_STEP;

    return { height, slope, mountain };
}

TerrainGenerator::ColumnContext TerrainGenerator::GetColumnContext(float wx, float wz) const {
    int ix = static_cast<int>(std::floor(wx));
    int iz = static_cast<int>(std::floor(wz));
    return GetColumnContextAt(ix, iz);
}

TerrainGenerator::ColumnContext TerrainGenerator::GetColumnContextAt(int ix, int iz) const {
    ColumnContext ctx;
    ctx.terrain = GetTerrainSampleCached(ix, iz);
    return ctx;
}

TerrainGenerator::TerrainSample TerrainGenerator::GetTerrainSampleCached(int ix, int iz) const {
    // Per-thread memo.  A memo shared by all workers was read by one thread
    // while another overwrote the slot: the reader matched the key, then read
    // a sample belonging to a different column.  The mesher samples chunks
    // outside its own through this path, so a displaced column culled a face
    // over air - the isolated one-block holes in terrace walls.  ChunkCheck
    // reproduces it (about 6 of 10 runs) against a shared memo.
    struct Entry {
        bool  valid = false;
        int   seed  = 0;
        int   x     = 0x7FFFFFFF;
        int   z     = 0x7FFFFFFF;
        TerrainSample sample{};
    };
    static thread_local Entry cache[TERRAIN_CACHE];
    static thread_local int slot = 0;

    for (const Entry& entry : cache) {
        if (entry.valid && entry.seed == m_seed &&
            entry.x == ix && entry.z == iz) {
            return entry.sample;
        }
    }
    TerrainSample s = GetTerrainSample(static_cast<float>(ix) + 0.5f,
                                       static_cast<float>(iz) + 0.5f);

    cache[slot] = {true, m_seed, ix, iz, s};
    slot = (slot + 1) % TERRAIN_CACHE;
    return s;
}

BlockType TerrainGenerator::GetBlockType(int, int wy, int,
                                         const ColumnContext& ctx) const {
    if (wy <= 0) return BlockType::Stone;   // bedrock
    if (wy >= 256) return BlockType::Air;

    const TerrainSample& ts = ctx.terrain;
    int maxY = static_cast<int>(std::clamp(ts.height, 1.0f, 255.0f));
    if (wy <= maxY) return SurfaceBlock(wy, ts);

    // Trees and ground cover are MagicaVoxel models, so nothing is emitted
    // above the terrain surface here.
    return BlockType::Air;
}

BlockType TerrainGenerator::SurfaceBlock(int wy, const TerrainSample& ts) const {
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

BlockType TerrainGenerator::GetVoxelAt(int wx, int wy, int wz) const {
    ColumnContext ctx = GetColumnContext(static_cast<float>(wx), static_cast<float>(wz));
    return GetBlockType(wx, wy, wz, ctx);
}

float TerrainGenerator::GetSurfaceHeight(float wx, float wz) const {
    return GetTerrainSample(wx, wz).height;
}
