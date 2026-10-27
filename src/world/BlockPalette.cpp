#include "BlockPalette.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace {

uint32_t ColorHash(int x, int y, int z) {
    uint32_t h = static_cast<uint32_t>(x) * 0x9E3779B1u;
    h ^= static_cast<uint32_t>(y) * 0x85EBCA77u;
    h ^= static_cast<uint32_t>(z) * 0xC2B2AE3Du;
    h ^= h >> 15; h *= 0x2C1B3C6Du;
    h ^= h >> 12; h *= 0x297A2D39u;
    h ^= h >> 15;
    return h;
}

float ColorNoise(int x, int y, int z) {
    return static_cast<float>(ColorHash(x, y, z) & 0x00FFFFFFu) / 16777215.0f;
}

// Cheap low-frequency value noise used for large biome colour patches.
// It is deliberately smooth (bilinear) so grass colour changes across dozens
// of blocks instead of looking like random per-block confetti.
float BiomeNoise(int x, int z, int scale) {
    float fx = static_cast<float>(x) / static_cast<float>(scale);
    float fz = static_cast<float>(z) / static_cast<float>(scale);
    int x0 = static_cast<int>(std::floor(fx));
    int z0 = static_cast<int>(std::floor(fz));
    float tx = fx - static_cast<float>(x0);
    float tz = fz - static_cast<float>(z0);
    tx = tx * tx * (3.0f - 2.0f * tx);
    tz = tz * tz * (3.0f - 2.0f * tz);

    auto corner = [](int cx, int cz) {
        return static_cast<float>(ColorHash(cx, 91, cz) & 0xFFFFu) / 65535.0f;
    };
    float a = corner(x0, z0);
    float b = corner(x0 + 1, z0);
    float c = corner(x0, z0 + 1);
    float d = corner(x0 + 1, z0 + 1);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
}

float Smooth01(float edge0, float edge1, float x) {
    if (edge1 <= edge0) return x >= edge1 ? 1.0f : 0.0f;
    float t = (x - edge0) / (edge1 - edge0);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

// The block palette.  One fixed set of colours: deep, slightly desaturated
// foliage with cool stone, so the warm key light and the amber block light
// read against it instead of competing with an already-bright ground.
constexpr Palette kDefaultPalette = {
    /* grassDeep   */ {0.170f, 0.330f, 0.100f},
    /* grassLush   */ {0.360f, 0.500f, 0.140f},
    /* grassDry    */ {0.560f, 0.450f, 0.140f},
    /* dirt        */ {0.420f, 0.300f, 0.200f},
    /* stoneCool   */ {0.350f, 0.400f, 0.460f},
    /* stoneWarm   */ {0.480f, 0.450f, 0.400f},
    /* deepStone   */ {0.200f, 0.220f, 0.300f},
    /* gravel      */ {0.420f, 0.420f, 0.420f},
    /* snow        */ {0.720f, 0.780f, 0.860f},
    /* torch       */ {0.950f, 0.640f, 0.240f},
    /* glowstone   */ {1.000f, 0.850f, 0.520f},
    /* noiseScale  */ 1.0f,
};

Palette  g_active = kDefaultPalette;

} // namespace

namespace BlockPalette {

void SetActive(const Palette& palette) { g_active = palette; }

const Palette& Active() { return g_active; }

XMFLOAT3 BlendedSurfaceColor(int wx, int wz,
                             const TerrainGenerator::TerrainSample& ts) {
    const float h     = ts.height;
    const float slope = ts.slope;

    // Weights mirror the thresholds in TerrainGenerator::SurfaceBlock,
    // widened into bands so the two sides of each boundary share intermediate
    // colours.
    const float snowW  = Smooth01(77.0f, 87.0f, h);
    const float stoneW = (std::max)(Smooth01(0.45f, 1.00f, slope),
                                    Smooth01(66.0f, 82.0f, h));

    float wStone = stoneW * (1.0f - snowW);
    float wSnow  = snowW;
    float wGrass = 1.0f - wStone - wSnow;
    if (wGrass < 0.0f) wGrass = 0.0f;

    const int yTop = static_cast<int>(h);
    XMFLOAT3 grass = Color(BlockType::Grass, wx, yTop, wz);
    XMFLOAT3 stone = Color(BlockType::Stone, wx, yTop, wz);
    XMFLOAT3 snow  = Color(BlockType::Snow, wx, yTop, wz);

    const float total = wGrass + wStone + wSnow;
    const float k = (total > 1e-4f) ? 1.0f / total : 0.0f;

    return {
        (grass.x * wGrass + stone.x * wStone + snow.x * wSnow) * k,
        (grass.y * wGrass + stone.y * wStone + snow.y * wSnow) * k,
        (grass.z * wGrass + stone.z * wStone + snow.z * wSnow) * k,
    };
}

XMFLOAT3 Color(BlockType type, int wx, int wy, int wz) {
    return Color(g_active, type, wx, wy, wz);
}

XMFLOAT3 Color(const Palette& p, BlockType type, int wx, int wy, int wz) {
    // Per-block variation keeps large flat voxel surfaces from looking like
    // plastic.  It is deterministic, so chunks always agree at the seams.
    float n = (ColorNoise(wx, wy, wz) - 0.5f) * p.noiseScale;

    switch (type) {
        case BlockType::Grass: {
            // Large, soft climate patches: deep forest green -> vivid meadow
            // -> dry golden savanna.  The biomes are readable from a distance
            // because their grass palettes are so distinct.
            float climate = BiomeNoise(wx, wz, 96);
            float t = std::clamp((climate - 0.12f) / 0.76f, 0.0f, 1.0f);
            // The grass is a warm yellow-green, not a pure green: the target
            // ground tone sits around R/G 0.89.
            const XMFLOAT3& deep = p.grassDeep;
            const XMFLOAT3& lush = p.grassLush;
            const XMFLOAT3& dry  = p.grassDry;
            XMFLOAT3 c;
            if (t < 0.55f) {
                float u = t / 0.55f;
                c = {deep.x + (lush.x - deep.x) * u,
                     deep.y + (lush.y - deep.y) * u,
                     deep.z + (lush.z - deep.z) * u};
            } else {
                float u = (t - 0.55f) / 0.45f;
                c = {lush.x + (dry.x - lush.x) * u,
                     lush.y + (dry.y - lush.y) * u,
                     lush.z + (dry.z - lush.z) * u};
            }
            return {c.x + n * 0.035f, c.y + n * 0.045f, c.z + n * 0.025f};
        }
        case BlockType::Dirt: {
            float strata = std::sin(static_cast<float>(wy) * 0.5f) * 0.03f;
            return {p.dirt.x + strata + n * 0.03f,
                    p.dirt.y + strata * 0.7f + n * 0.02f,
                    p.dirt.z + n * 0.02f};
        }
        case BlockType::Stone: {
            // Sedimentary banding across elevations.
            float strata = std::sin(static_cast<float>(wy) * 0.40f) * 0.5f + 0.5f;
            const XMFLOAT3& cool = p.stoneCool;
            const XMFLOAT3& warm = p.stoneWarm;
            return {
                cool.x * (1.0f - strata) + warm.x * strata + n * 0.035f,
                cool.y * (1.0f - strata) + warm.y * strata + n * 0.030f,
                cool.z * (1.0f - strata) + warm.z * strata + n * 0.030f
            };
        }
        case BlockType::DeepStone: {
            float strata = std::sin(static_cast<float>(wy) * 0.9f +
                                    static_cast<float>(wx) * 0.03f) * 0.5f + 0.5f;
            return {
                p.deepStone.x + (strata - 0.5f) * 0.12f + n * 0.025f,
                p.deepStone.y + (strata - 0.5f) * 0.12f + n * 0.025f,
                p.deepStone.z + (strata - 0.5f) * 0.14f + n * 0.025f
            };
        }
        case BlockType::Gravel: {
            float pebble = std::sin(static_cast<float>(wx) * 1.7f +
                                    static_cast<float>(wz) * 2.3f +
                                    static_cast<float>(wy) * 0.8f) * 0.5f + 0.5f;
            return {p.gravel.x + (pebble - 0.5f) * 0.20f + n * 0.03f,
                    p.gravel.y + (pebble - 0.5f) * 0.18f + n * 0.03f,
                    p.gravel.z + (pebble - 0.5f) * 0.16f + n * 0.03f};
        }
        case BlockType::Snow:
            return {p.snow.x + n * 0.04f, p.snow.y + n * 0.03f, p.snow.z + n * 0.02f};
        case BlockType::Torch:
            // Warm amber; the block-light tint in the shader does the glow,
            // this is the colour of the stick/flame cube itself.
            return {p.torch.x + n * 0.02f, p.torch.y + n * 0.03f, p.torch.z + n * 0.02f};
        case BlockType::Glowstone:
            return {p.glowstone.x + n * 0.01f, p.glowstone.y + n * 0.02f,
                    p.glowstone.z + n * 0.02f};
        default:
            return {1.00f, 0.00f, 1.00f};   // magenta: missing palette entry
    }
}

} // namespace BlockPalette
