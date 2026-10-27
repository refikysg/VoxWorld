#include "VoxelLight.h"

#include <algorithm>
#include <cstddef>

namespace {

constexpr int kDir[6][3] = {
    { 1, 0, 0}, {-1, 0, 0},
    { 0, 1, 0}, { 0,-1, 0},
    { 0, 0, 1}, { 0, 0,-1},
};

// Breadth-first relaxation over one light plane.  `skyPass` enables the
// one special rule of skylight: a full-strength (15) shaft does not lose a
// level when it steps straight down, which is why an open shaft stays bright
// all the way to the ground.  Dimmer skylight attenuates in every direction.
void Flood(VoxelLight::Volume& v,
           std::vector<uint8_t>& light,
           std::vector<int>& queue,
           bool skyPass) {
    const int rowSize = v.sizeX * v.sizeZ;
    size_t head = 0;

    while (head < queue.size()) {
        const int index = queue[head++];
        const int level = light[static_cast<size_t>(index)];
        if (level <= 0) continue;

        const int y = index / rowSize;
        const int rem = index % rowSize;
        const int z = rem / v.sizeX;
        const int x = rem % v.sizeX;

        for (const auto& d : kDir) {
            const int nx = x + d[0];
            const int ny = y + d[1];
            const int nz = z + d[2];
            if (!v.InBounds(nx, ny, nz)) continue;

            const int n = v.Index(nx, ny, nz);
            if (VoxelLight::IsOpaque(static_cast<BlockType>(v.blocks[n])))
                continue;

            int next = level - 1;
            if (skyPass && level == VoxelLight::kMaxLevel && d[1] < 0)
                next = VoxelLight::kMaxLevel;

            if (next > light[static_cast<size_t>(n)]) {
                light[static_cast<size_t>(n)] = static_cast<uint8_t>(next);
                queue.push_back(n);
            }
        }
    }
    queue.clear();
}

} // namespace

void VoxelLight::Compute(Volume& v) {
    if (v.blocks.empty()) return;
    std::vector<int> queue;
    queue.reserve(1024);

    // ---- Sky light -------------------------------------------------------
    // Every air cell above a column's highest opaque block starts at 15.
    // Cells below it start at 0 and can only receive light sideways from the
    // flood fill, which carves the soft gradient under an overhang.
    std::fill(v.sky.begin(), v.sky.end(), uint8_t{0});
    for (int z = 0; z < v.sizeZ; ++z) {
        for (int x = 0; x < v.sizeX; ++x) {
            int level = kMaxLevel;
            for (int y = v.sizeY - 1; y >= 0; --y) {
                const int i = v.Index(x, y, z);
                if (IsOpaque(static_cast<BlockType>(v.blocks[static_cast<size_t>(i)]))) {
                    level = 0;
                    v.sky[static_cast<size_t>(i)] = 0;
                } else {
                    v.sky[static_cast<size_t>(i)] = static_cast<uint8_t>(
                        level == kMaxLevel ? kMaxLevel : 0);
                }
            }
        }
    }

    // Only full-strength cells on the boundary of a shadow need to propagate;
    // a cell surrounded by other 15s cannot raise anything.
    for (int y = 0; y < v.sizeY; ++y) {
        for (int z = 0; z < v.sizeZ; ++z) {
            for (int x = 0; x < v.sizeX; ++x) {
                const int i = v.Index(x, y, z);
                if (v.sky[static_cast<size_t>(i)] != kMaxLevel) continue;

                bool boundary = false;
                for (const auto& d : kDir) {
                    const int nx = x + d[0];
                    const int ny = y + d[1];
                    const int nz = z + d[2];
                    if (!v.InBounds(nx, ny, nz)) continue;
                    const int n = v.Index(nx, ny, nz);
                    if (IsOpaque(static_cast<BlockType>(v.blocks[static_cast<size_t>(n)])))
                        continue;
                    if (v.sky[static_cast<size_t>(n)] < kMaxLevel) {
                        boundary = true;
                        break;
                    }
                }
                if (boundary) queue.push_back(i);
            }
        }
    }
    Flood(v, v.sky, queue, true);

    // ---- Block light -----------------------------------------------------
    std::fill(v.block.begin(), v.block.end(), uint8_t{0});
    for (int y = 0; y < v.sizeY; ++y) {
        for (int z = 0; z < v.sizeZ; ++z) {
            for (int x = 0; x < v.sizeX; ++x) {
                const int i = v.Index(x, y, z);
                const int emission = Emission(
                    static_cast<BlockType>(v.blocks[static_cast<size_t>(i)]));
                if (emission > 0) {
                    v.block[static_cast<size_t>(i)] = static_cast<uint8_t>(emission);
                    queue.push_back(i);
                }
            }
        }
    }
    Flood(v, v.block, queue, false);
}
