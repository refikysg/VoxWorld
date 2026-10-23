// Development-only single-voxel probe: WorldProbe x y z
#include "WorldNoise.h"

#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    int x = std::atoi(argv[1]);
    int y = std::atoi(argv[2]);
    int z = std::atoi(argv[3]);
    WorldNoise world;
    world.Initialize(1337);
    WorldNoise::ColumnContext ctx = world.GetColumnContext(
        static_cast<float>(x) + 0.5f, static_cast<float>(z) + 0.5f);
    WorldNoise::DungeonSample ds;
    bool hasDungeon = world.SampleDungeon(x, y, z, ctx, ds);
    std::printf("block=%d dungeon=%d dungeonType=%d terrainH=%.1f water=%.1f rooms=%d\n",
                static_cast<int>(world.GetBlockType(x, y, z, ctx)),
                hasDungeon ? 1 : 0, static_cast<int>(ds.type),
                ctx.terrain.height, ctx.terrain.waterHeight, ctx.roomCount);
    for (int i = 0; i < ctx.roomCount; ++i) {
        const WorldNoise::DungeonRoom& r = ctx.rooms[i];
        std::printf(" room cell=(%d,%d) center=(%d,%d) floor=%d ceil=%d half=(%d,%d)\n",
                    r.cellX, r.cellZ, r.centerX, r.centerZ, r.floorY, r.ceilY,
                    r.halfX, r.halfZ);
    }
    return 0;
}
