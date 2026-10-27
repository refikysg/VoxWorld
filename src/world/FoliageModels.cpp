#include "FoliageModels.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <utility>

namespace Foliage {
namespace {

// ---- Palette ---------------------------------------------------------------
// ABGR, matching the packing the mesher already expects.  The colours follow
// the old hand-authored pack: warm bark, two foliage greens, saturated petals.
constexpr uint32_t C(uint8_t r, uint8_t g, uint8_t b) {
    return 0xFF000000u | (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(r);
}

constexpr uint32_t kBarkDark  = C(74, 50, 28);
constexpr uint32_t kBarkLight = C(96, 66, 38);
constexpr uint32_t kLeafDark  = C(30, 82, 44);
constexpr uint32_t kLeafMid   = C(46, 104, 52);
constexpr uint32_t kLeafLight = C(72, 132, 58);

constexpr uint32_t kRedDark   = C(135, 6, 6);
constexpr uint32_t kRedLight  = C(190, 68, 68);
constexpr uint32_t kBlueDark  = C(35, 102, 141);
constexpr uint32_t kBlueLight = C(99, 171, 217);
constexpr uint32_t kYellowDark  = C(215, 186, 0);
constexpr uint32_t kYellowLight = C(255, 240, 147);
constexpr uint32_t kPurpleDark  = C(105, 64, 168);
constexpr uint32_t kPurpleLight = C(217, 127, 163);
constexpr uint32_t kWhiteDark   = C(163, 163, 163);
constexpr uint32_t kWhiteLight  = C(196, 196, 196);
constexpr uint32_t kOrangeDark  = C(204, 87, 3);
constexpr uint32_t kOrangeLight = C(245, 146, 65);

constexpr uint32_t kRockDark  = C(70, 70, 70);
constexpr uint32_t kRockMid   = C(90, 90, 90);
constexpr uint32_t kRockLight = C(112, 112, 112);

constexpr uint32_t kMushroomCap   = C(174, 72, 72);
constexpr uint32_t kMushroomSpot  = C(196, 167, 123);

// Conifer needles: deep, slightly blue-shifted greens.
constexpr uint32_t kPineDark   = C(22, 74, 46);
constexpr uint32_t kPineMid    = C(30, 94, 56);
constexpr uint32_t kPineLight  = C(44, 112, 68);

// Birch bark and warm autumn foliage.
constexpr uint32_t kBirchBark   = C(226, 224, 214);
constexpr uint32_t kBirchMark   = C(70, 68, 62);
constexpr uint32_t kBirchLeaf   = C(126, 168, 58);
constexpr uint32_t kBirchLeafD  = C(96, 138, 44);
constexpr uint32_t kBirchLeafL  = C(158, 194, 82);

// Willow: pale drooping strands.
constexpr uint32_t kWillowDark  = C(96, 138, 52);
constexpr uint32_t kWillowMid   = C(122, 166, 66);
constexpr uint32_t kWillowLight = C(150, 190, 84);

// ---- Deterministic RNG -----------------------------------------------------
struct Rng {
    uint32_t state;

    explicit Rng(uint32_t seed) : state(seed ? seed : 0x9E3779B9u) {}

    uint32_t next() {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }
    int range(int lo, int hi) {
        if (hi <= lo) return lo;
        return lo + static_cast<int>(next() % static_cast<uint32_t>(hi - lo + 1));
    }
    float unit() {
        return static_cast<float>(next() & 0xFFFFFFu) / 16777215.0f;
    }
    bool chance(float p) { return unit() < p; }
};

uint32_t Hash3(int x, int y, int z, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(x) * 0x9E3779B1u;
    h ^= static_cast<uint32_t>(y) * 0x85EBCA77u;
    h ^= static_cast<uint32_t>(z) * 0xC2B2AE3Du;
    h ^= seed * 0x27D4EB2Fu;
    h ^= h >> 15; h *= 0x2C1B3C6Du;
    h ^= h >> 12; h *= 0x297A2D39u;
    h ^= h >> 15;
    return h;
}

// ---- Voxel grid ------------------------------------------------------------
class Grid {
public:
    Grid(int sx, int sy, int sz)
        : sx(sx), sy(sy), sz(sz),
          cells(static_cast<size_t>(sx) * sy * sz, 0) {}

    int sx, sy, sz;
    std::vector<uint8_t>  cells;
    std::vector<uint32_t> palette;

    bool inBounds(int x, int y, int z) const {
        return x >= 0 && y >= 0 && z >= 0 && x < sx && y < sy && z < sz;
    }

    uint8_t color(uint32_t abgr) {
        for (size_t i = 0; i < palette.size(); ++i)
            if (palette[i] == abgr) return static_cast<uint8_t>(i + 1);
        palette.push_back(abgr);
        return static_cast<uint8_t>(palette.size());
    }

    void put(int x, int y, int z, uint32_t abgr) {
        if (!inBounds(x, y, z)) return;
        cells[static_cast<size_t>(x) +
              static_cast<size_t>(sx) *
                  (static_cast<size_t>(z) + static_cast<size_t>(sz) * y)] =
            color(abgr);
    }

    bool solid(int x, int y, int z) const {
        return inBounds(x, y, z) && cells[index(x, y, z)] != 0;
    }

    size_t index(int x, int y, int z) const {
        return static_cast<size_t>(x) +
               static_cast<size_t>(sx) *
                   (static_cast<size_t>(z) + static_cast<size_t>(sz) * y);
    }

    ModelInfo finish(const char* name, Kind kind) const {
        int minX = sx, maxX = -1, minY = sy, maxY = -1, minZ = sz, maxZ = -1;
        for (int y = 0; y < sy; ++y) {
            for (int z = 0; z < sz; ++z) {
                for (int x = 0; x < sx; ++x) {
                    if (cells[index(x, y, z)] == 0) continue;
                    minX = (std::min)(minX, x);
                    maxX = (std::max)(maxX, x);
                    minY = (std::min)(minY, y);
                    maxY = (std::max)(maxY, y);
                    minZ = (std::min)(minZ, z);
                    maxZ = (std::max)(maxZ, z);
                }
            }
        }

        ModelInfo model;
        model.name = name;
        model.kind = kind;
        model.palette = palette;

        // Empty model: keep a single solid voxel so nothing downstream has to
        // special-case a zero-sized grid.
        if (maxX < 0) {
            model.sizeX = model.sizeY = model.sizeZ = 1;
            model.voxels.assign(1, 0);
            return model;
        }

        const int nx = maxX - minX + 1;
        const int ny = maxY - minY + 1;
        const int nz = maxZ - minZ + 1;
        model.sizeX = static_cast<uint8_t>(nx);
        model.sizeY = static_cast<uint8_t>(ny);
        model.sizeZ = static_cast<uint8_t>(nz);
        model.voxels.assign(static_cast<size_t>(nx) * ny * nz, 0);

        for (int y = 0; y < ny; ++y) {
            for (int z = 0; z < nz; ++z) {
                for (int x = 0; x < nx; ++x) {
                    model.voxels[static_cast<size_t>(x) +
                                 static_cast<size_t>(nx) *
                                     (static_cast<size_t>(z) +
                                      static_cast<size_t>(nz) * y)] =
                        cells[index(x + minX, y + minY, z + minZ)];
                }
            }
        }
        return model;
    }
};

// ---- Shared helpers --------------------------------------------------------
uint32_t LeafColor(int x, int y, int z, float edge) {
    uint32_t c = ((y & 3) < 2) ? kLeafMid : kLeafLight;
    if (edge > 0.80f) c = kLeafDark;
    const uint32_t h = Hash3(x, y, z, 0x51EDu);
    if ((h & 7u) == 0u) c = kLeafDark;
    else if ((h & 31u) == 0u) c = kLeafLight;
    return c;
}

void BarkColumn(Grid& g, int x, int y, int z, int width) {
    for (int a = 0; a < width; ++a) {
        for (int b = 0; b < width; ++b) {
            // Organic mottling, not a checkerboard: the old (y+a+b) test
            // produced a visible grid across every trunk.
            const uint32_t h = Hash3(x + a, y, z + b, 0xBA12u);
            const uint32_t c = ((h & 7u) < 5u) ? kBarkDark : kBarkLight;
            g.put(x + a, y, z + b, c);
        }
    }
}

// ---- Trees -----------------------------------------------------------------
ModelInfo MakeTree(Kind kind, int variant) {
    Rng rng(0x51ED270Bu + static_cast<uint32_t>(kind) * 0x9E3779B1u +
            static_cast<uint32_t>(variant + 1) * 0x85EBCA77u);

    int height = 14;
    int maxRadius = 6;
    int trunkWidth = 1;
    switch (kind) {
        case Kind::TreeSmall:
            height = 13 + rng.range(0, 2);
            maxRadius = 5 + rng.range(0, 1);
            trunkWidth = 2;
            break;
        case Kind::TreeMedium:
            height = 25 + rng.range(0, 3);
            maxRadius = 7 + rng.range(0, 1);
            trunkWidth = 3;
            break;
        case Kind::TreeLarge:
            height = 35 + rng.range(0, 3);
            maxRadius = 9 + rng.range(0, 1);
            trunkWidth = 4;
            break;
        default: // TreeXL
            height = 46 + rng.range(0, 3);
            maxRadius = 12 + rng.range(0, 1);
            trunkWidth = 5;
            break;
    }

    const int sx = maxRadius * 2 + 10;
    const int sz = maxRadius * 2 + 10;
    const int sy = height + 2;
    Grid g(sx, sy, sz);

    const int cx = sx / 2;
    const int cz = sz / 2;
    const int trunkTop = static_cast<int>(height * (0.60f + rng.unit() * 0.06f));
    const int lean = rng.range(-1, 1) * (kind == Kind::TreeXL ? 2 : 1);

    int centerX = cx;
    int centerZ = cz;
    for (int y = 0; y <= trunkTop; ++y) {
        const int tx = cx + lean * y / (std::max)(1, trunkTop);
        BarkColumn(g, tx, y, cz, trunkWidth);
        centerX = tx + (trunkWidth - 1) / 2;
        centerZ = cz + (trunkWidth - 1) / 2;
    }

    // Root flare: one voxel in each direction is enough to seat the trunk.
    const int rootDirs[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    for (const auto& d : rootDirs)
        g.put(centerX + d[0], 0, centerZ + d[1], kBarkDark);

    // Crown: three to five flat tiers of decreasing radius, each a rounded
    // square.  The steps give the blocky silhouette the pack had; the colour
    // bands every two voxels give it the stacked-foliage read.
    const int canopyBottom = (std::max)(2, trunkTop - 1);
    const int canopyH = height - canopyBottom;
    const int tierCount = 3 + (canopyH >= 14 ? 1 : 0) + (canopyH >= 22 ? 1 : 0);
    static constexpr float kTier3[3] = {1.00f, 0.96f, 0.72f};
    static constexpr float kTier4[4] = {1.00f, 1.00f, 0.92f, 0.70f};
    static constexpr float kTier5[5] = {1.00f, 1.00f, 0.96f, 0.86f, 0.66f};
    const float* factors = (tierCount == 3) ? kTier3
                         : (tierCount == 4) ? kTier4 : kTier5;

    for (int tier = 0; tier < tierCount; ++tier) {
        const int y0 = canopyBottom + (tier * canopyH) / tierCount;
        const int y1 = canopyBottom + ((tier + 1) * canopyH) / tierCount - 1;
        if (y1 < y0) continue;

        const int r = (std::max)(1, static_cast<int>(maxRadius * factors[tier] + 0.5f));
        for (int y = y0; y <= y1; ++y) {
            const int band = (y - canopyBottom) / 2;
            for (int dz = -r; dz <= r; ++dz) {
                for (int dx = -r; dx <= r; ++dx) {
                    const float nx = static_cast<float>(dx) / static_cast<float>(r);
                    const float nz = static_cast<float>(dz) / static_cast<float>(r);
                    const float ax = std::abs(nx), az = std::abs(nz);
                    const float q = ax * ax * ax + az * az * az;
                    if (q > 1.0f) continue;

                    uint32_t c;
                    switch (band % 3) {
                        case 0:  c = kLeafDark;  break;
                        case 1:  c = kLeafMid;   break;
                        default: c = kLeafLight; break;
                    }
                    // Only darken the very corners; darkening the whole flat
                    // side produced vertical stripes instead of horizontal
                    // foliage bands.
                    if (ax > 0.94f && az > 0.94f) c = kLeafDark;
                    if (y == y0) c = kLeafDark;
                    const uint32_t h = Hash3(centerX + dx, y, centerZ + dz, 0xBEEFu);
                    if ((h & 31u) == 0u) c = kLeafDark;
                    else if ((h & 127u) == 0u) c = kLeafLight;
                    if (r >= 9 && (h % 61u) == 0u) continue;
                    g.put(centerX + dx, y, centerZ + dz, c);
                }
            }
        }
    }

    // One overhanging row under the crown.
    {
        const int y = canopyBottom - 1;
        const int r = static_cast<int>(maxRadius * 0.86f + 0.5f);
        if (y >= 1 && r >= 1) {
            for (int dz = -r; dz <= r; ++dz)
                for (int dx = -r; dx <= r; ++dx)
                    if (dx * dx + dz * dz <= r * r + r)
                        g.put(centerX + dx, y, centerZ + dz, kLeafDark);
        }
    }

    // A few clumps just outside the silhouette, so the crown is not perfectly
    // circular when seen from above.
    for (int k = 0; k < 5; ++k) {
        const float ang = rng.unit() * 6.2831853f;
        const int y = canopyBottom + rng.range(canopyH / 4, (std::max)(canopyH / 4, (3 * canopyH) / 4));
        const int r = static_cast<int>(maxRadius * 0.92f) + 1;
        g.put(centerX + static_cast<int>(std::cos(ang) * r), y,
              centerZ + static_cast<int>(std::sin(ang) * r),
              (k & 1) ? kLeafLight : kLeafMid);
    }

    // Flat crown cap.
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            if (dx * dx + dz * dz <= 2)
                g.put(centerX + dx, height - 1, centerZ + dz, kLeafLight);

    // A few short branches visible under the crown.
    for (int i = 0; i < 3; ++i) {
        const int by = canopyBottom - 1 + i;
        const int dir = (i & 1) ? 1 : -1;
        for (int s = 1; s <= 2; ++s)
            g.put(centerX + dir * s, by, centerZ, kBarkDark);
    }

    // Ragged fringe under the canopy so the silhouette is not a clean disc.
    const int fringe = rng.range(3, 6);
    for (int i = 0; i < fringe; ++i) {
        const int fx = centerX + rng.range(-maxRadius, maxRadius);
        const int fz = centerZ + rng.range(-maxRadius, maxRadius);
        if ((fx - centerX) * (fx - centerX) + (fz - centerZ) * (fz - centerZ) >
            maxRadius * maxRadius)
            continue;
        g.put(fx, canopyBottom - 1, fz, kLeafDark);
    }

    return g.finish("tree", kind);
}

// ---- Stump -----------------------------------------------------------------
ModelInfo MakeStump(int variant) {
    Rng rng(0x51A9u + static_cast<uint32_t>(variant + 1) * 0x9E3779B1u);
    const int h = 6 + rng.range(0, 2);
    Grid g(11, h + 1, 11);
    const int cx = 5;
    const int cz = 5;

    for (int y = 0; y < h; ++y)
        BarkColumn(g, cx, y, cz, 3);
    for (const auto& d : {std::pair{-1, 0}, std::pair{1, 0},
                          std::pair{0, -1}, std::pair{0, 1}}) {
        const int len = rng.range(1, 2);
        for (int s = 1; s <= len; ++s)
            g.put(cx + 1 + d.first * s, 0, cz + 1 + d.second * s, kBarkDark);
    }
    // Ragged top and a little moss.
    g.put(cx, h, cz, kBarkLight);
    g.put(cx + 2, h, cz + 2, kLeafDark);
    g.put(cx, h - 1, cz + 2, kLeafDark);
    return g.finish("stump", Kind::Stump);
}

// ---- Bush ------------------------------------------------------------------
ModelInfo MakeBush(int variant) {
    Rng rng(0xB105Bu + static_cast<uint32_t>(variant + 1) * 0x85EBCA77u);
    const int sx = 9, sy = 8, sz = 9;
    Grid g(sx, sy, sz);
    const float cx = 4.0f, cy = 2.4f, cz = 4.0f;
    const float rx = 3.1f + rng.unit() * 0.5f;
    const float ry = 2.4f + rng.unit() * 0.4f;
    const float rz = 3.1f + rng.unit() * 0.5f;

    for (int y = 0; y < sy; ++y) {
        for (int z = 0; z < sz; ++z) {
            for (int x = 0; x < sx; ++x) {
                const float dx = (x - cx) / rx;
                const float dy = (y - cy) / ry;
                const float dz = (z - cz) / rz;
                const float noise = (Hash3(x, y, z, 0xB05Bu) & 255u) / 255.0f;
                const float d = dx * dx + dy * dy + dz * dz + noise * 0.22f;
                if (d > 1.0f) continue;
                g.put(x, y, z, LeafColor(x, y, z, d));
            }
        }
    }
    // A couple of dark gaps at the base.
    for (int i = 0; i < 3; ++i)
        g.put(4 + rng.range(-2, 2), 0, 4 + rng.range(-2, 2), kLeafDark);
    return g.finish("bush", Kind::Bush);
}

// ---- Grass -----------------------------------------------------------------
void Blade(Grid& g, Rng& rng, int x, int z, int maxH) {
    const int h = rng.range(3, maxH);
    const int leanX = rng.range(-1, 1);
    const int leanZ = rng.range(-1, 1);
    for (int y = 0; y < h; ++y) {
        const int bx = x + (leanX * y) / (std::max)(1, h - 1);
        const int bz = z + (leanZ * y) / (std::max)(1, h - 1);
        const uint32_t c = (y == h - 1) ? kLeafLight
                                        : ((y & 1) ? kLeafMid : kLeafDark);
        g.put(bx, y, bz, c);
        // Lower half of each blade is two voxels wide, so a tuft still reads
        // at a distance instead of collapsing to a one-pixel line.
        if (y * 2 < h) {
            if (leanX == 0) g.put(bx + 1, y, bz, c);
            else            g.put(bx, y, bz + 1, c);
        }
    }
}

void GrassBase(Grid& g, Rng& rng, int maxH) {
    // A low clump hides the individual stems and grounds the tuft.
    for (int y = 0; y <= 1; ++y) {
        for (int z = 2; z <= 4; ++z) {
            for (int x = 2; x <= 4; ++x) {
                if (x == 3 && z == 3 && y == 0) continue;
                if ((Hash3(x, y, z, 0x6A55u) & 3u) == 0u) continue;
                g.put(x, y, z, (y == 0) ? kLeafDark : kLeafMid);
            }
        }
    }
    const int blades = 8 + rng.range(0, 4);
    for (int i = 0; i < blades; ++i)
        Blade(g, rng, rng.range(1, 5), rng.range(1, 5), maxH);
}

ModelInfo MakeGrass(int variant, int maxH) {
    Rng rng(0x6A55u + static_cast<uint32_t>(variant + 1) * 0x9E3779B1u);
    Grid g(7, 7, 7);
    GrassBase(g, rng, maxH);
    return g.finish("grass", Kind::Grass);
}

// ---- Flowering grass -------------------------------------------------------
ModelInfo MakeBloom(int variant) {
    Rng rng(0xB100Du + static_cast<uint32_t>(variant + 1) * 0x85EBCA77u);
    Grid g(7, 7, 7);

    uint32_t primary = kYellowLight;
    uint32_t secondary = kBlueLight;
    if (variant == 0) primary = kBlueLight;
    if (variant == 1) primary = kYellowLight;
    if (variant == 2) { primary = kBlueLight; secondary = kYellowLight; }

    GrassBase(g, rng, 5);

    // Petal clusters on top of a few stems.
    const int clusters = 3 + rng.range(0, 2);
    for (int i = 0; i < clusters; ++i) {
        const int x = rng.range(1, 5);
        const int z = rng.range(1, 5);
        const int y = rng.range(3, 6);
        const uint32_t petal = (i & 1) ? secondary : primary;
        g.put(x, y, z, petal);
        g.put(x + 1, y, z, petal);
        g.put(x - 1, y, z, petal);
        g.put(x, y, z + 1, petal);
        g.put(x, y, z - 1, petal);
        g.put(x, y + 1, z, kWhiteLight);
    }
    return g.finish("bloom", Kind::Bloom);
}

// ---- Flowers ---------------------------------------------------------------
struct FlowerColors {
    uint32_t dark;
    uint32_t light;
    uint32_t center;
};

ModelInfo MakeFlower(int variant) {
    const FlowerColors palette[4] = {
        {kRedDark, kRedLight, kYellowDark},
        {kBlueDark, kBlueLight, kYellowLight},
        {kYellowDark, kYellowLight, kWhiteLight},
        {kPurpleDark, kPurpleLight, kYellowDark},
    };
    const FlowerColors c = palette[variant & 3];

    Grid g(3, 4, 3);
    g.put(1, 0, 1, kLeafMid);
    g.put(1, 1, 1, kLeafMid);
    g.put(0, 1, 1, kLeafDark);
    g.put(1, 2, 1, c.dark);
    g.put(1, 2, 0, c.light);
    g.put(1, 2, 2, c.light);
    g.put(0, 2, 1, c.light);
    g.put(2, 2, 1, c.light);
    g.put(1, 3, 1, c.center);
    return g.finish("flower", Kind::Flower);
}

// ---- Plants ----------------------------------------------------------------
ModelInfo MakeRose() {
    Rng rng(0x205Eu);
    Grid g(7, 8, 7);
    const int cx = 3;
    const int cz = 3;
    for (int y = 0; y <= 4; ++y) {
        const int lean = (y >= 3) ? 1 : 0;
        g.put(cx + lean, y, cz, kLeafMid);
        if (y == 2) g.put(cx - 1, y, cz, kLeafDark);
        if (y == 3) g.put(cx + lean, y, cz + 1, kLeafDark);
    }
    // Spiral rose head.
    const int hy = 5;
    for (int dz = -2; dz <= 2; ++dz) {
        for (int dx = -2; dx <= 2; ++dx) {
            if (dx * dx + dz * dz > 5) continue;
            const bool inner = (dx * dx + dz * dz) <= 2;
            const uint32_t c = inner ? kPurpleDark : kRedDark;
            g.put(cx + dx, hy, cz + dz, c);
            if (inner) g.put(cx + dx, hy + 1, cz + dz, kRedLight);
        }
    }
    g.put(cx, hy + 2, cz, kRedLight);
    (void)rng;
    return g.finish("plant_rose", Kind::Plant);
}

ModelInfo MakeMushroom() {
    Grid g(7, 5, 7);
    const int cx = 3;
    const int cz = 3;
    g.put(cx, 0, cz, kMushroomSpot);
    g.put(cx, 1, cz, kMushroomSpot);
    g.put(cx, 2, cz, kMushroomSpot);

    for (int y = 2; y <= 4; ++y) {
        const int r = (y == 2) ? 2 : (y == 3 ? 3 : 2);
        for (int dz = -r; dz <= r; ++dz) {
            for (int dx = -r; dx <= r; ++dx) {
                if (dx * dx + dz * dz > r * r) continue;
                const uint32_t h = Hash3(cx + dx, y, cz + dz, 0x3EA1u);
                const uint32_t c = ((h & 7u) == 0u) ? kMushroomSpot
                                                     : kMushroomCap;
                g.put(cx + dx, y, cz + dz, c);
            }
        }
    }
    return g.finish("plant_mushroom", Kind::Plant);
}

ModelInfo MakeBloomPlant(int variant) {
    Rng rng(0xB1007u + static_cast<uint32_t>(variant + 1) * 0x9E3779B1u);
    const uint32_t primary = (variant == 0) ? kOrangeLight : kWhiteLight;
    const uint32_t accent  = (variant == 0) ? kOrangeDark : kWhiteDark;

    Grid g(7, 7, 7);
    const int stems = 3 + rng.range(0, 1);
    for (int i = 0; i < stems; ++i) {
        const int x = 1 + rng.range(0, 5);
        const int z = 1 + rng.range(0, 5);
        const int h = 3 + rng.range(0, 2);
        for (int y = 0; y < h; ++y) {
            const int lean = (y >= h - 2) ? (i & 1 ? 1 : -1) : 0;
            g.put(x + lean, y, z, kLeafMid);
        }
        const int lean = (i & 1 ? 1 : -1);
        const int tx = x + lean;
        const int ty = h - 1;
        g.put(tx, ty, z, primary);
        g.put(tx + 1, ty, z, primary);
        g.put(tx - 1, ty, z, primary);
        g.put(tx, ty, z + 1, primary);
        g.put(tx, ty, z - 1, primary);
        g.put(tx, ty + 1, z, accent);
    }
    return g.finish(variant == 0 ? "plant_bloom_orange" : "plant_bloom_white",
                    Kind::Plant);
}

ModelInfo MakeDroopyPlant(int variant) {
    const uint32_t petalDark = (variant == 0) ? kPurpleDark : kYellowDark;
    const uint32_t petalLight = (variant == 0) ? kPurpleLight : kYellowLight;

    Grid g(7, 8, 7);
    const int cz = 3;
    // Arcing stem to +X, then the head droops down.
    const int path[6][2] = {{3, 0}, {3, 1}, {4, 2}, {5, 3}, {5, 4}, {5, 5}};
    for (const auto& p : path)
        g.put(p[0], p[1], cz, kLeafMid);

    const int hx = 5;
    const int hy = 4;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) {
                g.put(hx + dx, hy + dy, cz, petalLight);
            } else {
                g.put(hx + dx, hy + dy, cz, petalDark);
            }
        }
    }
    g.put(hx, hy - 2, cz, petalLight);
    g.put(hx - 1, 3, cz, kLeafDark);
    return g.finish(variant == 0 ? "plant_droopy_purple" : "plant_droopy_yellow",
                    Kind::Plant);
}

// ---- Rocks -----------------------------------------------------------------
ModelInfo MakeRock(int variant) {
    Rng rng(0x0C0Cu + static_cast<uint32_t>(variant + 1) * 0x9E3779B1u);
    Grid g(10, 10, 10);

    struct Lobe { float x, y, z, rx, ry, rz; };
    const int lobes = 2 + rng.range(0, 1);
    Lobe shape[3];
    for (int i = 0; i < lobes; ++i) {
        shape[i] = {5.0f + rng.range(-1, 1), 3.0f + rng.unit() * 1.2f,
                    5.0f + rng.range(-1, 1),
                    2.6f + rng.unit() * 1.2f, 2.0f + rng.unit() * 1.2f,
                    2.6f + rng.unit() * 1.2f};
    }

    for (int y = 0; y < 10; ++y) {
        for (int z = 0; z < 10; ++z) {
            for (int x = 0; x < 10; ++x) {
                bool inside = false;
                for (int i = 0; i < lobes && !inside; ++i) {
                    const float dx = (x - shape[i].x) / shape[i].rx;
                    const float dy = (y - shape[i].y) / shape[i].ry;
                    const float dz = (z - shape[i].z) / shape[i].rz;
                    if (dx * dx + dy * dy + dz * dz <= 1.0f) inside = true;
                }
                if (!inside) continue;
                uint32_t c = kRockMid;
                if (y >= 4) c = kRockLight;
                else if (y <= 1) c = kRockDark;
                if ((Hash3(x, y, z, 0x0C0Cu) & 15u) == 0u) c = kRockDark;
                g.put(x, y, z, c);
            }
        }
    }

    // Flat base so the rock sits in the ground instead of on one pixel.
    for (int z = 2; z <= 7; ++z)
        for (int x = 2; x <= 7; ++x)
            g.put(x, 0, z, kRockDark);

    return g.finish("rock", Kind::Rock);
}

// ---- Conifers ---------------------------------------------------------------
// A pine is a tapering cone: each tier sits on the one below and the radius
// shrinks with height.  Variant 1 adds a spiral, variant 2 a sparse snag.
ModelInfo MakePine(Kind kind, int variant) {
    Rng rng(0x9191u + static_cast<uint32_t>(variant + 1) * 0x9E3779B1u +
            static_cast<uint32_t>(kind) * 0x51EDu);

    const bool spiral = (kind == Kind::PineSpiral);
    const bool tall = (kind == Kind::PineTall);

    const int height = tall ? (34 + rng.range(0, 6)) : (19 + rng.range(0, 6));
    const int baseRadius = tall ? (5 + rng.range(0, 1)) : (4 + rng.range(0, 2));
    const int trunkWidth = tall ? 2 : 1;

    const int sx = baseRadius * 2 + 8;
    const int sz = baseRadius * 2 + 8;
    Grid g(sx, height + 2, sz);
    const int cx = sx / 2;
    const int cz = sz / 2;

    // Trunk to the very top; a pine is visible all the way up.
    for (int y = 0; y < height; ++y)
        BarkColumn(g, cx, y, cz, trunkWidth);

    const int canopyStart = (std::max)(2, height / 5);
    const int span = height - canopyStart;

    for (int y = canopyStart; y < height; ++y) {
        const float t = static_cast<float>(y - canopyStart) /
                        static_cast<float>((std::max)(1, span - 1));
        // Cone profile with a slight sag near the base.
        const float p = 1.0f - std::pow(t, 0.85f);
        int r = static_cast<int>(baseRadius * p + 0.5f);

        if (spiral) {
            // Each ring is only partially filled and rotated, so the fill
            // wraps the trunk like a helter-skelter.
            const int phase = (y * 5 + variant * 3) % 8;
            for (int k = 0; k < 8; ++k) {
                if (r <= 0) break;
                const float ang = static_cast<float>((k + phase) % 8) * 0.7853982f;
                const int ox = static_cast<int>(std::cos(ang) * r + 0.5f);
                const int oz = static_cast<int>(std::sin(ang) * r + 0.5f);
                g.put(cx + ox, y, cz + oz, (k & 1) ? kPineMid : kPineDark);
                if (r > 2) {
                    const int ix = static_cast<int>(std::cos(ang) * (r - 1) + 0.5f);
                    const int iz = static_cast<int>(std::sin(ang) * (r - 1) + 0.5f);
                    g.put(cx + ix, y, cz + iz, kPineDark);
                }
            }
            // A thin core cone keeps the spiral readable from a distance.
            g.put(cx, y, cz, kPineMid);
            if (r >= 2) {
                g.put(cx + 1, y, cz, kPineDark);
                g.put(cx, y, cz + 1, kPineDark);
            }
            continue;
        }

        if (r < 1) r = 1;
        for (int dz = -r; dz <= r; ++dz) {
            for (int dx = -r; dx <= r; ++dx) {
                if (dx * dx + dz * dz > r * r + r) continue;
                uint32_t c = ((y & 3) < 2) ? kPineMid : kPineDark;
                if (t > 0.72f) c = kPineLight;
                const uint32_t h = Hash3(cx + dx, y, cz + dz, 0x9191u);
                if ((h & 31u) == 0u) c = kPineDark;
                if ((h & 63u) == 0u) continue;   // gaps for a ragged profile
                g.put(cx + dx, y, cz + dz, c);
            }
        }

        // Drooping tier skirts every third row.
        if ((y - canopyStart) % 3 == 0) {
            const int rr = r + 1;
            for (int k = 0; k < 6; ++k) {
                const float ang = static_cast<float>(k) * 1.0471976f +
                                  static_cast<float>(y) * 0.3f;
                g.put(cx + static_cast<int>(std::cos(ang) * rr), y,
                      cz + static_cast<int>(std::sin(ang) * rr), kPineDark);
            }
        }
    }

    // Pointed tip.
    g.put(cx, height - 1, cz, kPineLight);
    g.put(cx, height, cz, kPineLight);

    return g.finish(spiral ? "pine_spiral" : "pine", kind);
}

// ---- Birch ------------------------------------------------------------------
// Tall and slender: a thin white trunk with dark scars and a small airy crown.
ModelInfo MakeBirch(int variant) {
    Rng rng(0xB17C4u + static_cast<uint32_t>(variant + 1) * 0x9E3779B1u);
    const int height = 24 + rng.range(0, 6);
    const int maxRadius = 6 + rng.range(0, 1);

    const int sx = maxRadius * 2 + 8;
    const int sz = maxRadius * 2 + 8;
    Grid g(sx, height + 2, sz);
    const int cx = sx / 2;
    const int cz = sz / 2;

    // Slender trunk, with horizontal bark scars.  2x2 keeps it readable next
    // to a 1-block landscape (a single voxel shrank to a white toothpick).
    const int trunkTop = static_cast<int>(height * 0.62f);
    for (int y = 0; y < trunkTop; ++y) {
        for (int a = 0; a < 2; ++a)
            for (int b = 0; b < 2; ++b) {
                const uint32_t h = Hash3(y, a, b, 0xB17C4u);
                const uint32_t c = ((h & 15u) == 0u) ? kBirchMark : kBirchBark;
                g.put(cx + a, y, cz + b, c);
            }
    }

    // Small, high, slightly flattened crown.
    const int canopyBottom = trunkTop - 2;
    for (int y = canopyBottom; y < height; ++y) {
        const float t = static_cast<float>(y - canopyBottom) /
                        static_cast<float>((std::max)(1, height - canopyBottom - 1));
        const float p = (t < 0.25f) ? 0.7f + t * 1.2f
                                    : (t < 0.75f ? 1.0f : 1.0f - (t - 0.75f) * 1.8f);
        const int r = (std::max)(1, static_cast<int>(maxRadius * p + 0.5f));
        for (int dz = -r; dz <= r; ++dz) {
            for (int dx = -r; dx <= r; ++dx) {
                if (dx * dx + dz * dz > r * r + r) continue;
                const uint32_t h = Hash3(cx + dx, y, cz + dz, 0xBEEFu);
                if ((h & 3u) == 0u) continue;      // airy, see-through crown
                uint32_t c = ((y & 1) ? kBirchLeaf : kBirchLeafD);
                if (t > 0.7f) c = kBirchLeafL;
                g.put(cx + dx, y, cz + dz, c);
            }
        }
    }

    return g.finish("birch", Kind::Birch);
}

// ---- Willow -----------------------------------------------------------------
// A broad, low crown with long strands hanging to the ground.
ModelInfo MakeWillow(int variant) {
    Rng rng(0x11770u + static_cast<uint32_t>(variant + 1) * 0x85EBCA77u);
    const int height = 17 + rng.range(0, 4);
    const int maxRadius = 7 + rng.range(0, 2);

    const int sx = maxRadius * 2 + 8;
    const int sz = maxRadius * 2 + 8;
    Grid g(sx, height + 8, sz);
    const int cx = sx / 2;
    const int cz = sz / 2;

    const int trunkTop = (std::max)(3, height / 2);
    for (int y = 0; y <= trunkTop; ++y)
        BarkColumn(g, cx, y, cz, 2);

    // Dome of foliage.
    const int canopyBottom = trunkTop - 1;
    for (int y = canopyBottom; y < height; ++y) {
        const float t = static_cast<float>(y - canopyBottom) /
                        static_cast<float>((std::max)(1, height - canopyBottom - 1));
        const float p = 1.0f - std::pow(t, 1.7f) * 0.55f;
        const int r = (std::max)(1, static_cast<int>(maxRadius * p + 0.5f));
        for (int dz = -r; dz <= r; ++dz) {
            for (int dx = -r; dx <= r; ++dx) {
                if (dx * dx + dz * dz > r * r + r) continue;
                const uint32_t h = Hash3(cx + dx, y, cz + dz, 0x1177u);
                if ((h & 7u) == 0u) continue;
                g.put(cx + dx, y, cz + dz,
                      (h & 1u) ? kWillowMid : kWillowDark);
            }
        }
    }

    // Hanging strands from the rim.
    const int strands = 10 + rng.range(0, 8);
    for (int i = 0; i < strands; ++i) {
        const float ang = rng.unit() * 6.2831853f;
        const int rr = maxRadius - rng.range(0, 2);
        const int x = cx + static_cast<int>(std::cos(ang) * rr);
        const int z = cz + static_cast<int>(std::sin(ang) * rr);
        const int len = canopyBottom - rng.range(0, 3);
        for (int y = (std::max)(1, canopyBottom - len); y < canopyBottom; ++y)
            g.put(x, y, z, (y & 1) ? kWillowLight : kWillowMid);
    }

    return g.finish("willow", Kind::Willow);
}

// ---- Library ---------------------------------------------------------------
struct Library {
    std::vector<ModelInfo> models;
    std::array<std::vector<Model>, static_cast<size_t>(Kind::Count)> byKind;
};

Library BuildLibrary() {
    Library lib;

    auto add = [&](ModelInfo model) {
        const Kind kind = model.kind;
        lib.byKind[static_cast<size_t>(kind)].push_back(
            static_cast<Model>(lib.models.size()));
        lib.models.push_back(std::move(model));
    };

    for (int v = 0; v < 4; ++v) add(MakeTree(Kind::TreeSmall, v));
    for (int v = 0; v < 4; ++v) add(MakeTree(Kind::TreeMedium, v));
    for (int v = 0; v < 4; ++v) add(MakeTree(Kind::TreeLarge, v));
    for (int v = 0; v < 3; ++v) add(MakeTree(Kind::TreeXL, v));
    for (int v = 0; v < 3; ++v) add(MakePine(Kind::Pine, v));
    for (int v = 0; v < 3; ++v) add(MakePine(Kind::PineTall, v));
    for (int v = 0; v < 3; ++v) add(MakePine(Kind::PineSpiral, v));
    for (int v = 0; v < 3; ++v) add(MakeBirch(v));
    for (int v = 0; v < 2; ++v) add(MakeWillow(v));
    for (int v = 0; v < 2; ++v) add(MakeStump(v));
    for (int v = 0; v < 4; ++v) add(MakeBush(v));
    for (int v = 0; v < 2; ++v) add(MakeGrass(v, v == 0 ? 5 : 7));
    for (int v = 0; v < 3; ++v) add(MakeBloom(v));
    for (int v = 0; v < 4; ++v) add(MakeFlower(v));
    add(MakeRose());
    add(MakeMushroom());
    add(MakeBloomPlant(0));
    add(MakeBloomPlant(1));
    add(MakeDroopyPlant(0));
    add(MakeDroopyPlant(1));
    for (int v = 0; v < 4; ++v) add(MakeRock(v));

    return lib;
}

const Library& GetLibrary() {
    static const Library library = BuildLibrary();
    return library;
}

} // namespace

void Initialize() { (void)GetLibrary(); }

const std::vector<ModelInfo>& Models() { return GetLibrary().models; }

const ModelInfo& ModelAt(Model model) {
    const auto& models = Models();
    if (model >= models.size()) return models.front();
    return models[model];
}

int ModelCount() { return static_cast<int>(Models().size()); }

int VariantCount(Kind kind) {
    const size_t k = static_cast<size_t>(kind);
    if (k >= GetLibrary().byKind.size()) return 0;
    return static_cast<int>(GetLibrary().byKind[k].size());
}

Model Variant(Kind kind, int index) {
    const size_t k = static_cast<size_t>(kind);
    if (k >= GetLibrary().byKind.size()) return kNoModel;
    const auto& list = GetLibrary().byKind[k];
    if (list.empty()) return kNoModel;
    const int wrapped = ((index % static_cast<int>(list.size())) +
                         static_cast<int>(list.size())) %
                        static_cast<int>(list.size());
    return list[static_cast<size_t>(wrapped)];
}

Model PickVariant(Kind kind, uint32_t hash) {
    const int count = VariantCount(kind);
    if (count <= 0) return kNoModel;
    return Variant(kind, static_cast<int>(hash % static_cast<uint32_t>(count)));
}

bool IsTree(Model model) {
    if (model == kNoModel) return false;
    const Kind kind = ModelAt(model).kind;
    return kind == Kind::TreeSmall || kind == Kind::TreeMedium ||
           kind == Kind::TreeLarge || kind == Kind::TreeXL ||
           kind == Kind::Pine || kind == Kind::PineTall ||
           kind == Kind::PineSpiral || kind == Kind::Birch ||
           kind == Kind::Willow;
}

bool IsRock(Model model) {
    return model != kNoModel && ModelAt(model).kind == Kind::Rock;
}

bool IsSolidProp(Model model) {
    if (model == kNoModel) return false;
    switch (ModelAt(model).kind) {
        case Kind::TreeSmall:
        case Kind::TreeMedium:
        case Kind::TreeLarge:
        case Kind::TreeXL:
        case Kind::Pine:
        case Kind::PineTall:
        case Kind::PineSpiral:
        case Kind::Birch:
        case Kind::Willow:
        case Kind::Stump:
        case Kind::Bush:
        case Kind::Rock:
            return true;
        default:
            return false;   // grass, blooms, flowers, plants
    }
}

} // namespace Foliage
