#pragma once

// In-game command console.  The console owns the text buffer and the command
// parser; the renderer owns the panel (ConsoleOverlay).  Main routes F1, the
// character stream and Up/Down here whenever the console is open.

#include <string>
#include <vector>

class Renderer;
class WorldManager;
class Camera;

// A scripted command sequence: "--cmd=preset alpine" or
// "--cmd=\"/time 18 | preset noir | shot look.bmp\"" (split on '|').
class Console {
public:
    void Initialize(Renderer* renderer, WorldManager* world, Camera* camera);

    bool IsOpen() const { return m_open; }
    void SetOpen(bool open);
    void Toggle() { SetOpen(!m_open); }

    void Print(const std::wstring& text);
    void Execute(const std::wstring& command);
    // Runs each '|'-separated command in order.
    void ExecuteScript(const std::wstring& script);

    // Returns true when the key was consumed by the console.
    bool HandleKeyDown(unsigned int virtualKey);
    bool HandleChar(wchar_t ch);

    const std::vector<std::wstring>& Lines() const { return m_lines; }
    const std::wstring& Input() const { return m_input; }

private:
    void PrintHelp();
    std::wstring CurrentTimeText() const;

    Renderer*     m_renderer = nullptr;
    WorldManager* m_world    = nullptr;
    Camera*       m_camera   = nullptr;

    bool m_open = false;
    std::wstring m_input;
    std::vector<std::wstring> m_lines;
    std::vector<std::wstring> m_history;
    int m_historyPos = 0;
};
