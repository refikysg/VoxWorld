// Development-only micro-benchmark for chunk generation and meshing.
//
// Generates a 3x3 chunk cell (with border-correct sampling) and reports the
// median cost of the terrain fill and of the CPU mesh build.  It uses the
// exact same code path as the game, so any optimisation can be verified here.
#include "Chunk.h"
#include "WorldNoise.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

double Millis(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

} // namespace

int main(int argc, char** argv) {
    int repeats = 3;
    if (argc >= 2) repeats = (std::max)(1, std::atoi(argv[1]));

    WorldNoise world;
    world.Initialize(1337);

    std::vector<std::pair<int, int>> cells = {
        {0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1},
        {2, 2}, {-2, -2}, {3, 0}, {0, 3}
    };

    if (argc >= 3 && std::string(argv[2]) == "--stage") {
        std::puts("stage: generate warm-up"); std::fflush(stdout);
        Chunk warm(0, 0);
        warm.GenerateTerrain(world);
        std::puts("stage: mesh warm-up"); std::fflush(stdout);
        ChunkMeshData m = warm.BuildMesh(world);
        std::printf("stage: ok verts=%zu\n", m.vertices.size());
        return 0;
    }

    // Warm-up: also exercises the per-thread tree/site caches.
    {
        Chunk warm(0, 0);
        warm.GenerateTerrain(world);
        warm.BuildMesh(world);
    }

    std::vector<double> genTimes;
    std::vector<double> meshTimes;
    size_t vertices = 0;
    size_t indices = 0;
    int chunkCount = 0;

    for (int r = 0; r < repeats; ++r) {
        for (auto [cx, cz] : cells) {
            auto t0 = Clock::now();
            Chunk chunk(cx, cz);
            chunk.GenerateTerrain(world);
            auto t1 = Clock::now();
            ChunkMeshData mesh = chunk.BuildMesh(world);
            auto t2 = Clock::now();

            genTimes.push_back(Millis(t0, t1));
            meshTimes.push_back(Millis(t1, t2));
            vertices += mesh.vertices.size();
            indices += mesh.indices.size();
            ++chunkCount;
        }
    }

    auto median = [](std::vector<double> v) {
        std::sort(v.begin(), v.end());
        return v[v.size() / 2];
    };
    auto mean = [](const std::vector<double>& v) {
        double sum = 0.0;
        for (double x : v) sum += x;
        return sum / static_cast<double>(v.size());
    };

    std::printf("CHUNKS measured=%d repeats=%d\n", chunkCount, repeats);
    std::printf("GEN  median=%.3f ms mean=%.3f ms\n", median(genTimes), mean(genTimes));
    std::printf("MESH median=%.3f ms mean=%.3f ms\n", median(meshTimes), mean(meshTimes));
    std::printf("TOTAL per-chunk mean=%.3f ms\n",
                mean(genTimes) + mean(meshTimes));
    std::printf("OUTPUT vertices/chunk=%zu indices/chunk=%zu\n",
                vertices / static_cast<size_t>(chunkCount),
                indices / static_cast<size_t>(chunkCount));
    return 0;
}
