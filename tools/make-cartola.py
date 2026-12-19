#!/usr/bin/env python3
"""Pack the owner's supplied mascot into a four-tile RGBA texture for the 3DS."""

import argparse
from pathlib import Path

from PIL import Image, ImageDraw

EDGE = 128
CROP = (135, 134, 1097, 1096)
HAT = [(190, 246), (351, 141), (400, 211), (439, 280), (494, 261),
       (502, 302), (236, 460), (221, 453), (220, 402), (190, 278)]
HAT_CROWN = [(202, 251), (219, 236), (342, 154), (355, 154), (355, 172),
             (369, 172), (369, 200), (383, 200), (383, 230), (400, 230),
             (400, 257), (412, 257), (427, 292), (281, 381), (267, 352),
             (256, 331), (237, 331), (237, 300), (219, 300), (219, 277),
             (202, 277)]
HAT_BRIM = [(233, 424), (479, 271), (490, 271), (493, 294), (482, 300),
            (243, 447), (233, 447)]
GLASSES = [(225, 536), (1008, 536), (1009, 604), (1006, 604),
           (1006, 652), (987, 652), (987, 686), (966, 686), (966, 705),
           (944, 705), (944, 726), (790, 726), (790, 708), (756, 708),
           (756, 686), (735, 686), (735, 661), (715, 661), (715, 581),
           (661, 581), (661, 650), (637, 650), (637, 675), (616, 675),
           (616, 701), (592, 701), (592, 726), (432, 726), (432, 710),
           (409, 710), (409, 684), (388, 684), (388, 661), (365, 661),
           (365, 633), (340, 633), (340, 581), (225, 581)]


def polygon_mask(size: tuple[int, int], vertices: list[tuple[int, int]]) -> Image.Image:
    mask = Image.new("L", size)
    ImageDraw.Draw(mask).polygon(vertices, fill=255)
    return mask


def build_atlas(source: Image.Image) -> Image.Image:
    size = source.size
    hat_mask = polygon_mask(size, HAT)
    crown_mask = polygon_mask(size, HAT_CROWN)
    brim_mask = polygon_mask(size, HAT_BRIM)
    glasses_mask = polygon_mask(size, GLASSES)
    original = source.load()
    hat_zone = hat_mask.load()
    crown = crown_mask.load()
    brim = brim_mask.load()
    glasses_zone = glasses_mask.load()
    idle, base, hat, glasses = (Image.new("RGBA", size) for _ in range(4))
    rest, body, cap, lenses = (tile.load() for tile in (idle, base, hat, glasses))
    for x in range(CROP[0], CROP[2]):
        # Use nearby head colors only where a lens lifts off the source.
        visible = [
            y for y in range(500, 755)
            if not glasses_zone[x, y] and max(original[x, y][:3]) >= 34
        ]
        for y in range(CROP[1], CROP[3]):
            pixel = original[x, y]
            if glasses_zone[x, y]:
                lenses[x, y] = rest[x, y] = pixel
                if visible and 252 <= x <= 1005:
                    nearest = min(visible, key=lambda row: abs(row - y))
                    body[x, y] = original[x, nearest]
            elif (max(pixel[:3]) >= 34 or crown[x, y] or brim[x, y]) and pixel[3]:
                rest[x, y] = pixel
                if hat_zone[x, y] and not (pixel[2] > pixel[0] * 2 and pixel[2] > 90):
                    cap[x, y] = pixel
                else:
                    body[x, y] = pixel
    atlas = Image.new("RGBA", (EDGE * 2, EDGE * 2))
    for i, tile in enumerate((idle, base, hat, glasses)):
        sprite = tile.crop(CROP).resize((EDGE, EDGE), Image.Resampling.LANCZOS)
        atlas.paste(sprite, (i % 2 * EDGE, i // 2 * EDGE))
    return atlas


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Original 1254×1254 PNG supplied by the mascot owner")
    parser.add_argument("output", type=Path, nargs="?", default=Path("data/cartola_atlas.bin"))
    args = parser.parse_args()
    with Image.open(args.source) as image:
        if image.size != (1254, 1254):
            parser.error("The supplied mascot image must be 1254×1254.")
        atlas = build_atlas(image.convert("RGBA"))
    args.output.write_bytes(atlas.tobytes())


if __name__ == "__main__":
    main()
