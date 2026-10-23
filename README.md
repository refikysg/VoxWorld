# VoxWorld

<<<<<<< HEAD
A minimal, high-performance C++20 infinite voxel terrain engine built with **DirectX 11**, **FastNoiseLite**, and a **multi-threaded chunk streaming pipeline** inspired by *Cube World*, *Minecraft* and *Veloren*.

---

## Highlights

`--headless --tour` renders the whole eight-stop showcase into the current
directory; no screenshots are stored in the repository.

| Terraced forests, rivers and autumn trees | Glowing mushroom grottoes |
|---|---|
| Lit dungeon halls and walkable entrance stairs | Sunset and moonlit nights |

### Art direction

The visual target is Cube World's saturated, readable voxel fantasy: warm autumn trees, dense grass and flower cover, 16x16 pixel-art block detail, chunky white clouds, glowing underground biomes and torch-lit sandstone dungeons. References used for direction only:

- [Cube World Wiki](https://cubeworld.fandom.com/wiki/Cube_World_Wiki)
- [Cube World gallery](https://cubeworld.fandom.com/wiki/Cube_World#Gallery)
- [Cube World screenshot category](https://cubeworld.fandom.com/wiki/Category:Screenshots)
- [Wollay's development blog](https://wollay.com)

No Cube World or Veloren art files are copied into this repository. All block textures, foliage sprites and the crosshair are generated procedurally in code (or drawn as simple geometry), so the project stays self-contained and safe to redistribute.
=======
A minimal, high-performance C++20 infinite voxel terrain engine built with **DirectX 11**, **FastNoiseLite**, and a **multi-threaded chunk streaming pipeline** inspired by *Cube World* and *Minecraft*.
>>>>>>> parent of be36049 (Veloren-inspired cave biomes, forests, and dungeon overhaul)

---

## Features

- **Infinite Procedural World:** Chunk-based architecture (16 x 256 x 16 voxels) streamed around the player, with deterministic generation so chunks agree perfectly at their seams.
- **Cube World-Inspired Art Pass:**
  - A procedural **20-layer 16x16 texture array** supplies per-block pixel-art detail for grass, dirt, stone, sand, wood, leaves, brick, moss and more. No external texture files are needed.
  - Alpha-tested **grass tufts and wildflowers** as crossed quads, with dense ground cover and biome-driven grass colour patches.
  - **Green, autumn-orange and dark-pine forests** with closed layered canopies and trunks that stop at the crown, plus a small Cube World-style white crosshair.
  - Real **voxel cloud geometry**: interlocking white cuboids with pale blue undersides, drifting over a saturated sky; warm sunset and moonlit night lighting.
- **Cube World Style Landscape:**
<<<<<<< HEAD
  - Flat one-block plateaus with grassy-lipped risers, so every vertical step matches standard movement physics.
  - Broad, rolling plains, wide river valleys, rounded ridges and snow-capped mountains.
  - Per-face surface materials: grass tops and lips, earthy undersides, exposed stone on steep slopes, snowy caps with rocky flanks.
  - **Overworld forests:** deterministic broadleaf, autumn and pine trees, plus alpha-tested grass tufts and wildflowers. Tree crowns never cross their 14x14 cell, and every crown layer is closed around the trunk, so generation stays seamless and cheap.
=======
  - Broad, rolling grassy plains and wide valleys.
  - Softly stepped plateaus, rounded ridges, and snow-capped mountains.
  - Per-face surface materials: grass tops, earthy sides, exposed stone on steep slopes, snowy caps with rocky flanks.
>>>>>>> parent of be36049 (Veloren-inspired cave biomes, forests, and dungeon overhaul)
- **Landscape-Adaptive Rivers:**
  - Long, winding river networks carved from a warped zero-contour noise field.
  - Water surfaces are derived from the nearest **centreline** terrain height and rendered from shared per-corner heights, so rivers and lakes form a continuous, crack-free sheet instead of a staircase of block tops.
  - Only top water faces are emitted; blue side walls and white shoreline seams are gone. A shallow submerged sand shelf lets the surface meet the beach without a retaining wall.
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
<<<<<<< HEAD
  - There is no block breaking or placing: every dungeon path is designed for walking only (no jumping required), and entrance shafts contain a walkable spiral stair from the surface down to the room.
  - Dungeon carving now runs above the terrain surface as well as below it, and room roofs are two voxels thick, so water and sky can no longer show through a hall ceiling.
  - Every 2x2 district with at least one room designates one room for a surface entrance shaft, including lower-level rooms. Entrances have brick rims, wall sconces and a walkable spiral stair; only waterlogged sites are skipped.
  - Inset glowing braziers, crystals and mushrooms are rendered as small fixtures instead of full glowing blocks.
- **Rich Lighting:**
  - Fullscreen procedural sky with a gradient dome, sun disc, atmospheric glow, stars and a moon, plus a separate camera-following mesh of chunky voxel clouds, all ACES tone mapped.
  - A slow **day/night cycle** (10 real minutes per day) drives sun/moon direction, sunrise/sunset colour, ambient strength, fog colour and night-time torch strength.
  - Directional sunlight, hemispheric sky ambient, per-face shaping, softened voxel ambient occlusion and a grassy-lip treatment on terrace sides.
  - Skylight attenuation deepens caves; a neutral cave ambient keeps stone readable.
  - Up to 20 dynamic point lights gathered from nearby braziers, crystals, mushrooms, lava and the player torch.
=======
  - There is no block breaking or placing: every dungeon path is designed to be traversed by walking only (no jumping required), and surface entrance shafts reach all the way to the top so players can walk in and out.
  - Every 2x2 district with at least one room designates one room for a surface entrance shaft, including lower-level rooms, so deep dungeons remain reachable. Entrances have brick rims, sconces, and spiral steps.
  - Inset glowing braziers and crystal cubes are rendered as small fixtures instead of full glowing blocks.
- **Rich Lighting:**
  - Fullscreen procedural sky with a gradient dome, sun disc, atmospheric glow, and ACES tone mapping.
  - Directional sunlight, hemispheric sky ambient, per-face directional shaping, and stronger voxel ambient occlusion.
  - Minecraft-style skylight attenuation deepens caves; a cool cave ambient keeps shadow detail readable.
  - Up to 20 dynamic point lights gathered from nearby braziers, crystals and lava, plus a player torch that automatically brightens underground.
>>>>>>> parent of be36049 (Veloren-inspired cave biomes, forests, and dungeon overhaul)
  - Warm, short-range underground fog for dungeon/cave depth; long aerial-perspective fog outdoors.
  - Stable water shading with a soft animated shimmer and sun glint, so the stepped voxel water columns still read as one smooth surface.
- **High-Performance Multi-Threading:**
  - Background terrain generation and CPU face culling on worker threads (`std::jthread`).
  - Thread-safe completed mesh queue and distance-pooled chunk lifetime.
  - Stutter-free chunk uploads: the main render thread uploads up to 8 meshes per frame to `ID3D11Buffer`s, while far chunks are culled and unloaded.
  - **Uncapped presentation by default** (`Present(0, 0)`), with `--vsync` available for a tear-free 60 Hz run. The hidden reference benchmark measured **444 FPS at 1600x900 with 613 chunks loaded and 0 pending**.
- **Seamless Chunk Boundaries:**
  - Neighbour voxel density evaluated deterministically across chunk seams.
  - Water corners are sampled in world space, so adjacent chunks agree exactly on the surface height.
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
| `Left Click` | Capture the mouse for look; the cursor is never captured until you click |
| `Escape` | Exit game |

The cursor is released automatically on Alt-Tab, minimize or focus loss, so the
desktop stays usable. Launch with `--noinput` to prevent capture entirely.

### Development spawn override

For screenshots and world inspection the camera can be placed from the command line:

```powershell
.\build\Release\VoxWorld.exe --pos=0,68,4 --look=180,32
```

`--pos` is `x,y,z` in world coordinates; `--look` is `yaw,pitch` in degrees
<<<<<<< HEAD
(positive pitch looks down); `--time` sets the starting hour (0-24).

Additional QA helpers:

| Flag | Effect |
|------|--------|
| `--freeze` | Ignore movement input so the camera stays at `--pos` |
| `--shot=file.bmp` | Save the rendered frame to a BMP and exit |
| `--shotframes=320` | Number of frames to render before saving (default 500) |
| `--tour` | Warp through eight curated locations, saving `tour_XX_<name>.bmp`, then exit |
| `--headless` | Never show the window and never capture the mouse; safe for background QA |
| `--noinput` | Do not hide, clip or recenter the cursor |
| `--smoketest` | Initialize D3D, compile every shader, then exit |
| `--benchmark` | Render a fixed number of frames headlessly and write `benchmark.txt` |
| `--benchframes=300` | Frames measured by `--benchmark` (default 300) |
| `--vsync` | Present with vsync instead of the default uncapped presentation |

Example deterministic screenshot:

```powershell
.\build\Release\VoxWorld.exe --headless --tour
.\build\Release\VoxWorld.exe --headless --benchmark --benchframes=600
.\build\Release\VoxWorld.exe --pos=30,39.5,-75 --look=270,-5 --time=12 --shot=cave.bmp
```

The game releases the cursor whenever the window loses focus or is minimized.
Use `--headless` or `--noinput` if you want to keep using the desktop while a
run is in progress.

### In-game QA controls

| Key | Action |
|-----|--------|
| `F1` | Toggle the `/tp x y z` console (input is shown in the window title) |
| `F2` | Toggle camera freeze (useful after teleporting for screenshots) |
| `F6` | Warp to the next curated tour location |
| `F7` | Save `manual_shot.bmp` immediately |
| `F8` | Start/stop the automatic eight-stop screenshot tour |

The console accepts `/tp 100 80 -40`, `100,80,-40`, or `100 80 -40`.  The
camera is frozen after a teleport so the view remains stable while chunks
stream in.

### World audit tool

`WorldAudit.exe` is a headless QA build that samples the same deterministic
generator as the game:

```powershell
cmake --build build --config Release --target WorldAudit
.\build\Release\WorldAudit.exe
```

It reports dungeon entrance shafts, room archetypes, corridor/doorway
clearance, cave-biome populations, tree-silhouette integrity, dungeon water
leaks, and coordinates for manual inspection.  `WorldAudit.exe --probe X Z Y`
prints the local terrain/room context and a block map around a point.
=======
(positive pitch looks down). Without arguments the game starts above the
spawn river valley.
>>>>>>> parent of be36049 (Veloren-inspired cave biomes, forests, and dungeon overhaul)

---

## Project Structure

```text
VoxWorld/
|-- CMakeLists.txt              # CMake build configuration
|-- LICENSE                     # MIT License
|-- README.md                   # Project documentation
|-- .gitignore                  # Git ignore rules
<<<<<<< HEAD
|-- tools/
|   `-- WorldAudit.cpp          # Headless generator audit (entrances, walkability, cave biomes)
=======
|-- shaders/
|   |-- VertexShader.hlsl       # Terrain vertex shader (pos, normal, color, AO, skylight, material)
|   |-- PixelShader.hlsl        # Terrain pixel shader (sun, sky, AO, point lights, water, fog)
|   |-- SkyVertexShader.hlsl    # Fullscreen sky triangle vertex shader
|   `-- SkyPixelShader.hlsl     # Procedural sky gradient, sun disc and glow
>>>>>>> parent of be36049 (Veloren-inspired cave biomes, forests, and dungeon overhaul)
`-- src/
    |-- Main.cpp                # Win32 entry point, raw input, main game loop
    |-- Renderer.h / .cpp       # DirectX 11 device, embedded HLSL (terrain, sky, clouds, crosshair), constants, lights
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
<<<<<<< HEAD
- **Dungeon layout:** each 44x44 cell has a 62% chance of a room. Cells are grouped into 2x2 districts that share a floor depth. Rooms are only sealed if there is enough rock above them; otherwise they are skipped locally to avoid breaking the surface.
- **Dungeon corridors:** each room carves a straight run from its wall to the cell boundary, plus a shared connector at that boundary. The connector spans the offset between the two rooms' centre lines, forming an L-shaped path. Corridors are resolved after room shells, so a neighbouring room's corridor can cut a real doorway through a wall.
- **Dungeon access:** every room has a helical stair shaft down to the deep caves. Each 2x2 district also picks one existing room for a lined surface entrance shaft (lower levels included), complete with a brick/cobble rim and a walkable spiral stair. The central 3x3 well stays open; the stair ring is carved on its perimeter.
- **Cave biomes:** `caveBiomeNoise` selects the ecology while depth gates it. Mossy grottoes sit near the surface, mushroom forests in the middle, crystal vaults deeper and ember chambers at the bottom. Props are only placed on actual cave-floor cells (a solid block below) and never within eight blocks of the surface.
- **Cave access:** cave tunnels may breach the surface wherever they come close to it and the entrance-noise field is positive. This is localized to noise peaks so it creates cave mouths instead of open-pit chasms.
- **Caves + dungeons:** dungeon bricks are resolved before cave carving, so caves cannot erode dungeon walls. Corridor lanes are resolved before shells, so doorways and junctions stay open.
- **Water integrity:** a water column is only emitted when its supporting terrain top is solid. Only top faces are meshed, and their four corners share world-sampled surface heights with neighbouring chunks. A submerged shore shelf removes sand ribs and blue retaining walls.
- **Trees:** a tree is rejected unless its whole 14x14 cell is within 2.5 blocks of the anchor height, so crowns cannot float over cliffs. Broadleaf and pine crowns are closed at every layer and the trunk stops below the canopy.
- **Dungeons:** rooms are only built when the centre and four footprint corners are buried. Entrance eligibility is cached per room (not per perimeter column), and the perimeter stair ring is carved from the room floor to the surface. Dungeon sampling also runs just above the terrain and room roofs are two blocks thick.
- **Clouds:** a 1024-block tile of interlocking cuboids is translated to follow the camera; no per-frame cloud generation or raymarching is required.
- **Streaming:** distance fog ends at 228 blocks, just past the 224-block chunk boundary, and chunks well behind the camera are skipped with a dot-product test.
- **Terracing:** `terraced` snaps the landscape to flat one-block plateaus, and the final height is snapped again after river carving. Vertical changes therefore default to a single block, matching movement physics.
=======
- **Dungeon layout:** each 44x44 cell has a 62% chance of a room. Cells are grouped into 2x2 districts that share a floor depth, so corridors line up. Rooms are only sealed if there is at least a few blocks of rock above them; otherwise they are skipped locally to avoid breaking the surface.
- **Dungeon access:** every room has a helical stair shaft down to the deep caves. Each 2x2 district also picks one existing room for a lined surface entrance shaft (lower levels included), complete with a brick/cobble rim, and the central 3x3 column is open from the surface down to the room, so every dungeon can be walked into and out of. Only underwater or river-adjacent columns are skipped to avoid flooding.
- **Cave access:** cave tunnels may breach the surface wherever they come close to it and the entrance-noise field is positive. This is localized to noise peaks so it creates cave mouths instead of open-pit chasms.
- **Caves + dungeons:** dungeon bricks are resolved before cave carving, so caves cannot erode dungeon walls. The two systems meet at doorway-like tunnel intersections.
>>>>>>> parent of be36049 (Veloren-inspired cave biomes, forests, and dungeon overhaul)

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
