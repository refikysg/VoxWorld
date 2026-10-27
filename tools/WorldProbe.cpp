// Development-only world probe.
//
//   WorldProbe <x> <z>        print a terrain column summary
//   WorldProbe <x> <y> <z>    print one block plus the column summary
//
// Uses the same deterministic generator as the game, so the values match what
// the chunk builder sees.
#include "TerrainGenerator.h"

#include <cstdio>
#include <cstdlib>

namespace {

const char* BlockName(BlockType type) {
    switch (type) {
        case BlockType::Air:       return "air";
        case BlockType::Grass:     return "grass";
        case BlockType::Dirt:      return "dirt";
        case BlockType::Stone:     return "stone";
        case BlockType::DeepStone: return "deepstone";
        case BlockType::Gravel:    return "gravel";
        case BlockType::Snow:      return "snow";
        case BlockType::Torch:     return "torch";
        case BlockType::Glowstone: return "glowstone";
    }
    return "?";
}

int BlockAt(const TerrainGenerator& terrain, int x, int y, int z) {
    return static_cast<int>(terrain.GetVoxelAt(x, y, z));
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 3 && argc != 4) {
        std::printf("usage: WorldProbe <x> <z> | <x> <y> <z>\n");
        return 2;
    }

    TerrainGenerator terrain;
    terrain.Initialize(1337);

    const int x = std::atoi(argv[1]);
    const int z = (argc == 3) ? std::atoi(argv[2]) : std::atoi(argv[3]);
    const int y = (argc == 4) ? std::atoi(argv[2]) : -1;

    TerrainGenerator::TerrainSample ts = terrain.GetTerrainSample(
        static_cast<float>(x) + 0.5f, static_cast<float>(z) + 0.5f);
    const int maxY = static_cast<int>(ts.height);

    std::printf("column (%d,%d): height=%.1f slope=%.2f mountain=%.2f top=%s\n",
                x, z, ts.height, ts.slope, ts.mountain,
                BlockName(terrain.GetVoxelAt(x, maxY, z)));

    for (int dy = 3; dy >= 0; --dy) {
        const int yy = maxY - dy;
        std::printf("  y=%-3d %s\n", yy, BlockName(terrain.GetVoxelAt(x, yy, z)));
    }

    if (y >= 0) {
        std::printf("block (%d,%d,%d) = %s [%d]\n",
                    x, y, z, BlockName(terrain.GetVoxelAt(x, y, z)),
                    BlockAt(terrain, x, y, z));
    }
    return 0;
}
