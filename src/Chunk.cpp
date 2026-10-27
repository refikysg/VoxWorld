#include "Chunk.h"
#include <cmath>
#include <cstdio>

using namespace DirectX;

// Face vertex offsets: 4 vertices per face in CCW winding order (viewed from outside in DX LH)
// Indices: (0, 1, 2) and (0, 2, 3)
static constexpr float FACE_VERTS[6][4][3] = {
    // +X face (Normal = 1, 0, 0)
    {{1,0,1}, {1,1,1}, {1,1,0}, {1,0,0}},
    // -X face (Normal = -1, 0, 0)
    {{0,0,0}, {0,1,0}, {0,1,1}, {0,0,1}},
    // +Y face (Normal = 0, 1, 0) - Top face
    {{0,1,1}, {0,1,0}, {1,1,0}, {1,1,1}},
    // -Y face (Normal = 0, -1, 0) - Bottom face
    {{0,0,0}, {0,0,1}, {1,0,1}, {1,0,0}},
    // +Z face (Normal = 0, 0, 1)
    {{0,0,1}, {0,1,1}, {1,1,1}, {1,0,1}},
    // -Z face (Normal = 0, 0, -1)
    {{1,0,0}, {1,1,0}, {0,1,0}, {0,0,0}},
};

static constexpr float FACE_NORMALS[6][3] = {
    { 1, 0, 0}, {-1, 0, 0},
    { 0, 1, 0}, { 0,-1, 0},
    { 0, 0, 1}, { 0, 0,-1},
};

static constexpr int FACE_DIR[6][3] = {
    { 1, 0, 0}, {-1, 0, 0},
    { 0, 1, 0}, { 0,-1, 0},
    { 0, 0, 1}, { 0, 0,-1},
};

// Slice in the procedural block-texture array.  The shader multiplies the
// sampled detail by the per-block vertex colour, so one texture works with
// every biome tint.
static float BlockTexId(BlockType type, int face) {
    switch (type) {
        case BlockType::Grass:
            if (face == 2) return 1.0f;   // top
            if (face == 3) return 3.0f;   // underside -> dirt
            return 2.0f;                  // side
        case BlockType::Dirt:         return 3.0f;
        case BlockType::Stone:        return 4.0f;
        case BlockType::DeepStone:    return 5.0f;
        case BlockType::Sand:         return 6.0f;
        case BlockType::Gravel:       return 7.0f;
        case BlockType::Snow:         return 8.0f;
        case BlockType::Cobblestone:  return 9.0f;
        case BlockType::DungeonBrick: return 10.0f;
        case BlockType::MossyBrick:   return 11.0f;
        case BlockType::MossStone:    return 12.0f;
        case BlockType::Wood:         return 13.0f;
        case BlockType::Leaves:       return 14.0f;
        case BlockType::AutumnLeaves: return 14.0f;
        case BlockType::PineLeaves:   return 15.0f;
        case BlockType::MossCarpet:   return 16.0f;
        case BlockType::GlowCrystal:  return 17.0f;
        case BlockType::Flower:       return 18.0f;
        case BlockType::GrassTuft:    return 19.0f;
        case BlockType::StairTread:   return 4.0f;
        case BlockType::WaterSolid:   return 0.0f; // flat slice: pure block colour
        default:                      return 0.0f; // flat white / emissive
    }
}

static DirectX::XMFLOAT2 FaceUV(int face, int v) {
    const float* p = FACE_VERTS[face][v];
    if (face == 2 || face == 3) return {p[0], p[2]};          // top / bottom
    if (face == 0 || face == 1) return {p[2], 1.0f - p[1]};   // east / west
    return {p[0], 1.0f - p[1]};                                // north / south
}

// Ambient occlusion neighbor voxel offsets for each face (6) and vertex (4):
// {side1, side2, corner}
static constexpr int AO_NEIGHBORS[6][4][3][3] = {
    { // Face 0 (+X)
        { {1,-1,0}, {1,0,1}, {1,-1,1} },
        { {1,1,0}, {1,0,1}, {1,1,1} },
        { {1,1,0}, {1,0,-1}, {1,1,-1} },
        { {1,-1,0}, {1,0,-1}, {1,-1,-1} },
    },
    { // Face 1 (-X)
        { {-1,-1,0}, {-1,0,-1}, {-1,-1,-1} },
        { {-1,1,0}, {-1,0,-1}, {-1,1,-1} },
        { {-1,1,0}, {-1,0,1}, {-1,1,1} },
        { {-1,-1,0}, {-1,0,1}, {-1,-1,1} },
    },
    { // Face 2 (+Y)
        { {-1,1,0}, {0,1,1}, {-1,1,1} },
        { {-1,1,0}, {0,1,-1}, {-1,1,-1} },
        { {1,1,0}, {0,1,-1}, {1,1,-1} },
        { {1,1,0}, {0,1,1}, {1,1,1} },
    },
    { // Face 3 (-Y)
        { {-1,-1,0}, {0,-1,-1}, {-1,-1,-1} },
        { {-1,-1,0}, {0,-1,1}, {-1,-1,1} },
        { {1,-1,0}, {0,-1,1}, {1,-1,1} },
        { {1,-1,0}, {0,-1,-1}, {1,-1,-1} },
    },
    { // Face 4 (+Z)
        { {-1,0,1}, {0,-1,1}, {-1,-1,1} },
        { {-1,0,1}, {0,1,1}, {-1,1,1} },
        { {1,0,1}, {0,1,1}, {1,1,1} },
        { {1,0,1}, {0,-1,1}, {1,-1,1} },
    },
    { // Face 5 (-Z)
        { {1,0,-1}, {0,-1,-1}, {1,-1,-1} },
        { {1,0,-1}, {0,1,-1}, {1,1,-1} },
        { {-1,0,-1}, {0,1,-1}, {-1,1,-1} },
        { {-1,0,-1}, {0,-1,-1}, {-1,-1,-1} },
    },
};

Chunk::Chunk(int cx, int cz)
    : m_chunkX(cx), m_chunkZ(cz)
{
    m_blocks.fill(BlockType::Air);
    m_heightMap.fill(0);
}

void Chunk::GenerateTerrain(const WorldNoise& worldNoise) {
    int worldXBase = m_chunkX * CHUNK_SIZE_X;
    int worldZBase = m_chunkZ * CHUNK_SIZE_Z;

    m_lights.clear();
    m_maxHeight = 0;
    m_foliage.clear();
    m_foliageCellX = WorldNoise::FloorDiv(worldXBase, FOLIAGE_CELL);
    m_foliageCellZ = WorldNoise::FloorDiv(worldZBase, FOLIAGE_CELL);

    // Each column's terrain, cave and dungeon profile is evaluated once and
    // reused for every vertical block in that column.
    for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
        int wz = worldZBase + z;
        for (int x = 0; x < CHUNK_SIZE_X; ++x) {
            int wx = worldXBase + x;
            WorldNoise::ColumnContext ctx = worldNoise.GetColumnContextAt(wx, wz);

            int maxY = static_cast<int>(std::clamp(ctx.terrain.height, 1.0f, 255.0f));
            int maxWaterY = static_cast<int>(std::clamp(ctx.terrain.waterHeight, 0.0f, 255.0f));
            m_waterHeight[z * CHUNK_SIZE_X + x] = ctx.terrain.waterHeight;
            // Terrain plus water only: trees and ground cover are separate
            // MagicaVoxel models, so no block data is generated above these.
            int topY = (std::max)(maxY, maxWaterY);
            topY = (std::min)(topY, CHUNK_SIZE_Y - 1);

            int highestSolid = 0;

            for (int y = 0; y <= topY; ++y) {
                if (y == 0) {
                    SetBlock(x, 0, z, BlockType::Stone);
                    continue;
                }

                BlockType block = worldNoise.GetBlockType(wx, y, wz, ctx);
                SetBlock(x, y, z, block);

                if (block != BlockType::Air && !IsDecoration(block)) {
                    highestSolid = (std::max)(highestSolid, y);
                }
                if (IsEmissiveBlock(block)) {
                    AddBlockLight(wx, y, wz, block);
                }
            }

            m_heightMap[z * CHUNK_SIZE_X + x] = static_cast<int16_t>(highestSolid);
            m_surfaceColor[z * CHUNK_SIZE_X + x] = BlendedSurfaceColor(wx, wz, ctx.terrain);
            SampleFoliage(worldNoise, wx, wz, maxY, maxWaterY, ctx);
        }
    }
}

// One decoration per surface column (sparse enough to read as a meadow).
// A model is wider than a voxel, so ownership is decided by a 16-block cell:
// the chunk containing the model's minimum corner emits it, which keeps
// models from being duplicated or clipped at chunk seams.
// One decoration per surface cell.  A model is a static prop: it does not
// deform to the terrain, so it must only be placed where the neighbouring
// columns stand at the same height.  On a slope a rigid 6-block-wide model
// would either hover over the downhill side or sink into the uphill side.
// Deciding per world cell (and staying clear of tree cells) keeps this
// deterministic and identical from every chunk, so seams stay clean.
void Chunk::SampleFoliage(const WorldNoise& worldNoise, int wx, int wz,
                          int maxY, int maxWaterY,
                          const WorldNoise::ColumnContext& ctx) {
    if (maxWaterY > maxY + 1) return;          // underwater
    if (maxY + 1 >= CHUNK_SIZE_Y) return;

    // Density: a hash roll decides whether this column carries a decoration.
    // Models are small enough (and the corner gate strict enough) that two
    // cannot collide in practice, so no per-cell exclusivity is needed.
    {
        uint32_t h = static_cast<uint32_t>(wx) * 0x9E3779B1u ^
                     static_cast<uint32_t>(wz) * 0x85EBCA77u ^ 0x00C0FFEEu;
        h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12;
        if (h % 100u >= FOLIAGE_DENSITY) return;
    }

    const WorldNoise::TerrainSample& ts = ctx.terrain;

    // What the decoration would stand on.  Vegetation needs soil: grass,
    // flowers, plants and bushes must not sprout from beach or desert sand.
    const BlockType surface = worldNoise.GetBlockType(wx, maxY, wz, ctx);
    const bool onGrass = surface == BlockType::Grass;
    const bool onSandOrGravel = surface == BlockType::Sand ||
                                surface == BlockType::Gravel;

    const int treeCellX = WorldNoise::FloorDiv(wx, Foliage::TREE_CELL);
    const int treeCellZ = WorldNoise::FloorDiv(wz, Foliage::TREE_CELL);

    // Trees come from their own lattice.  A tree cell places exactly one
    // model at its hash-picked anchor column, and no ground cover grows
    // inside a tree cell so props never poke through a trunk.
    uint8_t treeYaw = 0;
    Foliage::Model treeModel = Foliage::PickTreeModel(treeCellX, treeCellZ,
                                                      ts.riverFactor, ts.height,
                                                      treeYaw);
    if (treeModel != Foliage::Model_Count) {
        uint32_t cellHash = static_cast<uint32_t>(treeCellX) * 0x9E3779B1u ^
                            static_cast<uint32_t>(treeCellZ) * 0x85EBCA77u;
        cellHash ^= cellHash >> 15;
        const int anchorX = treeCellX * Foliage::TREE_CELL +
                            static_cast<int>(cellHash % Foliage::TREE_CELL);
        const int anchorZ = treeCellZ * Foliage::TREE_CELL +
                            static_cast<int>((cellHash >> 8) % Foliage::TREE_CELL);
        // A tree only takes root in soil, never in sand or gravel.
        if (wx == anchorX && wz == anchorZ && onGrass) {
            PlaceModel(worldNoise, treeModel, treeYaw, 1.0f, wx, wz, maxY, ctx);
        }
        return;   // ground cover never shares a tree cell
    }

    uint8_t yaw = 0;
    float tint = 1.0f;
    Foliage::Model model = Foliage::PickSurfaceModel(wx, wz, ts.riverFactor,
                                                     ts.height, yaw, tint);
    if (model == Foliage::Model_Count) return;

    // Only decorate natural ground, and only with things that belong there:
    // vegetation on grass, rocks on grass/sand/gravel.
    if (!onGrass && !(onSandOrGravel && Foliage::IsRockModel(model))) return;

    // Nothing may stick out of a tree.
    if (worldNoise.GetBlockType(wx, maxY + 1, wz, ctx) != BlockType::Air)
        return;

    PlaceModel(worldNoise, model, yaw, tint, wx, wz, maxY, ctx);
}

// Grounding, slope rejection and chunk ownership for one model.  Shared by
// the tree lattice and the ground-cover scatter so both obey the same rules.
void Chunk::PlaceModel(const WorldNoise& worldNoise, Foliage::Model model,
                       uint8_t yaw, float tint, int wx, int wz, int maxY,
                       const WorldNoise::ColumnContext& ctx) {
    const WorldNoise::TerrainSample& ts = ctx.terrain;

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
        WorldNoise::TerrainSample s = worldNoise.GetTerrainSample(
            static_cast<float>(c[0]) + 0.5f, static_cast<float>(c[1]) + 0.5f);
        if (std::abs(s.height - ts.height) > 1.01f) return;
        if (s.waterHeight > s.height + 1.0f) return;   // shoreline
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
    const int ownerCellX = WorldNoise::FloorDiv(p.x, FOLIAGE_CELL);
    const int ownerCellZ = WorldNoise::FloorDiv(p.z, FOLIAGE_CELL);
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

ChunkMeshData Chunk::BuildMesh(const WorldNoise& worldNoise) const {
    ChunkMeshData mesh;
    mesh.chunkX = m_chunkX;
    mesh.chunkZ = m_chunkZ;

    float worldXBase = static_cast<float>(m_chunkX * CHUNK_SIZE_X);
    float worldZBase = static_cast<float>(m_chunkZ * CHUNK_SIZE_Z);

    // Cube World water is a grid of solid water *blocks*: flat tops plus a
    // visible vertical side wherever the surface steps down to a lower
    // column.  The old code warped every corner to a continuous surface
    // height, producing a smooth sheet and needing a bespoke side-wall
    // suppression pass.  Water now meshes like any other block.

    // ---- Neighbour planes ------------------------------------------------
    // Meshing needs the blocks just outside this chunk's six faces, and the
    // every-second-voxel AO probes one cell further out still.  The old
    // per-voxel lookup rebuilt the entire column profile (terrain, cave and
    // dungeon evaluation) for every probe, which dominated mesh build time.
    // These planes are filled in column order, so each column profile is
    // evaluated once and every face plus its AO corners become table reads.
    // Plane (cx,cz) covers the chunk-local column (cx,cz) for all y, so the
    // mesh can query any cell in [-1, 17] on both axes without special cases.
    // The generator memoises complete terrain samples, so the neighbour and
    // AO probes below reuse the river evaluation of the most recently sampled
    // columns instead of recomputing it for every voxel.
    auto sampleBlock = [&](int x, int y, int z) -> BlockType {
        return GetNeighborBlock(x, y, z, worldNoise);
    };

    auto occludes = [](BlockType b) {
        // Invisible stair headers must not darken their neighbours either.
        if (IsStairHeader(b)) return false;
        return b != BlockType::Air && b != BlockType::Water && !IsDecoration(b);
    };

    // Emits a small inset box centred on (cx,cy,cz) in world space.  Used for
    // torches, crystals, mushrooms and moss mats so props read as objects in
    // the room instead of full-size glowing blocks.
    auto addInsetBox = [&](float cx, float cy, float cz,
                           float sx, float sy, float sz,
                           XMFLOAT3 color, float material, float skylight,
                           float texId) {
        for (int face = 0; face < 6; ++face) {
            uint32_t baseIdx = static_cast<uint32_t>(mesh.vertices.size());
            for (int v = 0; v < 4; ++v) {
                Vertex vert;
                vert.position = {
                    cx + (FACE_VERTS[face][v][0] - 0.5f) * sx,
                    cy + (FACE_VERTS[face][v][1] - 0.5f) * sy,
                    cz + (FACE_VERTS[face][v][2] - 0.5f) * sz
                };
                vert.normal   = { FACE_NORMALS[face][0], FACE_NORMALS[face][1],
                                  FACE_NORMALS[face][2] };
                vert.color    = color;
                vert.ao       = 1.0f;
                vert.skylight = skylight;
                vert.material = material;
                vert.texId    = texId;
                vert.uv       = FaceUV(face, v);
                mesh.vertices.push_back(vert);
            }
            mesh.indices.push_back(baseIdx + 0);
            mesh.indices.push_back(baseIdx + 1);
            mesh.indices.push_back(baseIdx + 2);
            mesh.indices.push_back(baseIdx + 0);
            mesh.indices.push_back(baseIdx + 2);
            mesh.indices.push_back(baseIdx + 3);
        }
    };

    // Two crossed, alpha-tested quads.  Used for grass tufts and flowers;
    // both faces are emitted so the player can walk around them.
    auto addCross = [&](float cx, float cy, float cz, float width, float height,
                        float texId, XMFLOAT3 color, float skylight) {
        auto plane = [&](float ax, float az, float bx, float bz) {
            XMFLOAT3 p[4] = {
                {cx + ax, cy,       cz + az},
                {cx + bx, cy,       cz + bz},
                {cx + bx, cy + height, cz + bz},
                {cx + ax, cy + height, cz + az}
            };
            XMFLOAT2 uvs[4] = {{0,0}, {1,0}, {1,1}, {0,1}};
            uint32_t baseIdx = static_cast<uint32_t>(mesh.vertices.size());
            for (int v = 0; v < 4; ++v) {
                Vertex vert;
                vert.position = p[v];
                vert.normal   = {0.0f, 1.0f, 0.0f};
                vert.color    = color;
                vert.ao       = 1.0f;
                vert.skylight = skylight;
                vert.material = 0.0f;
                vert.texId    = texId;
                vert.uv       = uvs[v];
                mesh.vertices.push_back(vert);
            }
            mesh.indices.push_back(baseIdx + 0);
            mesh.indices.push_back(baseIdx + 1);
            mesh.indices.push_back(baseIdx + 2);
            mesh.indices.push_back(baseIdx + 0);
            mesh.indices.push_back(baseIdx + 2);
            mesh.indices.push_back(baseIdx + 3);
            // Back facing copy.
            mesh.indices.push_back(baseIdx + 0);
            mesh.indices.push_back(baseIdx + 2);
            mesh.indices.push_back(baseIdx + 1);
            mesh.indices.push_back(baseIdx + 0);
            mesh.indices.push_back(baseIdx + 3);
            mesh.indices.push_back(baseIdx + 2);
        };
        plane(-width * 0.5f, -width * 0.5f, width * 0.5f, width * 0.5f);
        plane( width * 0.5f, -width * 0.5f, -width * 0.5f, width * 0.5f);
    };

    for (int y = 0; y < CHUNK_SIZE_Y; ++y) {
        for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
            for (int x = 0; x < CHUNK_SIZE_X; ++x) {
                BlockType block = GetBlock(x, y, z);
                if (block == BlockType::Air || IsStairHeader(block))
                    continue;

                int wx = m_chunkX * CHUNK_SIZE_X + x;
                int wz = m_chunkZ * CHUNK_SIZE_Z + z;
                XMFLOAT3 baseColor = GetBlockColor(block, wx, y, wz);

                // The top block of a column takes the continuously blended
                // surface colour.  Block types still change at a threshold,
                // but the colour drifts across it, which is what removes the
                // hard grass/stone and grass/sand seams.
                const int colIdx = z * CHUNK_SIZE_X + x;
                if (y >= m_heightMap[colIdx] - 1 &&
                    (block == BlockType::Grass || block == BlockType::Sand ||
                     block == BlockType::Gravel || block == BlockType::Stone ||
                     block == BlockType::Snow)) {
                    baseColor = m_surfaceColor[colIdx];
                }
                float material  = GetBlockMaterial(block);

                // Glowing crystals and braziers are rendered as small inset
                // cubes rather than full 1x1 blocks.  That single change makes
                // them read as lanterns / gems instead of giant glowing
                // cubes, and gives dungeon walls much more depth.
                if (block == BlockType::GlowCrystal || block == BlockType::Brazier) {
                    float size = (block == BlockType::GlowCrystal) ? 0.42f : 0.34f;
                    addInsetBox(worldXBase + x + 0.5f, static_cast<float>(y) + 0.5f,
                                worldZBase + z + 0.5f, size, size, size,
                                baseColor, 2.0f, 0.5f, 0.0f);
                    continue;
                }

                // Veloren-style cave mushrooms: a slim pale stalk under a
                // two-tier glowing cap.  One voxel can therefore read as a
                // complete mushroom instead of a block.
                if (block == BlockType::GlowMushroom) {
                    uint32_t h = static_cast<uint32_t>(wx * 73856093) ^
                                 static_cast<uint32_t>(wz * 19349663) ^
                                 static_cast<uint32_t>(y * 83492791);
                    float leanX = ((h & 7u) - 3.0f) * 0.012f;
                    float leanZ = (((h >> 3) & 7u) - 3.0f) * 0.012f;
                    XMFLOAT3 stemColor = {0.72f, 0.80f, 0.62f};
                    addInsetBox(worldXBase + x + 0.5f + leanX,
                                static_cast<float>(y) + 0.30f,
                                worldZBase + z + 0.5f + leanZ,
                                0.11f, 0.60f, 0.11f, stemColor, 0.0f, 0.25f, 0.0f);
                    addInsetBox(worldXBase + x + 0.5f + leanX,
                                static_cast<float>(y) + 0.68f,
                                worldZBase + z + 0.5f + leanZ,
                                0.58f, 0.20f, 0.58f, baseColor, 2.0f, 0.25f, 0.0f);
                    addInsetBox(worldXBase + x + 0.5f + leanX,
                                static_cast<float>(y) + 0.83f,
                                worldZBase + z + 0.5f + leanZ,
                                0.38f, 0.16f, 0.38f, baseColor, 2.0f, 0.25f, 0.0f);
                    continue;
                }

                // Moss carpets are flat mats: a thin, walk-through layer that
                // turns grey cave floors into damp green grottoes.
                if (block == BlockType::MossCarpet) {
                    addInsetBox(worldXBase + x + 0.5f, static_cast<float>(y) + 0.09f,
                                worldZBase + z + 0.5f, 0.94f, 0.16f, 0.94f,
                                baseColor, 0.0f, 0.28f, 16.0f);
                    continue;
                }

                // Flower and GrassTuft blocks are legacy: ground cover is now
                // real MagicaVoxel geometry (see Chunk::BuildFoliageMesh), so
                // these billboard quads are only a fallback for old data.
                if (block == BlockType::Flower || block == BlockType::GrassTuft) {
                    continue;
                }

                // Stair treads are 1-block-thick steps.  Their sides are
                // always buried in the shaft wall or hidden by the header
                // below, so only the top surface needs geometry.
                if (block == BlockType::StairTread) {
                    uint32_t baseIdx = static_cast<uint32_t>(mesh.vertices.size());
                    for (int v = 0; v < 4; ++v) {
                        Vertex vert;
                        vert.position = {
                            worldXBase + x + FACE_VERTS[2][v][0],
                            static_cast<float>(y) + 1.0f,
                            worldZBase + z + FACE_VERTS[2][v][2]
                        };
                        vert.normal    = {0.0f, 1.0f, 0.0f};
                        vert.color     = baseColor;
                        vert.ao        = 1.0f;
                        vert.skylight  = 0.5f;
                        vert.material  = 0.0f;
                        vert.texId     = 4.0f;
                        vert.uv        = FaceUV(2, v);
                        mesh.vertices.push_back(vert);
                    }
                    mesh.indices.push_back(baseIdx + 0);
                    mesh.indices.push_back(baseIdx + 1);
                    mesh.indices.push_back(baseIdx + 2);
                    mesh.indices.push_back(baseIdx + 0);
                    mesh.indices.push_back(baseIdx + 2);
                    mesh.indices.push_back(baseIdx + 3);
                    continue;
                }

                // Check each of 6 faces
                for (int face = 0; face < 6; ++face) {
                    int nx = x + FACE_DIR[face][0];
                    int ny = y + FACE_DIR[face][1];
                    int nz = z + FACE_DIR[face][2];

                    BlockType neighbor = sampleBlock(nx, ny, nz);
                    if (block == BlockType::Water) {
                        // Cube World water: a flat top plus a side wherever it
                        // meets air.  Sides only appear above a lower column
                        // (a step) or at the shore, so a level river stays a
                        // clean single surface and a stepped one reads as
                        // stacked blocks.
                        if (face == 2) {          // top
                            if (neighbor != BlockType::Air) continue;
                        } else if (face == 3) {   // bottom
                            continue;
                        } else {                  // sides
                            if (neighbor != BlockType::Air) continue;
                            // If water also sits directly above this cell,
                            // its side is interior and would only add seams.
                            if (sampleBlock(x, y + 1, z) == BlockType::Water)
                                continue;
                        }
                    } else if (!ShouldEmitFace(block, neighbor)) {
                        continue;
                    }

                    // Minecraft-style per-face materials: grass blocks show a
                    // muted grassy-dirt side instead of bright green cliffs,
                    // and snow-capped rock reveals stone on vertical faces.
                    XMFLOAT3 color = baseColor;
                    float faceNy = FACE_NORMALS[face][1];
                    if (block == BlockType::Grass) {
                        if (faceNy < 0) {
                            color = GetBlockColor(BlockType::Dirt, wx, y, wz);
                        } else if (faceNy == 0) {
                            // Cube World terraces have a grassy lip: keep the
                            // vertical face close to the top colour but a
                            // touch brighter to compensate for losing the sun.
                            XMFLOAT3 grass = baseColor;
                            color = {
                                (std::min)(grass.x * 1.28f, 1.0f),
                                (std::min)(grass.y * 1.22f, 1.0f),
                                (std::min)(grass.z * 1.24f, 1.0f)
                            };
                        }
                    } else if (block == BlockType::Snow && faceNy <= 0) {
                        XMFLOAT3 stone = GetBlockColor(BlockType::Stone, wx, y, wz);
                        color = { stone.x * 1.15f, stone.y * 1.15f, stone.z * 1.18f };
                    }

                    uint32_t baseIdx = static_cast<uint32_t>(mesh.vertices.size());

                    // Compute AO for each of the 4 vertices
                    float aoVal[4];
                    for (int v = 0; v < 4; ++v) {
                        if (block == BlockType::Water) {
                            // Water does not receive harsh vertex AO
                            aoVal[v] = 1.0f;
                        } else {
                            bool s1 = occludes(sampleBlock(x + AO_NEIGHBORS[face][v][0][0],
                                                           y + AO_NEIGHBORS[face][v][0][1],
                                                           z + AO_NEIGHBORS[face][v][0][2]));
                            bool s2 = occludes(sampleBlock(x + AO_NEIGHBORS[face][v][1][0],
                                                           y + AO_NEIGHBORS[face][v][1][1],
                                                           z + AO_NEIGHBORS[face][v][1][2]));
                            bool cr = occludes(sampleBlock(x + AO_NEIGHBORS[face][v][2][0],
                                                           y + AO_NEIGHBORS[face][v][2][1],
                                                           z + AO_NEIGHBORS[face][v][2][2]));

                            int aoLevel;
                            if (s1 && s2) {
                                aoLevel = 0;
                            } else {
                                aoLevel = 3 - (static_cast<int>(s1) + static_cast<int>(s2) + static_cast<int>(cr));
                            }

                            // Softer contact shadows.  The old 0.38 floor
                            // turned every 1-block terrace edge into a black
                            // fin; voxel worlds need readable shaded sides.
                            static constexpr float AO_TABLE[4] = { 0.70f, 0.83f, 0.94f, 1.0f };
                            aoVal[v] = AO_TABLE[aoLevel];
                        }
                    }

                    // Grass terraces are the dominant ground feature.  Strong
                    // corner AO on a one-block riser turns it into a dark
                    // triangular shard; keep grassy vertical faces evenly lit
                    // so the plateau edges read as soft steps.
                    if (faceNy == 0 && (block == BlockType::Grass || block == BlockType::Snow)) {
                        for (int v = 0; v < 4; ++v)
                            aoVal[v] = 1.0f;
                    }

                    // Minecraft Skylight calculation:
                    // Checks if the face vertex is exposed to open sky (or how deep it is under an overhang/ceiling)
                    float faceSkyLight = 1.0f;
                    {
                        int checkX = std::clamp(nx, 0, CHUNK_SIZE_X - 1);
                        int checkZ = std::clamp(nz, 0, CHUNK_SIZE_Z - 1);
                        int highestSolidInCol = m_heightMap[checkZ * CHUNK_SIZE_X + checkX];
                        if (ny < highestSolidInCol) {
                            // Under solid blocks: skylight attenuates with depth
                            // like Minecraft light levels.  The stronger falloff
                            // makes deep caves genuinely dark, so the new glowing
                            // crystals and lava pools read as light sources.
                            int depthUnderCeiling = highestSolidInCol - ny;
                            float clamped = 1.0f - (depthUnderCeiling * 0.18f);
                            faceSkyLight = clamped > 0.03f ? clamped : 0.03f;
                        }
                    }

                    // Add 4 vertices
                    for (int v = 0; v < 4; ++v) {
                        Vertex vert;
                        // A blocky top surface: every water cube keeps its own
                        // flat top, so rivers read as stacked voxels.
                        float vertexY = static_cast<float>(y) + FACE_VERTS[face][v][1];
                        vert.position = {
                            worldXBase + x + FACE_VERTS[face][v][0],
                            vertexY,
                            worldZBase + z + FACE_VERTS[face][v][2]
                        };
                        vert.normal = {
                            FACE_NORMALS[face][0],
                            FACE_NORMALS[face][1],
                            FACE_NORMALS[face][2]
                        };
                        vert.color    = color;
                        vert.ao       = aoVal[v];
                        vert.skylight = faceSkyLight;
                        vert.material = material;
                        vert.texId    = BlockTexId(block, face);
                        vert.uv       = FaceUV(face, v);
                        mesh.vertices.push_back(vert);
                    }

                    // Quad triangulation: flip diagonal if (ao0 + ao2 > ao1 + ao3) to avoid anisotropic shading artifacts
                    if (aoVal[0] + aoVal[2] > aoVal[1] + aoVal[3]) {
                        mesh.indices.push_back(baseIdx + 0);
                        mesh.indices.push_back(baseIdx + 1);
                        mesh.indices.push_back(baseIdx + 2);
                        mesh.indices.push_back(baseIdx + 0);
                        mesh.indices.push_back(baseIdx + 2);
                        mesh.indices.push_back(baseIdx + 3);
                    } else {
                        mesh.indices.push_back(baseIdx + 1);
                        mesh.indices.push_back(baseIdx + 2);
                        mesh.indices.push_back(baseIdx + 3);
                        mesh.indices.push_back(baseIdx + 1);
                        mesh.indices.push_back(baseIdx + 3);
                        mesh.indices.push_back(baseIdx + 0);
                    }
                }
            }
        }
    }

    return mesh;
}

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

BlockType Chunk::GetNeighborBlock(int x, int y, int z, const WorldNoise& worldNoise) const {
    if (y < 0) return BlockType::Stone;                 // Below world: solid bedrock
    if (y >= CHUNK_SIZE_Y) return BlockType::Air;      // Above world: air

    // If voxel is inside this chunk, query local block storage
    if (x >= 0 && x < CHUNK_SIZE_X && z >= 0 && z < CHUNK_SIZE_Z) {
        return GetBlock(x, y, z);
    }

    // Border voxel in adjacent chunk: query deterministic world generation
    int wx = m_chunkX * CHUNK_SIZE_X + x;
    int wz = m_chunkZ * CHUNK_SIZE_Z + z;
    return worldNoise.GetVoxelAt(wx, y, wz);
}

bool Chunk::ShouldEmitFace(BlockType current, BlockType neighbor) {
    if (current == BlockType::Air) return false;
    // Stair headers are solid for walkability but never drawn: a stair face
    // only exists where it is adjacent to open air (the shaft well).
    if (IsStairHeader(current)) return false;
    // ...which means a header must also never *occlude* a neighbour: culling a
    // wall face against an invisible block punched holes in the stairwell and
    // let the sky show through the landscape.
    if (IsStairHeader(neighbor)) return true;
    // Fixtures and plants are drawn as small inset props; the solid block
    // behind them still needs its face, and they must not occlude AO.
    if (IsDecoration(neighbor) || IsPlant(current) || IsPlant(neighbor))
        return true;
    if (current == BlockType::Water) {
        // Water face is only visible against Air or against a solid blue
        // water block, where the fluid meets a raised river section.
        return neighbor == BlockType::Air || neighbor == BlockType::WaterSolid;
    }
    // Solid block (Grass, Dirt, Stone, Sand...) is visible against Air, Water,
    // or a solid water block.
    return neighbor == BlockType::Air || neighbor == BlockType::Water ||
           neighbor == BlockType::WaterSolid;
}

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
// from grass into sand into stone.  The block TYPE still changes at a
// threshold (physics, texture slice), but the COLOUR is a smooth blend of the
// neighbouring palettes, which removes the hard diagonal seams.
XMFLOAT3 Chunk::BlendedSurfaceColor(int wx, int wz,
                                    const WorldNoise::TerrainSample& ts) {
    const float h     = ts.height;
    const float slope = ts.slope;
    const float river = ts.riverFactor;

    // Weights mirror the thresholds in WorldNoise::SurfaceBlock, widened into
    // bands so the two sides of each boundary share intermediate colours.
    const float snowW  = Smooth01(77.0f, 87.0f, h);
    const float stoneW = (std::max)(Smooth01(0.45f, 1.00f, slope),
                                    Smooth01(66.0f, 82.0f, h));
    // Beach/sand tint only exists because of a waterline.  With water switched
    // off there is no shoreline, so the low basins stop reading as sandy.
    const float wetW = WorldNoise::ENABLE_WATER
        ? (std::max)(Smooth01(0.02f, 0.30f, river),
                     1.0f - Smooth01(44.0f, 52.0f, h))
        : 0.0f;

    float wStone = stoneW * (1.0f - snowW);
    float wSand  = wetW * (1.0f - stoneW) * (1.0f - snowW);
    float wSnow  = snowW;
    float wGrass = 1.0f - wStone - wSand - wSnow;
    if (wGrass < 0.0f) wGrass = 0.0f;

    const int yTop = static_cast<int>(h);
    XMFLOAT3 grass = GetBlockColor(BlockType::Grass, wx, yTop, wz);
    XMFLOAT3 sand  = GetBlockColor(BlockType::Sand, wx, yTop, wz);
    XMFLOAT3 stone = GetBlockColor(BlockType::Stone, wx, yTop, wz);
    XMFLOAT3 snow  = GetBlockColor(BlockType::Snow, wx, yTop, wz);

    const float total = wGrass + wSand + wStone + wSnow;
    const float k = (total > 1e-4f) ? 1.0f / total : 0.0f;

    return {
        (grass.x * wGrass + sand.x * wSand + stone.x * wStone + snow.x * wSnow) * k,
        (grass.y * wGrass + sand.y * wSand + stone.y * wStone + snow.y * wSnow) * k,
        (grass.z * wGrass + sand.z * wSand + stone.z * wStone + snow.z * wSnow) * k,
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
            // The old palette was far too green (R/G 0.50), which is what made
            // the world read cool and minty next to the reference.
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
        case BlockType::Sand: {
            // Warm golden shore sand: grey beaches made the rivers read as
            // concrete-lined canals in the old palette.
            return {0.64f + n * 0.030f, 0.55f + n * 0.026f, 0.34f + n * 0.020f};
        }
        case BlockType::Gravel: {
            float pebble = std::sin(static_cast<float>(wx) * 1.7f + static_cast<float>(wz) * 2.3f +
                                    static_cast<float>(wy) * 0.8f) * 0.5f + 0.5f;
            return {0.50f + pebble * 0.10f + n * 0.03f, 0.49f + pebble * 0.09f + n * 0.03f,
                    0.47f + pebble * 0.08f + n * 0.03f};
        }
        case BlockType::Water: return {0.045f, 0.24f, 0.52f}; // Deep river blue
        case BlockType::WaterSolid:
            // Above-baseline river blocks must be visually indistinguishable
            // from real water ("blue to mimic water"), so they share the exact
            // fluid colour and the fluid shader.
            return {0.045f, 0.24f, 0.52f};
        case BlockType::Lava:  return {1.00f, 0.36f, 0.06f}; // Molten orange
        case BlockType::Snow:  return {0.80f + n * 0.04f, 0.85f + n * 0.03f, 0.92f + n * 0.02f};
        case BlockType::Cobblestone: {
            float cobble = std::sin(static_cast<float>(wx) * 2.1f + static_cast<float>(wy) * 1.3f +
                                    static_cast<float>(wz) * 1.7f) * 0.5f + 0.5f;
            return {0.38f + cobble * 0.08f, 0.38f + cobble * 0.08f, 0.40f + cobble * 0.08f};
        }
        case BlockType::DungeonBrick: {
            // Neutral warm-grey masonry: it reads as stone under both the
            // orange sconce light and the cool cave ambient, instead of
            // turning mauve.
            float brick = static_cast<float>(ColorHash(wx / 2, wy, wz / 2) & 3u) * 0.016f;
            return {0.30f + brick + n * 0.04f,
                    0.29f + brick + n * 0.04f,
                    0.28f + brick + n * 0.04f};
        }
        case BlockType::MossyBrick: {
            return {0.145f + n * 0.03f, 0.215f + n * 0.04f, 0.15f + n * 0.03f};
        }
        case BlockType::GlowCrystal: {
            return {0.45f, 0.90f, 1.00f};
        }
        case BlockType::GlowMushroom: {
            // A small palette of bioluminescent caps (teal, azure, violet,
            // acid green) keeps a mushroom grove from looking cloned.
            static const XMFLOAT3 caps[4] = {
                {0.35f, 0.95f, 0.70f}, {0.30f, 0.72f, 1.00f},
                {0.68f, 0.50f, 1.00f}, {0.68f, 0.95f, 0.38f}
            };
            return caps[ColorHash(wx, wy, wz) & 3u];
        }
        case BlockType::MossCarpet: {
            return {0.16f + n * 0.03f, 0.38f + n * 0.05f, 0.14f + n * 0.03f};
        }
        case BlockType::MossStone: {
            float moss = std::sin(static_cast<float>(wx) * 0.9f +
                                  static_cast<float>(wz) * 0.7f) * 0.5f + 0.5f;
            return {0.22f + moss * 0.05f + n * 0.02f,
                    0.30f + moss * 0.06f + n * 0.03f,
                    0.21f + moss * 0.03f + n * 0.02f};
        }
        case BlockType::Wood: {
            return {0.33f + n * 0.035f, 0.23f + n * 0.025f, 0.13f + n * 0.02f};
        }
        case BlockType::Leaves: {
            float tint = static_cast<float>(ColorHash(wx / 2, wy / 2, wz / 2) & 15u) * 0.007f;
            return {0.135f + tint * 0.55f + n * 0.030f,
                    0.405f + tint + n * 0.045f,
                    0.110f + tint * 0.35f + n * 0.025f};
        }
        case BlockType::PineLeaves: {
            float tint = static_cast<float>(ColorHash(wx / 2, wy / 2, wz / 2) & 15u) * 0.005f;
            return {0.085f + n * 0.022f, 0.315f + tint + n * 0.035f,
                    0.125f + n * 0.022f};
        }
        case BlockType::AutumnLeaves: {
            float tint = static_cast<float>(ColorHash(wx / 2, wy / 2, wz / 2) & 15u) * 0.010f;
            return {0.720f + tint + n * 0.045f,
                    0.315f + tint * 0.45f + n * 0.035f,
                    0.070f + n * 0.022f};
        }
        case BlockType::Flower: {
            static const XMFLOAT3 petals[4] = {
                {0.92f, 0.78f, 0.22f}, {0.90f, 0.90f, 0.86f},
                {0.82f, 0.28f, 0.30f}, {0.55f, 0.55f, 0.92f}
            };
            return petals[ColorHash(wx, wy, wz) & 3u];
        }
        case BlockType::GrassTuft: {
            XMFLOAT3 g = GetBlockColor(BlockType::Grass, wx, wy, wz);
            return {g.x * 0.86f, g.y * 0.92f, g.z * 0.82f};
        }
        case BlockType::Brazier: {
            return {1.00f, 0.36f, 0.06f};
        }
        case BlockType::StairTread:
        case BlockType::StairHeader: {
            uint32_t h = ColorHash(wx, wy, wz) & 3u;
            float tone = static_cast<float>(h) * 0.018f;
            return {0.50f + tone, 0.48f + tone, 0.45f + tone};
        }
        default: return {1.00f, 0.00f, 1.00f};
    }
}

float Chunk::GetBlockMaterial(BlockType type) {
    switch (type) {
        case BlockType::Water:       return 1.0f; // animated + specular water
        // WaterSolid is solid for collision, but drawn with the water shader so
        // a raised river section is pixel-identical to the fluid it continues
        // from.  Cube World does the same: you cannot tell visually, you find
        // out by walking on it.
        case BlockType::WaterSolid:  return 1.0f;
        case BlockType::Lava:
        case BlockType::GlowCrystal:
        case BlockType::Brazier:     return 2.0f; // emissive
        // GlowMushroom is emitted as explicit inset geometry with mixed
        // materials, and MossCarpet/Flower are ordinary lit props.
        default:                     return 0.0f;
    }
}

void Chunk::AddBlockLight(int wx, int wy, int wz, BlockType type) {
    // A handful of lights per chunk is plenty; nearby chunks supply the rest.
    // Deduplicate so a lava pool does not spam the constant buffer.
    // Integer distance keeps this cheap: it runs for every emissive voxel.
    for (const VoxelLight& existing : m_lights) {
        const int dx = static_cast<int>(existing.position.x) - wx;
        const int dy = static_cast<int>(existing.position.y) - wy;
        const int dz = static_cast<int>(existing.position.z) - wz;
        if (dx * dx + dy * dy + dz * dz < 9) return;
    }
    if (m_lights.size() >= 28) return;

    VoxelLight light;
    light.position = {static_cast<float>(wx) + 0.5f,
                      static_cast<float>(wy) + 0.5f,
                      static_cast<float>(wz) + 0.5f};
    if (type == BlockType::GlowCrystal) {
        light.color = {0.32f, 0.74f, 1.00f};
        light.radius = 10.0f;
        light.intensity = 1.40f;
    } else if (type == BlockType::GlowMushroom) {
        static const XMFLOAT3 caps[4] = {
            {0.30f, 1.00f, 0.66f}, {0.26f, 0.72f, 1.00f},
            {0.68f, 0.46f, 1.00f}, {0.64f, 1.00f, 0.34f}
        };
        light.color = caps[ColorHash(wx, wz, 17) & 3u];
        light.radius = 8.0f;
        light.intensity = 1.05f;
    } else if (type == BlockType::Brazier) {
        light.color = {1.00f, 0.50f, 0.18f};
        light.radius = 10.0f;
        light.intensity = 1.55f;
    } else {
        light.color = {1.00f, 0.36f, 0.10f};
        light.radius = 10.0f;
        light.intensity = 1.40f;
    }
    m_lights.push_back(light);
}

bool Chunk::IsOccluding(int x, int y, int z, const WorldNoise& worldNoise) const {
    BlockType b = GetNeighborBlock(x, y, z, worldNoise);
    if (b == BlockType::Air || b == BlockType::Water) return false;
    if (IsDecoration(b) || IsStairHeader(b)) return false;
    return true;
}
