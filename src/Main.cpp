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
#include <fstream>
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
<<<<<<< HEAD
static bool          g_freezeCamera = false;
static bool          g_headless     = false;
static bool          g_captureInput = true;
static bool          g_cursorCaptured = false;
static bool          g_allowCapture = false;  // first click opts into mouse-look

static HWND          g_hwnd         = nullptr;
static bool          g_consoleOpen  = false;
static std::wstring  g_consoleInput;
static bool          g_tourAuto     = false;
static int           g_tourIndex    = 0;
static float         g_tourTimer    = 0.0f;
static bool          g_saveShot     = false;

struct TourStop {
    const wchar_t* name;
    float x, y, z;
    float yaw, pitch;
    float hour;
};

// Curated locations for the in-game QA tour.  F6 cycles these, F8 captures
// the whole list automatically.
static const TourStop kTourStops[] = {
    {L"forest",     0.0f,   80.0f,   40.0f, 180.0f,  25.0f, 10.0f},
    {L"autumn",  -1021.0f, 117.0f, -931.0f, 200.0f,  20.0f, 15.0f},
    {L"lake",     121.0f,   86.0f, -134.0f, 180.0f,  30.0f, 10.0f},
    {L"cave",      30.0f,   39.5f,  -75.0f, 270.0f,  -5.0f, 12.0f},
    {L"dungeon",   11.5f,   33.0f, -280.0f,  90.0f,  -4.0f, 10.0f},
    {L"corridor",  26.0f,   32.5f, -280.0f,  90.0f,   0.0f, 10.0f},
    {L"sunset",     0.0f,   80.0f,   40.0f, 180.0f,  10.0f, 17.8f},
    {L"night",      0.0f,   80.0f,   40.0f, 180.0f,  10.0f, 22.0f},
};
static constexpr int kTourStopCount =
    static_cast<int>(sizeof(kTourStops) / sizeof(kTourStops[0]));

static void UpdateConsoleTitle() {
    if (!g_hwnd) return;
    if (!g_consoleOpen) {
        SetWindowTextW(g_hwnd, L"VoxWorld");
        return;
    }
    std::wstring title = L"VoxWorld | /tp ";
    title += g_consoleInput;
    SetWindowTextW(g_hwnd, title.c_str());
}

static void ApplyTourStop(int index) {
    if (!g_camera || !g_renderer) return;
    index = ((index % kTourStopCount) + kTourStopCount) % kTourStopCount;
    g_tourIndex = index;
    const TourStop& s = kTourStops[index];
    g_camera->SetPosition({s.x, s.y, s.z});
    g_camera->SetOrientation(DirectX::XMConvertToRadians(s.yaw),
                             DirectX::XMConvertToRadians(s.pitch));
    g_renderer->SetTimeOfDay(s.hour);
    g_freezeCamera = true;
}

static void ParseTeleportConsole() {
    std::wstring text = g_consoleInput;
    size_t tp = text.find(L"/tp");
    if (tp != std::wstring::npos) text = text.substr(tp + 3);
    for (wchar_t& c : text) if (c == L',') c = L' ';
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (swscanf_s(text.c_str(), L"%f %f %f", &x, &y, &z) == 3 && g_camera) {
        g_camera->SetPosition({x, y, z});
        g_freezeCamera = true;
    }
    g_consoleOpen = false;
    g_consoleInput.clear();
    UpdateConsoleTitle();
}
=======
>>>>>>> parent of be36049 (Veloren-inspired cave biomes, forests, and dungeon overhaul)

static constexpr int WINDOW_WIDTH  = 1600;
static constexpr int WINDOW_HEIGHT = 900;

// The old build hid and clipped the cursor once at startup and never released
// it, so Alt-Tab still left the desktop cursor trapped on the game.  Capture
// is now directly tied to window focus and is released on every deactivation.
static void SetCursorCapture(bool capture) {
    if (g_headless || !g_captureInput || !g_allowCapture) capture = false;
    if (capture == g_cursorCaptured) return;

    if (capture && g_hwnd) {
        RECT cr;
        GetClientRect(g_hwnd, &cr);
        POINT topLeft = {cr.left, cr.top};
        POINT botRight = {cr.right, cr.bottom};
        ClientToScreen(g_hwnd, &topLeft);
        ClientToScreen(g_hwnd, &botRight);
        RECT clip = {topLeft.x, topLeft.y, botRight.x, botRight.y};
        ClipCursor(&clip);
        ShowCursor(FALSE);
        g_cursorCaptured = true;
    } else {
        ClipCursor(nullptr);
        ShowCursor(TRUE);
        g_cursorCaptured = false;
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_DESTROY:
        PostQuitMessage(0);
        g_running = false;
        return 0;

    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            if (g_consoleOpen) {
                g_consoleOpen = false;
                g_consoleInput.clear();
                UpdateConsoleTitle();
                return 0;
            }
            PostQuitMessage(0);
            g_running = false;
            return 0;
        }
        if (wParam == VK_F1) {
            g_consoleOpen = !g_consoleOpen;
            g_consoleInput.clear();
            UpdateConsoleTitle();
            return 0;
        }
        if (wParam == VK_F2) {
            g_freezeCamera = !g_freezeCamera;
            return 0;
        }
        if (wParam == VK_F6) {
            ApplyTourStop(g_tourIndex + 1);
            return 0;
        }
        if (wParam == VK_F7) {
            g_saveShot = true;
            return 0;
        }
        if (wParam == VK_F8) {
            g_tourAuto = !g_tourAuto;
            g_tourTimer = 0.0f;
            if (g_tourAuto) ApplyTourStop(0);
            return 0;
        }
        if (g_camera) g_camera->SetKeyState(static_cast<int>(wParam), true);
        return 0;

    case WM_CHAR:
        if (g_consoleOpen) {
            if (wParam == VK_RETURN) {
                ParseTeleportConsole();
            } else if (wParam == VK_BACK) {
                if (!g_consoleInput.empty()) g_consoleInput.pop_back();
                UpdateConsoleTitle();
            } else if (wParam >= 32 && wParam < 127) {
                g_consoleInput.push_back(static_cast<wchar_t>(wParam));
                UpdateConsoleTitle();
            }
            return 0;
        }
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

    case WM_LBUTTONDOWN:
        // Opt into mouse-look only when the player clicks the game.  Opening
        // the executable never steals or clips the desktop cursor.
        if (!g_headless && g_captureInput) {
            g_allowCapture = true;
            SetCursorCapture(true);
        }
        return 0;

    case WM_ACTIVATE:
        g_focused = (LOWORD(wParam) != WA_INACTIVE);
        if (!g_focused && g_camera) {
            // Drop held movement keys when the window loses focus; otherwise
            // Alt-Tabbing left the camera drifting across the world.
            for (int key = 0; key < 256; ++key) g_camera->SetKeyState(key, false);
        }
        SetCursorCapture(g_focused);
        return 0;

    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) {
            // Minimizing must hand the mouse back immediately.
            SetCursorCapture(false);
        } else if (g_renderer) {
            int w = LOWORD(lParam);
            int h = HIWORD(lParam);
            if (w > 0 && h > 0)
                g_renderer->Resize(w, h);
            if (g_focused) SetCursorCapture(true);
        }
        return 0;
    }

    return DefWindowProc(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR lpCmdLine, int nCmdShow) {
    // Background QA mode: never show the window, never capture the mouse.
    // This is what automated visual checks should use so the desktop remains
    // completely usable while the game renders offscreen.
    if (lpCmdLine && (wcsstr(lpCmdLine, L"--headless") ||
                      wcsstr(lpCmdLine, L"--smoketest") ||
                      wcsstr(lpCmdLine, L"--benchmark"))) g_headless = true;
    if (lpCmdLine && wcsstr(lpCmdLine, L"--noinput"))  g_captureInput = false;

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

    g_hwnd = hwnd;
    if (!g_headless) {
        ShowWindow(hwnd, nCmdShow);
        UpdateWindow(hwnd);
    }

    // Register raw input for mouse
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = HID_USAGE_PAGE_GENERIC;
    rid.usUsage     = HID_USAGE_GENERIC_MOUSE;
    rid.dwFlags     = 0;
    rid.hwndTarget  = hwnd;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));

    // Screenshot/tour sessions do not need mouse capture either.
    const bool automated = lpCmdLine &&
        (wcsstr(lpCmdLine, L"--shot=") || wcsstr(lpCmdLine, L"--tour") ||
         wcsstr(lpCmdLine, L"--smoketest") || wcsstr(lpCmdLine, L"--benchmark"));
    if (automated) g_captureInput = false;

    // Initialize systems
    Camera camera;
    g_camera = &camera;

    // Optional development spawn override:
<<<<<<< HEAD
    //   VoxWorld.exe --pos=x,y,z --look=yawDegrees,pitchDegrees --time=hours
    //   VoxWorld.exe --shot=file.bmp --shotframes=500 --freeze
    float startHour = 9.0f;
    bool startTour = false;
    bool smokeTest = false;
    bool vsync = false;
    bool benchmark = false;
    int benchmarkFrames = 300;
    std::wstring shotPath;
    int shotFrame = 500;
=======
    //   VoxWorld.exe --pos=x,y,z --look=yawDegrees,pitchDegrees
>>>>>>> parent of be36049 (Veloren-inspired cave biomes, forests, and dungeon overhaul)
    if (lpCmdLine) {
        smokeTest = wcsstr(lpCmdLine, L"--smoketest") != nullptr;
        vsync = wcsstr(lpCmdLine, L"--vsync") != nullptr;
        benchmark = wcsstr(lpCmdLine, L"--benchmark") != nullptr;
        if (const wchar_t* benchArg = wcsstr(lpCmdLine, L"--benchframes=")) {
            int frames = 0;
            if (swscanf_s(benchArg + 14, L"%d", &frames) == 1 && frames > 0)
                benchmarkFrames = frames;
        }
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
<<<<<<< HEAD
        if (const wchar_t* timeArg = wcsstr(lpCmdLine, L"--time=")) {
            float hour;
            if (swscanf_s(timeArg + 7, L"%f", &hour) == 1)
                startHour = hour;
        }
        if (const wchar_t* shotArg = wcsstr(lpCmdLine, L"--shot=")) {
            const wchar_t* p = shotArg + 7;
            while (*p && *p != L' ') {
                shotPath.push_back(*p);
                ++p;
            }
        }
        if (const wchar_t* framesArg = wcsstr(lpCmdLine, L"--shotframes=")) {
            int frames = 0;
            if (swscanf_s(framesArg + 13, L"%d", &frames) == 1 && frames > 0)
                shotFrame = frames;
        }
        // Screenshot/QA mode: keep the camera exactly where --pos put it even
        // if a movement key is held or input focus changes.
        if (wcsstr(lpCmdLine, L"--tour")) startTour = true;
        if (wcsstr(lpCmdLine, L"--freeze") || !shotPath.empty() || startTour)
            g_freezeCamera = true;
=======
>>>>>>> parent of be36049 (Veloren-inspired cave biomes, forests, and dungeon overhaul)
    }

    Renderer renderer;
    g_renderer = &renderer;
    if (!renderer.Initialize(hwnd, WINDOW_WIDTH, WINDOW_HEIGHT)) {
        MessageBox(hwnd, L"Failed to initialize DirectX 11.", L"Error", MB_OK);
        return 1;
    }
    renderer.SetVSync(vsync);

    // Shader/device smoke test: initialize D3D and compile every shader, then
    // exit without showing a window or taking the mouse.
    if (smokeTest) {
        renderer.Shutdown();
        return 0;
    }

    WorldManager worldManager(renderer, 14);
    g_worldManager = &worldManager;
<<<<<<< HEAD
    renderer.SetTimeOfDay(startHour);
    if (startTour) {
        g_tourAuto = true;
        ApplyTourStop(0);
        g_tourTimer = 0.0f;
    }
=======
>>>>>>> parent of be36049 (Veloren-inspired cave biomes, forests, and dungeon overhaul)

    // Distant fog: reaches 100% opacity at 200 units, well before the 224-unit chunk boundary (14 chunks * 16 blocks)
    // This makes newly loading chunks completely invisible as they pop into existence
    renderer.SetFog(180.0f, 228.0f, DirectX::XMFLOAT4(0.50f, 0.72f, 1.00f, 1.0f));

    // Timing
    auto lastTime = std::chrono::high_resolution_clock::now();
    float fpsTimer = 0.0f;
    int   frameCount = 0;
<<<<<<< HEAD
    int   totalFrames = 0;
    bool  shotAttempted = false;
    bool  shotSaved = false;
    bool  benchReady = false;
    int   benchRendered = 0;
    float benchElapsed = 0.0f;
=======
>>>>>>> parent of be36049 (Veloren-inspired cave biomes, forests, and dungeon overhaul)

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

        // Re-center cursor only while the game actually owns mouse capture.
        if (g_focused && g_cursorCaptured) {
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
<<<<<<< HEAD
        renderer.DrawOverlay();

        ++totalFrames;
        if (!shotPath.empty() && !shotAttempted &&
            totalFrames >= shotFrame &&
            worldManager.GetPendingCount() == 0 &&
            worldManager.GetLoadedChunkCount() > 400) {
            shotAttempted = true;
            shotSaved = renderer.SaveScreenshot(shotPath);
        }

        // Manual QA screenshot (F7) and automated multi-biome tour (F8/--tour).
        if (g_saveShot) {
            renderer.SaveScreenshot(L"manual_shot.bmp");
            g_saveShot = false;
        }
        if (g_tourAuto) {
            g_tourTimer += dt;
            if (g_tourTimer > 1.6f &&
                worldManager.GetPendingCount() == 0 &&
                worldManager.GetLoadedChunkCount() > 400) {
                wchar_t fname[96];
                swprintf_s(fname, L"tour_%02d_%s.bmp", g_tourIndex,
                           kTourStops[g_tourIndex].name);
                renderer.SaveScreenshot(fname);
                if (g_tourIndex + 1 >= kTourStopCount) {
                    g_tourAuto = false;
                    g_running = false;
                } else {
                    ApplyTourStop(g_tourIndex + 1);
                    g_tourTimer = 0.0f;
                }
            }
        }

        renderer.EndFrame();

        if (benchmark) {
            if (!benchReady && worldManager.GetPendingCount() == 0 &&
                worldManager.GetLoadedChunkCount() > 400) {
                benchReady = true;
                benchRendered = 0;
                benchElapsed = 0.0f;
            }
            if (benchReady) {
                benchElapsed += dt;
                ++benchRendered;
                if (benchRendered >= benchmarkFrames) {
                    float fps = static_cast<float>(benchRendered) /
                                (std::max)(benchElapsed, 0.0001f);
                    std::ofstream out("benchmark.txt", std::ios::trunc);
                    out << "fps=" << fps
                        << " frames=" << benchRendered
                        << " chunks=" << worldManager.GetLoadedChunkCount()
                        << " pending=" << worldManager.GetPendingCount()
                        << " vsync=" << (vsync ? 1 : 0) << "\n";
                    g_running = false;
                }
            }
        }

        if (shotAttempted || !g_running) {
            break;
        }

=======
        renderer.EndFrame();

>>>>>>> parent of be36049 (Veloren-inspired cave biomes, forests, and dungeon overhaul)
        // FPS counter
        frameCount++;
        fpsTimer += dt;
        if (fpsTimer >= 1.0f) {
            std::wstringstream ss;
            ss << L"VoxWorld | FPS: " << frameCount
               << L" | Chunks: " << worldManager.GetLoadedChunkCount()
<<<<<<< HEAD
               << L" | Pending: " << worldManager.GetPendingCount()
               << L" | XYZ: " << static_cast<int>(std::floor(p.x)) << L","
               << static_cast<int>(std::floor(p.y)) << L","
               << static_cast<int>(std::floor(p.z))
               << L" | U:" << (renderer.IsUnderground() ? 1 : 0);
            if (!g_consoleOpen) SetWindowText(hwnd, ss.str().c_str());
=======
               << L" | Pending: " << worldManager.GetPendingCount();
            SetWindowText(hwnd, ss.str().c_str());
>>>>>>> parent of be36049 (Veloren-inspired cave biomes, forests, and dungeon overhaul)
            frameCount = 0;
            fpsTimer -= 1.0f;
        }
    }

    // Cleanup
    g_worldManager = nullptr;
    g_camera       = nullptr;
    g_renderer     = nullptr;

    renderer.Shutdown();
    SetCursorCapture(false);

    return 0;
}
