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

            int highestSolid = 0;

            for (int y = 0; y <= topY; ++y) {
                if (y == 0) {
                    SetBlock(x, 0, z, BlockType::Stone);
                    continue;
                }

                BlockType block = worldNoise.GetBlockType(wx, y, wz, ctx);
                SetBlock(x, y, z, block);

                if (block != BlockType::Air) {
                    highestSolid = (std::max)(highestSolid, y);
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
                    float off  = (1.0f - size) * 0.5f;
                    for (int face = 0; face < 6; ++face) {
                        uint32_t baseIdx = static_cast<uint32_t>(mesh.vertices.size());
                        for (int v = 0; v < 4; ++v) {
                            Vertex vert;
                            vert.position = {
                                worldXBase + static_cast<float>(x) + off + FACE_VERTS[face][v][0] * size,
                                static_cast<float>(y) + off + FACE_VERTS[face][v][1] * size,
                                worldZBase + static_cast<float>(z) + off + FACE_VERTS[face][v][2] * size
                            };
                            vert.normal = {
                                FACE_NORMALS[face][0],
                                FACE_NORMALS[face][1],
                                FACE_NORMALS[face][2]
                            };
                            vert.color    = baseColor;
                            vert.ao       = 1.0f;
                            vert.skylight = 0.5f;
                            vert.material = 2.0f;
                            mesh.vertices.push_back(vert);
                        }
                        mesh.indices.push_back(baseIdx + 0);
                        mesh.indices.push_back(baseIdx + 1);
                        mesh.indices.push_back(baseIdx + 2);
                        mesh.indices.push_back(baseIdx + 0);
                        mesh.indices.push_back(baseIdx + 2);
                        mesh.indices.push_back(baseIdx + 3);
                    }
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
                    if (!ShouldEmitFace(block, neighbor))
                        continue;

                    // Minecraft-style per-face materials: grass blocks show a
                    // muted grassy-dirt side instead of bright green cliffs,
                    // and snow-capped rock reveals stone on vertical faces.
                    XMFLOAT3 color = baseColor;
                    float faceNy = FACE_NORMALS[face][1];
                    if (block == BlockType::Grass) {
                        if (faceNy < 0) {
                            color = GetBlockColor(BlockType::Dirt, wx, y, wz);
                        } else if (faceNy == 0) {
                            XMFLOAT3 grass = baseColor;
                            XMFLOAT3 dirt = GetBlockColor(BlockType::Dirt, wx, y, wz);
                            color = {
                                grass.x * 0.12f + dirt.x * 0.88f,
                                grass.y * 0.20f + dirt.y * 0.80f,
                                grass.z * 0.10f + dirt.z * 0.90f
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

                            // Deeper, smoother contact shadows.  Crisper AO is
                            // important now that openings and overhangs are a
                            // major part of the dungeon look.
                            static constexpr float AO_TABLE[4] = { 0.38f, 0.58f, 0.80f, 1.0f };
                            aoVal[v] = AO_TABLE[aoLevel];
                        }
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
    if (current == BlockType::Water) {
        // Water face is only visible against Air
        return neighbor == BlockType::Air;
    }
    // Fixtures are drawn as small inset cubes; the solid block behind them
    // still needs its face so there is no hole in the wall.
    if (neighbor == BlockType::Brazier || neighbor == BlockType::GlowCrystal)
        return true;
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
}

XMFLOAT3 Chunk::GetBlockColor(BlockType type, int wx, int wy, int wz) {
    // Per-block variation keeps large flat voxel surfaces from looking like
    // plastic.  It is deterministic, so chunks always agree at the seams.
    float n = ColorNoise(wx, wy, wz) - 0.5f;

    switch (type) {
        case BlockType::Grass: {
            float g = 0.52f + n * 0.06f;
            return {0.29f + n * 0.05f, g, 0.18f + n * 0.04f};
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
        case BlockType::Water: return {0.08f, 0.30f, 0.62f}; // Deep, saturated river blue
        case BlockType::Lava:  return {1.00f, 0.36f, 0.06f}; // Molten orange
        case BlockType::Snow:  return {0.80f + n * 0.04f, 0.85f + n * 0.03f, 0.92f + n * 0.02f};
        case BlockType::Cobblestone: {
            float cobble = std::sin(static_cast<float>(wx) * 2.1f + static_cast<float>(wy) * 1.3f +
                                    static_cast<float>(wz) * 1.7f) * 0.5f + 0.5f;
            return {0.38f + cobble * 0.08f, 0.38f + cobble * 0.08f, 0.40f + cobble * 0.08f};
        }
        case BlockType::DungeonBrick: {
            // Dark, slightly blue dungeon masonry with per-brick tone shifts.
            float brick = static_cast<float>(ColorHash(wx / 2, wy, wz / 2) & 3u) * 0.018f;
            return {0.22f + brick + n * 0.05f,
                    0.24f + brick + n * 0.05f,
                    0.30f + brick + n * 0.05f};
        }
        case BlockType::MossyBrick: {
            return {0.18f + n * 0.035f, 0.27f + n * 0.045f, 0.20f + n * 0.03f};
        }
        case BlockType::GlowCrystal: {
            return {0.45f, 0.90f, 1.00f};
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
    } else if (type == BlockType::Brazier) {
        light.color = {1.00f, 0.42f, 0.12f};
        light.radius = 11.0f;
        light.intensity = 2.10f;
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
    if (b == BlockType::Brazier || b == BlockType::GlowCrystal) return false;
    return true;
}
