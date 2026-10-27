#pragma once

#include "BlockType.h"
#include "TerrainGenerator.h"

#include <DirectXMath.h>

// Colour palette for the block grid.
//
// The surface does not switch texture at a biome edge: the ground colour drifts
// from grass into stone into snow.  The block TYPE still changes at a
// threshold (physics, texture slice), but the COLOUR is a smooth blend of the
// neighbouring palettes, which removes hard diagonal seams.
namespace BlockPalette {

// Per-block colour, including the deterministic noise that keeps large flat
// voxel surfaces from looking like plastic.
DirectX::XMFLOAT3 Color(BlockType type, int wx, int wy, int wz);

// Colour of the top block of a column, mixing grass / stone / snow by weight
// from the terrain sample.
DirectX::XMFLOAT3 BlendedSurfaceColor(int wx, int wz,
                                      const TerrainGenerator::TerrainSample& ts);

} // namespace BlockPalette
