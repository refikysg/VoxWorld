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
    GlowCrystal,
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

// Small decorative blocks that occupy an otherwise empty voxel but are drawn
// as inset props.  They must never occlude neighbouring faces or ambient
// occlusion, otherwise caves and forest floors develop holes.
inline bool IsDecoration(BlockType type) {
    return type == BlockType::GlowCrystal ||
           type == BlockType::GlowMushroom || type == BlockType::MossCarpet ||
           type == BlockType::Flower || type == BlockType::GrassTuft;
}

inline bool IsEmissiveBlock(BlockType type) {
    return type == BlockType::Lava || type == BlockType::GlowCrystal ||
           type == BlockType::GlowMushroom;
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
//   3. A deep, multi-level cave system with underground biomes.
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
    // Caves are off: the underground is solid rock and no cave mouths are cut
    // into the surface.  The system remains intact below and returns
    // immediately while this is false.
    static inline bool  ENABLE_CAVES     = false;
    static constexpr float TERRACE_STEP = 1.0f;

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

    struct ColumnContext {
        TerrainSample terrain;
        CaveColumn    cave;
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
        ctx.cave = GetCaveColumn(static_cast<float>(ix) + 0.5f,
                                 static_cast<float>(iz) + 0.5f);
        return ctx;
    }

    // Exact memo of the last K complete terrain samples.  Chunk meshing keeps
    // asking for the same columns (neighbour ring and AO corners), so
    // repeating the river evaluation is a large part of building a mesh.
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

    // Terrain height at a world column, used by the renderer to decide whether
    // the player is underground.
    float GetSurfaceHeight(float wx, float wz, float& outRiverFactor) const {
        TerrainSample sample = GetTerrainSample(wx, wz);
        outRiverFactor = sample.riverFactor;
        return sample.height;
    }

    float GetTerrainHeight(float wx, float wz, float& outRiverFactor) const {
        TerrainSample sample = GetTerrainSample(wx, wz);
        outRiverFactor = sample.riverFactor;
        return sample.height;
    }
};
