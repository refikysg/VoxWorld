#pragma once

// Runtime side of the MagicaVoxel foliage pack.
//
// The models themselves are baked into FoliageAssets.h by
// tools/bake_foliage.py.  This header declares the small helpers the world
// generators and renderer share: model ids, footprint sizing, and a function
// that turns a model into engine vertices.

#include "FoliageAssets.h"
#include "Renderer.h"

#include <vector>

namespace Foliage {

// Axis-aligned model rotation, in 90 degree steps (voxel art stays on the
// grid, so arbitrary angles would break the blocky look).
struct Placement {
    Model    model  = Model_Count;
    int      x = 0;          // world block of the model's minimum corner
    int      y = 0;          // bottom of the model
    int      z = 0;
    uint8_t  yaw    = 0;     // 0..3, each step = 90 degrees about +Y
    float    tint   = 1.0f;  // brightness multiplier (autumn etc.)
};

// A decoration placed by the chunk generator.  Also used as the per-chunk
// list type, hence the alias below.
using FoliagePlacement = Placement;

// Footprint of a model after rotation, in world blocks.
void GetFootprint(Model model, uint8_t yaw, int& outX, int& outZ, int& outY);

// Picks the decoration for a surface column, or Model_Count for none.
// Deterministic from the world position, so chunks agree at their seams.
Model PickSurfaceModel(int wx, int wz, float riverFactor, float height,
                       uint8_t& outYaw, float& outTint);

// Trees stand on their own lattice (one per TR E_CELL blocks), independent of
// the ground-cover scatter, or the meadow density would decide the forest.
inline constexpr int TREE_CELL = 12;   // blocks per tree cell

// Picks the tree for a lattice cell, or Model_Count for an open meadow cell.
Model PickTreeModel(int cellX, int cellZ, float riverFactor, float height,
                    uint8_t& outYaw);

// Render detail level.  Ground cover is authored on a 7x7 voxel grid, which
// is as tall as a player next to a 1-block landscape: it must be shrunk.
// Far chunks also skip small props entirely and can use coarse models.
enum class Detail : uint8_t {
    Near,   // full geometry, ~0.35 scale
    Far,    // coarse small models, coarse scale
};

// Voxel size (world units per source voxel) for a model at a given detail.
float VoxelScale(Model model, Detail detail);

// Rocks are the only props that may sit on sand or gravel.  Grass, flowers,
// plants and bushes need soil, so they are restricted to grass.
bool IsRockModel(Model model);

// True if this model is big enough to be worth drawing at Far detail.
bool DrawsAtFarDetail(Model model);

// Appends a model's geometry to the vertex/index lists at a world position.
// `voxelSize` scales the source voxels (1.0 = one block per voxel).
void AppendModel(Placement const& placement,
                 float voxelSize,
                 float skylight,
                 std::vector<Vertex>& vertices,
                 std::vector<uint32_t>& indices);

} // namespace Foliage
