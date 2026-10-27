#include "Foliage.h"

#include <cmath>
#include <cstring>
#include <vector>

using namespace DirectX;

namespace Foliage {
namespace {

// Cube face corner tables, identical to the chunk and cloud meshes so the
// winding and lighting match the rest of the world.
constexpr float FV[6][4][3] = {
    {{1,0,1},{1,1,1},{1,1,0},{1,0,0}},   // +X
    {{0,0,0},{0,1,0},{0,1,1},{0,0,1}},   // -X
    {{0,1,1},{0,1,0},{1,1,0},{1,1,1}},   // +Y
    {{0,0,0},{0,0,1},{1,0,1},{1,0,0}},   // -Y
    {{0,0,1},{0,1,1},{1,1,1},{1,0,1}},   // +Z
    {{1,0,0},{1,1,0},{0,1,0},{0,0,0}},   // -Z
};
constexpr float FN[6][3] = {
    {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1},
};
constexpr int FD[6][3] = {
    {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1},
};

// Per-face shading, mirroring the terrain shader's face shaping so the models
// sit in the world instead of reading as flat cut-outs.
constexpr float FACE_SHADE[6] = {0.88f, 0.88f, 1.00f, 0.55f, 0.93f, 0.93f};

// Read a voxel from the baked grid.
//
// The baker emits:  index = x + sizeX * (z + sizeZ * y)
// i.e. x is fastest, then depth (z), then height (y).  Verified against the
// tree data: y = 0..18 contains 16 voxels per layer (the trunk) and y = 24..
// contains 196 (the crown).  Reading with y and z swapped flattened every
// model into a slab, which is what made trees render as green planks.
inline uint8_t Voxel(const ModelInfo& m, int x, int y, int z) {
    if (x < 0 || y < 0 || z < 0 || x >= m.sizeX || y >= m.sizeY || z >= m.sizeZ)
        return 0;
    return m.voxels[static_cast<size_t>(x) +
                    static_cast<size_t>(m.sizeX) *
                        (static_cast<size_t>(z) +
                         static_cast<size_t>(m.sizeZ) * static_cast<size_t>(y))];
}

} // namespace

Model PickSurfaceModel(int wx, int wz, float riverFactor, float height,
                       uint8_t& outYaw, float& outTint) {
    // Hash the column so every chunk agrees, then roll a table that mixes
    // grass, flowers, plants and the occasional rock.  Sparse enough to look
    // natural but dense enough that the ground reads as a Cube World meadow.
    uint32_t h = static_cast<uint32_t>(wx) * 0x9E3779B1u;
    h ^= static_cast<uint32_t>(wz) * 0x85EBCA77u;
    h ^= 0x5EEDu;
    h ^= h >> 15; h *= 0x2C1B3C6Du;
    h ^= h >> 12; h *= 0x297A2D39u;
    h ^= h >> 15;

    outYaw = static_cast<uint8_t>((h >> 8) & 3u);
    outTint = 0.90f + static_cast<float>((h >> 16) & 0xFFu) / 255.0f * 0.20f;

    // Nothing decorates riverbanks or beaches.
    if (riverFactor > 0.10f) return Model_Count;
    // Very high ground is bare rock.
    if (height > 78.0f) return Model_Count;

    const uint32_t roll = h % 1000u;

    // Grass tufts dominate (~34%), then blooming grass, then flowers.
    if (roll < 170u) {
        static const Model grass[] = { Model_grass_short, Model_grass_tall };
        return grass[(h >> 3) & 1u];
    }
    if (roll < 250u) {
        static const Model bloom[] = { Model_grass_bloom_blue,
                                       Model_grass_bloom_yellow,
                                       Model_grass_bloom_mixed };
        return bloom[(h >> 5) % 3u];
    }
    if (roll < 300u) {
        static const Model flowers[] = { Model_flower_red, Model_flower_blue,
                                         Model_flower_yellow, Model_flower_purple };
        return flowers[(h >> 7) & 3u];
    }
    if (roll < 345u) {
        static const Model plants[] = { Model_plant_rose, Model_plant_mushroom,
                                        Model_plant_bloom_orange,
                                        Model_plant_bloom_white,
                                        Model_plant_droopy_purple,
                                        Model_plant_droopy_yellow };
        return plants[(h >> 9) % 6u];
    }
    if (roll < 365u) {
        static const Model bushes[] = { Model_bush_1, Model_bush_2,
                                        Model_bush_3, Model_bush_4 };
        return bushes[(h >> 11) & 3u];
    }
    if (roll < 372u) {
        static const Model rocks[] = { Model_rock_1, Model_rock_2,
                                       Model_rock_3, Model_rock_4 };
        return rocks[(h >> 13) & 3u];
    }
    return Model_Count;
}

Model PickTreeModel(int cellX, int cellZ, float riverFactor, float height,
                    uint8_t& outYaw) {
    // One tree per 12x12 cell, which reads as a forest without burying the
    // landscape.  Stumps and the odd small tree break up the repetition.
    uint32_t h = static_cast<uint32_t>(cellX) * 0x9E3779B1u ^
                 static_cast<uint32_t>(cellZ) * 0x85EBCA77u ^ 0x7A3Eu;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12;
    outYaw = static_cast<uint8_t>((h >> 8) & 3u);

    if (riverFactor > 0.08f) return Model_Count;   // not on banks or beaches
    if (height > 76.0f) return Model_Count;        // bare high ground
    if (height < 48.0f) return Model_Count;   // shoreline / sea level

    const uint32_t roll = h % 1000u;
    if (roll < 120u) return Model_Count;           // ~12% open meadow
    if (roll < 145u) {                             // stumps
        return (h >> 20) & 1u ? Model_tree_stump : Model_Count;
    }
    if (roll < 430u) return Model_tree_small;
    if (roll < 760u) return Model_tree_medium;
    if (roll < 940u) return Model_tree_large;
    return Model_tree_xl;
}

float VoxelScale(Model model, Detail detail) {
    if (model >= Model_Count) return 1.0f;
    const ModelInfo& m = kModels[model];
    const int footprint = (m.sizeX < m.sizeZ) ? m.sizeX : m.sizeZ;

    // Target world sizes, chosen against the reference sheet where a grass
    // tuft is roughly knee height and a flower is half a block:
    //   flowers 3-4 voxels  -> ~0.55 blocks
    //   grass / plants 7    -> ~0.9-1.1 blocks
    //   bushes 6            -> ~1.2 blocks
    //   rocks 10            -> ~1.6 blocks
    //   trees 10-26 wide    -> 4-9 blocks, scaled by their own height
    // Detail level must NOT change a model's size.  A far LOD that scaled
    // trees slightly differently made them visibly "grow" as the player
    // crossed the LOD distance.  Far detail only drops small props instead.
    (void)detail;
    const float compact = 1.0f;

    if (m.sizeY > 20) {
        // Trees: aim for a readable tree height regardless of source size.
        // tree_small (12) -> ~4 blocks, tree_XL (47) -> ~9 blocks.
        const float targetHeight = 4.0f + (static_cast<float>(m.sizeY) - 12.0f) * 0.15f;
        return (targetHeight / static_cast<float>(m.sizeY)) * compact;
    }
    switch (footprint) {
        case 1: case 2: case 3:   // flowers
            return 0.15f * compact;
        case 4: case 5:           // corn
            return 0.13f * compact;
        case 6:                   // bushes
            return 0.20f * compact;
        default:                  // 7-wide grass and plants
            return 0.14f * compact;
    }
}

bool IsRockModel(Model model) {
    return model >= Model_rock_1 && model <= Model_rock_4;
}

bool DrawsAtFarDetail(Model model) {
    if (model >= Model_Count) return false;
    const ModelInfo& m = kModels[model];
    const int footprint = (m.sizeX < m.sizeZ) ? m.sizeX : m.sizeZ;
    // Flowers (3 wide) are a few pixels from 200 blocks away; skip them.
    return footprint >= 6;
}

void GetFootprint(Model model, uint8_t yaw, int& outX, int& outZ, int& outY) {
    if (model >= Model_Count) {
        outX = outY = outZ = 0;
        return;
    }
    const ModelInfo& m = kModels[model];
    // A quarter turn swaps the X and Z extents.
    if (yaw & 1) {
        outX = m.sizeZ;
        outZ = m.sizeX;
    } else {
        outX = m.sizeX;
        outZ = m.sizeZ;
    }
    outY = m.sizeY;
}

void AppendModel(Placement const& placement,
                 float voxelSize,
                 float skylight,
                 std::vector<Vertex>& vertices,
                 std::vector<uint32_t>& indices) {
    if (placement.model >= Model_Count) return;
    const ModelInfo& m = kModels[placement.model];
    const int yaw = placement.yaw & 3;

    // ---- 1. Rotate into a destination-space occupancy grid ----------------
    // Working in destination space means face culling is a plain neighbour
    // test, with no inverse-rotation bookkeeping per face.
    // Rotation swaps X and Z only; Y (the model's height) is never touched.
    const int dstX = (yaw & 1) ? m.sizeZ : m.sizeX;
    const int dstZ = (yaw & 1) ? m.sizeX : m.sizeZ;
    const int dstY = m.sizeY;

    // Destination layout is x-major with y adjacent, matching the baked
    // asset layout (x + sizeX * (y + sizeY * z)).  Keeping both identical
    // means a rotation never transposes the model.
    std::vector<uint8_t> grid(static_cast<size_t>(dstX) * dstY * dstZ, 0);
    auto at = [&](int x, int y, int z) -> uint8_t& {
        return grid[static_cast<size_t>(x) +
                    static_cast<size_t>(dstX) *
                        (static_cast<size_t>(z) +
                         static_cast<size_t>(dstZ) * static_cast<size_t>(y))];
    };

    for (int y = 0; y < m.sizeY; ++y) {
        for (int z = 0; z < m.sizeZ; ++z) {
            for (int x = 0; x < m.sizeX; ++x) {
                const uint8_t idx = Voxel(m, x, y, z);
                if (idx == 0) continue;

                int nx = x, nz = z;
                switch (yaw) {
                    case 1: nx = m.sizeZ - 1 - z; nz = x;                      break;
                    case 2: nx = m.sizeX - 1 - x; nz = m.sizeZ - 1 - z;        break;
                    case 3: nx = z;               nz = m.sizeX - 1 - x;        break;
                    default: break;
                }
                at(nx, y, nz) = idx;
            }
        }
    }

    auto occupied = [&](int x, int y, int z) -> bool {
        if (x < 0 || y < 0 || z < 0 || x >= dstX || y >= dstY || z >= dstZ)
            return false;
        return at(x, y, z) != 0;
    };

    // ---- 2. Emit only the exposed faces ----------------------------------
    const float ox = static_cast<float>(placement.x);
    const float oy = static_cast<float>(placement.y);
    const float oz = static_cast<float>(placement.z);

    for (int y = 0; y < dstY; ++y) {
        for (int z = 0; z < dstZ; ++z) {
            for (int x = 0; x < dstX; ++x) {
                const uint8_t idx = at(x, y, z);
                if (idx == 0) continue;

                // The baker packs 0xAABBGGRR; unpack accordingly.  (Getting
                // this backwards turns green foliage teal and brown trunks
                // blue, which is exactly what happened first time.)
                const uint32_t colour = m.palette[idx - 1];
                const float r = static_cast<float>((colour >> 0) & 0xFFu) / 255.0f;
                const float g = static_cast<float>((colour >> 8) & 0xFFu) / 255.0f;
                const float b = static_cast<float>((colour >> 16) & 0xFFu) / 255.0f;

                for (int face = 0; face < 6; ++face) {
                    if (occupied(x + FD[face][0],
                                 y + FD[face][1],
                                 z + FD[face][2]))
                        continue;

                    const uint32_t base = static_cast<uint32_t>(vertices.size());
                    for (int v = 0; v < 4; ++v) {
                        Vertex vert{};
                        vert.position = {
                            ox + (static_cast<float>(x) + FV[face][v][0]) * voxelSize,
                            oy + (static_cast<float>(y) + FV[face][v][1]) * voxelSize,
                            oz + (static_cast<float>(z) + FV[face][v][2]) * voxelSize,
                        };
                        vert.normal = {FN[face][0], FN[face][1], FN[face][2]};
                        // rgb = the model's own palette colour (the terrain
                        // shader applies sun, sky and shade).  alpha = the
                        // authored face shade, which keeps voxel models
                        // readable even when the sun is behind them.
                        const float shade = FACE_SHADE[face] * placement.tint;
                        vert.color = {r, g, b};
                        vert.ao = shade;
                        vert.skylight = skylight;
                        // -1 routes this geometry to the foliage shading
                        // branch (sun + sky + point lights, no texture).
                        vert.material = -1.0f;
                        vert.texId = 0.0f;   // flat white slice: vertex colour
                        vert.uv = {0.0f, 0.0f};
                        vertices.push_back(vert);
                    }
                    indices.push_back(base + 0);
                    indices.push_back(base + 1);
                    indices.push_back(base + 2);
                    indices.push_back(base + 0);
                    indices.push_back(base + 2);
                    indices.push_back(base + 3);
                }
            }
        }
    }
}

} // namespace Foliage
