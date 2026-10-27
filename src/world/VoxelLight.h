#pragma once

// ---------------------------------------------------------------------------
// Voxel light core
//
// Two independent 4-bit channels, 0..15, exactly like the classic block-game
// model:
//
//   * block light comes from light-emitting blocks and loses one level per
//     step through air;
//   * sky light comes from the open sky, also loses one level per step
//     sideways/down, but a full-strength (15) shaft keeps its level when it
//     travels straight down, so open sky reaches the ground unchanged.
//
// Both channels flood-fill through air only; every non-air block is opaque.
// The renderer combines them as `max(block, sky * timeOfDay)`, which is what
// makes a torch bright in a dark cave at midnight and a roofed room dark by
// day.
//
// The flood fill operates on a Volume: a rectangular block grid plus the two
// light planes.  Production (`Chunk::ComputeLight`) builds one covering the
// chunk and the halo that can still reach it; the QA tool builds small
// synthetic volumes to test the rules directly.
// ---------------------------------------------------------------------------

#include "BlockType.h"

#include <cstdint>
#include <vector>

namespace VoxelLight {

inline constexpr int kMaxLevel = 15;

inline constexpr int kTorchEmission     = 14;  // torch: 14-block radius
inline constexpr int kGlowstoneEmission = 15;  // glowstone: fills the range

// One byte holds both channels: high nibble = sky, low nibble = block.
constexpr uint8_t Pack(int sky, int block) {
    return static_cast<uint8_t>(((sky & 0x0F) << 4) | (block & 0x0F));
}
constexpr int SkyLevel(uint8_t packed)   { return (packed >> 4) & 0x0F; }
constexpr int BlockLevel(uint8_t packed) { return packed & 0x0F; }

constexpr bool IsOpaque(BlockType type) { return type != BlockType::Air; }

// Light level this block emits, or 0 for a non-emitter.  Emitters are still
// opaque: their light starts in their own cell and steps out into the air.
constexpr int Emission(BlockType type) {
    switch (type) {
        case BlockType::Torch:     return kTorchEmission;
        case BlockType::Glowstone: return kGlowstoneEmission;
        default:                   return 0;
    }
}

// A rectangular block grid with one byte per light channel while the flood
// fill runs.  Coordinates are local (0 <= x < sizeX, etc.).
struct Volume {
    int minX = 0;   // world coordinate of local (0,0,0)
    int minZ = 0;
    int sizeX = 0;
    int sizeY = 0;
    int sizeZ = 0;

    std::vector<uint8_t> blocks;  // BlockType per cell
    std::vector<uint8_t> sky;     // 0..15
    std::vector<uint8_t> block;   // 0..15

    void Resize(int sx, int sy, int sz) {
        sizeX = sx;
        sizeY = sy;
        sizeZ = sz;
        const size_t n = static_cast<size_t>(sx) * sy * sz;
        blocks.assign(n, static_cast<uint8_t>(BlockType::Air));
        sky.assign(n, uint8_t{0});
        block.assign(n, uint8_t{0});
    }

    bool InBounds(int x, int y, int z) const {
        return x >= 0 && y >= 0 && z >= 0 &&
               x < sizeX && y < sizeY && z < sizeZ;
    }

    int Index(int x, int y, int z) const {
        return (y * sizeZ + z) * sizeX + x;
    }

    BlockType BlockTypeAt(int x, int y, int z) const {
        return static_cast<BlockType>(blocks[static_cast<size_t>(Index(x, y, z))]);
    }
};

// Fills `sky` and `block` from `blocks`.  Pure function of the block grid:
// callers may reuse a Volume as long as the blocks are rewritten.
void Compute(Volume& volume);

} // namespace VoxelLight
