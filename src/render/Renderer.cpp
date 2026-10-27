#define NOMINMAX
#include "Renderer.h"
#include "Shaders.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxgi.lib")

using namespace DirectX;

// ---- Embedded shader source ------------------------------------------------
// All HLSL lives here and is compiled at startup, so the executable has no
// external shader or asset dependencies.





bool Renderer::BuildCloudMesh() {
    // Corner tables for the six cube faces: +X, -X, +Y (top), -Y, +Z, -Z.
    static constexpr float FV[6][4][3] = {
        {{1,0,1},{1,1,1},{1,1,0},{1,0,0}},
        {{0,0,0},{0,1,0},{0,1,1},{0,0,1}},
        {{0,1,1},{0,1,0},{1,1,0},{1,1,1}},
        {{0,0,0},{0,0,1},{1,0,1},{1,0,0}},
        {{0,0,1},{0,1,1},{1,1,1},{1,0,1}},
        {{1,0,0},{1,1,0},{0,1,0},{0,0,0}},
    };
    static constexpr float FN[6][3] = {
        {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1},
    };
    static constexpr int FS[6][3] = {
        {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1},
    };

    // Tile: 4x4 cells of 256 blocks = 1024 blocks, matching DrawClouds().
    constexpr int   kTileCells = 4;
    constexpr float kCellSize  = 256.0f;
    constexpr float kVoxel     = 4.0f;
    constexpr int   kGrid      = 48;     // 192 blocks across
    constexpr int   kTiers     = 10;     // 40 blocks tall
    constexpr float kMargin    = 32.0f;

    static_assert(kTileCells * kCellSize == 1024.0f,
                  "Cloud tile must be 1024 blocks to match DrawClouds()");

    auto hashU = [](uint32_t x) {
        x ^= x >> 16; x *= 0x7FEB352Du;
        x ^= x >> 15; x *= 0x846CA68Bu;
        x ^= x >> 16;
        return x;
    };
    auto rnd = [&](uint32_t key) {
        return static_cast<float>(hashU(key) & 0xFFFFFFu) / 16777215.0f;
    };

    std::vector<Vertex>   vertices;
    std::vector<uint32_t> indices;
    vertices.reserve(262144);
    indices.reserve(393216);

    std::vector<uint8_t> occ(kGrid * kTiers * kGrid);
    auto oi = [](int x, int y, int z) { return (y * kGrid + z) * kGrid + x; };
    auto occAt = [&](int x, int y, int z) {
        return x >= 0 && y >= 0 && z >= 0 &&
               x < kGrid && y < kTiers && z < kGrid &&
               occ[oi(x, y, z)] != 0;
    };

    // A puff is an ellipsoid in voxel space.
    struct Puff { float x, y, z, rx, ry, rz; };
    std::vector<Puff> puffs;
    puffs.reserve(24);

    const float mid = kGrid * 0.5f;

    for (int cz = 0; cz < kTileCells; ++cz) {
        for (int cx = 0; cx < kTileCells; ++cx) {
            uint32_t key = static_cast<uint32_t>(cx) * 73856093u ^
                           static_cast<uint32_t>(cz) * 19349663u ^ 0xC10D5u;
            auto r = [&](uint32_t salt) { return rnd(key ^ (salt * 0x9E3779B9u)); };

            // Roughly half the cells hold a cloud.
            if (r(60) > 0.5f) continue;

            // Cloud type: wide stratus, cumulus, or tower.
            float t    = r(30);
            int   kind = t < 0.3f ? 0 : (t < 0.7f ? 1 : 2);

            float s = 0.85f + r(31) * 0.3f;
            int   puffCount;
            float spread, baseR, ryScale, towerH = 0.0f, xStretch = 1.0f;
            if (kind == 0) {                       // wide low stratus
                puffCount = 7 + static_cast<int>(r(35) * 4.0f);
                spread    = 8.0f * s;
                baseR     = 6.0f * s;
                ryScale   = 0.35f;                 // thin sheet
                xStretch  = 1.5f;                  // wider than deep
            } else if (kind == 1) {                // cumulus
                puffCount = 9 + static_cast<int>(r(35) * 4.0f);
                spread    = 7.0f * s;
                baseR     = 6.5f * s;
                ryScale   = 0.8f;
            } else {                               // tower
                puffCount = 10 + static_cast<int>(r(35) * 4.0f);
                spread    = 4.5f * s;
                baseR     = 5.5f * s;
                ryScale   = 1.0f;
                towerH    = 7.0f;                  // puffs climb upward
            }

            // Build the puffs.  Puffs near y=0 are clipped by the grid bottom,
            // which gives the flat underside.
            puffs.clear();
            auto addPuff = [&](float px, float py, float pz, float rxz) {
                float ry = rxz * ryScale * (0.75f + 0.5f * r(70 + static_cast<uint32_t>(puffs.size())));
                puffs.push_back({px, py, pz, rxz, ry, rxz});
            };

            // Core puff in the middle.
            addPuff(mid + (r(36) - 0.5f) * 2.0f, 3.0f, mid + (r(37) - 0.5f) * 2.0f,
                    baseR * (1.0f + 0.2f * r(38)));

            for (int i = 1; i < puffCount; ++i) {
                uint32_t salt = 100u + static_cast<uint32_t>(i) * 4u;
                float a   = r(salt) * 6.2831853f;
                float d   = std::sqrt(r(salt + 1)) * spread;
                float f   = static_cast<float>(i) / static_cast<float>(puffCount);
                float px  = mid + std::cos(a) * d * xStretch;
                float pz  = mid + std::sin(a) * d;
                float py  = (kind == 2) ? 2.0f + f * towerH
                                        : 2.5f + r(salt + 2) * 1.5f;
                float rad = baseR * (0.45f + 0.45f * r(salt + 3));
                if (kind == 2) rad *= (1.0f - 0.35f * f);  // taper toward the top
                addPuff(px, py, pz, rad);
            }

            // Fill voxels that lie inside any puff.
            for (int y = 0; y < kTiers; ++y)
            for (int z = 0; z < kGrid; ++z)
            for (int x = 0; x < kGrid; ++x) {
                float vx = x + 0.5f, vy = y + 0.5f, vz = z + 0.5f;
                bool on = false;
                for (const Puff& p : puffs) {
                    float dx = (vx - p.x) / p.rx;
                    float dy = (vy - p.y) / p.ry;
                    float dz = (vz - p.z) / p.rz;
                    if (dx * dx + dy * dy + dz * dz <= 1.0f) { on = true; break; }
                }
                occ[oi(x, y, z)] = on ? 1 : 0;
            }

            // Cloud origin inside the cell, with jitter.
            float ox = cx * kCellSize + kMargin + r(50) * 16.0f;
            float oz = cz * kCellSize + kMargin + r(51) * 16.0f;
            float oy = 140.0f + r(52) * 28.0f;

            // Emit only faces that border empty space.
            for (int y = 0; y < kTiers; ++y)
            for (int z = 0; z < kGrid; ++z)
            for (int x = 0; x < kGrid; ++x) {
                if (!occAt(x, y, z)) continue;

                for (int f = 0; f < 6; ++f) {
                    int nx = x + FS[f][0], ny = y + FS[f][1], nz = z + FS[f][2];
                    if (occAt(nx, ny, nz)) continue;

                    // Ambient occlusion from occupied neighbours of the exposed
                    // cell, in the plane of the face.
                    int axis = f / 2;
                    int hits = 0;
                    for (int tAxis = 0; tAxis < 3; ++tAxis) {
                        if (tAxis == axis) continue;
                        int d[3] = {0, 0, 0};
                        d[tAxis] = 1;
                        hits += occAt(nx + d[0], ny + d[1], nz + d[2]) ? 1 : 0;
                        hits += occAt(nx - d[0], ny - d[1], nz - d[2]) ? 1 : 0;
                    }
                    float ao = 1.0f - 0.08f * static_cast<float>(hits);

                    // Chalk tops, pale sides, blue-grey undersides.
                    float tone = (f == 2) ? 1.00f : (f == 3) ? 0.52f : 0.66f;

                    uint32_t base = static_cast<uint32_t>(vertices.size());
                    for (int v = 0; v < 4; ++v) {
                        Vertex vert{};
                        vert.position = {
                            ox + (x + FV[f][v][0]) * kVoxel,
                            oy + (y + FV[f][v][1]) * kVoxel,
                            oz + (z + FV[f][v][2]) * kVoxel
                        };
                        vert.normal   = {FN[f][0], FN[f][1], FN[f][2]};
                        vert.color    = {tone, tone, tone};
                        vert.ao       = ao;
                        vert.skylight = 1.0f;
                        vert.material = 3.0f;   // cloud
                        vert.texId    = 0.0f;
                        vert.uv       = {0.0f, 0.0f};
                        vertices.push_back(vert);
                    }
                    indices.push_back(base + 0);
                    indices.push_back(base + 1);
                    indices.push_back(base + 2);
                    indices.push_back(base + 0);
                    indices.push_back(base + 2);
                    indices.push_back(base + 3);
                }
            }
        }
    }

    m_cloudMesh = CreateChunkBuffers(vertices, indices);
    return m_cloudMesh.indexCount > 0;
}

bool Renderer::Initialize(HWND hwnd, int width, int height) {
    m_width  = width;
    m_height = height;

    if (!CreateDeviceAndSwapChain(hwnd))  return false;
    if (!CreateRenderTargetAndDepth())    return false;
    if (!CompileShaders())                return false;
    if (!CreateConstantBuffer())          return false;
    if (!CreateTextureAtlas())            return false;
    if (!BuildCloudMesh())                return false;
    SetupRasterizer();

    return true;
}

void Renderer::Shutdown() {
    if (m_context) m_context->ClearState();
}

bool Renderer::CreateDeviceAndSwapChain(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC scd{};
    scd.BufferCount       = 1;
    scd.BufferDesc.Width  = m_width;
    scd.BufferDesc.Height = m_height;
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferDesc.RefreshRate.Numerator   = 60;
    scd.BufferDesc.RefreshRate.Denominator = 1;
    scd.BufferUsage  = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = hwnd;
    scd.SampleDesc.Count   = 1;
    scd.SampleDesc.Quality = 0;
    scd.Windowed     = TRUE;
    scd.SwapEffect   = DXGI_SWAP_EFFECT_DISCARD;

    UINT flags = 0;
#ifdef _DEBUG
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

    D3D_FEATURE_LEVEL featureLevel;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
        nullptr, 0, D3D11_SDK_VERSION,
        &scd, &m_swapChain, &m_device, &featureLevel, &m_context);

    return SUCCEEDED(hr);
}

bool Renderer::CreateRenderTargetAndDepth() {
    // Render target
    ComPtr<ID3D11Texture2D> backBuffer;
    m_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
    HRESULT hr = m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, &m_rtv);
    if (FAILED(hr)) return false;

    // Depth-stencil buffer
    D3D11_TEXTURE2D_DESC depthDesc{};
    depthDesc.Width      = m_width;
    depthDesc.Height     = m_height;
    depthDesc.MipLevels  = 1;
    depthDesc.ArraySize  = 1;
    depthDesc.Format     = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depthDesc.SampleDesc.Count   = 1;
    depthDesc.SampleDesc.Quality = 0;
    depthDesc.Usage      = D3D11_USAGE_DEFAULT;
    depthDesc.BindFlags  = D3D11_BIND_DEPTH_STENCIL;

    hr = m_device->CreateTexture2D(&depthDesc, nullptr, &m_depthBuffer);
    if (FAILED(hr)) return false;

    hr = m_device->CreateDepthStencilView(m_depthBuffer.Get(), nullptr, &m_dsv);
    if (FAILED(hr)) return false;

    m_context->OMSetRenderTargets(1, m_rtv.GetAddressOf(), m_dsv.Get());

    // Viewport
    D3D11_VIEWPORT vp{};
    vp.Width    = static_cast<float>(m_width);
    vp.Height   = static_cast<float>(m_height);
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    m_context->RSSetViewports(1, &vp);

    return true;
}

bool Renderer::CompileShaders() {
    UINT compileFlags = 0;
#ifdef _DEBUG
    compileFlags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

    // Vertex shader
    ComPtr<ID3DBlob> vsBlob, vsErrors;
    HRESULT hr = D3DCompile(Shaders::kWorldVS, strlen(Shaders::kWorldVS), "VS", nullptr, nullptr,
                            "main", "vs_5_0", compileFlags, 0, &vsBlob, &vsErrors);
    if (FAILED(hr)) {
        if (vsErrors)
            OutputDebugStringA((char*)vsErrors->GetBufferPointer());
        return false;
    }

    hr = m_device->CreateVertexShader(vsBlob->GetBufferPointer(),
                                      vsBlob->GetBufferSize(), nullptr, &m_vertexShader);
    if (FAILED(hr)) return false;

    // Pixel shader
    ComPtr<ID3DBlob> psBlob, psErrors;
    hr = D3DCompile(Shaders::kWorldPS, strlen(Shaders::kWorldPS), "PS", nullptr, nullptr,
                    "main", "ps_5_0", compileFlags, 0, &psBlob, &psErrors);
    if (FAILED(hr)) {
        if (psErrors) {
            OutputDebugStringA((char*)psErrors->GetBufferPointer());
            // Mirror the compiler output to a file: the debugger is often not
            // attached, and a silent failure just looks like a hung process.
            FILE* f = nullptr;
            if (fopen_s(&f, "shader_error.txt", "wb") == 0 && f) {
                fwrite(psErrors->GetBufferPointer(), 1, psErrors->GetBufferSize(), f);
                fclose(f);
            }
        }
        return false;
    }

    hr = m_device->CreatePixelShader(psBlob->GetBufferPointer(),
                                     psBlob->GetBufferSize(), nullptr, &m_pixelShader);
    if (FAILED(hr)) return false;

    // Sky vertex / pixel shaders
    ComPtr<ID3DBlob> skyVsBlob, skyVsErrors;
    hr = D3DCompile(Shaders::kSkyVS, strlen(Shaders::kSkyVS), "SkyVS", nullptr, nullptr,
                    "main", "vs_5_0", compileFlags, 0, &skyVsBlob, &skyVsErrors);
    if (FAILED(hr)) {
        if (skyVsErrors)
            OutputDebugStringA((char*)skyVsErrors->GetBufferPointer());
        return false;
    }
    hr = m_device->CreateVertexShader(skyVsBlob->GetBufferPointer(),
                                      skyVsBlob->GetBufferSize(), nullptr, &m_skyVertexShader);
    if (FAILED(hr)) return false;

    ComPtr<ID3DBlob> skyPsBlob, skyPsErrors;
    hr = D3DCompile(Shaders::kSkyPS, strlen(Shaders::kSkyPS), "SkyPS", nullptr, nullptr,
                    "main", "ps_5_0", compileFlags, 0, &skyPsBlob, &skyPsErrors);
    if (FAILED(hr)) {
        if (skyPsErrors)
            OutputDebugStringA((char*)skyPsErrors->GetBufferPointer());
        return false;
    }
    hr = m_device->CreatePixelShader(skyPsBlob->GetBufferPointer(),
                                     skyPsBlob->GetBufferSize(), nullptr, &m_skyPixelShader);
    if (FAILED(hr)) return false;

    // Crosshair overlay shader.
    ComPtr<ID3DBlob> crossBlob, crossErrors;
    hr = D3DCompile(Shaders::kCrosshairPS, strlen(Shaders::kCrosshairPS), "CrossPS",
                    nullptr, nullptr, "main", "ps_5_0", compileFlags, 0,
                    &crossBlob, &crossErrors);
    if (FAILED(hr)) {
        if (crossErrors)
            OutputDebugStringA((char*)crossErrors->GetBufferPointer());
        return false;
    }
    hr = m_device->CreatePixelShader(crossBlob->GetBufferPointer(),
                                     crossBlob->GetBufferSize(), nullptr,
                                     &m_crosshairPixelShader);
    if (FAILED(hr)) return false;

    // Input layout
    return CreateInputLayout(vsBlob.Get());
}

bool Renderer::CreateInputLayout(ID3DBlob* vsBlob) {
    D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,  0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR",    0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT,       0, 36, D3D11_INPUT_PER_VERTEX_DATA, 0}, // ao
        {"TEXCOORD", 2, DXGI_FORMAT_R32_FLOAT,       0, 40, D3D11_INPUT_PER_VERTEX_DATA, 0}, // skylight
        {"TEXCOORD", 3, DXGI_FORMAT_R32_FLOAT,       0, 44, D3D11_INPUT_PER_VERTEX_DATA, 0}, // material
        {"TEXCOORD", 4, DXGI_FORMAT_R32_FLOAT,       0, 48, D3D11_INPUT_PER_VERTEX_DATA, 0}, // texture slice
        {"TEXCOORD", 5, DXGI_FORMAT_R32G32_FLOAT,    0, 52, D3D11_INPUT_PER_VERTEX_DATA, 0}, // uv
    };

    HRESULT hr = m_device->CreateInputLayout(layout, 8,
        vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &m_inputLayout);
    return SUCCEEDED(hr);
}

bool Renderer::CreateConstantBuffer() {
    D3D11_BUFFER_DESC cbd{};
    cbd.ByteWidth      = sizeof(CBPerFrame);
    cbd.Usage          = D3D11_USAGE_DEFAULT;
    cbd.BindFlags      = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = 0;

    HRESULT hr = m_device->CreateBuffer(&cbd, nullptr, &m_constantBuffer);
    return SUCCEEDED(hr);
}

void Renderer::SetupRasterizer() {
    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_BACK;
    rd.FrontCounterClockwise = TRUE;
    rd.DepthClipEnable       = TRUE;
    m_device->CreateRasterizerState(&rd, &m_rasterizerState);
    m_context->RSSetState(m_rasterizerState.Get());

    D3D11_RASTERIZER_DESC skyRd{};
    skyRd.FillMode = D3D11_FILL_SOLID;
    skyRd.CullMode = D3D11_CULL_NONE;
    skyRd.DepthClipEnable = TRUE;
    m_device->CreateRasterizerState(&skyRd, &m_skyRasterizerState);

    D3D11_DEPTH_STENCIL_DESC dsd{};
    dsd.DepthEnable    = TRUE;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dsd.DepthFunc      = D3D11_COMPARISON_LESS;
    m_device->CreateDepthStencilState(&dsd, &m_depthStencilState);
    m_context->OMSetDepthStencilState(m_depthStencilState.Get(), 0);

    D3D11_DEPTH_STENCIL_DESC skyDsd{};
    skyDsd.DepthEnable    = FALSE;
    skyDsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    skyDsd.DepthFunc      = D3D11_COMPARISON_ALWAYS;
    m_device->CreateDepthStencilState(&skyDsd, &m_skyDepthStencilState);
}

void Renderer::DrawSky() {
    m_context->OMSetDepthStencilState(m_skyDepthStencilState.Get(), 0);
    m_context->RSSetState(m_skyRasterizerState.Get());
    m_context->IASetInputLayout(nullptr);
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context->VSSetShader(m_skyVertexShader.Get(), nullptr, 0);
    m_context->PSSetShader(m_skyPixelShader.Get(), nullptr, 0);
    m_context->Draw(3, 0);

    m_context->OMSetDepthStencilState(m_depthStencilState.Get(), 0);
    m_context->RSSetState(m_rasterizerState.Get());
    m_context->IASetInputLayout(m_inputLayout.Get());
    m_context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
    m_context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
}

void Renderer::SetTimeOfDay(float hours) {
    m_timeOfDay = hours - std::floor(hours / 24.0f) * 24.0f;
}

void Renderer::BeginFrame(const Camera& camera, float dt) {
    m_time += dt;
    if (m_time > 10000.0f) m_time -= 10000.0f;
    m_timeOfDay += dt * (24.0f / m_dayLength);
    if (m_timeOfDay >= 24.0f) m_timeOfDay -= 24.0f;

    float aspect = static_cast<float>(m_width) / static_cast<float>(m_height);
    XMMATRIX view = camera.GetViewMatrix();
    XMMATRIX proj = camera.GetProjectionMatrix(aspect);
    XMMATRIX viewProj = view * proj;
    XMMATRIX invViewProj = XMMatrixInverse(nullptr, viewProj);
    XMStoreFloat4x4(&m_viewProj, viewProj);

    XMFLOAT3 camPos  = camera.GetPosition();
    XMFLOAT3 forward = camera.GetForwardVector();
    XMFLOAT3 right   = camera.GetRightVector();
    XMFLOAT3 up      = camera.GetUpVector();
    m_cameraPos = camPos;
    m_cameraForward = forward;

    // ---- Time of day -----------------------------------------------------
    // Sun path: rises in the east at 06:00, peaks at noon and sets at 18:00.
    // A full cycle is 10 real minutes by default so the demo world lives.
    auto smooth = [](float a, float b, float x) {
        float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };
    auto mix3 = [](XMFLOAT3 a, XMFLOAT3 b, float t) {
        return XMFLOAT3{a.x + (b.x - a.x) * t,
                        a.y + (b.y - a.y) * t,
                        a.z + (b.z - a.z) * t};
    };
    auto scale3 = [](XMFLOAT3 a, float s) {
        return XMFLOAT3{a.x * s, a.y * s, a.z * s};
    };

    const float sunAngle = (m_timeOfDay - 6.0f) * 3.14159265f / 12.0f;
    const float elevation = std::sin(sunAngle);
    const float day   = smooth(-0.10f, 0.15f, elevation);
    const float night = 1.0f - day;
    const float twilight = std::exp(-elevation * elevation * 18.0f) *
                           smooth(-0.50f, 0.20f, elevation);

    XMFLOAT3 sunDir = {std::cos(sunAngle) * 0.62f, elevation, 0.34f};
    XMStoreFloat3(&sunDir, XMVector3Normalize(XMLoadFloat3(&sunDir)));

    // Placeholder: the real key-light colour is chosen below, once it is
    // known whether the sun or the moon is the active light.
    XMFLOAT3 sunColor = {1.0f, 1.0f, 1.0f};

    // At night the moon becomes the key light: the same direction/colour
    // slots are reused, flipped to the opposite side of the sky, with a cool
    // moonlight tint.  This gives nights readable silhouettes and a moon disc
    // instead of a black screen that only the torch can light.
    // Hand over to the moon only once the sun is well below the horizon.
    // The old 0.6 threshold fired while the sky was still orange (the sun
    // sits at elevation 0 at 18:00), so dusk was lit by faint moonlight and
    // the whole world went dark minutes after the sun set.
    bool useMoon = elevation < -0.18f;
    XMFLOAT3 moonColor = {0.62f, 0.74f, 1.00f};
    XMFLOAT3 lightDir = useMoon ? XMFLOAT3{-sunDir.x, -sunDir.y, -sunDir.z} : sunDir;

    // Just below the horizon the sun is no longer a light source for upward
    // faces (dot < 0 for every top surface), which turned the world black the
    // instant it set.  While it is still within the dusk band, lift the light
    // direction to the horizon so rooftops, terraces and grass keep a warm
    // grazing light instead of going flat black.
    if (!useMoon && elevation < 0.06f) {
        const float duskBand = smooth(-0.18f, 0.06f, elevation);
        lightDir.y = (std::max)(lightDir.y, 0.22f * duskBand + 0.04f);
        XMStoreFloat3(&lightDir, XMVector3Normalize(XMLoadFloat3(&lightDir)));
    }

    // Daylight colour follows the sun; it is not faded by `day`, which drops
    // to zero at the horizon and killed every sunset.
    XMFLOAT3 sunLow  = {1.05f, 0.44f, 0.16f};   // deep orange near the horizon
    XMFLOAT3 sunHigh = {1.28f, 1.06f, 0.82f};   // warm white at noon
    float highSun = smooth(0.02f, 0.55f, elevation);
    XMFLOAT3 sunLight = mix3(sunLow, sunHigh, highSun);
    sunColor = useMoon ? scale3(moonColor, 0.30f) : sunLight;

    // `day` collapses to zero the moment the sun touches the horizon, which
    // made all ambient, sky and fog colours jump straight to night values
    // while the sky was still glowing orange.  Light the world by how much
    // key light actually exists instead, so dusk is a genuine transition.
    auto clamp01 = [](float v) {
        return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
    };
    const float keyLevel = clamp01((sunColor.x + sunColor.y + sunColor.z) / 3.0f
                                   * 0.85f + 0.12f);

    XMFLOAT3 daySky   = {0.24f, 0.53f, 0.96f};
    XMFLOAT3 duskSky  = {1.05f, 0.52f, 0.28f};   // warmer and brighter at sunset
    XMFLOAT3 nightSky = {0.085f, 0.115f, 0.255f};
    XMFLOAT3 skyColor = mix3(nightSky, daySky, keyLevel);
    // Dusk is the brightest sky of the day in real terms; without pushing it
    // here the amber glow only existed in the background, not in the light.
    skyColor = mix3(skyColor, duskSky, twilight * 0.85f);

    XMFLOAT3 dayGround   = {0.30f, 0.26f, 0.21f};
    XMFLOAT3 duskGround  = {0.30f, 0.18f, 0.12f};
    XMFLOAT3 nightGround = {0.075f, 0.085f, 0.13f};
    XMFLOAT3 groundColor = mix3(nightGround, dayGround, keyLevel);
    groundColor = mix3(groundColor, duskGround, twilight * 0.6f);

    // Fog colour must equal the sky's HORIZON colour exactly, otherwise fully
    // fogged terrain forms a flat band that is a slightly different blue from
    // the sky behind it - and that band is what made the edge of the loaded
    // world readable.  The sky computes:
    //     horizon = skyColor * (0.95, 1.30, 1.55) + sunColor * 0.20
    // so fog uses the same expression.  Both are ACES tonemapped, so a
    // distance-fogged hill and the sky behind it land on the same pixel value.
    XMFLOAT3 horizonFog = {
        skyColor.x * 0.86f + sunColor.x * 0.18f,
        skyColor.y * 1.08f + sunColor.y * 0.18f,
        skyColor.z * 1.28f + sunColor.z * 0.18f,
    };
    // Keep a little of the authored fog tint so the haze still reads as air,
    // but stay close enough that no seam is visible.
    XMFLOAT3 tintFog = {m_fogColor.x, m_fogColor.y, m_fogColor.z};
    XMFLOAT3 fogColor = mix3(horizonFog, tintFog, 0.12f);

    float clearColor[4] = {fogColor.x, fogColor.y, fogColor.z, 1.0f};
    m_context->ClearRenderTargetView(m_rtv.Get(), clearColor);
    m_context->ClearDepthStencilView(m_dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

    // Player-held torch (soft, local fill).  World lights are appended below.
    XMFLOAT3 torchPos = {
        camPos.x + forward.x * 0.5f + right.x * 0.3f - up.x * 0.2f,
        camPos.y + forward.y * 0.5f + right.y * 0.3f - up.y * 0.2f,
        camPos.z + forward.z * 0.5f + right.z * 0.3f - up.z * 0.2f
    };

    CBPerFrame cb{};
    cb.viewProj     = XMMatrixTranspose(viewProj);
    cb.invViewProj  = XMMatrixTranspose(invViewProj);
    cb.cameraPos    = camPos;
    cb.time         = m_time;
    cb.sunDir       = lightDir;
    cb.sunColor     = sunColor;
    cb.skyColor     = skyColor;
    // Ambient is a shadow-side term now, not the main light.  Bright day keeps
    // some sky fill; twilight cools it further; night drops to moonlight.
    // With the sun as key light, ambient only needs to lift shadows: enough
    // at noon for readable shade, a little extra at dusk so the transition
    // does not crush to black.
    // Ambient carries the scene at the edges of the day, when the sun is low
    // and no longer hits upward faces.  Dusk therefore gets the biggest
    // ambient of the cycle - that is what keeps a sunset readable.
    cb.ambientStrength = 0.55f + 0.35f * keyLevel + 0.75f * twilight;
    cb.groundColor  = groundColor;
    cb.padding      = m_underground ? 1.0f : 0.0f; // underground flag for fog
    cb.padding2     = XMFLOAT3(night, m_timeOfDay, twilight);

    if (m_underground) {
        // Close, cold fog gives long cave corridors and dungeon halls depth
        // and hides their far end in darkness.
        cb.fogStart = 10.0f;
        cb.fogEnd   = 55.0f;
        cb.fogColor = XMFLOAT4(0.015f, 0.025f, 0.040f, 1.0f);
    } else {
        cb.fogStart = m_fogStart;
        cb.fogEnd   = m_fogEnd;
        cb.fogColor = XMFLOAT4(fogColor.x, fogColor.y, fogColor.z, 1.0f);
    }

    // In the open the handheld light is a subtle warm fill; underground it
    // becomes the player's main light source.  Without this boost, the deep
    // cave networks would be almost unreadable.  It also picks up a little
    // strength after sunset.
    float torchRadius    = m_underground ? 16.0f : 12.0f;
    float torchIntensity = m_underground ? 1.05f : 0.50f + night * 0.18f;

    int lightCount = 0;
    cb.lightPos[lightCount]   = XMFLOAT4(torchPos.x, torchPos.y, torchPos.z, torchRadius);
    cb.lightColor[lightCount] = XMFLOAT4(1.00f, 0.58f, 0.28f, torchIntensity);
    ++lightCount;

    for (const VoxelLight& light : m_pointLights) {
        if (lightCount >= MAX_POINT_LIGHTS) break;
        cb.lightPos[lightCount] = XMFLOAT4(light.position.x, light.position.y,
                                           light.position.z, light.radius);
        cb.lightColor[lightCount] = XMFLOAT4(light.color.x, light.color.y,
                                             light.color.z, light.intensity);
        ++lightCount;
    }
    cb.lightCount = lightCount;

    m_cb = cb;
    m_context->UpdateSubresource(m_constantBuffer.Get(), 0, nullptr, &cb, 0, 0);

    // Bind pipeline state
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context->VSSetConstantBuffers(0, 1, m_constantBuffer.GetAddressOf());
    m_context->PSSetConstantBuffers(0, 1, m_constantBuffer.GetAddressOf());

    ID3D11ShaderResourceView* atlasView = m_textureAtlas.Get();
    m_context->PSSetShaderResources(0, 1, &atlasView);
    m_context->PSSetSamplers(0, 1, m_textureSampler.GetAddressOf());

    // Sky first, then the blocky cloud bank, then the chunk stream.
    DrawSky();
    DrawClouds();
}

void Renderer::InitFoliage() {
    // Batches are built and uploaded by WorldManager; nothing to do here.
    m_foliageNear.clear();
    m_foliageFar.clear();
}

void Renderer::DrawFoliage() {
    for (const ChunkGPUData& batch : m_foliageFar) DrawChunk(batch);
    for (const ChunkGPUData& batch : m_foliageNear) DrawChunk(batch);
}

void Renderer::DrawOverlay() {
    // Tiny screen-space crosshair drawn after the world, with depth off and
    // discarded everywhere except the arms.
    if (m_crosshairPixelShader && m_skyVertexShader) {
        m_context->OMSetDepthStencilState(m_skyDepthStencilState.Get(), 0);
        m_context->RSSetState(m_skyRasterizerState.Get());
        m_context->IASetInputLayout(nullptr);
        m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_context->VSSetShader(m_skyVertexShader.Get(), nullptr, 0);
        m_context->PSSetShader(m_crosshairPixelShader.Get(), nullptr, 0);
        m_context->Draw(3, 0);

        m_context->OMSetDepthStencilState(m_depthStencilState.Get(), 0);
        m_context->RSSetState(m_rasterizerState.Get());
        m_context->IASetInputLayout(m_inputLayout.Get());
        m_context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
        m_context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
    }
}

void Renderer::EndFrame() {
    // Uncapped by default.  Vsync can be restored from the command line.
    m_swapChain->Present(m_vsync ? 1u : 0u, 0);
}

ChunkGPUData Renderer::CreateChunkBuffers(const std::vector<Vertex>& vertices,
                                           const std::vector<uint32_t>& indices) {
    ChunkGPUData data;
    data.indexCount = static_cast<uint32_t>(indices.size());

    if (vertices.empty() || indices.empty())
        return data;

    // Vertex buffer
    D3D11_BUFFER_DESC vbd{};
    vbd.ByteWidth = static_cast<UINT>(vertices.size() * sizeof(Vertex));
    vbd.Usage     = D3D11_USAGE_IMMUTABLE;
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;

    D3D11_SUBRESOURCE_DATA vsd{};
    vsd.pSysMem = vertices.data();
    m_device->CreateBuffer(&vbd, &vsd, &data.vertexBuffer);

    // Index buffer
    D3D11_BUFFER_DESC ibd{};
    ibd.ByteWidth = static_cast<UINT>(indices.size() * sizeof(uint32_t));
    ibd.Usage     = D3D11_USAGE_IMMUTABLE;
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;

    D3D11_SUBRESOURCE_DATA isd{};
    isd.pSysMem = indices.data();
    m_device->CreateBuffer(&ibd, &isd, &data.indexBuffer);

    return data;
}

void Renderer::DrawChunk(const ChunkGPUData& data) {
    if (!data.vertexBuffer || !data.indexBuffer || data.indexCount == 0)
        return;

    UINT stride = sizeof(Vertex);
    UINT offset = 0;
    m_context->IASetVertexBuffers(0, 1, data.vertexBuffer.GetAddressOf(), &stride, &offset);
    m_context->IASetIndexBuffer(data.indexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
    m_context->DrawIndexed(data.indexCount, 0, 0);
}

void Renderer::DrawClouds() {
    if (!m_cloudMesh.vertexBuffer || m_cloudMesh.indexCount == 0) return;

    // The cloud tile is 1024 blocks square and repeats on that period.  Draw
    // a 3x3 neighbourhood around the player so the bank is endless and the
    // 1024-block recentre is invisible: the replacement copy occupies exactly
    // the same world positions.  A slow ±24 block drift keeps it alive.
    const float period = 1024.0f;
    float baseX = std::floor(m_cameraPos.x / period) * period;
    float baseZ = std::floor(m_cameraPos.z / period) * period;
    float driftX = std::sin(m_time * 0.013f) * 24.0f;
    float driftZ = std::cos(m_time * 0.009f) * 18.0f;

    CBPerFrame cb = m_cb;
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            float ox = baseX + dx * period + driftX;
            float oz = baseZ + dz * period + driftZ;
            XMMATRIX cloudVP = XMMatrixTranslation(ox, 0.0f, oz) *
                               XMLoadFloat4x4(&m_viewProj);
            cb.viewProj = XMMatrixTranspose(cloudVP);
            m_context->UpdateSubresource(m_constantBuffer.Get(), 0, nullptr,
                                         &cb, 0, 0);
            DrawChunk(m_cloudMesh);
        }
    }

    // Restore the normal camera transform before terrain is drawn.
    m_context->UpdateSubresource(m_constantBuffer.Get(), 0, nullptr, &m_cb, 0, 0);
}

void Renderer::Resize(int width, int height) {
    if (width == 0 || height == 0) return;
    m_width  = width;
    m_height = height;

    m_context->OMSetRenderTargets(0, nullptr, nullptr);
    m_rtv.Reset();
    m_dsv.Reset();
    m_depthBuffer.Reset();

    m_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
    CreateRenderTargetAndDepth();
}

bool Renderer::SaveScreenshot(const std::wstring& path) {
    if (!m_swapChain || !m_context) return false;

    ComPtr<ID3D11Texture2D> backBuffer;
    if (FAILED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer))))
        return false;

    D3D11_TEXTURE2D_DESC desc{};
    backBuffer->GetDesc(&desc);

    D3D11_TEXTURE2D_DESC stagingDesc = desc;
    stagingDesc.Usage          = D3D11_USAGE_STAGING;
    stagingDesc.BindFlags      = 0;
    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    stagingDesc.MiscFlags      = 0;

    ComPtr<ID3D11Texture2D> staging;
    if (FAILED(m_device->CreateTexture2D(&stagingDesc, nullptr, &staging)))
        return false;

    m_context->CopyResource(staging.Get(), backBuffer.Get());

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(m_context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
        return false;

    const uint32_t width  = desc.Width;
    const uint32_t height = desc.Height;
    const uint32_t rowSize = (width * 3u + 3u) & ~3u;
    const uint32_t imageSize = rowSize * height;

#pragma pack(push, 1)
    struct BmpFileHeader {
        uint16_t type;
        uint32_t size;
        uint16_t reserved1;
        uint16_t reserved2;
        uint32_t offBits;
    };
    struct BmpInfoHeader {
        uint32_t size;
        int32_t  width;
        int32_t  height;
        uint16_t planes;
        uint16_t bitCount;
        uint32_t compression;
        uint32_t sizeImage;
        int32_t  xPelsPerMeter;
        int32_t  yPelsPerMeter;
        uint32_t clrUsed;
        uint32_t clrImportant;
    };
#pragma pack(pop)

    BmpFileHeader fileHeader{};
    fileHeader.type    = 0x4D42;
    fileHeader.offBits = sizeof(BmpFileHeader) + sizeof(BmpInfoHeader);
    fileHeader.size    = fileHeader.offBits + imageSize;

    BmpInfoHeader infoHeader{};
    infoHeader.size        = sizeof(BmpInfoHeader);
    infoHeader.width       = static_cast<int32_t>(width);
    infoHeader.height      = static_cast<int32_t>(height);
    infoHeader.planes      = 1;
    infoHeader.bitCount    = 24;
    infoHeader.compression = 0; // BI_RGB
    infoHeader.sizeImage   = imageSize;

    std::ofstream file(std::filesystem::path(path), std::ios::binary);
    if (!file)
        return false;

    file.write(reinterpret_cast<const char*>(&fileHeader), sizeof(fileHeader));
    file.write(reinterpret_cast<const char*>(&infoHeader), sizeof(infoHeader));

    std::vector<uint8_t> row(rowSize, 0);
    const uint8_t* base = static_cast<const uint8_t*>(mapped.pData);
    for (int y = static_cast<int>(height) - 1; y >= 0; --y) {
        const uint8_t* src = base + static_cast<size_t>(y) * mapped.RowPitch;
        for (uint32_t x = 0; x < width; ++x) {
            // Back buffer is R8G8B8A8 (byte 0 = red); BMP stores BGR.
            row[x * 3u + 0] = src[x * 4u + 2]; // B
            row[x * 3u + 1] = src[x * 4u + 1]; // G
            row[x * 3u + 2] = src[x * 4u + 0]; // R
        }
        file.write(reinterpret_cast<const char*>(row.data()), rowSize);
    }

    m_context->Unmap(staging.Get(), 0);
    return file.good();
}
