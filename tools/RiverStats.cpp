// Development-only river statistics.
#include "WorldNoise.h"

#include <cstdio>
#include <algorithm>
#include <chrono>

int main() {
    WorldNoise world;
    world.Initialize(1337);
    int rows = 0, clearRows = 0;
    for (int z = -200; z < 200; ++z) {
        bool rowClear = true;
        for (int x = -200; x < 200; ++x) {
            float raw = world.RawHeight(x + 0.5f, z + 0.5f);
            float terr = std::floor(raw / WorldNoise::TERRACE_STEP) *
                         WorldNoise::TERRACE_STEP + 0.5f;
            if (raw <= terr + WorldNoise::RIVER_SKIP_SLACK) { rowClear = false; break; }
        }
        ++rows;
        if (rowClear) ++clearRows;
    }
    std::printf("clear_rows=%d/%d (%.1f%%)\n", clearRows, rows,
                100.0 * clearRows / rows);

    // Per-row cost: full column evaluation with and without the river work.
    volatile float sink = 0.0f;
    int probeRows = 200;
    auto t0 = std::chrono::steady_clock::now();
    for (int z = 0; z < probeRows; ++z)
        for (int x = 0; x < 16; ++x)
            sink += world.GetTerrainSample(x + 0.5f, z * 16.0f + 0.5f).height;
    auto t1 = std::chrono::steady_clock::now();
    for (int z = 0; z < probeRows; ++z)
        for (int x = 0; x < 16; ++x) {
            float raw = world.RawHeight(x + 0.5f, z * 16.0f + 0.5f);
            sink += world.SampleLand(raw, 0.1f).height;
        }
    auto t2 = std::chrono::steady_clock::now();
    double full = std::chrono::duration<double, std::milli>(t1 - t0).count();
    double land = std::chrono::duration<double, std::milli>(t2 - t1).count();
    std::printf("per_column full=%.4f ms land=%.4f ms (%.0f%% saved)\n",
                full / (probeRows * 16), land / (probeRows * 16),
                100.0 * (1.0 - land / full));
    return 0;
}
