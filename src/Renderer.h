#pragma once

#include <d3d11.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <vector>
#include <cstdint>
#include <string>

#include "Camera.h"

using Microsoft::WRL::ComPtr;

struct Vertex {
    DirectX::XMFLOAT3 position;
    DirectX::XMFLOAT3 normal;
    DirectX::XMFLOAT3 color;
    float             ao;
    float             skylight; // Minecraft skylight level (0.0 underground/in cave to 1.0 open sky)
};

struct alignas(16) CBPerFrame {
    DirectX::XMMATRIX viewProj;
    DirectX::XMFLOAT3 cameraPos;
    float             fogStart;
    DirectX::XMFLOAT3 lightDir;
    float             fogEnd;
    DirectX::XMFLOAT4 fogColor;
    DirectX::XMFLOAT3 torchPos;
    float             torchRadius;
    DirectX::XMFLOAT3 torchColor;
    float             padding;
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

    void BeginFrame(const Camera& camera);
    void EndFrame();

    ChunkGPUData CreateChunkBuffers(const std::vector<Vertex>& vertices,
                                    const std::vector<uint32_t>& indices);
    void DrawChunk(const ChunkGPUData& data);

    int GetWidth()  const { return m_width; }
    int GetHeight() const { return m_height; }
    void Resize(int width, int height);

    void SetFog(float start, float end, DirectX::XMFLOAT4 color = {0.55f, 0.78f, 0.95f, 1.0f}) {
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
    void SetupRasterizer();

    int m_width  = 0;
    int m_height = 0;

    ComPtr<ID3D11Device>           m_device;
    ComPtr<ID3D11DeviceContext>    m_context;
    ComPtr<IDXGISwapChain>         m_swapChain;
    ComPtr<ID3D11RenderTargetView> m_rtv;
    ComPtr<ID3D11DepthStencilView> m_dsv;
    ComPtr<ID3D11Texture2D>        m_depthBuffer;

    ComPtr<ID3D11VertexShader>     m_vertexShader;
    ComPtr<ID3D11PixelShader>      m_pixelShader;
    ComPtr<ID3D11InputLayout>      m_inputLayout;
    ComPtr<ID3D11Buffer>           m_constantBuffer;
    ComPtr<ID3D11RasterizerState>  m_rasterizerState;
    ComPtr<ID3D11DepthStencilState> m_depthStencilState;

    float             m_fogStart = 100.0f;
    float             m_fogEnd   = 200.0f;
    DirectX::XMFLOAT4 m_fogColor = {0.55f, 0.78f, 0.95f, 1.0f};
};
