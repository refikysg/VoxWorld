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
    Sand,
    Water,
    Snow
};

struct WorldNoise {
    FastNoiseLite baseHeightNoise;
    FastNoiseLite mountainNoise;
    FastNoiseLite riverNoise;
    FastNoiseLite riverWarp;

    // Cave 3D noise channels (Minecraft-style 3D noodle tunnels)
    FastNoiseLite caveNoise1;
    FastNoiseLite caveNoise2;
    FastNoiseLite caveMaskNoise;
    FastNoiseLite caveEntranceNoise;

    static constexpr int   SEA_LEVEL   = 46;
    static constexpr float BASE_HEIGHT = 54.0f;

    void Initialize(int seed = 1337) {
        // 1. Plains / Rolling Hills: gentle, broad landscape for Cube World feel
        baseHeightNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        baseHeightNoise.SetFrequency(0.0030f);
        baseHeightNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
        baseHeightNoise.SetFractalOctaves(4);
        baseHeightNoise.SetFractalLacunarity(2.0f);
        baseHeightNoise.SetFractalGain(0.40f);
        baseHeightNoise.SetSeed(seed);

        // 2. Mountain mask: smooth plateaus and rounded ridges
        mountainNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        mountainNoise.SetFrequency(0.0016f);
        mountainNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
        mountainNoise.SetFractalOctaves(3);
        mountainNoise.SetFractalGain(0.40f);
        mountainNoise.SetSeed(seed + 101);

        // 3. Rivers: winding river networks with gentle domain warp
        riverNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        riverNoise.SetFrequency(0.0024f);
        riverNoise.SetFractalType(FastNoiseLite::FractalType_None);
        riverNoise.SetSeed(seed + 202);

        riverWarp.SetDomainWarpType(FastNoiseLite::DomainWarpType_OpenSimplex2);
        riverWarp.SetFrequency(0.004f);
        riverWarp.SetDomainWarpAmp(25.0f);
        riverWarp.SetSeed(seed + 250);

        // 4. Caves: Minecraft-style 3D noodle worm tunnels
        // Stretched in Y so tunnels have gentle, climbable slopes/steps
        caveNoise1.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        caveNoise1.SetFrequency(0.010f);
        caveNoise1.SetFractalType(FastNoiseLite::FractalType_FBm);
        caveNoise1.SetFractalOctaves(2);
        caveNoise1.SetSeed(seed + 301);

        caveNoise2.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        caveNoise2.SetFrequency(0.010f);
        caveNoise2.SetFractalType(FastNoiseLite::FractalType_FBm);
        caveNoise2.SetFractalOctaves(2);
        caveNoise2.SetSeed(seed + 302);

        // Mask creates localized cave systems rather than swiss cheese everywhere
        caveMaskNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        caveMaskNoise.SetFrequency(0.0035f);
        caveMaskNoise.SetSeed(seed + 303);

        // Entrance noise: creates 1 to 3 distinct surface entrance breaches per cave network
        caveEntranceNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        caveEntranceNoise.SetFrequency(0.0065f);
        caveEntranceNoise.SetSeed(seed + 304);
    }

    struct TerrainSample {
        float height;      // Solid ground height (maxY)
        float waterHeight; // Water surface height (if > height, there is water)
        float riverFactor; // 0 to 1 river intensity
    };

    TerrainSample GetTerrainSample(float wx, float wz) const {
        // Base plains: gentle rolling undulations
        float base = baseHeightNoise.GetNoise(wx, wz);
        float plains = base * 14.0f;

        // Mountain ridges: smooth quadratic rise on top of plains
        float mtn = mountainNoise.GetNoise(wx, wz);
        float mountain = 0.0f;
        if (mtn > 0.05f) {
            float t = (mtn - 0.05f) / 0.95f;
            float smoothMtn = t * t * (3.0f - 2.0f * t);
            mountain = smoothMtn * 38.0f;
        }

        float rawHeight = BASE_HEIGHT + plains + mountain;

        // Terrain smoothing: Cube World-style rounded terraced layers
        constexpr float STEP_HEIGHT = 2.0f;
        float stepNorm = rawHeight / STEP_HEIGHT;
        float stepBase = std::floor(stepNorm);
        float stepFrac = stepNorm - stepBase;
        float stepSmooth = stepFrac * stepFrac * stepFrac * (stepFrac * (stepFrac * 6.0f - 15.0f) + 10.0f);
        float originalHeight = (stepBase + stepSmooth) * STEP_HEIGHT;

        float height = originalHeight;
        float waterHeight = static_cast<float>(SEA_LEVEL);
        float riverFactor = 0.0f;

        // Rivers: carve gently into the surface of whatever terrain is there
        // Rivers flow from above and carve only a shallow bed (no massive cliffs/canyons)
        float rwx = wx + 1500.0f;
        float rwz = wz + 1500.0f;
        riverWarp.DomainWarp(rwx, rwz);

        float r = std::abs(riverNoise.GetNoise(rwx, rwz));

        constexpr float RIVER_WIDTH     = 0.034f;
        constexpr float MAX_CARVE_DEPTH = 2.4f; // Shallow carving: ~2.4 blocks deep

        if (r < RIVER_WIDTH) {
            float t = r / RIVER_WIDTH; // 0 at center, 1 at edge
            // Veloren Hermite cross-section: smooth C1-continuous transition at riverbanks
            float profile = 1.0f - (t * t * (3.0f - 2.0f * t));

            // Carve shallow bed into local terrain elevation
            float carveDepth = profile * MAX_CARVE_DEPTH;
            height = originalHeight - carveDepth;

            // Water surface level rests just ~0.35 blocks below the surrounding terrain surface
            float localRiverWater = originalHeight - 0.35f;

            // In Minecraft & Cube World, water completely fills all carved areas below the water line
            if (localRiverWater > height) {
                waterHeight = (std::max)(waterHeight, localRiverWater);
            }
            riverFactor = profile;
        }

        return { height, waterHeight, riverFactor };
    }

    float GetTerrainHeight(float wx, float wz, float& outRiverFactor) const {
        TerrainSample sample = GetTerrainSample(wx, wz);
        outRiverFactor = sample.riverFactor;
        return sample.height;
    }

    // Caves: Minecraft-style 3D noodle caves with natural climbable steps
    // Rare discrete cave systems with 1 to 2 surface entrance breaches per network
    bool IsCave(float wx, float wy, float wz, float terrainHeight, float riverFactor = 0.0f) const {
        if (wy <= 1.0f) return false; // Bedrock protection

        // Never puncture the ground beneath a river channel
        if (riverFactor > 0.05f && wy >= terrainHeight - 6.0f) {
            return false;
        }

        // Depth control: do not allow caves to plunge into an inescapable abyss
        // Caves stay within climbable range (at most ~16 blocks below local terrain, and well above sea level base)
        float minCaveY = (std::max)(static_cast<float>(SEA_LEVEL - 6), terrainHeight - 16.0f);
        if (wy < minCaveY) {
            return false;
        }

        // Discrete cave clusters across the world - made much rarer (cluster threshold 0.50f)
        float cluster = caveMaskNoise.GetNoise(wx, wz);
        if (cluster < 0.50f) {
            return false;
        }

        // 3D Noodle worm tunnel: intersection of two 3D noise fields
        // Stretched in Y (wy * 1.6f) so tunnels slope gently with natural 1-block steps
        float c1 = caveNoise1.GetNoise(wx, wy * 1.6f, wz);
        float c2 = caveNoise2.GetNoise(wx, wy * 1.6f, wz);
        float tunnelDist = c1 * c1 + c2 * c2;

        constexpr float CAVE_RADIUS_SQ = 0.018f;
        if (tunnelDist >= CAVE_RADIUS_SQ) {
            return false;
        }

        // Subterranean body: always hollow when below the surface
        if (wy < terrainHeight - 4.0f) {
            return true;
        }

        // Surface Entrances:
        // Controls random entrance points (1 to 2 per cluster) that reach outside to the surface
        float ent = caveEntranceNoise.GetNoise(wx, wz);
        if (ent > 0.35f) {
            // Tunnel naturally breaches out into the open hillside / surface
            if (wy <= terrainHeight + 1.0f) {
                return true;
            }
        }

        return false;
    }

    BlockType GetVoxelAt(int wx, int wy, int wz) const {
        if (wy <= 0) return BlockType::Stone; // Bedrock
        if (wy >= 256) return BlockType::Air;

        TerrainSample sample = GetTerrainSample(static_cast<float>(wx), static_cast<float>(wz));
        int maxY = static_cast<int>(std::clamp(sample.height, 1.0f, 255.0f));
        int maxWaterY = static_cast<int>(std::clamp(sample.waterHeight, 0.0f, 255.0f));

        if (wy <= maxY) {
            // Check for cave opening or stepped passageway
            if (IsCave(static_cast<float>(wx), static_cast<float>(wy), static_cast<float>(wz), sample.height, sample.riverFactor)) {
                return BlockType::Air;
            }

            // Surface block types
            if (wy == maxY) {
                if (wy >= 74) {
                    return BlockType::Snow;
                } else if (wy <= SEA_LEVEL + 1 || sample.riverFactor > 0.15f) {
                    return BlockType::Sand;
                }
                return BlockType::Grass;
            } else if (wy >= maxY - 3) {
                if (wy >= 74) {
                    return BlockType::Stone;
                } else if (wy <= SEA_LEVEL || sample.riverFactor > 0.15f) {
                    return BlockType::Sand;
                }
                return BlockType::Dirt;
            } else {
                return BlockType::Stone;
            }
        }

        // Above ground: water in rivers/lakes
        if (wy <= maxWaterY) {
            return BlockType::Water;
        }

        return BlockType::Air;
    }
};

