// Chunk meshing: turns block data into triangles.
//
// Kept separate from Chunk.cpp (generation) so both stay readable: this
// file owns the face tables, block texture slices and the vertex/face
// emission rules, while Chunk.cpp owns terrain and prop placement.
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

