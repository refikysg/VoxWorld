#include "Chunk.h"
#include "BlockPalette.h"

#include <algorithm>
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
            m_surfaceColor[z * CHUNK_SIZE_X + x] = BlockPalette::BlendedSurfaceColor(wx, wz, ctx.terrain);
            SampleFoliage(terrain, wx, wz, maxY, ctx);
        }
    }

    BuildCanopyShade();
}

// Tree canopies are MagicaVoxel props, not blocks, so the block light grid
// cannot see them.  This bakes a soft column shadow under each tree footprint
// and the mesher multiplies skylight by it.  Block light is deliberately left
// alone, so a torch under a tree still works.
void Chunk::BuildCanopyShade() {
    m_canopyShade.fill(255);

    const int baseX = m_chunkX * CHUNK_SIZE_X;
    const int baseZ = m_chunkZ * CHUNK_SIZE_Z;

    for (const Foliage::Placement& p : m_foliage) {
        int fx = 0, fz = 0, fy = 0;
        Foliage::GetFootprint(p.model, p.yaw, fx, fz, fy);

        const float vs = Foliage::VoxelScale(p.model, Foliage::Detail::Near);
        const int worldFx = (std::max)(1, static_cast<int>(std::ceil(fx * vs)));
        const int worldFz = (std::max)(1, static_cast<int>(std::ceil(fz * vs)));
        const int worldFy = (std::max)(1, static_cast<int>(std::ceil(fy * vs)));

        // Ground cover is too short to cast a useful canopy shadow.
        if (worldFy < 4) continue;

        const float cx = static_cast<float>(p.x) + (worldFx - 1) * 0.5f;
        const float cz = static_cast<float>(p.z) + (worldFz - 1) * 0.5f;
        const float rx = (std::max)(0.75f, worldFx * 0.5f);
        const float rz = (std::max)(0.75f, worldFz * 0.5f);

        for (int dz = -1; dz <= worldFz; ++dz) {
            for (int dx = -1; dx <= worldFx; ++dx) {
                const int wx = p.x + dx;
                const int wz = p.z + dz;
                const int lx = wx - baseX;
                const int lz = wz - baseZ;
                if (static_cast<unsigned>(lx) >= CHUNK_SIZE_X ||
                    static_cast<unsigned>(lz) >= CHUNK_SIZE_Z)
                    continue;

                const float nx = (wx + 0.5f - cx) / rx;
                const float nz = (wz + 0.5f - cz) / rz;
                const float d  = std::sqrt(nx * nx + nz * nz);
                if (d > 1.12f) continue;

                const float shade = 0.58f + 0.34f * (std::min)(d, 1.0f);
                uint8_t& dst = m_canopyShade[lz * CHUNK_SIZE_X + lx];
                dst = (std::min)(dst, static_cast<uint8_t>(shade * 255.0f));
            }
        }
    }

    // Soften the footprint edge; without this the shadow ends on the block
    // grid and reads as a square stamped into the grass.
    const auto source = m_canopyShade;
    for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
        for (int x = 0; x < CHUNK_SIZE_X; ++x) {
            int sum = 0;
            for (int oz = -1; oz <= 1; ++oz) {
                for (int ox = -1; ox <= 1; ++ox) {
                    const int sx = std::clamp(x + ox, 0, CHUNK_SIZE_X - 1);
                    const int sz = std::clamp(z + oz, 0, CHUNK_SIZE_Z - 1);
                    sum += source[sz * CHUNK_SIZE_X + sx];
                }
            }
            m_canopyShade[z * CHUNK_SIZE_X + x] = static_cast<uint8_t>(sum / 9);
        }
    }
}

uint8_t Chunk::GetCanopyShade(int x, int z) const {
    if (static_cast<unsigned>(x) >= CHUNK_SIZE_X ||
        static_cast<unsigned>(z) >= CHUNK_SIZE_Z)
        return 255;
    return m_canopyShade[z * CHUNK_SIZE_X + x];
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

        // Foliage is not part of the block grid, so it takes the light of the
        // air cell just above its base.  Sampling exactly at the base can land
        // inside the one-block terrace lip that PlaceModel deliberately allows,
        // which reads as an opaque cell and turns the whole prop black.
        const int lx = p.x - m_chunkX * CHUNK_SIZE_X;
        const int lz = p.z - m_chunkZ * CHUNK_SIZE_Z;
        const int ly = std::clamp(p.y + 1, 0, CHUNK_SIZE_Y - 1);
        const uint8_t light = GetPackedLight(lx, ly, lz);

        Foliage::AppendModel(p, Foliage::VoxelScale(p.model, detail),
                             VoxelLight::SkyLevel(light) / 15.0f,
                             VoxelLight::BlockLevel(light) / 15.0f,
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

void Chunk::ApplyEdits(const EditMap& edits) {
    const int baseX = m_chunkX * CHUNK_SIZE_X;
    const int baseZ = m_chunkZ * CHUNK_SIZE_Z;

    bool dirty[CHUNK_SIZE_X * CHUNK_SIZE_Z] = {};
    bool any = false;

    for (const auto& [pos, type] : edits) {
        const int lx = pos.x - baseX;
        const int lz = pos.z - baseZ;
        if (lx < 0 || lx >= CHUNK_SIZE_X ||
            lz < 0 || lz >= CHUNK_SIZE_Z ||
            pos.y < 0 || pos.y >= CHUNK_SIZE_Y)
            continue;
        if (GetBlock(lx, pos.y, lz) == type) continue;

        SetBlock(lx, pos.y, lz, type);
        dirty[lz * CHUNK_SIZE_X + lx] = true;
        any = true;
    }

    if (!any) return;
    for (int z = 0; z < CHUNK_SIZE_Z; ++z)
        for (int x = 0; x < CHUNK_SIZE_X; ++x)
            if (dirty[z * CHUNK_SIZE_X + x])
                RecomputeColumnHeight(x, z);
}

void Chunk::RecomputeColumnHeight(int x, int z) {
    if (x < 0 || x >= CHUNK_SIZE_X || z < 0 || z >= CHUNK_SIZE_Z) return;
    int highest = 0;
    for (int y = CHUNK_SIZE_Y - 1; y >= 0; --y) {
        if (GetBlock(x, y, z) != BlockType::Air) {
            highest = y;
            break;
        }
    }
    m_heightMap[z * CHUNK_SIZE_X + x] = static_cast<int16_t>(highest);
}

uint8_t Chunk::GetPackedLight(int x, int y, int z) const {
    if (y < 0) return 0;
    if (y >= CHUNK_SIZE_Y)
        return VoxelLight::Pack(VoxelLight::kMaxLevel, 0);

    x = std::clamp(x, -LIGHT_PAD, CHUNK_SIZE_X + LIGHT_PAD - 1);
    z = std::clamp(z, -LIGHT_PAD, CHUNK_SIZE_Z + LIGHT_PAD - 1);
    return m_light[LightIndex(x, y, z)];
}

BlockType Chunk::GetNeighborBlock(int x, int y, int z, const TerrainGenerator& terrain,
                                  const EditMap* edits) const {
    if (y < 0) return BlockType::Stone;             // Below world: solid bedrock
    if (y >= CHUNK_SIZE_Y) return BlockType::Air;   // Above world: air

    // If voxel is inside this chunk, query local block storage
    if (x >= 0 && x < CHUNK_SIZE_X && z >= 0 && z < CHUNK_SIZE_Z) {
        return GetBlock(x, y, z);
    }

    // Border voxel in adjacent chunk: a placed/broken block wins over the
    // deterministic generator, then fall back to the generator.
    int wx = m_chunkX * CHUNK_SIZE_X + x;
    int wz = m_chunkZ * CHUNK_SIZE_Z + z;
    if (const BlockType* edit = FindEdit(edits, wx, y, wz)) return *edit;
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

