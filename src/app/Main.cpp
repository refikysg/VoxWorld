#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <Windows.h>
#include <hidusage.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <sstream>
#include <cctype>
#include <string>

#include "Renderer.h"
#include "Camera.h"
#include "WorldManager.h"
#include "Console.h"
#include "Presets.h"

// Injected by CMake from the VERSION file; fall back for non-CMake builds.
#ifndef VOX_VERSION
#define VOX_VERSION "dev"
#endif

// Globals
static Camera*       g_camera       = nullptr;
static Renderer*     g_renderer     = nullptr;
static WorldManager* g_worldManager = nullptr;
static bool          g_running      = true;
static bool          g_focused      = true;
static bool          g_freezeCamera = false;
static bool          g_headless     = false;
static bool          g_captureInput = true;
static bool          g_cursorCaptured = false;
static bool          g_allowCapture = false;  // first click opts into mouse-look

static HWND          g_hwnd         = nullptr;
static Console       g_console;
static bool          g_tourAuto     = false;
static int           g_tourIndex    = 0;
static float         g_tourTimer    = 0.0f;
static bool          g_saveShot     = false;

// QA-only: place a torch once the world has settled, so a headless screenshot
// can show the block-light channel without mouse input.
static bool          g_torchPending = false;
static bool          g_torchPlaced  = false;
static int           g_torchX = 0;
static int           g_torchY = 0;
static int           g_torchZ = 0;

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
    {L"savanna", -1159.0f,  70.0f,  936.0f, 178.0f,  10.0f, 12.0f},
    {L"terraces", -287.0f, 105.0f,-1326.0f, 178.0f,  10.0f, 12.0f},
    {L"ridge",    -124.0f,  59.0f,   25.0f, 178.0f,  10.0f, 12.0f},
    {L"meadow",    107.0f,  77.0f,  -41.0f, 178.0f,  10.0f, 12.0f},
    {L"sunset",     0.0f,   80.0f,   40.0f, 180.0f,  10.0f, 17.8f},
    {L"night",      0.0f,   80.0f,   40.0f, 180.0f,  10.0f, 22.0f},
};
static constexpr int kTourStopCount =
    static_cast<int>(sizeof(kTourStops) / sizeof(kTourStops[0]));

static void UpdateConsoleTitle() {
    if (!g_hwnd) return;
    if (g_console.IsOpen()) {
        SetWindowTextW(g_hwnd, L"VoxWorld " VOX_VERSION L" | console");
        return;
    }
    SetWindowTextW(g_hwnd, L"VoxWorld " VOX_VERSION);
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

static constexpr int WINDOW_WIDTH  = 1600;
static constexpr int WINDOW_HEIGHT = 900;

// The old build hid and clipped the cursor once at startup and never released
// it, so Alt-Tab still left the desktop cursor trapped on the game.  Capture
// is now directly tied to window focus and is released on every deactivation.
static void SetCursorCapture(bool capture) {
    if (g_headless || !g_captureInput || !g_allowCapture ||
        g_console.IsOpen())
        capture = false;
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

static void SetConsoleOpen(bool open) {
    if (g_console.IsOpen() == open) return;
    g_console.SetOpen(open);
    if (open) {
        // Drop held movement keys and hand the mouse back so the user can read
        // and type; a later click recaptures for mouse-look.
        if (g_camera)
            for (int key = 0; key < 256; ++key)
                g_camera->SetKeyState(key, false);
        g_allowCapture = false;
        SetCursorCapture(false);
    }
    UpdateConsoleTitle();
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_DESTROY:
        PostQuitMessage(0);
        g_running = false;
        return 0;

    case WM_KEYDOWN:
        // While the console is open it owns the keyboard; only F1/Esc close it
        // and the camera never sees the keystrokes.
        if (g_console.IsOpen()) {
            if (wParam == VK_F1 || wParam == VK_ESCAPE) {
                SetConsoleOpen(false);
                return 0;
            }
            g_console.HandleKeyDown(static_cast<unsigned int>(wParam));
            return 0;
        }
        if (wParam == VK_ESCAPE) {
            PostQuitMessage(0);
            g_running = false;
            return 0;
        }
        if (wParam == VK_F1 || wParam == VK_OEM_2) {
            // F1 opens an empty prompt; '/' opens and the WM_CHAR that follows
            // becomes the first character of a command.
            SetConsoleOpen(true);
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
        if (g_console.IsOpen()) {
            g_console.HandleChar(static_cast<wchar_t>(wParam));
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
        if (raw->header.dwType == RIM_TYPEMOUSE && g_camera && g_focused &&
            !g_console.IsOpen()) {
            g_camera->AddMouseDelta(raw->data.mouse.lLastX, raw->data.mouse.lLastY);
        }
        return 0;
    }

    case WM_LBUTTONDOWN:
        // The first click opts into mouse-look only; after that, clicks edit.
        if (g_console.IsOpen()) return 0;
        if (!g_headless && g_captureInput) {
            if (!g_cursorCaptured) {
                g_allowCapture = true;
                SetCursorCapture(true);
                return 0;
            }
            if (g_worldManager && g_camera)
                g_worldManager->BreakBlockAtCursor(*g_camera);
        }
        return 0;

    case WM_RBUTTONDOWN:
        // Right click places a torch on the face under the crosshair.
        if (g_console.IsOpen()) return 0;
        if (!g_headless && g_captureInput) {
            if (!g_cursorCaptured) {
                g_allowCapture = true;
                SetCursorCapture(true);
                return 0;
            }
            if (g_worldManager && g_camera) {
                // Right click places a Torch (14).  Shift places Glowstone
                // (15); Ctrl places plain Stone, which is the easiest way to
                // build a roof and watch skylight get cut off.
                BlockType type = BlockType::Torch;
                if (GetKeyState(VK_SHIFT) & 0x8000)
                    type = BlockType::Glowstone;
                else if (GetKeyState(VK_CONTROL) & 0x8000)
                    type = BlockType::Stone;
                g_worldManager->PlaceBlockAtCursor(*g_camera, type);
            }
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
        0, L"VoxWorldClass", L"VoxWorld " VOX_VERSION L" - Infinite Voxel Terrain",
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
    //   VoxWorld.exe --pos=x,y,z --look=yawDegrees,pitchDegrees --time=hours
    //   VoxWorld.exe --shot=file.bmp --shotframes=500 --freeze
    float startHour = 9.0f;
    bool startTour = false;
    bool smokeTest = false;
    bool vsync = false;
    bool benchmark = false;
    bool startConsole = false;
    int benchmarkFrames = 300;
    std::wstring shotPath;
    std::wstring startupCommand;
    std::wstring presetArg;
    int shotFrame = 500;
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
        if (const wchar_t* timeArg = wcsstr(lpCmdLine, L"--time=")) {
            float hour;
            if (swscanf_s(timeArg + 7, L"%f", &hour) == 1)
                startHour = hour;
        }
        // QA hook: drop a torch in the world once streaming has settled.
        if (const wchar_t* torchArg = wcsstr(lpCmdLine, L"--torch=")) {
            int tx = 0, ty = 0, tz = 0;
            if (swscanf_s(torchArg + 8, L"%d,%d,%d", &tx, &ty, &tz) == 3) {
                g_torchPending = true;
                g_torchX = tx;
                g_torchY = ty;
                g_torchZ = tz;
            }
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
        // if a movement key is held or input focus changes.  NOTE: --cmd and
        // --console must be parsed before this check, because a scripted run
        // has to stay frozen too or the capture drifts off the intended view.
        if (wcsstr(lpCmdLine, L"--tour")) startTour = true;
        startConsole = wcsstr(lpCmdLine, L"--console") != nullptr;

        // QA/automation: run one console command once the world has settled.
        // Quoted form supports spaces: --cmd="/time 18".  Several commands can
        // be chained with '|': --cmd="preset noir | time 22 | shot look.bmp"
        if (const wchar_t* cmdArg = wcsstr(lpCmdLine, L"--cmd=")) {
            const wchar_t* p = cmdArg + 6;
            if (*p == L'"') {
                ++p;
                while (*p && *p != L'"') startupCommand.push_back(*p++);
            } else {
                while (*p && *p != L' ' && *p != L'\t')
                    startupCommand.push_back(*p++);
            }
        }

        if (wcsstr(lpCmdLine, L"--freeze") || !shotPath.empty() || startTour ||
            !startupCommand.empty())
            g_freezeCamera = true;

        // --preset=<id> applies an art preset before the first frame, so the
        // very first screenshot already uses it.
        if (const wchar_t* presetName = wcsstr(lpCmdLine, L"--preset=")) {
            presetName += 9;
            while (*presetName && *presetName != L' ' && *presetName != L'\t')
                presetArg.push_back(*presetName++);
        }
    }

    // --preset=<id> applies an art preset before the first frame, so the very
    // first screenshot already uses it.  An unknown id falls back to vivid.
    if (!presetArg.empty()) {
        std::string id;
        for (wchar_t c : presetArg)
            id.push_back(static_cast<char>(c));
        for (char& c : id) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const int index = Presets::Find(id);
        Presets::Apply(index < 0 ? 0 : index);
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

    // 16 chunks = 256 blocks of loaded radius.
    WorldManager worldManager(renderer, 16);
    g_worldManager = &worldManager;
    g_console.Initialize(&renderer, &worldManager, &camera);
    if (startConsole) SetConsoleOpen(true);
    renderer.SetTimeOfDay(startHour);
    if (startTour) {
        g_tourAuto = true;
        ApplyTourStop(0);
        g_tourTimer = 0.0f;
    }

    // Fog is the only thing past this point.  Full opacity at 190 while the
    // loaded world extends to 256 blocks: a 66-block margin, so a chunk always
    // finishes loading long before it can emerge from the haze, and the fog
    // colour matches the sky horizon exactly, so there is no seam.
    renderer.SetFog(120.0f, 190.0f);

    // Timing
    auto lastTime = std::chrono::high_resolution_clock::now();
    float fpsTimer = 0.0f;
    int   frameCount = 0;
    int   totalFrames = 0;
    bool  shotAttempted = false;
    bool  shotSaved = false;
    bool  startupCommandDone = false;
    bool  benchReady = false;
    int   benchRendered = 0;
    float benchElapsed = 0.0f;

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
        if (!g_freezeCamera && !g_console.IsOpen()) camera.Update(dt);
        worldManager.Update(camera);

        // Apply the QA torch only after the surrounding chunks exist, and
        // before the frame is rendered, so the screenshot includes its light.
        if (g_torchPending && !g_torchPlaced &&
            worldManager.GetPendingCount() == 0 &&
            worldManager.GetLoadedChunkCount() >= worldManager.GetRequiredChunkCount()) {
            worldManager.PlaceBlock(g_torchX, g_torchY, g_torchZ, BlockType::Torch);
            g_torchPlaced = true;
        }

        // Run a startup console command (QA hook) once and show its output.
        if (!startupCommand.empty() && !startupCommandDone &&
            worldManager.GetPendingCount() == 0 &&
            worldManager.GetLoadedChunkCount() >= worldManager.GetRequiredChunkCount()) {
            g_console.Execute(startupCommand);
            startupCommandDone = true;
            if (!g_console.IsOpen()) SetConsoleOpen(true);
        }

        // Render
        renderer.BeginFrame(camera, dt);
        worldManager.Render(renderer);
        // Voxel foliage shares the terrain pipeline and depth buffer.
        renderer.DrawFoliage();
        if (g_console.IsOpen())
            renderer.DrawConsole(g_console.Lines(), g_console.Input());
        else
            renderer.DrawOverlay();

        ++totalFrames;
        if (!shotPath.empty() && !shotAttempted &&
            totalFrames >= shotFrame &&
            worldManager.GetPendingCount() == 0 &&
            worldManager.GetLoadedChunkCount() >= worldManager.GetRequiredChunkCount()) {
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
                worldManager.GetLoadedChunkCount() >= worldManager.GetRequiredChunkCount()) {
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
                worldManager.GetLoadedChunkCount() >= worldManager.GetRequiredChunkCount()) {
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

        // FPS counter
        frameCount++;
        fpsTimer += dt;
        if (fpsTimer >= 1.0f) {
            DirectX::XMFLOAT3 p = camera.GetPosition();
            std::wstringstream ss;
            ss << L"VoxWorld " VOX_VERSION L" | FPS: " << frameCount
               << L" | Chunks: " << worldManager.GetLoadedChunkCount()
               << L" | Pending: " << worldManager.GetPendingCount()
               << L" | XYZ: " << static_cast<int>(std::floor(p.x)) << L","
               << static_cast<int>(std::floor(p.y)) << L","
               << static_cast<int>(std::floor(p.z))
               << L" | U:" << (renderer.IsUnderground() ? 1 : 0);
            if (!g_console.IsOpen()) SetWindowText(hwnd, ss.str().c_str());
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

    if (!shotPath.empty() && !shotSaved)
        return 2;
    return 0;
}
