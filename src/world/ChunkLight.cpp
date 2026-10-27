// Per-chunk voxel lighting.
//
// Light is recomputed for the chunk plus a 16-block halo, because a level-15
// source just outside the chunk can still reach its edge.  The halo is
// described by the deterministic terrain generator plus the world edit
// overlay, so the result is a pure function of (chunk position, terrain,
// edits) and can run on a worker thread with no cross-chunk state.
//
// Only the chunk plus its one-block border is kept; that border is what the
// mesher samples for smooth lighting on chunk-edge faces.
#include "Chunk.h"

#include <algorithm>
#include <vector>

namespace {
// A level-15 light reaches 15 blocks; the extra block covers the mesher's
// one-cell border, whose light can itself depend on 15 blocks out.
constexpr int kHalo = 16;
constexpr int kRegionX = CHUNK_SIZE_X + 2 * kHalo;
constexpr int kRegionZ = CHUNK_SIZE_Z + 2 * kHalo;
} // namespace

bool Chunk::ComputeLight(const TerrainGenerator& terrain, const EditMap* edits) {
    const int baseX = m_chunkX * CHUNK_SIZE_X;
    const int baseZ = m_chunkZ * CHUNK_SIZE_Z;
    const int minX  = baseX - kHalo;
    const int minZ  = baseZ - kHalo;

    // Highest block anywhere in the halo.  Above it every cell is open sky:
    // skylight 15, block light 0, so the working volume can stop there.
    int highest = 0;
    for (int z = 0; z < kRegionZ; ++z) {
        const int wz = minZ + z;
        for (int x = 0; x < kRegionX; ++x) {
            const int wx = minX + x;
            const auto ctx = terrain.GetColumnContextAt(wx, wz);
            const int h = std::clamp(static_cast<int>(ctx.terrain.height),
                                     1, CHUNK_SIZE_Y - 1);
            highest = (std::max)(highest, h);
        }
    }
    if (edits) {
        for (const auto& [pos, type] : *edits) {
            if (type == BlockType::Air) continue;
            if (pos.x < minX || pos.x >= minX + kRegionX ||
                pos.z < minZ || pos.z >= minZ + kRegionZ)
                continue;
            highest = (std::max)(highest, pos.y);
        }
    }

    const int sizeY = std::clamp(highest + 2, 2, CHUNK_SIZE_Y);

    VoxelLight::Volume volume;
    volume.minX = minX;
    volume.minZ = minZ;
    volume.Resize(kRegionX, sizeY, kRegionZ);

    // Inside this chunk the stored blocks are authoritative (generation has
    // already applied its fill rules and the edit overlay).  Outside, the
    // generator plus the overlay describe the world exactly.
    for (int z = 0; z < kRegionZ; ++z) {
        const int wz = minZ + z;
        const int lz = wz - baseZ;
        for (int x = 0; x < kRegionX; ++x) {
            const int wx = minX + x;
            const int lx = wx - baseX;
            const bool inside = static_cast<unsigned>(lx) < CHUNK_SIZE_X &&
                                static_cast<unsigned>(lz) < CHUNK_SIZE_Z;
            const auto ctx = terrain.GetColumnContextAt(wx, wz);

            for (int y = 0; y < sizeY; ++y) {
                BlockType block = inside ? GetBlock(lx, y, lz)
                                         : terrain.GetBlockType(wx, y, wz, ctx);
                if (const BlockType* edit = FindEdit(edits, wx, y, wz))
                    block = *edit;
                volume.blocks[volume.Index(x, y, z)] = static_cast<uint8_t>(block);
            }
        }
    }

    VoxelLight::Compute(volume);

    // ---- Store the chunk and its border ---------------------------------
    const std::vector<uint8_t> previous(m_light.begin(), m_light.end());
    m_light.fill(uint8_t{0});

    for (int y = 0; y < sizeY; ++y) {
        for (int z = -LIGHT_PAD; z <= CHUNK_SIZE_Z + LIGHT_PAD - 1; ++z) {
            const int vz = (baseZ + z) - minZ;
            for (int x = -LIGHT_PAD; x <= CHUNK_SIZE_X + LIGHT_PAD - 1; ++x) {
                const int vx = (baseX + x) - minX;
                const int32_t i = volume.Index(vx, y, vz);
                m_light[LightIndex(x, y, z)] = VoxelLight::Pack(
                    volume.sky[static_cast<size_t>(i)],
                    volume.block[static_cast<size_t>(i)]);
            }
        }
    }

    // Everything above the working volume is under open sky.
    for (int y = sizeY; y <= CHUNK_SIZE_Y; ++y) {
        for (int z = -LIGHT_PAD; z <= CHUNK_SIZE_Z + LIGHT_PAD - 1; ++z)
            for (int x = -LIGHT_PAD; x <= CHUNK_SIZE_X + LIGHT_PAD - 1; ++x)
                m_light[LightIndex(x, y, z)] =
                    VoxelLight::Pack(VoxelLight::kMaxLevel, 0);
    }

    return !std::equal(m_light.begin(), m_light.end(), previous.begin());
}
