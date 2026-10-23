#include "Renderer.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxgi.lib")

using namespace DirectX;

// ---- Embedded shader source ------------------------------------------------
// The shaders/ directory contains matching copies for reference; the embedded
// versions are authoritative so the executable also runs outside the repo.
static const char* g_vsSource = R"HLSL(
struct VSInput {
    float3 pos      : POSITION;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
    float  ao       : TEXCOORD1;
    float  skylight : TEXCOORD2;
    float  material : TEXCOORD3;
};
struct PSInput {
    float4 pos      : SV_POSITION;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
    float3 worldPos : TEXCOORD0;
    float  ao       : TEXCOORD1;
    float  skylight : TEXCOORD2;
    float  material : TEXCOORD3;
};
cbuffer CBPerFrame : register(b0) {
    float4x4 viewProj;
};
PSInput main(VSInput input) {
    PSInput output;
    output.worldPos = input.pos;
    output.pos      = mul(float4(input.pos, 1.0), viewProj);
    output.normal   = input.normal;
    output.color    = input.color;
    output.ao       = input.ao;
    output.skylight = input.skylight;
    output.material = input.material;
    return output;
}
)HLSL";

static const char* g_psSource = R"HLSL(
cbuffer CBPerFrame : register(b0) {
    float4x4 viewProj;
    float4x4 invViewProj;
    float3   cameraPos;
    float    time;
    float3   sunDir;
    float    fogStart;
    float3   sunColor;
    float    fogEnd;
    float3   skyColor;
    float    ambientStrength;
    float3   groundColor;
    float    padding;
    float4   fogColor;
    float4   lightPos[20];
    float4   lightColor[20];
    int      lightCount;
    float3   padding2;
};
struct PSInput {
    float4 pos      : SV_POSITION;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
    float3 worldPos : TEXCOORD0;
    float  ao       : TEXCOORD1;
    float  skylight : TEXCOORD2;
    float  material : TEXCOORD3;
};

float3 ACESFilm(float3 x) {
    // Narkowicz ACES approximation: keeps highlights under control and gives
    // the palette a slightly cinematic, Cube-World-ish richness.
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

float3 Finish(float3 lit, float3 worldPos) {
    float dist      = length(worldPos - cameraPos);
    float fogFactor = smoothstep(fogStart, fogEnd, dist);
    float3 viewDir  = normalize(worldPos - cameraPos);
    // padding is the underground flag: caves should not pick up a warm
    // sun-haze tint on their fog.
    float sunHaze = (padding < 0.5) ? pow(saturate(dot(viewDir, sunDir)), 6.0) : 0.0;
    float3 fogTint  = lerp(fogColor.rgb, sunColor * 0.80, sunHaze * 0.45);
    return ACESFilm(lerp(lit, fogTint, fogFactor) * 0.95);
}

float4 main(PSInput input) : SV_TARGET {
    float3 norm  = normalize(input.normal);
    float3 toEye = normalize(cameraPos - input.worldPos);

    // ---- Emissive blocks (glow crystals, lava) ---------------------------
    if (input.material > 1.5) {
        float pulse = 0.90 + 0.10 * sin(time * 2.4 + input.worldPos.x * 0.7 +
                                         input.worldPos.y * 1.3 + input.worldPos.z * 0.4);
        float3 emission = input.color * (1.35 * pulse);
        return float4(Finish(emission, input.worldPos), 1.0);
    }

    // ---- Water ------------------------------------------------------------
    if (input.material > 0.5) {
        float2 wp = input.worldPos.xz;
        // A gentle domain warp keeps the wave pattern from forming perfectly
        // straight highlight bands across large rivers and lakes.
        float2 q = wp + float2(sin(wp.y * 0.15) * 2.5, cos(wp.x * 0.13) * 2.5);
        float  sky = input.skylight;

        // Water is shaded from a constant up-facing normal.  The 1-block
        // steps between nearby water columns then blend into the surface
        // instead of catching the sky reflection as bright contour lines.
        float3 water = input.color * (0.58 + 0.34 * sky);
        water += skyColor * 0.10;

        float shimmer = sin(q.x * 0.90 + q.y * 1.10 + time * 1.2) * 0.5 + 0.5;
        water += float3(0.012, 0.020, 0.032) * shimmer;

        float3 r    = reflect(-sunDir, float3(0.0, 1.0, 0.0));
        float  spec = pow(saturate(dot(r, toEye)), 90.0);
        water += sunColor * spec * 0.18 * sky;

        return float4(Finish(water, input.worldPos), 1.0);
    }

    // ---- Solid terrain ----------------------------------------------------
    float ndotl = max(dot(norm, sunDir), 0.0);
    float skyExposure = saturate(norm.y * 0.5 + 0.5);
    float3 ambient = lerp(groundColor, skyColor, skyExposure) * ambientStrength;

    float skylightFactor = pow(max(input.skylight, 0.0), 1.35);
    float3 directSun = sunColor * ndotl * 0.85 * skylightFactor;
    float3 ambientLit = ambient * lerp(0.18, 1.0, skylightFactor);

    // Cube World / Veloren style per-face shaping.
    float faceShade = 1.0;
    if (norm.y > 0.5) {
        faceShade = 1.00;       // sky-facing
    } else if (norm.y < -0.5) {
        faceShade = 0.36;       // underside
    } else if (abs(norm.z) > 0.5) {
        faceShade = 0.83;       // north / south
    } else {
        faceShade = 0.68;       // east / west
    }

    // A soft hemispheric fill keeps shaded cliffs readable instead of black.
    float3 fill = skyColor * (0.55 + 0.12 * saturate(norm.y)) * skylightFactor;

    // Deep caves have no sky light at all.  A faint, cool "stone glow" keeps
    // their shadows blue-grey while the warm braziers carve out the shapes.
    float3 caveAmbient = float3(0.160, 0.200, 0.270) * (1.0 - skylightFactor);
    // Underground, add a little local stone visibility so dungeon shapes and
    // brickwork remain readable away from the warm brazier pools.
    caveAmbient *= (1.0 + padding * 0.8);

    // Ambient sky light is hemispheric: do not multiply it by the harsh
    // directional face shade, or every wall facing away from the sun turns
    // black.  Only the direct sun term gets the strong per-face shaping.
    float ambientFace = lerp(0.78, 1.0, skyExposure);
    float3 total = (ambientLit * ambientFace + directSun * faceShade) * input.ao +
                   fill * input.ao + caveAmbient * input.ao;

    // ---- Procedural point lights -----------------------------------------
    for (int i = 0; i < lightCount; ++i) {
        float3 toLight = lightPos[i].xyz - input.worldPos;
        float  dist    = length(toLight);
        float  radius  = max(lightPos[i].w, 0.001);
        float  atten   = saturate(1.0 - dist / radius);
        atten *= atten;

        float3 L   = toLight / max(dist, 0.001);
        float  ndl = saturate(dot(norm, L) * 0.78 + 0.22);
        float  flicker = 0.92 + 0.08 * sin(time * 7.0 + i * 2.1);

        total += lightColor[i].rgb * lightColor[i].a * atten * ndl * flicker * input.ao;
    }

    return float4(Finish(input.color * total, input.worldPos), 1.0);
}
)HLSL";

static const char* g_skyVsSource = R"HLSL(
struct VSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};
VSOut main(uint id : SV_VertexID) {
    // Fullscreen triangle.
    float2 uv = float2((id << 1) & 2, id & 2);
    VSOut output;
    output.uv  = uv;
    output.pos = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    return output;
}
)HLSL";

static const char* g_skyPsSource = R"HLSL(
cbuffer CBPerFrame : register(b0) {
    float4x4 viewProj;
    float4x4 invViewProj;
    float3   cameraPos;
    float    time;
    float3   sunDir;
    float    fogStart;
    float3   sunColor;
    float    fogEnd;
    float3   skyColor;
    float    ambientStrength;
    float3   groundColor;
    float    padding;
    float4   fogColor;
    float4   lightPos[20];
    float4   lightColor[20];
    int      lightCount;
    float3   padding2;
};
struct VSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

float3 ACESFilm(float3 x) {
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

float4 main(VSOut input) : SV_TARGET {
    float2 ndc = float2(input.uv.x * 2.0 - 1.0, 1.0 - input.uv.y * 2.0);
    float4 world = mul(float4(ndc, 1.0, 1.0), invViewProj);
    world.xyz /= world.w;
    float3 dir = normalize(world.xyz - cameraPos);

    float up = saturate(dir.y);
    float3 zenith  = float3(0.14, 0.35, 0.70);
    float3 horizon = float3(0.62, 0.78, 0.92);
    float3 col = lerp(zenith, horizon, pow(1.0 - up, 3.0));
    col = lerp(col, horizon * 0.94, saturate(-dir.y * 4.0));

    float sunDot = saturate(dot(dir, sunDir));
    col += sunColor * pow(sunDot, 900.0) * 3.2;  // sun disc
    col += sunColor * pow(sunDot, 18.0) * 0.22;  // tight glow
    col += sunColor * pow(sunDot, 4.0)  * 0.05;  // atmospheric haze

    return float4(ACESFilm(col * 0.95), 1.0);
}
)HLSL";

bool Renderer::Initialize(HWND hwnd, int width, int height) {
    m_width  = width;
    m_height = height;

    if (!CreateDeviceAndSwapChain(hwnd))  return false;
    if (!CreateRenderTargetAndDepth())    return false;
    if (!CompileShaders())                return false;
    if (!CreateConstantBuffer())          return false;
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
    HRESULT hr = D3DCompile(g_vsSource, strlen(g_vsSource), "VS", nullptr, nullptr,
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
    hr = D3DCompile(g_psSource, strlen(g_psSource), "PS", nullptr, nullptr,
                    "main", "ps_5_0", compileFlags, 0, &psBlob, &psErrors);
    if (FAILED(hr)) {
        if (psErrors)
            OutputDebugStringA((char*)psErrors->GetBufferPointer());
        return false;
    }

    hr = m_device->CreatePixelShader(psBlob->GetBufferPointer(),
                                     psBlob->GetBufferSize(), nullptr, &m_pixelShader);
    if (FAILED(hr)) return false;

    // Sky vertex / pixel shaders
    ComPtr<ID3DBlob> skyVsBlob, skyVsErrors;
    hr = D3DCompile(g_skyVsSource, strlen(g_skyVsSource), "SkyVS", nullptr, nullptr,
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
    hr = D3DCompile(g_skyPsSource, strlen(g_skyPsSource), "SkyPS", nullptr, nullptr,
                    "main", "ps_5_0", compileFlags, 0, &skyPsBlob, &skyPsErrors);
    if (FAILED(hr)) {
        if (skyPsErrors)
            OutputDebugStringA((char*)skyPsErrors->GetBufferPointer());
        return false;
    }
    hr = m_device->CreatePixelShader(skyPsBlob->GetBufferPointer(),
                                     skyPsBlob->GetBufferSize(), nullptr, &m_skyPixelShader);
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
    };

    HRESULT hr = m_device->CreateInputLayout(layout, 6,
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

void Renderer::BeginFrame(const Camera& camera, float dt) {
    m_time += dt;
    if (m_time > 10000.0f) m_time -= 10000.0f;

    float clearColor[4] = {m_fogColor.x, m_fogColor.y, m_fogColor.z, m_fogColor.w};
    m_context->ClearRenderTargetView(m_rtv.Get(), clearColor);
    m_context->ClearDepthStencilView(m_dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

    float aspect = static_cast<float>(m_width) / static_cast<float>(m_height);
    XMMATRIX view = camera.GetViewMatrix();
    XMMATRIX proj = camera.GetProjectionMatrix(aspect);
    XMMATRIX viewProj = view * proj;
    XMMATRIX invViewProj = XMMatrixInverse(nullptr, viewProj);

    XMFLOAT3 camPos  = camera.GetPosition();
    XMFLOAT3 forward = camera.GetForwardVector();
    XMFLOAT3 right   = camera.GetRightVector();
    XMFLOAT3 up      = camera.GetUpVector();

    // Sun low in the sky, slightly ahead and to the right of the spawn view.
    XMFLOAT3 sunDir = {0.44f, 0.72f, 0.38f};
    XMStoreFloat3(&sunDir, XMVector3Normalize(XMLoadFloat3(&sunDir)));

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
    cb.sunDir       = sunDir;
    cb.sunColor     = XMFLOAT3(1.28f, 1.06f, 0.82f);
    cb.skyColor     = XMFLOAT3(0.34f, 0.52f, 0.84f);
    cb.ambientStrength = 0.90f;
    cb.groundColor  = XMFLOAT3(0.22f, 0.20f, 0.17f);
    cb.padding      = m_underground ? 1.0f : 0.0f; // underground flag for fog

    if (m_underground) {
        // Close, cold fog gives long cave corridors and dungeon halls depth
        // and hides their far end in darkness.
        cb.fogStart = 10.0f;
        cb.fogEnd   = 55.0f;
        cb.fogColor = XMFLOAT4(0.015f, 0.025f, 0.040f, 1.0f);
    } else {
        cb.fogStart = m_fogStart;
        cb.fogEnd   = m_fogEnd;
        cb.fogColor = m_fogColor;
    }

    // In the open the handheld light is a subtle warm fill; underground it
    // becomes the player's main light source.  Without this boost, the new
    // deep cave networks would be almost unreadable.
    float torchRadius    = m_underground ? 15.0f : 12.0f;
    float torchIntensity = m_underground ? 0.80f : 0.55f;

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

    m_context->UpdateSubresource(m_constantBuffer.Get(), 0, nullptr, &cb, 0, 0);

    // Bind pipeline state
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context->VSSetConstantBuffers(0, 1, m_constantBuffer.GetAddressOf());
    m_context->PSSetConstantBuffers(0, 1, m_constantBuffer.GetAddressOf());

    // Sky first, then restore the terrain pipeline.
    DrawSky();
}

void Renderer::EndFrame() {
    m_swapChain->Present(1, 0);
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
