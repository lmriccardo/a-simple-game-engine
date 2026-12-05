"""Stack spritesheets vertically into one sheet.

usage: merge_spritesheets.py OUT.png IN1.png[@WxH] IN2.png[@WxH] ... [--cell WxH]

--cell  target cell size of the merged sheet (default: a square of height/3 of
        the first input).
@WxH    source cell size of that input, when it differs from the target.
        Each source cell is re-centred into a target cell (padded with
        transparency, or centre-cropped if the source cell is larger). Without
        @WxH an input is assumed to already use the target cell size.

Inputs may have different widths (e.g. 8 vs 9 columns); narrower sheets are
padded on the right with transparent cells. Every input's size must be a
multiple of its source cell size.

Prints each input's `first` cell index (row-major) for ASGE's Create Clip dialog.

example (Idle uses 144x144 cells, the sitting sheet 96x136):
    merge_spritesheets.py antonio.png Idle.png@144x144 sitting.png@96x136 --cell 132x132
"""
import argparse
from PIL import Image


def parse_size(s):
    w, h = s.lower().split("x")
    return int(w), int(h)


ap = argparse.ArgumentParser()
ap.add_argument("out")
ap.add_argument("inputs", nargs="+", help="sheet.png or sheet.png@WxH (source cell size)")
ap.add_argument("--cell", help="target cell size WxH, e.g. 132x132")
args = ap.parse_args()

# Windows paths contain ':' but never '@', so '@' is a safe separator.
specs = []
for item in args.inputs:
    path, _, src = item.partition("@")
    specs.append((path, parse_size(src) if src else None))

imgs = [Image.open(p).convert("RGBA") for p, _ in specs]
if args.cell:
    cw, ch = parse_size(args.cell)
else:
    cw = ch = imgs[0].height // 3
specs = [(p, s or (cw, ch)) for p, s in specs]

for (path, (sw, sh)), img in zip(specs, imgs):
    if img.width % sw or img.height % sh:
        raise SystemExit(f"{path} is {img.width}x{img.height}, not a multiple of its {sw}x{sh} cell")


def recell(img, sw, sh):
    """Re-centre every sw x sh cell of img into a cw x ch cell."""
    if (sw, sh) == (cw, ch):
        return img
    cols, rows = img.width // sw, img.height // sh
    out = Image.new("RGBA", (cols * cw, rows * ch))
    dx, dy = (cw - sw) // 2, (ch - sh) // 2  # negative = centre-crop
    for r in range(rows):
        for c in range(cols):
            cell = img.crop((c * sw, r * sh, (c + 1) * sw, (r + 1) * sh))
            tile = Image.new("RGBA", (cw, ch))
            tile.paste(cell, (dx, dy))
            out.paste(tile, (c * cw, r * ch))
    return out


imgs = [recell(img, *size) for img, (_, size) in zip(imgs, specs)]

# Narrower sheets are padded on the right with transparent cells.
width = max(i.width for i in imgs)
cols = width // cw
sheet = Image.new("RGBA", (width, sum(i.height for i in imgs)))
y = 0
for (path, _), img in zip(specs, imgs):
    sheet.paste(img, (0, y))
    print(f"{path}: first = {y // ch * cols}, frames per row = {img.width // cw}, rows = {img.height // ch}")
    y += img.height
sheet.save(args.out)
print(f"wrote {args.out} ({sheet.width}x{sheet.height}, {cols} columns, {y // ch} rows, cell {cw}x{ch})")
