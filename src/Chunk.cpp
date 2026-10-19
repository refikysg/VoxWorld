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

    for (int x = 0; x < CHUNK_SIZE_X; ++x) {
        int wx = worldXBase + x;
        float fwx = static_cast<float>(wx);

        for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
            int wz = worldZBase + z;
            float fwz = static_cast<float>(wz);

            WorldNoise::TerrainSample sample = worldNoise.GetTerrainSample(fwx, fwz);
            int maxY = static_cast<int>(std::clamp(sample.height, 1.0f, 255.0f));
            int maxWaterY = static_cast<int>(std::clamp(sample.waterHeight, 0.0f, 255.0f));
            int topY = (std::max)(maxY, maxWaterY);

            int highestSolid = 0;

            for (int y = 0; y <= topY; ++y) {
                if (y == 0) {
                    SetBlock(x, 0, z, BlockType::Stone);
                    highestSolid = (std::max)(highestSolid, 0);
                    continue;
                }

                if (y <= maxY) {
                    float fwy = static_cast<float>(y);
                    if (worldNoise.IsCave(fwx, fwy, fwz, sample.height, sample.riverFactor)) {
                        SetBlock(x, y, z, BlockType::Air);
                        continue;
                    }

                    if (y == maxY) {
                        if (y >= 74) {
                            SetBlock(x, y, z, BlockType::Snow);
                        } else if (y <= WorldNoise::SEA_LEVEL + 1 || sample.riverFactor > 0.15f) {
                            SetBlock(x, y, z, BlockType::Sand);
                        } else {
                            SetBlock(x, y, z, BlockType::Grass);
                        }
                    } else if (y >= maxY - 3) {
                        if (y >= 74) {
                            SetBlock(x, y, z, BlockType::Stone);
                        } else if (y <= WorldNoise::SEA_LEVEL || sample.riverFactor > 0.15f) {
                            SetBlock(x, y, z, BlockType::Sand);
                        } else {
                            SetBlock(x, y, z, BlockType::Dirt);
                        }
                    } else {
                        SetBlock(x, y, z, BlockType::Stone);
                    }
                    highestSolid = (std::max)(highestSolid, y);
                } else if (y <= maxWaterY) {
                    SetBlock(x, y, z, BlockType::Water);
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
                if (block == BlockType::Air)
                    continue;

                XMFLOAT3 color = GetBlockColor(block, y);

                // Check each of 6 faces
                for (int face = 0; face < 6; ++face) {
                    int nx = x + FACE_DIR[face][0];
                    int ny = y + FACE_DIR[face][1];
                    int nz = z + FACE_DIR[face][2];

                    BlockType neighbor = GetNeighborBlock(nx, ny, nz, worldNoise);
                    if (!ShouldEmitFace(block, neighbor))
                        continue;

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

                            // Map 0..3 to subtle, clean voxel AO shading (0.50, 0.70, 0.85, 1.0)
                            static constexpr float AO_TABLE[4] = { 0.50f, 0.70f, 0.85f, 1.0f };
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
                            // Under solid blocks: skylight attenuates with depth just like Minecraft light levels
                            int depthUnderCeiling = highestSolidInCol - ny;
                            float clamped = 1.0f - (depthUnderCeiling * 0.12f);
                            faceSkyLight = clamped > 0.08f ? clamped : 0.08f;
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
    if (current == BlockType::Water) {
        // Water face is only visible against Air
        return neighbor == BlockType::Air;
    }
    // Solid block (Grass, Dirt, Stone, Sand) is visible against Air or Water
    return neighbor == BlockType::Air || neighbor == BlockType::Water;
}

XMFLOAT3 Chunk::GetBlockColor(BlockType type, int worldY) {
    switch (type) {
        case BlockType::Grass: return {0.28f, 0.72f, 0.22f}; // Vibrant Cube World green
        case BlockType::Dirt:  {
            // Subtle warm earthen variation
            float strata = std::sin(static_cast<float>(worldY) * 0.5f) * 0.03f;
            return {0.52f + strata, 0.36f + strata * 0.7f, 0.22f};
        }
        case BlockType::Stone: {
            // Veloren-style sedimentary rock stratification:
            // Alternates between cool gray and warm mineral bands across elevations
            float strata = std::sin(static_cast<float>(worldY) * 0.40f) * 0.5f + 0.5f;
            XMFLOAT3 coolStone = {0.46f, 0.48f, 0.52f};
            XMFLOAT3 warmStone = {0.56f, 0.54f, 0.50f};
            return {
                coolStone.x * (1.0f - strata) + warmStone.x * strata,
                coolStone.y * (1.0f - strata) + warmStone.y * strata,
                coolStone.z * (1.0f - strata) + warmStone.z * strata
            };
        }
        case BlockType::Sand:  return {0.88f, 0.83f, 0.58f}; // Soft golden river sand
        case BlockType::Water: return {0.18f, 0.52f, 0.88f}; // Crystal clear blue water
        case BlockType::Snow:  return {0.92f, 0.95f, 0.98f}; // Crisp mountain snow
        default:               return {1.00f, 0.00f, 1.00f};
    }
}

bool Chunk::IsOccluding(int x, int y, int z, const WorldNoise& worldNoise) const {
    BlockType b = GetNeighborBlock(x, y, z, worldNoise);
    return b != BlockType::Air && b != BlockType::Water;
}
