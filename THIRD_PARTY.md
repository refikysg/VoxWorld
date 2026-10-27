# Third-party assets and libraries

Everything in this repository that was not written for VoxWorld is listed
here.  See each entry for its source and terms.

## Art

There is no third-party art.  All foliage models (trees, bushes, grass,
flowers, plants, corn, rocks) and all block textures are generated
procedurally in code:

- `src/world/FoliageModels.cpp` — voxel models, generated at startup
- `src/render/TextureAtlas.cpp` — the block texture array, generated at startup

## Code

### FastNoiseLite

- **Author:** Jordan Peck (Auburn)
- **Source:** <https://github.com/Auburn/FastNoiseLite>
- **Used for:** all terrain noise (`src/third_party/FastNoiseLite.h`).
- **Licence:** MIT.

## Platform

VoxWorld links against Direct3D 11, DXGI, D3DCompiler and the Windows SDK,
which ship with Windows / Visual Studio and are not redistributed here.
