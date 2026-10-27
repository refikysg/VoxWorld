// Chunk meshing: turns block data into triangles.
//
// Kept separate from Chunk.cpp (generation) so both stay readable: this
// file owns the face tables, block texture slices and the vertex/face
// emission rules, while Chunk.cpp owns terrain and prop placement.
#include "Chunk.h"
#include "BlockPalette.h"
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
        case BlockType::Gravel:       return 7.0f;
        case BlockType::Snow:         return 8.0f;
        case BlockType::Torch:        return 9.0f;
        case BlockType::Glowstone:    return 10.0f;
        default:                      return 0.0f; // flat white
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

ChunkMeshData Chunk::BuildMesh(const TerrainGenerator& terrain,
                               const EditMap* edits) const {
    ChunkMeshData mesh;
    mesh.chunkX = m_chunkX;
    mesh.chunkZ = m_chunkZ;

    float worldXBase = static_cast<float>(m_chunkX * CHUNK_SIZE_X);
    float worldZBase = static_cast<float>(m_chunkZ * CHUNK_SIZE_Z);

    // The generator memoises complete terrain samples, so the neighbour and
    // AO probes below reuse the noise evaluation of the most recently sampled
    // columns instead of recomputing it for every voxel.
    auto sampleBlock = [&](int x, int y, int z) -> BlockType {
        return GetNeighborBlock(x, y, z, terrain, edits);
    };

    for (int y = 0; y < CHUNK_SIZE_Y; ++y) {
        for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
            for (int x = 0; x < CHUNK_SIZE_X; ++x) {
                BlockType block = GetBlock(x, y, z);
                if (block == BlockType::Air)
                    continue;

                int wx = m_chunkX * CHUNK_SIZE_X + x;
                int wz = m_chunkZ * CHUNK_SIZE_Z + z;
                XMFLOAT3 baseColor = BlockPalette::Color(block, wx, y, wz);

                // The top block of a column takes the continuously blended
                // surface colour.  Block types still change at a threshold,
                // but the colour drifts across it, which is what removes the
                // hard grass/stone and grass/snow seams.
                const int colIdx = z * CHUNK_SIZE_X + x;
                if (y >= m_heightMap[colIdx] - 1 &&
                    (block == BlockType::Grass || block == BlockType::Gravel ||
                     block == BlockType::Stone || block == BlockType::Snow)) {
                    baseColor = m_surfaceColor[colIdx];
                }

                // Check each of 6 faces
                for (int face = 0; face < 6; ++face) {
                    int nx = x + FACE_DIR[face][0];
                    int ny = y + FACE_DIR[face][1];
                    int nz = z + FACE_DIR[face][2];

                    BlockType neighbor = sampleBlock(nx, ny, nz);
                    if (!ShouldEmitFace(block, neighbor)) continue;

                    // Per-face materials: grass blocks show a
                    // muted grassy-dirt side instead of bright green cliffs,
                    // and snow-capped rock reveals stone on vertical faces.
                    XMFLOAT3 color = baseColor;
                    float faceNy = FACE_NORMALS[face][1];
                    if (block == BlockType::Grass) {
                        if (faceNy < 0) {
                            color = BlockPalette::Color(BlockType::Dirt, wx, y, wz);
                        } else if (faceNy == 0) {
                            // Terraces have a grassy lip: keep the
                            // vertical face close to the top colour so a
                            // one-block riser reads as a step, not a notch.
                            XMFLOAT3 grass = baseColor;
                            color = {
                                (std::min)(grass.x * 1.10f, 1.0f),
                                (std::min)(grass.y * 1.08f, 1.0f),
                                (std::min)(grass.z * 1.08f, 1.0f)
                            };
                        }
                    } else if (block == BlockType::Snow && faceNy <= 0) {
                        XMFLOAT3 stone = BlockPalette::Color(BlockType::Stone, wx, y, wz);
                        color = { stone.x * 1.15f, stone.y * 1.15f, stone.z * 1.18f };
                    }

                    uint32_t baseIdx = static_cast<uint32_t>(mesh.vertices.size());

                    // Compute AO for each of the 4 vertices
                    float aoVal[4];
                    for (int v = 0; v < 4; ++v) {
                        bool s1 = sampleBlock(x + AO_NEIGHBORS[face][v][0][0],
                                              y + AO_NEIGHBORS[face][v][0][1],
                                              z + AO_NEIGHBORS[face][v][0][2]) != BlockType::Air;
                        bool s2 = sampleBlock(x + AO_NEIGHBORS[face][v][1][0],
                                              y + AO_NEIGHBORS[face][v][1][1],
                                              z + AO_NEIGHBORS[face][v][1][2]) != BlockType::Air;
                        bool cr = sampleBlock(x + AO_NEIGHBORS[face][v][2][0],
                                              y + AO_NEIGHBORS[face][v][2][1],
                                              z + AO_NEIGHBORS[face][v][2][2]) != BlockType::Air;

                        int aoLevel;
                        if (s1 && s2) {
                            aoLevel = 0;
                        } else {
                            aoLevel = 3 - (static_cast<int>(s1) + static_cast<int>(s2) + static_cast<int>(cr));
                        }

                        // Softer contact shadows.  The old 0.38 floor turned
                        // every 1-block terrace edge into a black fin; voxel
                        // worlds need readable shaded sides.
                        static constexpr float AO_TABLE[4] = { 0.60f, 0.76f, 0.90f, 1.0f };
                        aoVal[v] = AO_TABLE[aoLevel];
                    }

                    // Grass terraces are the dominant ground feature.  Strong
                    // corner AO on a one-block riser turns it into a dark
                    // triangular shard; keep grassy vertical faces evenly lit
                    // so the plateau edges read as soft steps.
                    if (faceNy == 0 && (block == BlockType::Grass || block == BlockType::Snow)) {
                        for (int v = 0; v < 4; ++v)
                            aoVal[v] = 1.0f;
                    }

                    // Add 4 vertices.  Smooth lighting averages the light of
                    // the air cells around each vertex (the face cell plus the
                    // three in-plane neighbours already probed for AO), so a
                    // torch or a shadow edge produces a gradient across the
                    // quad instead of one flat value per face.
                    for (int v = 0; v < 4; ++v) {
                        int skySum = 0;
                        int blockSum = 0;
                        int lightSamples = 0;

                        for (int s = -1; s < 3; ++s) {
                            const int ox = (s < 0) ? FACE_DIR[face][0]
                                                   : AO_NEIGHBORS[face][v][s][0];
                            const int oy = (s < 0) ? FACE_DIR[face][1]
                                                   : AO_NEIGHBORS[face][v][s][1];
                            const int oz = (s < 0) ? FACE_DIR[face][2]
                                                   : AO_NEIGHBORS[face][v][s][2];
                            if (sampleBlock(x + ox, y + oy, z + oz) != BlockType::Air)
                                continue;

                            const uint8_t packed =
                                GetPackedLight(x + ox, y + oy, z + oz);
                            skySum   += VoxelLight::SkyLevel(packed);
                            blockSum += VoxelLight::BlockLevel(packed);
                            ++lightSamples;
                        }

                        // The face cell is always air, so this is defensive.
                        if (lightSamples == 0) {
                            const uint8_t packed = GetPackedLight(
                                x + FACE_DIR[face][0],
                                y + FACE_DIR[face][1],
                                z + FACE_DIR[face][2]);
                            skySum   = VoxelLight::SkyLevel(packed);
                            blockSum = VoxelLight::BlockLevel(packed);
                            lightSamples = 1;
                        }

                        Vertex vert;
                        float skyLevel = static_cast<float>(skySum) /
                                         (lightSamples * 15.0f);
                        float blockLevel = static_cast<float>(blockSum) /
                                           (lightSamples * 15.0f);
                        // Trees are props, not blocks, so their canopies are
                        // not in the light grid.  The baked footprint shade
                        // restores that missing shadow on the ground.
                        skyLevel *= GetCanopyShade(x, z) / 255.0f;
                        // A light-emitting block is drawn fullbright: the
                        // cell next to it only holds emission-1, which would
                        // otherwise leave the source darker than its own glow.
                        if (VoxelLight::Emission(block) > 0) {
                            skyLevel = 1.0f;
                            blockLevel = 1.0f;
                        }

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
                        vert.color      = color;
                        vert.ao         = aoVal[v];
                        vert.lightSky   = skyLevel;
                        vert.lightBlock = blockLevel;
                        vert.material = 0.0f;   // opaque terrain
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
