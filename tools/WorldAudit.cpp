// Development-only world probe.
//
// Samples the deterministic generator without creating a window, checks that
// dungeon entrance shafts and room floors are open, and reports coordinates
// of the new cave biomes for visual QA.
#include "WorldNoise.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

namespace {

bool IsOpen(BlockType b) {
    return b == BlockType::Air || b == BlockType::MossCarpet ||
           b == BlockType::Flower || b == BlockType::GlowMushroom ||
           b == BlockType::Brazier || b == BlockType::GlowCrystal;
}

const char* BiomeName(WorldNoise::CaveBiome b) {
    switch (b) {
        case WorldNoise::CaveBiome::Mossy: return "mossy";
        case WorldNoise::CaveBiome::Mushroom: return "mushroom";
        case WorldNoise::CaveBiome::Crystal: return "crystal";
        case WorldNoise::CaveBiome::Ember: return "ember";
        default: return "barren";
    }
}

} // namespace

int main(int argc, char** argv) {
    WorldNoise world;
    world.Initialize(1337);

    if (argc >= 4 && std::string(argv[1]) == "--probe") {
        const int px = std::atoi(argv[2]);
        const int pz = std::atoi(argv[3]);
        const int py = (argc >= 5) ? std::atoi(argv[4]) : 50;
        WorldNoise::TerrainSample ts = world.GetTerrainSample(
            static_cast<float>(px) + 0.5f, static_cast<float>(pz) + 0.5f);
        std::printf("PROBE x=%d z=%d surface=%.1f water=%.1f river=%.2f\n",
                    px, pz, ts.height, ts.waterHeight, ts.riverFactor);
        for (int dz = -2; dz <= 2; ++dz) {
            for (int dx = -2; dx <= 2; ++dx) {
                int gx = WorldNoise::FloorDiv(px + dx, WorldNoise::DUNGEON_CELL);
                int gz = WorldNoise::FloorDiv(pz + dz, WorldNoise::DUNGEON_CELL);
                WorldNoise::DungeonRoom room;
                if (world.GetRoom(gx, gz, room) && world.RoomSiteOk(room)) {
                    std::printf("PROBE_ROOM gx=%d gz=%d center=(%d,%d) floor=%d ceil=%d "
                                "half=(%d,%d) entrance=%d site=1\n",
                                gx, gz, room.centerX, room.centerZ, room.floorY,
                                room.ceilY, room.halfX, room.halfZ,
                                room.entrance ? 1 : 0);
                }
            }
        }
        for (int y = py + 8; y >= py - 8; --y) {
            std::printf(" y=%3d ", y);
            for (int z = pz - 20; z <= pz + 20; ++z) {
                BlockType b = world.GetVoxelAt(px, y, z);
                char c = '?';
                switch (b) {
                    case BlockType::Air: c = '.'; break;
                    case BlockType::Water: c = '~'; break;
                    case BlockType::Grass: c = 'g'; break;
                    case BlockType::Dirt: c = 'd'; break;
                    case BlockType::Stone: c = 's'; break;
                    case BlockType::Sand: c = 'n'; break;
                    case BlockType::Gravel: c = 'v'; break;
                    case BlockType::DungeonBrick: c = 'B'; break;
                    case BlockType::MossyBrick: c = 'M'; break;
                    case BlockType::Cobblestone: c = 'C'; break;
                    case BlockType::Brazier: c = 'b'; break;
                    case BlockType::Lava: c = 'L'; break;
                    case BlockType::GlowCrystal: c = '*'; break;
                    default: c = 'x'; break;
                }
                std::putchar(c);
            }
            std::putchar('\n');
        }
        std::printf("MAP y=%d x=%d..%d z=%d..%d (#=solid .=air):\n",
                    py, px - 20, px + 20, pz - 20, pz + 20);
        for (int z = pz - 20; z <= pz + 20; ++z) {
            std::printf(" z=%4d ", z);
            for (int x = px - 20; x <= px + 20; ++x) {
                BlockType b = world.GetVoxelAt(x, py, z);
                std::putchar(b == BlockType::Air ? '.' : '#');
            }
            std::putchar('\n');
        }
        return 0;
    }

    // ---------------------------------------------------------------------
    // Dungeon audit.
    // ---------------------------------------------------------------------
    int rooms = 0;
    int entrances = 0;
    int checkedEntrances = 0;
    int openEntrances = 0;
    int blockedShafts = 0;
    int printed = 0;
    int styleCounts[4] = {0, 0, 0, 0};
    int corridorChecks = 0;
    int corridorBlocked = 0;
    int corridorCenterChecks = 0;
    int corridorCenterBlocked = 0;
    int doorChecks = 0;
    int totalStairBlocks = 0;
    int floatingWater = 0;
    int doorBlocked = 0;
    int roomLaneBlocked = 0;
    int shownStyles = 0;
    bool styleShown[4] = {false, false, false, false};

    for (int gz = -8; gz <= 8; ++gz) {
        for (int gx = -8; gx <= 8; ++gx) {
            WorldNoise::DungeonRoom room;
            if (!world.GetRoom(gx, gz, room)) continue;
            ++rooms;
            ++styleCounts[room.style];

            // Walkable checks: room centre, doorways and every corridor lane
            // to a neighbour on the same floor.  Jumping/breaking must never
            // be required, so two blocks of headroom are checked.
            WorldNoise::TerrainSample cts = world.GetTerrainSample(
                static_cast<float>(room.centerX) + 0.5f,
                static_cast<float>(room.centerZ) + 0.5f);
            if (world.RoomSiteOk(room)) {
                for (int dz = -1; dz <= 1; ++dz) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        for (int dy = 1; dy <= 2; ++dy) {
                            BlockType b = world.GetVoxelAt(room.centerX + dx,
                                                           room.floorY + dy,
                                                           room.centerZ + dz);
                            if (!IsOpen(b)) ++roomLaneBlocked;
                        }
                    }
                }

                const int dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
                auto checkSpan = [&](bool alongX, int u0, int u1, int lateral) {
                    int step = (u1 >= u0) ? 1 : -1;
                    for (int u = u0;; u += step) {
                        int px = alongX ? u : lateral;
                        int pz = alongX ? lateral : u;
                        int lx = alongX ? 0 : 1;
                        int lz = alongX ? 1 : 0;
                        for (int l = -1; l <= 1; ++l) {
                            for (int dy = 1; dy <= 2; ++dy) {
                                BlockType b = world.GetVoxelAt(px + lx * l,
                                                               room.floorY + dy,
                                                               pz + lz * l);
                                ++corridorChecks;
                                if (!IsOpen(b)) {
                                    ++corridorBlocked;
                                }
                            }
                            if (l == 0) {
                                for (int dy = 1; dy <= 2; ++dy) {
                                    ++corridorCenterChecks;
                                    BlockType cb = world.GetVoxelAt(px, room.floorY + dy, pz);
                                    if (!IsOpen(cb)) {
                                        ++corridorCenterBlocked;
                                    }
                                }
                            }
                        }
                        if (u == u1) break;
                    }
                };

                for (const auto& d : dirs) {
                    WorldNoise::DungeonRoom other;
                    if (!world.GetRoom(gx + d[0], gz + d[1], other)) continue;
                    if (other.floorY != room.floorY) continue;
                    if (!world.RoomSiteOk(other)) continue;

                    // Doorway: the wall opening and the first corridor cell
                    // beyond it, three wide and two blocks of headroom.
                    for (int step = 1; step <= 2; ++step) {
                        int bx = room.centerX + d[0] * (room.halfX + step);
                        int bz = room.centerZ + d[1] * (room.halfZ + step);
                        for (int l = -1; l <= 1; ++l) {
                            int px = (d[0] != 0) ? bx : room.centerX + l;
                            int pz = (d[1] != 0) ? bz : room.centerZ + l;
                            for (int dy = 1; dy <= 2; ++dy) {
                                ++doorChecks;
                                if (!IsOpen(world.GetVoxelAt(px, room.floorY + dy, pz)))
                                    ++doorBlocked;
                            }
                        }
                    }

                    if (d[0] == 1) {
                        int boundary = (room.cellX + 1) * WorldNoise::DUNGEON_CELL;
                        checkSpan(true, room.centerX, boundary, room.centerZ);
                        checkSpan(false, room.centerZ, other.centerZ, boundary);
                    } else if (d[0] == -1) {
                        int boundary = room.cellX * WorldNoise::DUNGEON_CELL;
                        checkSpan(true, room.centerX, boundary, room.centerZ);
                        checkSpan(false, room.centerZ, other.centerZ, boundary);
                    } else if (d[1] == 1) {
                        int boundary = (room.cellZ + 1) * WorldNoise::DUNGEON_CELL;
                        checkSpan(false, room.centerZ, boundary, room.centerX);
                        checkSpan(true, room.centerX, other.centerX, boundary);
                    } else {
                        int boundary = room.cellZ * WorldNoise::DUNGEON_CELL;
                        checkSpan(false, room.centerZ, boundary, room.centerX);
                        checkSpan(true, room.centerX, other.centerX, boundary);
                    }
                }

                if (!styleShown[room.style]) {
                    styleShown[room.style] = true;
                    ++shownStyles;
                    std::printf("ROOMSTYLE %d center=%d,%d,%d entrance=%d\n",
                                room.style, room.centerX, room.floorY + 3,
                                room.centerZ, room.entrance ? 1 : 0);
                }
            }

            if (!room.entrance) continue;
            ++entrances;
            if (!world.RoomSiteOk(room)) continue;

            WorldNoise::TerrainSample ts = world.GetTerrainSample(
                static_cast<float>(room.shaftX) + 0.5f,
                static_cast<float>(room.shaftZ) + 0.5f);
            if (!world.EntranceShaftAllowed(room, ts)) continue;
            ++checkedEntrances;

            int top = static_cast<int>(std::floor(ts.height));
            int open = 0;
            int total = 0;
            bool centerOpen = true;
            for (int y = room.ceilY; y < top; ++y) {
                for (int dz = -1; dz <= 1; ++dz) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        BlockType b = world.GetVoxelAt(room.shaftX + dx, y,
                                                       room.shaftZ + dz);
                        ++total;
                        if (IsOpen(b)) ++open;
                        if (dx == 0 && dz == 0 && !IsOpen(b)) centerOpen = false;
                    }
                }
            }
            int stairBlocks = 0;
            for (int sy = room.floorY; sy < top; ++sy) {
                for (int sz = -1; sz <= 1; ++sz) {
                    for (int sx = -1; sx <= 1; ++sx) {
                        if (sx == 0 && sz == 0) continue;
                        BlockType b = world.GetVoxelAt(room.shaftX + sx, sy,
                                                       room.shaftZ + sz);
                        if (b == BlockType::StairTread || b == BlockType::StairHeader)
                            ++stairBlocks;
                    }
                }
            }
            totalStairBlocks += stairBlocks;
            if (centerOpen) ++openEntrances;
            else {
                ++blockedShafts;
                if (blockedShafts <= 3)
                    std::printf("BLOCKED_ENTRANCE gx=%d gz=%d shaft=(%d,%d) "
                                "center_open=%d wide=%d/%d surface=%.1f\n",
                                gx, gz, room.shaftX, room.shaftZ, centerOpen ? 1 : 0,
                                open, total, ts.height);
            }

            if (printed < 5) {
                BlockType eye = world.GetVoxelAt(room.centerX, room.floorY + 3,
                                                 room.centerZ);
                std::printf("ROOM gx=%d gz=%d center=(%d,%d) floor=%d ceil=%d style=%d "
                            "entrance shaft=(%d,%d) surface=%.1f open=%d/%d eye=%d\n",
                            gx, gz, room.centerX, room.centerZ, room.floorY, room.ceilY,
                            room.style, room.shaftX, room.shaftZ, ts.height, open, total,
                            static_cast<int>(eye));
                ++printed;
            }
        }
    }

    std::printf("DUNGEONS rooms=%d entrances=%d eligible=%d fully_open=%d blocked=%d\n",
                rooms, entrances, checkedEntrances, openEntrances, blockedShafts);
    std::printf("ROOMS_STYLE hall=%d vault=%d ember=%d overgrown=%d shown=%d\n",
                styleCounts[0], styleCounts[1], styleCounts[2], styleCounts[3],
                shownStyles);
    std::printf("WALKABLE centre_blocked=%d corridor_samples=%d corridor_blocked=%d "
                "corridor_center_samples=%d corridor_center_blocked=%d\n",
                roomLaneBlocked, corridorChecks, corridorBlocked,
                corridorCenterChecks, corridorCenterBlocked);
    std::printf("DOORWAYS samples=%d blocked=%d\n", doorChecks, doorBlocked);
    std::printf("ENTRANCE_STAIRS tread_blocks=%d\n", totalStairBlocks);
    std::printf("WATER floating_blocks=%d\n", floatingWater);

    // Focused slice through the room printed above (center 11,-280, floor 30).
    std::printf("EAST_CORRIDOR y=31 x=12..48 z=-282..-278:\n");
    for (int z = -282; z <= -278; ++z) {
        std::printf(" z=%4d ", z);
        for (int x = 12; x <= 48; ++x) {
            BlockType b = world.GetVoxelAt(x, 31, z);
            char c = '?';
            switch (b) {
                case BlockType::Air: c = '.'; break;
                case BlockType::DungeonBrick: c = 'B'; break;
                case BlockType::MossyBrick: c = 'M'; break;
                case BlockType::Cobblestone: c = 'C'; break;
                case BlockType::Brazier: c = 'b'; break;
                case BlockType::Lava: c = 'L'; break;
                case BlockType::Stone: c = 'S'; break;
                default: c = 'x'; break;
            }
            std::putchar(c);
        }
        std::putchar('\n');
    }

    std::printf("SLICE x=11 y=33 z=-286..-274:\n");
    for (int y = 30; y <= 36; ++y) {
        std::printf(" y=%2d ", y);
        for (int z = -286; z <= -274; ++z) {
            BlockType b = world.GetVoxelAt(11, y, z);
            char c = '?';
            switch (b) {
                case BlockType::Air: c = '.'; break;
                case BlockType::DungeonBrick: c = 'B'; break;
                case BlockType::MossyBrick: c = 'M'; break;
                case BlockType::Cobblestone: c = 'C'; break;
                case BlockType::Brazier: c = 'b'; break;
                case BlockType::GlowCrystal: c = '*'; break;
                case BlockType::Lava: c = 'L'; break;
                case BlockType::Stone: c = 'S'; break;
                default: c = 'x'; break;
            }
            std::putchar(c);
        }
        std::putchar('\n');
    }

    // ---------------------------------------------------------------------
    // Cave biome / prop census (a 160x160 area, sampled every 2 blocks).
    // ---------------------------------------------------------------------
    std::map<std::string, int> counts;
    int mushrooms = 0, crystals = 0, lava = 0, carpets = 0, flowers = 0;
    int wood = 0, leaves = 0;
    int sampleMushroom[3] = {0, 0, 0};
    int sampleCrystal[3] = {0, 0, 0};
    int sampleLava[3] = {0, 0, 0};
    int sampleCave[3] = {0, 0, 0};
    bool haveMushroom = false, haveCrystal = false, haveLava = false, haveCave = false;
    float biomeMin = 10.0f, biomeMax = -10.0f, biomeSum = 0.0f;
    int biomeSamples = 0;

    for (int z = -90; z <= 90; z += 2) {
        for (int x = -90; x <= 90; x += 2) {
            WorldNoise::ColumnContext ctx = world.GetColumnContext(
                static_cast<float>(x), static_cast<float>(z));
            int depthTop = static_cast<int>(ctx.terrain.height);
            for (int y = 8; y <= depthTop + 18; y += 1) {
                BlockType b = world.GetBlockType(x, y, z, ctx);
                if (b == BlockType::GlowMushroom) {
                    ++mushrooms;
                    if (!haveMushroom) { sampleMushroom[0]=x; sampleMushroom[1]=y; sampleMushroom[2]=z; haveMushroom=true; }
                } else if (b == BlockType::GlowCrystal) {
                    ++crystals;
                    if (!haveCrystal) { sampleCrystal[0]=x; sampleCrystal[1]=y; sampleCrystal[2]=z; haveCrystal=true; }
                } else if (b == BlockType::Water) {
                    if (y > 4 && world.GetBlockType(x, y - 1, z, ctx) == BlockType::Air)
                        ++floatingWater;
                } else if (b == BlockType::Lava) {
                    ++lava;
                    if (!haveLava) { sampleLava[0]=x; sampleLava[1]=y; sampleLava[2]=z; haveLava=true; }
                } else if (b == BlockType::MossCarpet) {
                    ++carpets;
                } else if (b == BlockType::Flower) {
                    ++flowers;
                } else if (b == BlockType::Wood) {
                    ++wood;
                } else if (b == BlockType::Leaves || b == BlockType::PineLeaves) {
                    ++leaves;
                }
                if (b == BlockType::Air && y < depthTop - 6) {
                    if (!haveCave) { sampleCave[0]=x; sampleCave[1]=y; sampleCave[2]=z; haveCave=true; }
                    if ((mushrooms + crystals + lava) % 1 == 0) {
                        WorldNoise::CaveBiome biome = world.GetCaveBiome(
                            static_cast<float>(x), static_cast<float>(y),
                            static_cast<float>(z), ctx.terrain, ctx.cave);
                        counts[BiomeName(biome)]++;
                        biomeMin = (std::min)(biomeMin, ctx.cave.biome);
                        biomeMax = (std::max)(biomeMax, ctx.cave.biome);
                        biomeSum += ctx.cave.biome;
                        ++biomeSamples;
                    }
                }
            }
        }
    }

    std::printf("CAVES mushrooms=%d crystals=%d lava=%d moss=%d flowers=%d wood=%d leaves=%d\n",
                mushrooms, crystals, lava, carpets, flowers, wood, leaves);
    std::printf("CAVE_BIOMES");
    for (const auto& [name, count] : counts) std::printf(" %s=%d", name.c_str(), count);
    std::printf("\n");
    if (biomeSamples)
        std::printf("BIOME_FIELD min=%.3f max=%.3f mean=%.3f samples=%d\n",
                    biomeMin, biomeMax, biomeSum / static_cast<float>(biomeSamples),
                    biomeSamples);
    if (haveMushroom) std::printf("SAMPLE_MUSHROOM %d,%d,%d\n", sampleMushroom[0], sampleMushroom[1]+2, sampleMushroom[2]);
    if (haveCrystal)  std::printf("SAMPLE_CRYSTAL %d,%d,%d\n", sampleCrystal[0], sampleCrystal[1]+2, sampleCrystal[2]);
    if (haveLava)     std::printf("SAMPLE_LAVA %d,%d,%d\n", sampleLava[0], sampleLava[1]+2, sampleLava[2]);
    if (haveCave)     std::printf("SAMPLE_CAVE %d,%d,%d\n", sampleCave[0], sampleCave[1]+2, sampleCave[2]);

    // ---------------------------------------------------------------------
    // Find a roomy cave chamber and a direction with the most open space.
    // This is only for screenshots / manual inspection.
    // ---------------------------------------------------------------------
    int bestScore = -1;
    int bestX = 0, bestY = 0, bestZ = 0, bestYaw = 0;
    for (int z = -90; z <= 90; z += 3) {
        for (int x = -90; x <= 90; x += 3) {
            WorldNoise::ColumnContext ctx = world.GetColumnContext(
                static_cast<float>(x), static_cast<float>(z));
            int top = static_cast<int>(ctx.terrain.height) - 5;
            int runStart = -1;
            for (int y = 8; y <= top + 1; ++y) {
                bool air = y <= top && world.GetBlockType(x, y, z, ctx) == BlockType::Air;
                if (air && runStart < 0) runStart = y;
                if ((!air || y == top + 1) && runStart >= 0) {
                    int runEnd = y - 1;
                    int len = runEnd - runStart + 1;
                    if (len >= 8) {
                        int cy = runStart + len / 2;
                        // Roominess: a 7x7x5 box around the eye.
                        int score = 0;
                        for (int dy = -2; dy <= 2; ++dy) {
                            for (int dz = -3; dz <= 3; ++dz) {
                                for (int dx = -3; dx <= 3; ++dx) {
                                    BlockType b = world.GetVoxelAt(x + dx, cy + dy, z + dz);
                                    if (b == BlockType::Air) ++score;
                                }
                            }
                        }
                        if (score > bestScore) {
                            bestScore = score;
                            bestX = x; bestY = cy; bestZ = z;
                            int bestDir = -1;
                            for (int d = 0; d < 4; ++d) {
                                int ox = (d == 0) ? 1 : (d == 1) ? -1 : 0;
                                int oz = (d == 2) ? 1 : (d == 3) ? -1 : 0;
                                int open = 0;
                                for (int s = 1; s <= 8; ++s) {
                                    if (world.GetVoxelAt(x + ox * s, cy, z + oz * s) == BlockType::Air)
                                        ++open;
                                }
                                if (open > bestDir) {
                                    bestDir = open;
                                    bestYaw = (d == 0) ? 90 : (d == 1) ? 270 :
                                              (d == 2) ? 0 : 180;
                                }
                            }
                        }
                    }
                    runStart = -1;
                }
            }
        }
    }
    if (bestScore >= 0)
        std::printf("SHOWCASE_CAVE %d,%d,%d yaw=%d score=%d\n",
                    bestX, bestY, bestZ, bestYaw, bestScore);

    // ---------------------------------------------------------------------
    // Tree silhouette audit.  Cube World canopies are rounded cuboids with
    // the trunk buried inside the crown; a trunk poking through the top or a
    // crown whose leaves float away from the trunk reads as a glitch.
    // ---------------------------------------------------------------------
    int treeCount = 0;
    int trunkAboveCrown = 0;
    int leafWithoutTrunk = 0;
    int crownHoles = 0;
    int printedTrees = 0;
    for (int tcz = -40; tcz <= 40; ++tcz) {
        for (int tcx = -40; tcx <= 40; ++tcx) {
            WorldNoise::TreeInfo tree = world.GetTreeForCell(tcx, tcz);
            if (!tree.exists) continue;
            ++treeCount;

            WorldNoise::ColumnContext ctx = world.GetColumnContext(
                static_cast<float>(tree.anchorX) + 0.5f,
                static_cast<float>(tree.anchorZ) + 0.5f);
            int highestLeaf = -9999;
            int highestWood = -9999;
            int lowestLeaf = 9999;
            for (int dy = 1; dy <= tree.height + 4; ++dy) {
                for (int dz = -3; dz <= 3; ++dz) {
                    for (int dx = -3; dx <= 3; ++dx) {
                        BlockType b = world.SampleTreeBlock(
                            tree.anchorX + dx, tree.baseY + dy, tree.anchorZ + dz, ctx);
                        if (b == BlockType::Leaves || b == BlockType::PineLeaves ||
                            b == BlockType::AutumnLeaves) {
                            highestLeaf = (std::max)(highestLeaf, tree.baseY + dy);
                            lowestLeaf = (std::min)(lowestLeaf, tree.baseY + dy);
                        } else if (b == BlockType::Wood) {
                            highestWood = (std::max)(highestWood, tree.baseY + dy);
                        }
                    }
                }
            }
            if (highestWood > highestLeaf) ++trunkAboveCrown;
            if (highestLeaf < 0 || highestLeaf <= tree.baseY + 1) ++leafWithoutTrunk;
            // The top layer must have a leaf block at the trunk axis.
            if (world.SampleTreeBlock(tree.anchorX, highestLeaf, tree.anchorZ, ctx) ==
                BlockType::Wood)
                ++crownHoles;

            if (printedTrees < 6) {
                std::printf("TREE type=%d base=%d height=%d anchor=%d,%d leaf=[%d..%d] "
                            "wood_top=%d\n",
                            tree.type, tree.baseY, tree.height, tree.anchorX,
                            tree.anchorZ, lowestLeaf, highestLeaf, highestWood);
                ++printedTrees;
            }
        }
    }
    std::printf("TREES count=%d trunk_above_crown=%d leaf_without_trunk=%d crown_holes=%d\n",
                treeCount, trunkAboveCrown, leafWithoutTrunk, crownHoles);

    // Water must never occupy dungeon interiors.
    int dungeonWater = 0;
    for (int gz = -8; gz <= 8; ++gz) {
        for (int gx = -8; gx <= 8; ++gx) {
            WorldNoise::DungeonRoom room;
            if (!world.GetRoom(gx, gz, room) || !world.RoomSiteOk(room)) continue;
            for (int y = room.floorY + 1; y <= room.ceilY - 1; ++y) {
                for (int z = room.centerZ - room.halfZ + 1;
                     z <= room.centerZ + room.halfZ - 1; ++z) {
                    for (int x = room.centerX - room.halfX + 1;
                         x <= room.centerX + room.halfX - 1; ++x) {
                        if (world.GetVoxelAt(x, y, z) == BlockType::Water)
                            ++dungeonWater;
                    }
                }
            }
        }
    }
    std::printf("WATER dungeon_blocks=%d\n", dungeonWater);

    return blockedShafts == 0 ? 0 : 1;
}
