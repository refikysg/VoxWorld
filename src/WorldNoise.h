#pragma once

#include "FastNoiseLite.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

enum class BlockType : uint8_t {
    Air = 0,
    Grass,
    Dirt,
    Stone,
    DeepStone,
    Sand,
    Gravel,
    Water,
    Lava,
    Snow,
    Cobblestone,
    DungeonBrick,
    MossyBrick,
    GlowCrystal,
    Brazier,
    StairTread,
    StairHeader,
    MossStone,
    GlowMushroom,
    MossCarpet,
    Wood,
    Leaves,
    PineLeaves,
    Flower,
    GrassTuft,
    AutumnLeaves,
    // Water that sits ABOVE the global water baseline.  Cube World renders
    // such river segments as ordinary solid, walkable blocks tinted blue
    // rather than as a swimmable fluid.
    WaterSolid
};

// Stair header voxels fill the air above a tread: they are solid for
// collision / walkability but are not drawn (the tread above them is).
inline bool IsStairHeader(BlockType type) {
    return type == BlockType::StairHeader;
}

// Small decorative blocks that occupy an otherwise empty voxel but are drawn
// as inset props.  They must never occlude neighbouring faces or ambient
// occlusion, otherwise caves and forest floors develop holes.
inline bool IsDecoration(BlockType type) {
    return type == BlockType::Brazier || type == BlockType::GlowCrystal ||
           type == BlockType::GlowMushroom || type == BlockType::MossCarpet ||
           type == BlockType::Flower || type == BlockType::GrassTuft;
}

inline bool IsEmissiveBlock(BlockType type) {
    return type == BlockType::Lava || type == BlockType::GlowCrystal ||
           type == BlockType::Brazier || type == BlockType::GlowMushroom;
}

// Soft, non-solid plants.  They are visual only and may be walked through.
inline bool IsPlant(BlockType type) {
    return type == BlockType::MossCarpet || type == BlockType::Flower ||
           type == BlockType::GrassTuft;
}

// Swimmable water: the player swims through it instead of standing on it.
// Everything else that is not air/plant is solid ground.  WaterSolid is
// deliberately NOT swimmable - it is the stand-in block used for rivers that
// run above the global baseline.
inline bool IsSwimmable(BlockType type) {
    return type == BlockType::Water;
}

// ---------------------------------------------------------------------------
// WorldNoise
//
// A single deterministic world sampler.  Every value is a pure function of
// world position, so chunks can be generated independently on worker threads.
//
// The generator layers three different systems:
//   1. A gently terraced Cube-World style surface with mountains.
//   2. Rivers whose width, depth, valley shape and water level adapt to the
//      local slope and relief instead of cutting a constant trench.
//   3. A deep, multi-level cave system that is connected to brick dungeons
//      (rooms, corridors, shafts, sconces and lava pools).
// ---------------------------------------------------------------------------
struct WorldNoise {
    FastNoiseLite baseHeightNoise;
    FastNoiseLite mountainNoise;

    // River network: a warped zero-contour gives long, organic river paths.
    FastNoiseLite riverNoise;
    FastNoiseLite riverWarp;
    FastNoiseLite riverWidthNoise;

    // Cave systems.  Two 3D fields intersected form the classic "noodle"
    // tunnels; the remaining fields add chambers, width variation and
    // surface entrances.
    FastNoiseLite caveNoise1;
    FastNoiseLite caveNoise2;
    FastNoiseLite caveRadiusNoise;
    FastNoiseLite caveMaskNoise;
    FastNoiseLite caveEntranceNoise;
    FastNoiseLite caveCavernNoise;

    // Veloren-style underground regions.  A broad 2D field divides the cave
    // network into ecological zones (mossy grottoes, mushroom forests,
    // crystal vaults and ember depths) and a small 2D field clusters props
    // into patches instead of scattering them evenly.
    FastNoiseLite caveBiomeNoise;
    FastNoiseLite cavePatchNoise;

    static constexpr int   SEA_LEVEL    = 46;
    // Global water baseline (Cube World's Y_water).  At or below this level a
    // water column is real, swimmable water; above it the same column is a
    // solid blue block the player can walk on.
    static constexpr int   WATER_LEVEL  = SEA_LEVEL;
    static constexpr float BASE_HEIGHT  = 54.0f;
    // Rivers fade out between these two landscape heights, so the network
    // stays out of highlands and never has to summit a peak.
    static constexpr float RIVER_FADE_LOW  = static_cast<float>(WATER_LEVEL) + 10.0f;
    static constexpr float RIVER_FADE_HIGH = static_cast<float>(WATER_LEVEL) + 26.0f;
    // Below this remaining strength the river is not generated at all, rather
    // than shrinking to an invisible sliver.
    static constexpr float RIVER_MIN_REACH  = 0.03f;
    // Rivers are switched off for now: their noise channel did not read like
    // Cube World's rivers.  With this false there is no river carving, no
    // river water and no wet/sand banks.  Oceans and lakes are unaffected -
    // they come from terrain sitting below SEA_LEVEL, not from this system.
    // Flip it to true to restore the intact river code below.
    static inline bool  ENABLE_RIVERS    = false;
    // Water is switched off too.  With this false no water block is ever
    // emitted, so the lakes and seas that used to fill every basin below
    // SEA_LEVEL disappear and the terrain simply continues.  Beaches that
    // existed only because of the waterline are dropped as well.
    static inline bool  ENABLE_WATER     = false;
    // Caves and dungeons are off as well: the underground is solid rock and
    // no entrance shafts are cut into the surface.  Both systems remain
    // intact below and return immediately while these are false.
    static inline bool  ENABLE_CAVES     = false;
    static inline bool  ENABLE_DUNGEONS  = false;
    static constexpr float TERRACE_STEP = 1.0f;
    static constexpr int   DUNGEON_CELL = 44;

    int m_seed = 1337;

    void Initialize(int seed = 1337) {
        m_seed = seed;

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

        // 3. Rivers.
        riverNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        riverNoise.SetFrequency(0.0024f);
        riverNoise.SetFractalType(FastNoiseLite::FractalType_None);
        riverNoise.SetSeed(seed + 202);

        riverWarp.SetDomainWarpType(FastNoiseLite::DomainWarpType_OpenSimplex2);
        riverWarp.SetFrequency(0.0040f);
        riverWarp.SetDomainWarpAmp(25.0f);
        riverWarp.SetSeed(seed + 250);

        riverWidthNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        riverWidthNoise.SetFrequency(0.0018f);
        riverWidthNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
        riverWidthNoise.SetFractalOctaves(2);
        riverWidthNoise.SetSeed(seed + 280);

        // 4. Caves.
        // Y is stretched so noodle tunnels stay walkable instead of becoming
        // vertical chimneys.  Slightly different frequencies keep the two
        // fields from lining up into a regular lattice.
        caveNoise1.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        caveNoise1.SetFrequency(0.0100f);
        caveNoise1.SetFractalType(FastNoiseLite::FractalType_FBm);
        caveNoise1.SetFractalOctaves(2);
        caveNoise1.SetSeed(seed + 301);

        caveNoise2.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        caveNoise2.SetFrequency(0.0105f);
        caveNoise2.SetFractalType(FastNoiseLite::FractalType_FBm);
        caveNoise2.SetFractalOctaves(2);
        caveNoise2.SetSeed(seed + 302);

        // Width modulation: makes tunnels pinch and swell naturally.
        caveRadiusNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        caveRadiusNoise.SetFrequency(0.0180f);
        caveRadiusNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
        caveRadiusNoise.SetFractalOctaves(2);
        caveRadiusNoise.SetSeed(seed + 305);

        // Large clusters make sure caves appear as connected systems.
        caveMaskNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        caveMaskNoise.SetFrequency(0.0035f);
        caveMaskNoise.SetSeed(seed + 303);

        // Breaches through the surface.
        caveEntranceNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        caveEntranceNoise.SetFrequency(0.0065f);
        caveEntranceNoise.SetSeed(seed + 304);

        // Big cheese caverns / underground halls.
        caveCavernNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        caveCavernNoise.SetFrequency(0.0200f);
        caveCavernNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
        caveCavernNoise.SetFractalOctaves(2);
        caveCavernNoise.SetFractalGain(0.45f);
        caveCavernNoise.SetSeed(seed + 306);

        // 5. Underground biomes / environmental storytelling.
        caveBiomeNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        caveBiomeNoise.SetFrequency(0.0050f);
        caveBiomeNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
        caveBiomeNoise.SetFractalOctaves(2);
        caveBiomeNoise.SetFractalGain(0.45f);
        caveBiomeNoise.SetSeed(seed + 311);

        cavePatchNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        cavePatchNoise.SetFrequency(0.045f);
        cavePatchNoise.SetSeed(seed + 312);
    }

    // -----------------------------------------------------------------------
    // Small math helpers (kept on the type so callers can reuse them).
    // -----------------------------------------------------------------------
    static float Saturate(float v) { return std::clamp(v, 0.0f, 1.0f); }
    static float Lerp(float a, float b, float t) { return a + (b - a) * t; }
    static float SmoothStep(float edge0, float edge1, float x) {
        float t = Saturate((x - edge0) / (edge1 - edge0));
        return t * t * (3.0f - 2.0f * t);
    }
    static int FloorDiv(int a, int b) {
        int q = a / b;
        int r = a % b;
        if (r != 0 && ((r < 0) != (b < 0))) --q;
        return q;
    }

    // Stable integer hashing for dungeon layout / decoration.
    static uint32_t Hash2(int x, int z, uint32_t seed) {
        uint32_t h = static_cast<uint32_t>(x) * 0x9E3779B1u;
        h ^= static_cast<uint32_t>(z) * 0x85EBCA77u;
        h ^= seed;
        h ^= h >> 15; h *= 0x2C1B3C6Du;
        h ^= h >> 12; h *= 0x297A2D39u;
        h ^= h >> 15;
        return h;
    }
    static uint32_t Hash3(int x, int y, int z, uint32_t seed) {
        return Hash2(x, z, seed ^ (static_cast<uint32_t>(y) * 0x27D4EB2Fu));
    }

    // -----------------------------------------------------------------------
    // Terrain sampling
    // -----------------------------------------------------------------------
    struct TerrainSample {
        float height;       // Solid ground height (may be carved by caves)
        float waterHeight;  // Water surface height (if > height, water exists)
        float riverFactor;  // 0..1: how wet / sandy this column is
        float slope;        // Approximate local slope in blocks per block
        float mountain;     // 0..1: highland factor
        // True when the water column lies above WATER_LEVEL, i.e. it must be
        // generated as walkable blue blocks instead of swimmable fluid.
        bool  solidWater = false;
    };

    // Untouched landscape height (before terracing or river carving).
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

    struct RiverField {
        float r;    // |river noise|: zero on the river centreline
        float wpx;  // warped noise-space coordinates (for width variation)
        float wpz;
    };

    RiverField SampleRiver(float wx, float wz) const {
        float rwx = wx + 1500.0f;
        float rwz = wz + 1500.0f;
        riverWarp.DomainWarp(rwx, rwz);
        float r = std::abs(riverNoise.GetNoise(rwx, rwz));
        return { r, rwx, rwz };
    }

    TerrainSample GetTerrainSample(float wx, float wz) const {
        // Local relief, computed from the smooth (un-terraced) landscape so
        // the river can respond to the *terrain*, not to artificial steps.
        constexpr float EPS = 3.0f;
        float dhx = RawHeight(wx + EPS, wz) - RawHeight(wx - EPS, wz);
        float dhz = RawHeight(wx, wz + EPS) - RawHeight(wx, wz - EPS);
        float slope = std::sqrt(dhx * dhx + dhz * dhz) / (2.0f * EPS);
        return GetTerrainSampleRaw(wx, wz, RawHeight(wx, wz), slope);
    }

    // Core terrain shaping.  Split out so callers that already computed the
    // raw landscape height and slope (the cached sampler, tree probes) can
    // skip repeating those noise queries.
    TerrainSample GetTerrainSampleRaw(float wx, float wz, float raw,
                                      float slope) const {
        constexpr float EPS = 3.0f;
        float steep = Saturate(slope * 7.0f);
        float mountain = Saturate((raw - (BASE_HEIGHT + 12.0f)) / 38.0f);

        // Terraced Cube World landscape: flat two-block plateaus separated by
        // crisp risers.  The old smoothstep version was continuous, so every
        // gentle gradient still produced hundreds of 1-block shards; flat
        // plateaus are both more readable and much closer to the reference.
        float stepNorm = raw / TERRACE_STEP;
        float stepBase = std::floor(stepNorm);
        float terraced = (stepBase + 0.5f) * TERRACE_STEP;

        // --- River field ----------------------------------------------------
        // Evaluate the warped river field and its gradient.  The gradient
        // points toward the nearest bank, so stepping backwards along it
        // finds the centreline.  Sampling the *centreline* terrain height
        // gives every cross-section a single, level water surface (instead of
        // each column inventing its own height, which produced staircase
        // rivers and floating water walls).
        RiverField rf  = SampleRiver(wx, wz);
        RiverField rfX1 = SampleRiver(wx + EPS, wz);
        RiverField rfX0 = SampleRiver(wx - EPS, wz);
        RiverField rfZ1 = SampleRiver(wx, wz + EPS);
        RiverField rfZ0 = SampleRiver(wx, wz - EPS);

        float r = rf.r;
        float gradX = (rfX1.r - rfX0.r) / (2.0f * EPS);
        float gradZ = (rfZ1.r - rfZ0.r) / (2.0f * EPS);
        float gradLen = std::sqrt(gradX * gradX + gradZ * gradZ) + 1e-5f;

        // Width variation: wide, lazy bends.  The old "bay" term nearly
        // doubled the width in noise pockets, which is what split the surface
        // into braided blue strips separated by dry sandbars.  A single,
        // gently modulated channel reads far closer to Cube World.
        float widthNoise = riverWidthNoise.GetNoise(rf.wpx * 0.8f, rf.wpz * 0.8f);
        float widthMult = 1.0f + widthNoise * 0.30f;

        // Adaptation to the landscape:
        //  * flat ground -> broad floodplain and wide river
        //  * steep ground -> narrow, deep, rocky channel
        //  * high ground   -> smaller alpine stream
        float flatness = 1.0f / (1.0f + slope * 8.0f);
        widthMult *= Lerp(0.60f, 1.20f, flatness);
        widthMult *= Lerp(1.0f, 0.68f, mountain);
        widthMult = (std::max)(widthMult, 0.34f);

        // --- Mountain avoidance -------------------------------------------
        // The river network is an independent noise contour, so without this
        // it happily ran straight over peaks and had to cut a canyon through
        // them.  Fade the river out as the surrounding land climbs well above
        // the water baseline, which makes it follow valleys and low ground
        // instead of summiting.
        const float alpine = SmoothStep(RIVER_FADE_LOW, RIVER_FADE_HIGH, raw);
        // Zero reach disables every downstream river effect: no valley carve,
        // no raised water level, no riverFactor (so no wet/sand banks).
        // Deliberately non-const so the compiler does not fold the gate below
        // into a constant-condition warning.
        float reach = ENABLE_RIVERS ? (1.0f - alpine) : 0.0f;

        const float waterWidth  = (std::max)(0.054f * widthMult * reach, 1e-4f);
        const float valleyWidth = (std::max)(waterWidth * (2.45f + flatness * 1.55f),
                                             1e-4f);

        float centerStep = (std::min)(r / gradLen, 26.0f);
        float centerX = wx - (gradX / gradLen) * centerStep;
        float centerZ = wz - (gradZ / gradLen) * centerStep;
        float centerRaw = RawHeight(centerX, centerZ);
        float surfaceY = centerRaw - 0.60f;
        surfaceY = (std::min)(surfaceY, (std::max)(raw, centerRaw) + 1.0f);

        // Above-baseline river sections are solid blocks, so their surface is
        // a staircase of whole blocks.  Snapping to a 2-block grid makes the
        // steps rare (real drops) instead of a fin every few columns.
        if (surfaceY > static_cast<float>(WATER_LEVEL))
            surfaceY = std::floor(surfaceY * 0.5f) * 2.0f;

        float depth = 2.2f + (widthMult - 1.0f) * 0.65f;
        depth *= Lerp(1.0f, 0.55f, steep);
        depth = std::clamp(depth, 1.1f, 4.0f);

        float height = terraced;
        float waterHeight = static_cast<float>(SEA_LEVEL);

        // Wet / sandy factor, slightly wider than the water itself.  Disabled
        // with the rivers, so banks return to ordinary grass.
        float riverFactor = ENABLE_RIVERS
            ? Saturate(1.0f - SmoothStep(0.55f, 1.55f, r / waterWidth))
            : 0.0f;

        // A river only exists where the land is low enough to hold one.  The
        // hard gate (rather than a tiny width) guarantees that a peak is never
        // given a water column at all.  Wrapped in `if constexpr` so switching
        // rivers off compiles the whole valley carve out entirely.
        if (ENABLE_RIVERS) {
        if (reach > RIVER_MIN_REACH && r < valleyWidth) {
            // The whole valley shares the river's water level; the inner
            // channel is forced below it.  This prevents dry bars from
            // splitting the surface into disconnected blue strips.
            waterHeight = (std::max)(waterHeight, surfaceY);
            const float waterT = r / waterWidth;
            float valleyTarget;

            if (waterT < 1.0f) {
                // U-shaped bed; shallow at the shore, deep in the middle.
                float bedT = 1.0f - std::pow(waterT, 1.7f);
                valleyTarget = surfaceY - depth * bedT;
                waterHeight = (std::max)(waterHeight, surfaceY);
            } else {
                // Bank smoothly rises from the waterline to the surrounding
                // relief instead of forming a constant-height trench.
                const float ratio = waterWidth / valleyWidth;
                float bankT = (r / valleyWidth - ratio) / (std::max)(1.0f - ratio, 1e-4f);
                bankT = SmoothStep(0.0f, 1.0f, bankT);
                valleyTarget = Lerp(surfaceY, raw, bankT);
            }

            float valleyT = r / valleyWidth;
            float inside = 1.0f - SmoothStep(0.82f, 1.0f, valleyT);
            height = Lerp(terraced, valleyTarget, inside);
        }
        }

        // Final snap: every column ends on a terrace, including the smooth
        // river banks.  Without this, the blend between plateau and bank
        // generated hundreds of isolated 1-block risers (dark grass shards).

        // Shallow shore shelf.  Banks used to end in a vertical wall exactly
        // one block above the waterline, producing grey "canal walls" and
        // white sand ribs.  Keeping the two-block rim one voxel submerged
        // makes the water meet the beach naturally instead.
        // Shore shelf / waterline snapping.  These are all river features and
        // MUST be skipped when rivers are off: `waterWidth` collapses to a
        // tiny epsilon, so `r < waterWidth` still fires exactly on the river
        // noise zero-contour and slammed those columns down to the shelf
        // height, leaving 1-block-wide pits 8-14 blocks deep in flat ground.
        if (ENABLE_RIVERS) {
            const float shelfY = std::floor(waterHeight) - 1.0f;
            if (r < waterWidth * 2.50f && height > shelfY)
                height = shelfY;

            // Never leave a one-voxel island exactly at the waterline inside
            // the valley: those showed up as green/sand bars splitting the
            // river.
            if (r < valleyWidth && height >= shelfY + 1.0f &&
                height <= waterHeight + 0.001f)
                height = shelfY;
        }

        height = std::floor((height + 0.001f) / TERRACE_STEP) * TERRACE_STEP;
        if (ENABLE_RIVERS && r < waterWidth && height >= waterHeight)
            height = waterHeight - 1.0f;

        // Water is a block grid, so every column snaps its surface to the same
        // whole-block level.  A fractional level made neighbouring columns one
        // voxel apart in height, which showed up as ragged single-block teeth
        // along the waterline instead of clean Cube World blocks.
        if (ENABLE_RIVERS && r < valleyWidth)
            waterHeight = std::floor(waterHeight) + 1.0f;

        // Global water baseline.  Anything at or below it is real water;
        // anything above it is rendered as a solid, walkable blue block, which
        // is how Cube World lets rivers climb terraces without becoming
        // un-crossable fluid ribbons.
        const bool solidWater = waterHeight > static_cast<float>(WATER_LEVEL) + 0.001f;

        return { height, waterHeight, riverFactor, slope, mountain, solidWater };
    }

    // -----------------------------------------------------------------------
    // Caves
    // -----------------------------------------------------------------------
    struct CaveColumn {
        bool  active;
        float cluster;
        float entrance;
        float biome;
    };

    CaveColumn GetCaveColumn(float wx, float wz) const {
        if (!ENABLE_CAVES) {
            // Inactive column: ProbeCave and SampleCaveDecor both bail out
            // immediately, and this also skips three noise evaluations.
            return { false, 0.0f, 0.0f, 0.0f };
        }
        float cluster = caveMaskNoise.GetNoise(wx, wz);
        float entrance = caveEntranceNoise.GetNoise(wx, wz);
        float biome = caveBiomeNoise.GetNoise(wx, wz);
        return { cluster > 0.28f, cluster, entrance, biome };
    }

    // -----------------------------------------------------------------------
    // Veloren-inspired cave ecology.  Biome selection is driven by the same
    // broad noise field that shapes the cave system, then filtered by depth:
    // damp mossy grottoes near the surface, glowing mushroom forests in the
    // middle, crystal vaults deeper down and hot ember chambers at the bottom.
    // -----------------------------------------------------------------------
    enum class CaveBiome : uint8_t { Barren, Mossy, Mushroom, Crystal, Ember };

    CaveBiome GetCaveBiome(float wx, float wy, float wz, const TerrainSample& ts,
                           const CaveColumn& col) const {
        if (!col.active) return CaveBiome::Barren;
        (void)wx; (void)wz;
        float depth = ts.height - wy;
        if (depth < 2.0f) return CaveBiome::Barren;

        // Keep the four ecological bands readable: each one owns a distinct
        // depth band, with the biome field selecting whether that band is
        // fertile, crystalline or barren.
        if (depth > 34.0f) return CaveBiome::Ember;
        if (depth > 14.0f && col.biome > 0.40f) return CaveBiome::Crystal;
        if (depth < 24.0f && col.biome > 0.0f) return CaveBiome::Mossy;
        if (depth > 4.0f && col.biome > -0.15f) return CaveBiome::Mushroom;
        return CaveBiome::Barren;
    }

    // Small clustered props instead of per-voxel sprinkles.  The patch field
    // decides where a "grove" or "crystal pocket" sits; the integer hash makes
    // individual props inside it irregular.
    bool DecorPatch(float wx, float wz, float threshold) const {
        float n = cavePatchNoise.GetNoise(wx, wz);
        return n > threshold;
    }

    enum class CaveHit : uint8_t { None, Air, Crystal };

    CaveHit ProbeCave(float wx, float wy, float wz, const CaveColumn& col,
                      float terrainHeight, float riverFactor) const {
        if (!ENABLE_CAVES) return CaveHit::None;
        if (!col.active) return CaveHit::None;
        if (wy <= 2.0f || wy > terrainHeight + 1.0f) return CaveHit::None;

        // Keep the riverbed watertight.
        if (riverFactor > 0.06f && wy > terrainHeight - 5.0f) return CaveHit::None;

        constexpr float Y_STRETCH = 1.45f;
        float c1 = caveNoise1.GetNoise(wx, wy * Y_STRETCH, wz);
        float c2 = caveNoise2.GetNoise(wx, wy * Y_STRETCH, wz);
        float tunnelDist = c1 * c1 + c2 * c2;

        float radiusN = caveRadiusNoise.GetNoise(wx * 0.85f, wy * 1.10f, wz * 0.85f);
        float radiusSq = 0.016f + (radiusN * 0.5f + 0.5f) * 0.020f;

        bool deep = wy < terrainHeight - 7.0f;

        // Large cave halls: broad, irregular chambers that break up the
        // noodle-tunnel repetition and create vertical drama.
        if (deep) {
            float cavern = caveCavernNoise.GetNoise(wx, wy, wz);
            if (cavern > 0.54f) return CaveHit::Air;
        }

        if (tunnelDist < radiusSq) {
            // Near the surface, allow more tunnels to breach than before,
            // but keep the opening localised to entrance-noise peaks.  A
            // fully permissive check turned entire regions into open-pit
            // chasms; a low positive threshold gives more cave mouths
            // without shredding the landscape.
            if (wy > terrainHeight - 5.0f && col.entrance < 0.12f) return CaveHit::None;
            return CaveHit::Air;
        }

        // Rare glowing crystal seams embedded in the tunnel walls.
        if (deep && tunnelDist < radiusSq * 1.12f) {
            uint32_t h = Hash3(static_cast<int>(std::floor(wx)),
                               static_cast<int>(std::floor(wy)),
                               static_cast<int>(std::floor(wz)),
                               static_cast<uint32_t>(m_seed) + 0x51EDu);
            if ((h % 173u) == 0u) return CaveHit::Crystal;
        }

        return CaveHit::None;
    }

    // -----------------------------------------------------------------------
    // Cave props.  Veloren grows whole mushroom forests and crystal clusters
    // on cave floors; at voxel scale the readable version is a glowing cap
    // with a stem, thick moss carpets, crystal pockets, ember pools and the
    // occasional stalactite.  Props are placed only on cave *floors* (a solid
    // block underneath) so they never float in a tunnel.
    // -----------------------------------------------------------------------
    BlockType SampleCaveDecor(int wx, int wy, int wz, const CaveColumn& col,
                              const TerrainSample& ts) const {
        if (!ENABLE_CAVES) return BlockType::Air;
        if (!col.active || wy < 4 || wy > 240) return BlockType::Air;
        // Keep cave props well below the surface.  Moss carpets and glowing
        // mushrooms placed right at a cave mouth looked like dark shards
        // scattered across the grass from above.
        if (wy > static_cast<int>(ts.height) - 8) return BlockType::Air;

        uint32_t h = Hash3(wx, wy, wz, static_cast<uint32_t>(m_seed) + 0xC0DEu);

        // Sparse hanging stone teeth, attached to the ceiling.
        if ((h & 31u) == 0u) {
            CaveHit above = ProbeCave(static_cast<float>(wx), static_cast<float>(wy + 1),
                                      static_cast<float>(wz), col, ts.height, ts.riverFactor);
            if (above == CaveHit::None && wy + 1 <= static_cast<int>(ts.height))
                return BlockType::Stone;
        }

        CaveBiome biome = GetCaveBiome(static_cast<float>(wx), static_cast<float>(wy),
                                       static_cast<float>(wz), ts, col);

        // Crystal vaults also grow downward from the ceiling: hanging
        // clusters light the chamber from above and reward looking up.
        if (biome == CaveBiome::Crystal && (h & 31u) == 0u) {
            CaveHit above = ProbeCave(static_cast<float>(wx), static_cast<float>(wy + 1),
                                      static_cast<float>(wz), col, ts.height, ts.riverFactor);
            if (above == CaveHit::None && wy + 1 <= static_cast<int>(ts.height))
                return BlockType::GlowCrystal;
        }

        // Only a fraction of the cave volume performs the extra floor probe.
        if ((h & 1u) != 0u) return BlockType::Air;
        CaveHit below = ProbeCave(static_cast<float>(wx), static_cast<float>(wy - 1),
                                  static_cast<float>(wz), col, ts.height, ts.riverFactor);
        if (below != CaveHit::None || wy - 1 <= 2) return BlockType::Air;

        const float fwx = static_cast<float>(wx);
        const float fwz = static_cast<float>(wz);

        switch (biome) {
            case CaveBiome::Mossy: {
                // A soft green carpet, with small glowing mushrooms tucked in
                // the damper corners and occasional mirror-still puddles.
                if ((h % 53u) == 0u) return BlockType::Water;
                if ((h % 100u) < 66u) return BlockType::MossCarpet;
                if ((h % 31u) == 0u) return BlockType::GlowMushroom;
                break;
            }
            case CaveBiome::Mushroom: {
                if (DecorPatch(fwx, fwz, 0.05f) && (h % 100u) < 55u)
                    return BlockType::GlowMushroom;
                if ((h % 91u) == 0u) return BlockType::MossCarpet;
                break;
            }
            case CaveBiome::Crystal: {
                if (DecorPatch(fwx, fwz, 0.18f) && (h % 100u) < 52u)
                    return BlockType::GlowCrystal;
                break;
            }
            case CaveBiome::Ember: {
                if (DecorPatch(fwx, fwz, 0.30f) && (h % 100u) < 45u)
                    return BlockType::Lava;
                if ((h % 100u) < 12u) return BlockType::DeepStone;
                break;
            }
            default:
                break;
        }
        return BlockType::Air;
    }

    // -----------------------------------------------------------------------
    // Dungeons
    //
    // Placed on a lattice of 44x44 cells.  Each cell may contain a brick room.
    // Cells are grouped into 2x2 districts which share a floor depth, so
    // corridors between neighbouring rooms connect cleanly.  Every room has a
    // spiral access shaft down to the caves, and every district with at least
    // one room gets a surface entrance shaft.
    // -----------------------------------------------------------------------
    struct DungeonRoom {
        bool  exists   = false;
        int   cellX    = 0;
        int   cellZ    = 0;
        int   centerX  = 0;
        int   centerZ  = 0;
        int   halfX    = 0;
        int   halfZ    = 0;
        int   floorY   = 0;
        int   ceilY    = 0;
        int   level    = 0;
        int   shaftX   = 0;
        int   shaftZ   = 0;
        bool  entrance = false;
        bool  lava     = false;
        int   style    = 0;   // 0 hall, 1 vault, 2 ember, 3 overgrown
    };

    bool CellHasRoom(int gx, int gz) const {
        uint32_t h = Hash2(gx, gz, static_cast<uint32_t>(m_seed) + 0xD0061u);
        return (h % 100u) < 62u;
    }

    bool GetRoom(int gx, int gz, DungeonRoom& room) const {
        room = DungeonRoom{};
        uint32_t h = Hash2(gx, gz, static_cast<uint32_t>(m_seed) + 0xD0061u);
        if ((h % 100u) >= 62u) return false;

        uint32_t d = Hash2(gx >> 1, gz >> 1, static_cast<uint32_t>(m_seed) + 0xD1571u);

        room.exists = true;
        room.cellX = gx;
        room.cellZ = gz;
        room.level = static_cast<int>(d & 1u);
        room.floorY = (room.level == 0) ? 28 + static_cast<int>((d >> 8) % 4u)
                                        : 13 + static_cast<int>((d >> 10) % 4u);
        // Rooms are at least 15 blocks wide.  The 5x5 entrance/stair
        // footprint is inset from the wall; smaller rooms let its outer wall
        // intrude into the central walking cross.
        room.halfX = 5 + static_cast<int>((h >> 3) % 4u);
        room.halfZ = 5 + static_cast<int>((h >> 9) % 4u);
        int height = 5 + static_cast<int>((h >> 15) % 3u);
        room.ceilY = room.floorY + height;

        int marginX = DUNGEON_CELL - room.halfX * 2 - 5;
        int marginZ = DUNGEON_CELL - room.halfZ * 2 - 5;
        room.centerX = gx * DUNGEON_CELL + room.halfX + 2 +
                       static_cast<int>((h >> 17) % static_cast<uint32_t>(marginX));
        room.centerZ = gz * DUNGEON_CELL + room.halfZ + 2 +
                       static_cast<int>((h >> 23) % static_cast<uint32_t>(marginZ));

        // Guarantee at least one surface entrance shaft per 2x2 district.
        // Pick one existing room deterministically (starting from a district-
        // hash-selected cell and rotating until a room is found).  The old
        // per-room 20% roll left entire connected dungeon networks sealed.
        int districtX = (gx >> 1) * 2;
        int districtZ = (gz >> 1) * 2;
        int startCell = static_cast<int>((d >> 16) % 4u);
        int chosenCell = -1;
        for (int k = 0; k < 4; ++k) {
            int idx = (startCell + k) & 3;
            int cx = districtX + (idx & 1);
            int cz = districtZ + (idx >> 1);
            if (CellHasRoom(cx, cz)) {
                chosenCell = idx;
                break;
            }
        }
        int myCell = (gx & 1) | ((gz & 1) << 1);
        room.entrance = (chosenCell == myCell);
        room.lava     = (((h >> 7) % 6u) == 0u);

        // Room archetypes, borrowed from Veloren's site plots: an open pillared
        // hall, a crystal vault, an ember chamber with a lava pool and an
        // overgrown, moss-covered room.  Each one changes props, lighting and
        // flooring while keeping the same walkable shell.
        room.style = static_cast<int>((h >> 25) % 4u);
        if (room.lava) room.style = 2;

        int sx = (h & 0x0040u) ? 1 : -1;
        int sz = (h & 0x0080u) ? 1 : -1;
        // Keep the stair two blocks inside the walls: the shaft's outer ring
        // must never overlap the shell's wall ring.
        int insetX = (std::max)(room.halfX - 3, 2);
        int insetZ = (std::max)(room.halfZ - 3, 2);
        room.shaftX = room.centerX + sx * insetX;
        room.shaftZ = room.centerZ + sz * insetZ;
        return true;
    }

    struct ColumnContext {
        TerrainSample terrain;
        CaveColumn    cave;
        std::array<DungeonRoom, 10> rooms;   // own cell + 8 neighbours
        int roomCount = 0;
    };

    const DungeonRoom* FindRoom(const ColumnContext& ctx, int gx, int gz) const {
        for (int i = 0; i < ctx.roomCount; ++i) {
            const DungeonRoom& r = ctx.rooms[i];
            if (r.exists && r.cellX == gx && r.cellZ == gz) return &r;
        }
        return nullptr;
    }

    ColumnContext GetColumnContext(float wx, float wz) const {
        int ix = static_cast<int>(std::floor(wx));
        int iz = static_cast<int>(std::floor(wz));
        return GetColumnContextAt(ix, iz);
    }

    // Integer overload.  Voxel lookups (neighbour sampling, AO, lighting)
    // always query block columns, so avoiding the float round-trip keeps
    // meshing off the slow std::floor / float conversion path entirely.
    ColumnContext GetColumnContextAt(int ix, int iz) const {
        const float wx = static_cast<float>(ix) + 0.5f;
        const float wz = static_cast<float>(iz) + 0.5f;
        ColumnContext ctx;
        ctx.terrain = GetTerrainSampleCached(ix, iz);
        ctx.cave = GetCaveColumn(wx, wz);
        FillColumnRooms(ctx, ix, iz);
        return ctx;
    }

    // Exact memo of the last K complete terrain samples.  Chunk meshing keeps
    // asking for the same columns (neighbour ring, AO corners and the 18x18
    // water-corner grid), so repeating the river evaluation is a large part
    // of building a mesh.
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

    // Fills one full column (y = 0..255) with a single ColumnContext.  The
    // chunk mesher uses this for the one-block ring around a chunk, so each
    // column profile there is evaluated once instead of once per voxel.
    // `stride` is the distance between consecutive y values in `out`.
    void FillColumn(int wx, int wz, BlockType* out, int stride) const {
        ColumnContext ctx = GetColumnContextAt(wx, wz);
        for (int y = 0; y < 256; ++y)
            out[y * stride] = GetBlockType(wx, y, wz, ctx);
    }

    // Room / tree lookup shared by the single path and the batched generator.
    void FillColumnRooms(ColumnContext& ctx, int ix, int iz) const {
        if (!ENABLE_DUNGEONS) return;   // no rooms, nothing to sample
        int gx = FloorDiv(ix, DUNGEON_CELL);
        int gz = FloorDiv(iz, DUNGEON_CELL);

        // Start with the column's own cell.  Entry order matters: whichever
        // room is evaluated first wins, and rooms never intrude on other
        // cells, so this keeps each chunk independent of which neighbour
        // happened to be looked up first.
        DungeonRoom own;
        if (GetRoom(gx, gz, own)) ctx.rooms[ctx.roomCount++] = own;

        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (dx == 0 && dz == 0) continue;
                DungeonRoom room;
                if (GetRoom(gx + dx, gz + dz, room)) {
                    ctx.rooms[ctx.roomCount++] = room;
                }
            }
        }
    }

    BlockType ShellBlock(int wx, int wy, int wz) const {
        uint32_t h = Hash3(wx, wy, wz, static_cast<uint32_t>(m_seed) + 0xB01Bu);
        if ((h & 15u) == 0u) return BlockType::Cobblestone;
        return ((h & 7u) < 2u) ? BlockType::MossyBrick : BlockType::DungeonBrick;
    }

    bool IsDungeonSealed(const DungeonRoom& room, const TerrainSample& ts) const {
        if (ts.height < static_cast<float>(room.ceilY) + 4.0f) return false;
        if (ts.riverFactor > 0.08f && ts.height < static_cast<float>(room.ceilY) + 8.0f)
            return false;
        return true;
    }

    // Entrance eligibility is terrain-dependent, so it cannot live in the
    // room record (rooms are shared with every neighbouring column context).
    bool EntranceShaftAllowed(const DungeonRoom& room, const TerrainSample& ts) const {
        if (ts.riverFactor > 0.60f) return false;
        if (ts.height < SEA_LEVEL - 2.0f) return false;
        if (ts.height < static_cast<float>(room.ceilY) + 2.0f) return false;
        return true;
    }

    // Entrance eligibility belongs to the room, not to each perimeter column.
    // The old per-column test rejected the stair ring's outer columns and left
    // only a bare well.  Cache the shaft-centre terrain once per room cell.
    bool EntranceShaftOk(const DungeonRoom& room, int& topY) const {
        struct Entry { int cx = 0x7FFFFFFF; int cz = 0x7FFFFFFF; bool ok = false; int top = 0; };
        static thread_local Entry cache[16];
        uint32_t slot = ((static_cast<uint32_t>(room.cellX) * 73856093u) ^
                         (static_cast<uint32_t>(room.cellZ) * 19349663u)) & 15u;
        if (cache[slot].cx != room.cellX || cache[slot].cz != room.cellZ) {
            TerrainSample ts = GetTerrainSample(
                static_cast<float>(room.shaftX) + 0.5f,
                static_cast<float>(room.shaftZ) + 0.5f);
            cache[slot] = {room.cellX, room.cellZ,
                           RoomSiteOk(room) && EntranceShaftAllowed(room, ts),
                           static_cast<int>(std::floor(ts.height))};
        }
        topY = cache[slot].top;
        return cache[slot].ok;
    }

    // A room is either fully buried or not built at all.  The old per-column
    // test let half a room generate at a cliff edge, which left brick shells
    // hanging in open air.  The cached site test samples the centre and four
    // footprint corners once per cell.
    bool RoomSiteOk(const DungeonRoom& room) const {
        struct Entry { int cx = 0x7FFFFFFF; int cz = 0x7FFFFFFF; bool ok = false; };
        static thread_local Entry cache[16];
        uint32_t slot = ((static_cast<uint32_t>(room.cellX) * 73856093u) ^
                         (static_cast<uint32_t>(room.cellZ) * 19349663u)) & 15u;
        if (cache[slot].cx == room.cellX && cache[slot].cz == room.cellZ)
            return cache[slot].ok;

        auto sampleAt = [&](int x, int z) {
            return GetTerrainSample(static_cast<float>(x) + 0.5f,
                                    static_cast<float>(z) + 0.5f);
        };
        TerrainSample centre = sampleAt(room.centerX, room.centerZ);
        bool ok = centre.height >= static_cast<float>(room.ceilY) + 5.0f &&
                  centre.riverFactor < 0.07f;
        if (ok) {
            const int rx = room.halfX + 1;
            const int rz = room.halfZ + 1;
            const int sx[4] = {-1, 1, -1, 1};
            const int sz[4] = {-1, -1, 1, 1};
            for (int i = 0; i < 4; ++i) {
                TerrainSample s = sampleAt(room.centerX + sx[i] * rx,
                                           room.centerZ + sz[i] * rz);
                if (s.height < static_cast<float>(room.ceilY) + 4.0f ||
                    s.riverFactor > 0.07f) {
                    ok = false;
                    break;
                }
            }
        }
        cache[slot] = {room.cellX, room.cellZ, ok};
        return ok;
    }

    struct DungeonSample {
        bool      active = false;
        BlockType type   = BlockType::Air;
    };

    // Bounding-box prepass: avoids 9x room evaluations for every air voxel
    // above a dungeon system, which keeps chunk generation fast.
    bool DungeonNear(const ColumnContext& ctx, int wx, int wy, int wz) const {
        for (int i = 0; i < ctx.roomCount; ++i) {
            const DungeonRoom& room = ctx.rooms[i];
            // The stair descends from just below the room floor to the base
            // of the world; the box covers both the shell and that shaft.
            const int bottom = 4;
            int top = room.ceilY + 2;
            if (room.entrance) top = static_cast<int>(ctx.terrain.height) + 2;
            if (wy < bottom || wy > top) continue;
            // Cover the whole cell, not just the room shell: corridors run
            // from the room wall to the cell boundary.
            int boxMinX = room.cellX * DUNGEON_CELL - 2;
            int boxMaxX = (room.cellX + 1) * DUNGEON_CELL + 2;
            int boxMinZ = room.cellZ * DUNGEON_CELL - 2;
            int boxMaxZ = (room.cellZ + 1) * DUNGEON_CELL + 2;
            if (wx < boxMinX || wx > boxMaxX) continue;
            if (wz < boxMinZ || wz > boxMaxZ) continue;
            return true;
        }
        return false;
    }

    bool SampleDungeon(int wx, int wy, int wz, const ColumnContext& ctx,
                       DungeonSample& out) const {
        if (!ENABLE_DUNGEONS) return false;
        if (wy < 3) return false;
        if (!DungeonNear(ctx, wx, wy, wz)) return false;

        auto entranceOk = [&](const DungeonRoom& r) {
            int top = 0;
            return EntranceShaftOk(r, top);
        };

        // Pass 1: entrance shafts, stair shafts and room shells.  We keep the
        // first shell instead of returning it, because a corridor belonging
        // to a *neighbouring* room may still need to carve a doorway through
        // it (otherwise rooms on cell boundaries seal each other shut).
        DungeonSample shell;
        bool haveShell = false;
        for (int i = 0; i < ctx.roomCount; ++i) {
            const DungeonRoom& room = ctx.rooms[i];

            // Cheapest test first: the room's cell box.  RoomSiteOk and
            // entranceOk each sample the terrain on a cache miss, so running
            // them for all ~10 nearby rooms before rejecting by bounds was the
            // dominant cost of chunk generation.
            int boxMinX = room.cellX * DUNGEON_CELL - 2;
            int boxMaxX = (room.cellX + 1) * DUNGEON_CELL + 2;
            int boxMinZ = room.cellZ * DUNGEON_CELL - 2;
            int boxMaxZ = (room.cellZ + 1) * DUNGEON_CELL + 2;
            if (wx < boxMinX || wx > boxMaxX || wz < boxMinZ || wz > boxMaxZ) continue;

            if (room.entrance && entranceOk(room) &&
                SampleEntranceShaft(room, ctx, wx, wy, wz, out))
                return true;

            if (!RoomSiteOk(room)) continue;

            // Vertical band: a room shell plus its descent shaft never exists
            // above the ceiling.
            if (wy > room.ceilY + 2) continue;

            if (SampleDownShaft(room, wx, wy, wz, out)) return true;

            DungeonSample roomSample;
            if (!haveShell && SampleRoom(room, wx, wy, wz, roomSample)) {
                shell = roomSample;
                haveShell = true;
            }
        }

        // Pass 2: corridors from every nearby room are allowed to cut through
        // any shell/doorway in their lane.
        for (int i = 0; i < ctx.roomCount; ++i) {
            const DungeonRoom& room = ctx.rooms[i];
            int boxMinX = room.cellX * DUNGEON_CELL - 2;
            int boxMaxX = (room.cellX + 1) * DUNGEON_CELL + 2;
            int boxMinZ = room.cellZ * DUNGEON_CELL - 2;
            int boxMaxZ = (room.cellZ + 1) * DUNGEON_CELL + 2;
            if (wx < boxMinX || wx > boxMaxX || wz < boxMinZ || wz > boxMaxZ) continue;
            if (!RoomSiteOk(room)) continue;

            if (SampleCorridor(room, ctx, wx, wy, wz, out)) return true;
        }

        // Pass 3: entrance stairs.  They must win over the room ceiling/shell
        // so the player can walk from the surface into the room.
        for (int i = 0; i < ctx.roomCount; ++i) {
            const DungeonRoom& room = ctx.rooms[i];
            if (!room.entrance) continue;
            int boxMinX = room.cellX * DUNGEON_CELL - 2;
            int boxMaxX = (room.cellX + 1) * DUNGEON_CELL + 2;
            int boxMinZ = room.cellZ * DUNGEON_CELL - 2;
            int boxMaxZ = (room.cellZ + 1) * DUNGEON_CELL + 2;
            if (wx < boxMinX || wx > boxMaxX || wz < boxMinZ || wz > boxMaxZ) continue;
            if (!entranceOk(room)) continue;
            if (SampleEntranceShaft(room, ctx, wx, wy, wz, out)) return true;
        }

        if (haveShell) {
            out = shell;
            return true;
        }

        // Pass 4: room interiors and props, with the entrance stair taking
        // precedence again so no interior detail can erase a tread.
        for (int i = 0; i < ctx.roomCount; ++i) {
            const DungeonRoom& room = ctx.rooms[i];
            int boxMinX = room.cellX * DUNGEON_CELL - 2;
            int boxMaxX = (room.cellX + 1) * DUNGEON_CELL + 2;
            int boxMinZ = room.cellZ * DUNGEON_CELL - 2;
            int boxMaxZ = (room.cellZ + 1) * DUNGEON_CELL + 2;
            if (wx < boxMinX || wx > boxMaxX || wz < boxMinZ || wz > boxMaxZ) continue;
            if (!RoomSiteOk(room)) continue;
            if (room.entrance && entranceOk(room) &&
                SampleEntranceShaft(room, ctx, wx, wy, wz, out))
                return true;
            if (SampleRoomDetails(room, wx, wy, wz, out)) return true;
        }
        return false;
    }

    // -----------------------------------------------------------------------
    // Helical dungeon stair (walking only -- jumping is not required).
    //
    // The stair footprint is a 3x3 column set: the 8 perimeter cells are the
    // stair ring, and the centre is the walkable well between two 2-block
    // tall steps.  Each ring cell has a tread band 2 voxels tall:
    //
    //   row y (tread band base)  sector
    //   floorY - 1               0
    //   floorY - 3               1
    //   floorY - 5               2   ...  descending clockwise
    //
    // Voxels inside a band use a small "header" block (a 1-block-thick slab at
    // the bottom of the voxel).  The mesh builder only emits the top face and
    // marks the cell as fully solid for the walkability solver, so the stair
    // moves in exact 1-block steps with no half steps and no head bumping.
    // -----------------------------------------------------------------------
    bool SampleDownShaft(const DungeonRoom& room, int wx, int wy, int wz,
                         DungeonSample& out) const {
        if (wy < 4 || wy >= room.floorY) return false;

        int sdx = wx - room.shaftX;
        int sdz = wz - room.shaftZ;
        int adx = std::abs(sdx);
        int adz = std::abs(sdz);
        if (adx > 2 || adz > 2) return false;

        out.active = true;

        // Outer wall ring (solid) -- only beside the carved 3x3 well.  The
        // raw rock around the shaft is intentionally left untouched: cave
        // tunnels may breach into the stair from any side.
        if (adx == 2 || adz == 2) {
            out.type = ShellBlock(wx, wy, wz);
            return true;
        }

        // Bottom landing, 3x3.
        int depth = room.floorY - wy;
        if (depth <= 2) {
            out.type = (wy == room.floorY - 1) ? BlockType::Cobblestone : BlockType::Air;
            return true;
        }

        // Centre of the ring: open well all the way down.
        if (sdx == 0 && sdz == 0) {
            out.type = BlockType::Air;
            return true;
        }

        // Open well for the whole shaft.  The helical step ring was removed:
        // it produced floating treads and unmeshed gaps, and the shaft reads
        // far cleaner as a plain drop.
        out.type = BlockType::Air;
        return true;
    }

    bool SampleEntranceShaft(const DungeonRoom& room, const ColumnContext& ctx,
                             int wx, int wy, int wz, DungeonSample& out) const {
        (void)ctx;
        int topY = 0;
        if (!EntranceShaftOk(room, topY)) return false;
        if (wy < room.floorY || wy > topY) return false;

        int sdx = wx - room.shaftX;
        int sdz = wz - room.shaftZ;
        int adx = std::abs(sdx);
        int adz = std::abs(sdz);

        // Surface rim: a weathered ring of brick/cobble around the opening.
        if (wy >= topY - 1 && adx <= 3 && adz <= 3) {
            out.active = true;
            if (adx <= 1 && adz <= 1) {
                out.type = BlockType::Air;
            } else {
                uint32_t h = Hash3(wx, wy, wz, static_cast<uint32_t>(m_seed) + 0xEA57u);
                out.type = (h & 1u) ? BlockType::Cobblestone : BlockType::DungeonBrick;
            }
            return true;
        }

        if (adx > 2 || adz > 2) return false;

        out.active = true;
        if (sdx == 0 && sdz == 0) {
            // Central well: open from the surface to the room floor.
            out.type = BlockType::Air;
            return true;
        }

        // Outer ring: solid shaft wall with occasional sconces.  Without this
        // the stair would float in an open cave and the shaft would leak light.
        if (adx == 2 || adz == 2) {
            if (wy % 6 == 0 &&
                (Hash3(wx, wy, wz, static_cast<uint32_t>(m_seed) + 0x5C0Eu) & 1u) == 0u)
                out.type = BlockType::Brazier;
            else
                out.type = ShellBlock(wx, wy, wz);
            return true;
        }

        // Open shaft.  The helical stair is gone: it never meshed cleanly
        // (floating treads, gaps through the landscape) and the player can
        // glide down.  The well is a plain air column from the surface to the
        // room floor, so there is nothing that can show a missing face.
        out.type = BlockType::Air;
        return true;
    }

    // Room dressing.  Every prop is outside the 3-wide central cross and the
    // stair footprint, so a room remains walkable from every doorway to the
    // shaft without breaking or placing a single block.
    bool SampleRoomDetails(const DungeonRoom& room, int wx, int wy, int wz,
                           DungeonSample& out) const {
        int dx = wx - room.centerX;
        int dz = wz - room.centerZ;
        int adx = std::abs(dx);
        int adz = std::abs(dz);

        if (adx > room.halfX || adz > room.halfZ) return false;
        if (wy < room.floorY - 1 || wy >= room.ceilY) return false;

        auto emit = [&](BlockType type) {
            out.active = true;
            out.type = type;
            return true;
        };

        // Floor finish.  Normally SampleRoom has already produced the slab
        // and this is unreachable, but it also makes the function safe to
        // call on its own.
        if (wy == room.floorY - 1) {
            if (std::abs(wx - room.shaftX) <= 1 && std::abs(wz - room.shaftZ) <= 1)
                return false;
            if (room.style == 3 && ((adx * 7 + adz * 3) & 3) == 0)
                return emit(BlockType::MossStone);
            if (room.style == 1 && (adx + adz) % 3 == 0)
                return emit(BlockType::MossyBrick);
            return false;
        }

        // Every interior cell must be resolved here now that SampleRoom only
        // builds the structural shell.  Props overwrite this default below.
        out.active = true;
        out.type = BlockType::Air;

        // A hanging lantern in the middle of the ceiling.  It is above head
        // height, so it lights the room without obstructing the central cross.
        if (wy == room.ceilY - 1 && adx == 0 && adz == 0)
            return emit(BlockType::Brazier);

        // The stairwell column stays clear.
        if (std::abs(wx - room.shaftX) <= 2 && std::abs(wz - room.shaftZ) <= 2)
            return true;

        // Nothing may occupy the central walking cross.
        const bool lane = (adx <= 1 || adz <= 1);
        if (lane) return true;

        // Corner chosen opposite the stair, so lava/crystal clusters can never
        // trap the player against the shaft.
        int cx = (room.shaftX > room.centerX) ? -1 : 1;
        int cz = (room.shaftZ > room.centerZ) ? -1 : 1;
        int cornerX = cx * (room.halfX - 2);
        int cornerZ = cz * (room.halfZ - 2);

        // ---- Ceiling beams (well above head height) -----------------------
        if (wy == room.ceilY - 1) {
            if (adx == room.halfX - 1 || adz == room.halfZ - 1)
                return emit(BlockType::DungeonBrick);
            if ((adx % 4 == 0 && adz <= room.halfZ - 1) ||
                (adz % 4 == 0 && adx <= room.halfX - 1))
                return emit(BlockType::DungeonBrick);
        }

        // ---- Four corner pillars ------------------------------------------
        if (adx == room.halfX - 1 && adz == room.halfZ - 1) {
            return emit(room.style == 3 ? BlockType::MossStone : BlockType::DungeonBrick);
        }

        // ---- Wall sconces --------------------------------------------------
        if (wy == room.floorY + 2) {
            if (adx == room.halfX - 1 && (adz == 3 || adz == -3))
                return emit(BlockType::Brazier);
            if (adz == room.halfZ - 1 && (adx == 3 || adx == -3))
                return emit(BlockType::Brazier);
        }

        switch (room.style) {
            case 1: // Crystal vault: glowing clusters in the safe corner.
                if (adx >= room.halfX - 2 && adz >= room.halfZ - 2 &&
                    dx * cx > 0 && dz * cz > 0) {
                    if (wy == room.floorY || wy == room.floorY + 1)
                        return emit(BlockType::GlowCrystal);
                }
                break;

            case 2: // Ember chamber: a corner lava pool.
                if (dx * cx > 0 && dz * cz > 0 &&
                    adx >= room.halfX - 3 && adz >= room.halfZ - 3) {
                    if (wy == room.floorY) return emit(BlockType::Lava);
                    if (wy == room.floorY + 1 && adx == room.halfX - 1 &&
                        adz == room.halfZ - 1)
                        return emit(BlockType::Brazier);
                }
                break;

            case 3: // Overgrown room: moss, mushrooms and damp stone.
                if (wy == room.floorY &&
                    adx >= room.halfX - 3 && adz >= room.halfZ - 3) {
                    return emit((Hash3(wx, wy, wz, 0x3C0FFEEu) & 1u)
                                    ? BlockType::MossCarpet
                                    : BlockType::GlowMushroom);
                }
                if (wy == room.floorY && dx == cornerX && dz == cornerZ)
                    return emit(BlockType::GlowMushroom);
                break;

            default: // Pillared hall: a pair of braziers flanking the corner.
                if (wy == room.floorY + 1 &&
                    adx == room.halfX - 2 && adz == room.halfZ - 2)
                    return emit(BlockType::GlowCrystal);
                break;
        }

        return true;
    }

    bool SampleRoom(const DungeonRoom& room, int wx, int wy, int wz,
                    DungeonSample& out) const {
        int adx = std::abs(wx - room.centerX);
        int adz = std::abs(wz - room.centerZ);

        // Solid one-block slab floor spanning the whole room cell.  Every
        // corridor connects at this exact level, so nothing floats or dips.
        if (wy == room.floorY - 1 && adx <= room.halfX + 1 && adz <= room.halfZ + 1) {
            uint32_t h = Hash3(wx, wy, wz, static_cast<uint32_t>(m_seed) + 0xF100u);
            out.active = true;
            out.type = (h & 3u) != 0u ? BlockType::Cobblestone : BlockType::MossyBrick;
            return true;
        }

        // Ceiling.
        if (wy == room.ceilY && adx <= room.halfX + 1 && adz <= room.halfZ + 1) {
            out.active = true;
            out.type = ShellBlock(wx, wy, wz);
            return true;
        }

        // Shaft access hole through the slab: the stair below carries on
        // upward through the surface entrance shaft.
        if (wy == room.floorY - 1 &&
            wx >= room.shaftX - 1 && wx <= room.shaftX + 1 &&
            wz >= room.shaftZ - 1 && wz <= room.shaftZ + 1) {
            out.active = true;
            out.type = BlockType::Air;
            return true;
        }

        // One extra open layer above the ceiling so corridors, which are
        // carved two layers higher than the room, always meet the interior.
        if (wy == room.ceilY + 1 && adx <= room.halfX && adz <= room.halfZ) {
            out.active = true;
            out.type = BlockType::Air;
            return true;
        }

        if (wy < room.floorY || wy > room.ceilY) return false;
        if (adx > room.halfX + 1 || adz > room.halfZ + 1) return false;

        // The open interior is resolved by SampleRoomDetails, which also
        // places props.  Returning false here is what lets those props exist.
        bool interior = adx <= room.halfX && adz <= room.halfZ;
        if (!interior) {
            out.active = true;
            // A contrasting lower course gives the room a readable base and
            // breaks up the flat brick wallpaper.
            if (wy <= room.floorY + 1) {
                uint32_t h = Hash3(wx, wy, wz, static_cast<uint32_t>(m_seed) + 0xB453u);
                out.type = (h & 1u) ? BlockType::Cobblestone : BlockType::MossyBrick;
            } else {
                out.type = ShellBlock(wx, wy, wz);
            }
            return true;
        }
        return false;
    }

    // One straight corridor segment (3 blocks wide, 4 high, flat slab floor).
    // `alongX` selects whether the corridor runs along world X or Z.  Both
    // rooms on either side of a cell boundary call this, so the two halves
    // meet seamlessly.
    //
    // Traversal rules: only walking, climbing and gliding exist, and nothing
    // can be broken, so a corridor must never be interrupted.  There are no
    // archways, doors, rubble or other obstacles anywhere in it.
    bool SampleCorridorSegment(const DungeonRoom& room, bool alongX,
                               int uMin, int uMax, int lateralCenter,
                               int wx, int wy, int wz, DungeonSample& out) const {
        // Fixed corridor height keeps the two halves consistent even when the
        // rooms have slightly different ceiling heights.
        const int corridorTop = room.floorY + 4;
        if (wy < room.floorY - 1 || wy > corridorTop) return false;

        int u = alongX ? wx : wz;
        int v = alongX ? wz : wx;
        if (u < uMin || u > uMax) return false;

        int lateral = std::abs(v - lateralCenter);
        if (lateral > 2) return false;

        out.active = true;
        if (wy == room.floorY - 1) {
            uint32_t h = Hash3(wx, wy, wz, static_cast<uint32_t>(m_seed) + 0xF100u);
            out.type = (h & 3u) != 0u ? BlockType::Cobblestone : BlockType::MossyBrick;
        } else if (lateral <= 1 && wy >= room.floorY && wy <= room.floorY + 3) {
            out.type = BlockType::Air;
        } else if (wy == room.floorY + 2 && lateral == 2 && (u % 9 == 0)) {
            out.type = BlockType::Brazier;
        } else {
            // Side walls and the ceiling above the open path.
            out.type = ShellBlock(wx, wy, wz);
        }
        return true;
    }

    bool SampleCorridor(const DungeonRoom& room, const ColumnContext& ctx,
                        int wx, int wy, int wz, DungeonSample& out) const {
        // Corridors are L-shaped: a straight run from the room wall to the
        // cell boundary, plus a shared connector at that boundary that spans
        // the offset between the two rooms' centre lines.  The old purely
        // axis-aligned halves missed each other whenever neighbouring rooms
        // had different centre offsets.
        const int eastBoundary  = (room.cellX + 1) * DUNGEON_CELL;
        const int westBoundary  = room.cellX * DUNGEON_CELL;
        const int southBoundary = (room.cellZ + 1) * DUNGEON_CELL;
        const int northBoundary = room.cellZ * DUNGEON_CELL;

        if (const DungeonRoom* east = FindRoom(ctx, room.cellX + 1, room.cellZ)) {
            if (east->floorY == room.floorY) {
                if (SampleCorridorSegment(room, true, room.centerX + room.halfX,
                                          eastBoundary, room.centerZ,
                                          wx, wy, wz, out))
                    return true;
                int z0 = (std::min)(room.centerZ, east->centerZ);
                int z1 = (std::max)(room.centerZ, east->centerZ);
                if (SampleCorridorSegment(room, false, z0, z1, eastBoundary,
                                          wx, wy, wz, out))
                    return true;
            }
        }
        if (const DungeonRoom* west = FindRoom(ctx, room.cellX - 1, room.cellZ)) {
            if (west->floorY == room.floorY) {
                if (SampleCorridorSegment(room, true, westBoundary,
                                          room.centerX - room.halfX, room.centerZ,
                                          wx, wy, wz, out))
                    return true;
                int z0 = (std::min)(room.centerZ, west->centerZ);
                int z1 = (std::max)(room.centerZ, west->centerZ);
                if (SampleCorridorSegment(room, false, z0, z1, westBoundary,
                                          wx, wy, wz, out))
                    return true;
            }
        }

        if (const DungeonRoom* south = FindRoom(ctx, room.cellX, room.cellZ + 1)) {
            if (south->floorY == room.floorY) {
                if (SampleCorridorSegment(room, false, room.centerZ + room.halfZ,
                                          southBoundary, room.centerX,
                                          wx, wy, wz, out))
                    return true;
                int x0 = (std::min)(room.centerX, south->centerX);
                int x1 = (std::max)(room.centerX, south->centerX);
                if (SampleCorridorSegment(room, true, x0, x1, southBoundary,
                                          wx, wy, wz, out))
                    return true;
            }
        }
        if (const DungeonRoom* north = FindRoom(ctx, room.cellX, room.cellZ - 1)) {
            if (north->floorY == room.floorY) {
                if (SampleCorridorSegment(room, false, northBoundary,
                                          room.centerZ - room.halfZ, room.centerX,
                                          wx, wy, wz, out))
                    return true;
                int x0 = (std::min)(room.centerX, north->centerX);
                int x1 = (std::max)(room.centerX, north->centerX);
                if (SampleCorridorSegment(room, true, x0, x1, northBoundary,
                                          wx, wy, wz, out))
                    return true;
            }
        }
        return false;
    }

    // -----------------------------------------------------------------------
    // Final block resolution
    // -----------------------------------------------------------------------
    BlockType GetBlockType(int wx, int wy, int wz, const ColumnContext& ctx) const {
        if (wy <= 0) return BlockType::Stone;   // bedrock
        if (wy >= 256) return BlockType::Air;

        const TerrainSample& ts = ctx.terrain;
        int maxY = static_cast<int>(std::clamp(ts.height, 1.0f, 255.0f));
        // Kept for the water pass below; unused when ENABLE_WATER is false.
        [[maybe_unused]] int maxWaterY =
            static_cast<int>(std::clamp(ts.waterHeight, 0.0f, 255.0f));

        // Dungeon samples must also cover the few layers above the terrain
        // surface.  Entrance wells cut through that band; checking dungeons
        // only under maxY let the water pass paint over an open shaft and
        // showed blue "windows" down inside a dungeon.
        if (wy <= maxY) {
            DungeonSample ds;
            if (SampleDungeon(wx, wy, wz, ctx, ds)) return ds.type;
        }

        if (wy <= maxY) {
            CaveHit hit = ProbeCave(static_cast<float>(wx), static_cast<float>(wy),
                                    static_cast<float>(wz), ctx.cave,
                                    ts.height, ts.riverFactor);
            if (hit == CaveHit::Air) {
                // Cave props are only evaluated on cave-floor cells, so they
                // read as growth and pools rather than floating clutter.
                BlockType prop = SampleCaveDecor(wx, wy, wz, ctx.cave, ts);
                return prop;
            }

            BlockType base = SurfaceBlock(wx, wy, wz, ts);
            if (hit == CaveHit::Crystal) return BlockType::GlowCrystal;
            return base;
        }

        if (ENABLE_WATER) {
        if (wy <= maxWaterY) {
            // Never float a water column over a cave breach.  The old pass
            // trusted the column height even when the top block had been
            // carved away, producing sheets of water in mid-air.
            CaveHit support = ProbeCave(static_cast<float>(wx),
                                        static_cast<float>(maxY),
                                        static_cast<float>(wz), ctx.cave,
                                        ts.height, ts.riverFactor);
            if (support == CaveHit::Air) return BlockType::Air;
            // Above the global baseline the column is a walkable blue block,
            // not swimmable fluid.
            return ts.solidWater ? BlockType::WaterSolid : BlockType::Water;
        }
        }

        // Trees are no longer voxel blocks either: they come from the
        // MagicaVoxel pack (see Foliage::Model_tree_*).

        // Ground cover is no longer voxel blocks: grass, flowers and plants
        // are real MagicaVoxel models placed by Chunk::GenerateTerrain (see
        // Foliage::PickSurfaceModel), so nothing is emitted above the
        // surface here.
        return BlockType::Air;
    }

    BlockType SurfaceBlock(int, int wy, int, const TerrainSample& ts) const {
        int maxY = static_cast<int>(std::clamp(ts.height, 1.0f, 255.0f));
        bool snow = ts.height >= 82.0f;
        bool wet = ENABLE_WATER &&
                   (ts.riverFactor > 0.10f || ts.height <= SEA_LEVEL + 1.5f);
        bool steep = ts.slope > 0.85f;
        int soil = steep ? 1 : 3;

        if (wy == maxY) {
            if (snow) return BlockType::Snow;
            if (ts.height < 30.0f) return BlockType::Gravel;
            if (wet) return steep ? BlockType::Gravel : BlockType::Sand;
            if (steep || ts.height > 76.0f) return BlockType::Stone;
            return BlockType::Grass;
        }

        if (wy >= maxY - soil) {
            if (snow) return BlockType::Stone;
            if (wet) return steep ? BlockType::Gravel : BlockType::Sand;
            if (steep) return BlockType::Stone;
            return BlockType::Dirt;
        }

        if (ts.riverFactor > 0.55f && wy > maxY - 6) return BlockType::Gravel;
        if (wy < 26) return BlockType::DeepStone;
        return BlockType::Stone;
    }

    BlockType GetVoxelAt(int wx, int wy, int wz) const {
        ColumnContext ctx = GetColumnContext(static_cast<float>(wx), static_cast<float>(wz));
        return GetBlockType(wx, wy, wz, ctx);
    }

    // Terrain height including surface entrance shafts, so the renderer knows
    // the player is "underground" while descending a shaft.
    float GetSurfaceHeight(float wx, float wz, float& outRiverFactor) const {
        TerrainSample sample = GetTerrainSample(wx, wz);
        outRiverFactor = sample.riverFactor;
        // Always use the real terrain surface.  Returning the dungeon ceiling
        // while inside an entrance made the game think the player was outside,
        // producing bright sky fog and the "floating dungeon" look deep
        // underground.
        return sample.height;
    }

    float GetTerrainHeight(float wx, float wz, float& outRiverFactor) const {
        TerrainSample sample = GetTerrainSample(wx, wz);
        outRiverFactor = sample.riverFactor;
        return sample.height;
    }
};
