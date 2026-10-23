// Development-only dump of dungeon room records for regression comparison.
#include "WorldNoise.h"

#include <cstdio>
#include <string>

int main(int argc, char** argv) {
    const char* path = (argc >= 2) ? argv[1] : "rooms.bin";
    WorldNoise world;
    world.Initialize(1337);
    std::FILE* f = std::fopen(path, "wb");
    if (!f) return 1;
    for (int gz = -6; gz <= 2; ++gz) {
        for (int gx = -6; gx <= 2; ++gx) {
            WorldNoise::DungeonRoom r;
            bool has = world.GetRoom(gx, gz, r);
            int fields[16] = {has ? 1 : 0, r.exists ? 1 : 0, r.cellX, r.cellZ,
                              r.centerX, r.centerZ, r.halfX, r.halfZ,
                              r.floorY, r.ceilY, r.level, r.shaftX, r.shaftZ,
                              (r.entrance ? 1 : 0) | (r.lava ? 2 : 0) | (r.style << 4),
                              0, 0};
            if (has) {
                int top = 0;
                fields[14] = world.EntranceShaftOk(r, top) ? top : -1;
                fields[15] = world.RoomSiteOk(r) ? 1 : 0;
            }
            std::fwrite(fields, sizeof(int), 16, f);
        }
    }
    std::fclose(f);
    std::printf("wrote rooms\n");
    return 0;
}
