# Handoff — 2026-10-27

State of the repository for the next session.  Everything below was verified
on this date; `main` is clean and pushed.

> **Later on 2026-10-27:** a voxel-lighting refactor is in the working tree,
> **uncommitted**.  It replaces the directional-sun/ambient shading with the
> classic two-channel 0-15 light model, adds Torch/Glowstone and block editing,
> and adds `LightCheck`.  See §9 for the files, checks and follow-ups.  The
> rest of this document still describes the tagged `v0.1.0` state.

---

## 1. Repo state

| Item | Value |
|---|---|
| Remote | `https://github.com/refikysg/VoxWorld.git` (private) |
| Working branch | `main` (this handoff file is the latest commit) |
| Tag | `v0.1.0` @ `d33e99b` (a few doc commits behind `main`; code unchanged since) |
| Frozen old version | `legacy` @ `7e39cb8` — the pre-refactor engine with rivers, caves, dungeons and water |
| Deleted | `refactor/cleanup` (local and remote) |

Working tree is clean.  `build/` is the only ignored path.

Version and dates are **placeholders**: `0.1.0` / 2026-10-27 in `VERSION`,
`CHANGELOG.md` and the README header.  When cutting the next release, bump all
three together and move the tag (`git tag -f -a v0.2.0 … && git push --force
origin v0.2.0`).

---

## 2. What changed in this session

1. **Removed the four disabled systems** — stairs, dungeons, caves, rivers and
   water — plus every block type, shader branch and light path only they used.
   `WorldNoise.h` (1,590 lines) became `TerrainGenerator.h/.cpp` (184 lines).
2. **Reorganized the world code** — `BlockType.h`, `BlockPalette.*`,
   `TerrainGenerator.*` split out; `Chunk.cpp` and `ChunkMesh.cpp` trimmed to
   generation and meshing respectively.
3. **Fixed a real rendering bug** — the terrain sample memo was shared by all
   worker threads without synchronisation, which displaced columns and culled
   faces over air (isolated one-block sky holes in walls).  It is now
   `thread_local`; regression tool `ChunkCheck` was added for it.
4. **QA tooling** — `WorldProbe` and `ChunkCheck` are opt-in
   (`-DVOX_BUILD_QA_TOOLS=ON`), build into `build/qa/<config>/`, and are
   excluded from the default build.
5. **Assets** — the 32 `.vox` sources now live in `assets/foliage/vox/`
   (previously only on the Desktop).  `tools/bake_foliage.py` defaults to them
   and reproduces `FoliageAssets.h` byte-for-byte.
6. **Attribution** — `THIRD_PARTY.md` plus a per-file inventory in
   `assets/README.md`.  All 32 models are byte-identical to Mango Voxel's
   Voxel Foliage Asset Pack folder; the tree stump is a pack extra that the
   itch page does not list.
7. **Versioning and branches** — `VERSION`, `CHANGELOG.md`, version in the
   window title, `v0.1.0` tag, old `main` preserved as `legacy`.

---

## 3. Layout

```text
src/
  app/       Main.cpp, Camera.*
  core/      ThreadPool.h
  render/    Renderer.*, Shaders.h, TextureAtlas.cpp
  world/     BlockType.h, BlockPalette.*, TerrainGenerator.*,
             Chunk.*, ChunkMesh.cpp, Foliage.*, FoliageAssets.h,
             WorldManager.*
  third_party/FastNoiseLite.h
assets/foliage/vox/    32 .vox sources (bake input only)
tools/                 WorldProbe.cpp, ChunkCheck.cpp, bake_foliage.py
```

Full module map and invariants: [ARCHITECTURE.md](ARCHITECTURE.md).

---

## 4. Build and run

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
.\build\Release\VoxWorld.exe
```

Default build must be **0 errors, 0 warnings** at `/W4`.  It produces only
`build/Release/VoxWorld.exe` — no QA binaries.

```powershell
# shader/device check, no window
.\build\Release\VoxWorld.exe --headless --smoketest

# eight-stop screenshot tour
.\build\Release\VoxWorld.exe --headless --tour

# one view
.\build\Release\VoxWorld.exe --headless --pos=0,80,40 --look=178,10 --time=12 `
    --shot=forest.bmp --shotframes=60
```

QA tools (opt-in):

```powershell
cmake -S . -B build -DVOX_BUILD_QA_TOOLS=ON
cmake --build build --config Release --target WorldProbe ChunkCheck
.\build\qa\Release\WorldProbe.exe 0 40
.\build\qa\Release\ChunkCheck.exe 8      # must print mismatched_blocks=0
```

Launch note: starting the exe through `Start-Process` (ShellExecute) triggers
Windows' "unknown publisher" dialog.  From scripts, start it with
`System.Diagnostics.ProcessStartInfo` and `UseShellExecute = false`.

---

## 5. Invariants — do not regress

1. No block below the surface is ever air; the surface block is never air.
2. A face is emitted only when the neighbour is air (no invisible culling
   blocks).
3. Generation is a pure function of position + seed.  **Any cache of terrain
   samples must be per thread** — a shared memo is what caused the hole bug.
4. Foliage is owned by the 16-block cell containing its minimum corner.
5. `bake_foliage.py` output must be committed with any `.vox` change.

---

## 6. Known issues / next steps

- **No player physics.**  The camera is a freecam; there is no collision,
  walking or swimming.  This is the largest missing feature.
- **Terrace risers** can read as dark slits from just below an edge.  They are
  steps, not holes; `AO_TABLE` in `ChunkMesh.cpp` is the dial if it bothers.
- **Asset terms.**  The pack page offers a free / name-your-own-price download
  but publishes no explicit licence text.  The repo is private; confirm
  redistribution rights with Mango Voxel before making it public.
- **Corn models** are baked but never placed by `PickSurfaceModel`.
- **Screenshot comparisons** are not pixel-exact: the day/night cycle advances
  with real frame time.  Use a tolerance or compare structure.
- Git prints `LF will be replaced by CRLF` on commits; harmless (autocrlf).
- `legacy` is intentionally frozen — do not merge it into `main`; it exists to
  recover the removed river/cave/dungeon implementations if ever needed.

---

## 7. Verification snapshot

| Check | Result |
|---|---|
| Clean Release build (game) | 0 errors, 0 warnings |
| `--headless --smoketest` | exit 0 |
| `ChunkCheck` 8 threads | 0 mismatches × 20 runs |
| `ChunkCheck` 16 threads | 0 mismatches × 12 runs |
| `--headless --tour` | 8/8 frames written |
| `bake_foliage.py` from `assets/` | reproduces header byte-for-byte |
| Repo assets vs pack folder | 32/32 SHA-256 match |

---

## 8. Suggested first actions next session

1. `git log --oneline -5` and `git status` — confirm you are on `main`.
2. Rebuild and run `--smoketest`; run `ChunkCheck` once if touching world code.
3. Pick from the backlog above (physics is the big one), or replace the
   placeholder version/date if preparing a real release.

---

## 9. Voxel lighting refactor (uncommitted, 2026-10-27 later session)

### What changed

- **Two-channel light model.**  Each air cell carries skylight and block light,
  0-15, packed as `sky << 4 | block`.  Core model: `src/world/VoxelLight.h/.cpp`.
  Per-chunk computation: `src/world/ChunkLight.cpp`.
- **Sky rule.**  Level 15 above the terrain; loses one per sideways/down step
  except a full-15 shaft falling straight down.  Opaque blocks stop both
  channels.  Verified by `LightCheck`.
- **Block emitters.**  `Torch` (14) and `Glowstone` (15) added to `BlockType`,
  with palette colours, texture slices 9/10 (atlas now 11 slices) and
  `BlockTexId` entries.
- **Smooth lighting.**  `ChunkMesh.cpp` averages the four air cells around each
  face vertex; `Vertex` now has `lightSky`/`lightBlock` instead of `skylight`.
  Foliage samples the light just above its base.
- **Shader.**  `Shaders.h` computes `max(block, sky * padding2.w)`, applies the
  per-face shade and AO, and tints block light warm.  The point-light loop,
  `MAX_POINT_LIGHTS` and the hand-held torch fill light are gone.  `CBPerFrame`
  gained the sky scale in `padding2.w`.
- **Editing.**  `WorldBlocks.h` is a copy-on-write edit overlay.
  `WorldManager::PlaceBlock` / `BreakBlock` update the overlay, relight the
  loaded 3x3 chunk neighbourhood and remesh it.  Left click breaks; right click
  places Torch (Shift: Glowstone).  Edits persist across chunk unload/reload.
- **Time of day.**  Only skylight is scaled (`skyLightScale` in
  `Renderer::BeginFrame`, ~0.30 at midnight to 1.0 at noon); block light is
  never scaled.  The sky palette is now driven by daylight rather than
  `keyLevel`, so night is dark navy instead of bright daytime blue.
- **QA.**  `--torch=x,y,z` places a torch after streaming settles; new
  `tools/LightCheck.cpp` checks the model and the chunk integration.
- **Fog.**  Removed the authored tint and the sun-haze term; `fogColor` is the
  exact sky-horizon expression and `Finish` uses the sky's 0.76 exposure, so
  distant terrain and the sky are the same colour at every time of day.
- **Depth shading.**  `AO_TABLE` is now 0.60 / 0.76 / 0.90 / 1.0.  Tree
  canopies bake a blurred footprint shade (`Chunk::BuildCanopyShade`) that
  multiplies skylight only, so the ground under trees is visibly darker while
  torches still light it.
- **Console.**  `app/Console.*` (log, history, commands) and
  `render/ConsoleOverlay.*` (GDI text panel uploaded as a dynamic texture,
  drawn with `kUiVS/kUiPS` and an alpha blend state).  Commands: `/time`,
  `/tp`, `/pos`, `/light`, `/chunks`, `/fog`, `/torch`, `/glowstone`,
  `/stone`, `/break`, `/shot`, `/version`, `/help`, `/clear`.  F1 toggles;
  typing is captured, the mouse is released, Up/Down walks history.
  `--console` opens it at startup and `--cmd="/time 18"` runs one command once
  the world has settled (used for the screenshot QA).
- **Art presets.**  `render/Presets.*` defines six looks — `vivid` (the old
  look, default), `pastel`, `cinematic`, `retro`, `alpine`, `noir`.  A preset
  carries the block `Palette`, sky/key-light/night colours, voxel light
  exponents and torch colour, tone curve (exposure/saturation/contrast), AO
  strength and cloud response.  The constants travel in `CBPerFrame`
  (`grade`, `lightShader`, `padding3`, `surface`, `extra`), so the terrain and
  sky shaders share one `Grade()` and cannot drift.
  `BlockPalette` is now data-driven (`SetActive` + `Version`);
  `WorldManager::RefreshPaletteChunks` remeshes up to 48 stale chunks per
  frame, nearest first, so switching restyles the visible world in ~1 s with
  no stall and without recomputing light.
  Console: `/preset` lists (active marked), `/preset <name>` switches
  (unique prefix OK).  CLI: `--preset=<id>`.  Scripts: `--cmd="preset noir |
  time 22 | torch"` chains with `|`.  Gallery: `docs/presets/`.

### Verification (this working tree)

| Check | Result |
|---|---|
| Release build | 0 errors, 0 warnings |
| `--headless --smoketest` | exit 0 |
| `LightCheck` | `checks=41 failures=0` |
| `ChunkCheck` 8 threads | `mismatched_blocks=0` |
| `--headless --tour` | 8/8 frames written |
| `--benchmark --benchframes=300` | ~1245 fps, 797 chunks |
| Console `--cmd="/time 18"` / `/light` / `/torch` | command output and placement verified in screenshots |
| Preset switch (`--preset=` and `/preset`) | all six rendered; gallery in `docs/presets/` |
| Scripted chain `--cmd="preset noir \| time 22 \| torch"` | runs all three; verified |
| Docs screenshots | `docs/lighting/{day,sunset,night-torch}.png` |

### Known gaps

- The relight is a bounded neighbourhood **recompute**, not the incremental
  add/remove BFS of the original games.  Same result, but more work per edit.
- No transparent blocks: every non-air block stops light.  A glass/water
  opacity table would be the next extension.
- Emitters are full opaque cubes, not torch-shaped props.
- No mobs/spawning; use `Chunk::GetBlockLight` / `GetSkyLight` if adding it.
- Canopy shade is baked per chunk from its own trees, so a tree straddling a
  chunk border can leave a small unshaded strip in the neighbour.
- The console overlay uses GDI and has no scrolling or tab completion; the log
  keeps the last 200 lines and the panel shows the last screenful.
- A preset switch only restyles the chunks it reaches (48/frame, nearest
  first); far loaded chunks keep the old palette until they stream back in.
- Preset colours are per-vertex, so a future per-block accent variation would
  need either a texture change or a second palette channel.

### Suggested commit split

1. `VoxelLight` + `ChunkLight` + `Chunk` light storage + `LightCheck`.
2. Vertex/shader/`BeginFrame` switch to the two channels.
3. Torch/Glowstone blocks + texture slices.
4. Editing overlay + input + relight/remesh.
5. Fog / AO / canopy shade.
6. Console overlay + commands.
7. Art presets (`Presets.*`, data-driven `BlockPalette`, shader uniforms).
8. Docs.
