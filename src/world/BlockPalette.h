#pragma once

// Block colour palette.
//
// A palette is plain data so the same code can drive several art styles.  The
// active one is a global that the console switches at runtime; chunks record
// the palette version they were built with, so a switch only remeshes the
// chunks that are actually visible instead of the whole world at once.
//
// The surface does not switch texture at a biome edge: the ground colour drifts
// from grass into stone into snow.  The block TYPE still changes at a
// threshold (physics, texture slice), but the COLOUR is a smooth blend of the
// neighbouring palettes, which removes hard diagonal seams.

#include "BlockType.h"
#include "TerrainGenerator.h"

#include <DirectXMath.h>
#include <cstdint>

struct Palette {
    // Grass climate ramp: tall forest green, lush meadow, dry savanna gold.
    DirectX::XMFLOAT3 grassDeep;
    DirectX::XMFLOAT3 grassLush;
    DirectX::XMFLOAT3 grassDry;

    DirectX::XMFLOAT3 dirt;
    DirectX::XMFLOAT3 stoneCool;
    DirectX::XMFLOAT3 stoneWarm;
    DirectX::XMFLOAT3 deepStone;
    DirectX::XMFLOAT3 gravel;
    DirectX::XMFLOAT3 snow;
    DirectX::XMFLOAT3 torch;
    DirectX::XMFLOAT3 glowstone;

    // Per-block noise strength: 0 = flat graphic colour, 1 = default speckle.
    float noiseScale = 1.0f;
};

namespace BlockPalette {

// Per-block colour, including the deterministic noise that keeps large flat
// voxel surfaces from looking like plastic.
DirectX::XMFLOAT3 Color(BlockType type, int wx, int wy, int wz);
DirectX::XMFLOAT3 Color(const Palette& palette, BlockType type,
                        int wx, int wy, int wz);

// Colour of the top block of a column, mixing grass / stone / snow by weight
// from the terrain sample.
DirectX::XMFLOAT3 BlendedSurfaceColor(int wx, int wz,
                                      const TerrainGenerator::TerrainSample& ts);

// ---- Active palette ------------------------------------------------------
void           SetActive(const Palette& palette);
const Palette& Active();

// Bumped on every SetActive, even for an identical definition, so the world
// knows which chunks still need remeshing.
uint32_t Version();
void     BumpVersion();

} // namespace BlockPalette
