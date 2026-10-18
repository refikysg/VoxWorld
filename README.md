# VoxWorld

A minimal, high-performance C++20 infinite voxel terrain engine built with **DirectX 11**, **FastNoiseLite**, and a **multi-threaded chunk streaming pipeline** inspired by *Cube World* and *Minecraft*.

---

## Features

- **Infinite Procedural World:** Chunk-based architecture ($16 \times 256 \times 16$ voxels per chunk) dynamically streamed around the player.
- **Cube World Style Landscape:**
  - Broad, rolling grassy plains and flat valleys.
  - Distant stepped plateaus and mountain ranges.
  - Winding river networks with sandy shores and water blocks.
- **Large Noodle Caves:**
  - 3D continuous worm/noodle caverns ($c_1^2 + c_2^2 < r^2$) with generous walkable diameters.
  - Natural ground/surface entrances and exits leading down from plains and hillsides.
- **High-Performance Multi-Threading:**
  - Background terrain generation and CPU face culling running on worker threads (`std::jthread`).
  - Thread-safe completed mesh queue.
  - Stutter-free chunk uploads: the main render thread uploads up to 8 meshes per frame to `ID3D11Buffer`s.
- **Seamless Chunk Boundaries:**
  - Neighbor voxel density evaluated deterministically across chunk seams to prevent vertical boundary walls.
  - Water-to-air and solid-to-water boundary face emission.
- **Distance Fog:**
  - Linear distance fog in the pixel shader matches the sky clear color, completely concealing distant chunk streaming and pop-in.
- **6-DOF Freecam:**
  - Smooth first-person camera using Win32 Raw Input (`WM_INPUT`) and WASD keys.

---

## Controls

| Key / Input | Action |
|-------------|--------|
| `W` / `A` / `S` / `D` | Move Forward / Left / Backward / Right |
| `Space` | Move Up |
| `Left Ctrl` | Move Down |
| `Left Shift` | Sprint (3x speed) |
| `Mouse` | Look around (yaw & pitch) |
| `Escape` | Exit game |

---

## Project Structure

```text
VoxWorld/
├── CMakeLists.txt              # CMake build configuration
├── LICENSE                     # MIT License
├── README.md                   # Project documentation
├── .gitignore                  # Git ignore rules
├── shaders/
│   ├── VertexShader.hlsl       # Vertex shader (pos, normal, color, view-proj)
│   └── PixelShader.hlsl        # Pixel shader (diffuse + ambient + distance fog)
└── src/
    ├── Main.cpp                # Win32 entry point, raw input, main game loop
    ├── Renderer.h / .cpp       # DirectX 11 device, swapchain, shaders, render pipeline
    ├── Camera.h / .cpp         # 6-DOF camera with view/projection matrix calculation
    ├── Chunk.h / .cpp          # Chunk voxel data and CPU face-culled mesh builder
    ├── WorldManager.h / .cpp   # Chunk streaming, thread dispatch, distance unloading
    ├── WorldNoise.h            # Multi-octave procedural terrain, rivers & cave noise
    ├── ThreadPool.h            # Multi-worker thread pool using std::jthread
    └── FastNoiseLite.h         # Single-header procedural noise library
```

---

## Prerequisites

- **OS:** Windows 10 / 11 (64-bit)
- **Compiler:** MSVC with C++20 support (Visual Studio 2022 recommended)
- **Build System:** CMake 3.20 or newer
- **Graphics API:** DirectX 11 compatible GPU & Windows SDK

---

## Building and Running

### Using CMake (Command Line)

```powershell
# 1. Clone repository
git clone https://github.com/<your-username>/VoxWorld.git
cd VoxWorld

# 2. Configure build system
cmake -S . -B build -G "Visual Studio 17 2022" -A x64

# 3. Build Release binary
cmake --build build --config Release

# 4. Run the executable
.\build\Release\VoxWorld.exe
```

### Using Visual Studio 2022

1. Open Visual Studio 2022.
2. Select **Open a local folder** and choose the `VoxWorld` root directory.
3. CMake will configure automatically.
4. Select `VoxWorld.exe` as the startup item and build/run with **Release** or **Debug**.

---

## License

This project is licensed under the [MIT License](LICENSE).
FastNoiseLite is licensed under the MIT License by Jordan Peck (Auburn).

