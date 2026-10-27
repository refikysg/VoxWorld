#pragma once

// Console overlay: renders the in-game command console into a GDI bitmap and
// uploads it as a dynamic D3D11 texture.  The renderer draws that texture as a
// blended screen-space quad.
//
// GDI is used deliberately: the project has no font asset, and a system font
// gives crisp hinting for free.  The bitmap is opaque RGB; the overlay applies
// one uniform alpha to the whole panel after the text is drawn.

#include <d3d11.h>
#include <wrl/client.h>
#include <memory>
#include <string>
#include <vector>

class ConsoleOverlay {
public:
    ConsoleOverlay();
    ~ConsoleOverlay();

    ConsoleOverlay(const ConsoleOverlay&) = delete;
    ConsoleOverlay& operator=(const ConsoleOverlay&) = delete;

    bool Initialize(ID3D11Device* device, ID3D11DeviceContext* context);
    void Shutdown();

    // Redraws the panel and uploads it.  Returns false if the texture could
    // not be created/updated (rendering is simply skipped).
    bool Update(int screenWidth, int screenHeight,
                const std::vector<std::wstring>& lines,
                const std::wstring& input);

    ID3D11ShaderResourceView* GetTexture() const { return m_srv.Get(); }

    void GetPanelRect(int& left, int& top, int& right, int& bottom) const {
        left = m_left;
        top = m_top;
        right = m_right;
        bottom = m_bottom;
    }

private:
    struct Impl;

    bool EnsureSize(int width, int height);

    ID3D11Device*        m_device = nullptr;
    ID3D11DeviceContext* m_context = nullptr;

    Microsoft::WRL::ComPtr<ID3D11Texture2D>          m_texture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_srv;

    std::unique_ptr<Impl> m_impl;

    int m_width = 0;
    int m_height = 0;
    int m_left = 0;
    int m_top = 0;
    int m_right = 0;
    int m_bottom = 0;
};
