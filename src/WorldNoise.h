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
    Water
};

struct WorldNoise {
    FastNoiseLite baseHeightNoise;
    FastNoiseLite mountainNoise;
    FastNoiseLite riverNoise;
    FastNoiseLite caveNoise1;
    FastNoiseLite caveNoise2;
    FastNoiseLite caveMaskNoise;

    static constexpr int   SEA_LEVEL   = 46;
    static constexpr float BASE_HEIGHT = 54.0f;

    void Initialize(int seed = 1337) {
        // 1. Plains / Rolling Hills: gentle, broad landscape for Cube World feel
        baseHeightNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        baseHeightNoise.SetFrequency(0.0035f);
        baseHeightNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
        baseHeightNoise.SetFractalOctaves(4);
        baseHeightNoise.SetFractalLacunarity(2.0f);
        baseHeightNoise.SetFractalGain(0.45f);
        baseHeightNoise.SetSeed(seed);

        // 2. Mountain mask: sparse plateaus and hills, leaving wide open plains
        mountainNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        mountainNoise.SetFrequency(0.0018f);
        mountainNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
        mountainNoise.SetFractalOctaves(3);
        mountainNoise.SetSeed(seed + 101);

        // 3. Rivers: winding river networks
        riverNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        riverNoise.SetFrequency(0.0028f);
        riverNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
        riverNoise.SetFractalOctaves(2);
        riverNoise.SetSeed(seed + 202);

        // 4. Cave noise 1 & 2: 3D worm/noodle tunnels (longer, bigger caves)
        caveNoise1.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        caveNoise1.SetFrequency(0.009f);
        caveNoise1.SetFractalType(FastNoiseLite::FractalType_FBm);
        caveNoise1.SetFractalOctaves(2);
        caveNoise1.SetSeed(seed + 303);

        caveNoise2.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        caveNoise2.SetFrequency(0.009f);
        caveNoise2.SetFractalType(FastNoiseLite::FractalType_FBm);
        caveNoise2.SetFractalOctaves(2);
        caveNoise2.SetSeed(seed + 404);

        // 5. Cave mask: ensures fewer caves (sparse networks rather than everywhere)
        caveMaskNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        caveMaskNoise.SetFrequency(0.0022f);
        caveMaskNoise.SetSeed(seed + 505);
    }

    struct TerrainSample {
        float height;      // Solid ground height (maxY)
        float waterHeight; // Water surface height (if > height, there is water)
        float riverFactor; // 0 to 1 river intensity
    };

    TerrainSample GetTerrainSample(float wx, float wz) const {
        // Base plains
        float base = baseHeightNoise.GetNoise(wx, wz);
        // Softly flatten plains around the center for wide grassy fields
        float plains = base * 12.0f;
        if (std::abs(base) < 0.45f) {
            plains = base * 5.0f;
        }

        // Mountains: only rise where mountain mask is high
        float mtn = mountainNoise.GetNoise(wx, wz);
        float mountain = 0.0f;
        if (mtn > 0.08f) {
            float t = (mtn - 0.08f) / 0.92f;
            mountain = t * t * 42.0f;
        }

        float originalHeight = BASE_HEIGHT + plains + mountain;
        float height = originalHeight;
        float waterHeight = static_cast<float>(SEA_LEVEL);
        float riverFactor = 0.0f;

        // Rivers: carve shallow river channels into whatever terrain elevation is present (Cube World style)
        // Offset coordinates so rivers don't start/center at (0, 0)
        float r = std::abs(riverNoise.GetNoise(wx + 1500.0f, wz + 1500.0f));

        constexpr float RIVER_VALLEY_WIDTH = 0.045f;
        constexpr float RIVER_BED_WIDTH    = 0.016f;
        constexpr float MAX_RIVER_CARVE    = 4.0f; // River carves at most 4 blocks into the local terrain

        if (r < RIVER_VALLEY_WIDTH) {
            float t = r / RIVER_VALLEY_WIDTH;
            float smoothT = t * t * (3.0f - 2.0f * t);

            // Carve down by a few blocks relative to local ground height
            float carveDepth = (1.0f - smoothT) * MAX_RIVER_CARVE;
            height = originalHeight - carveDepth;

            if (r < RIVER_BED_WIDTH) {
                riverFactor = 1.0f - (r / RIVER_BED_WIDTH);
                // River water sits inside the carved trench up to 1-2 blocks depth
                float riverWater = (originalHeight - 1.5f);
                waterHeight = (std::max)(waterHeight, riverWater);
            }
        }

        return { height, waterHeight, riverFactor };
    }

    float GetTerrainHeight(float wx, float wz, float& outRiverFactor) const {
        TerrainSample sample = GetTerrainSample(wx, wz);
        outRiverFactor = sample.riverFactor;
        return sample.height;
    }

    bool IsCave(float wx, float wy, float wz, float terrainHeight) const {
        if (wy <= 1.0f) return false; // Bedrock protection

        // Sparser caves: mask check
        float mask = caveMaskNoise.GetNoise(wx, wz);
        if (mask < -0.05f) return false;

        // 3D Noodle / worm cave: intersection of two 3D noise fields creates long tubes
        float c1 = caveNoise1.GetNoise(wx, wy * 1.25f, wz);
        float c2 = caveNoise2.GetNoise(wx, wy * 1.25f, wz);
        float tunnelDist = c1 * c1 + c2 * c2;

        // Bigger cave radius
        constexpr float CAVE_RADIUS_SQ = 0.028f;
        if (tunnelDist >= CAVE_RADIUS_SQ) {
            return false;
        }

        // Subterranean body: always hollow when well below the surface
        if (wy < terrainHeight - 5.0f) {
            return true;
        }

        // Ground / Above Entrance & Exit:
        // Allow the cave to breach the surface above sea level, based on entrance noise
        // This gives natural cave entrances/exits to walk in from the plains/hills
        if (terrainHeight > static_cast<float>(SEA_LEVEL + 2)) {
            float entranceNoise = caveNoise1.GetNoise(wx * 1.5f, 50.0f, wz * 1.5f);
            if (entranceNoise > 0.02f) {
                if (wy <= terrainHeight + 1.0f) {
                    return true;
                }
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
            // Check for cave
            if (IsCave(static_cast<float>(wx), static_cast<float>(wy), static_cast<float>(wz), sample.height)) {
                return BlockType::Air;
            }

            // Surface block types
            if (wy == maxY) {
                if (wy <= SEA_LEVEL + 1 || sample.riverFactor > 0.0f) {
                    return BlockType::Sand;
                }
                return BlockType::Grass;
            } else if (wy >= maxY - 3) {
                if (wy <= SEA_LEVEL || sample.riverFactor > 0.0f) {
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

