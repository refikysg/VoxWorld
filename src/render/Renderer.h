#pragma once

#include <d3d11.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <vector>
#include <cstdint>
#include <string>
#include <algorithm>

#include "Camera.h"
#include "ConsoleOverlay.h"

using Microsoft::WRL::ComPtr;

struct Vertex {
    DirectX::XMFLOAT3 position;
    DirectX::XMFLOAT3 normal;
    DirectX::XMFLOAT3 color;
    float             ao;         // baked ambient occlusion (1 = open, 0 = crease)
    float             lightSky;   // skylight 0..1 (level / 15)
    float             lightBlock; // block light 0..1 (level / 15)
    float             material;   // -1 = foliage, 0 = terrain, 3 = cloud
    float             texId;      // slice in the procedural block-texture array
    DirectX::XMFLOAT2 uv;         // 0..1 block texture coordinates
};

struct alignas(16) CBPerFrame {
    DirectX::XMMATRIX viewProj;
    DirectX::XMMATRIX invViewProj;
    DirectX::XMFLOAT3 cameraPos;
    float             time;
    DirectX::XMFLOAT3 sunDir;
    float             fogStart;
    DirectX::XMFLOAT3 sunColor;
    float             fogEnd;
    DirectX::XMFLOAT3 skyColor;
    float             padding;
    DirectX::XMFLOAT4 fogColor;
    // x = night factor, y = time of day, z = twilight, w = skylight scale
    // (the time-of-day multiplier applied to the sky-light channel).
    DirectX::XMFLOAT4 padding2;
    // xyz = block-light colour of the active preset.
    DirectX::XMFLOAT4 padding3;
    // ---- Art preset (see Presets.h) -------------------------------------
    // x = exposure, y = saturation, z = contrast, w = AO strength
    DirectX::XMFLOAT4 grade;
    // x = sky-light exponent, y = block-light exponent,
    // z = sky-light colour weight, w = block-light intensity
    DirectX::XMFLOAT4 lightShader;
    // x = grass-shade lift, y = unused, z = unused, w = unused
    DirectX::XMFLOAT4 surface;
    // x = cloud light response, y = flat-colour switch, z = unused,
    // w = unused
    DirectX::XMFLOAT4 extra;
};

struct ChunkGPUData {
    ComPtr<ID3D11Buffer> vertexBuffer;
    ComPtr<ID3D11Buffer> indexBuffer;
    uint32_t             indexCount = 0;
};

class Renderer {
public:
    bool Initialize(HWND hwnd, int width, int height);
    void Shutdown();

    void BeginFrame(const Camera& camera, float dt);
    void DrawOverlay();
    // In-game command console.  Called only while the console is open.
    void DrawConsole(const std::vector<std::wstring>& lines,
                     const std::wstring& input);
    void EndFrame();

    ChunkGPUData CreateChunkBuffers(const std::vector<Vertex>& vertices,
                                    const std::vector<uint32_t>& indices);
    void DrawChunk(const ChunkGPUData& data);
    void DrawClouds();

    // ---- Voxel foliage ---------------------------------------------------
    // MagicaVoxel models are uploaded once and drawn at every placement the
    // world generator reports, so streaming chunks never has to re-mesh them.
    void InitFoliage();
    void SetFoliageBatches(std::vector<ChunkGPUData> nearBatches,
                           std::vector<ChunkGPUData> farBatches) {
        m_foliageNear = std::move(nearBatches);
        m_foliageFar  = std::move(farBatches);
    }
    void DrawFoliage();

    // Development helper: read the current back buffer into a 24-bit BMP.
    // Used by --shot for deterministic screenshots without desktop capture.
    bool SaveScreenshot(const std::wstring& path);

    void SetUnderground(bool underground) { m_underground = underground; }
    bool IsUnderground() const { return m_underground; }

    // Time of day in hours [0,24).  The cycle is deliberately slow so the
    // world does not strobe between sunset and night while exploring.
    void  SetTimeOfDay(float hours);
    float GetTimeOfDay() const { return m_timeOfDay; }
    void  SetDayLength(float seconds) { m_dayLength = (std::max)(seconds, 30.0f); }
    // Uncap by default: Present(0, 0) rather than a vsync-locked Present(1, 0).
    void  SetVSync(bool enabled) { m_vsync = enabled; }

    DirectX::XMMATRIX GetViewProjection() const {
        return DirectX::XMLoadFloat4x4(&m_viewProj);
    }
    DirectX::XMFLOAT3 GetCameraPosition() const { return m_cameraPos; }
    DirectX::XMFLOAT3 GetCameraForward() const { return m_cameraForward; }

    int GetWidth()  const { return m_width; }
    int GetHeight() const { return m_height; }
    void Resize(int width, int height);

    // Fog is procedurally matched to the sky horizon every frame, so only the
    // distances are authored here; the colour follows the time of day.
    void SetFog(float start, float end) {
        m_fogStart = start;
        m_fogEnd   = end;
    }

private:
    bool CreateDeviceAndSwapChain(HWND hwnd);
    bool CreateRenderTargetAndDepth();
    bool CompileShaders();
    bool CreateInputLayout(ID3DBlob* vsBlob);
    bool CreateUiResources();
    bool CreateConstantBuffer();
    bool CreateTextureAtlas();
    bool BuildCloudMesh();
    void SetupRasterizer();
    void DrawSky();

    int m_width  = 0;
    int m_height = 0;
    float m_time = 0.0f;
    DirectX::XMFLOAT4X4 m_viewProj{};
    DirectX::XMFLOAT3 m_cameraPos{};
    DirectX::XMFLOAT3 m_cameraForward{};
    float m_timeOfDay = 9.0f;      // start mid-morning
    float m_dayLength = 600.0f;    // 10 real minutes per in-game day
    bool  m_vsync = false;         // presentation is uncapped unless requested

    ComPtr<ID3D11Device>           m_device;
    ComPtr<ID3D11DeviceContext>    m_context;
    ComPtr<IDXGISwapChain>         m_swapChain;
    ComPtr<ID3D11RenderTargetView> m_rtv;
    ComPtr<ID3D11DepthStencilView> m_dsv;
    ComPtr<ID3D11Texture2D>        m_depthBuffer;

    ComPtr<ID3D11VertexShader>     m_vertexShader;
    ComPtr<ID3D11PixelShader>      m_pixelShader;
    ComPtr<ID3D11VertexShader>     m_skyVertexShader;
    ComPtr<ID3D11PixelShader>      m_skyPixelShader;
    ComPtr<ID3D11PixelShader>      m_crosshairPixelShader;
    ComPtr<ID3D11InputLayout>      m_inputLayout;
    ComPtr<ID3D11Buffer>           m_constantBuffer;
    ComPtr<ID3D11ShaderResourceView> m_textureAtlas;
    ComPtr<ID3D11SamplerState>     m_textureSampler;
    ComPtr<ID3D11RasterizerState>  m_rasterizerState;
    ComPtr<ID3D11RasterizerState>  m_skyRasterizerState;
    ComPtr<ID3D11DepthStencilState> m_depthStencilState;
    ComPtr<ID3D11DepthStencilState> m_skyDepthStencilState;

    // Console overlay pipeline: one screen-space textured quad, alpha blended.
    ComPtr<ID3D11VertexShader>  m_uiVertexShader;
    ComPtr<ID3D11PixelShader>   m_uiPixelShader;
    ComPtr<ID3D11InputLayout>   m_uiInputLayout;
    ComPtr<ID3D11Buffer>        m_uiVertexBuffer;
    ComPtr<ID3D11BlendState>    m_alphaBlendState;
    ComPtr<ID3D11SamplerState>  m_uiSampler;
    ConsoleOverlay              m_consoleOverlay;

    CBPerFrame    m_cb{};
    ChunkGPUData  m_cloudMesh;

    // Voxel foliage: world-space model batches in two detail levels.
    // WorldManager uploads both once per chunk and only swaps which list is
    // drawn, so moving the camera never triggers remeshing.
    std::vector<ChunkGPUData> m_foliageNear;
    std::vector<ChunkGPUData> m_foliageFar;

    bool  m_underground = false;
    float m_fogStart = 100.0f;
    float m_fogEnd   = 200.0f;
};
