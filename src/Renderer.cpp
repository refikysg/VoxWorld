#include "Renderer.h"
#include <stdexcept>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxgi.lib")

using namespace DirectX;

// ---- Embedded shader source ----
static const char* g_vsSource = R"HLSL(
cbuffer CBPerFrame : register(b0) {
    float4x4 viewProj;
    float3   cameraPos;
    float    fogStart;
    float3   lightDir;
    float    fogEnd;
    float4   fogColor;
    float3   torchPos;
    float    torchRadius;
    float3   torchColor;
    float    padding;
};
struct VSInput {
    float3 pos      : POSITION;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
    float  ao       : TEXCOORD1;
    float  skylight : TEXCOORD2;
};
struct PSInput {
    float4 pos      : SV_POSITION;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
    float3 worldPos : TEXCOORD0;
    float  ao       : TEXCOORD1;
    float  skylight : TEXCOORD2;
};
PSInput main(VSInput input) {
    PSInput output;
    output.worldPos = input.pos;
    output.pos      = mul(float4(input.pos, 1.0), viewProj);
    output.normal   = input.normal;
    output.color    = input.color;
    output.ao       = input.ao;
    output.skylight = input.skylight;
    return output;
}
)HLSL";

static const char* g_psSource = R"HLSL(
cbuffer CBPerFrame : register(b0) {
    float4x4 viewProj;
    float3   cameraPos;
    float    fogStart;
    float3   lightDir;
    float    fogEnd;
    float4   fogColor;
    float3   torchPos;
    float    torchRadius;
    float3   torchColor;
    float    padding;
};
struct PSInput {
    float4 pos      : SV_POSITION;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
    float3 worldPos : TEXCOORD0;
    float  ao       : TEXCOORD1;
    float  skylight : TEXCOORD2;
};
float4 main(PSInput input) : SV_TARGET {
    float3 norm = normalize(input.normal);

    // Directional sunlight vector (pointing toward sun)
    float3 sunDir = normalize(-lightDir);
    float  ndotl  = max(dot(norm, sunDir), 0.0);

    // Veloren-style Atmospheric Lighting & Rayleigh Scattering
    // Warm golden sunlight
    float3 sunColor    = float3(1.22, 1.08, 0.88);
    // Cool atmospheric blue skylight (MU_SCATTER) for rich sky shadows
    float3 skyColor    = float3(0.28, 0.46, 0.76);
    // Warm earth bounce
    float3 groundColor = float3(0.18, 0.16, 0.12);

    // Veloren diffuse sky model (Rd from sky dome, Rr from ground bounce):
    float skyExposure = saturate(norm.y * 0.5 + 0.5);
    float3 ambientSky = lerp(groundColor, skyColor, skyExposure) * 0.52;

    // --- Minecraft-style skylight ---
    // skylight=1.0 → open sky, skylight~0 → deep cave
    // Non-linear falloff to match Minecraft's gamma-corrected lightmap
    float skylightFactor = pow(max(input.skylight, 0.0), 1.5);

    // Direct sun is fully blocked underground; dim ambient replaces it
    float3 directSun = sunColor * (ndotl * 1.15) * skylightFactor;

    // Sky ambient also dims underground (cave has only tiny residual)
    float3 ambientSky_lit = ambientSky * lerp(0.15, 1.0, skylightFactor);

    // Cube World & Veloren Directional Block Face Shading
    // Gives every block orientation distinct brightness for instant 3D volume & depth
    float faceShade = 1.0;
    if (norm.y > 0.5) {
        faceShade = 1.00; // Top face (+Y): fully lit by open sky
    } else if (norm.y < -0.5) {
        faceShade = 0.42; // Underside face (-Y): in deep shadow
    } else if (abs(norm.z) > 0.5) {
        faceShade = 0.85; // North / South faces
    } else {
        faceShade = 0.70; // East / West faces
    }

    // --- Player Torch / Handheld Point Light ---
    float3 toTorch = torchPos - input.worldPos;
    float distToTorch = length(toTorch);
    float torchAttenuation = saturate(1.0 - (distToTorch / torchRadius));
    torchAttenuation = torchAttenuation * torchAttenuation; // smooth quadratic falloff
    float torchNdotL = max(dot(norm, normalize(toTorch)), 0.15); // soft wrap lighting on voxels
    float3 torchLight = torchColor * torchAttenuation * torchNdotL * 2.2;

    // Total light combines direct sun + atmospheric sky + handheld torch, multiplied by face shading and vertex AO
    float3 totalLight = (ambientSky_lit + directSun) * (faceShade * input.ao) + torchLight;
    float3 lit = input.color * totalLight;

    // Distance fog with Veloren aerial perspective
    float dist      = length(input.worldPos - cameraPos);
    float fogFactor = saturate((dist - fogStart) / (fogEnd - fogStart));
    float3 final_c  = lerp(lit, fogColor.rgb, fogFactor);
    return float4(final_c, 1.0);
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
    };

    HRESULT hr = m_device->CreateInputLayout(layout, 5,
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

    D3D11_DEPTH_STENCIL_DESC dsd{};
    dsd.DepthEnable    = TRUE;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dsd.DepthFunc      = D3D11_COMPARISON_LESS;
    m_device->CreateDepthStencilState(&dsd, &m_depthStencilState);
    m_context->OMSetDepthStencilState(m_depthStencilState.Get(), 0);
}

void Renderer::BeginFrame(const Camera& camera) {
    float clearColor[4] = {m_fogColor.x, m_fogColor.y, m_fogColor.z, m_fogColor.w};
    m_context->ClearRenderTargetView(m_rtv.Get(), clearColor);
    m_context->ClearDepthStencilView(m_dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

    // Update constant buffer
    float aspect = static_cast<float>(m_width) / static_cast<float>(m_height);
    XMMATRIX view = camera.GetViewMatrix();
    XMMATRIX proj = camera.GetProjectionMatrix(aspect);

    XMFLOAT3 camPos = camera.GetPosition();
    XMFLOAT3 forward = camera.GetForwardVector();
    XMFLOAT3 right   = camera.GetRightVector();
    XMFLOAT3 up      = camera.GetUpVector();

    // Position torch light slightly offset from camera (held in right hand, slightly forward and down)
    XMFLOAT3 torchPos = {
        camPos.x + forward.x * 0.5f + right.x * 0.3f - up.x * 0.2f,
        camPos.y + forward.y * 0.5f + right.y * 0.3f - up.y * 0.2f,
        camPos.z + forward.z * 0.5f + right.z * 0.3f - up.z * 0.2f
    };

    CBPerFrame cb{};
    cb.viewProj    = XMMatrixTranspose(view * proj);
    cb.cameraPos   = camPos;
    cb.fogStart    = m_fogStart;
    cb.lightDir    = XMFLOAT3(-0.45f, -0.70f, -0.55f);
    cb.fogEnd      = m_fogEnd;
    cb.fogColor    = m_fogColor;
    cb.torchPos    = torchPos;
    cb.torchRadius = 24.0f;                             // Warm handheld torch illumination radius (voxels)
    cb.torchColor  = XMFLOAT3(1.00f, 0.65f, 0.30f);     // Vibrant warm orange flame torch light
    cb.padding     = 0.0f;

    m_context->UpdateSubresource(m_constantBuffer.Get(), 0, nullptr, &cb, 0, 0);

    // Bind pipeline state
    m_context->IASetInputLayout(m_inputLayout.Get());
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
    m_context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
    m_context->VSSetConstantBuffers(0, 1, m_constantBuffer.GetAddressOf());
    m_context->PSSetConstantBuffers(0, 1, m_constantBuffer.GetAddressOf());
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
