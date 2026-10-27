# Third-party assets and libraries

Everything in this repository that was not written for VoxWorld is listed
here.  See each entry for its source and terms.

## Art

### Voxel Foliage Asset Pack

- **Author:** [Mango Voxel](https://mangovoxel.itch.io)
- **Source:** <https://mangovoxel.itch.io/voxelfoliage>
- **Used for:** every `.vox` model under `assets/foliage/vox/` — trees, stumps,
  bushes, grass, flowers, plants, corn and rocks.  These are baked into
  `src/world/FoliageAssets.h`, which is compiled into the game.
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
