#pragma once

// Procedural foliage models.
//
// Trees, bushes, grass, flowers, plants, corn and rocks are synthesised from a
// fixed seed at startup instead of being baked from a MagicaVoxel pack.  The
// output is exactly the same data the mesher has always consumed: a dense
// voxel grid of palette indices plus a compact palette.  Everything that
// places, scales, shades or meshes a model is unchanged by the switch.
//
// The library is deterministic (same build -> same models), immutable once
// built, and safe to read from chunk worker threads.

#include <cstdint>
#include <vector>

namespace Foliage {

enum class Kind : uint8_t {
    TreeSmall = 0,
    TreeMedium,
    TreeLarge,
    TreeXL,
    Pine,
    PineTall,
    PineSpiral,
    Birch,
    Willow,
    Stump,
    Bush,
    Grass,
    Bloom,
    Flower,
    Plant,
    Rock,
    Count
};

// Index into the generated model library.  kNoModel is the "no decoration"
// sentinel used by the placement pickers.
using Model = uint16_t;
inline constexpr Model kNoModel = 0xFFFF;

struct ModelInfo {
    const char*          name = "";
    Kind                 kind = Kind::Grass;
    uint8_t              sizeX = 0;
    uint8_t              sizeY = 0;
    uint8_t              sizeZ = 0;
    std::vector<uint32_t> palette;   // 0xAABBGGRR, 1 entry per index
    std::vector<uint8_t>  voxels;    // x + sizeX * (z + sizeZ * y), 0 = empty
};

// Builds the library once (thread-safe); subsequent calls are free.
void Initialize();

const std::vector<ModelInfo>& Models();
const ModelInfo&              ModelAt(Model model);
int                           ModelCount();

// Generated variants for one kind, and a deterministic pick from a hash.
int   VariantCount(Kind kind);
Model Variant(Kind kind, int index);
Model PickVariant(Kind kind, uint32_t hash);

bool IsTree(Model model);
bool IsRock(Model model);
// Trunks, bushes and rocks block block-placement ray-casts.  Trees count as
// solid through their whole trunk column; ground cover never does.
bool IsSolidProp(Model model);

} // namespace Foliage
