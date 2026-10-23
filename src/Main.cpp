#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <Windows.h>
#include <hidusage.h>
#include <chrono>
#include <cstdio>
#include <string>
#include <sstream>

#include "Renderer.h"
#include "Camera.h"
#include "WorldManager.h"

// Globals
static Camera*       g_camera       = nullptr;
static Renderer*     g_renderer     = nullptr;
static WorldManager* g_worldManager = nullptr;
static bool          g_running      = true;
static bool          g_focused      = true;

static constexpr int WINDOW_WIDTH  = 1600;
static constexpr int WINDOW_HEIGHT = 900;

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_DESTROY:
        PostQuitMessage(0);
        g_running = false;
        return 0;

    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            PostQuitMessage(0);
            g_running = false;
            return 0;
        }
        if (g_camera) g_camera->SetKeyState(static_cast<int>(wParam), true);
        return 0;

    case WM_KEYUP:
        if (g_camera) g_camera->SetKeyState(static_cast<int>(wParam), false);
        return 0;

    case WM_INPUT: {
        UINT size = 0;
        GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT,
                        nullptr, &size, sizeof(RAWINPUTHEADER));
        if (size == 0) return 0;

        std::vector<BYTE> buf(size);
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT,
                            buf.data(), &size, sizeof(RAWINPUTHEADER)) != size)
            return 0;

        auto* raw = reinterpret_cast<RAWINPUT*>(buf.data());
        if (raw->header.dwType == RIM_TYPEMOUSE && g_camera && g_focused) {
            g_camera->AddMouseDelta(raw->data.mouse.lLastX, raw->data.mouse.lLastY);
        }
        return 0;
    }

    case WM_ACTIVATE:
        g_focused = (LOWORD(wParam) != WA_INACTIVE);
        return 0;

    case WM_SIZE:
        if (g_renderer && wParam != SIZE_MINIMIZED) {
            int w = LOWORD(lParam);
            int h = HIWORD(lParam);
            if (w > 0 && h > 0)
                g_renderer->Resize(w, h);
        }
        return 0;
    }

    return DefWindowProc(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR lpCmdLine, int nCmdShow) {
    // Register window class
    WNDCLASSEX wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"VoxWorldClass";
    RegisterClassEx(&wc);

    // Adjust window rect for client area
    RECT rc = {0, 0, WINDOW_WIDTH, WINDOW_HEIGHT};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowEx(
        0, L"VoxWorldClass", L"VoxWorld - Infinite Voxel Terrain",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        nullptr, nullptr, hInstance, nullptr);

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    // Register raw input for mouse
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = HID_USAGE_PAGE_GENERIC;
    rid.usUsage     = HID_USAGE_GENERIC_MOUSE;
    rid.dwFlags     = 0;
    rid.hwndTarget  = hwnd;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));

    // Hide and confine cursor
    ShowCursor(FALSE);
    RECT clipRect;
    GetClientRect(hwnd, &clipRect);
    POINT topLeft = {clipRect.left, clipRect.top};
    POINT botRight = {clipRect.right, clipRect.bottom};
    ClientToScreen(hwnd, &topLeft);
    ClientToScreen(hwnd, &botRight);
    clipRect = {topLeft.x, topLeft.y, botRight.x, botRight.y};
    ClipCursor(&clipRect);

    // Initialize systems
    Camera camera;
    g_camera = &camera;

    // Optional development spawn override:
    //   VoxWorld.exe --pos=x,y,z --look=yawDegrees,pitchDegrees
    if (lpCmdLine) {
        if (const wchar_t* posArg = wcsstr(lpCmdLine, L"--pos=")) {
            float x, y, z;
            if (swscanf_s(posArg + 6, L"%f,%f,%f", &x, &y, &z) == 3)
                camera.SetPosition({x, y, z});
        }
        if (const wchar_t* lookArg = wcsstr(lpCmdLine, L"--look=")) {
            float yawDeg, pitchDeg;
            if (swscanf_s(lookArg + 7, L"%f,%f", &yawDeg, &pitchDeg) == 2)
                camera.SetOrientation(DirectX::XMConvertToRadians(yawDeg),
                                      DirectX::XMConvertToRadians(pitchDeg));
        }
    }

    Renderer renderer;
    g_renderer = &renderer;
    if (!renderer.Initialize(hwnd, WINDOW_WIDTH, WINDOW_HEIGHT)) {
        MessageBox(hwnd, L"Failed to initialize DirectX 11.", L"Error", MB_OK);
        return 1;
    }

    WorldManager worldManager(renderer, 14);
    g_worldManager = &worldManager;

    // Distant fog: reaches 100% opacity at 200 units, well before the 224-unit chunk boundary (14 chunks * 16 blocks)
    // This makes newly loading chunks completely invisible as they pop into existence
    renderer.SetFog(100.0f, 200.0f, DirectX::XMFLOAT4(0.66f, 0.80f, 0.93f, 1.0f));

    // Timing
    auto lastTime = std::chrono::high_resolution_clock::now();
    float fpsTimer = 0.0f;
    int   frameCount = 0;

    // Main loop
    MSG msg{};
    while (g_running) {
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                g_running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        if (!g_running) break;

        // Delta time
        auto now = std::chrono::high_resolution_clock::now();
        float dt = std::chrono::duration<float>(now - lastTime).count();
        lastTime = now;
        dt = (std::min)(dt, 0.1f); // clamp to avoid spiral of death

        // Re-center cursor
        if (g_focused) {
            RECT cr;
            GetClientRect(hwnd, &cr);
            POINT center = {(cr.right - cr.left) / 2, (cr.bottom - cr.top) / 2};
            ClientToScreen(hwnd, &center);
            SetCursorPos(center.x, center.y);
        }

        // Update
        camera.Update(dt);
        worldManager.Update(camera);

        // Render
        renderer.BeginFrame(camera, dt);
        worldManager.Render(renderer);
        renderer.EndFrame();

        // FPS counter
        frameCount++;
        fpsTimer += dt;
        if (fpsTimer >= 1.0f) {
            std::wstringstream ss;
            ss << L"VoxWorld | FPS: " << frameCount
               << L" | Chunks: " << worldManager.GetLoadedChunkCount()
               << L" | Pending: " << worldManager.GetPendingCount();
            SetWindowText(hwnd, ss.str().c_str());
            frameCount = 0;
            fpsTimer -= 1.0f;
        }
    }

    // Cleanup
    g_worldManager = nullptr;
    g_camera       = nullptr;
    g_renderer     = nullptr;

    renderer.Shutdown();
    ClipCursor(nullptr);
    ShowCursor(TRUE);

    return 0;
}
