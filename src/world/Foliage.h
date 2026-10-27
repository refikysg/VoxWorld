#pragma once

// Runtime side of the procedural foliage library.
//
// Models are generated deterministically at startup (see FoliageModels.h) and
// shared read-only by the chunk workers.  This header declares the placement
// helpers and the function that turns one model into engine vertices.

#include "FoliageModels.h"
#include "Renderer.h"

#include <vector>

namespace Foliage {

// Axis-aligned model rotation, in 90 degree steps (voxel art stays on the
// grid, so arbitrary angles would break the blocky look).
struct Placement {
    Model    model  = kNoModel;
    int      x = 0;          // world block of the model's minimum corner
    int      y = 0;          // bottom of the model
    int      z = 0;
    uint8_t  yaw    = 0;     // 0..3, each step = 90 degrees about +Y
    float    tint   = 1.0f;  // brightness multiplier (autumn etc.)
};

// Footprint of a model after rotation, in world blocks.
void GetFootprint(Model model, uint8_t yaw, int& outX, int& outZ, int& outY);

// Picks the decoration for a surface column, or kNoModel for none.
// Deterministic from the world position, so chunks agree at their seams.
Model PickSurfaceModel(int wx, int wz, float height,
                       uint8_t& outYaw, float& outTint);

// Trees stand on their own lattice (one per TREE_CELL blocks), independent of
// the ground-cover scatter, or the meadow density would decide the forest.
inline constexpr int TREE_CELL = 12;   // blocks per tree cell

// Picks the tree for a lattice cell, or kNoModel for an open meadow cell.
Model PickTreeModel(int cellX, int cellZ, float height,
                    uint8_t& outYaw);

// Render detail level.  Ground cover is authored on a 7x7 voxel grid, which
// is as tall as a player next to a 1-block landscape: it must be shrunk.
// Far chunks also skip small props entirely.
enum class Detail : uint8_t {
    Near,   // full geometry
    Far,    // small props dropped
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
// The two light values come from the voxel channels at the model's base.
void AppendModel(Placement const& placement,
                 float voxelSize,
                 float skyLight,
                 float blockLight,
                 std::vector<Vertex>& vertices,
                 std::vector<uint32_t>& indices);

} // namespace Foliage
