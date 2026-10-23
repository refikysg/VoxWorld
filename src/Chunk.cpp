#include "Chunk.h"
#include <cmath>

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

    for (int x = 0; x < CHUNK_SIZE_X; ++x) {
        int wx = worldXBase + x;
        float fwx = static_cast<float>(wx);

        for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
            int wz = worldZBase + z;
            float fwz = static_cast<float>(wz);

            // Sample the column once (terrain, caves and dungeon layout) and
            // reuse it for every vertical block.  This keeps generation fast
            // even though the world model is now much richer.
            WorldNoise::ColumnContext ctx = worldNoise.GetColumnContext(fwx, fwz);

            int maxY = static_cast<int>(std::clamp(ctx.terrain.height, 1.0f, 255.0f));
            int maxWaterY = static_cast<int>(std::clamp(ctx.terrain.waterHeight, 0.0f, 255.0f));
            int topY = (std::max)(maxY, maxWaterY);
            topY = (std::max)(topY, maxY + 1);   // room for flowers in the air cell
            // Trees live above the terrain column; extend the fill so their
            // trunks and crowns are part of the chunk's block data.
            if (ctx.tree.exists)
                topY = (std::max)(topY, ctx.tree.baseY + ctx.tree.height + 4);
            topY = (std::min)(topY, CHUNK_SIZE_Y - 1);

            int highestSolid = 0;

            for (int y = 0; y <= topY; ++y) {
                if (y == 0) {
                    SetBlock(x, 0, z, BlockType::Stone);
                    continue;
                }

                BlockType block = worldNoise.GetBlockType(wx, y, wz, ctx);
                SetBlock(x, y, z, block);

                if (block != BlockType::Air) {
                    // Tree crowns must not occlude the sky light of the
                    // ground and trunks below them; otherwise forests turn
                    // into pitch-black columns.  The height map tracks the
                    // opaque landscape only.
                    if (block != BlockType::Wood && block != BlockType::Leaves &&
                        block != BlockType::PineLeaves && block != BlockType::AutumnLeaves &&
                        !IsDecoration(block)) {
                        highestSolid = (std::max)(highestSolid, y);
                    }
                }
                if (IsEmissiveBlock(block)) {
                    AddBlockLight(wx, y, wz, block);
                }
            }

            m_heightMap[z * CHUNK_SIZE_X + x] = static_cast<int16_t>(highestSolid);
        }
    }
}

ChunkMeshData Chunk::BuildMesh(const WorldNoise& worldNoise) const {
    ChunkMeshData mesh;
    mesh.chunkX = m_chunkX;
    mesh.chunkZ = m_chunkZ;

    float worldXBase = static_cast<float>(m_chunkX * CHUNK_SIZE_X);
    float worldZBase = static_cast<float>(m_chunkZ * CHUNK_SIZE_Z);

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

                if (block == BlockType::Flower) {
                    addCross(worldXBase + x + 0.5f, static_cast<float>(y),
                             worldZBase + z + 0.5f, 0.30f, 0.38f, 18.0f,
                             baseColor, 0.92f);
                    continue;
                }

                if (block == BlockType::GrassTuft) {
                    XMFLOAT3 tint = {0.58f, 0.88f, 0.48f};
                    addCross(worldXBase + x + 0.5f, static_cast<float>(y),
                             worldZBase + z + 0.5f, 0.34f, 0.32f, 19.0f,
                             tint, 0.96f);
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

                    BlockType neighbor = GetNeighborBlock(nx, ny, nz, worldNoise);
                    if (block == BlockType::Water) {
                        if (face == 2) {
                            if (neighbor != BlockType::Air) continue;
                        } else {
                            if (face == 3) continue;
                            // Only bridge a step down into another water
                            // column.  Shore faces are skipped, so we do not
                            // build blue walls against sand.
                            if (GetNeighborBlock(x, y + 1, z, worldNoise) == BlockType::Water)
                                continue;
                            if (GetNeighborBlock(nx, ny - 1, nz, worldNoise) != BlockType::Water)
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
                            bool s1 = IsOccluding(x + AO_NEIGHBORS[face][v][0][0],
                                                  y + AO_NEIGHBORS[face][v][0][1],
                                                  z + AO_NEIGHBORS[face][v][0][2], worldNoise);
                            bool s2 = IsOccluding(x + AO_NEIGHBORS[face][v][1][0],
                                                  y + AO_NEIGHBORS[face][v][1][1],
                                                  z + AO_NEIGHBORS[face][v][1][2], worldNoise);
                            bool cr = IsOccluding(x + AO_NEIGHBORS[face][v][2][0],
                                                  y + AO_NEIGHBORS[face][v][2][1],
                                                  z + AO_NEIGHBORS[face][v][2][2], worldNoise);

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
                        vert.position = {
                            worldXBase + x + FACE_VERTS[face][v][0],
                            static_cast<float>(y) + FACE_VERTS[face][v][1],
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
    // Fixtures and plants are drawn as small inset props; the solid block
    // behind them still needs its face, and they must not occlude AO.
    if (IsDecoration(neighbor) || IsPlant(current) || IsPlant(neighbor))
        return true;
    if (current == BlockType::Water) {
        // Water face is only visible against Air
        return neighbor == BlockType::Air;
    }
    // Solid block (Grass, Dirt, Stone, Sand) is visible against Air or Water
    return neighbor == BlockType::Air || neighbor == BlockType::Water;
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
            XMFLOAT3 deep = {0.135f, 0.310f, 0.095f};
            XMFLOAT3 lush = {0.245f, 0.455f, 0.135f};
            XMFLOAT3 dry  = {0.420f, 0.420f, 0.135f};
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
            return {0.76f + n * 0.04f, 0.70f + n * 0.035f, 0.48f + n * 0.03f};
        }
        case BlockType::Gravel: {
            float pebble = std::sin(static_cast<float>(wx) * 1.7f + static_cast<float>(wz) * 2.3f +
                                    static_cast<float>(wy) * 0.8f) * 0.5f + 0.5f;
            return {0.50f + pebble * 0.10f + n * 0.03f, 0.49f + pebble * 0.09f + n * 0.03f,
                    0.47f + pebble * 0.08f + n * 0.03f};
        }
        case BlockType::Water: return {0.045f, 0.24f, 0.52f}; // Deep river blue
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
            float tint = static_cast<float>(ColorHash(wx / 2, wy / 2, wz / 2) & 15u) * 0.004f;
            return {0.075f + n * 0.025f, 0.205f + tint + n * 0.035f, 0.065f + n * 0.02f};
        }
        case BlockType::PineLeaves: {
            float tint = static_cast<float>(ColorHash(wx / 2, wy / 2, wz / 2) & 15u) * 0.003f;
            return {0.042f + n * 0.018f, 0.145f + tint + n * 0.028f, 0.078f + n * 0.018f};
        }
        case BlockType::AutumnLeaves: {
            float tint = static_cast<float>(ColorHash(wx / 2, wy / 2, wz / 2) & 15u) * 0.006f;
            return {0.52f + tint + n * 0.04f,
                    0.24f + tint * 0.4f + n * 0.03f,
                    0.055f + n * 0.02f};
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
    for (const VoxelLight& existing : m_lights) {
        float dx = existing.position.x - (static_cast<float>(wx) + 0.5f);
        float dy = existing.position.y - (static_cast<float>(wy) + 0.5f);
        float dz = existing.position.z - (static_cast<float>(wz) + 0.5f);
        if (dx * dx + dy * dy + dz * dz < 9.0f) return;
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
    if (IsDecoration(b)) return false;
    return true;
}
