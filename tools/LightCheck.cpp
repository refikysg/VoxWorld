// LightCheck: headless regression check for the voxel light model.
//
// Exercises the two channels directly on synthetic volumes (so the expected
// numbers are easy to reason about), then checks the chunk integration:
// padded border agreement between neighbours, cross-chunk torch light, and a
// block removal that lets sky light flow back in.
#include "Chunk.h"
#include "TerrainGenerator.h"
#include "VoxelLight.h"

#include <cstdio>

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    }
}

void CheckEq(int actual, int expected, const char* what) {
    ++g_checks;
    if (actual != expected) {
        ++g_failures;
        std::printf("FAIL: %s: got %d, expected %d\n", what, actual, expected);
    }
}

void Fill(VoxelLight::Volume& v, int x0, int y0, int z0,
          int x1, int y1, int z1, BlockType type) {
    for (int y = y0; y <= y1; ++y)
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x)
                if (v.InBounds(x, y, z))
                    v.blocks[static_cast<size_t>(v.Index(x, y, z))] =
                        static_cast<uint8_t>(type);
}

int SkyAt(const VoxelLight::Volume& v, int x, int y, int z) {
    return v.sky[static_cast<size_t>(v.Index(x, y, z))];
}
int BlockAt(const VoxelLight::Volume& v, int x, int y, int z) {
    return v.block[static_cast<size_t>(v.Index(x, y, z))];
}

// ---------------------------------------------------------------------------
// Pure model tests
// ---------------------------------------------------------------------------

void TestOpenSky() {
    VoxelLight::Volume v;
    v.Resize(16, 32, 16);
    VoxelLight::Compute(v);

    CheckEq(SkyAt(v, 8, 31, 8), 15, "open sky: top cell is 15");
    CheckEq(SkyAt(v, 8, 0, 8), 15, "open sky: ground-level cell is still 15");
    CheckEq(BlockAt(v, 8, 0, 8), 0, "open sky: no block light");
}

void TestRoofShadow() {
    VoxelLight::Volume v;
    v.Resize(16, 32, 16);
    Fill(v, 0, 20, 0, 15, 20, 15, BlockType::Stone);
    VoxelLight::Compute(v);

    CheckEq(SkyAt(v, 8, 19, 8), 0, "roof: cell under the roof is dark");
    CheckEq(SkyAt(v, 8, 22, 8), 15, "roof: cell above the roof is lit");
}

void TestSkyShaft() {
    // A one-block hole in a solid roof: full-strength sky falls down the
    // shaft without losing a level, then spreads sideways at 14, 13, ...
    VoxelLight::Volume v;
    v.Resize(16, 32, 16);
    Fill(v, 0, 20, 0, 15, 20, 15, BlockType::Stone);
    v.blocks[static_cast<size_t>(v.Index(8, 20, 8))] =
        static_cast<uint8_t>(BlockType::Air);
    VoxelLight::Compute(v);

    CheckEq(SkyAt(v, 8, 0, 8), 15, "shaft: straight down keeps level 15");
    CheckEq(SkyAt(v, 7, 0, 8), 14, "shaft: one step sideways is 14");
    CheckEq(SkyAt(v, 6, 0, 8), 13, "shaft: two steps sideways is 13");
    CheckEq(SkyAt(v, 8, 19, 8), 15, "shaft: full strength under the hole");
}

void TestTorchFalloff() {
    VoxelLight::Volume v;
    v.Resize(33, 33, 33);
    v.blocks[static_cast<size_t>(v.Index(16, 16, 16))] =
        static_cast<uint8_t>(BlockType::Torch);
    VoxelLight::Compute(v);

    CheckEq(BlockAt(v, 16, 16, 16), 14, "torch: its own cell is 14");
    for (int d = 1; d <= 13; ++d) {
        char label[64];
        std::snprintf(label, sizeof(label), "torch: level at distance %d", d);
        CheckEq(BlockAt(v, 16 + d, 16, 16), 14 - d, label);
    }
    CheckEq(BlockAt(v, 16 + 14, 16, 16), 0, "torch: level 0 at distance 14");
    CheckEq(BlockAt(v, 16 + 15, 16, 16), 0, "torch: level 0 at distance 15");
}

void TestWallBlocksLight() {
    VoxelLight::Volume v;
    v.Resize(33, 33, 33);
    v.blocks[static_cast<size_t>(v.Index(16, 16, 16))] =
        static_cast<uint8_t>(BlockType::Torch);
    Fill(v, 20, 0, 0, 20, 32, 32, BlockType::Stone);
    VoxelLight::Compute(v);

    CheckEq(BlockAt(v, 19, 16, 16), 11, "wall: lit side keeps its level");
    CheckEq(BlockAt(v, 21, 16, 16), 0, "wall: opaque wall stops block light");
}

void TestLightFlowsBackIn() {
    // A wall with a one-block opening, then the opening is removed/closed.
    VoxelLight::Volume v;
    v.Resize(33, 33, 33);
    v.blocks[static_cast<size_t>(v.Index(16, 16, 16))] =
        static_cast<uint8_t>(BlockType::Torch);
    Fill(v, 20, 0, 0, 20, 32, 32, BlockType::Stone);
    v.blocks[static_cast<size_t>(v.Index(20, 16, 16))] =
        static_cast<uint8_t>(BlockType::Air);

    VoxelLight::Compute(v);
    CheckEq(BlockAt(v, 21, 16, 16), 9, "opening: light passes through the hole");

    // Put the block back: the flood fill must now stop again.
    v.blocks[static_cast<size_t>(v.Index(20, 16, 16))] =
        static_cast<uint8_t>(BlockType::Stone);
    VoxelLight::Compute(v);
    CheckEq(BlockAt(v, 21, 16, 16), 0, "closing: light is cut off again");
}

// ---------------------------------------------------------------------------
// Chunk integration tests
// ---------------------------------------------------------------------------

void TestChunkSkyAndBorder(const TerrainGenerator& terrain) {
    Chunk chunk(0, 0);
    chunk.GenerateTerrain(terrain);
    chunk.ComputeLight(terrain, nullptr);

    // Find a surface column with plenty of headroom.
    int tx = 8, tz = 8;
    int top = 0;
    for (int y = CHUNK_SIZE_Y - 1; y >= 0; --y) {
        if (chunk.GetBlock(tx, y, tz) != BlockType::Air) {
            top = y;
            break;
        }
    }
    Check(top > 0 && top < 250, "chunk: found a usable surface column");

    CheckEq(chunk.GetSkyLight(tx, top + 1, tz), 15,
            "chunk: air above the surface is sky 15");
    CheckEq(chunk.GetSkyLight(tx, top, tz), 0,
            "chunk: the opaque surface block stores no skylight");
    CheckEq(chunk.GetSkyLight(tx, CHUNK_SIZE_Y - 1, tz), 15,
            "chunk: high air is sky 15");

    // The light stored in each chunk's one-block border must agree with the
    // neighbour's own interior, otherwise meshing shows a seam.
    Chunk east(1, 0);
    east.GenerateTerrain(terrain);
    east.ComputeLight(terrain, nullptr);

    bool borderAgrees = true;
    for (int y = 0; y < CHUNK_SIZE_Y && borderAgrees; ++y)
        for (int z = 0; z < CHUNK_SIZE_Z && borderAgrees; ++z) {
            // The west chunk's east border (local 16) is the east chunk's
            // first interior column (local 0), and vice versa for local 15.
            if (chunk.GetPackedLight(CHUNK_SIZE_X, y, z) !=
                east.GetPackedLight(0, y, z))
                borderAgrees = false;
            if (chunk.GetPackedLight(CHUNK_SIZE_X - 1, y, z) !=
                east.GetPackedLight(-1, y, z))
                borderAgrees = false;
        }
    Check(borderAgrees, "chunk: light agrees across the shared border");
}

void TestChunkTorchAndRemoval(const TerrainGenerator& terrain) {
    Chunk chunk(0, 0);
    chunk.GenerateTerrain(terrain);

    const int tx = 8, tz = 8;
    int top = 0;
    for (int y = CHUNK_SIZE_Y - 1; y >= 0; --y) {
        if (chunk.GetBlock(tx, y, tz) != BlockType::Air) {
            top = y;
            break;
        }
    }
    const int ty = top + 1;

    chunk.SetBlock(tx, ty, tz, BlockType::Torch);
    chunk.ComputeLight(terrain, nullptr);
    CheckEq(chunk.GetBlockLight(tx, ty, tz), 14, "chunk torch: emits 14");
    CheckEq(chunk.GetBlockLight(tx + 1, ty, tz), 13,
            "chunk torch: neighbour air is 13");

    // Removing the torch must let the area go dark again.
    chunk.SetBlock(tx, ty, tz, BlockType::Air);
    chunk.ComputeLight(terrain, nullptr);
    CheckEq(chunk.GetBlockLight(tx + 1, ty, tz), 0,
            "chunk torch removed: block light returns to 0");
    CheckEq(chunk.GetSkyLight(tx + 1, ty, tz), 15,
            "chunk torch removed: sky light is untouched");

    // A torch on the far side of a chunk border must light this chunk; the
    // halo computation has to see the edit overlay of the neighbour.
    Chunk west(0, 0);
    Chunk east(1, 0);
    west.GenerateTerrain(terrain);
    east.GenerateTerrain(terrain);

    int ey = 0;
    for (int y = CHUNK_SIZE_Y - 1; y >= 0; --y) {
        if (east.GetBlock(0, y, 8) != BlockType::Air) {
            ey = y;
            break;
        }
    }
    const int ty2 = ey + 1;

    EditMap edits;
    edits[BlockPos{CHUNK_SIZE_X, ty2, 8}] = BlockType::Torch;
    west.ApplyEdits(edits);
    east.ApplyEdits(edits);
    west.ComputeLight(terrain, &edits);
    east.ComputeLight(terrain, &edits);

    CheckEq(east.GetBlockLight(0, ty2, 8), 14,
            "cross-chunk: torch is lit in its own chunk");
    CheckEq(west.GetBlockLight(CHUNK_SIZE_X - 1, ty2, 8), 13,
            "cross-chunk: torch light crosses the border (halo pick-up)");
    CheckEq(west.GetPackedLight(CHUNK_SIZE_X, ty2, 8),
            east.GetPackedLight(0, ty2, 8),
            "cross-chunk: border light agrees after an edit");
}

} // namespace

int main() {
    TerrainGenerator terrain;
    terrain.Initialize(1337);

    TestOpenSky();
    TestRoofShadow();
    TestSkyShaft();
    TestTorchFalloff();
    TestWallBlocksLight();
    TestLightFlowsBackIn();
    TestChunkSkyAndBorder(terrain);
    TestChunkTorchAndRemoval(terrain);

    std::printf("checks=%d failures=%d\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
