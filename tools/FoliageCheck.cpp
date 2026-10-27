// QA: dump the voxel foliage placements and mesh for a few chunks.
//
// Proves the MagicaVoxel assets are placed, sized, grounded and meshed
// without needing a window or a screenshot.
#include "Chunk.h"
#include "Foliage.h"
#include "WorldNoise.h"

#include <cstdio>
#include <map>

int main() {
    WorldNoise world;
    world.Initialize(1337);

    std::map<int, int> byModel;
    int totalPlacements = 0;
    int floating = 0;
    int ungrounded = 0;
    size_t totalVerts = 0;
    size_t totalTris = 0;
    int chunksWithFoliage = 0;

    for (int cz = -2; cz <= 2; ++cz) {
        for (int cx = -2; cx <= 2; ++cx) {
            Chunk chunk(cx, cz);
            chunk.GenerateTerrain(world);
            ChunkMeshData mesh = chunk.BuildFoliageMesh();

            const auto& list = chunk.GetFoliage();
            if (!list.empty()) ++chunksWithFoliage;
            totalPlacements += static_cast<int>(list.size());
            for (const Foliage::Placement& p : list) {
                byModel[static_cast<int>(p.model)]++;

                // Grounding: the column under the placement must be solid and
                // the model must start exactly one block above it.
                int ground = static_cast<int>(world.GetTerrainSample(
                    static_cast<float>(p.x) + 0.5f,
                    static_cast<float>(p.z) + 0.5f).height);
                if (p.y != ground + 1) {
                    ++ungrounded;
                    if (ungrounded <= 5) {
                        std::printf("UNGROUNDED model=%s pos=%d,%d,%d ground=%d\n",
                                    Foliage::kModels[p.model].name,
                                    p.x, p.y, p.z, ground);
                    }
                }

                // Every placement must own its own minimum corner cell,
                // otherwise the model would be duplicated at a seam.
                if (WorldNoise::FloorDiv(p.x, Chunk::FOLIAGE_CELL) != chunk.GetFoliageCellX() ||
                    WorldNoise::FloorDiv(p.z, Chunk::FOLIAGE_CELL) != chunk.GetFoliageCellZ()) {
                    ++floating;
                }
            }
            totalVerts += mesh.vertices.size();
            totalTris += mesh.indices.size() / 3;
        }
    }

    std::printf("FOLIAGE chunks=%d placements=%d verts=%zu tris=%zu\n",
                chunksWithFoliage, totalPlacements, totalVerts, totalTris);
    std::printf("CHECKS ungrounded=%d wrong_owner=%d\n", ungrounded, floating);
    std::printf("AVERAGE placements/chunk=%.1f verts/chunk=%zu\n",
                static_cast<double>(totalPlacements) / 25.0, totalVerts / 25);
    int shown = 0;
    for (const auto& [model, count] : byModel) {
        std::printf("  %-22s %d\n", Foliage::kModels[model].name, count);
        if (++shown >= 10) { std::printf("  ...\n"); break; }
    }

    // One model alone, to confirm scale and grounding.
    Foliage::Placement p;
    p.model = Foliage::Model_tree_medium;
    p.x = 0; p.y = 60; p.z = 0;
    std::vector<Vertex> v;
    std::vector<uint32_t> i;
    Foliage::AppendModel(p, 1.0f, 1.0f, v, i);
    float minY = 1e9f, maxY = -1e9f, minX = 1e9f, maxX = -1e9f;
    for (const Vertex& vert : v) {
        minY = (std::min)(minY, vert.position.y);
        maxY = (std::max)(maxY, vert.position.y);
        minX = (std::min)(minX, vert.position.x);
        maxX = (std::max)(maxX, vert.position.x);
    }
    std::printf("MODEL tree_medium verts=%zu tris=%zu x=[%.1f..%.1f] y=[%.1f..%.1f]\n",
                v.size(), i.size() / 3, minX, maxX, minY, maxY);
    return 0;
}
