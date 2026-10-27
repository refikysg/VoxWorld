// ChunkConsistency: multi-threaded regression check for the terrain contract.
//
// Chunks are generated and meshed concurrently, exactly like WorldManager does
// on its worker pool.  Afterwards, every stored block is compared against the
// generator's own single-column answer for the same world position.
//
// The two must agree: chunk meshing samples neighbouring chunks through the
// generator, so any disagreement shows up in game as a culled face over air -
// a one-block hole in a terrace wall.
#include "Chunk.h"
#include "TerrainGenerator.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>
#include <vector>

int main(int argc, char** argv) {
    const int threads = (argc > 1) ? std::atoi(argv[1]) : 8;

    TerrainGenerator terrain;
    terrain.Initialize(1337);

    // A block of chunks around the area where holes were reported.
    struct Job { int cx, cz; };
    std::vector<Job> jobs;
    for (int cz = -26; cz <= -12; ++cz)
        for (int cx = 2; cx <= 16; ++cx)
            jobs.push_back({cx, cz});

    std::vector<std::unique_ptr<Chunk>> chunks(jobs.size());
    std::atomic<size_t> next{0};

    std::vector<std::thread> workers;
    for (int t = 0; t < threads; ++t) {
        workers.emplace_back([&] {
            for (;;) {
                size_t i = next.fetch_add(1);
                if (i >= jobs.size()) break;
                auto chunk = std::make_unique<Chunk>(jobs[i].cx, jobs[i].cz);
                chunk->GenerateTerrain(terrain);
                chunk->ComputeLight(terrain, nullptr);
                chunk->BuildMesh(terrain);   // stresses the neighbour sampling
                chunks[i] = std::move(chunk);
            }
        });
    }
    for (auto& worker : workers) worker.join();

    // Verify single-threaded, so the comparison itself is deterministic.
    size_t mismatches = 0;
    size_t columns = 0;
    for (size_t i = 0; i < jobs.size(); ++i) {
        const Chunk& chunk = *chunks[i];
        for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
            for (int x = 0; x < CHUNK_SIZE_X; ++x) {
                const int wx = jobs[i].cx * CHUNK_SIZE_X + x;
                const int wz = jobs[i].cz * CHUNK_SIZE_Z + z;
                bool columnReported = false;
                for (int y = 0; y < CHUNK_SIZE_Y; ++y) {
                    BlockType stored = chunk.GetBlock(x, y, z);
                    BlockType sample = terrain.GetVoxelAt(wx, y, wz);
                    if (stored == sample) continue;
                    if (!columnReported) {
                        std::printf("mismatch chunk(%d,%d) column(%d,%d)\n",
                                    jobs[i].cx, jobs[i].cz, wx, wz);
                        columnReported = true;
                    }
                    if (mismatches < 20) {
                        std::printf("  y=%d stored=%d sample=%d\n", y,
                                    static_cast<int>(stored),
                                    static_cast<int>(sample));
                    }
                    ++mismatches;
                }
                if (columnReported) ++columns;
            }
        }
    }

    std::printf("chunks=%zu threads=%d mismatched_blocks=%zu mismatched_columns=%zu\n",
                jobs.size(), threads, mismatches, columns);
    return mismatches == 0 ? 0 : 1;
}
