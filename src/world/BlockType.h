#pragma once

#include <cstdint>

// Block types in the world.  Trees, plants and other props are MagicaVoxel
// models (see Foliage), not blocks, so this list stays small on purpose:
// every entry here is a solid, opaque cube.
//
// Torch and Glowstone are the light emitters.  They are not produced by the
// terrain generator; they exist so the block-light channel can be used (and
// are placed at runtime, see WorldManager::PlaceBlock).
enum class BlockType : uint8_t {
    Air = 0,
    Grass,
    Dirt,
    Stone,
    DeepStone,
    Gravel,
    Snow,
    Torch,       // emits light level 14
    Glowstone,   // emits light level 15
};
