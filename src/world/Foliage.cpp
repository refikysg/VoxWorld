#include "Foliage.h"

#include <algorithm>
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

// Read a voxel from the generated grid.
//
// Layout: index = x + sizeX * (z + sizeZ * y)
inline uint8_t Voxel(const ModelInfo& m, int x, int y, int z) {
    if (x < 0 || y < 0 || z < 0 || x >= m.sizeX || y >= m.sizeY || z >= m.sizeZ)
        return 0;
    return m.voxels[static_cast<size_t>(x) +
                    static_cast<size_t>(m.sizeX) *
                        (static_cast<size_t>(z) +
                         static_cast<size_t>(m.sizeZ) * static_cast<size_t>(y))];
}

} // namespace

Model PickSurfaceModel(int wx, int wz, float height,
                       uint8_t& outYaw, float& outTint) {
    // Hash the column so every chunk agrees, then roll a table that mixes
    // grass, flowers, plants and the occasional rock.  Sparse enough to look
    // natural but dense enough that the ground reads as a lush meadow.
    uint32_t h = static_cast<uint32_t>(wx) * 0x9E3779B1u;
    h ^= static_cast<uint32_t>(wz) * 0x85EBCA77u;
    h ^= 0x5EEDu;
    h ^= h >> 15; h *= 0x2C1B3C6Du;
    h ^= h >> 12; h *= 0x297A2D39u;
    h ^= h >> 15;

    outYaw = static_cast<uint8_t>((h >> 8) & 3u);
    outTint = 0.90f + static_cast<float>((h >> 16) & 0xFFu) / 255.0f * 0.20f;

    // Very high ground is bare rock.
    if (height > 78.0f) return kNoModel;

    const uint32_t roll = h % 1000u;

    // ---- Patch mask -------------------------------------------------------
    // Ground cover grows in clumps, not a uniform sprinkling: a low-frequency
    // noise makes lush patches (dense tufts and flowers) separated by bare
    // grass.  The uniform per-column gate in SampleFoliage is disabled, so
    // this is the only density decision for ground cover.
    const float px = static_cast<float>(wx) * 0.085f;
    const float pz = static_cast<float>(wz) * 0.075f;
    const float patch =
        std::sin(px * 1.7f) * std::cos(pz * 1.3f) +
        0.45f * std::sin((px + pz) * 2.1f);

    int coverPct;
    if (patch > 0.42f)       coverPct = 23;   // lush clump
    else if (patch > 0.10f)  coverPct = 14;
    else if (patch > -0.30f) coverPct = 4;    // sparse scatter
    else                     coverPct = 0;    // bare grass

    if (static_cast<uint32_t>(h >> 21) % 100u >= static_cast<uint32_t>(coverPct))
        return kNoModel;

    // Grass tufts dominate, then blooming grass, then flowers.  Flowers only
    // appear in the lush clumps; sparse ground is grass and the odd plant.
    if (patch > 0.42f) {
        if (roll < 560u) return PickVariant(Kind::Grass, h >> 3);
        if (roll < 700u) return PickVariant(Kind::Plant, h >> 9);
        if (roll < 790u) return PickVariant(Kind::Bloom, h >> 5);
        if (roll < 870u) return PickVariant(Kind::Flower, h >> 7);
        if (roll < 940u) return PickVariant(Kind::Bush, h >> 11);
        return PickVariant(Kind::Rock, h >> 13);
    }

    // Grass tufts dominate (~34%), then blooming grass, then flowers.  In a
    // forest the ground is mostly tall grass and ferns.
    const float fx = static_cast<float>(wx >> 4) * 0.11f;
    const float fz = static_cast<float>(wz >> 4) * 0.11f;
    const bool forest =
        (std::sin(fx * 2.3f) * std::cos(fz * 1.9f) * 0.5f +
         std::sin(fx * 0.7f + fz * 1.1f) * 0.35f +
         std::cos(fz * 0.43f - fx * 0.31f) * 0.15f) > 0.10f;

    if (forest) {
        if (roll < 200u) return PickVariant(Kind::Grass, h >> 3);
        if (roll < 260u) return PickVariant(Kind::Plant, h >> 9);
        if (roll < 300u) return PickVariant(Kind::Bloom, h >> 5);
        if (roll < 385u) return PickVariant(Kind::Flower, h >> 7);
        if (roll < 400u) return PickVariant(Kind::Bush, h >> 11);
        return kNoModel;
    }

    if (roll < 170u) return PickVariant(Kind::Grass, h >> 3);
    if (roll < 250u) return PickVariant(Kind::Bloom, h >> 5);
    if (roll < 300u) return PickVariant(Kind::Flower, h >> 7);
    if (roll < 345u) return PickVariant(Kind::Plant, h >> 9);
    if (roll < 365u) return PickVariant(Kind::Bush, h >> 11);
    if (roll < 372u) return PickVariant(Kind::Rock, h >> 13);
    return kNoModel;
}

Model PickTreeModel(int cellX, int cellZ, float height,
                    uint8_t& outYaw) {
    // One tree per 12x12 cell, which reads as a forest without burying the
    // landscape.  Stumps and the odd small tree break up the repetition.
    uint32_t h = static_cast<uint32_t>(cellX) * 0x9E3779B1u ^
                 static_cast<uint32_t>(cellZ) * 0x85EBCA77u ^ 0x7A3Eu;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12;
    outYaw = static_cast<uint8_t>((h >> 8) & 3u);

    if (height > 76.0f) return kNoModel;        // bare high ground

    // ---- Forest mask ------------------------------------------------------
    // Low-frequency noise carves groves out of the meadow: ~45% of the map
    // is a forest (dense, mixed species) and the rest is open grassland with
    // the occasional lone tree.
    const float fx = static_cast<float>(cellX) * 0.11f;
    const float fz = static_cast<float>(cellZ) * 0.11f;
    const float grove =
        std::sin(fx * 2.3f) * std::cos(fz * 1.9f) * 0.5f +
        std::sin(fx * 0.7f + fz * 1.1f) * 0.35f +
        std::cos(fz * 0.43f - fx * 0.31f) * 0.15f;

    const bool forest = grove > 0.10f;
    const uint32_t roll = h % 1000u;

    // ---- Species region ---------------------------------------------------
    // A second, slower noise decides which woodland this is: conifer in the
    // positive region, birch in the negative, broadleaf in between.  Species
    // stay together in stands instead of being sprinkled uniformly.
    const float sx2 = static_cast<float>(cellX) * 0.023f;
    const float sz2 = static_cast<float>(cellZ) * 0.019f;
    const float species =
        std::sin(sx2 * 2.1f) * std::cos(sz2 * 1.7f) +
        0.45f * std::sin((sx2 + sz2) * 1.3f);
    const bool pineRegion = species > 0.28f;
    const bool birchRegion = species < -0.30f;

    if (forest) {
        // ~60% tree cells: dense enough to read as woodland, open enough to
        // walk through and to keep the geometry budget sane.
        if (roll < 60u) return kNoModel;              // clearings
        if (roll < 85u) return PickVariant(Kind::Stump, h >> 22);
        if (roll < 480u) return kNoModel;             // canopy gaps

        if (pineRegion) {
            // Dense conifer stand; birch is the rare invader here.
            if (roll < 460u) return PickVariant(Kind::Pine, h >> 20);
            if (roll < 650u) return PickVariant(Kind::PineTall, h >> 20);
            if (roll < 830u) return PickVariant(Kind::PineSpiral, h >> 20);
            if (roll < 930u) return PickVariant(Kind::Birch, h >> 20);
            return PickVariant(Kind::TreeLarge, h >> 20);
        }
        if (birchRegion) {
            // Birch grove with a few conifers on the edges.
            if (roll < 620u) return PickVariant(Kind::Birch, h >> 20);
            if (roll < 760u) return PickVariant(Kind::TreeMedium, h >> 20);
            if (roll < 880u) return PickVariant(Kind::Pine, h >> 20);
            return PickVariant(Kind::TreeSmall, h >> 20);
        }
        // Broadleaf wood.
        if (roll < 550u) return PickVariant(Kind::TreeMedium, h >> 20);
        if (roll < 750u) return PickVariant(Kind::TreeLarge, h >> 20);
        if (roll < 810u) return PickVariant(Kind::TreeXL, h >> 20);
        if (roll < 900u) return PickVariant(Kind::TreeSmall, h >> 20);
        return PickVariant(Kind::Birch, h >> 20);
    }

    // ---- Open meadow ------------------------------------------------------
    if (roll < 700u) return kNoModel;                // mostly grass
    if (roll < 730u) {
        return ((h >> 20) & 1u) ? PickVariant(Kind::Stump, h >> 22)
                                : kNoModel;
    }
    if (pineRegion) {
        if (roll < 830u) return PickVariant(Kind::TreeSmall, h >> 20);
        if (roll < 930u) return PickVariant(Kind::Pine, h >> 20);
        return PickVariant(Kind::TreeMedium, h >> 20);
    }
    if (birchRegion) {
        if (roll < 850u) return PickVariant(Kind::Birch, h >> 20);
        if (roll < 930u) return PickVariant(Kind::TreeSmall, h >> 20);
        return PickVariant(Kind::Willow, h >> 20);
    }
    if (roll < 810u) return PickVariant(Kind::TreeSmall, h >> 20);
    if (roll < 880u) return PickVariant(Kind::TreeMedium, h >> 20);
    if (roll < 940u) return PickVariant(Kind::Willow, h >> 20);
    return PickVariant(Kind::TreeLarge, h >> 20);
}

float VoxelScale(Model model, Detail detail) {
    (void)detail;   // detail never changes a model's size (see below)
    if (model == kNoModel) return 1.0f;

    const ModelInfo& m = ModelAt(model);
    const float srcY = static_cast<float>((std::max)(1, static_cast<int>(m.sizeY)));

    // Trees are sized by a target world height, so every species reads at a
    // believable scale next to a 1-block landscape: broadleaf 4-10 blocks,
    // pines 7-13, birches tall and slim, willows broad and low.
    auto target = [&](float h) { return h / srcY; };

    switch (m.kind) {
        case Kind::TreeSmall:  return target(6.0f);
        case Kind::TreeMedium: return target(9.0f);
        case Kind::TreeLarge:  return target(12.0f);
        case Kind::TreeXL:     return target(15.0f);
        case Kind::Pine:       return target(10.0f);
        case Kind::PineTall:   return target(15.0f);
        case Kind::PineSpiral: return target(12.0f);
        case Kind::Birch:      return target(11.0f);
        case Kind::Willow:     return target(7.0f);
        case Kind::Stump:      return 0.22f;
        case Kind::Bush:       return 0.20f;
        case Kind::Flower:     return 0.15f;
        case Kind::Rock:       return 0.14f;
        case Kind::Grass:
        case Kind::Bloom:
        case Kind::Plant:
        default:
            return 0.17f;      // ground cover
    }
}

bool IsRockModel(Model model) {
    return IsRock(model);
}

bool DrawsAtFarDetail(Model model) {
    if (model == kNoModel) return false;
    const ModelInfo& m = ModelAt(model);
    const int footprint = (m.sizeX < m.sizeZ) ? m.sizeX : m.sizeZ;
    // Flowers (3 wide) are a few pixels from 200 blocks away; skip them.
    return footprint >= 6;
}

void GetFootprint(Model model, uint8_t yaw, int& outX, int& outZ, int& outY) {
    if (model == kNoModel) {
        outX = outY = outZ = 0;
        return;
    }
    const ModelInfo& m = ModelAt(model);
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
                 float skyLight,
                 float blockLight,
                 std::vector<Vertex>& vertices,
                 std::vector<uint32_t>& indices) {
    if (placement.model == kNoModel) return;
    const ModelInfo& m = ModelAt(placement.model);
    const int yaw = placement.yaw & 3;

    // ---- 1. Rotate into a destination-space occupancy grid ----------------
    // Working in destination space means face culling is a plain neighbour
    // test, with no inverse-rotation bookkeeping per face.
    // Rotation swaps X and Z only; Y (the model's height) is never touched.
    const int dstX = (yaw & 1) ? m.sizeZ : m.sizeX;
    const int dstZ = (yaw & 1) ? m.sizeX : m.sizeZ;
    const int dstY = m.sizeY;

    // Destination layout is x-major with y adjacent, matching the generated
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

                // The generator packs 0xAABBGGRR; unpack accordingly.  (Getting
                // this backwards turns green foliage teal and brown trunks
                // blue, which is exactly what happened first time.)
                if (idx > m.palette.size()) continue;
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
                        vert.lightSky = skyLight;
                        vert.lightBlock = blockLight;
                        // -1 routes this geometry to the foliage shading
                        // branch (skylight + block light, no texture).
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
