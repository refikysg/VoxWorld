#include "Console.h"

#include <Windows.h>

#include "Camera.h"
#include "Presets.h"
#include "Renderer.h"
#include "WorldManager.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <iomanip>
#include <sstream>

#ifndef VOX_VERSION
#define VOX_VERSION "dev"
#endif

namespace {

constexpr size_t kMaxLines = 200;
constexpr size_t kMaxHistory = 50;

const wchar_t* BlockName(BlockType type) {
    switch (type) {
        case BlockType::Air:       return L"air";
        case BlockType::Grass:     return L"grass";
        case BlockType::Dirt:      return L"dirt";
        case BlockType::Stone:     return L"stone";
        case BlockType::DeepStone: return L"deepstone";
        case BlockType::Gravel:    return L"gravel";
        case BlockType::Snow:      return L"snow";
        case BlockType::Torch:     return L"torch";
        case BlockType::Glowstone: return L"glowstone";
    }
    return L"?";
}

std::wstring Lower(std::wstring text) {
    for (wchar_t& c : text)
        c = static_cast<wchar_t>(std::towlower(c));
    return text;
}

std::wstring FormatFloat(float value, int precision = 2) {
    std::wostringstream out;
    out << std::fixed << std::setprecision(precision) << value;
    return out.str();
}

std::wstring NarrowToWide(const char* text) {
    std::wstring out;
    for (const char* p = text; p && *p; ++p)
        out.push_back(static_cast<wchar_t>(*p));
    return out;
}

std::wstring PosText(int x, int y, int z) {
    return std::to_wstring(x) + L"," + std::to_wstring(y) + L"," +
           std::to_wstring(z);
}

} // namespace

void Console::Initialize(Renderer* renderer, WorldManager* world, Camera* camera) {
    m_renderer = renderer;
    m_world = world;
    m_camera = camera;
    Print(L"VoxWorld console. Type /help. F1 or Esc closes.");
}

void Console::SetOpen(bool open) {
    if (m_open == open) return;
    m_open = open;
    m_input.clear();
    m_historyPos = static_cast<int>(m_history.size());
    if (m_open && m_lines.empty())
        Print(L"Type /help for commands.");
}

void Console::Print(const std::wstring& text) {
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find(L'\n', start);
        std::wstring line = text.substr(start, end == std::wstring::npos
                                               ? std::wstring::npos
                                               : end - start);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        m_lines.push_back(std::move(line));
        if (end == std::wstring::npos) break;
        start = end + 1;
    }

    if (m_lines.size() > kMaxLines)
        m_lines.erase(m_lines.begin(), m_lines.begin() +
                      static_cast<ptrdiff_t>(m_lines.size() - kMaxLines));
}

std::wstring Console::CurrentTimeText() const {
    if (!m_renderer) return L"time=?";
    return L"time=" + FormatFloat(m_renderer->GetTimeOfDay());
}

void Console::PrintHelp() {
    Print(L"Commands:");
    Print(L"  /preset [name]           switch art preset (Tab list)");
    Print(L"  /help                    this list");
    Print(L"  /time [0-24|day|noon|sunset|night|midnight|add <h>]");
    Print(L"  /tp <x> <y> <z>          teleport the free camera");
    Print(L"  /pos                     camera position and time");
    Print(L"  /light                   light levels under the crosshair");
    Print(L"  /chunks                  streaming state");
    Print(L"  /fog <start> <end>       fog distances (colour follows the sky)");
    Print(L"  /torch /glowstone /stone place a block at the crosshair");
    Print(L"  /break                   break the block under the crosshair");
    Print(L"  /shot [name.bmp]         save a screenshot");
    Print(L"  /version                 build version");
    Print(L"  /clear                   clear this log");
    Print(L"Scripts: /a | /b runs both, e.g. --cmd=\"preset noir | time 22 | shot look\"");
}

void Console::ExecuteScript(const std::wstring& script) {
    size_t start = 0;
    while (start <= script.size()) {
        const size_t end = script.find(L'|', start);
        const std::wstring step = script.substr(
            start, end == std::wstring::npos ? std::wstring::npos : end - start);
        Execute(step);
        if (end == std::wstring::npos) break;
        start = end + 1;
    }
}

void Console::Execute(const std::wstring& command) {
    std::wstring line = command;
    while (!line.empty() && std::iswspace(line.front())) line.erase(line.begin());
    while (!line.empty() && std::iswspace(line.back())) line.pop_back();
    if (line.empty()) return;

    Print(L"> " + line);

    if (m_history.empty() || m_history.back() != line) {
        m_history.push_back(line);
        if (m_history.size() > kMaxHistory) m_history.erase(m_history.begin());
    }
    m_historyPos = static_cast<int>(m_history.size());

    std::wistringstream iss(line);
    std::wstring token;
    iss >> token;
    std::wstring name = Lower(token);
    if (!name.empty() && name[0] == L'/') name.erase(0, 1);

    if (name == L"preset" || name == L"presets" || name == L"look") {
        std::wstring arg;
        if (!(iss >> arg)) {
            // No argument: list every preset with the active one marked.
            Print(L"Art presets (use /preset <name>):");
            Print(NarrowToWide(Presets::List().c_str()));
            return;
        }
        std::string keyId;
        for (wchar_t c : arg) keyId.push_back(static_cast<char>(c));
        const int index = Presets::Find(keyId);
        if (index < 0) {
            Print(L"!unknown preset '" + arg + L"' - try /preset");
            return;
        }
        Presets::Apply(index);
        Print(L"preset " + NarrowToWide(Presets::Active().name) + L" (" +
              NarrowToWide(Presets::Active().id) + L")");
        return;
    }

    if (name == L"help") {
        PrintHelp();
        return;
    }
    if (name == L"clear") {
        m_lines.clear();
        return;
    }
    if (name == L"version") {
        Print(L"VoxWorld " + NarrowToWide(VOX_VERSION));
        return;
    }
    if (name == L"time") {
        std::wstring arg;
        if (!(iss >> arg)) {
            Print(CurrentTimeText());
            return;
        }

        float target = 0.0f;
        if (arg == L"add") {
            float delta = 0.0f;
            if (!(iss >> delta) || !m_renderer) {
                Print(L"!usage: /time add <hours>");
                return;
            }
            target = m_renderer->GetTimeOfDay() + delta;
        } else if (arg == L"day" || arg == L"noon") {
            target = 12.0f;
        } else if (arg == L"sunset") {
            target = 17.8f;
        } else if (arg == L"night") {
            target = 22.0f;
        } else if (arg == L"midnight") {
            target = 0.0f;
        } else {
            wchar_t* end = nullptr;
            target = std::wcstof(arg.c_str(), &end);
            if (end == arg.c_str() || *end != L'\0') {
                Print(L"!usage: /time <0-24|day|noon|sunset|night|midnight|add <h>>");
                return;
            }
        }

        if (m_renderer) m_renderer->SetTimeOfDay(target);
        Print(CurrentTimeText());
        return;
    }
    if (name == L"tp") {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        if (!(iss >> x >> y >> z)) {
            Print(L"!usage: /tp <x> <y> <z>");
            return;
        }
        if (m_camera) m_camera->SetPosition({x, y, z});
        Print(L"teleported to " + FormatFloat(x, 1) + L" " +
              FormatFloat(y, 1) + L" " + FormatFloat(z, 1));
        return;
    }
    if (name == L"pos") {
        if (!m_camera) return;
        DirectX::XMFLOAT3 p = m_camera->GetPosition();
        Print(L"pos   " + FormatFloat(p.x, 1) + L" " + FormatFloat(p.y, 1) +
              L" " + FormatFloat(p.z, 1));
        Print(CurrentTimeText());
        return;
    }
    if (name == L"light") {
        BlockPos hit{}, face{};
        BlockType type = BlockType::Air;
        if (m_world && m_camera && m_world->GetTarget(*m_camera, 7, hit, face, type)) {
            const uint8_t packed =
                m_world->GetPackedLightAt(face.x, face.y, face.z);
            Print(std::wstring(L"target ") + BlockName(type) + L" at " +
                  PosText(hit.x, hit.y, hit.z));
            Print(L"face   sky=" + std::to_wstring((packed >> 4) & 0x0F) +
                  L" block=" + std::to_wstring(packed & 0x0F) + L" at " +
                  PosText(face.x, face.y, face.z));
        } else {
            Print(L"!no block within 7 blocks");
        }
        if (m_camera) {
            const DirectX::XMFLOAT3 p = m_camera->GetPosition();
            const int cx = static_cast<int>(std::floor(p.x));
            const int cy = static_cast<int>(std::floor(p.y));
            const int cz = static_cast<int>(std::floor(p.z));
            const uint8_t packed = m_world->GetPackedLightAt(cx, cy, cz);
            Print(L"camera sky=" + std::to_wstring((packed >> 4) & 0x0F) +
                  L" block=" + std::to_wstring(packed & 0x0F) + L" at " +
                  PosText(cx, cy, cz));
        }
        return;
    }
    if (name == L"chunks") {
        if (!m_world) return;
        Print(L"chunks loaded=" + std::to_wstring(m_world->GetLoadedChunkCount()) +
              L" pending=" + std::to_wstring(m_world->GetPendingCount()) +
              L" required=" + std::to_wstring(m_world->GetRequiredChunkCount()));
        return;
    }
    if (name == L"fog") {
        float start = 0.0f, end = 0.0f;
        if (!(iss >> start >> end) || end <= start) {
            Print(L"!usage: /fog <start> <end>");
            return;
        }
        if (m_renderer) m_renderer->SetFog(start, end);
        Print(L"fog " + FormatFloat(start, 0) + L".." + FormatFloat(end, 0));
        return;
    }
    if (name == L"torch" || name == L"glowstone" || name == L"stone") {
        if (!m_world) return;
        const BlockType type = (name == L"torch")     ? BlockType::Torch
                             : (name == L"glowstone") ? BlockType::Glowstone
                                                      : BlockType::Stone;
        const bool ok = m_world->PlaceBlockAtCursor(*m_camera, type);
        Print(ok ? L"placed" : L"!no target / blocked");
        return;
    }
    if (name == L"break") {
        if (!m_world) return;
        Print(m_world->BreakBlockAtCursor(*m_camera) ? L"broken"
                                                     : L"!no target");
        return;
    }
    if (name == L"shot") {
        std::wstring file = L"console_shot.bmp";
        std::wstring arg;
        if (iss >> arg) file = arg;
        if (file.find(L'.') == std::wstring::npos) file += L".bmp";
        if (m_renderer && m_renderer->SaveScreenshot(file))
            Print(L"saved " + file);
        else
            Print(L"!screenshot failed");
        return;
    }

    Print(L"!unknown command '" + token + L"' - try /help");
}

bool Console::HandleKeyDown(unsigned int virtualKey) {
    if (virtualKey == VK_ESCAPE) {
        SetOpen(false);
        return true;
    }
    if (virtualKey == VK_UP) {
        if (m_history.empty()) return true;
        if (m_historyPos > 0) --m_historyPos;
        m_input = m_history[static_cast<size_t>(m_historyPos)];
        return true;
    }
    if (virtualKey == VK_DOWN) {
        if (m_history.empty()) return true;
        if (m_historyPos + 1 < static_cast<int>(m_history.size())) {
            ++m_historyPos;
            m_input = m_history[static_cast<size_t>(m_historyPos)];
        } else {
            m_historyPos = static_cast<int>(m_history.size());
            m_input.clear();
        }
        return true;
    }
    return false;
}

bool Console::HandleChar(wchar_t ch) {
    if (ch == L'\r' || ch == L'\n') {
        const std::wstring command = m_input;
        m_input.clear();
        m_historyPos = static_cast<int>(m_history.size());
        Execute(command);
        return true;
    }
    if (ch == L'\b') {
        if (!m_input.empty()) m_input.pop_back();
        return true;
    }
    if (ch >= 32 && ch < 127 && m_input.size() < 160) {
        m_input.push_back(ch);
        return true;
    }
    return false;
}
