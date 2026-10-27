# Assets

Source art for VoxWorld.  These files are **not loaded at runtime**: the game
reads the compiled `src/world/FoliageAssets.h` header, so a clean build needs
nothing from this folder.

They are checked in so the header can be regenerated from any checkout.

## Source

The models come from the **Voxel Foliage Asset Pack** by
[Mango Voxel](https://mangovoxel.itch.io) —
<https://mangovoxel.itch.io/voxelfoliage>.  See [THIRD_PARTY.md](../THIRD_PARTY.md)
for the full list of third-party assets and their terms.

## Layout

```text
assets/foliage/vox/
|-- Bushes/    bush_1..4.vox
|-- Corn/      corn_sprout, corn_small, corn_medium, corn_full
|-- Flowers/   flower_red, flower_blue, flower_yellow, flower_purple
|-- Grass/     grass_short, grass_tall, blooming_blue,
|              blooming_yellow, blooming_yellow_and_blue
|-- Plants/    rose, mushroom, bloom_orange, bloom_white,
|              droopy_purple, droopy_yellow
|-- Rocks/     rock_1..4
`-- Trees/     tree_small, tree_medium, tree_large, tree_XL, tree_stump
```

Models are MagicaVoxel `.vox` files.  The baker reads them in the fixed order
listed in `tools/bake_foliage.py` (the runtime enum depends on that order),
converts `z-up` source space to the engine's `y-up` space, and packs each model
into a dense palette-index grid.

## Regenerating the header

```powershell
python tools/bake_foliage.py
# or bake an external pack:
python tools/bake_foliage.py C:\path\to\vox
```

Output: `src/world/FoliageAssets.h`.  Commit the regenerated header together
with the `.vox` change so builds stay reproducible without running Python.

## Runtime use

| Model group | Placed by |
|---|---|
| Trees, stumps | `Foliage::PickTreeModel` on a 12-block lattice |
| Grass, flowers, plants, bushes, rocks | `Foliage::PickSurfaceModel` per column |

The corn models are baked but not currently placed by the generator.
