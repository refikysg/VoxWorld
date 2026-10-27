# Third-party assets and libraries

Everything in this repository that was not written for VoxWorld is listed
here.  See each entry for its source and terms.

## Art

### Voxel Foliage Asset Pack

- **Author:** [Mango Voxel](https://mangovoxel.itch.io)
- **Source:** <https://mangovoxel.itch.io/voxelfoliage>
- **Used for:** the models under `assets/foliage/vox/` that match the pack's
  advertised contents — 4 bushes, 4 corn stages, 4 flowers, 5 grasses,
  6 plants, 4 rocks and 4 tree sizes (31 files), baked into
  `src/world/FoliageAssets.h` and compiled into the game.
- **Not covered:** `Trees/tree_stump.vox` is not listed on the pack page and
  its origin is **unverified**; see the per-file inventory in
  `assets/README.md`.
- **Terms:** the pack is offered as a free / "name your own price" download.
  The pack page is the authoritative source for its usage terms; check it
  before redistributing the models or a build that contains them.

The `.vox` sources were edited with [MagicaVoxel](https://ephtracy.github.io/)
(not distributed with this project).

## Code

### FastNoiseLite

- **Author:** Jordan Peck (Auburn)
- **Source:** <https://github.com/Auburn/FastNoiseLite>
- **Used for:** all terrain noise (`src/third_party/FastNoiseLite.h`).
- **Licence:** MIT.

## Platform

VoxWorld links against Direct3D 11, DXGI, D3DCompiler and the Windows SDK,
which ship with Windows / Visual Studio and are not redistributed here.
