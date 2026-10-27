#define NOMINMAX
#include "ConsoleOverlay.h"

#include <Windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

using Microsoft::WRL::ComPtr;

namespace {

constexpr COLORREF kBackground = RGB(12, 15, 22);
constexpr COLORREF kBorder     = RGB(70, 82, 96);
constexpr COLORREF kTitle      = RGB(120, 200, 255);
constexpr COLORREF kHint       = RGB(120, 132, 148);
constexpr COLORREF kText       = RGB(214, 221, 231);
constexpr COLORREF kEcho       = RGB(255, 208, 120);
constexpr COLORREF kError      = RGB(255, 112, 112);
constexpr COLORREF kInput      = RGB(255, 255, 255);
constexpr COLORREF kSeparator  = RGB(52, 62, 76);

constexpr int kMargin    = 24;
constexpr int kPadding   = 12;
constexpr int kLineH     = 19;
constexpr int kTitleH    = 24;
constexpr int kInputH    = 24;
constexpr int kPanelMaxW = 1180;
constexpr int kPanelMaxH = 560;

constexpr uint32_t Rgb(COLORREF c) {
    return (static_cast<uint32_t>(GetRValue(c)) << 16) |
           (static_cast<uint32_t>(GetGValue(c)) << 8) |
            static_cast<uint32_t>(GetBValue(c));
}

} // namespace

struct ConsoleOverlay::Impl {
    HDC      dc = nullptr;
    HBITMAP  bitmap = nullptr;
    HGDIOBJ  previousBitmap = nullptr;
    HFONT    font = nullptr;
    uint32_t* pixels = nullptr;
};

ConsoleOverlay::ConsoleOverlay() = default;

ConsoleOverlay::~ConsoleOverlay() {
    Shutdown();
}

bool ConsoleOverlay::Initialize(ID3D11Device* device, ID3D11DeviceContext* context) {
    m_device = device;
    m_context = context;

    m_impl = std::make_unique<Impl>();
    m_impl->dc = CreateCompatibleDC(nullptr);
    if (!m_impl->dc) return false;

    m_impl->font = CreateFontW(
        -17, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    if (!m_impl->font)
        m_impl->font = static_cast<HFONT>(GetStockObject(SYSTEM_FIXED_FONT));

    SelectObject(m_impl->dc, m_impl->font);
    SetBkMode(m_impl->dc, TRANSPARENT);
    SetTextAlign(m_impl->dc, TA_LEFT | TA_TOP);

    return true;
}

void ConsoleOverlay::Shutdown() {
    if (m_impl) {
        if (m_impl->dc) {
            if (m_impl->bitmap) {
                SelectObject(m_impl->dc, m_impl->previousBitmap);
                DeleteObject(m_impl->bitmap);
            }
            DeleteDC(m_impl->dc);
        }
        if (m_impl->font &&
            m_impl->font != static_cast<HFONT>(GetStockObject(SYSTEM_FIXED_FONT)))
            DeleteObject(m_impl->font);

        m_impl->dc = nullptr;
        m_impl->bitmap = nullptr;
        m_impl->previousBitmap = nullptr;
        m_impl->font = nullptr;
        m_impl->pixels = nullptr;
        m_impl.reset();
    }

    m_texture.Reset();
    m_srv.Reset();
    m_width = m_height = 0;
}

bool ConsoleOverlay::EnsureSize(int width, int height) {
    if (width <= 0 || height <= 0) return false;
    if (width == m_width && height == m_height && m_texture) return true;

    m_texture.Reset();
    m_srv.Reset();

    if (m_impl->bitmap) {
        SelectObject(m_impl->dc, m_impl->previousBitmap);
        DeleteObject(m_impl->bitmap);
        m_impl->bitmap = nullptr;
        m_impl->previousBitmap = nullptr;
        m_impl->pixels = nullptr;
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = width;
    bmi.bmiHeader.biHeight      = -height;   // top-down rows
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    m_impl->bitmap = CreateDIBSection(m_impl->dc, &bmi, DIB_RGB_COLORS,
                                      &bits, nullptr, 0);
    if (!m_impl->bitmap || !bits) return false;

    m_impl->previousBitmap = SelectObject(m_impl->dc, m_impl->bitmap);
    m_impl->pixels = static_cast<uint32_t*>(bits);

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width              = static_cast<UINT>(width);
    desc.Height             = static_cast<UINT>(height);
    desc.MipLevels          = 1;
    desc.ArraySize          = 1;
    desc.Format             = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count   = 1;
    desc.Usage              = D3D11_USAGE_DYNAMIC;
    desc.BindFlags          = D3D11_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags     = D3D11_CPU_ACCESS_WRITE;

    if (FAILED(m_device->CreateTexture2D(&desc, nullptr, &m_texture)))
        return false;
    if (FAILED(m_device->CreateShaderResourceView(m_texture.Get(), nullptr, &m_srv)))
        return false;

    m_width = width;
    m_height = height;
    return true;
}

bool ConsoleOverlay::Update(int screenWidth, int screenHeight,
                            const std::vector<std::wstring>& lines,
                            const std::wstring& input) {
    if (!m_impl || !m_impl->dc) return false;

    int width = (std::min)(screenWidth - 2 * kMargin, kPanelMaxW);
    int height = (std::min)(static_cast<int>(screenHeight * 0.52f), kPanelMaxH);
    if (width < 240) width = (std::max)(160, screenWidth - 2 * kMargin);
    if (height < 140) height = 140;
    if (width <= 0 || height <= 0) return false;

    m_left   = kMargin;
    m_bottom = screenHeight - kMargin;
    m_top    = m_bottom - height;
    m_right  = m_left + width;

    if (!EnsureSize(width, height)) return false;

    // ---- Panel background ------------------------------------------------
    const uint32_t background = 0xFF000000u | Rgb(kBackground);
    const uint32_t border     = 0xFF000000u | Rgb(kBorder);
    for (int i = 0; i < width * height; ++i)
        m_impl->pixels[i] = background;

    for (int x = 0; x < width; ++x) {
        m_impl->pixels[x] = border;
        m_impl->pixels[(height - 1) * width + x] = border;
    }
    for (int y = 0; y < height; ++y) {
        m_impl->pixels[y * width] = border;
        m_impl->pixels[y * width + width - 1] = border;
    }

    // ---- Text ------------------------------------------------------------
    auto drawText = [&](int x, int y, int w, int h,
                        const std::wstring& text, COLORREF color,
                        UINT format = DT_LEFT | DT_SINGLELINE | DT_VCENTER) {
        SetTextColor(m_impl->dc, color);
        RECT rect{x, y, x + w, y + h};
        DrawTextW(m_impl->dc, text.c_str(), -1, &rect,
                  format | DT_END_ELLIPSIS | DT_NOPREFIX);
    };

    const int contentLeft = kPadding;
    const int contentW = width - 2 * kPadding;

    drawText(contentLeft, kPadding, contentW, kTitleH,
             L"VoxWorld console", kTitle);
    drawText(contentLeft, kPadding, contentW, kTitleH,
             L"F1 / Esc to close", kHint,
             DT_RIGHT | DT_SINGLELINE | DT_VCENTER);

    const int logTop = kPadding + kTitleH + 4;
    const int inputTop = height - kPadding - kInputH;

    const int maxLines = (inputTop - logTop - 6) / kLineH;
    const int first = static_cast<int>(lines.size()) > maxLines
                    ? static_cast<int>(lines.size()) - maxLines : 0;
    for (int i = first; i < static_cast<int>(lines.size()); ++i) {
        const std::wstring& line = lines[static_cast<size_t>(i)];
        COLORREF color = kText;
        if (!line.empty()) {
            if (line[0] == L'!') color = kError;
            else if (line[0] == L'>') color = kEcho;
        }
        drawText(contentLeft, logTop + (i - first) * kLineH, contentW, kLineH,
                 line, color);
    }

    // Separator above the input line.
    if (inputTop - 4 >= 0) {
        const uint32_t separator = 0xFF000000u | Rgb(kSeparator);
        for (int x = kPadding; x < width - kPadding; ++x)
            m_impl->pixels[(inputTop - 4) * width + x] = separator;
    }

    const std::wstring prompt = L"> " + input + L"_";
    drawText(contentLeft, inputTop, contentW, kInputH, prompt, kInput);

    GdiFlush();

    // GDI leaves the alpha byte untouched (usually 0) when it draws text, so
    // the whole panel gets one uniform alpha after the text is complete.  The
    // console is translucent like a HUD panel, not a window: 220 / 255.
    for (int i = 0; i < width * height; ++i)
        m_impl->pixels[i] = (m_impl->pixels[i] & 0x00FFFFFFu) | 0xDC000000u;

    // A mapped resource must not be bound as a shader input.
    ID3D11ShaderResourceView* nullView = nullptr;
    m_context->PSSetShaderResources(0, 1, &nullView);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(m_context->Map(m_texture.Get(), 0, D3D11_MAP_WRITE_DISCARD,
                              0, &mapped)))
        return false;

    for (int y = 0; y < height; ++y) {
        std::memcpy(static_cast<uint8_t*>(mapped.pData) + y * mapped.RowPitch,
                    reinterpret_cast<uint8_t*>(m_impl->pixels) + y * width * 4,
                    static_cast<size_t>(width) * 4);
    }

    m_context->Unmap(m_texture.Get(), 0);
    return true;
}
