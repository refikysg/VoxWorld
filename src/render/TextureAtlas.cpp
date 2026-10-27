// Procedural block texture atlas.
//
// Everything is generated in code (no third-party art): a 16x16 array of
// near-white detail tiles that the shader multiplies by the per-block vertex
// colour, plus the two alpha-tested foliage sprites.
#include "Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

bool Renderer::CreateTextureAtlas() {
    // Cube World's readability comes from small, hand-pixeled 16x16 tiles.
    // Everything here is generated in code (no third-party art): each tile is
    // a greyscale detail pattern multiplied by the per-block vertex colour,
    // except the two alpha-tested foliage tiles.
    constexpr int TILE = 16;
    constexpr int TILES = 20;
    std::vector<uint8_t> pixels(TILES * TILE * TILE * 4, 255);

    auto hash = [](int x, int y, int salt) {
        uint32_t h = static_cast<uint32_t>(x) * 0x9E3779B1u;
        h ^= static_cast<uint32_t>(y) * 0x85EBCA77u;
        h ^= static_cast<uint32_t>(salt) * 0xC2B2AE3Du;
        h ^= h >> 15; h *= 0x2C1B3C6Du;
        h ^= h >> 12; h *= 0x297A2D39u;
        h ^= h >> 15;
        return h;
    };
    auto put = [&](int tile, int x, int y, int r, int g, int b, int a) {
        size_t i = (static_cast<size_t>(tile) * TILE * TILE + y * TILE + x) * 4;
        pixels[i + 0] = static_cast<uint8_t>(std::clamp(r, 0, 255));
        pixels[i + 1] = static_cast<uint8_t>(std::clamp(g, 0, 255));
        pixels[i + 2] = static_cast<uint8_t>(std::clamp(b, 0, 255));
        pixels[i + 3] = static_cast<uint8_t>(std::clamp(a, 0, 255));
    };
    auto grey = [&](int tile, int x, int y, int v) { put(tile, x, y, v, v, v, 255); };

    // 0: flat white (fixtures / emissive props).
    for (int y = 0; y < TILE; ++y)
        for (int x = 0; x < TILE; ++x) grey(0, x, y, 255);

    // Cube World's blocks are essentially FLAT colour: the surface reads as a
    // clean voxel, and all variation comes from lighting and the per-block
    // vertex tint.  The old tiles were heavily patterned (blade streaks,
    // pebbles, cracks, mortar, wood grain, 74-step leaf noise), which fought
    // both the flat-shaded look and the flat-coloured MagicaVoxel props.
    //
    // Every opaque tile is now a near-white plane with a barely-there 2x2
    // grain, so the sampled detail multiplies the vertex colour without
    // adding visible texture of its own.
    for (int y = 0; y < TILE; ++y) {
        for (int x = 0; x < TILE; ++x) {
            for (int tile = 1; tile <= 17; ++tile) {
                int v = 249 + static_cast<int>(hash(x / 2, y / 2, 100 + tile) % 7);
                grey(tile, x, y, v);
            }
        }
    }

    // 18: flower sprite (alpha-tested cross quad).  White petals so the block
    // colour can tint them; green stem.
    for (int y = 0; y < TILE; ++y)
        for (int x = 0; x < TILE; ++x) put(18, x, y, 0, 0, 0, 0);
    for (int y = 7; y < 16; ++y) {
        put(18, 7, y, 58, 126, 46, 255);
        put(18, 8, y, 58, 126, 46, 255);
    }
    for (int y = 3; y <= 6; ++y) {
        for (int x = 4; x <= 11; ++x) {
            int dx = x - 7, dy = y - 4;
            if (dx * dx + dy * dy <= 7)
                put(18, x, y, 255, 255, 255, 255);
        }
    }
    put(18, 7, 4, 255, 220, 120, 255);
    put(18, 8, 5, 255, 220, 120, 255);

    // 19: grass tuft sprite (alpha-tested cross quad).  Blades of varying
    // height, with a couple of lighter tips.
    for (int y = 0; y < TILE; ++y)
        for (int x = 0; x < TILE; ++x) put(19, x, y, 0, 0, 0, 0);
    // Four clumps of two-pixel blades; sparse enough to read as grass rather
    // than a solid billboard, dense enough not to look like stray pixels.
    for (int bx = 1; bx < 15; bx += 2) {
        int height = 5 + static_cast<int>(hash(bx, 0, 7) % 8);
        for (int x = bx; x < bx + 2 && x < 15; ++x) {
            for (int y = 0; y < height; ++y) {
                int g = 82 + static_cast<int>(hash(x, y, 8) % 58);
                put(19, x, 15 - y, 36, g, 24, 255);
            }
        }
        int tip = 15 - height;
        if (tip >= 0) put(19, bx, tip, 104, 186, 60, 255);
        if (tip - 1 >= 0) put(19, bx + 1, tip - 1, 84, 154, 48, 255);
    }
    // A few fine yellow-green blades catch the light.
    for (int x = 2; x < 15; x += 5) {
        int h = 3 + static_cast<int>(hash(x, 3, 9) % 5);
        for (int y = 0; y < h; ++y) put(19, x, 15 - y, 120, 176, 54, 255);
    }

    D3D11_TEXTURE2D_DESC td{};
    td.Width = TILE;
    td.Height = TILE;
    td.MipLevels = 1;
    td.ArraySize = TILES;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    std::vector<D3D11_SUBRESOURCE_DATA> data(TILES);
    for (int i = 0; i < TILES; ++i) {
        data[i].pSysMem = pixels.data() + static_cast<size_t>(i) * TILE * TILE * 4;
        data[i].SysMemPitch = TILE * 4;
    }

    ComPtr<ID3D11Texture2D> texture;
    if (FAILED(m_device->CreateTexture2D(&td, data.data(), &texture)))
        return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = td.Format;
    srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
    srv.Texture2DArray.MostDetailedMip = 0;
    srv.Texture2DArray.MipLevels = 1;
    srv.Texture2DArray.FirstArraySlice = 0;
    srv.Texture2DArray.ArraySize = TILES;

    if (FAILED(m_device->CreateShaderResourceView(texture.Get(), &srv, &m_textureAtlas)))
        return false;

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    return SUCCEEDED(m_device->CreateSamplerState(&sd, &m_textureSampler));
}

