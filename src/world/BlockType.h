#pragma once

#include <cstdint>

// Block types produced by the terrain generator.  Trees, plants and other
// props are MagicaVoxel models (see Foliage), not blocks, so this list stays
// small on purpose: every entry here is a solid, opaque cube.
enum class BlockType : uint8_t {
    Air = 0,
    Grass,
    Dirt,
    Stone,
    DeepStone,
    Gravel,
    Snow,
};
