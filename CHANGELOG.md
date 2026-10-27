# Changelog

Version and dates are placeholders until the first tagged release; update
`VERSION`, this file and the README together when cutting one.

## [Unreleased]

### Added

- Voxel lighting with the classic two-channel model: per-cell sky light and
  block light, each 0-15, flood-filled through air.  Sky light keeps level 15
  down an open shaft, loses one level per sideways step, and stops at opaque
  blocks; block light comes from Torch (14) and Glowstone (15).
- Per-vertex smooth lighting plus baked ambient occlusion; the shader combines
  `max(block, sky * nightScale)` with the per-face shade.
- Runtime block editing: right-click places a Torch (Shift: Glowstone),
  left-click breaks the block under the crosshair.  Edits are kept in a
  copy-on-write overlay and survive chunk unload/reload.
- Local light updates: placing or breaking a block re-floods the affected
  chunk neighbourhood (at most 3x3 chunks) and remeshes only those chunks.
- `--torch=x,y,z` QA hook and the `LightCheck` regression tool.
- In-game command console (`F1`): `/time`, `/tp`, `/pos`, `/light`, `/chunks`,
  `/fog`, `/torch`, `/glowstone`, `/stone`, `/break`, `/shot`, `/version`,
  `/help`, `/clear`, with history and coloured output.  Automatable with
  `--console` and `--cmd="/time 18"`.
- Baked canopy shade under tree footprints (skylight only), so trees ground
  themselves instead of floating on uniformly lit grass.
- Art presets: six complete looks (`vivid`, `pastel`, `cinematic`, `retro`,
  `alpine`, `noir`) spanning palette, sky colours, voxel light response, tone
  curve and AO strength.  Switch live with `/preset <name>` (or `--preset=<id>`);
  stale chunks are restyled a few dozen per frame, so there is no stall.
- Console scripts: `--cmd="preset noir | time 22 | torch"` chains commands
  with `|`.

### Changed

- Block colours moved from hard-coded literals to a data-driven `Palette` that
  every preset supplies; `BlockPalette::Color` reads the active one.
- Terrain and foliage shading now comes from the voxel light channels instead
  of directional sunlight + hemispheric ambient; night is driven by a
  sky-light scale rather than a global ambient term.
- The sky colour is driven by daylight rather than the key-light level, so
  night no longer renders as a bright daytime-blue backdrop.
- Fog is now the exact sky-horizon colour with the same tone-curve exposure;
  the authored fog tint was removed, so fog follows sunset and night.
- Ambient occlusion is much stronger (0.60 / 0.76 / 0.90 / 1.0) for readable
  block depth.
- Vertex format carries separate sky/block light values; the point-light
  system and the player-held torch were removed.
- Block texture array grew to 11 slices for the two emitters.

### Removed

- `MAX_POINT_LIGHTS`, the forward point-light loop, and the hand-held torch
  fill light.

## [0.1.0] - 2026-10-27

First release of the terrain-only engine, after removing the disabled
water/cave/dungeon systems.

### Added

- Infinite terraced voxel terrain with deterministic chunk seams.
- Continuous grass/stone/snow surface palette with climate patches.
- MagicaVoxel foliage: trees, stumps, bushes, grass, flowers, plants, rocks.
- Procedural sky, sun/moon, stars, voxel clouds and a 10-minute day/night cycle.
- Multi-threaded chunk generation, meshing and streaming.
- Headless QA modes (`--shot`, `--tour`, `--benchmark`, `--smoketest`).
- Assets under `assets/` with a bake script to regenerate the foliage header.

### Changed

- Sources reorganized into `app/`, `core/`, `render/`, `world/`; the generator
  is now `TerrainGenerator.h/.cpp` and the palette lives in `BlockPalette.*`.
- QA tools are opt-in and build into `build/qa/<config>/`.

### Fixed

- Terrain-sample memo is per thread.  The shared memo could displace a column
  and cull a face over air, producing isolated one-block holes in walls.

### Removed

- Disabled rivers/water, caves, dungeons and stairs, plus every block type and
  shader branch that only they used.
