# Changelog

Version and dates are placeholders until the first tagged release; update
`VERSION`, this file and the README together when cutting one.

## [Unreleased]

### Legal / licensing

- `LICENSE` now names the copyright holder (Refik Yaşaroğlu) instead of a bare
  year, so the MIT permission grant is identifiable in a public copy.
- `THIRD_PARTY.md` gained a contributor clause and a history note: older
  revisions (`legacy`, commits before `a79c55f`) still contain the MagicaVoxel
  foliage pack, which the current tree replaces with procedural models and
  which must not be redistributed from them.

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
- Console scripts: `--cmd="time 22 | torch"` chains commands with `|`.
- Procedural foliage: every model is generated at startup instead of being
  baked from a MagicaVoxel pack.  45 models across trees (4 sizes, 4 variants
  each), stumps, bushes, grass, blooming grass, four flower colours, six plants
  (rose, mushroom, blooms, droopy), four corn stages and four rocks.  Crowns
  use tiered rounded-square layers with horizontal colour bands; there is no
  external art, no bake step, and no third-party art licence.

### Changed

- New cinematic art direction: deeper, slightly desaturated foliage with cool
  stone, a lower exposure (0.74), an S-curve that keeps shadows dense, and a
  teal-shadow / warm-highlight split.  Night's sky-light floor drops to 0.22,
  so torches read as strong warm pools.
- Block colours moved from the switch in `BlockPalette::Color` to a `Palette`
  data struct (`kDefaultPalette`), so the whole colour ramp is one table.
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

- The MagicaVoxel foliage pack: `assets/`, `tools/bake_foliage.py` and the
  generated `src/world/FoliageAssets.h`.  All models are now procedural.
- The runtime art-preset switcher (`/preset`, `--preset=`, `Presets.*`,
  `BlockPalette::Version` and the incremental palette remesh).  The chosen
  look is now fixed in the code.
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
