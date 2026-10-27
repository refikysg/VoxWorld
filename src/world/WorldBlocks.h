#pragma once

// World-space block overrides.
//
// Generation is still a pure function of position, but a placed or broken
// block must persist and must be visible to every later light/mesh pass.  The
// edit map is the small overlay that carries those changes: chunk generation
// applies it on load, the mesher consults it for neighbour cells, and the
// light volume consults it for blocks outside the chunk.
//
// The map is immutable once published (WorldManager swaps in a new copy), so
// worker threads can hold a shared_ptr snapshot without locking.

#include "BlockType.h"

#include <cstddef>
#include <cstdint>
#include <unordered_map>

struct BlockPos {
    int x = 0;
    int y = 0;
    int z = 0;

    bool operator==(const BlockPos& other) const {
        return x == other.x && y == other.y && z == other.z;
    }
};

struct BlockPosHash {
    size_t operator()(const BlockPos& p) const {
        // Mix the three coordinates; the world is effectively unbounded, so a
        // plain shift-or would collide on large x/z.
        uint64_t h = static_cast<uint64_t>(static_cast<uint32_t>(p.x)) << 42;
        h ^= static_cast<uint64_t>(static_cast<uint16_t>(p.y)) << 21;
        h ^= static_cast<uint64_t>(static_cast<uint32_t>(p.z));
        h ^= h >> 33;
        h *= 0xff51afd7ed558ccdull;
        h ^= h >> 33;
        return static_cast<size_t>(h);
    }
};

using EditMap = std::unordered_map<BlockPos, BlockType, BlockPosHash>;

inline const BlockType* FindEdit(const EditMap* edits, int x, int y, int z) {
    if (!edits) return nullptr;
    auto it = edits->find(BlockPos{x, y, z});
    return it == edits->end() ? nullptr : &it->second;
}
