# VoxWorld

A minimal, high-performance C++20 infinite voxel terrain engine built with **DirectX 11**, **FastNoiseLite**, and a **multi-threaded chunk streaming pipeline** inspired by *Cube World* and *Minecraft*.

---

## Features

- **Infinite Procedural World:** Chunk-based architecture (16 x 256 x 16 voxels) streamed around the player, with deterministic generation so chunks agree perfectly at their seams.
- **Cube World Style Landscape:**
  - Broad, rolling grassy plains and wide valleys.
  - Softly stepped plateaus, rounded ridges, and snow-capped mountains.
  - Per-face surface materials: grass tops, earthy sides, exposed stone on steep slopes, snowy caps with rocky flanks.
- **Landscape-Adaptive Rivers:**
  - Long, winding river networks carved from a warped zero-contour noise field.
  - Water surfaces are derived from the nearest **centreline** terrain height, so each cross-section is level and connected instead of stepping between per-column heights.
  - Width, depth, valley breadth and bank shape respond to local slope and altitude:
    - wide, lazy rivers and lake-like bays on flat ground;
    - narrow, deep, rocky streams in steep terrain;
    - smaller alpine channels in the highlands.
  - Gentle U-shaped beds, floodplains, sandy shores and gravelly riverbeds.
- **Deep Cave Networks:**
  - Multi-level 3D "noodle" tunnels with varying radius, bulbous cheese caverns, and natural surface entrances.
  - Rare glowing crystal seams embedded in cave walls light up the dark.
  - Caves extend far deeper than the surface and connect down toward the dungeon layer.
- **Procedural Brick Dungeons:**
  - A deterministic 44-block dungeon lattice with grouped districts, so neighbouring rooms share floor levels.
  - Brick and mossy-brick rooms with worn cobblestone floors, corner pillars, ceiling beams, floor rubble, wall sconces, central crystal daises, and occasional lava pools.
  - Two-sided corridors connect rooms in all four cardinal directions.
  - Vertical stair shafts (3x3 helical steps in exact 1-block steps) connect rooms to the deep cave layer, with an open hole through the room floor slab.
  - There is no block breaking or placing: every dungeon path is designed to be traversed by walking only (no jumping required), and surface entrance shafts reach all the way to the top so players can walk in and out.
  - Every 2x2 district with at least one room designates one room for a surface entrance shaft, including lower-level rooms, so deep dungeons remain reachable. Entrances have brick rims, sconces, and spiral steps.
  - Inset glowing braziers and crystal cubes are rendered as small fixtures instead of full glowing blocks.
- **Rich Lighting:**
  - Fullscreen procedural sky with a gradient dome, sun disc, atmospheric glow, and ACES tone mapping.
  - Directional sunlight, hemispheric sky ambient, per-face directional shaping, and stronger voxel ambient occlusion.
  - Minecraft-style skylight attenuation deepens caves; a cool cave ambient keeps shadow detail readable.
  - Up to 20 dynamic point lights gathered from nearby braziers, crystals and lava, plus a player torch that automatically brightens underground.
  - Warm, short-range underground fog for dungeon/cave depth; long aerial-perspective fog outdoors.
  - Stable water shading with a soft animated shimmer and sun glint, so the stepped voxel water columns still read as one smooth surface.
- **High-Performance Multi-Threading:**
  - Background terrain generation and CPU face culling on worker threads (`std::jthread`).
  - Thread-safe completed mesh queue.
  - Stutter-free chunk uploads: the main render thread uploads up to 8 meshes per frame to `ID3D11Buffer`s.
- **Seamless Chunk Boundaries:**
  - Neighbour voxel density evaluated deterministically across chunk seams.
  - Water-to-air and solid-to-water boundary face emission.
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

### Development spawn override

For screenshots and world inspection the camera can be placed from the command line:

```powershell
.\build\Release\VoxWorld.exe --pos=0,68,4 --look=180,32
```

`--pos` is `x,y,z` in world coordinates; `--look` is `yaw,pitch` in degrees
(positive pitch looks down). Without arguments the game starts above the
spawn river valley.

---

## Project Structure

```text
VoxWorld/
|-- CMakeLists.txt              # CMake build configuration
|-- LICENSE                     # MIT License
|-- README.md                   # Project documentation
|-- .gitignore                  # Git ignore rules
|-- shaders/
|   |-- VertexShader.hlsl       # Terrain vertex shader (pos, normal, color, AO, skylight, material)
|   |-- PixelShader.hlsl        # Terrain pixel shader (sun, sky, AO, point lights, water, fog)
|   |-- SkyVertexShader.hlsl    # Fullscreen sky triangle vertex shader
|   `-- SkyPixelShader.hlsl     # Procedural sky gradient, sun disc and glow
`-- src/
    |-- Main.cpp                # Win32 entry point, raw input, main game loop
    |-- Renderer.h / .cpp       # DirectX 11 device, sky pass, shaders, constants, lights
    |-- Camera.h / .cpp         # 6-DOF camera with view/projection matrix calculation
    |-- Chunk.h / .cpp          # Chunk voxel data, terrain fill, face-culled mesh builder
    |-- WorldManager.h / .cpp   # Chunk streaming, thread dispatch, light gathering
    |-- WorldNoise.h            # Terrain, rivers, caves and dungeon generator
    |-- ThreadPool.h            # Multi-worker thread pool using std::jthread
    `-- FastNoiseLite.h         # Single-header procedural noise library
```

---

## World Generation Notes

- **River surface:** the warped river field's gradient is used to estimate the nearest centreline point. The terrain height there becomes the local water level, and the channel is carved relative to that level. This is what prevents the old "staircase" river and floating water walls.
- **River width/depth:** local relief is measured from the smooth (un-terraced) landscape. Flat ground widens the channel and floodplain; steep ground narrows it into a rocky gorge; high altitude reduces it to an alpine stream.
- **Dungeon layout:** each 44x44 cell has a 62% chance of a room. Cells are grouped into 2x2 districts that share a floor depth, so corridors line up. Rooms are only sealed if there is at least a few blocks of rock above them; otherwise they are skipped locally to avoid breaking the surface.
- **Dungeon access:** every room has a helical stair shaft down to the deep caves. Each 2x2 district also picks one existing room for a lined surface entrance shaft (lower levels included), complete with a brick/cobble rim, and the central 3x3 column is open from the surface down to the room, so every dungeon can be walked into and out of. Only underwater or river-adjacent columns are skipped to avoid flooding.
- **Cave access:** cave tunnels may breach the surface wherever they come close to it and the entrance-noise field is positive. This is localized to noise peaks so it creates cave mouths instead of open-pit chasms.
- **Caves + dungeons:** dungeon bricks are resolved before cave carving, so caves cannot erode dungeon walls. The two systems meet at doorway-like tunnel intersections.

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
2. Select **Open a local folder** and choose the **VoxWorld** root directory.
3. CMake will configure automatically.
4. Select `VoxWorld.exe` as the startup item and build/run with **Release** or **Debug**.

---

## License

This project is licensed under the [MIT License](LICENSE).
FastNoiseLite is licensed under the MIT License by Jordan Peck (Auburn).
