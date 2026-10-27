# VoxWorld

**Version 0.1.0** · 2026-10-27 · [CHANGELOG](CHANGELOG.md)

A minimal, high-performance C++20 infinite voxel terrain engine built with
**DirectX 11**, **FastNoiseLite** and a **multi-threaded chunk streaming
pipeline**.

The world is a terraced voxel landscape: flat one-block plateaus, rolling
plains, rounded ridges and snow-capped mountains, covered in MagicaVoxel trees,
grass, flowers and rocks.  Everything is generated procedurally — no external
textures, models or shader files.

---

## Highlights

- **Infinite terraced terrain:** 16 x 256 x 16 chunks streamed around the
  camera.  Generation is deterministic, so neighbouring chunks agree exactly
  at their seams.
- **Terraced landscape:**
  - Flat one-block plateaus with grassy-lipped risers, so every vertical step
    matches the movement physics.
  - Broad rolling plains, rounded ridges and high snow-capped mountains.
  - Per-face surface materials: grass tops and lips, earthy undersides,
    exposed stone on steep slopes, and snowy caps with rocky flanks.
  - Continuous surface colour: grass, stone and snow palettes blend by weight,
    so biome edges are gradients instead of hard lines.
  - Large climate patches drift grass from deep forest green through vivid
    meadow to dry golden savanna.
- **Voxel foliage:**
  - Trees grow on a 12-block lattice (small, medium, large and XL broadleaf,
    plus stumps); crowns are closed and never cross their cell.
  - Grass tufts, blooming grass, flowers, plants, bushes and rocks are placed
    per column on grass (rocks also on gravel).
  - Props are rigid, so a model is only placed where its whole footprint sits
    on flat ground; near/far LOD drops small props but never rescales.
- **Lighting and sky:**
  - Fullscreen procedural sky with a gradient dome, sun disc, atmospheric
    glow, stars and a moon.
  - Chunked voxel cloud banks that drift and tile endlessly around the camera.
  - A slow day/night cycle (10 real minutes per day) drives sun/moon
    direction, sunrise/sunset colour, ambient strength, fog and torch strength.
  - Directional sunlight, hemispheric sky ambient, per-face shaping, softened
    voxel ambient occlusion and a grassy-lip treatment on terrace sides.
  - ACES tone mapping plus a saturation / S-curve / split-tone grade.
- **High-performance multi-threading:**
  - Background terrain generation, CPU face culling and both foliage LOD
    meshes on worker threads (`std::jthread`).
  - Thread-safe completed-mesh queue and distance-pooled chunk lifetime.
  - Up to 24 mesh uploads per frame on the render thread; chunks well behind
    the camera are culled and far chunks are unloaded.
  - Uncapped presentation by default (`Present(0, 0)`), with `--vsync`
    available for a tear-free run.
- **6-DOF freecam:** smooth first-person camera using Win32 Raw Input
  (`WM_INPUT`) and WASD keys.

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
desktop stays usable.  Launch with `--noinput` to prevent capture entirely.

---

## Building and running

### Prerequisites

- **OS:** Windows 10 / 11 (64-bit)
- **Compiler:** MSVC with C++20 support (Visual Studio 2022 recommended)
- **Build system:** CMake 3.20 or newer
- **Graphics API:** DirectX 11 compatible GPU and the Windows SDK

### Command line

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
.\build\Release\VoxWorld.exe
```

### Visual Studio 2022

1. Open Visual Studio 2022.
2. Select **Open a local folder** and choose the **VoxWorld** root directory.
3. CMake will configure automatically.
4. Select `VoxWorld.exe` as the startup item and build/run with **Release**.

---

## Command line options

| Flag | Effect |
|------|--------|
| `--pos=x,y,z` | Starting camera position |
| `--look=yaw,pitch` | Starting orientation in degrees (positive pitch looks down) |
| `--time=hours` | Starting time of day (0-24) |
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

Examples:

```powershell
.\build\Release\VoxWorld.exe --headless --tour
.\build\Release\VoxWorld.exe --headless --benchmark --benchframes=600
.\build\Release\VoxWorld.exe --headless --pos=0,80,40 --look=178,10 --time=12 --shot=forest.bmp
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

---

## World probe and checks (optional)

The QA tools are **opt-in** and excluded from the normal build.  They compile
into `build/qa/<config>/`, never next to the game, so `build/Release/` contains
only `VoxWorld.exe`.

```powershell
cmake -S . -B build -DVOX_BUILD_QA_TOOLS=ON
cmake --build build --config Release --target WorldProbe ChunkCheck
```

`WorldProbe` samples the same deterministic generator as the game:

```powershell
.\build\qa\Release\WorldProbe.exe 0 40        # column summary at x=0, z=40
.\build\qa\Release\WorldProbe.exe 0 62 40     # one block plus the column
```

It prints the terraced height, slope, highland factor and the top blocks of a
column, which is the fastest way to check a world coordinate without a
screenshot.

`ChunkCheck` is the regression check for the generator/mesher contract.  It
generates and meshes a block of chunks on N threads, then compares every stored
block against the generator's own answer:

```powershell
.\build\qa\Release\ChunkCheck.exe 8
```

It must report `mismatched_blocks=0`.  A mismatch means the mesher can cull a
face against a block that is not really there, which shows up in game as a
one-block hole in a terrain wall.

Turn the option back off (or delete `build/`) before shipping; the tools are
development-only.

---

## Assets

Everything needed to build, run and regenerate the art is in this repository —
there are no external folders or downloads.

| Asset | Location | Loaded at runtime? |
|---|---|---|
| MagicaVoxel foliage sources (32 `.vox`) | `assets/foliage/vox/` | No — bake input only |
| Baked foliage models | `src/world/FoliageAssets.h` | Yes, compiled into the exe |
| Block textures (9 x 16x16 slices) | `src/render/TextureAtlas.cpp` | Generated at startup |
| Shaders (HLSL) | `src/render/Shaders.h` | Compiled at startup |

To change a tree, flower or rock, edit the `.vox` file under `assets/`, then
regenerate the header:

```powershell
python tools/bake_foliage.py
```

The baker defaults to `assets/foliage/vox`; pass another directory as the
first argument to bake a different pack.  It writes
`src/world/FoliageAssets.h`, which is the only foliage file the game reads.

The foliage models come from the **Voxel Foliage Asset Pack** by
[Mango Voxel](https://mangovoxel.itch.io) and are used under that pack's terms,
except `tree_stump.vox`, whose origin is unverified.  The per-file inventory in
[assets/README.md](assets/README.md) records exactly which model came from
where; [THIRD_PARTY.md](THIRD_PARTY.md) lists every third-party asset and
library with its source and licence.

---

## Project structure

```text
VoxWorld/
|-- CMakeLists.txt              # CMake build configuration
|-- VERSION                     # Project version (single source of truth)
|-- CHANGELOG.md                # Release notes
|-- LICENSE                     # MIT License
|-- README.md                   # Project documentation
|-- ARCHITECTURE.md             # Module map, invariants, QA workflow
|-- THIRD_PARTY.md              # Third-party assets and libraries, with terms
|-- .gitignore
|-- assets/
|   `-- foliage/vox/            # MagicaVoxel source models (bake input only)
|-- tools/
|   |-- WorldProbe.cpp          # Headless terrain probe (console target)
|   |-- ChunkCheck.cpp          # Multi-threaded generator/mesher consistency check
|   `-- bake_foliage.py         # Regenerates world/FoliageAssets.h from assets/
`-- src/
    |-- app/
    |   |-- Main.cpp            # Win32 entry point, raw input, QA modes
    |   `-- Camera.h / .cpp     # 6-DOF camera
    |-- core/
    |   `-- ThreadPool.h        # std::jthread worker pool
    |-- render/
    |   |-- Renderer.h / .cpp   # D3D11 device, frame constants, draw, clouds
    |   |-- Shaders.h           # ALL HLSL, as constexpr string literals
    |   `-- TextureAtlas.cpp    # Procedural 9-slice block texture array
    |-- world/
    |   |-- BlockType.h         # The block enum (solid cubes only)
    |   |-- BlockPalette.h/.cpp # Per-block and blended surface colours
    |   |-- TerrainGenerator.h/.cpp  # Height, slope, surface block sampling
    |   |-- Chunk.h/.cpp        # Chunk storage, terrain fill, foliage placement
    |   |-- ChunkMesh.cpp      # Face culling, AO, vertex emission
    |   |-- Foliage.h/.cpp      # MagicaVoxel prop placement and meshing
    |   |-- FoliageAssets.h     # GENERATED by tools/bake_foliage.py
    |   `-- WorldManager.h/.cpp # Chunk streaming, worker dispatch, GPU upload
    `-- third_party/
        `-- FastNoiseLite.h     # Single-header procedural noise library
```

---

## World generation notes

- **Terracing:** the landscape height is snapped to one-block plateaus, and the
  final height is snapped again after shaping, so vertical changes default to a
  single block.
- **Surface materials:** grass on the top block, dirt below it, stone on steep
  or high ground, gravel in the lowest basins, snow above ~82 blocks with stone
  flanks.
- **Surface colour:** grass, stone and snow palettes are mixed by continuous
  weights instead of switching at thresholds; grass also carries large climate
  patches from deep green to dry gold.
- **Trees:** one tree per 12x12 cell, chosen deterministically from the cell
  hash.  A tree is rejected unless its whole footprint sits on flat grass, so
  crowns cannot float over terraces.
- **Ground cover:** grass, flowers, plants, bushes and rocks are placed per
  column on grass; rocks may also sit on gravel.  A model is rejected when any
  footprint corner differs in height by more than one block.
- **Solid interior invariant:** no block below the surface is ever air, and the
  surface block itself is never air.  This replaces the old cave/dungeon
  carve-outs and prevents see-through holes in terrace walls.
- **Streaming:** distance fog ends at 190 blocks, inside the loaded radius, so
  chunks always finish loading well before they emerge from the haze.  Fog
  colour is derived from the sky horizon colour every frame.

---

## Versioning

`VERSION` is the single source of truth: CMake reads it into the project
version and passes it to the game, which shows it in the window title.  When
cutting a release, bump `VERSION`, add a dated entry to
[CHANGELOG.md](CHANGELOG.md) and update the line at the top of this README.
The current `0.1.0` / 2026-10-27 values are placeholders for the first cut.

## Branches

- **`main`** — current engine; this is the only maintained branch.
- **`legacy`** — frozen snapshot of the pre-refactor engine (rivers, caves,
  dungeons and water still present).  Kept for reference only.

---

## License

The source code is licensed under the [MIT License](LICENSE).

Third-party content keeps its own terms: the foliage models are mostly from
the **Voxel Foliage Asset Pack** by [Mango Voxel](https://mangovoxel.itch.io)
(see the inventory for the one unverified file), and FastNoiseLite is MIT by
Jordan Peck (Auburn).  See [THIRD_PARTY.md](THIRD_PARTY.md) for the complete
list.
