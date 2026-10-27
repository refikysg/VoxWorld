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

using Microsoft::WRL::ComPtr;

constexpr int MAX_POINT_LIGHTS = 20;

struct Vertex {
    DirectX::XMFLOAT3 position;
    DirectX::XMFLOAT3 normal;
    DirectX::XMFLOAT3 color;
    float             ao;
    float             skylight; // 0 = deep underground, 1 = open sky
    float             material; // 0 = solid, 1 = water, 2 = emissive
    float             texId;    // slice in the procedural block-texture array
    DirectX::XMFLOAT2 uv;       // 0..1 block texture coordinates
};

// A procedural light source placed by the world generator (glowing crystal,
// lava pool, dungeon sconce...).  Chunks expose the ones they contain and the
// WorldManager forwards the nearest ones to the renderer every frame.
struct VoxelLight {
    DirectX::XMFLOAT3 position = {0.0f, 0.0f, 0.0f};
    float             radius   = 10.0f;
    DirectX::XMFLOAT3 color    = {1.0f, 1.0f, 1.0f};
    float             intensity = 1.0f;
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
    float             ambientStrength;
    DirectX::XMFLOAT3 groundColor;
    float             padding;
    DirectX::XMFLOAT4 fogColor;
    DirectX::XMFLOAT4 lightPos[MAX_POINT_LIGHTS];   // xyz = position, w = radius
    DirectX::XMFLOAT4 lightColor[MAX_POINT_LIGHTS]; // rgb = color, w = intensity
    int               lightCount;
    DirectX::XMFLOAT3 padding2;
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

    void SetPointLights(const std::vector<VoxelLight>& lights) { m_pointLights = lights; }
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

    void SetFog(float start, float end, DirectX::XMFLOAT4 color = {0.66f, 0.80f, 0.93f, 1.0f}) {
        m_fogStart = start;
        m_fogEnd   = end;
        m_fogColor = color;
    }

private:
    bool CreateDeviceAndSwapChain(HWND hwnd);
    bool CreateRenderTargetAndDepth();
    bool CompileShaders();
    bool CreateInputLayout(ID3DBlob* vsBlob);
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

    std::vector<VoxelLight> m_pointLights;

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
    DirectX::XMFLOAT4 m_fogColor = {0.66f, 0.80f, 0.93f, 1.0f};
};
