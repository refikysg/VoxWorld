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

- **Author:** Jordan Peck (Auburn), with contributors
- **Source:** <https://github.com/Auburn/FastNoiseLite>
- **Used for:** all terrain noise (`src/third_party/FastNoiseLite.h`).
- **Licence:** MIT (v1.1.1, 2023).  The full licence text is in the header of
  the file, as the MIT terms require.

## Platform

VoxWorld links against Direct3D 11, DXGI, D3DCompiler and the Windows SDK,
which ship with Windows / Visual Studio and are not redistributed here.

---

## Write access

VoxWorld's licence is [MIT](LICENSE): every copy, fork and redistribution of
the code may be used commercially, but the copyright notice must be kept.
There is no Contributor Licence Agreement, so a contribution is accepted under
the MIT terms of this file.

## History note: the MagicaVoxel foliage pack (2026-08 to 2026-10)

Earlier revisions of this repository (and the `legacy` branch) contained the
`.vox` sources of the *Voxel Foliage Asset Pack* by
[Mango Voxel](https://mangovoxel.itch.io/voxelfoliage) under `assets/`,
baked into the game through `src/world/FoliageAssets.h`.  The pack was
removed in commit `a79c55f` and every model was rewritten procedurally, so no
pack file or baked form of one is in the current `main` tree.

Those files remain reachable only by checking out a commit older than
`a79c55f` or the frozen `legacy` branch, and the pack page states no separate
licence.  Do not redistribute a build, archive or other copy made from those
revisions.  If the original pack is wanted, get it from the page above and
follow the author's terms.  The procedural models in
`src/world/FoliageModels.cpp` stand in for it, but are original code, not a
copy of the pack's files.
