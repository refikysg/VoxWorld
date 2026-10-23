// Development-only differential dump of the block generator.
//
// Usage: WorldDump <out.bin> [chunkX chunkZ [--mesh]]
//
// One chunk per process run: terrain generation is stateful (thread-local
// site caches and the terrain memo), so comparing two builds is only
// meaningful when both evaluate the same sequence of chunks.  Dump the same
// chunk from each build and compare the files byte for byte.
#include "Chunk.h"
#include "WorldNoise.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <cstdint>
#include <vector>

int main(int argc, char** argv) {
    const char* path = (argc >= 2) ? argv[1] : "dump.bin";

    // Terrain-sample dump for one chunk, for value-by-value comparison.
    if (argc >= 3 && std::string(argv[2]) == "--terrain") {
        WorldNoise w;
        w.Initialize(1337);
        std::FILE* tf = std::fopen(path, "wb");
        if (!tf) return 1;
        for (int z = 0; z < 16; ++z) {
            for (int x = 0; x < 16; ++x) {
                WorldNoise::TerrainSample ts = w.GetTerrainSample(
                    static_cast<float>(x) + 0.5f, static_cast<float>(z) + 0.5f);
                std::fwrite(&ts, sizeof(ts), 1, tf);
            }
        }
        std::fclose(tf);
        return 0;
    }

    const int cx = (argc >= 4) ? std::atoi(argv[2]) : 0;
    const int cz = (argc >= 4) ? std::atoi(argv[3]) : 0;
    const bool meshMode = (argc >= 5) && std::string(argv[4]) == "--mesh";

    WorldNoise world;
    world.Initialize(1337);
    Chunk chunk(cx, cz);
    chunk.GenerateTerrain(world);

    std::FILE* f = std::fopen(path, "wb");
    if (!f) return 1;

    if (meshMode) {
        ChunkMeshData mesh = chunk.BuildMesh(world);
        std::fwrite(mesh.vertices.data(), sizeof(Vertex), mesh.vertices.size(), f);
        std::fwrite(mesh.indices.data(), sizeof(uint32_t), mesh.indices.size(), f);
        std::fclose(f);
        std::printf("mesh verts=%zu idx=%zu\n", mesh.vertices.size(),
                    mesh.indices.size());
        return 0;
    }

    std::vector<uint8_t> blocks;
    blocks.reserve(CHUNK_VOLUME);
    for (int y = 0; y < CHUNK_SIZE_Y; ++y)
        for (int z = 0; z < CHUNK_SIZE_Z; ++z)
            for (int x = 0; x < CHUNK_SIZE_X; ++x)
                blocks.push_back(static_cast<uint8_t>(chunk.GetBlock(x, y, z)));
    std::fwrite(blocks.data(), 1, blocks.size(), f);
    std::fclose(f);
    std::printf("wrote %zu bytes to %s (chunk %d,%d)\n", blocks.size(), path, cx, cz);
    return 0;
}
