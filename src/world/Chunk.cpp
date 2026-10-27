#include "Chunk.h"

#include <cmath>

using namespace DirectX;

// ---------------------------------------------------------------------------
// Terrain generation
// ---------------------------------------------------------------------------
void Chunk::GenerateTerrain(const TerrainGenerator& terrain) {
    int worldXBase = m_chunkX * CHUNK_SIZE_X;
    int worldZBase = m_chunkZ * CHUNK_SIZE_Z;

    m_foliage.clear();
    m_foliageCellX = TerrainGenerator::FloorDiv(worldXBase, FOLIAGE_CELL);
    m_foliageCellZ = TerrainGenerator::FloorDiv(worldZBase, FOLIAGE_CELL);

    // Each column's terrain profile is evaluated once and reused for every
    // vertical block in that column.
    for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
        int wz = worldZBase + z;
        for (int x = 0; x < CHUNK_SIZE_X; ++x) {
            int wx = worldXBase + x;
            TerrainGenerator::ColumnContext ctx = terrain.GetColumnContextAt(wx, wz);

            int maxY = static_cast<int>(std::clamp(ctx.terrain.height, 1.0f, 255.0f));
            int highestSolid = 0;

            for (int y = 0; y <= maxY; ++y) {
                if (y == 0) {
                    SetBlock(x, 0, z, BlockType::Stone);
                    continue;
                }

                BlockType block = terrain.GetBlockType(wx, y, wz, ctx);

                // Nothing below the surface may be air.  A single stray pocket
                // punched a see-through hole in a terrace wall (visible sky
                // inside the cliff), so the interior is filled unconditionally
                // instead of trusted.
                if (block == BlockType::Air && y < maxY)
                    block = (y >= maxY - 3) ? BlockType::Dirt : BlockType::Stone;

                SetBlock(x, y, z, block);

                if (block != BlockType::Air) {
                    highestSolid = (std::max)(highestSolid, y);
                }
            }

            // Invariant: the surface block of a column is never air.  Any
            // generator edge case that left a gap here showed up as a one-block
            // hole with the sky visible through the terrain, so rather than
            // trust the samplers this is enforced once per column.
            if (GetBlock(x, maxY, z) == BlockType::Air && maxY > 0) {
                SetBlock(x, maxY, z, BlockType::Grass);
                highestSolid = (std::max)(highestSolid, maxY);
            }

            m_heightMap[z * CHUNK_SIZE_X + x] = static_cast<int16_t>(highestSolid);
            m_surfaceColor[z * CHUNK_SIZE_X + x] = BlendedSurfaceColor(wx, wz, ctx.terrain);
            SampleFoliage(terrain, wx, wz, maxY, ctx);
        }
    }
}

// One decoration per eligible surface column (sparse enough to read as a
// meadow).  A model is wider than a voxel, so ownership is decided by a
// 16-block cell: the chunk containing the model's minimum corner emits it,
// which keeps models from being duplicated or clipped at chunk seams.
// A model is a static prop: it does not deform to the terrain, so it is only
// placed where the neighbouring columns stand at the same height.
void Chunk::SampleFoliage(const TerrainGenerator& terrain, int wx, int wz,
                          int maxY,
                          const TerrainGenerator::ColumnContext& ctx) {
    if (maxY + 1 >= CHUNK_SIZE_Y) return;

    // Density: a hash roll decides whether this column carries a decoration.
    {
        uint32_t h = static_cast<uint32_t>(wx) * 0x9E3779B1u ^
                     static_cast<uint32_t>(wz) * 0x85EBCA77u ^ 0x00C0FFEEu;
        h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12;
        if (h % 100u >= FOLIAGE_DENSITY) return;
    }

    const TerrainGenerator::TerrainSample& ts = ctx.terrain;

    // What the decoration would stand on.  Vegetation needs soil: grass,
    // flowers, plants and bushes must not sprout from gravel.
    const BlockType surface = terrain.GetBlockType(wx, maxY, wz, ctx);
    const bool onGrass = surface == BlockType::Grass;
    const bool onGravel = surface == BlockType::Gravel;

    const int treeCellX = TerrainGenerator::FloorDiv(wx, Foliage::TREE_CELL);
    const int treeCellZ = TerrainGenerator::FloorDiv(wz, Foliage::TREE_CELL);

    // Trees come from their own lattice.  A tree cell places exactly one
    // model at its hash-picked anchor column, and no ground cover grows
    // inside a tree cell so props never poke through a trunk.
    uint8_t treeYaw = 0;
    Foliage::Model treeModel = Foliage::PickTreeModel(treeCellX, treeCellZ,
                                                      ts.height, treeYaw);
    if (treeModel != Foliage::Model_Count) {
        uint32_t cellHash = static_cast<uint32_t>(treeCellX) * 0x9E3779B1u ^
                            static_cast<uint32_t>(treeCellZ) * 0x85EBCA77u;
        cellHash ^= cellHash >> 15;
        const int anchorX = treeCellX * Foliage::TREE_CELL +
                            static_cast<int>(cellHash % Foliage::TREE_CELL);
        const int anchorZ = treeCellZ * Foliage::TREE_CELL +
                            static_cast<int>((cellHash >> 8) % Foliage::TREE_CELL);
        // A tree only takes root in soil, never in gravel.
        if (wx == anchorX && wz == anchorZ && onGrass) {
            PlaceModel(terrain, treeModel, treeYaw, 1.0f, wx, wz, maxY, ctx);
        }
        return;   // ground cover never shares a tree cell
    }

    uint8_t yaw = 0;
    float tint = 1.0f;
    Foliage::Model model = Foliage::PickSurfaceModel(wx, wz, ts.height, yaw, tint);
    if (model == Foliage::Model_Count) return;

    // Only decorate natural ground, and only with things that belong there:
    // vegetation on grass, rocks on grass/gravel.
    if (!onGrass && !(onGravel && Foliage::IsRockModel(model))) return;

    PlaceModel(terrain, model, yaw, tint, wx, wz, maxY, ctx);
}

// Grounding, slope rejection and chunk ownership for one model.  Shared by
// the tree lattice and the ground-cover scatter so both obey the same rules.
void Chunk::PlaceModel(const TerrainGenerator& terrain, Foliage::Model model,
                       uint8_t yaw, float tint, int wx, int wz, int maxY,
                       const TerrainGenerator::ColumnContext& ctx) {
    const TerrainGenerator::TerrainSample& ts = ctx.terrain;

    int fx = 0, fz = 0, fy = 0;
    Foliage::GetFootprint(model, yaw, fx, fz, fy);

    // Scale the footprint to world blocks so the flatness test covers the
    // ground the model actually stands on, not its source voxel grid.
    const float vs = Foliage::VoxelScale(model, Foliage::Detail::Near);
    const int worldFx = (std::max)(1, static_cast<int>(std::ceil(fx * vs)));
    const int worldFz = (std::max)(1, static_cast<int>(std::ceil(fz * vs)));

    // Models are rigid: they cannot sink into a slope or float over one.
    // A one-block lip is hidden by the base; a real terrace edge rejects it.
    const int halfX = (worldFx - 1) / 2;
    const int halfZ = (worldFz - 1) / 2;
    const int corners[4][2] = {
        { wx - halfX, wz - halfZ }, { wx + halfX, wz - halfZ },
        { wx - halfX, wz + halfZ }, { wx + halfX, wz + halfZ },
    };
    for (const auto& c : corners) {
        TerrainGenerator::TerrainSample s = terrain.GetTerrainSample(
            static_cast<float>(c[0]) + 0.5f, static_cast<float>(c[1]) + 0.5f);
        if (std::abs(s.height - ts.height) > 1.01f) return;
    }

    // Centre the world-space footprint on the column.
    Foliage::Placement p;
    p.model = model;
    p.yaw = yaw;
    p.tint = tint;
    p.x = wx - (worldFx - 1) / 2;
    p.z = wz - (worldFz - 1) / 2;
    p.y = maxY + 1;

    // The chunk that owns the minimum corner emits the model.
    const int ownerCellX = TerrainGenerator::FloorDiv(p.x, FOLIAGE_CELL);
    const int ownerCellZ = TerrainGenerator::FloorDiv(p.z, FOLIAGE_CELL);
    if (ownerCellX != m_foliageCellX || ownerCellZ != m_foliageCellZ) return;

    m_foliage.push_back(p);
}

ChunkMeshData Chunk::BuildFoliageMesh(Foliage::Detail detail) const {
    ChunkMeshData mesh;
    mesh.chunkX = m_chunkX;
    mesh.chunkZ = m_chunkZ;
    if (m_foliage.empty()) return mesh;

    // Each model is baked in world space, so the mesh is drawn with no
    // per-chunk transform.  Scale comes from the model, not the placement:
    // the source voxel grid is authored at a fixed size per model class.
    for (const Foliage::Placement& p : m_foliage) {
        if (detail == Foliage::Detail::Far &&
            !Foliage::DrawsAtFarDetail(p.model))
            continue;
        Foliage::AppendModel(p, Foliage::VoxelScale(p.model, detail), 0.92f,
                             mesh.vertices, mesh.indices);
    }
    return mesh;
}

// ---------------------------------------------------------------------------
// Block access
// ---------------------------------------------------------------------------
BlockType Chunk::GetBlock(int x, int y, int z) const {
    if (x < 0 || x >= CHUNK_SIZE_X ||
        y < 0 || y >= CHUNK_SIZE_Y ||
        z < 0 || z >= CHUNK_SIZE_Z)
        return BlockType::Air;
    return m_blocks[BlockIndex(x, y, z)];
}

void Chunk::SetBlock(int x, int y, int z, BlockType type) {
    if (x < 0 || x >= CHUNK_SIZE_X ||
        y < 0 || y >= CHUNK_SIZE_Y ||
        z < 0 || z >= CHUNK_SIZE_Z)
        return;
    m_blocks[BlockIndex(x, y, z)] = type;
}

BlockType Chunk::GetNeighborBlock(int x, int y, int z, const TerrainGenerator& terrain) const {
    if (y < 0) return BlockType::Stone;             // Below world: solid bedrock
    if (y >= CHUNK_SIZE_Y) return BlockType::Air;   // Above world: air

    // If voxel is inside this chunk, query local block storage
    if (x >= 0 && x < CHUNK_SIZE_X && z >= 0 && z < CHUNK_SIZE_Z) {
        return GetBlock(x, y, z);
    }

    // Border voxel in adjacent chunk: query deterministic world generation
    int wx = m_chunkX * CHUNK_SIZE_X + x;
    int wz = m_chunkZ * CHUNK_SIZE_Z + z;
    return terrain.GetVoxelAt(wx, y, wz);
}

// The world is fully opaque: a face only needs geometry when the neighbour is
// air.  (Holes were repeatedly caused by invisible blocks that still culled
// faces, so this is deliberately a single positive test.)
bool Chunk::ShouldEmitFace(BlockType current, BlockType neighbor) {
    return current != BlockType::Air && neighbor == BlockType::Air;
}

bool Chunk::IsOccluding(int x, int y, int z, const TerrainGenerator& terrain) const {
    return GetNeighborBlock(x, y, z, terrain) != BlockType::Air;
}

// ---------------------------------------------------------------------------
// Surface palette
// ---------------------------------------------------------------------------
namespace {
    uint32_t ColorHash(int x, int y, int z) {
        uint32_t h = static_cast<uint32_t>(x) * 0x9E3779B1u;
        h ^= static_cast<uint32_t>(y) * 0x85EBCA77u;
        h ^= static_cast<uint32_t>(z) * 0xC2B2AE3Du;
        h ^= h >> 15; h *= 0x2C1B3C6Du;
        h ^= h >> 12; h *= 0x297A2D39u;
        h ^= h >> 15;
        return h;
    }

    float ColorNoise(int x, int y, int z) {
        return static_cast<float>(ColorHash(x, y, z) & 0x00FFFFFFu) / 16777215.0f;
    }

    // Cheap low-frequency value noise used for large biome colour patches.
    // It is deliberately smooth (bilinear) so grass colour changes across
    // dozens of blocks instead of looking like random per-block confetti.
    float BiomeNoise(int x, int z, int scale) {
        float fx = static_cast<float>(x) / static_cast<float>(scale);
        float fz = static_cast<float>(z) / static_cast<float>(scale);
        int x0 = static_cast<int>(std::floor(fx));
        int z0 = static_cast<int>(std::floor(fz));
        float tx = fx - static_cast<float>(x0);
        float tz = fz - static_cast<float>(z0);
        tx = tx * tx * (3.0f - 2.0f * tx);
        tz = tz * tz * (3.0f - 2.0f * tz);

        auto corner = [](int cx, int cz) {
            return static_cast<float>(ColorHash(cx, 91, cz) & 0xFFFFu) / 65535.0f;
        };
        float a = corner(x0, z0);
        float b = corner(x0 + 1, z0);
        float c = corner(x0, z0 + 1);
        float d = corner(x0 + 1, z0 + 1);
        return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
    }

    float Smooth01(float edge0, float edge1, float x) {
        if (edge1 <= edge0) return x >= edge1 ? 1.0f : 0.0f;
        float t = (x - edge0) / (edge1 - edge0);
        t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
        return t * t * (3.0f - 2.0f * t);
    }
}

// Continuous surface palette.
//
// Cube World does not switch texture at a biome edge: the ground colour drifts
// from grass into stone into snow.  The block TYPE still changes at a
// threshold (physics, texture slice), but the COLOUR is a smooth blend of the
// neighbouring palettes, which removes the hard diagonal seams.
XMFLOAT3 Chunk::BlendedSurfaceColor(int wx, int wz,
                                    const TerrainGenerator::TerrainSample& ts) {
    const float h     = ts.height;
    const float slope = ts.slope;

    // Weights mirror the thresholds in TerrainGenerator::SurfaceBlock, widened into
    // bands so the two sides of each boundary share intermediate colours.
    const float snowW  = Smooth01(77.0f, 87.0f, h);
    const float stoneW = (std::max)(Smooth01(0.45f, 1.00f, slope),
                                    Smooth01(66.0f, 82.0f, h));

    float wStone = stoneW * (1.0f - snowW);
    float wSnow  = snowW;
    float wGrass = 1.0f - wStone - wSnow;
    if (wGrass < 0.0f) wGrass = 0.0f;

    const int yTop = static_cast<int>(h);
    XMFLOAT3 grass = GetBlockColor(BlockType::Grass, wx, yTop, wz);
    XMFLOAT3 stone = GetBlockColor(BlockType::Stone, wx, yTop, wz);
    XMFLOAT3 snow  = GetBlockColor(BlockType::Snow, wx, yTop, wz);

    const float total = wGrass + wStone + wSnow;
    const float k = (total > 1e-4f) ? 1.0f / total : 0.0f;

    return {
        (grass.x * wGrass + stone.x * wStone + snow.x * wSnow) * k,
        (grass.y * wGrass + stone.y * wStone + snow.y * wSnow) * k,
        (grass.z * wGrass + stone.z * wStone + snow.z * wSnow) * k,
    };
}

XMFLOAT3 Chunk::GetBlockColor(BlockType type, int wx, int wy, int wz) {
    // Per-block variation keeps large flat voxel surfaces from looking like
    // plastic.  It is deterministic, so chunks always agree at the seams.
    float n = ColorNoise(wx, wy, wz) - 0.5f;

    switch (type) {
        case BlockType::Grass: {
            // Large, soft climate patches: deep forest green -> vivid meadow
            // -> dry golden savanna.  Cube World's biomes are readable from a
            // distance because their grass palettes are so distinct.
            float climate = BiomeNoise(wx, wz, 96);
            float t = std::clamp((climate - 0.12f) / 0.76f, 0.0f, 1.0f);
            // Cube World's grass is a warm yellow-green, not a pure green:
            // measured from its screenshots the ground sits around R/G 0.89.
            XMFLOAT3 deep = {0.260f, 0.440f, 0.090f};
            XMFLOAT3 lush = {0.460f, 0.600f, 0.130f};
            XMFLOAT3 dry  = {0.600f, 0.500f, 0.140f};
            XMFLOAT3 c;
            if (t < 0.55f) {
                float u = t / 0.55f;
                c = {deep.x + (lush.x - deep.x) * u,
                     deep.y + (lush.y - deep.y) * u,
                     deep.z + (lush.z - deep.z) * u};
            } else {
                float u = (t - 0.55f) / 0.45f;
                c = {lush.x + (dry.x - lush.x) * u,
                     lush.y + (dry.y - lush.y) * u,
                     lush.z + (dry.z - lush.z) * u};
            }
            return {c.x + n * 0.035f, c.y + n * 0.045f, c.z + n * 0.025f};
        }
        case BlockType::Dirt: {
            float strata = std::sin(static_cast<float>(wy) * 0.5f) * 0.03f;
            return {0.50f + strata + n * 0.03f, 0.35f + strata * 0.7f + n * 0.02f, 0.22f};
        }
        case BlockType::Stone: {
            // Sedimentary banding across elevations.
            float strata = std::sin(static_cast<float>(wy) * 0.40f) * 0.5f + 0.5f;
            XMFLOAT3 coolStone = {0.45f, 0.47f, 0.52f};
            XMFLOAT3 warmStone = {0.56f, 0.54f, 0.50f};
            return {
                coolStone.x * (1.0f - strata) + warmStone.x * strata + n * 0.035f,
                coolStone.y * (1.0f - strata) + warmStone.y * strata + n * 0.030f,
                coolStone.z * (1.0f - strata) + warmStone.z * strata + n * 0.030f
            };
        }
        case BlockType::DeepStone: {
            float strata = std::sin(static_cast<float>(wy) * 0.9f + static_cast<float>(wx) * 0.03f) * 0.5f + 0.5f;
            return {
                0.25f + strata * 0.06f + n * 0.025f,
                0.27f + strata * 0.06f + n * 0.025f,
                0.34f + strata * 0.07f + n * 0.025f
            };
        }
        case BlockType::Gravel: {
            float pebble = std::sin(static_cast<float>(wx) * 1.7f + static_cast<float>(wz) * 2.3f +
                                    static_cast<float>(wy) * 0.8f) * 0.5f + 0.5f;
            return {0.50f + pebble * 0.10f + n * 0.03f, 0.49f + pebble * 0.09f + n * 0.03f,
                    0.47f + pebble * 0.08f + n * 0.03f};
        }
        case BlockType::Snow:  return {0.80f + n * 0.04f, 0.85f + n * 0.03f, 0.92f + n * 0.02f};
        default: return {1.00f, 0.00f, 1.00f};
    }
}
