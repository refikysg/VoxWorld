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
| Remote | `https://github.com/refikysg/VoxWorld.git` (**public** since 2026-12-07) |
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
5. **Procedural foliage** — the original MagicaVoxel pack (32 `.vox` files,
   baker and generated header) has been removed.  Every tree, bush, grass tuft,
   flower, plant, corn stage and rock is now generated at startup by
   `src/world/FoliageModels.cpp` from fixed seeds; there are no external art
   files and no third-party art terms.
6. **Attribution** — `THIRD_PARTY.md` now lists only FastNoiseLite.  The old
   pack attribution and `assets/README.md` are gone with the assets.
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
             Chunk.*, ChunkMesh.cpp, Foliage.*, FoliageModels.*,
             WorldManager.*
  third_party/FastNoiseLite.h
tools/                 WorldProbe.cpp, ChunkCheck.cpp, LightCheck.cpp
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
5. The procedural model library is deterministic: fixed seeds only, no
   `std::random_device`, no per-run variation.  Chunk seams and `ChunkCheck`
   depend on it.

---

## 6. Known issues / next steps

- **No player physics.**  The camera is a freecam; there is no collision,
  walking or swimming.  This is the largest missing feature.
- **Terrace risers** can read as dark slits from just below an edge.  They are
  steps, not holes; `AO_TABLE` in `ChunkMesh.cpp` is the dial if it bothers.
- **Asset terms.**  Resolved: there is no third-party art any more.  The
  MagicaVoxel pack, its baker and the generated header were removed; all models
  are procedural, so the repository can be published without an art licence.
- **Corn models** are generated but never placed by `PickSurfaceModel`.  Four
  growth stages exist in the library; adding a farm biome is a placement
  change.
- **Procedural detail.**  The generated crowns hold the old silhouette and
  palette, but a hand-authored model can still carry more small detail.  Add it
  in `FoliageModels.cpp` rather than reintroducing a model importer.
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
| `LightCheck` | `checks=41 failures=0` |
| Procedural foliage + `ChunkCheck` 8 threads | `mismatched_blocks=0` after the pack was deleted |

---

## 8. Suggested first actions next session

1. `git log --oneline -5` and `git status` — confirm you are on `main`.
2. Rebuild and run `--smoketest`; run `ChunkCheck` once if touching world code.
3. Pick from the backlog above (physics is the big one), or replace the
   placeholder version/date if preparing a real release.

---

## 10. Public release and licensing (2026-12-07)

The repository was made **public** and the legal footing tidied before the
flip (commit `29c462e`):

- `LICENSE` keeps MIT but now names the holder, "Refik Yaşaroğlu
  (refikysg)", instead of a bare year.
- `THIRD_PARTY.md` gained a **Write access** clause (contributions are under
  the MIT terms; there is no CLA) and a **history note**: the MagicaVoxel
  *Voxel Foliage Asset Pack* (`assets/`, `FoliageAssets.h`) is still inside
  history and on `legacy` before `a79c55f`.  It has no separate licence, so
  do **not** redistribute a build or archive made from those revisions.  If
  history is ever squashed or force-rewritten to shed it, update that note.
- `README.md` and `CHANGELOG.md` reflect the same.

Verified public: GitHub's public API returns the repo and its MIT LICENSE
without auth.  Dependabot vulnerability alerts and security updates were
turned on.  **Secret scanning / push protection is still off** — GitHub only
allows owners to enable it from Settings → Code security (the API returned
404).  The full history was scanned for keys and passwords before the flip and
came back clean, so this is belt-and-braces, not a cleanup.

---

## 11. Voxel lighting refactor (2026-10-27 later sessions)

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
- **Fixed cinematic look.**  The art direction is baked in (no runtime style
  switcher).  `kDefaultPalette` in `world/BlockPalette.cpp` holds every block
  colour; `Renderer::BeginFrame` holds the sky/sun colours and the
  `Look constants` block (exposure 0.74, saturation 0.90, contrast 1.05,
  AO 1.0, light exponents 1.45/1.25, block colour (1.40, 0.72, 0.32) at 1.15,
  grass-lip lift 0.80, cloud response 1.0).  These ride in `CBPerFrame`
  (`grade`, `lightShader`, `padding3`, `surface`, `extra`), so the terrain and
  sky shaders share one `Grade()` and cannot drift.  The values are exactly
  what the old `cinematic` preset produced (verified pixel-for-pixel against
  its render).  `BlockPalette` stays data-driven (`Palette` + `Color(palette,
  ...)`) so retuning is one table.
- **Procedural foliage.**  `src/world/FoliageModels.cpp` replaces the baked
  MagicaVoxel header.  It builds 45 models at startup: 4 variants of each of
  the four tree sizes, 2 stumps, 4 bushes, 2 grasses, 3 blooming grasses,
  4 flowers, 6 plants (rose, mushroom, orange/white blooms, purple/yellow
  droopy), 4 corn stages and 4 rocks.  Trees are tiered rounded-square crowns
  with horizontal colour bands, a root flare and a 2-5 voxel trunk.  Public
  API: `Foliage::Models()` / `ModelAt` / `PickVariant(Kind, hash)`, with
  `Model` now an index and `kNoModel` the sentinel.  `WorldManager` warms the
  library before starting workers.  `assets/`, `tools/bake_foliage.py` and
  `FoliageAssets.h` are deleted; `THIRD_PARTY.md` has no art section.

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
| Baked cinematic look | matches the old `cinematic` preset render (299/1.44M px differ, drifting clouds only) |
| Scripted chain `--cmd="time 22 \| torch"` | runs both; verified |
| Procedural foliage | build + `LightCheck` + `ChunkCheck 8` + `--tour` after deleting the pack |
| Docs screenshots | `docs/lighting/{day,sunset,night-torch}.png`, `docs/console.png` |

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
- Colours are baked per vertex, so editing the palette restyles only chunks
  loaded (or remeshed) afterwards.  A runtime style switcher was prototyped
  and removed on purpose — do not reintroduce it without solving the remesh
  cost properly.

### Suggested commit split

1. `VoxelLight` + `ChunkLight` + `Chunk` light storage + `LightCheck`.
2. Vertex/shader/`BeginFrame` switch to the two channels.
3. Torch/Glowstone blocks + texture slices.
4. Editing overlay + input + relight/remesh.
5. Fog / AO / canopy shade.
6. Console overlay + commands.
7. Cinematic look baked in (palette table + `Look constants`).
8. Procedural foliage (`FoliageModels.*`, delete assets/baker/header).
9. Docs.
