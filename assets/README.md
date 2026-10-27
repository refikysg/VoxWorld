# Assets

Source art for VoxWorld.  These files are **not loaded at runtime**: the game
reads the compiled `src/world/FoliageAssets.h` header, so a clean build needs
nothing from this folder.

They are checked in so the header can be regenerated from any checkout.

## Source and inventory

Most models come from the **Voxel Foliage Asset Pack** by
[Mango Voxel](https://mangovoxel.itch.io) —
<https://mangovoxel.itch.io/voxelfoliage>.  See
[THIRD_PARTY.md](../THIRD_PARTY.md) for the project-level list and terms.

The mapping below was checked against the contents advertised on the pack page
(4 bushes, 4 corn stages, 4 flowers, 5 grasses, 6 plants, 4 rocks, 4 tree
sizes).  The pack archive itself was not compared file-by-file, so this is a
name/count match rather than a hash match.

| File | Pack category | Source |
|---|---|---|
| `Bushes/bush_1.vox` … `bush_4.vox` | 4 bush sizes | Voxel Foliage Asset Pack |
| `Corn/corn_full.vox`, `corn_medium.vox`, `corn_small.vox`, `corn_sprout.vox` | 4 corn stages | Voxel Foliage Asset Pack |
| `Flowers/flower_red.vox`, `flower_blue.vox`, `flower_yellow.vox`, `flower_purple.vox` | 4 flower colours | Voxel Foliage Asset Pack |
| `Grass/grass_short.vox`, `grass_tall.vox`, `blooming_blue.vox`, `blooming_yellow.vox`, `blooming_yellow_and_blue.vox` | 5 grass types | Voxel Foliage Asset Pack |
| `Plants/rose.vox`, `mushroom.vox`, `bloom_orange.vox`, `bloom_white.vox`, `droopy_purple.vox`, `droopy_yellow.vox` | 6 unique plants | Voxel Foliage Asset Pack |
| `Rocks/rock_1.vox` … `rock_4.vox` | 4 unique rocks | Voxel Foliage Asset Pack |
| `Trees/tree_small.vox`, `tree_medium.vox`, `tree_large.vox`, `tree_XL.vox` | 4 tree sizes | Voxel Foliage Asset Pack |
| `Trees/tree_stump.vox` | not listed on the pack page | **unverified — source unknown** |

`tree_stump.vox` is the only model that does not correspond to an advertised
pack item.  Confirm its origin before redistributing, or replace it.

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
