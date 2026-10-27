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
- **Art presets:** six complete looks (palette, sky, light response, tone
  curve, AO) switchable live from the console with `/preset`.  Doing the same
  world in several styles is the fastest way to pick one.
- **Voxel lighting (block game model):**
  - Two independent 4-bit channels per air cell: **sky light** and **block
    light**, each 0-15.
  - Sky light is 15 above the terrain and spreads down/sideways losing one
    level per step, except a full-strength shaft falling straight down, which
    stays 15 to the ground.  Caves and overhangs go dark.
  - Block light comes from emitters: Torch (14) and Glowstone (15).  It loses
    one level per step and is stopped by any solid block.
  - Effective brightness is the larger of the two channels; only the sky
    channel is dimmed at night, so torches stay just as bright at midnight.
  - Per-vertex smooth lighting samples the four air cells around each face
    vertex.  Ambient occlusion is deliberately strong at cube corners, and tree
    canopies bake a soft footprint shadow on the ground beneath them (block
    light still passes, so a torch under a tree works).
  - Placing or breaking a block re-floods light only in the affected chunk
    neighbourhood (at most 3x3 chunks) and remeshes it.  Edits persist in a
    copy-on-write overlay and are re-applied when chunks stream back in.
- **Sky and atmosphere:**
  - Fullscreen procedural sky with a gradient dome, sun disc, atmospheric
    glow, stars and a moon.
  - Chunked voxel cloud banks that drift and tile endlessly around the camera.
  - A slow day/night cycle (10 real minutes per day) drives sun/moon
    direction, sunrise/sunset colour, night sky, fog and the sky-light scale.
  - Distance fog is the sky's horizon colour exactly — same expression, same
    tone curve — so it follows every sunset and night instead of staying a
    fixed daytime blue.
  - ACES tone mapping plus a saturation / S-curve / split-tone grade.
- **In-game console:** press `F1` for a Minecraft-style command panel
  (`/time`, `/tp`, `/light`, `/chunks`, `/torch`, `/shot`, ...), with history,
  coloured output and a debug light probe.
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
| `Left Click` | Capture the mouse; after capture, break the block under the crosshair |
| `Right Click` | Capture the mouse; after capture, place a Torch on the face under the crosshair |
| `Shift` + `Right Click` | Place a Glowstone (level 15) instead of a Torch (level 14) |
| `Ctrl` + `Right Click` | Place plain Stone, to build a roof or wall and cut off sky light |
| `F1` or `/` | Open/close the command console |
| `Escape` | Close the console, otherwise exit the game |

The cursor is released automatically on Alt-Tab, minimize or focus loss, so the
desktop stays usable.  Launch with `--noinput` to prevent capture entirely.

The first click only captures the mouse.  Once captured, left/right clicks edit
the world and the light flood fill updates the surrounding chunks immediately.
Block light is only visible where it beats the sky light: in daylight a surface
torch is washed out, while at night (or underground) it lights a warm radius.

---

## Console

Press `F1` (or `/`, which starts a command directly) for a Minecraft-style
command panel.  Typing is captured by the console, the mouse is released while
it is open, `Enter` runs the command, `Up`/`Down` walk the history and
`F1`/`Escape` close it.  A leading `/` is optional and commands are
case-insensitive.  Output is coloured: commands are echoed in amber, errors in
red.

![Command console](docs/console.png)

| Command | Effect |
|---|---|
| `/preset [name]` | List art presets, or switch to one (see below) |
| `/help` | List commands |
| `/time [0-24]` | Set the hour; also `day`, `noon`, `sunset`, `night`, `midnight`, `add <h>` |
| `/tp <x> <y> <z>` | Teleport the free camera |
| `/pos` | Print camera position and time |
| `/light` | Probe skylight/block light at the crosshair and camera cell |
| `/chunks` | Print loaded / pending / required chunk counts |
| `/fog <start> <end>` | Set fog distances (the colour always follows the sky) |
| `/torch` `/glowstone` `/stone` | Place that block on the face under the crosshair |
| `/break` | Break the block under the crosshair |
| `/shot [name.bmp]` | Save a screenshot |
| `/version` `/clear` | Build version / clear the log |

For automation, `--console` opens the panel at startup and
`--cmd="/time 18"` runs one command as soon as the world has settled (use the
quoted form for commands containing spaces).  Commands can be chained with
`|`: `--cmd="preset noir | time 22 | torch"`.

---

## Art presets

A preset is the whole look in one switch: block palette, sky and key-light
colours, the voxel light response (exponents, night floor, torch colour), the
tone curve (exposure, saturation, contrast), ambient-occlusion strength and
cloud response.  Styles are compared in the same world without restarting.

```
/preset            list every preset, active one marked
/preset noir       switch (a unique prefix such as "cin" also works)
```

| Preset | Look |
|---|---|
| `vivid` | Saturated sunny grade — the original engine look (default) |
| `pastel` | Soft pastel wash: lifted shadows, gentle saturation, hazy bright sky |
| `cinematic` | Deep shadows, teal shadow / warm highlight split, crisper light |
| `retro` | Retrowave: teal ground under a violet sky, hot amber torches |
| `alpine` | Cool, crisp, high-contrast daylight with neutral shadows |
| `noir` | Near-monochrome blue-grey, graphic contrast, bright warm light pools |

![Preset overview](docs/presets/overview.png)

Switching is live.  Palette changes are applied to the chunks in view over the
next frames (nearest first, a few dozen per frame), so the whole world restyles
in about a second without a stall; light-shader and tone-curve changes take
effect on the same frame.  From the command line, `--preset=<id>` picks the
look before the first frame is drawn.

![Switching a preset from the console](docs/presets/console-preset.png)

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
| `--torch=x,y,z` | QA hook: place a torch at this air coordinate once chunks settle |
| `--console` | Open the command console at startup |
| `--cmd="/time 18"` | Run console commands once chunks settle (`\|` chains several) |
| `--preset=<id>` | Start with an art preset (`vivid`, `pastel`, `cinematic`, `retro`, `alpine`, `noir`) |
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
| `F1` | Open/close the command console (see the Console section) |
| `F2` | Toggle camera freeze (useful after teleporting for screenshots) |
| `F6` | Warp to the next curated tour location |
| `F7` | Save `manual_shot.bmp` immediately |
| `F8` | Start/stop the automatic eight-stop screenshot tour |

Teleport with `/tp 100 80 -40` in the console; the camera stays where it is
put while chunks stream in.  `/time` changes the day/night cycle live, which is
the fastest way to check fog, the night sky and torch light.

---

## World probe and checks (optional)

The QA tools are **opt-in** and excluded from the normal build.  They compile
into `build/qa/<config>/`, never next to the game, so `build/Release/` contains
only `VoxWorld.exe`.

```powershell
cmake -S . -B build -DVOX_BUILD_QA_TOOLS=ON
cmake --build build --config Release --target WorldProbe ChunkCheck LightCheck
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

`LightCheck` is the regression test for the lighting model.  It checks the
flood fill on small synthetic volumes (open sky, roof shadow, sky shaft, torch
falloff, opaque wall, closing/opening a hole) and the chunk integration (sky
column, padded border agreement, a torch across a chunk seam, removal):

```powershell
.\build\qa\Release\LightCheck.exe      # prints checks=... failures=0
```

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
| Block textures (11 x 16x16 slices) | `src/render/TextureAtlas.cpp` | Generated at startup |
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
[Mango Voxel](https://mangovoxel.itch.io) and are used under that pack's terms.
The per-file inventory in [assets/README.md](assets/README.md) lists every
model and its pack category; [THIRD_PARTY.md](THIRD_PARTY.md) lists every
third-party asset and library with its source and licence.

---

## Project structure

```text
VoxWorld/
|-- CMakeLists.txt              # CMake build configuration
|-- VERSION                     # Project version (single source of truth)
|-- CHANGELOG.md                # Release notes
|-- HANDOFF.md                  # State and open items for the next session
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
|   |-- LightCheck.cpp          # Voxel light model + chunk integration check
|   `-- bake_foliage.py         # Regenerates world/FoliageAssets.h from assets/
`-- src/
    |-- app/
    |   |-- Main.cpp            # Win32 entry point, raw input, QA modes
    |   |-- Console.h / .cpp    # Command parser, log, history
    |   `-- Camera.h / .cpp     # 6-DOF camera
    |-- core/
    |   `-- ThreadPool.h        # std::jthread worker pool
    |-- render/
    |   |-- Renderer.h / .cpp   # D3D11 device, frame constants, draw, clouds
    |   |-- Presets.h / .cpp    # Art presets: palette, sky, light and grade
    |   |-- ConsoleOverlay.h/.cpp  # GDI text panel uploaded as a D3D texture
    |   |-- Shaders.h           # ALL HLSL, as constexpr string literals
    |   `-- TextureAtlas.cpp    # Procedural 11-slice block texture array
    |-- world/
    |   |-- BlockType.h         # The block enum (solid cubes + light emitters)
    |   |-- BlockPalette.h/.cpp # Data-driven palette, active one switchable
    |   |-- TerrainGenerator.h/.cpp  # Height, slope, surface block sampling
    |   |-- Chunk.h/.cpp        # Chunk storage, terrain fill, foliage placement
    |   |-- ChunkLight.cpp      # Per-chunk light volume (chunk + 16-block halo)
    |   |-- ChunkMesh.cpp       # Face culling, AO, smooth light, vertex emission
    |   |-- VoxelLight.h/.cpp   # Two-channel 0..15 light model and flood fill
    |   |-- WorldBlocks.h       # Copy-on-write placed/broken block overlay
    |   |-- Foliage.h/.cpp      # MagicaVoxel prop placement and meshing
    |   |-- FoliageAssets.h     # GENERATED by tools/bake_foliage.py
    |   `-- WorldManager.h/.cpp # Chunk streaming, worker dispatch, GPU upload, edits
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
  colour is the sky horizon colour exactly (same expression and exposure), so
  the fogged world blends into the sky at every time of day.

---

## Voxel lighting notes

- **Channels:** every air cell carries skylight and block light, each 0-15.
  The renderer uses `max(block, sky * nightScale)`, then applies ambient
  occlusion and the classic per-face shade.
- **Sky light:** 15 above the terrain.  It loses one level per sideways step
  and per step down *unless* the light is at full 15 and falls straight down,
  so an open shaft stays bright all the way to the floor.  A roof or a dug
  tunnel produces 0 below and a 15, 14, 13 ... gradient at the opening.
- **Block light:** Torch = 14, Glowstone = 15, and every solid block stops it.
  An emitter's light steps 14 -> 13 -> ... through air; a wall one block away
  cuts it completely.
- **Time of day:** only the sky channel is scaled (about 0.30 at midnight,
  1.0 at noon).  Block light is never scaled, so a torch is as bright in a dark
  cave at midnight as at noon; in daylight the sky channel overpowers it.
- **Updates:** place or break a block and the light is recomputed for the
  loaded chunks within 15 blocks (at most 3x3), then those chunks are
  remeshed.  Chunks that load later are lit on arrival and see the edit
  overlay, so builds and tunnels survive chunk unload/reload.
- **Emitters are blocks:** Torch and Glowstone are full opaque cubes with their
  own texture slices; right-click places a Torch, Shift+right-click a
  Glowstone.
- **Depth cues:** ambient occlusion is strong at cube corners and creases;
  tree canopies bake a soft ground shadow (skylight only, so torches still
  work underneath).  Fog is the sky's horizon colour exactly and uses the same
  tone curve, so it tracks dawn, sunset and night instead of staying a fixed
  blue.

| Day (sky 15 everywhere) | Sunset (sky light dimming) | Night, one torch |
|---|---|---|
| ![Daytime voxel lighting](docs/lighting/day.png) | ![Sunset sky light](docs/lighting/sunset.png) | ![Torch pool at night](docs/lighting/night-torch.png) |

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

Third-party content keeps its own terms: the foliage models are from the
**Voxel Foliage Asset Pack** by [Mango Voxel](https://mangovoxel.itch.io), and
FastNoiseLite is MIT by Jordan Peck (Auburn).  See
[THIRD_PARTY.md](THIRD_PARTY.md) for the complete list.
