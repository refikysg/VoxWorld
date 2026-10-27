# Changelog

Version and dates are placeholders until the first tagged release; update
`VERSION`, this file and the README together when cutting one.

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
