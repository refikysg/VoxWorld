"""
Bakes the MagicaVoxel foliage pack into a compact C++ header.

Source: assets/foliage/vox/**.vox  (MagicaVoxel format)
Output: src/world/FoliageAssets.h  (no external files needed at runtime)

The source pack lives in the repository, so the header can be regenerated from
a clean checkout.  Pass a directory as the first argument to bake a different
pack.

Each model becomes:
  - a size (x, y, z) in source voxels
  - a packed RGBA palette of only the colours it uses
  - a flat run of palette indices, one byte per voxel (0 = empty)

Run:  python tools/bake_foliage.py [source_dir]
"""

import glob
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_SRC = os.path.join(ROOT, "assets", "foliage", "vox")
SRC = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_SRC
OUT = os.path.join(ROOT, "src", "world", "FoliageAssets.h")

# Logical model order in the runtime enum.  Keep in sync with FoliageModel in
# the generated header (it is emitted in this order).
MODELS = [
    ("tree_small",              r"Trees\tree_small.vox"),
    ("tree_medium",             r"Trees\tree_medium.vox"),
    ("tree_large",              r"Trees\tree_large.vox"),
    ("tree_xl",                 r"Trees\tree_XL.vox"),
    ("tree_stump",              r"Trees\tree_stump.vox"),
    ("bush_1",                  r"Bushes\bush_1.vox"),
    ("bush_2",                  r"Bushes\bush_2.vox"),
    ("bush_3",                  r"Bushes\bush_3.vox"),
    ("bush_4",                  r"Bushes\bush_4.vox"),
    ("grass_short",             r"Grass\grass_short.vox"),
    ("grass_tall",              r"Grass\grass_tall.vox"),
    ("grass_bloom_blue",        r"Grass\blooming_blue.vox"),
    ("grass_bloom_yellow",      r"Grass\blooming_yellow.vox"),
    ("grass_bloom_mixed",       r"Grass\blooming_yellow_and_blue.vox"),
    ("flower_red",              r"Flowers\flower_red.vox"),
    ("flower_blue",             r"Flowers\flower_blue.vox"),
    ("flower_yellow",           r"Flowers\flower_yellow.vox"),
    ("flower_purple",           r"Flowers\flower_purple.vox"),
    ("plant_rose",              r"Plants\rose.vox"),
    ("plant_mushroom",          r"Plants\mushroom.vox"),
    ("plant_bloom_orange",      r"Plants\bloom_orange.vox"),
    ("plant_bloom_white",       r"Plants\bloom_white.vox"),
    ("plant_droopy_purple",     r"Plants\droopy_purple.vox"),
    ("plant_droopy_yellow",     r"Plants\droopy_yellow.vox"),
    ("corn_full",               r"Corn\corn_full.vox"),
    ("corn_medium",             r"Corn\corn_medium.vox"),
    ("corn_small",              r"Corn\corn_small.vox"),
    ("corn_sprout",             r"Corn\corn_sprout.vox"),
    ("rock_1",                  r"Rocks\rock_1.vox"),
    ("rock_2",                  r"Rocks\rock_2.vox"),
    ("rock_3",                  r"Rocks\rock_3.vox"),
    ("rock_4",                  r"Rocks\rock_4.vox"),
]


def chunks(data, start, end):
    i = start
    while i + 12 <= end:
        cid = data[i:i + 4]
        children_len = struct.unpack("<i", data[i + 4:i + 8])[0]
        content_len = struct.unpack("<i", data[i + 8:i + 12])[0]
        content = i + 12
        yield cid, content, content_len
        i = content + content_len + children_len


def read_vox(path):
    data = open(path, "rb").read()
    if data[:4] != b"VOX ":
        raise ValueError("not a vox file: " + path)

    size = None
    voxels = []
    palette = None

    for cid, off, length in chunks(data, 8, len(data)):
        if cid == b"MAIN":
            for cid2, off2, len2 in chunks(data, off, off + length):
                if cid2 == b"SIZE":
                    size = struct.unpack("<iii", data[off2:off2 + 12])
                elif cid2 == b"XYZI":
                    count = struct.unpack("<i", data[off2:off2 + 4])[0]
                    for k in range(count):
                        p = off2 + 4 + k * 4
                        voxels.append((data[p], data[p + 1], data[p + 2], data[p + 3]))
                elif cid2 == b"RGBA":
                    palette = [tuple(data[off2 + k * 4:off2 + k * 4 + 4]) for k in range(256)]
    if size is None or not voxels:
        raise ValueError("incomplete vox file: " + path)
    if palette is None:
        # Default MagicaVoxel palette if the file omits RGBA.
        palette = [(75, 75, 75, 255)] * 256

    # MagicaVoxel stores voxels as (x, y, z) with **Z up**.  The engine is
    # Y-up, so the model's vertical axis must become Y.
    #
    # The previous version kept the size tuple as (nx, ny, nz) = SIZE and then
    # wrote indices as if Y were the vertical axis, which left tall models
    # "flat": a 14 x 14 x 44 tree became a 14-wide, 14-tall, 44-deep slab.
    # That is what made trees and grass lie on their side.
    #
    # Correct mapping: sourceX -> outX, sourceZ -> outY (up), sourceY -> outZ.
    # Size tuple is re-emitted in the same (outX, outY, outZ) order.
    sx, sy, sz = size
    out_x, out_y, out_z = sx, sz, sy
    grid = bytearray(out_x * out_y * out_z)
    used = set()
    for x, y, z, ci in voxels:
        if ci == 0:
            continue
        # Layout, used by every reader:  x + sizeX * (z + sizeZ * y)
        #   x = source X, y' = source Z (up), z' = source Y (depth)
        idx = x + out_x * (y + out_z * z)
        grid[idx] = ci
        used.add(ci)

    return (out_x, out_y, out_z), grid, palette, used


def main():
    out = []
    out.append("// Generated by tools/bake_foliage.py from the MagicaVoxel foliage pack.")
    out.append("// Do not edit by hand: re-run the script instead.")
    out.append("//")
    out.append("// Each model is a dense voxel grid of palette indices (0 = empty)")
    out.append("// plus its own compact RGBA palette, so the game needs no external")
    out.append("// files at runtime.")
    out.append("#pragma once")
    out.append("")
    out.append("#include <cstdint>")
    out.append("")
    out.append("namespace Foliage {")
    out.append("")
    out.append("enum Model : uint8_t {")
    for i, (name, _) in enumerate(MODELS):
        out.append("    Model_%s = %d," % (name, i))
    out.append("    Model_Count = %d" % len(MODELS))
    out.append("};")
    out.append("")
    out.append("struct ModelInfo {")
    out.append("    const char*     name;")
    out.append("    uint8_t         sizeX, sizeY, sizeZ;")
    out.append("    uint16_t        paletteSize;   // colours used by this model")
    out.append("    const uint32_t* palette;       // 0xAABBGGRR, 1 entry per index")
    out.append("    const uint8_t*  voxels;        // sizeX*sizeY*sizeZ indices, 0 = empty")
    out.append("};")
    out.append("")

    infos = []
    for name, rel in MODELS:
        # The table uses Windows-style separators for readability; accept them
        # on every platform.
        path = os.path.join(SRC, rel.replace("\\", os.sep))
        if not os.path.exists(path):
            raise SystemExit("missing source model: " + path)
        (nx, ny, nz), grid, palette, used = read_vox(path)

        # Compact palette: map used indices to a dense 1-based list.
        order = sorted(used)
        remap = {ci: (i + 1) for i, ci in enumerate(order)}
        packed = bytearray(len(grid))
        for i, ci in enumerate(grid):
            if ci:
                packed[i] = remap[ci]
        colours = [palette[ci - 1] if ci >= 1 else (255, 0, 255, 255) for ci in order]

        arr_name = "kPal_%s" % name
        vox_name = "kVox_%s" % name
        out.append("static const uint32_t %s[%d] = {" % (arr_name, len(colours)))
        line = "    "
        for c in colours:
            r, g, b, a = c
            word = (a << 24) | (b << 16) | (g << 8) | r
            piece = "0x%08Xu," % word
            if len(line) + len(piece) > 96:
                out.append(line)
                line = "    "
            line += piece
        out.append(line)
        out.append("};")
        out.append("")

        out.append("static const uint8_t %s[%d] = {" % (vox_name, len(packed)))
        line = "    "
        for i, v in enumerate(packed):
            piece = "%d," % v
            if len(line) + len(piece) > 96:
                out.append(line)
                line = "    "
            line += piece
        out.append(line)
        out.append("};")
        out.append("")

        infos.append((name, nx, ny, nz, len(colours), arr_name, vox_name))
        print("%-22s %2d x %2d x %2d   colours=%2d   voxels=%d"
              % (name, nx, ny, nz, len(colours), len(packed)))

    out.append("static const ModelInfo kModels[Model_Count] = {")
    for name, nx, ny, nz, ncol, arr, vox in infos:
        out.append('    { "%s", %d, %d, %d, %d, kPal_%s, kVox_%s },'
                   % (name, nx, ny, nz, ncol, name, name))
    out.append("};")
    out.append("")
    out.append("} // namespace Foliage")
    out.append("")

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out))
    print("wrote", os.path.abspath(OUT))


if __name__ == "__main__":
    main()
